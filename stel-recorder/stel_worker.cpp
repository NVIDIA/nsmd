// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#include "stel_worker.hpp"

#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <exception>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>

namespace nsm::stel
{
namespace
{
using Json = nlohmann::json;
constexpr uint64_t startupTimeoutUsec = 120'000'000;
constexpr uint64_t requestTimeoutUsec = 20'000'000;
constexpr auto maxRestartDelay = std::chrono::seconds(60);
constexpr size_t archivePageEntries = 64;
constexpr size_t archivePathFramingBytes = 16;
constexpr size_t archivePagePathBytes = Worker::maxFrameBytes / 2;
constexpr size_t packetsPerLoopTurn = 16;
constexpr uint64_t deadlineAccuracyUsec = 1'000;

static uint64_t deadlineAfter(sd_event* event, uint64_t delay)
{
    uint64_t now = 0;
    const auto rc = sd_event_now(event, CLOCK_MONOTONIC, &now);
    if (rc < 0)
    {
        throw std::system_error(-rc, std::generic_category(),
                                "STEL event clock");
    }
    if (now > std::numeric_limits<uint64_t>::max() - delay)
    {
        throw std::system_error(EOVERFLOW, std::generic_category(),
                                "STEL event deadline");
    }
    return now + delay;
}

struct FD
{
    explicit FD(int value = -1) : value(value) {}
    ~FD()
    {
        if (value >= 0)
        {
            close(value);
        }
    }
    FD(const FD&) = delete;
    FD& operator=(const FD&) = delete;
    FD(FD&&) = delete;
    FD& operator=(FD&&) = delete;
    int release()
    {
        return std::exchange(value, -1);
    }
    int value;
};
static void check(int result, const char* operation)
{
    if (result < 0)
    {
        throw std::system_error(errno, std::generic_category(), operation);
    }
}
static void closeInherited(int keep)
{
    std::vector<int> descriptors;
    for (const auto& entry :
         std::filesystem::directory_iterator("/proc/self/fd"))
    {
        const auto fd = std::stoi(entry.path().filename().string());
        if (fd > STDERR_FILENO && fd != keep)
        {
            descriptors.push_back(fd);
        }
    }
    for (const auto fd : descriptors)
    {
        close(fd);
    }
}
static bool sendPacket(int socket, std::vector<uint8_t>& bytes, int fd = -1,
                int flags = 0)
{
    iovec iov{bytes.data(), bytes.size()};
    msghdr message{};
    message.msg_iov = &iov;
    message.msg_iovlen = 1;
    alignas(cmsghdr) std::array<char, CMSG_SPACE(sizeof(int))> control{};
    if (fd >= 0)
    {
        message.msg_control = control.data();
        message.msg_controllen = control.size();
        auto* header = CMSG_FIRSTHDR(&message);
        header->cmsg_level = SOL_SOCKET;
        header->cmsg_type = SCM_RIGHTS;
        header->cmsg_len = CMSG_LEN(sizeof(int));
        std::memcpy(CMSG_DATA(header), &fd, sizeof(fd));
    }
    ssize_t sent;
    do
    {
        sent = sendmsg(socket, &message, flags | MSG_NOSIGNAL);
    } while (sent < 0 && errno == EINTR);
    if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
    {
        return false;
    }
    check(static_cast<int>(sent), "STEL worker send");
    if (static_cast<size_t>(sent) != bytes.size())
    {
        throw std::runtime_error("Short STEL worker packet");
    }
    return true;
}
// Returns false only when a nonblocking channel currently has no packet.
static bool receivePacket(int socket, Json& value, FD& descriptor,
                          int flags = 0)
{
    std::array<uint8_t, Worker::maxFrameBytes> data{};
    alignas(cmsghdr) std::array<char, CMSG_SPACE(4 * sizeof(int))> control{};
    iovec iov{data.data(), data.size()};
    msghdr message{};
    message.msg_iov = &iov;
    message.msg_iovlen = 1;
    message.msg_control = control.data();
    message.msg_controllen = control.size();
    ssize_t count;
    do
    {
        count = recvmsg(socket, &message, flags | MSG_CMSG_CLOEXEC);
    } while (count < 0 && errno == EINTR);
    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
    {
        return false;
    }
    check(static_cast<int>(count), "STEL worker receive");
    bool invalid = (message.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) != 0;
    for (auto* header = CMSG_FIRSTHDR(&message); header != nullptr;
         header = CMSG_NXTHDR(&message, header))
    {
        if (header->cmsg_level != SOL_SOCKET ||
            header->cmsg_type != SCM_RIGHTS ||
            header->cmsg_len < CMSG_LEN(sizeof(int)))
        {
            invalid = true;
            continue;
        }
        const auto bytes = header->cmsg_len - CMSG_LEN(0);
        if (bytes % sizeof(int) != 0)
        {
            invalid = true;
        }
        for (size_t offset = 0; offset + sizeof(int) <= bytes;
             offset += sizeof(int))
        {
            int fd;
            std::memcpy(&fd, CMSG_DATA(header) + offset, sizeof(fd));
            if (descriptor.value >= 0)
            {
                close(fd);
                invalid = true;
            }
            else
            {
                descriptor.value = fd;
            }
        }
    }
    if (count == 0)
    {
        throw std::runtime_error("STEL worker disconnected");
    }
    if (invalid)
    {
        throw std::runtime_error("Invalid STEL worker ancillary data");
    }
    value = Json::from_cbor(data.begin(), data.begin() + count);
    return true;
}
static void reply(int socket, const Json& value, int fd = -1)
{
    auto bytes = Json::to_cbor(value);
    if (bytes.size() > Worker::maxFrameBytes)
    {
        throw std::runtime_error("STEL worker reply is too large");
    }
    (void)sendPacket(socket, bytes, fd);
}
static Metadata decodeMetadata(const Json& value)
{
    Metadata metadata;
    for (const auto& [key, field] : value.items())
    {
        if (field.is_string())
        {
            metadata.emplace(key, field.get<std::string>());
        }
        else if (field.is_number_unsigned())
        {
            metadata.emplace(key, field.get<uint64_t>());
        }
        else
        {
            throw std::invalid_argument("Invalid STEL worker metadata");
        }
    }
    return metadata;
}
[[noreturn]] static void storageProcess(int socket, const Config& config)
{
    try
    {
        closeInherited(socket);
        sigset_t signals;
        sigemptyset(&signals);
        check(sigprocmask(SIG_SETMASK, &signals, nullptr),
              "STEL worker signals");
        std::ifstream input("/proc/sys/kernel/random/boot_id");
        std::string bootId;
        std::getline(input, bootId);
        Store store(config, bootId);
        FD fence(config.externalExports ? -1 : store.duplicateLock());
        reply(socket, {{"Id", 0}}, fence.value);
        std::optional<Snapshot> active;
        for (;;)
        {
            Json request;
            FD unexpected;
            (void)receivePacket(socket, request, unexpected);
            if (unexpected.value >= 0)
            {
                throw std::runtime_error("Unexpected STEL worker request FD");
            }
            const auto id = request.at("Id").get<uint64_t>();
            Json response{{"Id", id}};
            try
            {
                const auto op = request.at("Operation").get<std::string>();
                const auto& args = request.at("Arguments");
                if (op == "Append")
                {
                    const auto& binary = args.at("Wire").get_binary();
                    response["Value"] =
                        store.append({binary.begin(), binary.end()},
                                     decodeMetadata(args.at("Metadata")));
                }
                else if (op == "Snapshot")
                {
                    active = store.snapshot(args.at("Id").get<uint32_t>());
                    if (config.externalExports)
                    {
                        FD directory(open(active->directory.c_str(),
                                          O_RDONLY | O_DIRECTORY | O_CLOEXEC |
                                              O_NOFOLLOW));
                        if (directory.value < 0)
                        {
                            const auto error = errno;
                            store.finishSnapshot(*active);
                            active.reset();
                            throw std::system_error(error,
                                                    std::generic_category(),
                                                    "open STEL snapshot");
                        }
                        reply(socket, response, directory.value);
                        continue;
                    }
                    response["Value"] = encodeSnapshot(*active);
                }
                else if (op == "Finish")
                {
                    if (!active ||
                        active->directory.filename() !=
                            std::to_string(args.at("Id").get<uint32_t>()))
                    {
                        throw std::runtime_error(
                            "STEL snapshot ownership differs");
                    }
                    store.finishSnapshot(*active);
                    active.reset();
                    response["Value"] = true;
                }
                else if (op == "Archives")
                {
                    auto paths = store.archives();
                    std::sort(paths.begin(), paths.end());
                    const auto offset = args.at("Offset").get<uint64_t>();
                    if (offset > paths.size())
                    {
                        throw std::runtime_error("STEL archive scan changed");
                    }
                    auto end = static_cast<size_t>(offset);
                    auto items = Json::array();
                    size_t pathBytes = 0;
                    while (end < paths.size() &&
                           end - offset < archivePageEntries)
                    {
                        const auto text = paths[end].string();
                        // Leave framing room even for a PATH_MAX-sized
                        // root.
                        if (pathBytes + text.size() + archivePathFramingBytes >
                            archivePagePathBytes)
                        {
                            break;
                        }
                        pathBytes += text.size() + archivePathFramingBytes;
                        items.push_back(text);
                        ++end;
                    }
                    if (end == offset && end != paths.size())
                    {
                        throw std::runtime_error(
                            "STEL archive path is too long");
                    }
                    response["Value"] = {{"Paths", items},
                                         {"Next", end},
                                         {"Done", end == paths.size()}};
                }
                else if (op == "Reassign")
                {
                    response["Value"] =
                        store
                            .reassignArchive(args.at("Path").get<std::string>(),
                                             args.at("Id").get<uint32_t>())
                            .string();
                }
                else if (op == "ClearHistory")
                {
                    store.clearHistory();
                    response["Value"] = true;
                }
                else if (op == "DeleteArchive")
                {
                    store.deleteArchive(args.at("Id").get<uint32_t>(),
                                        args.at("File").get<std::string>());
                    response["Value"] = true;
                }
                else
                {
                    throw std::invalid_argument(
                        "Unknown STEL worker operation");
                }
            }
            catch (const ReclaimError& error)
            {
                response["Error"] = "Unavailable";
                response["Detail"] = error.what();
            }
            catch (const ArchiveBusy& error)
            {
                response["Error"] = "Busy";
                response["Detail"] = error.what();
            }
            catch (const ExportReclaimRequired& error)
            {
                response["Error"] = "ReclaimExport";
                response["Detail"] = error.what();
            }
            catch (const QuotaError& error)
            {
                response["Error"] = "QuotaExceeded";
                response["Detail"] = error.what();
            }
            catch (const std::invalid_argument& error)
            {
                response["Error"] = "InvalidArgument";
                response["Detail"] = error.what();
            }
            catch (const std::exception& error)
            {
                // If tail repair also failed, this Store cannot serve further
                // requests. Exit so the manager can reopen and recover it.
                if (store.requiresRecovery())
                {
                    throw;
                }
                response["Error"] = "Unavailable";
                response["Detail"] = error.what();
            }
            reply(socket, response);
        }
    }
    catch (const std::exception& error)
    {
        try
        {
            reply(socket, {{"Id", 0},
                           {"Error", "Unavailable"},
                           {"Detail", error.what()}});
        }
        // The worker is already exiting after sending its last error.
        // NOLINTNEXTLINE(bugprone-empty-catch)
        catch (...)
        {}
    }
    close(socket);
    _exit(EXIT_FAILURE);
}
} // namespace

Json encodeMetadata(const Metadata& metadata)
{
    Json value = Json::object();
    for (const auto& entry : metadata)
    {
        std::visit([&](const auto& item) { value[entry.first] = item; },
                   entry.second);
    }
    return value;
}
Json encodeSnapshot(const Snapshot& snapshot)
{
    // Segment names are deliberately not serialized: a valid small-segment
    // configuration can have thousands of pinned files. The archive child
    // enumerates the private snapshot directory outside the manager loop.
    return {{"Directory", snapshot.directory.string()},
            {"Archive", snapshot.archive.string()},
            {"Manifest", snapshot.manifest},
            {"ArchiveBytes", snapshot.archiveBytes}};
}
Snapshot decodeSnapshot(const Json& value)
{
    return {value.at("Directory").get<std::string>(),
            value.at("Archive").get<std::string>(),
            {},
            value.at("Manifest").get<std::string>(),
            value.at("ArchiveBytes").get<uint64_t>()};
}
void loadSnapshotSegments(Snapshot& snapshot)
{
    snapshot.segments.clear();
    for (const auto& entry :
         std::filesystem::directory_iterator(snapshot.directory))
    {
        const auto name = entry.path().filename().string();
        if (name == snapshotManifestName)
        {
            continue;
        }
        if (name.size() != 25 || name.substr(20) != ".stel" ||
            name.substr(0, 20).find_first_not_of("0123456789") !=
                std::string::npos ||
            entry.symlink_status().type() !=
                std::filesystem::file_type::regular)
        {
            throw std::runtime_error("Invalid STEL snapshot segment");
        }
        snapshot.segments.push_back(entry.path());
    }
    std::sort(snapshot.segments.begin(), snapshot.segments.end());
}

Worker::Worker(sd_event* event, Config config) :
    event(event), config(std::move(config))
{
    // Allocate the fallback reaper before any fork. Even failure to register a
    // child watch must retain asynchronous ownership of that child's exit.
    const auto rc = sd_event_add_time(event, &reapSource, CLOCK_MONOTONIC,
                                      UINT64_MAX, 0, reapCallback, this);
    if (rc < 0)
    {
        throw std::system_error(-rc, std::generic_category(),
                                "STEL reaper timer");
    }
    const auto disableRc =
        sd_event_source_set_enabled(reapSource, SD_EVENT_OFF);
    if (disableRc < 0)
    {
        reapSource = sd_event_source_unref(reapSource);
        throw std::system_error(-disableRc, std::generic_category(),
                                "STEL reaper timer disable");
    }
    try
    {
        const auto deadlineRc =
            sd_event_add_time(event, &deadlineSource, CLOCK_MONOTONIC,
                              UINT64_MAX, deadlineAccuracyUsec, deadlineCallback,
                              this);
        if (deadlineRc < 0)
        {
            throw std::system_error(-deadlineRc, std::generic_category(),
                                    "STEL worker deadline timer");
        }
        watchDeadline(0);
    }
    catch (...)
    {
        deadlineSource = sd_event_source_unref(deadlineSource);
        reapSource = sd_event_source_unref(reapSource);
        throw;
    }
}
Worker::~Worker()
{
    ioSource = sd_event_source_unref(ioSource);
    childSource = sd_event_source_unref(childSource);
    reapSource = sd_event_source_unref(reapSource);
    deadlineSource = sd_event_source_unref(deadlineSource);
    if (channel >= 0)
    {
        close(channel);
    }
    if (storeFence >= 0)
    {
        close(storeFence);
    }
    // Closing the sole parent endpoint wakes an idle child. A writer already
    // inside a persistence barrier retains its lock until it exits/reconciles.
    if (child > 0)
    {
        (void)kill(child, SIGTERM);
        (void)kill(child, SIGCONT);
        (void)waitpid(child, nullptr, WNOHANG);
    }
}
bool Worker::available() const
{
    return initialized && channel >= 0 && child > 0;
}
void Worker::start()
{
    if (child > 0 || std::chrono::steady_clock::now() < nextStart)
    {
        return;
    }
    try
    {
        std::array<int, 2> sockets{};
        check(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0,
                         sockets.data()),
              "STEL worker socketpair");
        FD parent(sockets[0]);
        FD worker(sockets[1]);
        check(fcntl(parent.value, F_SETFL, O_NONBLOCK),
              "STEL worker nonblocking socket");
        const auto pid = fork();
        if (pid == 0)
        {
            storageProcess(worker.value, config);
        }
        check(pid, "STEL storage worker fork");
        child = pid;
        channel = parent.release();
        const auto childRc = sd_event_add_child(event, &childSource, child,
                                                WEXITED, childCallback, this);
        if (childRc < 0)
        {
            throw std::system_error(-childRc, std::generic_category(),
                                    "STEL worker child watch");
        }
        const auto rc =
            sd_event_add_io(event, &ioSource, channel,
                            EPOLLIN | EPOLLHUP | EPOLLERR, ioCallback, this);
        if (rc < 0)
        {
            throw std::system_error(-rc, std::generic_category(),
                                    "STEL worker IO watch");
        }
        watchDeadline(deadlineAfter(event, startupTimeoutUsec));
    }
    catch (...)
    {
        if (child <= 0)
        {
            deferRestart();
            throw;
        }
        abortWorker();
        if (childSource == nullptr)
        {
            try
            {
                armReaper();
            }
            catch (const std::exception& error)
            {
                // No functioning exit watcher remains. This is an event
                // infrastructure failure, not an unconfirmed append/reply:
                // retain child ownership and request normal loop shutdown.
                reportFailure(error.what());
                const auto exitRc = sd_event_exit(event, EXIT_FAILURE);
                if (exitRc < 0)
                {
                    throw std::system_error(-exitRc, std::generic_category(),
                                            "STEL reaper event-loop exit");
                }
                throw;
            }
        }
        throw;
    }
}
bool Worker::submit(std::string operation, Json arguments, Callback callback)
{
    const bool append = operation == "Append";
    const bool expectsSnapshotFd = config.externalExports &&
                                   operation == "Snapshot";
    const auto byteLimit = maxPendingBytes - (append ? maxFrameBytes : 0);
    if (!available() ||
        pending.size() >= (append ? maxPending - 1 : maxPending) ||
        nextId == std::numeric_limits<uint64_t>::max())
    {
        return false;
    }
    const auto id = ++nextId;
    auto bytes = Json::to_cbor(Json{{"Id", id},
                                    {"Operation", std::move(operation)},
                                    {"Arguments", std::move(arguments)}});
    if (bytes.size() > maxFrameBytes || pendingBytes > byteLimit ||
        bytes.size() > byteLimit - pendingBytes)
    {
        return false;
    }
    const auto size = bytes.size();
    const auto deadline = deadlineAfter(event, requestTimeoutUsec);
    const bool first = pending.empty();
    outgoing.push_back({id, std::move(bytes)});
    try
    {
        pending.emplace(id, Pending{size, deadline, std::move(callback),
                                    expectsSnapshotFd});
    }
    catch (...)
    {
        outgoing.pop_back();
        throw;
    }
    pendingBytes += size;
    try
    {
        if (first)
        {
            watchDeadline(deadline);
        }
        flush();
        watchEvents();
    }
    catch (...)
    {
        abortWorker();
    }
    return true;
}
void Worker::watchEvents()
{
    if (ioSource != nullptr)
    {
        const auto rc = sd_event_source_set_io_events(
            ioSource,
            EPOLLIN | EPOLLHUP | EPOLLERR | (outgoing.empty() ? 0U : EPOLLOUT));
        if (rc < 0)
        {
            throw std::system_error(-rc, std::generic_category(),
                                    "STEL worker IO events");
        }
    }
}
void Worker::flush()
{
    size_t count = 0;
    while (!outgoing.empty() && count++ < packetsPerLoopTurn)
    {
        if (!sendPacket(channel, outgoing.front().bytes, -1, MSG_DONTWAIT))
        {
            break;
        }
        outgoing.pop_front();
    }
}
int Worker::ioCallback(sd_event_source*, int, uint32_t events, void* context)
{
    auto& self = *static_cast<Worker*>(context);
    try
    {
        self.processIO(events);
    }
    catch (const std::exception& error)
    {
        self.reportFailure(error.what());
        self.abortWorker();
    }
    catch (...)
    {
        self.reportFailure("Unexpected STEL storage worker failure");
        std::terminate();
    }
    return 0;
}
void Worker::processIO(uint32_t events)
{
    if ((events & EPOLLOUT) != 0)
    {
        flush();
    }
    if ((events & EPOLLIN) != 0)
    {
        for (size_t count = 0; count < packetsPerLoopTurn; ++count)
        {
            Json response;
            FD fd;
            if (!receivePacket(channel, response, fd, MSG_DONTWAIT))
            {
                break;
            }
            const auto id = response.at("Id").get<uint64_t>();
            Result result{response.value("Value", Json{}),
                          response.value("Error", std::string{}),
                          response.value("Detail", std::string{})};
            if (id == 0)
            {
                if (initialized || !result ||
                    (fd.value >= 0) == config.externalExports)
                {
                    throw std::runtime_error(
                        result.detail.empty()
                            ? "STEL worker initialization failed"
                            : result.detail);
                }
                storeFence = fd.release();
                initialized = true;
                restartDelay = initialRestartDelay;
                if (ready)
                {
                    ready();
                }
            }
            else
            {
                const auto it = pending.find(id);
                if (it == pending.end())
                {
                    throw std::runtime_error("Unknown STEL worker result");
                }
                const bool expectsFd = it->second.expectsSnapshotFd &&
                                       static_cast<bool>(result);
                if ((fd.value >= 0) != expectsFd)
                {
                    throw std::runtime_error("Invalid STEL worker response FD");
                }
                result.snapshotFd = fd.value;
                auto callback = std::move(it->second.callback);
                pendingBytes -= it->second.bytes;
                pending.erase(it);
                callback(std::move(result));
            }
            if (channel < 0)
            {
                return;
            }
        }
    }
    if ((events & (EPOLLHUP | EPOLLERR)) != 0)
    {
        abortWorker();
    }
    else
    {
        if (initialized)
        {
            watchDeadline(
                pending.empty() ? 0 : pending.begin()->second.deadline);
        }
        watchEvents();
    }
}
void Worker::failPending()
{
    auto failed = std::move(pending);
    pending.clear();
    outgoing.clear();
    pendingBytes = 0;
    for (auto& [id, item] : failed)
    {
        (void)id;
        try
        {
            item.callback(
                {{},
                 "Unavailable",
                 "STEL storage completion unknown after worker loss"});
        }
        // Other callers still need to be notified if this one has gone away.
        // NOLINTNEXTLINE(bugprone-empty-catch)
        catch (...)
        {}
    }
}
void Worker::reportFailure(const std::string& detail) noexcept
{
    try
    {
        if (failed)
        {
            failed(detail);
        }
    }
    // Failure reporting must not throw from an sd-event callback.
    // NOLINTNEXTLINE(bugprone-empty-catch)
    catch (...)
    {}
}
void Worker::disconnect()
{
    const bool wasAvailable = initialized;
    initialized = false;
    (void)sd_event_source_set_enabled(deadlineSource, SD_EVENT_OFF);
    ioSource = sd_event_source_unref(ioSource);
    if (channel >= 0)
    {
        close(std::exchange(channel, -1));
    }
    if (storeFence >= 0)
    {
        close(std::exchange(storeFence, -1));
    }
    failPending();
    if (wasAvailable && stopped)
    {
        stopped();
    }
}
void Worker::abortWorker()
{
    // Keep child ownership until the asynchronous reaper observes exit. If a
    // kernel I/O wait delays exit, the old child still holds the store
    // fence and a replacement cannot race it.
    if (child > 0)
    {
        (void)kill(child, SIGKILL);
    }
    disconnect();
}
void Worker::deferRestart()
{
    nextStart = std::chrono::steady_clock::now() + restartDelay;
    restartDelay = std::min(restartDelay * 2, maxRestartDelay);
}
int Worker::deadlineCallback(sd_event_source*, uint64_t, void* context)
{
    auto& self = *static_cast<Worker*>(context);
    self.reportFailure(self.initialized ? "STEL storage request timed out"
                                        : "STEL storage startup timed out");
    self.abortWorker();
    return 0;
}
void Worker::watchDeadline(uint64_t deadline)
{
    if (deadline != 0)
    {
        const auto rc = sd_event_source_set_time(deadlineSource, deadline);
        if (rc < 0)
        {
            throw std::system_error(-rc, std::generic_category(),
                                    "STEL worker deadline");
        }
    }
    const auto rc = sd_event_source_set_enabled(
        deadlineSource, deadline == 0 ? SD_EVENT_OFF : SD_EVENT_ONESHOT);
    if (rc < 0)
    {
        throw std::system_error(-rc, std::generic_category(),
                                "STEL worker deadline enable");
    }
}
int Worker::childCallback(sd_event_source*, const siginfo_t*, void* context)
{
    auto& self = *static_cast<Worker*>(context);
    // Consume already-durable replies before reporting any remaining work as
    // unknown. Processing remains bounded to the normal callback batch size.
    try
    {
        if (self.channel >= 0)
        {
            self.processIO(EPOLLIN);
        }
    }
    catch (const std::exception& error)
    {
        self.reportFailure(error.what());
    }
    catch (...)
    {
        self.reportFailure("Unexpected STEL storage worker failure");
        std::terminate();
    }
    self.disconnect();
    self.child = -1;
    self.childSource = sd_event_source_unref(self.childSource);
    self.deferRestart();
    return 0;
}
int Worker::reapCallback(sd_event_source*, uint64_t, void* context)
{
    auto& self = *static_cast<Worker*>(context);
    if (self.child <= 0)
    {
        return 0;
    }
    const auto failReaper = [&](int error, const std::string& detail) {
        self.reportFailure(detail);
        // A negative sd-event callback only disables its source. Explicitly
        // exit the loop when no child watcher can be scheduled any longer.
        const auto exitRc = sd_event_exit(self.event, EXIT_FAILURE);
        return exitRc < 0 ? exitRc : -error;
    };
    const auto result = waitpid(self.child, nullptr, WNOHANG);
    if (result == self.child || (result < 0 && errno == ECHILD))
    {
        self.child = -1;
        self.deferRestart();
        return 0;
    }
    if (result < 0 && errno != EINTR)
    {
        const auto error = errno;
        return failReaper(error, "STEL fallback worker reap failed");
    }
    try
    {
        self.armReaper();
    }
    catch (const std::system_error& error)
    {
        return failReaper(error.code().value(), error.what());
    }
    catch (...)
    {
        return failReaper(EIO, "STEL fallback reaper scheduling failed");
    }
    return 0;
}
void Worker::armReaper()
{
    constexpr uint64_t reaperDelayUsec = 100000;
    uint64_t now = 0;
    const auto nowRc = sd_event_now(event, CLOCK_MONOTONIC, &now);
    if (nowRc < 0)
    {
        throw std::system_error(-nowRc, std::generic_category(),
                                "STEL reaper clock");
    }
    if (now > std::numeric_limits<uint64_t>::max() - reaperDelayUsec)
    {
        throw std::system_error(EOVERFLOW, std::generic_category(),
                                "STEL reaper deadline");
    }
    const auto timeRc =
        sd_event_source_set_time(reapSource, now + reaperDelayUsec);
    if (timeRc < 0)
    {
        throw std::system_error(-timeRc, std::generic_category(),
                                "STEL reaper deadline");
    }
    const auto enableRc =
        sd_event_source_set_enabled(reapSource, SD_EVENT_ONESHOT);
    if (enableRc < 0)
    {
        throw std::system_error(-enableRc, std::generic_category(),
                                "STEL reaper enable");
    }
}
void prepareArchiveChild(int fence)
{
    closeInherited(fence);
    // The codec exec also fences restart recovery until the final writer or
    // reader FD closes, even if both the manager and storage worker exit.
    check(fcntl(fence, F_SETFD, 0), "STEL inherited codec fence");
}

void Worker::closeChannelInChild() const
{
    prepareArchiveChild(storeFence);
}
} // namespace nsm::stel
