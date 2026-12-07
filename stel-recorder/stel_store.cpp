// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#include "stel_store.hpp"

#include "stel_store_internal.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

#include <boost/crc.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <set>
#include <sstream>
#include <system_error>
#include <thread>
#include <utility>

namespace nsm::stel
{
namespace fs = std::filesystem;
namespace
{
constexpr size_t frameHeaderSize = 28;
constexpr size_t frameChecksumOffset = frameHeaderSize - sizeof(uint32_t);
constexpr uint64_t allocationUnit = 4096;
constexpr uint64_t controlReserve = 64ULL * 1024;
constexpr auto reclaimTimeout = std::chrono::seconds(5);
constexpr auto reclaimRetryDelay = std::chrono::seconds(5);
constexpr auto reclaimPollInterval = std::chrono::milliseconds(10);
constexpr std::array<uint8_t, 8> magic{'S', 'T', 'E', 'L', 'R', 'E', 'C', '1'};

static void encodeInteger(std::vector<uint8_t>& out, uint64_t value,
                          size_t bytes)
{
    for (size_t n = bytes; n != 0; --n)
    {
        out.push_back(static_cast<uint8_t>(value >> ((n - 1) * 8)));
    }
}

static uint64_t decodeInteger(const uint8_t* bytes, size_t count)
{
    uint64_t result = 0;
    for (size_t i = 0; i < count; ++i)
    {
        result = (result << 8) | bytes[i];
    }
    return result;
}

static uint32_t checksum(const uint8_t* header,
                         const std::vector<uint8_t>& body)
{
    boost::crc_32_type crc;
    crc.process_bytes(header, frameChecksumOffset);
    crc.process_bytes(body.data(), body.size());
    return crc.checksum();
}

class SegmentCorruption : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

} // namespace

namespace detail
{
void checked(int result, const char* operation)
{
    if (result < 0)
    {
        throw std::system_error(errno, std::generic_category(), operation);
    }
}

void syncDirectory(const fs::path& path)
{
    FD fd(open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    checked(fsync(fd.value), "STEL directory sync");
}

uint64_t roundUp(uint64_t value, uint64_t unit)
{
    if (value > std::numeric_limits<uint64_t>::max() - unit)
    {
        throw QuotaError("STEL size overflow");
    }
    return ((value + unit - 1) / unit) * unit;
}

uint64_t unsignedField(const nlohmann::json& object, const char* key)
{
    const auto& value = object.at(key);
    if (!value.is_number_unsigned())
    {
        throw SegmentCorruption("Invalid STEL unsigned metadata");
    }
    return value.get<uint64_t>();
}

void addSize(uint64_t& size, uint64_t added)
{
    if (added > std::numeric_limits<uint64_t>::max() - size)
    {
        throw QuotaError("STEL size overflow");
    }
    size += added;
}

std::span<const uint8_t> nativeData(const Record& record)
{
    const auto offset = unsignedField(record.metadata, "STEL_NATIVE_OFFSET");
    if (offset > record.wire.size() ||
        unsignedField(record.metadata, "STEL_NATIVE_LENGTH") !=
            record.wire.size() - offset)
    {
        throw SegmentCorruption("Invalid STEL payload boundaries");
    }
    return std::span(record.wire).subspan(static_cast<size_t>(offset));
}

nlohmann::json exportMetadata(const Record& record)
{
    const auto headerBytes = record.wire.size() - nativeData(record).size();
    if (unsignedField(record.metadata, "StorageId") != record.id ||
        record.metadata.contains("Offset") ||
        record.metadata.contains("HeaderHex") ||
        record.metadata.contains("NativeFile") ||
        record.metadata.contains("NativeCRC32"))
    {
        throw SegmentCorruption("Invalid STEL export metadata");
    }
    constexpr char digits[] = "0123456789abcdef";
    std::string header;
    header.reserve(2 * headerBytes);
    for (const auto byte : std::span(record.wire).first(headerBytes))
    {
        header.push_back(digits[byte >> 4]);
        header.push_back(digits[byte & 0xf]);
    }
    auto metadata = record.metadata;
    metadata["HeaderHex"] = header;
    return metadata;
}

Scan scan(std::istream& input, std::optional<uint64_t> length,
          std::vector<Record>* records,
          const std::function<void(const Record&)>& visitor, bool accountExport)
{
    Scan result;
    std::array<uint8_t, frameHeaderSize> header{};
    for (;;)
    {
        if (length && result.validBytes == *length)
        {
            break;
        }
        if (length && *length - result.validBytes < header.size())
        {
            result.partial = true;
            break;
        }
        input.read(reinterpret_cast<char*>(header.data()), header.size());
        auto count = input.gcount();
        if (input.bad() || (input.fail() && !input.eof()))
        {
            throw std::runtime_error("STEL segment header read failed");
        }
        if (count == 0 && input.eof())
        {
            break;
        }
        if (count != static_cast<std::streamsize>(header.size()))
        {
            result.partial = true;
            break;
        }
        if (!std::equal(magic.begin(), magic.end(), header.begin()))
        {
            throw SegmentCorruption("Invalid STEL segment magic");
        }
        const auto metadataLength = decodeInteger(header.data() + 8, 4);
        const auto wireLength = decodeInteger(header.data() + 12, 4);
        auto id = decodeInteger(header.data() + 16, 8);
        if (metadataLength > maxMetadataBytes || wireLength == 0 ||
            wireLength > maxWireBytes || id == 0 || id <= result.lastId)
        {
            throw SegmentCorruption("Invalid STEL frame length or identity");
        }
        const auto metadataSize = static_cast<size_t>(metadataLength);
        const auto wireSize = static_cast<size_t>(wireLength);
        std::vector<uint8_t> body(metadataSize + wireSize);
        if (length && body.size() > *length - result.validBytes - header.size())
        {
            result.partial = true;
            break;
        }
        input.read(reinterpret_cast<char*>(body.data()),
                   static_cast<std::streamsize>(body.size()));
        if (input.bad() || (input.fail() && !input.eof()))
        {
            throw std::runtime_error("STEL segment body read failed");
        }
        if (input.gcount() != static_cast<std::streamsize>(body.size()))
        {
            result.partial = true;
            break;
        }
        if (checksum(header.data(), body) !=
            decodeInteger(header.data() + frameChecksumOffset,
                          sizeof(uint32_t)))
        {
            throw SegmentCorruption("STEL frame checksum mismatch");
        }
        const auto metadataEnd =
            body.begin() + static_cast<std::ptrdiff_t>(metadataSize);
        auto metadata = nlohmann::json::parse(body.begin(), metadataEnd);
        if (metadata.at("StorageId").get<uint64_t>() != id)
        {
            throw SegmentCorruption("STEL frame identity mismatch");
        }
        Record record{id, std::move(metadata), {metadataEnd, body.end()}};
        if (accountExport)
        {
            (void)exportMetadata(record);
            addSize(result.metadataBytes, metadataSize);
            addSize(result.nativeBytes, nativeData(record).size());
        }
        ++result.records;
        if (visitor)
        {
            visitor(record);
        }
        if (records != nullptr)
        {
            records->push_back(std::move(record));
        }
        if (result.firstId == 0)
        {
            result.firstId = id;
        }
        result.lastId = id;
        result.validBytes += frameHeaderSize + body.size();
    }
    return result;
}

Scan scan(const fs::path& path, std::vector<Record>* records,
          const std::function<void(const Record&)>& visitor, bool accountExport)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot read STEL segment");
    }
    return scan(input, std::nullopt, records, visitor, accountExport);
}

} // namespace detail

using detail::addSize;
using detail::checked;
using detail::FD;
using detail::maxMetadataBytes;
using detail::maxMetadataFields;
using detail::maxWireBytes;
using detail::roundUp;
using detail::scan;
using detail::Scan;
using detail::syncDirectory;
using detail::unsignedField;

namespace
{
static void writeAll(int fd, const void* bytes, size_t length)
{
    const auto* data = static_cast<const uint8_t*>(bytes);
    while (length != 0)
    {
        auto count = write(fd, data, length);
        if (count < 0 && errno == EINTR)
        {
            continue;
        }
        if (count <= 0)
        {
            throw std::system_error(count == 0 ? EIO : errno,
                                    std::generic_category(), "STEL write");
        }
        data += count;
        length -= static_cast<size_t>(count);
    }
}

static void writeSequence(const fs::path& directory, uint64_t id)
{
    const auto cursor = directory / ".sequence.tmp";
    FD sequence(
        open(cursor.c_str(),
             O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600));
    const auto value = std::to_string(id) + "\n";
    writeAll(sequence.value, value.data(), value.size());
    checked(fdatasync(sequence.value), "STEL sequence sync");
    fs::rename(cursor, directory / ".sequence");
    syncDirectory(directory);
}

static uint64_t readSequence(const fs::path& path)
{
    if (!fs::exists(path))
    {
        return 0;
    }
    std::ifstream sequence(path);
    std::string value;
    uint64_t id = 0;
    sequence >> std::setw(21) >> value;
    const auto [end, error] =
        std::from_chars(value.data(), value.data() + value.size(), id);
    sequence >> std::ws;
    if (error != std::errc{} || end != value.data() + value.size() || id == 0 ||
        sequence.bad() || !sequence.eof())
    {
        throw std::runtime_error("Invalid STEL storage identity cursor");
    }
    return id;
}

static bool isSegmentName(const std::string& name)
{
    return name.size() == 25 && name.ends_with(".stel") &&
           name.find_first_not_of("0123456789") == 20;
}

static uint64_t requiredMountId(const fs::path& path)
{
    std::ifstream mounts("/proc/self/mountinfo");
    std::string line;
    while (std::getline(mounts, line))
    {
        std::istringstream fields(line);
        uint64_t id = 0;
        std::string parent;
        std::string device;
        std::string root;
        std::string mount;
        if (fields >> id >> parent >> device >> root >> mount &&
            mount == path.string())
        {
            return id;
        }
    }
    throw std::runtime_error("Required STEL eMMC mount is unavailable");
}

static struct statx entryStatus(int directory, const char* name, int flags = 0)
{
    struct statx status{};
    checked(statx(directory, name,
                  flags | AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT,
                  STATX_TYPE | STATX_INO | STATX_MNT_ID, &status),
            "STEL storage stat");
    if ((status.stx_mask & STATX_MNT_ID) == 0)
    {
        throw std::runtime_error("STEL storage mount identity unavailable");
    }
    return status;
}

static uint64_t blocks(const fs::path& path)
{
    struct stat st{};
    if (lstat(path.c_str(), &st) != 0)
    {
        throw std::system_error(errno, std::generic_category(), "STEL stat");
    }
    if (S_ISLNK(st.st_mode))
    {
        throw std::runtime_error("STEL storage must not contain symlinks");
    }
    return static_cast<uint64_t>(st.st_blocks) * 512;
}

static void ensurePrivateDirectory(const fs::path& path)
{
    fs::create_directories(path);
    if (fs::is_symlink(fs::symlink_status(path)))
    {
        throw std::runtime_error("STEL directory is a symlink");
    }
    checked(chmod(path.c_str(), 0700), "STEL directory permissions");
}

// A reclaim supervisor is the process-group leader. Its PID remains an
// unreaped child of the worker until the worker has killed that entire group.
// No helper or foreground utility may detach or create another process group.
volatile sig_atomic_t reclaimGroup = 0;
[[noreturn]] static void stopReclaimGroup(int)
{
    if (reclaimGroup > 0)
    {
        (void)kill(-reclaimGroup, SIGKILL);
    }
    _exit(EXIT_FAILURE);
}

[[noreturn]] static void superviseReclaim(int channel, const fs::path& helper,
                                   const std::string& argument, pid_t parent)
{
    if (setpgid(0, 0) != 0)
    {
        _exit(EXIT_FAILURE);
    }
    reclaimGroup = getpid();
    struct sigaction action{};
    action.sa_handler = stopReclaimGroup;
    sigemptyset(&action.sa_mask);
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);
    if (sigaction(SIGTERM, &action, nullptr) != 0 ||
        sigprocmask(SIG_UNBLOCK, &signals, nullptr) != 0 ||
        prctl(PR_SET_PDEATHSIG, SIGTERM) != 0)
    {
        _exit(EXIT_FAILURE);
    }
    // Death before PR_SET_PDEATHSIG is not signaled. Never launch the helper
    // when the worker is already gone.
    if (getppid() != parent)
    {
        stopReclaimGroup(0);
    }
    const auto supervisor = getpid();
    const auto child = fork();
    if (child < 0)
    {
        stopReclaimGroup(0);
    }
    if (child == 0)
    {
        close(channel);
        const struct rlimit core{0, 0};
        if (prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || getppid() != supervisor ||
            setrlimit(RLIMIT_CORE, &core) != 0)
        {
            _exit(EXIT_FAILURE);
        }
        execl(helper.c_str(), helper.c_str(), argument.c_str(), nullptr);
        _exit(EXIT_FAILURE);
    }
    int result = 1;
    const auto deadline =
        std::chrono::steady_clock::now() + reclaimTimeout;
    for (;;)
    {
        siginfo_t status{};
        // Do not reap any child before the group signal. The supervisor's own
        // PID is also pinned by the worker throughout this operation.
        if (waitid(P_PID, child, &status, WEXITED | WNOHANG | WNOWAIT) == 0 &&
            status.si_pid == child)
        {
            result =
                status.si_code == CLD_EXITED && status.si_status == 0 ? 0 : 1;
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            break;
        }
        std::this_thread::sleep_for(reclaimPollInterval);
    }
    // This is only a candidate result. The worker kills and reaps every group
    // member before using it or checking filesystem capacity.
    (void)send(channel, &result, sizeof(result), MSG_NOSIGNAL);
    stopReclaimGroup(0);
}

static void reclaimTelemetry(const fs::path& helper, uint64_t target)
{
    const auto argument = std::to_string(target);
    int priorSubreaper = 0;
    checked(prctl(PR_GET_CHILD_SUBREAPER, &priorSubreaper),
            "STEL reclaim subreaper query");
    checked(prctl(PR_SET_CHILD_SUBREAPER, 1), "STEL reclaim subreaper");
    struct RestoreSubreaper
    {
        explicit RestoreSubreaper(int previous) : previous(previous) {}
        RestoreSubreaper(const RestoreSubreaper&) = delete;
        RestoreSubreaper& operator=(const RestoreSubreaper&) = delete;
        RestoreSubreaper(RestoreSubreaper&&) = delete;
        RestoreSubreaper& operator=(RestoreSubreaper&&) = delete;

        int previous;
        ~RestoreSubreaper()
        {
            (void)prctl(PR_SET_CHILD_SUBREAPER, previous);
        }
    } restore{priorSubreaper};
    std::array<int, 2> sockets{};
    checked(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK,
                       0, sockets.data()),
            "STEL telemetry reclaim channel");
    FD channel(sockets[0]);
    FD peer(sockets[1]);
    const auto parent = getpid();
    const auto supervisor = fork();
    checked(supervisor, "STEL telemetry reclaim fork");
    if (supervisor == 0)
    {
        close(channel.value);
        superviseReclaim(peer.value, helper, argument, parent);
    }
    close(peer.value);
    peer.value = -1;
    (void)setpgid(supervisor, supervisor);
    const auto deadline =
        std::chrono::steady_clock::now() + reclaimTimeout;
    int result = 1;
    for (;;)
    {
        const auto received =
            recv(channel.value, &result, sizeof(result), MSG_DONTWAIT);
        if (received == sizeof(result))
        {
            break;
        }
        result = 1;
        if (received >= 0 || (errno != EINTR && errno != EAGAIN) ||
            std::chrono::steady_clock::now() >= deadline)
        {
            break;
        }
        std::this_thread::sleep_for(reclaimPollInterval);
    }
    // Every outcome, including normal exit and supervisor SIGKILL, must fence
    // descendants. Never reap the supervisor before sending this group signal:
    // its pinned PID prevents an unrelated process group from reusing the ID.
    (void)kill(-supervisor, SIGKILL);
    (void)kill(supervisor, SIGKILL);
    for (;;)
    {
        const auto reaped = waitpid(-supervisor, nullptr, 0);
        if (reaped > 0 || (reaped < 0 && errno == EINTR))
        {
            continue;
        }
        if (reaped < 0 && errno == ECHILD)
        {
            break;
        }
        // Unknown/unkillable ownership is not a clean refusal or success. This
        // wait stays in the storage worker; the manager event loop is separate.
        std::this_thread::sleep_for(reclaimPollInterval);
    }
    // A setup failure may have exited before establishing the private group.
    while (waitpid(supervisor, nullptr, 0) < 0 && errno == EINTR)
    {}
    if (result != 0)
    {
        throw ReclaimError("STEL telemetry reclaim did not meet its target");
    }
}

static std::string segmentName(uint64_t id)
{
    std::ostringstream name;
    name << std::setw(20) << std::setfill('0') << id << ".stel";
    return name.str();
}

} // namespace

void Config::validate() const
{
    if (!path.is_absolute() || !requiredMount.is_absolute() ||
        requiredMount == "/" || path.lexically_normal() != path ||
        requiredMount.lexically_normal() != requiredMount ||
        !path.string().starts_with(requiredMount.string() + "/") ||
        segmentBytes < 32768 || segmentBytes > highWaterBytes ||
        highWaterBytes > historyBytes || historyBytes > totalBytes ||
        exportBytes > totalBytes || totalBytes < controlReserve ||
        totalBytes > (1ULL << 40) ||
        (!fdrTelemetryReclaimHelper.empty() &&
         (!fdrTelemetryReclaimHelper.is_absolute() ||
          fdrTelemetryReclaimHelper == "/" ||
          fdrTelemetryReclaimHelper.lexically_normal() !=
              fdrTelemetryReclaimHelper ||
          !path.string().starts_with(
              (requiredMount / "diagnostics").string() + "/"))))
    {
        throw std::invalid_argument("Invalid STEL storage configuration");
    }
}

Store::Store(Config config, std::string bootId) :
    config(std::move(config)), bootId(std::move(bootId))
{
    this->config.validate();
    if (this->bootId.empty())
    {
        throw std::runtime_error("HMC boot identity unavailable");
    }
    mountId = requiredMountId(this->config.requiredMount);
    checkMount();
    for (auto parent = this->config.path; parent != this->config.requiredMount;
         parent = parent.parent_path())
    {
        if (fs::is_symlink(fs::symlink_status(parent)))
        {
            throw std::runtime_error("STEL path must not traverse symlinks");
        }
    }
    reclaimTelemetryIfNeeded();
    std::unique_ptr<FD> initializationLease;
    if (!this->config.fdrTelemetryReclaimHelper.empty())
    {
        // Before the first .lock exists, a helper orphan can still hold FDR's
        // exclusive directory lease. Do not initialize a replacement store
        // until that lease is released, even if space has already returned.
        initializationLease = std::make_unique<FD>(
            open(this->config.requiredMount.c_str(),
                 O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
        checked(flock(initializationLease->value, LOCK_SH | LOCK_NB),
                "STEL FDR initialization lease");
    }
    ensurePrivateDirectory(this->config.path);
    lockFd = open((this->config.path / ".lock").c_str(),
                  O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    try
    {
        checked(lockFd, "STEL open lock");
        checked(flock(lockFd, LOCK_EX | LOCK_NB), "STEL store is in use");
        ensurePrivateDirectory(this->config.path / "resident");
        if (!this->config.externalExports)
        {
            ensurePrivateDirectory(this->config.path / "exports");
        }
        ensurePrivateDirectory(this->config.path / ".snapshots");
        checkMount();
        syncDirectory(this->config.path);
        syncDirectory(this->config.path.parent_path());
        (void)allocatedBytes();
        recover();
    }
    catch (...)
    {
        if (lockFd >= 0)
        {
            close(lockFd);
            lockFd = -1;
        }
        throw;
    }
}

Store::~Store()
{
    if (lockFd >= 0)
    {
        close(lockFd);
    }
}

void Store::checkMount() const
{
    // Reuse retirement's descriptor-relative walk. An existing mount point
    // alone does not prove the store still belongs to that same mount.
    if (requiredMountId(config.requiredMount) != mountId)
    {
        throw std::runtime_error("Required STEL eMMC mount changed");
    }
    FD directory(open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    for (const auto& component : config.requiredMount.relative_path())
    {
        FD next(openat(directory.value, component.c_str(),
                       O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
        std::swap(directory.value, next.value);
    }
    if (entryStatus(directory.value, "", AT_EMPTY_PATH).stx_mnt_id != mountId)
    {
        throw std::runtime_error("Required STEL eMMC mount changed");
    }
    for (const auto& component :
         config.path.lexically_relative(config.requiredMount))
    {
        const int nextFd =
            openat(directory.value, component.c_str(),
                   O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if (nextFd < 0 && errno == ENOENT)
        {
            return; // Construction will create only the missing suffix.
        }
        FD next(nextFd);
        if (entryStatus(next.value, "", AT_EMPTY_PATH).stx_mnt_id != mountId)
        {
            throw std::runtime_error("STEL store crosses another mount");
        }
        std::swap(directory.value, next.value);
    }
    for (const char* child :
         {"resident", "exports", ".snapshots", ".quarantine"})
    {
        if (config.externalExports && std::strcmp(child, "exports") == 0)
        {
            continue;
        }
        const int nextFd =
            openat(directory.value, child,
                   O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if (nextFd < 0 && errno == ENOENT)
        {
            continue;
        }
        FD next(nextFd);
        if (entryStatus(next.value, "", AT_EMPTY_PATH).stx_mnt_id != mountId)
        {
            throw std::runtime_error(
                "STEL storage directory crosses another mount");
        }
    }
}

void Store::reclaimTelemetryIfNeeded(std::optional<uint64_t> physical)
{
    if (config.fdrTelemetryReclaimHelper.empty())
    {
        return;
    }
    checkMount();
    const auto total = config.externalExports ? config.historyBytes
                                              : config.totalBytes;
    const auto available = [this, total]() {
        struct statvfs space{};
        checked(statvfs(config.requiredMount.c_str(), &space),
                "STEL telemetry reclaim filesystem space");
        if (space.f_frsize == 0 || space.f_blocks == 0 ||
            space.f_bavail > space.f_blocks ||
            space.f_blocks >
                std::numeric_limits<uint64_t>::max() / space.f_frsize)
        {
            throw ReclaimError("Invalid STEL filesystem capacity");
        }
        const auto capacity =
            static_cast<uint64_t>(space.f_blocks) * space.f_frsize;
        // Existing STEL blocks reduce the remaining free-space target, not
        // the complete configured footprint. Never delete FDR telemetry for
        // a policy that cannot fit even if every other file were removed.
        if (total > capacity ||
            config.filesystemReserveBytes > capacity - total)
        {
            throw ReclaimError(
                "STEL storage policy exceeds filesystem capacity");
        }
        return static_cast<uint64_t>(space.f_bavail) * space.f_frsize;
    };
    const auto free = available();
    if (free >= total + config.filesystemReserveBytes)
    {
        return;
    }
    // Initialization may need reclamation before the store exists. A running
    // operation already measured physical usage for its admission check.
    if (!physical)
    {
        physical = fs::exists(config.path) ? allocatedBytes() : 0;
    }
    const auto remaining =
        total - std::min(total, *physical);
    const auto target = remaining + config.filesystemReserveBytes;
    if (free >= target)
    {
        return;
    }
    if (std::chrono::steady_clock::now() < nextTelemetryReclaim)
    {
        throw ReclaimError(
            "STEL telemetry reclaim retry delayed after failure");
    }
    try
    {
        reclaimTelemetry(config.fdrTelemetryReclaimHelper, target);
        checkMount();
        if (available() < target)
        {
            throw ReclaimError(
                "STEL telemetry reclaim left insufficient space");
        }
    }
    catch (...)
    {
        nextTelemetryReclaim =
            std::chrono::steady_clock::now() + reclaimRetryDelay;
        throw;
    }
}

void Store::recover()
{
    const auto resident = config.path / "resident";
    const auto quarantine = config.path / ".quarantine";
    const auto saved = readSequence(config.path / ".sequence");
    if (saved == 0 && fs::exists(quarantine) && !fs::is_empty(quarantine))
    {
        throw std::runtime_error("Missing STEL cursor for quarantined history");
    }

    // External snapshots end on recorder restart. Internal archive children
    // hold the store lock until they finish, so their links can also be
    // cleaned once the store is reopened.
    for (const auto& entry : fs::directory_iterator(config.path / ".snapshots"))
    {
        if (fs::is_directory(entry.symlink_status()) &&
            entry.path().filename().string().find_first_not_of("0123456789") ==
                std::string::npos)
        {
            fs::remove_all(entry.path());
        }
    }
    for (const auto& entry : fs::directory_iterator(resident))
    {
        const auto name = entry.path().filename().string();
        if (!isSegmentName(name) ||
            !fs::is_regular_file(entry.symlink_status()))
        {
            throw std::runtime_error("Unexpected file in STEL resident store");
        }
        segments.emplace(std::stoull(name.substr(0, 20)), entry.path());
    }
    std::vector<std::pair<fs::path, std::string>> corrupt;
    for (auto it = segments.begin(); it != segments.end();)
    {
        const auto& [firstId, path] = *it;
        Scan result;
        uint64_t verifiedId = 0;
        std::string reason;
        try
        {
            result = scan(path, nullptr, [&verifiedId](const Record& record) {
                verifiedId = record.id;
            });
            if (result.partial && std::next(it) != segments.end())
            {
                throw SegmentCorruption("Incomplete sealed STEL segment");
            }
        }
        catch (const SegmentCorruption& e)
        {
            reason = e.what();
        }
        catch (const nlohmann::json::exception&)
        {
            reason = "Invalid STEL segment metadata";
        }
        if (!reason.empty())
        {
            // The fsynced sequence covers acknowledged IDs even when their
            // frames can no longer be read. Never invent IDs from bad bytes.
            if (saved == 0 || saved < firstId)
            {
                throw std::runtime_error(
                    "STEL corruption without a safe cursor");
            }
            lastId = std::max(lastId, verifiedId);
            corrupt.emplace_back(path.filename(), std::move(reason));
            it = segments.erase(it);
            continue;
        }
        if (result.partial)
        {
            FD fd(open(path.c_str(), O_WRONLY | O_CLOEXEC | O_NOFOLLOW));
            checked(ftruncate(fd.value, static_cast<off_t>(result.validBytes)),
                    "STEL truncate incomplete tail");
            checked(fdatasync(fd.value), "STEL recovery sync");
        }
        if (result.lastId != 0 &&
            (firstId > result.lastId || firstId <= lastId))
        {
            throw std::runtime_error("Overlapping STEL segment identities");
        }
        lastId = std::max(lastId, result.lastId);
        segmentSizes[firstId] = {result.lastId, result.records,
                                 result.metadataBytes, result.nativeBytes};
        ++it;
    }
    lastId = std::max(lastId, saved);
    if (!corrupt.empty())
    {
        // The storage lease fences previous archive writers. Rename within
        // the pinned mount, preserving bytes and refusing to replace evidence.
        checkMount();
        // A previous cursor write could have failed after a frame was
        // persisted. Keep IDs verified before the corruption across a crash
        // after the affected file leaves the resident history.
        if (lastId > saved)
        {
            writeSequence(config.path, lastId);
        }
        ensurePrivateDirectory(quarantine);
        syncDirectory(config.path);
        FD source(open(resident.c_str(),
                       O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
        FD destination(open(quarantine.c_str(),
                            O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
        if (entryStatus(source.value, "", AT_EMPTY_PATH).stx_mnt_id !=
                mountId ||
            entryStatus(destination.value, "", AT_EMPTY_PATH).stx_mnt_id !=
                mountId)
        {
            throw std::runtime_error("STEL quarantine crosses another mount");
        }
        for (const auto& [name, reason] : corrupt)
        {
            const auto info = entryStatus(source.value, name.c_str());
            if (!S_ISREG(info.stx_mode) || info.stx_mnt_id != mountId)
            {
                throw std::runtime_error("Unsafe STEL segment for quarantine");
            }
            checked(renameat2(source.value, name.c_str(), destination.value,
                              name.c_str(), RENAME_NOREPLACE),
                    "STEL quarantine rename");
            checked(fsync(destination.value), "STEL quarantine sync");
            checked(fsync(source.value), "STEL resident sync");
            std::fprintf(stderr,
                         "STEL preserved segment %s in .quarantine: %s\n",
                         name.c_str(), reason.c_str());
        }
    }
    if (!config.externalExports)
    {
        for (const auto& directory :
             fs::directory_iterator(config.path / "exports"))
        {
            if (!fs::is_directory(directory.symlink_status()))
            {
                throw std::runtime_error("Unexpected STEL export object");
            }
            const auto partial = directory.path() / ".partial";
            if (fs::exists(partial))
            {
                fs::remove(partial);
                syncDirectory(directory.path());
            }
            if (fs::is_empty(directory.path()))
            {
                fs::remove(directory.path());
                syncDirectory(config.path / "exports");
            }
        }
    }
    syncDirectory(config.path / ".snapshots");
}

void Store::validateRecord(const std::vector<uint8_t>& wire,
                           const Metadata& metadata)
{
    static const std::set<std::string> requiredNumbers{
        "STEL_METADATA_VERSION",
        "STEL_NATIVE_OFFSET",
        "STEL_NATIVE_LENGTH",
        "STEL_RECORD_VERSION",
        "STEL_LOG_TYPE",
        "STEL_RECORD_COUNT",
        "STEL_SEQUENCE",
        "STEL_FLAGS",
        "STEL_FIRMWARE_LOST",
        "HMC_RECEIPT_REALTIME_MS",
        "HMC_RECEIPT_MONOTONIC_US",
        "HMC_RECEIVER_START_MONOTONIC_US",
        "HMC_SUBMISSION_UNCONFIRMED_TOTAL"};
    static const std::set<std::string> reserved{
        "StorageId", "HMC_BOOT_ID", "HMC_STORAGE_REALTIME_US",
        "HeaderHex", "NativeFile",  "NativeCRC32",
        "Offset"};
    if (wire.empty() || wire.size() > maxWireBytes ||
        metadata.size() > maxMetadataFields)
    {
        throw std::invalid_argument("Invalid STEL message size");
    }
    size_t size = 0;
    for (const auto& [key, value] : metadata)
    {
        size += key.size();
        if (key.empty() || key.size() > 64 || reserved.contains(key))
        {
            throw std::invalid_argument(
                "Invalid or reserved STEL metadata key");
        }
        if ((requiredNumbers.contains(key) &&
             !std::holds_alternative<uint64_t>(value)) ||
            (key == "GPU_INVENTORY_PATH" &&
             !std::holds_alternative<std::string>(value)))
        {
            throw std::invalid_argument("Incorrect STEL metadata type");
        }
        if (const auto* text = std::get_if<std::string>(&value))
        {
            if (text->empty() || text->size() > 1024 ||
                text->find('\0') != std::string::npos)
            {
                throw std::invalid_argument("Invalid STEL metadata string");
            }
            size += text->size();
        }
        else
        {
            size += 8;
        }
    }
    for (const auto& key : requiredNumbers)
    {
        if (!metadata.contains(key))
        {
            throw std::invalid_argument("Missing STEL numeric metadata");
        }
    }
    auto number = [&metadata](const char* key) {
        return std::get<uint64_t>(metadata.at(key));
    };
    const auto offset = number("STEL_NATIVE_OFFSET");
    if (size > 8192 || !metadata.contains("GPU_INVENTORY_PATH") ||
        number("STEL_METADATA_VERSION") != 1 || offset > wire.size() ||
        number("STEL_NATIVE_LENGTH") != wire.size() - offset ||
        number("STEL_FIRMWARE_LOST") > 1)
    {
        throw std::invalid_argument("Invalid STEL metadata bounds");
    }
}

uint64_t Store::allocatedBytes() const
{
    return measureUsage().total;
}

Store::Usage Store::measureUsage() const
{
    enum Scope
    {
        other = 0,
        resident = 1,
        exports = 2
    };
    Scope scope = other;
    Usage usage{.total = blocks(config.path)};
    std::map<std::pair<dev_t, ino_t>, int> visited;
    const auto archive = activeSnapshot ? activeSnapshot->archive : fs::path{};
    const auto archiveDirectory = archive.parent_path();
    for (auto it = fs::recursive_directory_iterator(config.path);
         it != fs::recursive_directory_iterator{}; ++it)
    {
        const auto& path = it->path();
        if (it.depth() == 0)
        {
            const auto name = path.filename();
            scope = other;
            if (name == "resident" || name == ".quarantine")
            {
                scope = resident;
            }
            else if (name == "exports")
            {
                if (config.externalExports)
                {
                    it.disable_recursion_pending();
                    continue;
                }
                scope = exports;
            }
        }
        // Archive data can grow or be renamed by the codec child. Charge
        // its full reservation here and observe materialization separately.
        if (!archive.empty() && path.parent_path() == archiveDirectory &&
            (path == archive || path.filename() == ".partial"))
        {
            continue;
        }
        struct stat st{};
        checked(lstat(path.c_str(), &st), "STEL stat");
        if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))
        {
            throw std::runtime_error("Unexpected object in STEL store");
        }
        const auto bytes = static_cast<uint64_t>(st.st_blocks) * 512;
        auto [entry, first] = visited.try_emplace({st.st_dev, st.st_ino}, 0);
        if (first)
        {
            addSize(usage.total, bytes);
        }
        // Snapshot links can precede their resident pathname in the walk.
        // Deduplicate the total and count each inode once within its scope.
        if (scope == resident && (entry->second & resident) == 0)
        {
            addSize(usage.resident, bytes);
        }
        if (scope == exports && (entry->second & exports) == 0)
        {
            addSize(usage.exports, bytes);
        }
        entry->second |= scope;
    }
    if (activeSnapshot && !config.externalExports)
    {
        addSize(usage.total,
                roundUp(activeSnapshot->archiveBytes, allocationUnit));
    }
    return usage;
}
uint64_t Store::reservation() const
{
    if (!activeSnapshot || config.externalExports)
    {
        return 0;
    }
    const auto partial = activeSnapshot->archive.parent_path() / ".partial";
    // A rename between these observations may conservatively charge the
    // complete reservation. It must never undercharge future growth.
    struct stat st{};
    uint64_t present = 0;
    for (const auto& path : {activeSnapshot->archive, partial})
    {
        if (lstat(path.c_str(), &st) == 0)
        {
            present = static_cast<uint64_t>(st.st_blocks) * 512;
            break;
        }
        if (errno != ENOENT)
        {
            throw std::system_error(errno, std::generic_category(),
                                    "STEL active export stat");
        }
    }
    const auto reserved = roundUp(activeSnapshot->archiveBytes, allocationUnit);
    return reserved > present ? reserved - present : 0;
}
void Store::checkTotalAdmission(uint64_t used, uint64_t allocation) const
{
    if (used > config.totalBytes || allocation > config.totalBytes - used)
    {
        throw ExportReclaimRequired("STEL total byte budget is full");
    }
}

void Store::checkAdmission(uint64_t used, uint64_t allocation,
                           uint64_t reclaimable)
{
    checkTotalAdmission(used - reclaimable, allocation);
    // Future archive growth is charged to the STEL budget, while only
    // materialized blocks offset the FDR reclaim target. Any child write
    // after observing the remaining growth makes admission conservative.
    const auto remaining = reservation();
    reclaimTelemetryIfNeeded(used - remaining);
    struct statvfs stat{};
    checked(statvfs(config.path.c_str(), &stat), "STEL filesystem space");
    const auto free = static_cast<uint64_t>(stat.f_bavail) * stat.f_frsize;
    auto required = config.filesystemReserveBytes;
    addSize(required, allocation);
    addSize(required, remaining);
    if (free < required && reclaimable < required - free)
    {
        throw ExportReclaimRequired(
            "STEL filesystem reserve would be consumed");
    }
}

void Store::makeRoom(uint64_t recordBytes, uint64_t allocation, bool newSegment)
{
    if (recordBytes > config.historyBytes)
    {
        throw QuotaError("STEL record exceeds history budget");
    }
    const auto usage = measureUsage();
    auto projectedHistory = usage.resident;
    uint64_t reclaimable = 0;
    std::vector<uint64_t> retire;
    const auto exceeds = [&projectedHistory, allocation](uint64_t budget) {
        return projectedHistory > budget ||
               allocation > budget - projectedHistory;
    };
    for (auto it = segments.begin();
         it != segments.end() && exceeds(config.highWaterBytes); ++it)
    {
        if (!newSegment && it == std::prev(segments.end()))
        {
            break;
        }
        struct stat st{};
        checked(lstat(it->second.c_str(), &st), "STEL retention stat");
        // A snapshot pins the oldest records. Keep the newer records behind
        // them in retention order, using the space up to the hard limit.
        if (st.st_nlink != 1)
        {
            break;
        }
        const auto bytes = static_cast<uint64_t>(st.st_blocks) * 512;
        projectedHistory -= std::min(projectedHistory, bytes);
        addSize(reclaimable, bytes);
        retire.push_back(it->first);
    }
    if (exceeds(config.historyBytes))
    {
        throw QuotaError("STEL history is full or pinned by an export");
    }
    if (reclaimable > usage.resident)
    {
        throw QuotaError("STEL history allocation changed during admission");
    }
    // Reject a known impossible append before destroying retained evidence.
    // The final admission check still observes real space after unlinking.
    checkAdmission(usage.total, allocation + allocationUnit, reclaimable);
    try
    {
        for (const auto first : retire)
        {
            fs::remove(segments.at(first));
            segmentSizes.erase(first);
            segments.erase(first);
            syncDirectory(config.path / "resident");
        }
    }
    catch (const std::system_error&)
    {
        // Reopen the store if retirement did not reach its sync boundary.
        healthy = false;
        throw;
    }
    if (!retire.empty())
    {
        // Only these unpinned files were unlinked. Reuse the measured usage
        // and verify actual free space in case a reader still holds blocks.
        checkAdmission(usage.total - reclaimable, allocation + allocationUnit);
    }
}

uint64_t Store::append(const std::vector<uint8_t>& wire,
                       const Metadata& metadata)
{
    if (!healthy)
    {
        throw std::runtime_error(
            "STEL store requires recovery after an I/O failure");
    }
    validateRecord(wire, metadata);
    checkMount();
    if (lastId == std::numeric_limits<uint64_t>::max())
    {
        throw QuotaError("STEL storage identities exhausted");
    }
    const auto id = lastId + 1;
    nlohmann::json json = nlohmann::json::object();
    for (const auto& entry : metadata)
    {
        std::visit([&](const auto& field) { json[entry.first] = field; },
                   entry.second);
    }
    json["StorageId"] = id;
    json["HMC_BOOT_ID"] = bootId;
    json["HMC_STORAGE_REALTIME_US"] = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count());
    const auto text = json.dump();
    uint64_t metadataBytes = text.size();
    if (text.size() > maxMetadataBytes)
    {
        throw std::invalid_argument("STEL encoded metadata is too large");
    }
    std::vector<uint8_t> frame(magic.begin(), magic.end());
    encodeInteger(frame, text.size(), 4);
    encodeInteger(frame, wire.size(), 4);
    encodeInteger(frame, id, 8);
    std::vector<uint8_t> body(text.begin(), text.end());
    body.insert(body.end(), wire.begin(), wire.end());
    encodeInteger(frame, checksum(frame.data(), body), 4);
    frame.insert(frame.end(), body.begin(), body.end());

    auto path = config.path / "resident" / segmentName(id);
    uint64_t oldSize = 0;
    bool create = true;
    if (!segments.empty())
    {
        const auto& last = segments.rbegin()->second;
        struct stat st{};
        checked(lstat(last.c_str(), &st), "STEL current segment stat");
        if (st.st_nlink == 1 &&
            static_cast<uint64_t>(st.st_size) + frame.size() <=
                config.segmentBytes)
        {
            path = last;
            oldSize = static_cast<uint64_t>(st.st_size);
            create = false;
        }
    }
    const auto allocation =
        roundUp(oldSize + frame.size(), allocationUnit) -
        roundUp(oldSize, allocationUnit) + (create ? allocationUnit : 0);
    makeRoom(frame.size(), allocation, create);
    FD fd(open(path.c_str(),
               O_WRONLY | O_APPEND | O_CLOEXEC | O_NOFOLLOW |
                   (create ? O_CREAT | O_EXCL : 0),
               0600));
    try
    {
        writeAll(fd.value, frame.data(), frame.size());
        checked(fdatasync(fd.value), "STEL record sync");
        if (oldSize == 0)
        {
            // A recovered empty file may never have had its name synced.
            syncDirectory(path.parent_path());
        }
        if (create)
        {
            segments.emplace(id, path);
        }
        // Advance before writing the cursor: a failed cursor write leaves an
        // unconfirmed but recoverable frame and must not reuse its identity.
        lastId = id;
        writeSequence(config.path, id);
        auto& size = segmentSizes[create ? id : segments.rbegin()->first];
        size.lastId = id;
        ++size.records;
        addSize(size.metadataBytes, metadataBytes);
        addSize(size.nativeBytes, unsignedField(json, "STEL_NATIVE_LENGTH"));
    }
    catch (...)
    {
        // A complete frame may already be durable; the caller gets no success.
        // Scan the tail before accepting another append into this file.
        healthy = false;
        segments.try_emplace(create ? id : segments.rbegin()->first, path);
        const auto result = scan(path);
        lastId = std::max(lastId, result.lastId);
        segmentSizes[create ? id : segments.rbegin()->first] = {
            result.lastId, result.records, result.metadataBytes,
            result.nativeBytes};
        checked(ftruncate(fd.value, static_cast<off_t>(result.validBytes)),
                "STEL failed append truncate");
        checked(fdatasync(fd.value), "STEL failed append sync");
        healthy = true;
        throw;
    }
    return id;
}

bool Store::requiresRecovery() const noexcept
{
    return !healthy;
}

Snapshot Store::snapshot(uint32_t dumpId)
{
    checkMount();
    if (!healthy)
    {
        throw std::runtime_error("STEL storage requires recovery");
    }
    if (activeSnapshot)
    {
        throw std::runtime_error("STEL export is busy");
    }
    const bool external = config.externalExports;
    Snapshot result;
    result.directory = config.path / ".snapshots" / std::to_string(dumpId);
    if (!external)
    {
        result.archive = config.path / "exports" / std::to_string(dumpId) /
                         ("obmcdump_" + std::to_string(dumpId) + "_" +
                          std::to_string(std::time(nullptr)) + ".tar.zst");
    }
    if (fs::exists(result.directory) ||
        (!external && fs::exists(result.archive.parent_path())))
    {
        throw std::runtime_error("STEL export identity already exists");
    }
    uint64_t recordCount = 0;
    uint64_t cutoff = 0;
    uint64_t metadataBytes = 0;
    uint64_t nativeBytes = 0;
    for (const auto& [id, path] : segments)
    {
        const auto bytes = fs::file_size(path);
        if (bytes == 0)
        {
            continue;
        }
        const auto& size = segmentSizes.at(id);
        cutoff = size.lastId;
        addSize(recordCount, size.records);
        addSize(metadataBytes, size.metadataBytes);
        addSize(nativeBytes, size.nativeBytes);
        result.segments.push_back(result.directory / path.filename());
    }
    // An empty healthy history uses the same manifest and index format, with
    // no event members. Keep the normal storage admission and sync checks.
    // Snapshot admission is O(segments), never O(records).
    // Reserve a conservative tar upper bound for small snapshots, and the
    // entire export allowance for large snapshots. Compression is bounded by
    // this reservation; incompressible data fails without publishing a subset.
    nlohmann::json manifest{{"Format", "STEL-archive"},
                            {"Version", 3},
                            {"CutoffStorageId", cutoff},
                            {"HMC_BOOT_ID", bootId},
                            {"RecordCount", recordCount}};
    result.manifest = manifest.dump() + "\n";
    uint64_t upper = controlReserve;
    addSize(upper, metadataBytes);
    addSize(upper, nativeBytes);
    // Two headers and padding per event, JSON additions, CSV identity/path.
    if (recordCount > std::numeric_limits<uint64_t>::max() / 4608)
    {
        throw QuotaError("STEL export size overflow");
    }
    addSize(upper, recordCount * 4608);
    addSize(upper, upper / 128 + 128ULL * 1024);
    // Pin the cutoff before reserving the archive. These directory/link
    // allocations are real store usage, not archive payload, and must be
    // measured before choosing the output cap when history is nearly full.
    // The storage worker serializes this entire operation;
    // there is no archive writer until snapshot() returns successfully.
    try
    {
        const auto before = measureUsage();
        checkAdmission(before.total, controlReserve);
        const auto snapshotParent = result.directory.parent_path();
        const auto exportDirectory = result.archive.parent_path();
        const auto exportParent = exportDirectory.parent_path();
        const auto oldParents =
            blocks(snapshotParent) + (external ? 0 : blocks(exportParent));
        ensurePrivateDirectory(result.directory);
        if (!external)
        {
            ensurePrivateDirectory(exportDirectory);
        }
        const auto newParents =
            blocks(snapshotParent) + (external ? 0 : blocks(exportParent));
        auto base = before.total;
        addSize(base, newParents - std::min(newParents, oldParents));
        if (!external)
        {
            addSize(base, blocks(exportDirectory));
        }
        for (const auto& link : result.segments)
        {
            // Hard links do not allocate more segment data. Keep the
            // existing headroom for the next link using only the allocation
            // of the directory that grows. Recheck the complete footprint
            // and actual free space once all links are pinned.
            auto pinned = base;
            addSize(pinned, blocks(result.directory));
            checkTotalAdmission(pinned, controlReserve);
            fs::create_hard_link(config.path / "resident" / link.filename(),
                                 link);
        }
        if (external)
        {
            const auto path = result.directory / snapshotManifestName;
            FD manifestFd(open(
                path.c_str(),
                O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600));
            writeAll(manifestFd.value, result.manifest.data(),
                     result.manifest.size());
        }
        syncDirectory(result.directory);
        syncDirectory(result.directory.parent_path());
        const auto usage = measureUsage();
        if (external)
        {
            // The collector owns output sizing. Charge the pinning metadata
            // and manifest to the recorder's filesystem only.
            checkAdmission(usage.total, controlReserve);
            activeSnapshot = result;
            return result;
        }
        syncDirectory(exportParent);
        const auto exportUsed = usage.exports;
        const auto exportBase = blocks(exportParent) + blocks(exportDirectory);
        if (exportUsed < exportBase)
        {
            throw std::runtime_error("STEL export allocation mismatch");
        }
        // Compute the desired cap as if old exports had been reclaimed. If
        // they still occupy the required space, normal admission below fails
        // and the existing manager retry loop reclaims them. Do not accept a
        // tiny reservation merely because an older download is present.
        const auto oldExports = exportUsed - exportBase;
        const auto totalBase = usage.total - oldExports;
        if (config.exportBytes <= exportBase + controlReserve ||
            config.totalBytes <= totalBase + controlReserve)
        {
            throw QuotaError("STEL export bookkeeping exhausts byte budget");
        }
        const auto exportCap =
            (config.exportBytes - exportBase - controlReserve) /
            allocationUnit * allocationUnit;
        const auto totalCap = (config.totalBytes - totalBase - controlReserve) /
                              allocationUnit * allocationUnit;
        result.archiveBytes =
            std::min({roundUp(upper, allocationUnit), exportCap, totalCap});
        if (result.archiveBytes == 0)
        {
            throw QuotaError("STEL archive cannot fit its byte budget");
        }
        if (exportUsed + result.archiveBytes + controlReserve >
            config.exportBytes)
        {
            throw ExportReclaimRequired("STEL export byte budget is full");
        }
        checkAdmission(usage.total, result.archiveBytes + controlReserve);
        activeSnapshot = result;
    }
    catch (...)
    {
        fs::remove_all(result.directory);
        if (!external && fs::exists(result.archive.parent_path()) &&
            fs::is_empty(result.archive.parent_path()))
        {
            fs::remove(result.archive.parent_path());
        }
        activeSnapshot.reset();
        throw;
    }
    return result;
}

void Store::finishSnapshot(const Snapshot& snapshot)
{
    if (config.externalExports)
    {
        fs::remove_all(snapshot.directory);
        syncDirectory(snapshot.directory.parent_path());
        activeSnapshot.reset();
        return;
    }
    const auto partial = snapshot.archive.parent_path() / ".partial";
    const auto fd = open(partial.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    std::optional<FD> writer;
    if (fd >= 0)
    {
        writer.emplace(fd);
        checked(flock(fd, LOCK_EX | LOCK_NB),
                "STEL partial writer is still active");
    }
    else if (errno != ENOENT)
    {
        checked(-1, "STEL partial cleanup open");
    }
    fs::remove_all(snapshot.directory);
    fs::remove(partial);
    syncDirectory(snapshot.directory.parent_path());
    if (fs::exists(snapshot.archive.parent_path()) &&
        fs::is_empty(snapshot.archive.parent_path()))
    {
        fs::remove(snapshot.archive.parent_path());
    }
    // Also sync on a retry after a prior removal whose directory sync failed.
    syncDirectory(snapshot.archive.parent_path().parent_path());
    activeSnapshot.reset();
}

void Store::clearHistory()
{
    if (activeSnapshot)
    {
        throw ArchiveBusy("STEL snapshot is still active");
    }
    checkMount();

    struct HistoryDirectory
    {
        std::optional<FD> fd;
        std::vector<std::string> segments;
    };
    const std::array paths{config.path / "resident",
                           config.path / ".quarantine"};
    std::array<HistoryDirectory, paths.size()> history;
    for (size_t index = 0; index < paths.size(); ++index)
    {
        const auto& path = paths[index];
        auto& directory = history[index];
        const int fd =
            open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0 && errno == ENOENT && path.filename() == ".quarantine")
        {
            continue;
        }
        directory.fd.emplace(fd);
        if (entryStatus(fd, "", AT_EMPTY_PATH).stx_mnt_id != mountId)
        {
            throw std::runtime_error("STEL history crosses another mount");
        }
        // Enumerate the opened directory, even if its path changes.
        const auto pinned = fs::path("/proc/self/fd") / std::to_string(fd);
        for (const auto& entry : fs::directory_iterator(pinned))
        {
            const auto name = entry.path().filename().string();
            const auto status = entryStatus(fd, name.c_str());
            if (!isSegmentName(name) || !S_ISREG(status.stx_mode) ||
                status.stx_mnt_id != mountId)
            {
                throw std::runtime_error("Unexpected file in STEL history");
            }
            directory.segments.push_back(name);
        }
    }

    // Retain IDs even if the highest record exists only in a deleted segment.
    if (lastId > readSequence(config.path / ".sequence"))
    {
        writeSequence(config.path, lastId);
    }
    else if (lastId != 0)
    {
        // A prior append may have renamed the cursor but failed to sync it.
        // Finish that barrier before removing the only frame with this ID.
        syncDirectory(config.path);
    }
    // On a partial failure, the worker reopens the store before accepting
    // another request so the in-memory index matches the remaining files.
    healthy = false;
    for (const auto& directory : history)
    {
        const auto& descriptor = directory.fd;
        if (!descriptor.has_value())
        {
            continue;
        }
        const auto fd = descriptor->value;
        for (const auto& name : directory.segments)
        {
            checked(unlinkat(fd, name.c_str(), 0), "STEL segment unlink");
        }
        checked(fsync(fd), "STEL history directory sync");
    }
    segments.clear();
    segmentSizes.clear();
    healthy = true;
}

void Store::deleteArchive(uint32_t dumpId, const std::string& filename)
{
    const auto id = std::to_string(dumpId);
    const fs::path name(filename);
    if (dumpId == 0 || name != name.filename() ||
        filename.find('\0') != std::string::npos ||
        !filename.starts_with("obmcdump_" + id + "_") ||
        (name.extension() != ".tar" && !filename.ends_with(".tar.zst")))
    {
        throw std::invalid_argument("Invalid STEL archive identity");
    }
    const auto exports = config.path / "exports";
    const auto path = exports / id;
    if (activeSnapshot && activeSnapshot->archive.parent_path() == path)
    {
        throw ArchiveBusy("STEL snapshot is still active");
    }
    checkMount();
    FD exportsFd(
        open(exports.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (entryStatus(exportsFd.value, "", AT_EMPTY_PATH).stx_mnt_id != mountId)
    {
        throw std::runtime_error(
            "STEL exports directory crosses another mount");
    }
    const int dirFd = openat(exportsFd.value, id.c_str(),
                             O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (dirFd < 0)
    {
        if (errno != ENOENT)
        {
            checked(-1, "STEL export directory open");
        }
        // A previous delete may have removed the directory before syncing.
        checked(fsync(exportsFd.value), "STEL exports directory sync");
        return;
    }
    FD directory(dirFd);
    if (entryStatus(directory.value, "", AT_EMPTY_PATH).stx_mnt_id != mountId)
    {
        throw std::runtime_error("STEL export directory crosses another mount");
    }
    for (const auto& entry : fs::directory_iterator(path))
    {
        if (entry.path().filename() != name)
        {
            throw std::runtime_error(
                "Unexpected file in STEL export directory");
        }
    }

    const int archiveFd =
        openat(directory.value, name.c_str(),
               O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (archiveFd >= 0)
    {
        FD archive(archiveFd);
        const auto info = entryStatus(archive.value, "", AT_EMPTY_PATH);
        if (!S_ISREG(info.stx_mode) || info.stx_mnt_id != mountId)
        {
            throw std::runtime_error("Invalid STEL export file");
        }
        if (flock(archive.value, LOCK_EX | LOCK_NB) != 0)
        {
            if (errno == EWOULDBLOCK)
            {
                throw ArchiveBusy("STEL archive download is still active");
            }
            checked(-1, "STEL archive lease");
        }
        checked(unlinkat(directory.value, name.c_str(), 0),
                "STEL export unlink");
    }
    else if (errno != ENOENT)
    {
        checked(-1, "STEL export open");
    }

    checked(fsync(directory.value), "STEL export directory sync");
    checked(unlinkat(exportsFd.value, id.c_str(), AT_REMOVEDIR),
            "STEL export directory remove");
    checked(fsync(exportsFd.value), "STEL exports directory sync");
}

std::vector<Record> Store::readSegment(const fs::path& path)
{
    std::vector<Record> records;
    if (scan(path, &records, {}, false).partial)
    {
        throw std::runtime_error("Incomplete STEL segment");
    }
    return records;
}
int Store::duplicateLock() const
{
    const auto fd = fcntl(lockFd, F_DUPFD_CLOEXEC, 3);
    checked(fd, "STEL duplicate store fence");
    return fd;
}

const Config& Store::configuration() const
{
    return config;
}
std::vector<fs::path> Store::archives() const
{
    std::vector<fs::path> result;
    for (const auto& directory :
         fs::directory_iterator(config.path / "exports"))
    {
        for (const auto& file : fs::directory_iterator(directory.path()))
        {
            if ((file.path().extension() == ".tar" ||
                 file.path().filename().string().ends_with(".tar.zst")) &&
                fs::is_regular_file(file.symlink_status()))
            {
                result.push_back(file.path());
            }
        }
    }
    return result;
}

fs::path Store::reassignArchive(const fs::path& archive, uint32_t dumpId)
{
    const auto destination = config.path / "exports" / std::to_string(dumpId);
    if (archive.parent_path().parent_path() != config.path / "exports")
    {
        throw std::invalid_argument("STEL archive is outside its store");
    }
    auto current = archive;
    if (destination != archive.parent_path())
    {
        if (fs::exists(destination))
        {
            throw std::runtime_error("STEL catalog identity already exists");
        }
        fs::rename(archive.parent_path(), destination);
        syncDirectory(destination.parent_path());
        current = destination / archive.filename();
    }
    const auto name = current.filename().string();
    const auto timestampSeparator =
        name.find('_', std::string("obmcdump_").size());
    if (timestampSeparator == std::string::npos)
    {
        throw std::invalid_argument("Invalid STEL archive filename");
    }
    const auto renamed = destination / ("obmcdump_" + std::to_string(dumpId) +
                                        name.substr(timestampSeparator));
    if (renamed != current)
    {
        fs::rename(current, renamed);
        syncDirectory(destination);
    }
    return renamed;
}
} // namespace nsm::stel
