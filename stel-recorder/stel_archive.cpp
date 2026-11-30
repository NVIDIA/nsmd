// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#include "stel_store.hpp"

#include "stel_store_internal.hpp"
#include "streaming_compress_lock.hpp"

#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <boost/crc.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iomanip>
#include <memory>
#include <sstream>
#include <streambuf>
#include <string_view>
#include <thread>

namespace nsm::stel
{
namespace fs = std::filesystem;
using detail::addSize;
using detail::checked;
using detail::exportMetadata;
using detail::FD;
using detail::legacyWirePrefixBytes;
using detail::maxMetadataBytes;
using detail::maxWireBytes;
using detail::nativeData;
using detail::roundUp;
using detail::scan;
using detail::syncDirectory;
using detail::unsignedField;

namespace
{
constexpr size_t codecBufferBytes = 64 * 1024;
constexpr auto codecTimeout = std::chrono::minutes(15);
constexpr auto codecExitPollInterval = std::chrono::milliseconds(10);
constexpr std::chrono::milliseconds codecIOPollInterval{1000};

using Write = std::function<void(const void*, size_t)>;

static void tarHeader(const Write& write, const std::string& name, uint64_t size)
{
    std::array<char, 512> header{};
    if (name.size() >= 100 || size > 077777777777ULL)
    {
        throw std::runtime_error("STEL tar member exceeds ustar limits");
    }
    std::memcpy(header.data(), name.data(), name.size());
    auto octal = [&header](size_t offset, size_t length, uint64_t number) {
        std::ostringstream text;
        text << std::oct << std::setw(static_cast<int>(length - 1))
             << std::setfill('0') << number;
        auto value = text.str();
        if (value.size() >= length)
        {
            throw std::runtime_error("STEL tar numeric overflow");
        }
        std::memcpy(header.data() + offset, value.data(), value.size());
    };
    octal(100, 8, 0600);
    octal(108, 8, 0);
    octal(116, 8, 0);
    octal(124, 12, size);
    octal(136, 12, 0);
    std::fill_n(header.data() + 148, 8, ' ');
    header[156] = '0';
    std::memcpy(header.data() + 257, "ustar", 5);
    std::memcpy(header.data() + 263, "00", 2);
    uint64_t sum = 0;
    for (auto byte : header)
    {
        sum += static_cast<unsigned char>(byte);
    }
    octal(148, 7, sum);
    header[155] = ' ';
    write(header.data(), header.size());
}

static void tarPadding(const Write& write, uint64_t size)
{
    static constexpr std::array<uint8_t, 512> padding{};
    const auto remainder = roundUp(size, 512) - size;
    write(padding.data(), remainder);
}

// Streaming uses the same zstd executable and shared compression lock as
// dreport. The codec never runs on the NSMD or PDC event loop during export.
class Codec
{
  public:
    Codec(int file, bool decompress, uint64_t limit) : limit(limit)
    {
        if (!decompress)
        {
            lock = std::make_unique<CompressionLock>(
                phosphor::dump::compression::lockPath);
        }
        // Waiting for the shared dump-compression lock has its own bound.
        // Give the codec its full runtime allowance once that wait finishes.
        deadline = std::chrono::steady_clock::now() + codecTimeout;
        std::array<int, 2> pipes{};
        checked(pipe2(pipes.data(), O_CLOEXEC), "STEL codec pipe");
        const pid_t parent = getpid();
        child = fork();
        if (child < 0)
        {
            close(pipes[0]);
            close(pipes[1]);
            checked(-1, "STEL codec fork");
        }
        if (child == 0)
        {
            if (prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || getppid() != parent)
            {
                _exit(EXIT_FAILURE);
            }
            struct rlimit core{0, 0};
            if (setrlimit(RLIMIT_CORE, &core) != 0 ||
                dup2(decompress ? file : pipes[0], STDIN_FILENO) < 0 ||
                dup2(decompress ? pipes[1] : file, STDOUT_FILENO) < 0)
            {
                _exit(EXIT_FAILURE);
            }
            close(pipes[0]);
            close(pipes[1]);
            if (!decompress)
            {
                struct rlimit size{static_cast<rlim_t>(limit),
                                   static_cast<rlim_t>(limit)};
                if (setrlimit(RLIMIT_FSIZE, &size) != 0)
                {
                    _exit(EXIT_FAILURE);
                }
                signal(SIGXFSZ, SIG_DFL);
                execlp("zstd", "zstd", "-q", "-c", "--check", nullptr);
            }
            else
            {
                execlp("zstd", "zstd", "-q", "-d", "-c", "--memory=32MB",
                       nullptr);
            }
            _exit(errno == ENOENT
                      ? phosphor::dump::compression::commandNotFound
                      : phosphor::dump::compression::commandNotExecutable);
        }
        fd = pipes[decompress ? 0 : 1];
        close(pipes[decompress ? 1 : 0]);
        try
        {
            checked(fcntl(fd, F_SETFL, O_NONBLOCK), "STEL codec nonblocking");
            sigemptyset(&pipeSignal);
            sigaddset(&pipeSignal, SIGPIPE);
            checked(sigprocmask(SIG_BLOCK, &pipeSignal, &oldSignals),
                    "STEL codec signal mask");
            signalsSaved = true;
        }
        catch (...)
        {
            stop();
            throw;
        }
    }
    ~Codec()
    {
        stop();
        if (signalsSaved)
        {
            if (sigismember(&oldSignals, SIGPIPE) == 0)
            {
                const timespec zero{};
                while (sigtimedwait(&pipeSignal, nullptr, &zero) >= 0)
                {}
            }
            sigprocmask(SIG_SETMASK, &oldSignals, nullptr);
        }
    }
    Codec(const Codec&) = delete;
    Codec& operator=(const Codec&) = delete;
    Codec(Codec&&) = delete;
    Codec& operator=(Codec&&) = delete;

    void write(const void* data, size_t length)
    {
        const auto* bytes = static_cast<const char*>(data);
        while (length != 0)
        {
            ready(POLLOUT);
            const auto count = ::write(fd, bytes, length);
            if (count < 0 && (errno == EINTR || errno == EAGAIN))
            {
                continue;
            }
            if (count <= 0)
            {
                throw std::runtime_error(
                    "STEL compressor failed or quota exhausted");
            }
            bytes += count;
            length -= static_cast<size_t>(count);
        }
    }
    size_t read(char* bytes, size_t length)
    {
        for (;;)
        {
            ready(POLLIN);
            const auto count = ::read(fd, bytes, length);
            if (count < 0 && (errno == EINTR || errno == EAGAIN))
            {
                continue;
            }
            checked(static_cast<int>(count), "STEL decompressor read");
            if (static_cast<uint64_t>(count) > limit - consumed)
            {
                throw QuotaError(
                    "STEL expanded archive exceeds validation limit");
            }
            consumed += static_cast<uint64_t>(count);
            return static_cast<size_t>(count);
        }
    }
    uint64_t bytesRead() const
    {
        return consumed;
    }
    void finish()
    {
        if (fd >= 0)
        {
            close(fd);
            fd = -1;
        }
        for (;;)
        {
            int status = 0;
            const auto result = waitpid(child, &status, WNOHANG);
            if (result == child)
            {
                child = -1;
                if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
                {
                    throw std::runtime_error(
                        "STEL zstd failed or export quota exhausted");
                }
                return;
            }
            if (result < 0 && errno != EINTR)
            {
                throw std::runtime_error("Cannot reap STEL codec");
            }
            checkDeadline();
            std::this_thread::sleep_for(codecExitPollInterval);
        }
    }

  private:
    void checkDeadline() const
    {
        if (std::chrono::steady_clock::now() >= deadline)
        {
            throw std::runtime_error("STEL codec timed out");
        }
    }
    void ready(short events) const
    {
        for (;;)
        {
            checkDeadline();
            pollfd descriptor{fd, events, 0};
            const auto result =
                poll(&descriptor, 1, codecIOPollInterval.count());
            if (result > 0)
            {
                return;
            }
            if (result < 0 && errno != EINTR)
            {
                throw std::runtime_error("STEL codec poll failed");
            }
        }
    }
    void stop() noexcept
    {
        if (fd >= 0)
        {
            close(fd);
            fd = -1;
        }
        if (child > 0)
        {
            kill(child, SIGKILL);
            while (waitpid(child, nullptr, 0) < 0 && errno == EINTR)
            {}
            child = -1;
        }
    }
    std::unique_ptr<CompressionLock> lock;
    uint64_t limit;
    uint64_t consumed = 0;
    std::chrono::steady_clock::time_point deadline;
    int fd = -1;
    pid_t child = -1;
    bool signalsSaved = false;
    sigset_t pipeSignal{}, oldSignals{};
};

class CodecBuffer : public std::streambuf
{
  public:
    explicit CodecBuffer(Codec& codec) : codec(codec) {}

  protected:
    int_type underflow() override
    {
        const auto count = codec.read(buffer.data(), buffer.size());
        if (count == 0)
        {
            return traits_type::eof();
        }
        setg(buffer.data(), buffer.data(), buffer.data() + count);
        return traits_type::to_int_type(*gptr());
    }

  private:
    Codec& codec;
    std::array<char, codecBufferBytes> buffer{};
};

static std::string gpuDirectory(const nlohmann::json& metadata)
{
    // Only a recognized numeric label may become an archive path. Preserve
    // the complete original identity in JSON/CSV, including unknown labels.
    const auto deviceKey = metadata.find("NSM_CONFIGURATION_DEVICE_KEY");
    const auto key = deviceKey != metadata.end() && deviceKey->is_string()
                         ? deviceKey->get<std::string>()
                         : std::string{};
    const auto inventory = metadata.at("GPU_INVENTORY_PATH").get<std::string>();
    const auto slash = inventory.find_last_of('/');
    for (const auto& name :
         {key, inventory.substr(slash == std::string::npos ? 0 : slash + 1)})
    {
        for (const auto prefix :
             {std::string_view("GPU_"), std::string_view("HGX_GPU_")})
        {
            if (name.starts_with(prefix))
            {
                const auto index = name.substr(prefix.size());
                if (!index.empty() && index.size() <= 10 &&
                    index.find_first_not_of("0123456789") == std::string::npos)
                {
                    return "GPU_" + index;
                }
            }
        }
    }
    return "GPU_unknown";
}

static std::string eventStem(const nlohmann::json& metadata)
{
    return gpuDirectory(metadata) + "/event_" +
           std::to_string(unsignedField(metadata, "StorageId"));
}

static std::string csvQuote(const std::string& value)
{
    std::string quoted = "\"";
    for (const char character : value)
    {
        if (character == '"')
        {
            quoted += '"';
        }
        quoted += character;
    }
    return quoted + '"';
}

constexpr std::string_view indexHeader =
    "StorageId,GPU,MCTP_EID,STEL_SEQUENCE,STEL_RECORD_COUNT,"
    "HMC_RECEIPT_REALTIME_MS,STEL_NATIVE_LENGTH,MetadataFile,NativeFile\n";

static std::string indexRow(const nlohmann::json& metadata)
{
    std::string row =
        std::to_string(unsignedField(metadata, "StorageId")) + ',' +
        csvQuote(metadata.at("GPU_INVENTORY_PATH").get<std::string>()) + ',';
    auto eid = metadata.find("MCTP_EID");
    if (eid != metadata.end() && eid->is_number_unsigned() &&
        eid->get<uint64_t>() <= 255)
    {
        row += std::to_string(eid->get<uint64_t>());
    }
    for (const char* name : {"STEL_SEQUENCE", "STEL_RECORD_COUNT",
                             "HMC_RECEIPT_REALTIME_MS", "STEL_NATIVE_LENGTH"})
    {
        row += ',' + std::to_string(unsignedField(metadata, name));
    }
    const auto stem = eventStem(metadata);
    return row + ',' + csvQuote(stem + ".json") + ',' +
           csvQuote(stem + ".bin") + "\n";
}

static std::string eventJson(const Record& record)
{
    auto metadata = exportMetadata(record);
    metadata["NativeFile"] = eventStem(metadata) + ".bin";
    boost::crc_32_type crc;
    const auto native = nativeData(record);
    crc.process_bytes(native.data(), native.size());
    metadata["NativeCRC32"] = crc.checksum();
    return metadata.dump() + '\n';
}

} // namespace

void Store::writeArchive(const Snapshot& snapshot)
{
    writeArchive(snapshot, -1);
}

void Store::writeArchive(const Snapshot& snapshot, int output)
{
    auto manifest = nlohmann::json::parse(snapshot.manifest);
    const auto cutoff = unsignedField(manifest, "CutoffStorageId");
    const auto expectedRecords = unsignedField(manifest, "RecordCount");
    auto walk = [&snapshot, cutoff, expectedRecords](const auto& visitor) {
        uint64_t previous = 0;
        size_t count = 0;
        for (const auto& path : snapshot.segments)
        {
            const auto result = scan(
                path, nullptr,
                [&](const Record& record) {
                    if (record.id <= previous || record.id > cutoff)
                    {
                        throw std::runtime_error(
                            "Invalid STEL snapshot identity");
                    }
                    visitor(record);
                    previous = record.id;
                    ++count;
                },
                false);
            if (result.partial)
            {
                throw std::runtime_error("Incomplete STEL snapshot segment");
            }
        }
        if (count != expectedRecords || previous != cutoff)
        {
            throw std::runtime_error("STEL snapshot record count changed");
        }
    };

    uint64_t indexBytes = indexHeader.size();
    uint64_t metadataBytes = 0;
    uint64_t nativeBytes = 0;
    uint64_t eventTarBytes = 0;
    size_t maxHeaderBytes = 0;
    boost::crc_32_type indexCRC;
    boost::crc_32_type metadataCRC;
    boost::crc_32_type nativeCRC;
    indexCRC.process_bytes(indexHeader.data(), indexHeader.size());
    walk([&](const Record& record) {
        const auto json = eventJson(record);
        const auto row = indexRow(record.metadata);
        indexCRC.process_bytes(row.data(), row.size());
        metadataCRC.process_bytes(json.data(), json.size());
        const auto native = nativeData(record);
        maxHeaderBytes = std::max(maxHeaderBytes,
                                  record.wire.size() - native.size());
        nativeCRC.process_bytes(native.data(), native.size());
        addSize(indexBytes, row.size());
        addSize(metadataBytes, json.size());
        addSize(nativeBytes, native.size());
        addSize(eventTarBytes,
                1024 + roundUp(json.size(), 512) + roundUp(native.size(), 512));
    });
    manifest["HeaderBytes"] = maxHeaderBytes;
    manifest["Index"] = {{"File", "index.csv"},
                         {"Bytes", indexBytes},
                         {"CRC32", indexCRC.checksum()}};
    manifest["Events"] = {{"MetadataBytes", metadataBytes},
                          {"MetadataCRC32", metadataCRC.checksum()},
                          {"NativeBytes", nativeBytes},
                          {"NativeCRC32", nativeCRC.checksum()}};
    manifest["DeclaredTarBytes"] = uint64_t{0};
    std::string text;
    uint64_t archiveBytes = 0;
    for (;;)
    {
        text = manifest.dump(2) + "\n";
        archiveBytes = 2048 + roundUp(text.size(), 512) +
                       roundUp(indexBytes, 512) + eventTarBytes;
        if (archiveBytes == unsignedField(manifest, "DeclaredTarBytes"))
        {
            break;
        }
        manifest["DeclaredTarBytes"] = archiveBytes;
    }
    if (archiveBytes > maxDecodedArchiveBytes)
    {
        throw QuotaError(
            "STEL expanded archive exceeds supported validation size");
    }

    const auto partial = snapshot.archive.parent_path() / ".partial";
    std::optional<FD> owned;
    if (output < 0)
    {
        owned.emplace(open(partial.c_str(), O_WRONLY | O_CREAT | O_EXCL |
                                                 O_CLOEXEC | O_NOFOLLOW,
                           0600));
        output = owned->value;
    }
    try
    {
        // The codec inherits this same open-file description via stdout.
        // Cleanup cannot reclaim a partial file while a surviving codec owns
        // it.
        checked(flock(output, LOCK_SH | LOCK_NB), "STEL output lease");
        Codec codec(output, false, snapshot.archiveBytes);
        std::array<char, codecBufferBytes> buffer{};
        size_t buffered = 0;
        uint64_t written = 0;
        auto flush = [&] {
            codec.write(buffer.data(), buffered);
            buffered = 0;
        };
        const Write write = [&](const void* data, size_t length) {
            addSize(written, length);
            if (written > archiveBytes)
            {
                throw std::runtime_error("STEL snapshot grew during export");
            }
            const auto* bytes = static_cast<const char*>(data);
            while (length != 0)
            {
                const auto count = std::min(length, buffer.size() - buffered);
                std::memcpy(buffer.data() + buffered, bytes, count);
                buffered += count;
                bytes += count;
                length -= count;
                if (buffered == buffer.size())
                {
                    flush();
                }
            }
        };
        tarHeader(write, "manifest.json", text.size());
        write(text.data(), text.size());
        tarPadding(write, text.size());
        tarHeader(write, "index.csv", indexBytes);
        write(indexHeader.data(), indexHeader.size());
        boost::crc_32_type writtenIndexCRC;
        writtenIndexCRC.process_bytes(indexHeader.data(), indexHeader.size());
        uint64_t writtenIndexBytes = indexHeader.size();
        walk([&](const Record& record) {
            const auto row = indexRow(record.metadata);
            write(row.data(), row.size());
            addSize(writtenIndexBytes, row.size());
            writtenIndexCRC.process_bytes(row.data(), row.size());
        });
        if (writtenIndexBytes != indexBytes ||
            writtenIndexCRC.checksum() != indexCRC.checksum())
        {
            throw std::runtime_error("STEL snapshot index changed");
        }
        tarPadding(write, indexBytes);
        uint64_t writtenMetadataBytes = 0;
        uint64_t writtenNativeBytes = 0;
        boost::crc_32_type writtenMetadataCRC;
        boost::crc_32_type writtenNativeCRC;
        walk([&](const Record& record) {
            const auto json = eventJson(record);
            const auto stem = eventStem(record.metadata);
            const auto native = nativeData(record);
            tarHeader(write, stem + ".json", json.size());
            write(json.data(), json.size());
            tarPadding(write, json.size());
            tarHeader(write, stem + ".bin", native.size());
            write(native.data(), native.size());
            tarPadding(write, native.size());
            writtenMetadataCRC.process_bytes(json.data(), json.size());
            writtenNativeCRC.process_bytes(native.data(), native.size());
            addSize(writtenMetadataBytes, json.size());
            addSize(writtenNativeBytes, native.size());
        });
        if (writtenMetadataBytes != metadataBytes ||
            writtenNativeBytes != nativeBytes ||
            writtenMetadataCRC.checksum() != metadataCRC.checksum() ||
            writtenNativeCRC.checksum() != nativeCRC.checksum())
        {
            throw std::runtime_error("STEL snapshot events changed");
        }
        static constexpr std::array<char, 1024> end{};
        write(end.data(), end.size());
        flush();
        if (written != archiveBytes)
        {
            throw std::runtime_error("STEL archive size mismatch");
        }
        codec.finish();
        checked(fdatasync(output), "STEL archive sync");
        struct stat st{};
        checked(fstat(output, &st), "STEL archive stat");
        if (st.st_size <= 0 ||
            static_cast<uint64_t>(st.st_size) > snapshot.archiveBytes ||
            static_cast<uint64_t>(st.st_blocks) * 512 > snapshot.archiveBytes)
        {
            throw QuotaError("STEL compressed archive exceeds reserved space");
        }
        if (owned)
        {
            fs::rename(partial, snapshot.archive);
            syncDirectory(snapshot.archive.parent_path());
        }
    }
    catch (...)
    {
        if (owned)
        {
            fs::remove(partial);
        }
        throw;
    }
}

void Store::reconcileArchive(const fs::path& archive, uint64_t maxDecodedBytes)
{
    FD source(open(archive.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    checked(flock(source.value, LOCK_SH | LOCK_NB), "STEL validation lease");
    std::unique_ptr<Codec> codec;
    std::unique_ptr<CodecBuffer> codecBuffer;
    std::unique_ptr<std::istream> stream;
    if (archive.extension() == ".zst")
    {
        codec = std::make_unique<Codec>(source.value, true, maxDecodedBytes);
        codecBuffer = std::make_unique<CodecBuffer>(*codec);
        stream = std::make_unique<std::istream>(codecBuffer.get());
    }
    else
    {
        stream = std::make_unique<std::ifstream>(archive, std::ios::binary);
    }
    auto& input = *stream;
    if (!input)
    {
        throw std::runtime_error("Cannot read retained STEL archive");
    }
    auto readExact = [&input](char* bytes, size_t count) {
        input.read(bytes, static_cast<std::streamsize>(count));
        if (input.bad() ||
            input.gcount() != static_cast<std::streamsize>(count))
        {
            throw std::runtime_error("Incomplete STEL archive");
        }
    };
    auto header = [&readExact]() {
        std::array<char, 512> block{};
        readExact(block.data(), block.size());
        auto octal = [&block](size_t offset, size_t count) {
            uint64_t value = 0;
            bool ended = false;
            for (size_t i = offset; i < offset + count; ++i)
            {
                const auto byte = block[i];
                if (byte == '\0' || byte == ' ')
                {
                    ended = true;
                }
                else if (ended || byte < '0' || byte > '7')
                {
                    throw std::runtime_error("Invalid STEL tar number");
                }
                else
                {
                    value = value * 8 + static_cast<unsigned>(byte - '0');
                }
            }
            return value;
        };
        const auto expected = octal(148, 8);
        uint64_t checksum = 0;
        for (size_t i = 0; i < block.size(); ++i)
        {
            checksum += i >= 148 && i < 156
                            ? static_cast<unsigned char>(' ')
                            : static_cast<unsigned char>(block[i]);
        }
        if (checksum != expected ||
            std::string_view(block.data() + 257, 5) != "ustar" ||
            (block[156] != '0' && block[156] != '\0'))
        {
            throw std::runtime_error("Invalid STEL tar header");
        }
        const auto nameEnd =
            std::find(block.begin(), block.begin() + 100, '\0');
        const auto name = std::string(block.begin(), nameEnd);
        const fs::path path(name);
        if (nameEnd == block.begin() + 100 || name.empty() ||
            path.is_absolute() || path.lexically_normal() != path ||
            std::any_of(path.begin(), path.end(),
                        [](const auto& component) {
                            return component == ".." || component == ".";
                        }) ||
            std::any_of(block.begin() + 345, block.begin() + 500,
                        [](char byte) { return byte != 0; }))
        {
            throw std::runtime_error("Unsafe STEL tar member path");
        }
        return std::pair{name, octal(124, 12)};
    };
    auto padding = [&readExact](uint64_t bytes) {
        std::array<char, 512> block{};
        const auto count = roundUp(bytes, 512) - bytes;
        readExact(block.data(), count);
        if (std::any_of(block.begin(), block.begin() + count,
                        [](char byte) { return byte != 0; }))
        {
            throw std::runtime_error("Invalid STEL tar padding");
        }
    };
    const auto [name, size] = header();
    if (name != "manifest.json" || size > 16ULL * 1024 * 1024)
    {
        throw std::runtime_error("Invalid STEL archive manifest");
    }
    std::string text(size, '\0');
    readExact(text.data(), text.size());
    padding(size);
    const auto manifest = nlohmann::json::parse(text);
    if (manifest.at("Format") != "STEL-archive")
    {
        throw std::runtime_error("Unsupported STEL archive format");
    }
    const auto version = unsignedField(manifest, "Version");
    const auto cutoff = unsignedField(manifest, "CutoffStorageId");
    if (version == 3)
    {
        const auto declared = unsignedField(manifest, "DeclaredTarBytes");
        const auto count = unsignedField(manifest, "RecordCount");
        const auto maxHeaderBytes = unsignedField(manifest, "HeaderBytes");
        const auto& index = manifest.at("Index");
        const auto& events = manifest.at("Events");
        if (!codec || declared > maxDecodedBytes || declared < 2048 ||
            count == 0 || count > declared / 1024 ||
            maxHeaderBytes > maxWireBytes ||
            unsignedField(index, "Bytes") > declared ||
            unsignedField(events, "MetadataBytes") > declared ||
            unsignedField(events, "NativeBytes") > declared)
        {
            throw std::runtime_error("Invalid STEL v3 archive bounds");
        }
        const auto [indexName, indexBytes] = header();
        if (indexName != "index.csv" || index.at("File") != indexName ||
            indexBytes != unsignedField(index, "Bytes"))
        {
            throw std::runtime_error("Invalid STEL archive index");
        }
        boost::crc_32_type indexCRC;
        std::array<char, codecBufferBytes> buffer{};
        for (uint64_t left = indexBytes; left != 0;)
        {
            const auto bytes =
                static_cast<size_t>(std::min<uint64_t>(buffer.size(), left));
            readExact(buffer.data(), bytes);
            indexCRC.process_bytes(buffer.data(), bytes);
            left -= bytes;
        }
        if (indexCRC.checksum() != unsignedField(index, "CRC32"))
        {
            throw std::runtime_error("STEL index checksum mismatch");
        }
        padding(indexBytes);
        uint64_t previous = 0;
        uint64_t metadataBytes = 0;
        uint64_t nativeBytes = 0;
        uint64_t observedHeaderBytes = 0;
        uint64_t expectedIndexBytes = indexHeader.size();
        boost::crc_32_type metadataCRC;
        boost::crc_32_type nativeCRC;
        boost::crc_32_type expectedIndexCRC;
        expectedIndexCRC.process_bytes(indexHeader.data(), indexHeader.size());
        for (uint64_t event = 0; event < count; ++event)
        {
            const auto [jsonName, jsonBytes] = header();
            if (jsonBytes == 0 || jsonBytes > maxMetadataBytes + 512)
            {
                throw std::runtime_error("Invalid STEL event metadata size");
            }
            std::string text(static_cast<size_t>(jsonBytes), '\0');
            readExact(text.data(), text.size());
            padding(jsonBytes);
            metadataCRC.process_bytes(text.data(), text.size());
            addSize(metadataBytes, text.size());
            const auto row = nlohmann::json::parse(text);
            const auto id = unsignedField(row, "StorageId");
            const auto length = unsignedField(row, "STEL_NATIVE_LENGTH");
            const auto prefixBytes = unsignedField(row, "STEL_NATIVE_OFFSET");
            const auto prefix = row.at("HeaderHex").get<std::string>();
            if (id == 0 || id <= previous || id > cutoff ||
                prefixBytes > maxHeaderBytes ||
                length > maxWireBytes - prefixBytes ||
                (prefixBytes == 0 && length == 0) ||
                prefix.size() != 2 * prefixBytes ||
                prefix.find_first_not_of("0123456789abcdef") !=
                    std::string::npos ||
                row.contains("Offset") ||
                jsonName != eventStem(row) + ".json" ||
                row.at("NativeFile") != eventStem(row) + ".bin")
            {
                throw std::runtime_error(
                    "Invalid STEL event identity or paths");
            }
            // Validate original metadata with the same ingress contract.
            Metadata metadata;
            for (const auto& [key, value] : row.items())
            {
                if (key == "StorageId" || key == "HMC_BOOT_ID" ||
                    key == "HMC_STORAGE_REALTIME_US" || key == "HeaderHex" ||
                    key == "NativeFile" || key == "NativeCRC32")
                {
                    continue;
                }
                if (value.is_string())
                {
                    metadata[key] = value.get<std::string>();
                }
                else
                {
                    metadata[key] = unsignedField(row, key.c_str());
                }
            }
            if (!row.at("HMC_BOOT_ID").is_string() ||
                row.at("HMC_BOOT_ID").get<std::string>().empty())
            {
                throw std::runtime_error("Invalid STEL boot identity");
            }
            (void)unsignedField(row, "HMC_STORAGE_REALTIME_US");
            const auto [nativeName, bytes] = header();
            if (nativeName != row.at("NativeFile").get<std::string>() ||
                bytes != length)
            {
                throw std::runtime_error("STEL event native member mismatch");
            }
            observedHeaderBytes = std::max(observedHeaderBytes, prefixBytes);
            const auto offset = static_cast<size_t>(prefixBytes);
            const auto nativeLength = static_cast<size_t>(length);
            std::vector<uint8_t> wire(offset + nativeLength);
            for (size_t i = 0; i < offset; ++i)
            {
                auto nibble = [](char value) {
                    return value <= '9' ? value - '0' : value - 'a' + 10;
                };
                wire[i] = static_cast<uint8_t>(
                    (nibble(prefix[2 * i]) << 4) | nibble(prefix[2 * i + 1]));
            }
            readExact(reinterpret_cast<char*>(wire.data() + offset),
                      nativeLength);
            padding(length);
            validateRecord(wire, metadata);
            boost::crc_32_type eventCRC;
            eventCRC.process_bytes(wire.data() + offset, nativeLength);
            if (eventCRC.checksum() != unsignedField(row, "NativeCRC32"))
            {
                throw std::runtime_error("STEL event native checksum mismatch");
            }
            nativeCRC.process_bytes(wire.data() + offset, nativeLength);
            addSize(nativeBytes, length);
            const auto csv = indexRow(row);
            expectedIndexCRC.process_bytes(csv.data(), csv.size());
            addSize(expectedIndexBytes, csv.size());
            previous = id;
        }
        if (previous != cutoff || observedHeaderBytes != maxHeaderBytes ||
            metadataBytes != unsignedField(events, "MetadataBytes") ||
            nativeBytes != unsignedField(events, "NativeBytes") ||
            metadataCRC.checksum() != unsignedField(events, "MetadataCRC32") ||
            nativeCRC.checksum() != unsignedField(events, "NativeCRC32") ||
            expectedIndexBytes != indexBytes ||
            expectedIndexCRC.checksum() != indexCRC.checksum())
        {
            throw std::runtime_error("STEL event/index accounting mismatch");
        }
    }
    else if (version == 1)
    {
        // The v1 writer stored the durable cursor as the cutoff. After
        // recovering a torn tail, it could exceed the last retained ID.
        uint64_t previous = 0;
        for (const auto& segment : manifest.at("Segments"))
        {
            const auto [segmentName, segmentSize] = header();
            if (segmentName != segment.at("File").get<std::string>() ||
                segmentSize != unsignedField(segment, "Bytes"))
            {
                throw std::runtime_error("STEL archive segment mismatch");
            }
            const auto result = scan(input, segmentSize, nullptr, {}, false);
            if (result.partial || result.validBytes != segmentSize ||
                result.firstId != unsignedField(segment, "FirstStorageId") ||
                result.firstId <= previous || result.lastId > cutoff)
            {
                throw std::runtime_error("STEL archive record/cutoff mismatch");
            }
            previous = result.lastId;
            padding(segmentSize);
        }
    }
    else if (version == 2)
    {
        const auto& metadata = manifest.at("Metadata");
        const auto& native = manifest.at("Native");
        const auto expectedRecords = unsignedField(manifest, "RecordCount");
        const auto nativeBytes = unsignedField(native, "Bytes");
        const auto [metadataName, metadataBytes] = header();
        const auto archiveBytes = fs::file_size(archive);
        if (unsignedField(manifest, "HeaderBytes") != legacyWirePrefixBytes ||
            expectedRecords == 0 || metadataName != "records.jsonl" ||
            metadata.at("File") != metadataName ||
            metadataBytes != unsignedField(metadata, "Bytes") ||
            metadataBytes > archiveBytes || nativeBytes > archiveBytes)
        {
            throw std::runtime_error("Invalid STEL archive member metadata");
        }
        uint64_t remaining = metadataBytes;
        uint64_t previous = 0;
        uint64_t offset = 0;
        uint64_t count = 0;
        boost::crc_32_type metadataCRC;
        std::array<char, maxMetadataBytes + 128 + 2> line{};
        while (remaining != 0)
        {
            // getline includes the delimiter in gcount but replaces it with
            // NUL. Bound both the row and the remaining tar member, then
            // restore the newline for the checksum over the original bytes.
            const auto limit =
                std::min<uint64_t>(line.size() - 1, remaining) + 1;
            input.getline(line.data(), static_cast<std::streamsize>(limit));
            const auto bytes = input.gcount();
            if (!input || bytes <= 0 ||
                static_cast<uint64_t>(bytes) > remaining)
            {
                throw std::runtime_error("Incomplete STEL metadata row");
            }
            remaining -= static_cast<uint64_t>(bytes);
            line[static_cast<size_t>(bytes) - 1] = '\n';
            metadataCRC.process_bytes(line.data(), static_cast<size_t>(bytes));
            const auto row = nlohmann::json::parse(
                line.data(), line.data() + static_cast<size_t>(bytes) - 1);
            const auto id = unsignedField(row, "StorageId");
            const auto length = unsignedField(row, "STEL_NATIVE_LENGTH");
            const auto prefix = row.at("HeaderHex").get<std::string>();
            if (id == 0 || id <= previous || id > cutoff ||
                unsignedField(row, "Offset") != offset ||
                length > maxWireBytes - legacyWirePrefixBytes ||
                offset > nativeBytes || length > nativeBytes - offset ||
                unsignedField(row, "STEL_NATIVE_OFFSET") !=
                    legacyWirePrefixBytes ||
                unsignedField(row, "NSM_MESSAGE_LENGTH") !=
                    length + legacyWirePrefixBytes ||
                prefix.size() != 2 * legacyWirePrefixBytes ||
                prefix.find_first_not_of("0123456789abcdef") !=
                    std::string::npos)
            {
                throw std::runtime_error("Invalid STEL archive record");
            }
            offset += length;
            previous = id;
            if (++count > expectedRecords)
            {
                throw std::runtime_error("STEL archive record count mismatch");
            }
        }
        if (count != expectedRecords || previous != cutoff ||
            offset != nativeBytes ||
            metadataCRC.checksum() != unsignedField(metadata, "CRC32"))
        {
            throw std::runtime_error("STEL metadata checksum/count mismatch");
        }
        padding(metadataBytes);
        const auto [nativeName, length] = header();
        if (nativeName != "native.bin" || native.at("File") != nativeName ||
            length != nativeBytes)
        {
            throw std::runtime_error("STEL native archive member mismatch");
        }
        boost::crc_32_type nativeCRC;
        std::array<char, codecBufferBytes> buffer{};
        remaining = nativeBytes;
        while (remaining != 0)
        {
            const auto bytes = static_cast<size_t>(
                std::min<uint64_t>(buffer.size(), remaining));
            readExact(buffer.data(), bytes);
            nativeCRC.process_bytes(buffer.data(), bytes);
            remaining -= bytes;
        }
        if (nativeCRC.checksum() != unsignedField(native, "CRC32"))
        {
            throw std::runtime_error("STEL native checksum mismatch");
        }
        padding(nativeBytes);
    }
    else
    {
        throw std::runtime_error("Unsupported STEL archive format");
    }
    std::array<char, 1024> end{};
    readExact(end.data(), end.size());
    if (std::any_of(end.begin(), end.end(),
                    [](char byte) { return byte != 0; }) ||
        input.peek() != std::char_traits<char>::eof() || input.bad())
    {
        throw std::runtime_error("Invalid STEL archive ending");
    }
    if (codec)
    {
        if (version != 3 ||
            codec->bytesRead() != unsignedField(manifest, "DeclaredTarBytes"))
        {
            throw std::runtime_error("STEL expanded archive size mismatch");
        }
        codec->finish();
    }
    // A complete final filename follows the writer's file sync and rename.
    // Revalidate the bytes and establish a new durability barrier before a
    // recovered export is advertised as Completed.
    FD fd(open(archive.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    checked(fsync(fd.value), "STEL recovered archive sync");
    syncDirectory(archive.parent_path());
}

} // namespace nsm::stel
