// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "stel-config.h"

#include "stel_worker.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <com/nvidia/STEL/Archive/common.hpp>
#include <com/nvidia/STEL/common.hpp>
#include <sdbusplus/bus.hpp>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
namespace fs = std::filesystem;
using STEL = sdbusplus::common::com::nvidia::STEL;
using Archive = sdbusplus::common::com::nvidia::stel::Archive;
using nsm::stel::loadSnapshotSegments;
using nsm::stel::Snapshot;
using nsm::stel::snapshotManifestName;
using nsm::stel::Store;
using nsm::stel::Worker;
constexpr uint64_t bytesPerKiB = 1024;
constexpr sdbusplus::SdBusDuration snapshotTimeout{std::chrono::seconds(30)};
// Includes snapshot preparation, waiting for the compression lock, and
// running zstd. The PDC System Dump task itself has a one-hour timeout.
constexpr unsigned exportTimeoutSeconds = 35 * 60;

static void check(int result, const char* operation)
{
    if (result < 0)
    {
        throw std::system_error(errno, std::generic_category(), operation);
    }
}

class FileDescriptor
{
  public:
    explicit FileDescriptor(
        int fd, const char* operation = "open STEL output directory") : fd(fd)
    {
        check(fd, operation);
    }
    ~FileDescriptor()
    {
        close(fd);
    }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;

    const int fd;
};

static struct statx directoryStatus(int dirFd, const char* name, int flags)
{
    constexpr unsigned fields = STATX_TYPE | STATX_INO | STATX_MNT_ID;
    struct statx status{};
    check(statx(dirFd, name, flags, fields, &status), "stat STEL directory");
    if (!S_ISDIR(status.stx_mode) || (status.stx_mask & fields) != fields)
    {
        throw std::runtime_error("STEL output is not a visible directory");
    }
    return status;
}

static bool sameDevice(const struct statx& first, const struct statx& second)
{
    return first.stx_dev_major == second.stx_dev_major &&
           first.stx_dev_minor == second.stx_dev_minor;
}

static bool sameDirectory(const struct statx& first, const struct statx& second)
{
    return sameDevice(first, second) && first.stx_ino == second.stx_ino &&
           first.stx_mnt_id == second.stx_mnt_id;
}

static struct statx mountedDirectory(const fs::path& mount)
{
    const auto destination = directoryStatus(AT_FDCWD, mount.c_str(),
                                             AT_SYMLINK_NOFOLLOW);
    const auto parent = directoryStatus(AT_FDCWD, mount.parent_path().c_str(),
                                        0);
    if (sameDevice(destination, parent))
    {
        throw std::runtime_error("STEL output filesystem is not mounted");
    }
    return destination;
}

static FileDescriptor openOutputDirectory(const fs::path& directory,
                                          const struct statx& mount)
{
    constexpr int flags = O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW;
    const FileDescriptor parent(open(directory.parent_path().c_str(), flags));
    if (!sameDevice(mount, directoryStatus(parent.fd, "", AT_EMPTY_PATH)))
    {
        throw std::runtime_error("STEL output directory is outside its mount");
    }
    const auto name = directory.filename();
    if (mkdirat(parent.fd, name.c_str(), 0700) < 0 && errno != EEXIST)
    {
        check(-1, "create STEL output directory");
    }
    return FileDescriptor(openat(parent.fd, name.c_str(), flags));
}

static Snapshot openSnapshot(int directory, uint64_t maxBytes)
{
    const FileDescriptor manifest(
        openat(directory, snapshotManifestName,
               O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK),
        "open STEL snapshot manifest");
    struct stat status{};
    check(fstat(manifest.fd, &status), "stat STEL snapshot manifest");
    if (!S_ISREG(status.st_mode) || status.st_size <= 0 ||
        static_cast<uint64_t>(status.st_size) > Worker::maxFrameBytes)
    {
        throw std::runtime_error("Invalid STEL snapshot manifest size");
    }
    std::string text(static_cast<size_t>(status.st_size), '\0');
    for (size_t offset = 0; offset < text.size();)
    {
        const auto bytes = read(manifest.fd, text.data() + offset,
                                text.size() - offset);
        if (bytes < 0 && errno == EINTR)
        {
            continue;
        }
        check(static_cast<int>(bytes), "read STEL snapshot manifest");
        if (bytes == 0)
        {
            throw std::runtime_error("Incomplete STEL snapshot manifest");
        }
        offset += static_cast<size_t>(bytes);
    }
    const auto directoryPath = fs::path("/proc/self/fd") /
                               std::to_string(directory);
    Snapshot snapshot{directoryPath, {}, {}, std::move(text), maxBytes};
    loadSnapshotSegments(snapshot);
    return snapshot;
}

static uint64_t parsePositive(std::string_view input, const char* field)
{
    uint64_t value = 0;
    const auto end = input.data() + input.size();
    const auto [next, error] = std::from_chars(input.data(), end, value);
    if (error != std::errc{} || next != end || value == 0)
    {
        throw std::invalid_argument(field);
    }
    return value;
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        sigset_t stopSignals{};
        sigemptyset(&stopSignals);
        sigaddset(&stopSignals, SIGTERM);
        sigaddset(&stopSignals, SIGALRM);
        struct sigaction terminate{};
        sigemptyset(&terminate.sa_mask);
        terminate.sa_handler = SIG_DFL;
        check(sigaction(SIGTERM, &terminate, nullptr), "set STEL stop action");
        check(sigaction(SIGALRM, &terminate, nullptr),
              "set STEL timeout action");
        check(sigprocmask(SIG_UNBLOCK, &stopSignals, nullptr),
              "unblock STEL stop signals");
        alarm(exportTimeoutSeconds);

        fs::path directory;
        fs::path mount = STEL_DUMP_REQUIRED_MOUNT;
        uint64_t id = 0;
        uint64_t limitKiB = STEL_DUMP_MAX_SIZE;
        for (int option; (option = getopt(argc, argv, ":p:m:i:s:")) != -1;)
        {
            switch (option)
            {
                case 'p':
                    directory = optarg;
                    break;
                case 'm':
                    mount = optarg;
                    break;
                case 'i':
                    id = parsePositive(optarg, "invalid dump ID");
                    break;
                case 's':
                    limitKiB = std::min<uint64_t>(
                        STEL_DUMP_MAX_SIZE,
                        parsePositive(optarg, "invalid archive limit"));
                    break;
                default:
                    throw std::invalid_argument("invalid argument");
            }
        }
        if (optind != argc || !directory.is_absolute() ||
            directory != directory.lexically_normal() || !mount.is_absolute() ||
            mount == "/" || mount != mount.lexically_normal() || id == 0 ||
            id > std::numeric_limits<uint32_t>::max() ||
            directory.filename() != std::to_string(id))
        {
            throw std::invalid_argument(
                "expected -p <absolute entry directory> -i <dump ID> "
                "[-s <lower limit KiB>] [-m <required output mount>]");
        }
        const uint64_t maxBytes = limitKiB * bytesPerKiB;
        const auto epoch = std::time(nullptr);
        if (epoch < 0)
        {
            throw std::runtime_error("could not read archive timestamp");
        }

        const auto initialMount = mountedDirectory(mount);
        const auto output = openOutputDirectory(directory, initialMount);
        const auto initialOutput = directoryStatus(output.fd, "",
                                                   AT_EMPTY_PATH);
        const auto verifyDestination = [&] {
            if (!sameDevice(initialMount, initialOutput) ||
                !sameDirectory(initialMount, mountedDirectory(mount)) ||
                !sameDirectory(initialOutput,
                               directoryStatus(AT_FDCWD, directory.c_str(),
                                               AT_SYMLINK_NOFOLLOW)))
            {
                throw std::runtime_error(
                    "STEL output mount or directory changed");
            }
        };
        verifyDestination();

        // Keep this private connection open until the archive is published.
        // The recorder releases the pinned snapshot when its owner leaves.
        auto bus = sdbusplus::bus::new_system();
        const auto collectorPath = std::string(STEL::namespace_path::value) +
                                   "/" + STEL::namespace_path::collector;
        auto request = bus.new_method_call(STEL::default_service,
                                           collectorPath.c_str(),
                                           Archive::interface, "OpenSnapshot");
        request.append(static_cast<uint32_t>(id));
        auto reply = bus.call(request, snapshotTimeout);
        sdbusplus::message::unix_fd directoryFd{-1};
        reply.read(directoryFd);
        const auto* sender = sd_bus_message_get_sender(reply.get());
        if (sender == nullptr)
        {
            throw std::runtime_error("Missing STEL snapshot owner");
        }
        const std::string snapshotOwner(sender);
        const auto verifySnapshot = [&] {
            struct stat status{};
            check(fstat(directoryFd, &status), "stat STEL snapshot");
            if (status.st_nlink == 0)
            {
                throw std::runtime_error("STEL snapshot was released");
            }
            auto ownerQuery = bus.new_method_call(
                "org.freedesktop.DBus", "/org/freedesktop/DBus",
                "org.freedesktop.DBus", "GetNameOwner");
            ownerQuery.append(STEL::default_service);
            std::string owner;
            bus.call(ownerQuery, snapshotTimeout).read(owner);
            if (owner != snapshotOwner)
            {
                throw std::runtime_error("STEL recorder restarted");
            }
        };
        const auto snapshot = openSnapshot(directoryFd, maxBytes);

        verifyDestination();
        // An interrupted compressor or collector leaves no named partial.
        const FileDescriptor temporary(
            openat(output.fd, ".", O_TMPFILE | O_RDWR | O_CLOEXEC, 0600),
            "create unnamed STEL archive");
        // The writer syncs the completed archive before returning.
        Store::writeArchive(snapshot, temporary.fd);

        const auto filename = "obmcdump_" + std::to_string(id) + "_" +
                              std::to_string(epoch) + ".stel.tar.zst";
        const auto staging = "." + filename + ".tmp";
        const auto source = "/proc/self/fd/" + std::to_string(temporary.fd);
        verifyDestination();
        // Link only the finished file. PDC ignores the hidden name and
        // discovers the archive through IN_MOVED_TO at the final rename.
        check(sigprocmask(SIG_BLOCK, &stopSignals, nullptr),
              "protect STEL publication");
        check(linkat(AT_FDCWD, source.c_str(), output.fd, staging.c_str(),
                     AT_SYMLINK_FOLLOW),
              "stage completed STEL archive");
        try
        {
            check(fsync(output.fd), "sync STEL staging directory");
            verifyDestination();
            verifySnapshot();
            sigset_t pending{};
            check(sigpending(&pending), "check STEL cancellation");
            if (sigismember(&pending, SIGTERM) == 1 ||
                sigismember(&pending, SIGALRM) == 1)
            {
                throw std::runtime_error("STEL export interrupted");
            }
            check(renameat2(output.fd, staging.c_str(), output.fd,
                            filename.c_str(), RENAME_NOREPLACE),
                  "publish STEL archive");
        }
        catch (...)
        {
            if (unlinkat(output.fd, staging.c_str(), 0) < 0 ||
                fsync(output.fd) < 0)
            {
                std::fprintf(stderr, "STEL archive rollback failed: %s\n",
                             std::strerror(errno));
            }
            throw;
        }
        // PDC can already serve the final archive. Do not revoke it if
        // syncing the committed directory entry fails.
        if (fsync(output.fd) < 0)
        {
            std::fprintf(stderr, "Could not sync published STEL archive: %s\n",
                         std::strerror(errno));
        }
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "STEL export failed: %s\n", error.what());
        return EXIT_FAILURE;
    }
}
