// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#include "stel_store.hpp"
#include "stel_test_utils.hpp"
#include "tar_compress_lock.hpp"

#include <fcntl.h>
#include <sched.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <sstream>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

namespace
{
unsigned failingDataSyncs = 0;
unsigned failingDirectorySyncs = 0;
std::string countedStore;
unsigned storeWalks = 0;

static bool hasWorkMount()
{
    struct statx status{};
    return statx(AT_FDCWD, "/work", AT_SYMLINK_NOFOLLOW, STATX_TYPE, &status) ==
               0 &&
           S_ISDIR(status.stx_mode) &&
           (status.stx_attributes & STATX_ATTR_MOUNT_ROOT) != 0;
}
} // namespace

// GNU ld --wrap requires these link-time symbol names.
// NOLINTBEGIN(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,readability-identifier-naming)
extern "C" int __real_lstat(const char*, struct stat*);
extern "C" int __wrap_lstat(const char* path, struct stat* result)
{
    storeWalks += countedStore == path ? 1U : 0U;
    return __real_lstat(path, result);
}

extern "C" int __real_lstat64(const char*, struct stat64*);
extern "C" int __wrap_lstat64(const char* path, struct stat64* result)
{
    storeWalks += countedStore == path ? 1U : 0U;
    return __real_lstat64(path, result);
}

extern "C" int __real_fdatasync(int);
extern "C" int __wrap_fdatasync(int fd)
{
    if (failingDataSyncs != 0)
    {
        --failingDataSyncs;
        errno = EIO;
        return -1;
    }
    return __real_fdatasync(fd);
}
extern "C" int __real_fsync(int);
extern "C" int __wrap_fsync(int fd)
{
    if (failingDirectorySyncs != 0)
    {
        --failingDirectorySyncs;
        errno = EIO;
        return -1;
    }
    return __real_fsync(fd);
}
// NOLINTEND(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,readability-identifier-naming)

namespace nsm::stel
{
namespace fs = std::filesystem;
namespace
{
struct TarMember
{
    std::string name;
    std::string bytes;
};

// Exercise the public format using the installed standard tool, independently
// of Store's compressed-stream implementation. No shell interpretation.
static void transformZstd(const fs::path& source, const fs::path& destination,
                   bool decompress)
{
    const auto pid = fork();
    if (pid < 0)
    {
        throw std::runtime_error("Cannot fork test zstd");
    }
    if (pid == 0)
    {
        const int fd =
            open(destination.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd < 0 || dup2(fd, STDOUT_FILENO) < 0)
        {
            _exit(126);
        }
        close(fd);
        execlp("zstd", "zstd", "-q", "-c", decompress ? "-d" : "--check", "--",
               source.c_str(), nullptr);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0)
    {
        throw std::runtime_error("Test zstd failed");
    }
}

class ScopedPath
{
  public:
    explicit ScopedPath(const fs::path& directory)
    {
        if (const auto* path = std::getenv("PATH"); path != nullptr)
        {
            previous = path;
        }
        if (setenv("PATH", directory.c_str(), 1) != 0)
        {
            throw std::runtime_error("Cannot change test PATH");
        }
    }
    ~ScopedPath()
    {
        setenv("PATH", previous.c_str(), 1);
    }
    ScopedPath(const ScopedPath&) = delete;
    ScopedPath& operator=(const ScopedPath&) = delete;
    ScopedPath(ScopedPath&&) = delete;
    ScopedPath& operator=(ScopedPath&&) = delete;

  private:
    std::string previous;
};

// Read the public POSIX tar layout independently of the store's recovery
// parser.
static std::vector<TarMember> readTar(const fs::path& path)
{
    if (path.extension() == ".zst")
    {
        const auto plain = fs::path(path.string() + ".test-tar");
        transformZstd(path, plain, true);
        const auto result = readTar(plain);
        fs::remove(plain);
        return result;
    }
    std::ifstream input(path, std::ios::binary);
    std::vector<TarMember> members;
    std::array<char, 512> header{};
    while (input.read(header.data(), header.size()) && header[0] != '\0')
    {
        const auto size =
            std::stoull(std::string(header.data() + 124, 12), nullptr, 8);
        TarMember member{std::string(header.data()), std::string(size, '\0')};
        input.read(member.bytes.data(),
                   static_cast<std::streamsize>(member.bytes.size()));
        if (!input)
        {
            throw std::runtime_error("Truncated test archive member");
        }
        input.seekg(static_cast<std::streamoff>((512 - size % 512) % 512),
                    std::ios::cur);
        members.push_back(std::move(member));
    }
    return members;
}

static void writeTar(const fs::path& path, const std::vector<TarMember>& members)
{
    if (path.extension() == ".zst")
    {
        const auto plain = fs::path(path.string() + ".test-tar");
        writeTar(plain, members);
        transformZstd(plain, path, false);
        fs::remove(plain);
        return;
    }
    auto output = test::outputFile(path);
    const std::array<char, 1024> zeros{};
    for (const auto& member : members)
    {
        std::array<char, 512> header{};
        if (member.name.size() >= 100)
        {
            throw std::invalid_argument("Test tar member name is too long");
        }
        std::copy(member.name.begin(), member.name.end(), header.begin());
        std::snprintf(header.data() + 100, 8, "%07o", 0600);
        std::ostringstream sizeField;
        sizeField << std::oct << std::setfill('0') << std::setw(11)
                  << member.bytes.size();
        const auto sizeText = sizeField.str();
        if (sizeText.size() != 11)
        {
            throw std::invalid_argument("Test tar member is too large");
        }
        std::copy(sizeText.begin(), sizeText.end(), header.begin() + 124);
        std::fill_n(header.begin() + 148, 8, ' ');
        header[156] = '0';
        std::copy_n("ustar", 5, header.begin() + 257);
        const auto checksum = std::accumulate(
            header.begin(), header.end(), 0U, [](unsigned sum, char byte) {
                return sum + static_cast<unsigned char>(byte);
            });
        std::snprintf(header.data() + 148, 7, "%06o", checksum);
        output.write(header.data(), header.size());
        output.write(member.bytes.data(),
                     static_cast<std::streamsize>(member.bytes.size()));
        output.write(zeros.data(),
                     static_cast<std::streamsize>(
                         (512 - member.bytes.size() % 512) % 512));
    }
    output.write(zeros.data(), zeros.size());
    output.close();
}

static uint32_t archiveCrc(const std::string& bytes)
{
    uint32_t crc = 0xffffffffU;
    for (const auto byte : bytes)
    {
        crc ^= static_cast<unsigned char>(byte);
        for (unsigned bit = 0; bit < 8; ++bit)
        {
            crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xedb88320U : 0U);
        }
    }
    return ~crc;
}

static std::vector<nlohmann::json> eventRows(const std::vector<TarMember>& members)
{
    std::vector<nlohmann::json> rows;
    for (size_t index = 2; index < members.size(); index += 2)
    {
        rows.push_back(nlohmann::json::parse(members.at(index).bytes));
    }
    return rows;
}

static std::string csvField(const std::string& value)
{
    std::string result = "\"";
    for (const char byte : value)
    {
        result += byte;
        if (byte == '"')
        {
            result += byte;
        }
    }
    return result + '"';
}

// Recalculate outer integrity metadata after intentionally modifying inner
// fields. This distinguishes semantic validation from checksum rejection.
static void refreshManifest(std::vector<TarMember>& members, bool refreshCsv = true)
{
    std::string metadataBytes;
    std::string nativeBytes;
    std::string csv = "StorageId,GPU,MCTP_EID,STEL_SEQUENCE,STEL_RECORD_COUNT,"
                      "HMC_RECEIPT_REALTIME_MS,STEL_NATIVE_LENGTH,MetadataFile,"
                      "NativeFile\n";
    for (size_t index = 2; index < members.size(); index += 2)
    {
        const auto row = nlohmann::json::parse(members.at(index).bytes);
        metadataBytes += members[index].bytes;
        nativeBytes += members.at(index + 1).bytes;
        csv += row.at("StorageId").dump() + ',' +
               csvField(row.at("GPU_INVENTORY_PATH").get<std::string>()) + ',' +
               row.at("MCTP_EID").dump() + ',' +
               row.at("STEL_SEQUENCE").dump() + ',' +
               row.at("STEL_RECORD_COUNT").dump() + ',' +
               row.at("HMC_RECEIPT_REALTIME_MS").dump() + ',' +
               row.at("STEL_NATIVE_LENGTH").dump() + ',' +
               csvField(members[index].name) + ',' +
               csvField(members[index + 1].name) + '\n';
    }
    if (refreshCsv)
    {
        members.at(1).bytes = csv;
    }
    auto manifest = nlohmann::json::parse(members.at(0).bytes);
    manifest["Index"]["Bytes"] = members[1].bytes.size();
    manifest["Index"]["CRC32"] = archiveCrc(members[1].bytes);
    manifest["Events"]["MetadataBytes"] = metadataBytes.size();
    manifest["Events"]["MetadataCRC32"] = archiveCrc(metadataBytes);
    manifest["Events"]["NativeBytes"] = nativeBytes.size();
    manifest["Events"]["NativeCRC32"] = archiveCrc(nativeBytes);
    for (unsigned round = 0; round < 4; ++round)
    {
        members[0].bytes = manifest.dump() + '\n';
        uint64_t tarBytes = 1024;
        for (const auto& member : members)
        {
            tarBytes += 512 + ((member.bytes.size() + 511) / 512) * 512;
        }
        manifest["DeclaredTarBytes"] = tarBytes;
    }
    members[0].bytes = manifest.dump() + '\n';
}

static Metadata metadata(size_t wireSize)
{
    Metadata result;
    for (const auto* key :
         {"STEL_METADATA_VERSION",
          "NSM_MESSAGE_LENGTH",
          "STEL_NATIVE_OFFSET",
          "STEL_NATIVE_LENGTH",
          "NSM_MESSAGE_TYPE",
          "NSM_EVENT_ID",
          "NSM_EVENT_VERSION",
          "NSM_EVENT_CLASS",
          "NSM_EVENT_STATE",
          "NSM_EVENT_ACKR",
          "NSM_EVENT_DATA_LENGTH",
          "STEL_RECORD_VERSION",
          "STEL_LOG_TYPE",
          "STEL_RECORD_COUNT",
          "STEL_SEQUENCE",
          "STEL_FLAGS",
          "STEL_FIRMWARE_LOST",
          "MCTP_EID",
          "HMC_RECEIPT_REALTIME_MS",
          "HMC_RECEIPT_MONOTONIC_US",
          "HMC_RECEIVER_START_MONOTONIC_US",
          "HMC_SUBMISSION_UNCONFIRMED_TOTAL"})
    {
        result[key] = uint64_t{0};
    }
    result["STEL_METADATA_VERSION"] = uint64_t{1};
    result["NSM_MESSAGE_LENGTH"] = static_cast<uint64_t>(wireSize);
    result["STEL_NATIVE_OFFSET"] = uint64_t{19};
    result["STEL_NATIVE_LENGTH"] = static_cast<uint64_t>(wireSize - 19);
    result["NSM_CONFIGURATION_DEVICE_KEY"] = std::string("GPU_1");
    result["GPU_INVENTORY_PATH"] =
        std::string("/xyz/openbmc_project/inventory/GPU_1");
    return result;
}

static std::string readFile(const fs::path& path)
{
    std::ifstream input;
    input.exceptions(std::ios::badbit | std::ios::failbit);
    input.open(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

class STELStoreTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        auto directory = std::to_array("/dev/shm/stel-test-XXXXXX");
        const auto* path = mkdtemp(directory.data());
        ASSERT_NE(path, nullptr);
        root = path;
        config = {root / "store", "/dev/shm",     256ULL * 1024, 200ULL * 1024,
                  512ULL * 1024,  1024ULL * 1024, 32768,         0};
        store = std::make_unique<Store>(config, "test-boot-id");
    }
    void TearDown() override
    {
        store.reset();
        fs::remove_all(root);
    }
    std::vector<fs::path> segments() const
    {
        std::vector<fs::path> files;
        for (const auto& file :
             fs::directory_iterator(config.path / "resident"))
        {
            files.push_back(file.path());
        }
        std::sort(files.begin(), files.end());
        return files;
    }
    fs::path root;
    Config config{};
    std::unique_ptr<Store> store;
    std::vector<uint8_t> wire = std::vector<uint8_t>(266, 0xa5);
};

TEST_F(STELStoreTest, PreservesAllBytesTypedMetadataAndStorageIdentity)
{
    const auto input = metadata(wire.size());
    EXPECT_EQ(store->append(wire, input), 1);
    const auto records = Store::readSegment(segments().front());
    ASSERT_EQ(records.size(), 1);
    EXPECT_EQ(records.front().wire, wire);
    EXPECT_EQ(records.front().metadata.at("MCTP_EID"), 0);
    EXPECT_EQ(records.front().metadata.at("GPU_INVENTORY_PATH"),
              "/xyz/openbmc_project/inventory/GPU_1");
    EXPECT_EQ(records.front().metadata.at("HMC_BOOT_ID"), "test-boot-id");
    EXPECT_EQ(records.front().metadata.at("StorageId"), 1);
    store.reset();
    store = std::make_unique<Store>(config, "second-boot-id");
    EXPECT_EQ(store->append(wire, input), 2);
    EXPECT_EQ(Store::readSegment(segments().back()).back().id, 2);
}

TEST_F(STELStoreTest, RestoresAndExportsRecordsWithoutTransportMetadata)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    const std::vector<uint8_t> bytes{0x11, 0x22, 0x33, 0x44};
    auto fields = metadata(wire.size());
    EXPECT_EQ(store->append(wire, fields), 1);
    for (auto it = fields.begin(); it != fields.end();)
    {
        if (it->first.starts_with("NSM_") || it->first.starts_with("MCTP_"))
        {
            it = fields.erase(it);
        }
        else
        {
            ++it;
        }
    }
    fields["STEL_NATIVE_OFFSET"] = uint64_t{0};
    fields["STEL_NATIVE_LENGTH"] = uint64_t{bytes.size()};
    EXPECT_EQ(store->append(bytes, fields), 2);
    fields["STEL_NATIVE_OFFSET"] = uint64_t{2};
    fields["STEL_NATIVE_LENGTH"] = uint64_t{2};
    fields["ProducerDetail"] = std::string("diagnostic");
    fields["NSM_CONFIGURATION_DEVICE_KEY"] = uint64_t{5};
    fields["MCTP_EID"] = std::string("opaque EID");
    EXPECT_EQ(store->append(bytes, fields), 3);

    store.reset();
    store = std::make_unique<Store>(config, "second-boot-id");
    const auto records = Store::readSegment(segments().front());
    ASSERT_EQ(records.size(), 3);
    EXPECT_EQ(records[0].wire, wire);
    EXPECT_EQ(records[1].wire, bytes);
    EXPECT_EQ(records[2].wire, bytes);

    const auto snapshot = store->snapshot(57);
    Store::writeArchive(snapshot);
    const auto members = readTar(snapshot.archive);
    ASSERT_EQ(members.size(), 8);
    EXPECT_EQ(nlohmann::json::parse(members[0].bytes).at("HeaderBytes"), 19);
    EXPECT_NE(
        members[1].bytes.find("\"/xyz/openbmc_project/inventory/GPU_1\",,"),
        std::string::npos);
    EXPECT_EQ(members[4].name, "GPU_1/event_2.json");
    EXPECT_EQ(nlohmann::json::parse(members[4].bytes).at("HeaderHex"), "");
    EXPECT_EQ(members[5].bytes, std::string(bytes.begin(), bytes.end()));
    EXPECT_EQ(members[6].name, "GPU_1/event_3.json");
    const auto event = nlohmann::json::parse(members[6].bytes);
    EXPECT_EQ(event.at("HeaderHex"), "1122");
    EXPECT_EQ(event.at("ProducerDetail"), "diagnostic");
    EXPECT_EQ(event.at("NSM_CONFIGURATION_DEVICE_KEY"), 5);
    EXPECT_EQ(event.at("MCTP_EID"), "opaque EID");
    EXPECT_EQ(members[7].bytes, std::string(bytes.begin() + 2, bytes.end()));
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, AppendAndSnapshotMeasureStoreOncePerAdmission)
{
    const auto fields = metadata(wire.size());
    for (uint64_t id = 1; id <= 96; ++id)
    {
        ASSERT_EQ(store->append(wire, fields), id);
    }
    ASSERT_GT(segments().size(), 1U);

    countedStore = config.path.string();
    storeWalks = 0;
    EXPECT_EQ(store->append(wire, fields), 97);
    EXPECT_EQ(storeWalks, 1U);

    storeWalks = 0;
    const auto snapshot = store->snapshot(2);
    EXPECT_EQ(storeWalks, 2U);
    countedStore.clear();
    EXPECT_EQ(snapshot.segments.size(), segments().size());
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RejectsMalformedMetadataWithoutWriting)
{
    auto input = metadata(wire.size());
    input["StorageId"] = uint64_t{5};
    EXPECT_THROW(store->append(wire, input), std::invalid_argument);
    input = metadata(wire.size());
    input["STEL_NATIVE_LENGTH"] = uint64_t{248};
    EXPECT_THROW(store->append(wire, input), std::invalid_argument);
    input = metadata(wire.size());
    input["STEL_NATIVE_OFFSET"] = uint64_t{267};
    EXPECT_THROW(store->append(wire, input), std::invalid_argument);
    EXPECT_THROW(store->append({}, input), std::invalid_argument);
    input = metadata(wire.size());
    input["STEL_SEQUENCE"] = std::string("1");
    EXPECT_THROW(store->append(wire, input), std::invalid_argument);
    for (const auto* field :
         {"HMC_BOOT_ID", "HMC_STORAGE_REALTIME_US", "HeaderHex", "NativeFile",
          "NativeCRC32", "Offset", ""})
    {
        input = metadata(wire.size());
        input[field] = std::string("reserved");
        EXPECT_THROW(store->append(wire, input), std::invalid_argument);
    }
    input = metadata(wire.size());
    input["GPU_INVENTORY_PATH"] = std::string(1025, 'x');
    EXPECT_THROW(store->append(wire, input), std::invalid_argument);
    EXPECT_THROW(store->append(std::vector<uint8_t>(267), metadata(267)),
                 std::invalid_argument);
    EXPECT_TRUE(segments().empty());
}

TEST_F(STELStoreTest, PreservesProducerProtocolFixtureAndOptionalIdentities)
{
    // The independent Type4/event5 fixture also used by NSMD's producer test.
    const std::vector<uint8_t> bytes{
        0x10, 0xde, 0xc3, 0x89, 0x04, 0x01, 0x05, 0x02, 0x00, 0x00, 0x0b,
        0x01, 0x01, 0x00, 0x00, 0x01, 0x00, 0x34, 0x12, 0xaa, 0x00, 0xff};
    auto fields = metadata(bytes.size());
    fields["STEL_SEQUENCE"] = uint64_t{4660};
    fields["STEL_FLAGS"] = uint64_t{1};
    fields["STEL_FIRMWARE_LOST"] = uint64_t{1};
    fields["GPU_DEVICE_UUID"] = std::string("hardware-identity");
    fields["MCTP_ENDPOINT_UUID"] = std::string("transport-identity");
    store->append(bytes, fields);
    const auto record = Store::readSegment(segments().front()).front();
    EXPECT_EQ(record.wire, bytes);
    EXPECT_EQ(record.metadata.at("STEL_SEQUENCE"), 4660);
    EXPECT_EQ(record.metadata.at("GPU_DEVICE_UUID"), "hardware-identity");
    EXPECT_EQ(record.metadata.at("MCTP_ENDPOINT_UUID"), "transport-identity");
    EXPECT_EQ(std::vector<uint8_t>(record.wire.begin() + 19, record.wire.end()),
              (std::vector<uint8_t>{0xaa, 0x00, 0xff}));
}

TEST_F(STELStoreTest, RecoversIncompleteTailWithoutLosingEarlierRecords)
{
    store->append(wire, metadata(wire.size()));
    const auto path = segments().front();
    const auto size = fs::file_size(path);
    store.reset();
    {
        auto file = test::outputFile(path, std::ios::binary | std::ios::app);
        file << "STELR";
        file.close();
    }
    store = std::make_unique<Store>(config, "test-boot-id");
    EXPECT_EQ(fs::file_size(path), size);
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
    EXPECT_EQ(Store::readSegment(path).size(), 2);
}

TEST_F(STELStoreTest, ResumesAppendAfterIncompleteFirstFrame)
{
    const auto fields = metadata(wire.size());
    ASSERT_EQ(store->append(wire, fields), 1);
    store.reset();

    const auto path = config.path / "resident" / "00000000000000000002.stel";
    test::writeFile(path, "STELR");
    store = std::make_unique<Store>(config, "second-boot");
    ASSERT_EQ(fs::file_size(path), 0U);
    ASSERT_EQ(store->append(wire, fields), 2);
    const auto records = Store::readSegment(path);
    ASSERT_EQ(records.size(), 1U);
    EXPECT_EQ(records.front().id, 2);
    EXPECT_EQ(records.front().wire, wire);
}

TEST_F(STELStoreTest, FailedAppendRepairRequiresReopeningTheStore)
{
    const auto fields = metadata(wire.size());
    ASSERT_EQ(store->append(wire, fields), 1);
    failingDataSyncs = 2;
    EXPECT_THROW(store->append(wire, fields), std::system_error);
    EXPECT_EQ(failingDataSyncs, 0);
    failingDataSyncs = 0;
    EXPECT_TRUE(store->requiresRecovery());
    EXPECT_THROW(store->append(wire, fields), std::runtime_error);
    EXPECT_THROW(store->snapshot(1), std::runtime_error);

    store.reset();
    store = std::make_unique<Store>(config, "test-boot-id");
    EXPECT_FALSE(store->requiresRecovery());
    EXPECT_EQ(store->append(wire, fields), 3);
    EXPECT_EQ(Store::readSegment(segments().front()).size(), 3);
}

TEST_F(STELStoreTest, QuarantinesCorruptNewestSegmentAndKeepsExportsWorking)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    const auto fields = metadata(wire.size());
    ASSERT_EQ(store->append(wire, fields), 1);
    ASSERT_EQ(store->append(wire, fields), 2);
    // Pin the first segment to force the next record into a new one.
    const auto pin = store->snapshot(10);
    ASSERT_EQ(store->append(wire, fields), 3);
    store->finishSnapshot(pin);
    const auto before = segments();
    ASSERT_EQ(before.size(), 2);
    const auto allocation = store->allocatedBytes();
    store.reset();

    const auto original = readFile(before.front());
    auto corrupted = readFile(before.back());
    ASSERT_FALSE(corrupted.empty());
    corrupted.back() ^= 1;
    test::writeFile(before.back(), corrupted);
    const auto quarantine =
        config.path / ".quarantine" / before.back().filename();
    const auto sequence = config.path / ".sequence";
    ASSERT_EQ(readFile(sequence), "3\n");

    auto resumedWire = wire;
    resumedWire.back() ^= 2;
    const auto assertArchive =
        [&](uint32_t dumpId, const std::vector<uint64_t>& expected) {
            const auto snapshot = store->snapshot(dumpId);
            ASSERT_NO_THROW(Store::writeArchive(snapshot));
            EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
            const auto members = readTar(snapshot.archive);
            ASSERT_EQ(members.size(), 2 + expected.size() * 2);
            ASSERT_EQ(members[0].name, "manifest.json");
            ASSERT_EQ(members[1].name, "index.csv");
            const auto manifest = nlohmann::json::parse(members[0].bytes);
            EXPECT_EQ(manifest.at("RecordCount"), expected.size());
            EXPECT_EQ(manifest.at("CutoffStorageId"), expected.back());
            const auto rows = eventRows(members);
            ASSERT_EQ(rows.size(), expected.size());
            for (size_t index = 0; index < expected.size(); ++index)
            {
                const auto id = expected[index];
                const auto& bytes = id == 4 ? resumedWire : wire;
                EXPECT_EQ(rows[index].at("StorageId"), id);
                EXPECT_EQ(members[3 + index * 2].bytes,
                          std::string(bytes.begin() + 19, bytes.end()));
            }
            store->finishSnapshot(snapshot);
        };

    store = std::make_unique<Store>(config, "second-boot");
    EXPECT_FALSE(store->requiresRecovery());
    EXPECT_EQ(segments(), std::vector<fs::path>{before.front()});
    EXPECT_EQ(readFile(before.front()), original);
    EXPECT_EQ(readFile(quarantine), corrupted);
    EXPECT_EQ(readFile(sequence), "3\n");
    EXPECT_GE(store->allocatedBytes(), allocation);
    ASSERT_NO_FATAL_FAILURE(assertArchive(11, {1, 2}));

    ASSERT_EQ(store->append(resumedWire, fields), 4);
    const auto after = segments();
    EXPECT_EQ(after, std::vector<fs::path>{before.front()});
    EXPECT_TRUE(readFile(before.front()).starts_with(original));
    const auto resumed = Store::readSegment(before.front());
    ASSERT_EQ(resumed.size(), 3U);
    EXPECT_EQ(resumed.back().id, 4);
    EXPECT_EQ(resumed.back().wire, resumedWire);
    EXPECT_EQ(readFile(quarantine), corrupted);
    EXPECT_EQ(readFile(sequence), "4\n");
    ASSERT_NO_FATAL_FAILURE(assertArchive(12, {1, 2, 4}));

    store.reset();
    store = std::make_unique<Store>(config, "third-boot");
    EXPECT_EQ(segments(), after);
    EXPECT_EQ(readFile(quarantine), corrupted);
    EXPECT_EQ(readFile(sequence), "4\n");
    ASSERT_NO_FATAL_FAILURE(assertArchive(13, {1, 2, 4}));
    EXPECT_EQ(store->append(wire, fields), 5);
}

TEST_F(STELStoreTest, QuarantinesIncompleteSealedSegmentWithinValidHistory)
{
    const auto fields = metadata(wire.size());
    ASSERT_EQ(store->append(wire, fields), 1);
    for (uint64_t id = 2; id <= 3; ++id)
    {
        const auto pin = store->snapshot(20);
        ASSERT_EQ(store->append(wire, fields), id);
        store->finishSnapshot(pin);
    }
    const auto before = segments();
    ASSERT_EQ(before.size(), 3);
    const auto first = readFile(before.front());
    const auto last = readFile(before.back());
    store.reset();
    fs::resize_file(before[1], fs::file_size(before[1]) - 1);
    const auto partial = readFile(before[1]);

    store = std::make_unique<Store>(config, "second-boot");
    EXPECT_EQ(segments(), (std::vector{before.front(), before.back()}));
    EXPECT_EQ(readFile(before.front()), first);
    EXPECT_EQ(readFile(before.back()), last);
    EXPECT_EQ(readFile(config.path / ".quarantine" / before[1].filename()),
              partial);
    const auto pin = store->snapshot(21);
    const auto manifest = nlohmann::json::parse(pin.manifest);
    EXPECT_EQ(manifest.at("RecordCount"), 2);
    EXPECT_EQ(manifest.at("CutoffStorageId"), 3);
    store->finishSnapshot(pin);
    EXPECT_EQ(store->append(wire, fields), 4);
}

TEST_F(STELStoreTest, QuarantinedBytesStillConsumeHistoryAllowance)
{
    const auto fields = metadata(wire.size());
    ASSERT_EQ(store->append(wire, fields), 1);
    const auto path = segments().front();
    store.reset();
    config.historyBytes = 64ULL * 1024;
    config.highWaterBytes = 48ULL * 1024;
    const auto malformed = std::string(60ULL * 1024, 'x');
    test::writeFile(path, malformed);

    store = std::make_unique<Store>(config, "second-boot");
    EXPECT_TRUE(segments().empty());
    EXPECT_GE(store->allocatedBytes(), malformed.size());
    EXPECT_THROW(store->append(wire, fields), QuotaError);
    EXPECT_TRUE(segments().empty());
    EXPECT_EQ(readFile(config.path / ".sequence"), "1\n");
    EXPECT_EQ(readFile(config.path / ".quarantine" / path.filename()),
              malformed);
}

TEST_F(STELStoreTest, CorruptSegmentWithoutCursorCannotReuseIdentities)
{
    ASSERT_EQ(store->append(wire, metadata(wire.size())), 1);
    const auto path = segments().front();
    store.reset();
    fs::remove(config.path / ".sequence");
    auto corrupted = readFile(path);
    ASSERT_FALSE(corrupted.empty());
    corrupted.back() ^= 1;
    test::writeFile(path, corrupted);

    EXPECT_THROW(Store(config, "test-boot-id"), std::runtime_error);
    EXPECT_EQ(readFile(path), corrupted);
}

TEST_F(STELStoreTest, PersistsVerifiedPrefixIdentityBeforeQuarantine)
{
    const auto fields = metadata(wire.size());
    for (uint64_t id = 1; id <= 3; ++id)
    {
        ASSERT_EQ(store->append(wire, fields), id);
    }
    const auto saved = segments();
    ASSERT_EQ(saved.size(), 1);
    store.reset();

    // Simulate an older identity cursor with further frames on disk.
    const auto sequence = config.path / ".sequence";
    test::writeFile(sequence, "1\n");
    auto corrupted = readFile(saved.front());
    ASSERT_FALSE(corrupted.empty());
    corrupted.back() ^= 1;
    test::writeFile(saved.front(), corrupted);

    store = std::make_unique<Store>(config, "second-boot");
    EXPECT_TRUE(segments().empty());
    EXPECT_EQ(readFile(sequence), "2\n");
    store.reset();
    store = std::make_unique<Store>(config, "third-boot");
    EXPECT_EQ(store->append(wire, fields), 3);
}

TEST_F(STELStoreTest, ReclaimsOldestSegmentsBeforeWritingBeyondBudget)
{
    store.reset();
    config.historyBytes = 96ULL * 1024;
    config.highWaterBytes = 80ULL * 1024;
    store = std::make_unique<Store>(config, "test-boot-id");
    for (size_t i = 0; i < 300; ++i)
    {
        EXPECT_EQ(store->append(wire, metadata(wire.size())), i + 1);
        EXPECT_LE(store->allocatedBytes(), config.totalBytes);
    }
    const auto files = segments();
    ASSERT_FALSE(files.empty());
    EXPECT_GT(Store::readSegment(files.front()).front().id, 1);
    EXPECT_EQ(Store::readSegment(files.back()).back().id, 300);
    EXPECT_LE(files.size(), 3);
}

TEST_F(STELStoreTest, SnapshotIsCompleteAndDoesNotIncludeLaterRecords)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    for (size_t i = 0; i < 50; ++i)
    {
        store->append(wire, metadata(wire.size()));
    }
    const auto snapshot = store->snapshot(7);
    store->append(wire, metadata(wire.size()));
    size_t count = 0;
    for (const auto& path : snapshot.segments)
    {
        for (const auto& record : Store::readSegment(path))
        {
            EXPECT_LE(record.id, 50);
            ++count;
        }
    }
    EXPECT_EQ(count, 50);
    Store::writeArchive(snapshot);
    EXPECT_LE(fs::file_size(snapshot.archive), snapshot.archiveBytes);
    EXPECT_EQ(nlohmann::json::parse(snapshot.manifest).at("CutoffStorageId"),
              50);
    store->finishSnapshot(snapshot);
    EXPECT_EQ(Store::readSegment(segments().back()).back().id, 51);
    EXPECT_EQ(store->archives().size(), 1);
}

TEST_F(STELStoreTest, ExternalEmptyHistoryExportsManifestAndIndexOnly)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }
    store.reset();
    config.externalExports = true;
    config.exportBytes = 0;
    store = std::make_unique<Store>(config, "test-boot-id");
    for (const bool cleared : {false, true})
    {
        SCOPED_TRACE(cleared);
        if (cleared)
        {
            ASSERT_EQ(store->append(wire, metadata(wire.size())), 1);
            store->clearHistory();
            store.reset();
            store = std::make_unique<Store>(config, "second-boot-id");
        }
        auto snapshot = store->snapshot(cleared ? 2 : 1);
        snapshot.archiveBytes = 64 * 1024; // The collector supplies this limit.
        EXPECT_TRUE(snapshot.segments.empty());
        EXPECT_THROW(store->snapshot(3), std::runtime_error);
        EXPECT_THROW(store->clearHistory(), ArchiveBusy);
        const auto output = root /
                            (cleared ? "cleared.tar.zst" : "empty.tar.zst");
        const test::OwnedFd fd(open(
            output.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
        ASSERT_GE(fd.get(), 0);
        ASSERT_NO_THROW(Store::writeArchive(snapshot, fd.get()));
        const auto members = readTar(output);
        ASSERT_EQ(members.size(), 2);
        EXPECT_EQ(members[0].name, "manifest.json");
        const auto manifest = nlohmann::json::parse(members[0].bytes);
        EXPECT_EQ(manifest.at("RecordCount"), 0);
        EXPECT_EQ(manifest.at("CutoffStorageId"), 0);
        EXPECT_EQ(manifest.at("HeaderBytes"), 0);
        EXPECT_EQ(members[1].name, "index.csv");
        EXPECT_EQ(
            std::count(members[1].bytes.begin(), members[1].bytes.end(), '\n'),
            1);
        EXPECT_NO_THROW(Store::reconcileArchive(output));
        for (const auto* field :
             {"RecordCount", "CutoffStorageId", "HeaderBytes"})
        {
            auto invalid = members;
            auto changed = manifest;
            changed[field] = 1;
            invalid[0].bytes = changed.dump(2) + '\n';
            const auto path = root / "invalid-empty.tar.zst";
            writeTar(path, invalid);
            EXPECT_THROW(Store::reconcileArchive(path), std::exception);
        }
        store->finishSnapshot(snapshot);
        EXPECT_TRUE(fs::is_empty(config.path / ".snapshots"));
        EXPECT_TRUE(segments().empty());
        EXPECT_EQ(fs::exists(config.path / ".sequence"), cleared);
    }
    EXPECT_EQ(readFile(config.path / ".sequence"), "1\n");
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
    EXPECT_EQ(Store::readSegment(segments().front()).front().wire, wire);
}

TEST_F(STELStoreTest, EmptySnapshotSyncFailureDoesNotBecomeSuccessfulExport)
{
    failingDirectorySyncs = 1;
    EXPECT_THROW(store->snapshot(1), std::system_error);
    EXPECT_EQ(failingDirectorySyncs, 0);
    failingDirectorySyncs = 0;
    EXPECT_TRUE(fs::is_empty(config.path / ".snapshots"));
    EXPECT_TRUE(store->archives().empty());
    const auto snapshot = store->snapshot(2);
    EXPECT_EQ(nlohmann::json::parse(snapshot.manifest).at("RecordCount"), 0);
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, EmptySnapshotStillEnforcesFreeSpaceReserve)
{
    store.reset();
    config.filesystemReserveBytes = fs::space(config.path).capacity +
                                    config.historyBytes;
    store = std::make_unique<Store>(config, "test-boot-id");
    EXPECT_THROW(store->snapshot(1), QuotaError);
    EXPECT_TRUE(fs::is_empty(config.path / ".snapshots"));
    EXPECT_TRUE(store->archives().empty());
    EXPECT_FALSE(fs::exists(config.path / ".sequence"));
}

TEST_F(STELStoreTest, ExternalArchiveLeavesExportFilesOwnedByTheCollector)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }
    store.reset();
    config.externalExports = true;
    config.exportBytes = 0;
    config.totalBytes = config.historyBytes + config.segmentBytes + 65536;
    const auto oldArchive = config.path / "exports/1/.partial";
    fs::create_directories(oldArchive.parent_path());
    test::writeFile(oldArchive, "previous archive");

    store = std::make_unique<Store>(config, "test-boot-id");
    ASSERT_EQ(store->append(wire, metadata(wire.size())), 1);
    constexpr uint64_t destinationBudget = 64 * 1024;
    auto snapshot = store->snapshot(1);
    EXPECT_EQ(readFile(snapshot.directory / snapshotManifestName),
              snapshot.manifest);
    snapshot.archiveBytes = destinationBudget;
    EXPECT_TRUE(snapshot.archive.empty());
    ASSERT_EQ(store->append(wire, metadata(wire.size())), 2);

    const auto output = root / "pdc-archive.tar.zst";
    test::OwnedFd fd(open(output.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600));
    ASSERT_GE(fd.get(), 0);
    ASSERT_NO_THROW(Store::writeArchive(snapshot, fd.get()));
    ASSERT_NO_THROW(Store::reconcileArchive(output));
    store->finishSnapshot(snapshot);
    EXPECT_FALSE(fs::exists(snapshot.directory));
    store->clearHistory();
    EXPECT_TRUE(fs::exists(output));
    EXPECT_EQ(readFile(oldArchive), "previous archive");
}

TEST_F(STELStoreTest, ExternalSnapshotDirectoryDoesNotFenceRestart)
{
    store.reset();
    config.externalExports = true;
    config.exportBytes = 0;
    config.totalBytes = config.historyBytes + config.segmentBytes + 65536;
    store = std::make_unique<Store>(config, "test-boot-id");
    ASSERT_EQ(store->append(wire, metadata(wire.size())), 1);

    const auto snapshot = store->snapshot(1);
    test::OwnedFd directory(
        open(snapshot.directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    ASSERT_GE(directory.get(), 0);
    ASSERT_FALSE(snapshot.segments.empty());
    const auto segmentName = snapshot.segments.front().filename();
    test::OwnedFd manifest(
        openat(directory.get(), snapshotManifestName, O_RDONLY | O_CLOEXEC));
    ASSERT_GE(manifest.get(), 0);

    store.reset();
    store = std::make_unique<Store>(config, "test-boot-id");
    EXPECT_FALSE(fs::exists(snapshot.directory));
    test::OwnedFd segment(
        openat(directory.get(), segmentName.c_str(), O_RDONLY | O_CLOEXEC));
    EXPECT_LT(segment.get(), 0);
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
}

TEST_F(STELStoreTest, StandardArchivePreservesNativeBytesAndOriginalWire)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    std::vector<std::vector<uint8_t>> inputs{
        std::vector<uint8_t>(19, 0), std::vector<uint8_t>(22, 0),
        std::vector<uint8_t>(266, 0)};
    for (size_t index = 0; index < inputs.size(); ++index)
    {
        auto& bytes = inputs[index];
        std::iota(bytes.begin(), bytes.end(), static_cast<uint8_t>(index));
        auto fields = metadata(bytes.size());
        fields["GPU_INVENTORY_PATH"] = std::string("GPU,quoted\"\r\n");
        fields["STEL_SEQUENCE"] = static_cast<uint64_t>(90 + index);
        // One NSM event can contain several firmware records; it still has
        // exactly one JSON/binary pair in the customer archive.
        fields["STEL_RECORD_COUNT"] = static_cast<uint64_t>(index + 1);
        EXPECT_EQ(store->append(bytes, fields), index + 1);
    }
    std::vector<Record> expected;
    for (const auto& segment : segments())
    {
        const auto records = Store::readSegment(segment);
        expected.insert(expected.end(), records.begin(), records.end());
    }
    const auto snapshot = store->snapshot(50);
    store->append(wire, metadata(wire.size()));
    Store::writeArchive(snapshot);
    EXPECT_EQ(snapshot.archive.extension(), ".zst");
    const auto members = readTar(snapshot.archive);
    ASSERT_EQ(members.size(), 2 + 2 * inputs.size());
    EXPECT_EQ(members[0].name, "manifest.json");
    EXPECT_EQ(members[1].name, "index.csv");
    const auto manifest = nlohmann::json::parse(members[0].bytes);
    EXPECT_EQ(manifest.at("Format"), "STEL-archive");
    EXPECT_EQ(manifest.at("Version"), 3);
    EXPECT_EQ(manifest.at("HeaderBytes"), 19);
    EXPECT_EQ(manifest.at("RecordCount"), inputs.size());
    EXPECT_EQ(manifest.at("CutoffStorageId"), 3);
    EXPECT_EQ(manifest.at("HMC_BOOT_ID"), "test-boot-id");
    EXPECT_EQ(manifest.at("Index").at("File"), members[1].name);
    EXPECT_EQ(manifest.at("Index").at("Bytes"), members[1].bytes.size());
    EXPECT_EQ(manifest.at("Index").at("CRC32"), archiveCrc(members[1].bytes));
    EXPECT_NE(members[1].bytes.find("\"GPU,quoted\"\"\r\n\""),
              std::string::npos);
    const auto rows = eventRows(members);
    ASSERT_EQ(rows.size(), expected.size());
    std::string allMetadata;
    std::string allNative;
    for (size_t index = 0; index < rows.size(); ++index)
    {
        SCOPED_TRACE(index);
        const auto base = "GPU_1/event_" + std::to_string(index + 1);
        const auto& json = members[2 + 2 * index];
        const auto& native = members[3 + 2 * index];
        EXPECT_EQ(json.name, base + ".json");
        EXPECT_EQ(native.name, base + ".bin");
        auto originalMetadata = rows[index];
        originalMetadata.erase("HeaderHex");
        originalMetadata.erase("NativeFile");
        originalMetadata.erase("NativeCRC32");
        EXPECT_EQ(originalMetadata, expected[index].metadata);
        EXPECT_FALSE(rows[index].contains("Offset"));
        EXPECT_EQ(rows[index].at("NativeFile"), native.name);
        EXPECT_EQ(rows[index].at("NativeCRC32"), archiveCrc(native.bytes));
        EXPECT_EQ(rows[index].at("STEL_NATIVE_LENGTH"),
                  inputs[index].size() - 19);
        const auto hex = rows[index].at("HeaderHex").get<std::string>();
        ASSERT_EQ(hex.size(), 38);
        EXPECT_EQ(hex.find_first_not_of("0123456789abcdef"), std::string::npos);
        std::vector<uint8_t> restored;
        for (size_t i = 0; i < hex.size(); i += 2)
        {
            restored.push_back(std::stoul(hex.substr(i, 2), nullptr, 16));
        }
        restored.insert(restored.end(), native.bytes.begin(),
                        native.bytes.end());
        EXPECT_EQ(restored, inputs[index]);
        allMetadata += json.bytes;
        allNative += native.bytes;
    }
    EXPECT_EQ(manifest.at("Events").at("MetadataBytes"), allMetadata.size());
    EXPECT_EQ(manifest.at("Events").at("MetadataCRC32"),
              archiveCrc(allMetadata));
    EXPECT_EQ(manifest.at("Events").at("NativeBytes"), allNative.size());
    EXPECT_EQ(manifest.at("Events").at("NativeCRC32"), archiveCrc(allNative));
    auto rebuilt = members;
    refreshManifest(rebuilt);
    EXPECT_EQ(rebuilt[1].bytes, members[1].bytes);
    EXPECT_EQ(nlohmann::json::parse(rebuilt[0].bytes),
              nlohmann::json::parse(members[0].bytes));
    const auto independentlyPacked = root / "independently-packed.tar.zst";
    writeTar(independentlyPacked, rebuilt);
    EXPECT_NO_THROW(Store::reconcileArchive(independentlyPacked));
    EXPECT_LE(fs::file_size(snapshot.archive), snapshot.archiveBytes);
    EXPECT_EQ(
        std::distance(fs::directory_iterator(snapshot.archive.parent_path()),
                      fs::directory_iterator{}),
        1);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, ArchivePreservesBytesAcrossBufferedMemberBoundaries)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store.reset();
    config.historyBytes = 1024ULL * 1024;
    config.highWaterBytes = 900ULL * 1024;
    config.exportBytes = 2 * 1024ULL * 1024;
    config.totalBytes = 3 * 1024ULL * 1024;
    store = std::make_unique<Store>(config, "test-boot-id");
    std::string expectedNative;
    for (size_t index = 0; index < 300; ++index)
    {
        std::vector<uint8_t> bytes(266);
        std::iota(bytes.begin(), bytes.end(), static_cast<uint8_t>(index));
        auto fields = metadata(bytes.size());
        fields["STEL_SEQUENCE"] = static_cast<uint64_t>(index);
        EXPECT_EQ(store->append(bytes, fields), index + 1);
        expectedNative.append(bytes.begin() + 19, bytes.end());
    }
    const auto snapshot = store->snapshot(60);
    Store::writeArchive(snapshot);
    const auto members = readTar(snapshot.archive);
    ASSERT_EQ(members.size(), 602);
    const auto rows = eventRows(members);
    ASSERT_EQ(rows.size(), 300);
    std::string actualNative;
    std::string allMetadata;
    for (size_t index = 0; index < rows.size(); ++index)
    {
        EXPECT_EQ(rows[index].at("StorageId"), index + 1);
        EXPECT_EQ(rows[index].at("STEL_SEQUENCE"), index);
        EXPECT_EQ(rows[index].at("STEL_NATIVE_LENGTH"), 247);
        allMetadata += members[2 + 2 * index].bytes;
        actualNative += members[3 + 2 * index].bytes;
    }
    EXPECT_GT(allMetadata.size(), 65536);
    EXPECT_GT(actualNative.size(), 65536);
    EXPECT_EQ(actualNative, expectedNative);
    const auto manifest = nlohmann::json::parse(members[0].bytes);
    EXPECT_EQ(manifest.at("Events").at("MetadataBytes"), allMetadata.size());
    EXPECT_EQ(manifest.at("Events").at("MetadataCRC32"),
              archiveCrc(allMetadata));
    EXPECT_EQ(manifest.at("Events").at("NativeBytes"), expectedNative.size());
    EXPECT_EQ(manifest.at("Events").at("NativeCRC32"),
              archiveCrc(expectedNative));
    EXPECT_LE(fs::file_size(snapshot.archive), snapshot.archiveBytes);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, ArchiveContainsValidEmptyNativePayload)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    const std::vector<uint8_t> emptyPayload(19, 0);
    store->append(emptyPayload, metadata(emptyPayload.size()));
    const auto snapshot = store->snapshot(51);
    Store::writeArchive(snapshot);
    const auto members = readTar(snapshot.archive);
    ASSERT_EQ(members.size(), 4);
    EXPECT_TRUE(members[3].bytes.empty());
    const auto manifest = nlohmann::json::parse(members[0].bytes);
    EXPECT_EQ(manifest.at("Events").at("NativeCRC32"), 0);
    const auto rows = eventRows(members);
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].at("NativeCRC32"), 0);
    EXPECT_EQ(rows[0].at("STEL_NATIVE_LENGTH"), 0);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, ArchiveReservationCoversMaximumEscapedMetadata)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    auto fields = metadata(wire.size());
    for (auto& [key, value] : fields)
    {
        if (std::holds_alternative<uint64_t>(value))
        {
            value = std::numeric_limits<uint64_t>::max();
        }
    }
    fields["STEL_METADATA_VERSION"] = uint64_t{1};
    fields["NSM_MESSAGE_LENGTH"] = uint64_t{266};
    fields["STEL_NATIVE_OFFSET"] = uint64_t{19};
    fields["STEL_NATIVE_LENGTH"] = uint64_t{247};
    fields["MCTP_EID"] = uint64_t{255};
    fields["STEL_FIRMWARE_LOST"] = uint64_t{1};
    for (const auto* key :
         {"NSM_CONFIGURATION_DEVICE_KEY", "GPU_INVENTORY_PATH",
          "GPU_DEVICE_UUID", "MCTP_ENDPOINT_UUID"})
    {
        fields[key] = std::string(1024, '\x01');
    }
    EXPECT_NO_THROW(store->append(wire, fields));
    const auto expected = Store::readSegment(segments().front()).front();
    const auto snapshot = store->snapshot(55);
    Store::writeArchive(snapshot);
    const auto members = readTar(snapshot.archive);
    ASSERT_EQ(members.size(), 4);
    const auto rows = eventRows(members);
    ASSERT_EQ(rows.size(), 1);
    auto original = rows[0];
    original.erase("HeaderHex");
    original.erase("NativeFile");
    original.erase("NativeCRC32");
    EXPECT_EQ(original, expected.metadata);
    EXPECT_EQ(members[2].name, "GPU_unknown/event_1.json");
    EXPECT_LE(fs::file_size(snapshot.archive), snapshot.archiveBytes);
    EXPECT_LE(store->allocatedBytes(), config.totalBytes);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RecoveryRejectsChangedIndexMetadataAndNativePayload)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(52);
    Store::writeArchive(snapshot);
    const auto valid = readTar(snapshot.archive);
    ASSERT_EQ(valid.size(), 4);
    for (const auto member : {1U, 2U, 3U})
    {
        SCOPED_TRACE(member);
        auto damaged = valid;
        ASSERT_FALSE(damaged[member].bytes.empty());
        damaged[member].bytes[damaged[member].bytes.size() / 2] ^= 1;
        const auto archive =
            root / ("corrupt-" + std::to_string(member) + ".tar.zst");
        writeTar(archive, damaged);
        EXPECT_THROW(Store::reconcileArchive(archive), std::exception);
        EXPECT_TRUE(fs::exists(archive));
    }
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RecoveryRejectsInvalidNamesOrderHeadersAndCutoff)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(53);
    Store::writeArchive(snapshot);
    const auto valid = readTar(snapshot.archive);
    ASSERT_EQ(valid.size(), 6);
    for (unsigned scenario = 0; scenario < 11; ++scenario)
    {
        SCOPED_TRACE(scenario);
        auto changed = valid;
        auto row = nlohmann::json::parse(changed[2].bytes);
        switch (scenario)
        {
            case 0:
                row["Offset"] = 0;
                break;
            case 1:
                row["StorageId"] = 2;
                break;
            case 2:
                std::swap(changed[2], changed[4]);
                std::swap(changed[3], changed[5]);
                row = nlohmann::json::parse(changed[2].bytes);
                break;
            case 3:
                row["HeaderHex"] = std::string(38, 'z');
                break;
            case 4:
                row["STEL_NATIVE_LENGTH"] = wire.size();
                break;
            case 5:
                row["StorageId"] = 3;
                break;
            case 6:
                changed[2].name = "../event_1.json";
                break;
            case 7:
                changed[3].name = "GPU_1/../../event_1.bin";
                row["NativeFile"] = changed[3].name;
                break;
            case 8:
                row["NativeCRC32"] = 0;
                break;
            case 9:
                row["NativeFile"] = "GPU_1/event_2.bin";
                break;
            default:
                row["HeaderHex"] = std::string(40, 'a');
        }
        changed[2].bytes = row.dump() + '\n';
        refreshManifest(changed);
        const auto archive =
            root / ("invalid-" + std::to_string(scenario) + ".tar.zst");
        writeTar(archive, changed);
        EXPECT_THROW(Store::reconcileArchive(archive), std::exception);
    }
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RecoveryChecksIndexAgainstEventMetadata)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(56);
    Store::writeArchive(snapshot);
    auto changed = readTar(snapshot.archive);
    auto row = nlohmann::json::parse(changed[2].bytes);
    row["STEL_SEQUENCE"] = 1234;
    changed[2].bytes = row.dump() + '\n';
    refreshManifest(changed, false);
    const auto archive = root / "stale-index.tar.zst";
    writeTar(archive, changed);
    EXPECT_THROW(Store::reconcileArchive(archive), std::exception);
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RecoversLegacyVersionOneArchiveAndContinuesHistory)
{
    store->append(wire, metadata(wire.size()));
    auto snapshot = store->snapshot(54);
    snapshot.archive.replace_extension(); // Historical uncompressed .tar.
    const auto path = snapshot.segments.front();
    std::ifstream input(path, std::ios::binary);
    const std::string frame{std::istreambuf_iterator<char>(input), {}};
    const auto member = "records/" + path.filename().string();
    const nlohmann::json legacy{
        {"Format", "STEL-archive"},
        {"Version", 1},
        {"CutoffStorageId", 1},
        {"HMC_BOOT_ID", "previous-release-boot"},
        {"Frame",
         {{"Magic", "STELREC1"},
          {"ByteOrder", "big-endian"},
          {"HeaderBytes", 28},
          {"Checksum", "CRC32(header[0:24]+metadata+wire)"}}},
        {"Segments",
         {{{"File", member}, {"FirstStorageId", 1}, {"Bytes", frame.size()}}}}};
    writeTar(snapshot.archive,
             {{"manifest.json", legacy.dump() + '\n'}, {member, frame}});
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    // A legacy writer can retain the previous cursor after recovering a torn
    // tail. Reopening its archive must accept the final retained ID below it.
    auto cursorManifest = legacy;
    cursorManifest["CutoffStorageId"] = 2;
    writeTar(snapshot.archive, {{"manifest.json", cursorManifest.dump() + '\n'},
                                {member, frame}});
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
    store.reset();
    store = std::make_unique<Store>(config, "new-release-boot");
    EXPECT_EQ(store->archives(), std::vector<fs::path>{snapshot.archive});
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
    EXPECT_EQ(Store::readSegment(segments().back()).back().wire, wire);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
}

TEST_F(STELStoreTest, RecoversLegacyVersionTwoArchiveAndRejectsBadOffset)
{
    store->append(wire, metadata(wire.size()));
    auto snapshot = store->snapshot(57);
    snapshot.archive.replace_extension();
    const auto record = Store::readSegment(snapshot.segments.front()).front();
    auto row = record.metadata;
    row["Offset"] = 0;
    row["HeaderHex"] = std::string(38, 'a');
    // The input fixture is 0xa5, so preserve its actual header.
    for (size_t index = 1; index < 38; index += 2)
    {
        row["HeaderHex"].get_ref<std::string&>()[index] = '5';
    }
    const std::string native(wire.begin() + 19, wire.end());
    const auto metadataText = row.dump() + '\n';
    nlohmann::json manifest{
        {"Format", "STEL-archive"},
        {"Version", 2},
        {"HeaderBytes", 19},
        {"CutoffStorageId", 1},
        {"RecordCount", 1},
        {"HMC_BOOT_ID", "previous-release-boot"},
        {"Metadata",
         {{"File", "records.jsonl"},
          {"Bytes", metadataText.size()},
          {"CRC32", archiveCrc(metadataText)}}},
        {"Native",
         {{"File", "native.bin"},
          {"Bytes", native.size()},
          {"CRC32", archiveCrc(native)}}}};
    writeTar(snapshot.archive, {{"manifest.json", manifest.dump() + '\n'},
                                {"records.jsonl", metadataText},
                                {"native.bin", native}});
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
    store.reset();
    store = std::make_unique<Store>(config, "new-release-boot");
    EXPECT_EQ(store->archives(), std::vector<fs::path>{snapshot.archive});
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
    row["Offset"] = 1;
    const auto damagedText = row.dump() + '\n';
    manifest["Metadata"]["Bytes"] = damagedText.size();
    manifest["Metadata"]["CRC32"] = archiveCrc(damagedText);
    const auto invalid = root / "invalid-v2.tar";
    writeTar(invalid, {{"manifest.json", manifest.dump() + '\n'},
                       {"records.jsonl", damagedText},
                       {"native.bin", native}});
    EXPECT_THROW(Store::reconcileArchive(invalid), std::exception);
}

TEST_F(STELStoreTest, PathsUseValidatedGpuIdentityWithoutLosingOriginalMetadata)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    const std::array<std::pair<std::string, std::string>, 5> identities{
        {{"GPU_2", "ignored"},
         {"invalid", "/xyz/openbmc_project/inventory/HGX_GPU_3"},
         {"../GPU_4", "/xyz/openbmc_project/inventory/GPU_4"},
         {"../../escaped", "../bad/path"},
         {"GPU_5;touch injected", "GPU_5\n"}}};
    const std::array<std::string, 5> folders{"GPU_2", "GPU_3", "GPU_4",
                                             "GPU_unknown", "GPU_unknown"};
    for (const auto& [key, path] : identities)
    {
        auto fields = metadata(wire.size());
        fields["NSM_CONFIGURATION_DEVICE_KEY"] = key;
        fields["GPU_INVENTORY_PATH"] = path;
        store->append(wire, fields);
    }
    const auto snapshot = store->snapshot(58);
    Store::writeArchive(snapshot);
    const auto members = readTar(snapshot.archive);
    ASSERT_EQ(members.size(), 12);
    const auto rows = eventRows(members);
    for (size_t index = 0; index < identities.size(); ++index)
    {
        SCOPED_TRACE(index);
        EXPECT_EQ(members[2 + 2 * index].name,
                  folders[index] + "/event_" + std::to_string(index + 1) +
                      ".json");
        EXPECT_EQ(rows[index].at("NSM_CONFIGURATION_DEVICE_KEY"),
                  identities[index].first);
        EXPECT_EQ(rows[index].at("GPU_INVENTORY_PATH"),
                  identities[index].second);
    }
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, TruncatedCorruptAndTrailingCompressedDataAreRejected)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(59);
    Store::writeArchive(snapshot);
    std::ifstream input(snapshot.archive, std::ios::binary);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    ASSERT_GT(original.size(), 16);
    for (unsigned scenario = 0; scenario < 4; ++scenario)
    {
        SCOPED_TRACE(scenario);
        auto damaged = original;
        if (scenario == 0)
        {
            damaged.resize(damaged.size() - 1);
        }
        else if (scenario == 1)
        {
            damaged.resize(damaged.size() / 2);
        }
        else if (scenario == 2)
        {
            damaged.back() ^= 1;
        }
        else
        {
            damaged += "trailing bytes";
        }
        const auto path =
            root / ("compressed-" + std::to_string(scenario) + ".tar.zst");
        test::writeFile(path, damaged);
        EXPECT_THROW(Store::reconcileArchive(path), std::exception);
        EXPECT_EQ(fs::file_size(path), damaged.size());
    }
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, CompressorFailureDoesNotPublishOrDeleteRetainedHistory)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(61);
    const auto retained = segments();
    const auto fakeBin = root / "fake-bin";
    fs::create_directory(fakeBin);
    for (const bool missing : {true, false})
    {
        SCOPED_TRACE(missing);
        if (!missing)
        {
            auto script = test::outputFile(fakeBin / "zstd");
            script << "#!/bin/sh\nprintf partial\nexit 42\n";
            script.close();
            fs::permissions(fakeBin / "zstd", fs::perms::owner_all);
        }
        {
            const ScopedPath environment(fakeBin);
            EXPECT_THROW(Store::writeArchive(snapshot), std::exception);
        }
        EXPECT_FALSE(fs::exists(snapshot.archive));
        EXPECT_FALSE(fs::exists(snapshot.archive.parent_path() / ".partial"));
        EXPECT_EQ(segments(), retained);
        EXPECT_EQ(Store::readSegment(retained.front()).front().wire, wire);
    }
    EXPECT_NO_THROW(Store::writeArchive(snapshot));
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RecoveryRejectsMissingDuplicateAndUnexpectedMembers)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(63);
    Store::writeArchive(snapshot);
    const auto original = readTar(snapshot.archive);
    for (unsigned scenario = 0; scenario < 5; ++scenario)
    {
        SCOPED_TRACE(scenario);
        auto changed = original;
        switch (scenario)
        {
            case 0:
                changed.pop_back();
                break;
            case 1:
                changed.push_back(changed.back());
                break;
            case 2:
                changed.push_back({"unexpected.txt", "not a STEL member"});
                break;
            case 3:
                std::swap(changed[2], changed[3]);
                break;
            default:
            {
                auto manifest = nlohmann::json::parse(changed[0].bytes);
                manifest["DeclaredTarBytes"] = uint64_t{1} << 40;
                changed[0].bytes = manifest.dump() + '\n';
                break;
            }
        }
        const auto archive =
            root / ("members-" + std::to_string(scenario) + ".tar.zst");
        writeTar(archive, changed);
        EXPECT_THROW(Store::reconcileArchive(archive), std::exception);
    }
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RecoveryRejectsExtraExpandedData)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(64);
    Store::writeArchive(snapshot);
    std::ifstream input(snapshot.archive, std::ios::binary);
    const std::string first{std::istreambuf_iterator<char>(input), {}};
    const auto empty = root / "empty";
    test::writeFile(empty, "");
    const auto compressedEmpty = root / "empty.zst";
    transformZstd(empty, compressedEmpty, false);
    std::ifstream second(compressedEmpty, std::ios::binary);
    const std::string extra{std::istreambuf_iterator<char>(second), {}};
    ASSERT_FALSE(extra.empty());
    const auto archive = root / "concatenated.tar.zst";
    {
        auto output = test::outputFile(archive);
        output.write(first.data(), static_cast<std::streamsize>(first.size()));
        output.write(first.data(), static_cast<std::streamsize>(first.size()));
        output.close();
    }
    EXPECT_THROW(Store::reconcileArchive(archive), std::exception);
    // A valid empty zstd frame adds no bytes to the public tar contents.
    // The standard codec accepts it; no custom codec parser is required.
    {
        auto output = test::outputFile(archive);
        output.write(first.data(), static_cast<std::streamsize>(first.size()));
        output.write(extra.data(), static_cast<std::streamsize>(extra.size()));
        output.close();
    }
    EXPECT_NO_THROW(Store::reconcileArchive(archive));
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, RecoveryRejectsUnsafeOrCorruptTarHeaders)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(65);
    Store::writeArchive(snapshot);
    const auto plain = root / "header-fixture.tar";
    transformZstd(snapshot.archive, plain, true);
    std::ifstream input(plain, std::ios::binary);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    ASSERT_GT(original.size(), 512);
    for (unsigned scenario = 0; scenario < 4; ++scenario)
    {
        SCOPED_TRACE(scenario);
        auto changed = original;
        switch (scenario)
        {
            case 0:
                changed.replace(345, 3, "../"); // USTAR prefix changes path.
                break;
            case 1:
                changed[156] = '2'; // Symlink, not a regular member.
                break;
            case 2:
                std::fill_n(changed.begin(), 100, 'a'); // Unterminated name.
                break;
            default:
                changed[0] ^= 1; // Deliberately leave header CRC incorrect.
        }
        if (scenario != 3)
        {
            std::fill_n(changed.begin() + 148, 8, ' ');
            const auto checksum = std::accumulate(
                changed.begin(), changed.begin() + 512, 0U,
                [](unsigned sum, char byte) {
                    return sum + static_cast<unsigned char>(byte);
                });
            std::snprintf(changed.data() + 148, 7, "%06o", checksum);
        }
        test::writeFile(plain, changed);
        const auto archive =
            root / ("unsafe-header-" + std::to_string(scenario) + ".tar.zst");
        transformZstd(plain, archive, false);
        EXPECT_THROW(Store::reconcileArchive(archive), std::exception);
    }
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, CompressedOutputCannotExceedReservedSpace)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    auto snapshot = store->snapshot(62);
    snapshot.archiveBytes = 32;
    EXPECT_THROW(Store::writeArchive(snapshot), std::exception);
    EXPECT_FALSE(fs::exists(snapshot.archive));
    EXPECT_FALSE(fs::exists(snapshot.archive.parent_path() / ".partial"));
    EXPECT_EQ(Store::readSegment(segments().front()).front().wire, wire);
    store->finishSnapshot(snapshot);
}

TEST_F(STELStoreTest, ActiveExportChargeIsStableDuringGrowthAndRename)
{
    for (size_t i = 0; i < 50; ++i)
    {
        store->append(wire, metadata(wire.size()));
    }
    const auto snapshot = store->snapshot(25);
    const auto reserved = store->allocatedBytes();
    const auto partial = snapshot.archive.parent_path() / ".partial";
    auto output = test::outputFile(partial);
    std::vector<char> chunk(4096, 'x');
    size_t written = 0;
    while (written < snapshot.archiveBytes)
    {
        const auto count =
            std::min<uint64_t>(chunk.size(), snapshot.archiveBytes - written);
        output.write(chunk.data(), static_cast<std::streamsize>(count));
        output.flush();
        written += count;
        EXPECT_EQ(store->allocatedBytes(), reserved);
    }
    output.close();
    fs::rename(partial, snapshot.archive);
    EXPECT_EQ(store->allocatedBytes(), reserved);
    store->finishSnapshot(snapshot);
    EXPECT_LE(store->allocatedBytes(), reserved);
}

TEST_F(STELStoreTest, PinnedHistoryIsChargedAndAppendResumesAfterExport)
{
    store.reset();
    config.historyBytes = 96ULL * 1024;
    config.highWaterBytes = config.historyBytes;
    store = std::make_unique<Store>(config, "test-boot-id");
    store->append(wire, metadata(wire.size()));
    const auto frameBytes = fs::file_size(segments().front());
    const auto recordsToPin = (config.historyBytes - 16ULL * 1024) / frameBytes;
    for (size_t i = 1; i < recordsToPin; ++i)
    {
        store->append(wire, metadata(wire.size()));
    }
    const auto snapshot = store->snapshot(1);
    bool rejected = false;
    for (size_t i = 0; i < 200; ++i)
    {
        try
        {
            store->append(wire, metadata(wire.size()));
        }
        catch (const QuotaError& error)
        {
            EXPECT_EQ(dynamic_cast<const ExportReclaimRequired*>(&error),
                      nullptr);
            rejected = true;
            break;
        }
    }
    EXPECT_TRUE(rejected);
    for (const auto& path : snapshot.segments)
    {
        EXPECT_TRUE(fs::exists(path));
    }
    EXPECT_LE(store->allocatedBytes(), config.totalBytes);
    store->finishSnapshot(snapshot);
    EXPECT_NO_THROW(store->append(wire, metadata(wire.size())));
}

TEST_F(STELStoreTest, PinnedOldestHistoryPreventsEvictionOfNewerRecords)
{
    store.reset();
    config.historyBytes = 96ULL * 1024;
    config.highWaterBytes = 80ULL * 1024;
    store = std::make_unique<Store>(config, "test-boot-id");
    const auto fields = metadata(wire.size());
    ASSERT_EQ(store->append(wire, fields), 1);
    const auto snapshot = store->snapshot(1);

    uint64_t accepted = 1;
    bool rejected = false;
    for (size_t i = 0; i < 250; ++i)
    {
        try
        {
            EXPECT_EQ(store->append(wire, fields), accepted + 1);
            ++accepted;
        }
        catch (const QuotaError&)
        {
            rejected = true;
            break;
        }
    }
    EXPECT_TRUE(rejected);
    const auto files = segments();
    ASSERT_GE(files.size(), 3);
    uint64_t expected = 1;
    for (const auto& path : files)
    {
        for (const auto& record : Store::readSegment(path))
        {
            EXPECT_EQ(record.id, expected++);
        }
    }
    EXPECT_EQ(expected, accepted + 1);
    store->finishSnapshot(snapshot);
    EXPECT_EQ(store->append(wire, fields), accepted + 1);
    EXPECT_GT(Store::readSegment(segments().front()).front().id, 1);
}

TEST_F(STELStoreTest, DeleteArchiveWaitsForSnapshotAndDownloadLeases)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }
    ASSERT_EQ(store->append(wire, metadata(wire.size())), 1);
    const auto snapshot = store->snapshot(1);
    const auto filename = snapshot.archive.filename().string();
    EXPECT_THROW(store->deleteArchive(1, filename), ArchiveBusy);
    Store::writeArchive(snapshot);
    store->finishSnapshot(snapshot);

    const int reader = open(snapshot.archive.c_str(), O_RDONLY | O_CLOEXEC);
    ASSERT_GE(reader, 0);
    EXPECT_EQ(flock(reader, LOCK_SH | LOCK_NB), 0);
    EXPECT_THROW(store->deleteArchive(1, filename), ArchiveBusy);
    EXPECT_TRUE(fs::exists(snapshot.archive));
    EXPECT_EQ(close(reader), 0);

    EXPECT_NO_THROW(store->deleteArchive(1, filename));
    EXPECT_FALSE(fs::exists(snapshot.archive.parent_path()));
    EXPECT_NO_THROW(store->deleteArchive(1, filename));
    EXPECT_EQ(Store::readSegment(segments().front()).front().wire, wire);
}

TEST_F(STELStoreTest, ClearHistoryPreservesExportsAndRecordIdentity)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }
    const auto fields = metadata(wire.size());
    ASSERT_EQ(store->append(wire, fields), 1);
    const auto exported = store->snapshot(1);
    EXPECT_THROW(store->clearHistory(), ArchiveBusy);
    ASSERT_EQ(store->append(wire, fields), 2);
    Store::writeArchive(exported);
    store->finishSnapshot(exported);

    // Restart through the normal quarantine path with a corrupt newest file.
    const auto files = segments();
    ASSERT_EQ(files.size(), 2);
    auto corrupted = readFile(files.back());
    ASSERT_FALSE(corrupted.empty());
    corrupted.back() ^= 1;
    test::writeFile(files.back(), corrupted);
    store.reset();
    store = std::make_unique<Store>(config, "second-boot-id");
    const auto quarantine = config.path / ".quarantine";
    ASSERT_EQ(readFile(quarantine / files.back().filename()), corrupted);
    ASSERT_EQ(segments().size(), 1);

    const auto exportBytes = readFile(exported.archive);
    const auto unrelated = root / "netir.tar.zst";
    test::writeFile(unrelated, "other dump");
    const int reader = open(exported.archive.c_str(), O_RDONLY | O_CLOEXEC);
    ASSERT_GE(reader, 0);
    EXPECT_EQ(flock(reader, LOCK_SH | LOCK_NB), 0);
    EXPECT_NO_THROW(store->clearHistory());
    EXPECT_EQ(close(reader), 0);
    EXPECT_TRUE(segments().empty());
    EXPECT_TRUE(fs::is_empty(quarantine));
    EXPECT_EQ(readFile(exported.archive), exportBytes);
    EXPECT_EQ(readFile(unrelated), "other dump");
    EXPECT_EQ(readFile(config.path / ".sequence"), "2\n");
    EXPECT_NO_THROW(store->clearHistory());

    store.reset();
    store = std::make_unique<Store>(config, "third-boot-id");
    EXPECT_EQ(store->append(wire, fields), 3);
    EXPECT_EQ(Store::readSegment(segments().front()).front().id, 3);
    EXPECT_EQ(store->archives(), std::vector<fs::path>{exported.archive});
}

TEST_F(STELStoreTest, ClearHistoryRejectsSymlinkBeforeDeletingSegments)
{
    ASSERT_EQ(store->append(wire, metadata(wire.size())), 1);
    const auto original = segments().front();
    const auto quarantine = config.path / ".quarantine";
    fs::create_directory(quarantine);
    fs::create_symlink(original, quarantine / original.filename());

    EXPECT_THROW(store->clearHistory(), std::runtime_error);
    EXPECT_FALSE(store->requiresRecovery());
    EXPECT_EQ(segments(), std::vector<fs::path>{original});
    EXPECT_EQ(Store::readSegment(original).front().wire, wire);
}

TEST_F(STELStoreTest, DeleteArchiveRejectsUnrelatedPathsAndSymlinks)
{
    const std::string filename = "obmcdump_1_123.tar";
    const auto directory = config.path / "exports" / "1";
    const auto unrelated = root / "unrelated";
    fs::create_directory(unrelated);
    test::outputFile(unrelated / filename) << "preserve";
    EXPECT_THROW(store->deleteArchive(1, "../" + filename),
                 std::invalid_argument);
    EXPECT_THROW(store->deleteArchive(2, filename), std::invalid_argument);
    fs::create_directory_symlink(unrelated, directory);
    EXPECT_THROW(store->deleteArchive(1, filename), std::system_error);
    EXPECT_TRUE(fs::exists(unrelated / filename));

    fs::remove(directory);
    fs::create_directory(directory);
    fs::create_symlink(unrelated / filename, directory / filename);
    EXPECT_THROW(store->deleteArchive(1, filename), std::system_error);
    EXPECT_TRUE(fs::exists(unrelated / filename));

    fs::remove(directory / filename);
    test::outputFile(directory / "obmcdump_1_456.tar") << "different archive";
    EXPECT_THROW(store->deleteArchive(1, filename), std::runtime_error);
    EXPECT_TRUE(fs::exists(directory / "obmcdump_1_456.tar"));
}

TEST_F(STELStoreTest, InsufficientExportSpaceDoesNotDeleteHistory)
{
    store.reset();
    config.exportBytes = 64ULL * 1024;
    store = std::make_unique<Store>(config, "test-boot-id");
    store->append(wire, metadata(wire.size()));
    const auto files = segments();
    EXPECT_THROW(store->snapshot(1), QuotaError);
    EXPECT_EQ(segments(), files);
    EXPECT_EQ(Store::readSegment(files.front()).size(), 1);
}

TEST_F(STELStoreTest, RejectsAbsentMountAndSymlinkStore)
{
    store.reset();
    auto absent = config;
    absent.requiredMount = root;
    EXPECT_THROW(Store(absent, "boot"), std::runtime_error);
    fs::remove_all(config.path);
    fs::create_directory(root / "elsewhere");
    fs::create_directory_symlink(root / "elsewhere", config.path);
    EXPECT_THROW(Store(config, "boot"), std::runtime_error);
    EXPECT_TRUE(fs::is_empty(root / "elsewhere"));
}

TEST_F(STELStoreTest, PreventsConcurrentWriterAndRestoresCompleteArchive)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    EXPECT_THROW(Store(config, "boot"), std::system_error);
    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(10);
    Store::writeArchive(snapshot);
    store.reset();
    store = std::make_unique<Store>(config, "boot");
    EXPECT_EQ(store->archives(), std::vector<fs::path>{snapshot.archive});
    EXPECT_TRUE(fs::is_empty(config.path / ".snapshots"));
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
}

TEST_F(STELStoreTest, SurvivingArchiveChildFencesRestartRecovery)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(17);
    std::array<int, 2> barrier{};
    ASSERT_EQ(pipe(barrier.data()), 0);
    const auto pid = fork();
    ASSERT_GE(pid, 0);
    if (pid == 0)
    {
        close(barrier[1]);
        char ready;
        if (read(barrier[0], &ready, 1) != 1)
        {
            _exit(2);
        }
        try
        {
            Store::writeArchive(snapshot);
            _exit(0);
        }
        catch (...)
        {
            _exit(3);
        }
    }
    close(barrier[0]);
    store.reset();
    EXPECT_THROW(Store(config, "new-manager"), std::system_error);
    EXPECT_TRUE(fs::exists(snapshot.directory));
    EXPECT_EQ(write(barrier[1], "x", 1), 1);
    close(barrier[1]);
    int status = 0;
    ASSERT_EQ(waitpid(pid, &status, 0), pid);
    ASSERT_TRUE(WIFEXITED(status));
    ASSERT_EQ(WEXITSTATUS(status), 0);
    store = std::make_unique<Store>(config, "new-manager");
    EXPECT_EQ(store->archives(), std::vector<fs::path>{snapshot.archive});
    EXPECT_FALSE(fs::exists(snapshot.directory));
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
}

TEST_F(STELStoreTest, SurvivingCodecPreservesPartialLeaseAndRestartFence)
{
    // The fake codec still uses the real shared compression lock.
    const fs::path lockPath{phosphor::dump::compression::lockPath};
    std::error_code lockError;
    const bool lockExists = fs::exists(lockPath, lockError);
    const auto accessPath = lockExists ? lockPath : lockPath.parent_path();
    const auto accessMode = lockExists ? (R_OK | W_OK) : (W_OK | X_OK);
    if (lockError || access(accessPath.c_str(), accessMode) != 0)
    {
        GTEST_SKIP() << "Shared dump compression lock is inaccessible";
    }

    auto directory = std::to_array("/tmp/stel-codec-survivor-XXXXXX");
    const auto* created = mkdtemp(directory.data());
    ASSERT_NE(created, nullptr);
    struct Cleanup
    {
        explicit Cleanup(fs::path path) : path(std::move(path)) {}
        Cleanup(const Cleanup&) = delete;
        Cleanup& operator=(const Cleanup&) = delete;
        Cleanup(Cleanup&&) = delete;
        Cleanup& operator=(Cleanup&&) = delete;

        fs::path path;
        pid_t writer = -1;
        pid_t codec = -1;
        int previousSubreaper = 0;
        ~Cleanup()
        {
            for (const auto pid : {writer, codec})
            {
                if (pid > 0)
                {
                    kill(pid, SIGKILL);
                    waitpid(pid, nullptr, 0);
                }
            }
            prctl(PR_SET_CHILD_SUBREAPER, previousSubreaper);
            std::error_code ignored;
            fs::remove_all(path, ignored);
        }
    } cleanup{created};
    ASSERT_EQ(prctl(PR_GET_CHILD_SUBREAPER, &cleanup.previousSubreaper), 0);
    ASSERT_EQ(prctl(PR_SET_CHILD_SUBREAPER, 1), 0);
    const auto marker = cleanup.path / "codec.pid";
    const auto release = cleanup.path / "release";
    {
        auto script = test::outputFile(cleanup.path / "zstd");
        // Test-only fault injection disables immediate parent-death killing,
        // modeling a codec whose exit has not yet been observed by cleanup.
        script << "#!/usr/bin/python3\n"
                  "import ctypes, os, pathlib, time\n"
                  "assert ctypes.CDLL(None).prctl(1, 0, 0, 0, 0) == 0\n"
                  "os.write(1, b'partial codec bytes')\n"
               << "pathlib.Path(" << nlohmann::json(marker.string()).dump()
               << ").write_text(str(os.getpid()))\n"
                  "deadline = time.monotonic() + 30\n"
               << "while not pathlib.Path("
               << nlohmann::json(release.string()).dump()
               << ").exists() and time.monotonic() < deadline:\n"
                  "    time.sleep(.01)\n"
                  "os._exit(0)\n";
        script.close();
    }
    fs::permissions(cleanup.path / "zstd", fs::perms::owner_all);
    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(71);
    const auto partial = snapshot.archive.parent_path() / ".partial";
    const ScopedPath environment(cleanup.path);
    cleanup.writer = fork();
    ASSERT_GE(cleanup.writer, 0);
    if (cleanup.writer == 0)
    {
        try
        {
            // This is the archive-child contract supplied by Worker:
            // preserve the shared Store fence through the intended codec exec.
            const auto fence = store->duplicateLock();
            if (fcntl(fence, F_SETFD, 0) != 0)
            {
                _exit(4);
            }
            Store::writeArchive(snapshot);
            _exit(0);
        }
        catch (...)
        {
            _exit(3);
        }
    }
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!fs::exists(marker) && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    ASSERT_TRUE(fs::exists(marker));
    std::ifstream(marker) >> cleanup.codec;
    ASSERT_GT(cleanup.codec, 0);
    EXPECT_THROW(store->finishSnapshot(snapshot), std::system_error);
    EXPECT_TRUE(fs::exists(snapshot.directory));
    EXPECT_TRUE(fs::exists(partial));
    EXPECT_THROW(store->snapshot(72), std::runtime_error);
    ASSERT_EQ(kill(cleanup.writer, SIGKILL), 0);
    ASSERT_EQ(waitpid(cleanup.writer, nullptr, 0), cleanup.writer);
    cleanup.writer = -1;
    EXPECT_THROW(store->finishSnapshot(snapshot), std::system_error);
    EXPECT_TRUE(fs::exists(snapshot.directory));
    EXPECT_TRUE(fs::exists(partial));
    store.reset();
    EXPECT_THROW(Store(config, "codec-still-alive"), std::system_error);
    test::writeFile(release, "release\n");
    ASSERT_EQ(waitpid(cleanup.codec, nullptr, 0), cleanup.codec);
    cleanup.codec = -1;
    store = std::make_unique<Store>(config, "after-codec-exit");
    EXPECT_FALSE(fs::exists(snapshot.directory));
    EXPECT_FALSE(fs::exists(partial));
    EXPECT_TRUE(store->archives().empty());
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
}

TEST_F(STELStoreTest, ArchiveReassignmentPreservesBytesAndRejectsOverwrite)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(10);
    Store::writeArchive(snapshot);
    store->finishSnapshot(snapshot);
    const auto size = fs::file_size(snapshot.archive);
    fs::create_directory(config.path / "exports" / "11");
    EXPECT_THROW(store->reassignArchive(snapshot.archive, 11),
                 std::runtime_error);
    EXPECT_TRUE(fs::exists(snapshot.archive));
    const auto reassigned = store->reassignArchive(snapshot.archive, 12);
    EXPECT_EQ(fs::file_size(reassigned), size);
    EXPECT_FALSE(fs::exists(snapshot.archive));
    EXPECT_EQ(reassigned.parent_path().filename(), "12");
}

TEST_F(STELStoreTest,
       PartialWriteFailureIsUnconfirmedAndDoesNotPoisonLaterFrames)
{
    store->append(wire, metadata(wire.size()));
    const auto path = segments().front();
    const auto originalSize = fs::file_size(path);
    struct rlimit original{};
    ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &original), 0);
    {
        struct sigaction action{};
        struct sigaction previous{};
        action.sa_handler = SIG_IGN;
        sigemptyset(&action.sa_mask);
        ASSERT_EQ(sigaction(SIGXFSZ, &action, &previous), 0);
        const test::ScopeExit restoreSignal([&] {
            EXPECT_EQ(sigaction(SIGXFSZ, &previous, nullptr), 0);
        });
        auto limited = original;
        limited.rlim_cur = originalSize + 10;
        ASSERT_EQ(setrlimit(RLIMIT_FSIZE, &limited), 0);
        const test::ScopeExit restoreLimit([&] {
            EXPECT_EQ(setrlimit(RLIMIT_FSIZE, &original), 0);
        });
        EXPECT_THROW(store->append(wire, metadata(wire.size())),
                     std::system_error);
    }
    EXPECT_EQ(fs::file_size(path), originalSize);
    EXPECT_EQ(Store::readSegment(path).size(), 1);
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 2);
    EXPECT_EQ(Store::readSegment(path).size(), 2);
}
TEST_F(STELStoreTest, InvalidIdentityCursorFailsClosed)
{
    store->append(wire, metadata(wire.size()));
    store.reset();
    {
        auto cursor = test::outputFile(config.path / ".sequence");
        cursor << "invalid";
        cursor.close();
    }
    EXPECT_THROW(Store(config, "test-boot-id"), std::runtime_error);
    EXPECT_EQ(Store::readSegment(segments().front()).front().id, 1);
}

TEST_F(STELStoreTest, ReconcilesCompleteArchiveAndRejectsCorruption)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    for (size_t i = 0; i < 30; ++i)
    {
        store->append(wire, metadata(wire.size()));
    }
    const auto snapshot = store->snapshot(30);
    Store::writeArchive(snapshot);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    store->finishSnapshot(snapshot);
    const auto originalSize = fs::file_size(snapshot.archive);
    std::fstream corrupt(snapshot.archive,
                         std::ios::binary | std::ios::in | std::ios::out);
    corrupt.exceptions(std::ios::failbit | std::ios::badbit);
    corrupt.seekg(static_cast<std::streamoff>(originalSize / 2));
    const auto originalByte = corrupt.get();
    ASSERT_NE(originalByte, std::char_traits<char>::eof());
    corrupt.seekp(static_cast<std::streamoff>(originalSize / 2));
    corrupt.put(static_cast<char>(originalByte ^ 1));
    corrupt.close();
    EXPECT_THROW(Store::reconcileArchive(snapshot.archive), std::exception);
    EXPECT_EQ(fs::file_size(snapshot.archive), originalSize);
    EXPECT_FALSE(Store::readSegment(segments().front()).empty());
}

TEST_F(STELStoreTest, ExportIdentityCannotOverwriteAnExistingArchive)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto snapshot = store->snapshot(31);
    Store::writeArchive(snapshot);
    store->finishSnapshot(snapshot);
    EXPECT_THROW(store->snapshot(31), std::runtime_error);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
}

TEST_F(STELStoreTest, RestartReclaimsAbandonedEmptySnapshotDirectories)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    store->append(wire, metadata(wire.size()));
    const auto abandoned = store->snapshot(32);
    store.reset();
    store = std::make_unique<Store>(config, "second-boot-id");
    EXPECT_FALSE(fs::exists(abandoned.directory));
    EXPECT_FALSE(fs::exists(abandoned.archive.parent_path()));
    const auto retried = store->snapshot(32);
    Store::writeArchive(retried);
    EXPECT_NO_THROW(Store::reconcileArchive(retried.archive));
    store->finishSnapshot(retried);
    EXPECT_EQ(Store::readSegment(segments().front()).size(), 1);
}

TEST_F(STELStoreTest, SnapshotMetadataGrowthIsAdmittedWithinTheTotalBudget)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    // A real directory allocates blocks as links are added; tmpfs reports
    // zero directory blocks. Use the test container's disposable bind mount.
    if (!hasWorkMount())
    {
        GTEST_SKIP() << "Requires the Linux validation /work bind mount";
    }
    store.reset();
    fs::remove_all(root);
    auto directory = std::to_array("/work/stel-metadata-test-XXXXXX");
    const auto* path = mkdtemp(directory.data());
    ASSERT_NE(path, nullptr);
    root = path;
    config = {root / "store", "/work",       128ULL * 1024, 128ULL * 1024,
              128ULL * 1024,  512ULL * 1024, 32768,         0};
    store = std::make_unique<Store>(config, "test-boot-id");
    store->append(wire, metadata(wire.size()));
    for (uint32_t i = 0; i < 20; ++i)
    {
        const auto snapshot = store->snapshot(100 + i);
        store->append(wire, metadata(wire.size()));
        store->finishSnapshot(snapshot);
    }
    const auto retained = segments();
    ASSERT_GT(retained.size(), 10);
    const auto probe = store->snapshot(200);
    const auto archiveAllocation = ((probe.archiveBytes + 4095) / 4096) * 4096;
    store->finishSnapshot(probe);
    config.totalBytes = store->allocatedBytes() + archiveAllocation + 65536;
    store.reset();
    store = std::make_unique<Store>(config, "test-boot-id");
    const auto admitted = store->snapshot(201);
    EXPECT_LT(admitted.archiveBytes, probe.archiveBytes);
    EXPECT_NO_THROW(Store::writeArchive(admitted));
    EXPECT_NO_THROW(Store::reconcileArchive(admitted.archive));
    store->finishSnapshot(admitted);
    EXPECT_LE(store->allocatedBytes(), config.totalBytes);
    EXPECT_EQ(segments(), retained);
    EXPECT_TRUE(fs::is_empty(config.path / ".snapshots"));
}

TEST_F(STELStoreTest, NearFullHistoryExportsWithinCombinedBudget)
{
    if (!test::hasZstd())
    {
        GTEST_SKIP() << "Standard zstd CLI is absent from the CI image";
    }

    if (!hasWorkMount())
    {
        GTEST_SKIP() << "Requires the Linux validation /work bind mount";
    }
    store.reset();
    fs::remove_all(root);
    auto directory = std::to_array("/work/stel-combined-budget-XXXXXX");
    const auto* path = mkdtemp(directory.data());
    ASSERT_NE(path, nullptr);
    root = path;
    config = {root / "store", "/work",       192ULL * 1024, 192ULL * 1024,
              384ULL * 1024,  576ULL * 1024, 32768,         0};
    store = std::make_unique<Store>(config, "test-boot-id");
    for (size_t index = 0; index < 350; ++index)
    {
        store->append(wire, metadata(wire.size()));
    }
    const auto retained = segments();
    ASSERT_GT(retained.size(), 4);
    size_t records = 0;
    for (const auto& segment : retained)
    {
        records += Store::readSegment(segment).size();
    }
    const auto snapshot = store->snapshot(202);
    EXPECT_LE(store->allocatedBytes(), config.totalBytes);
    EXPECT_NO_THROW(Store::writeArchive(snapshot));
    EXPECT_LE(fs::file_size(snapshot.archive), snapshot.archiveBytes);
    EXPECT_NO_THROW(Store::reconcileArchive(snapshot.archive));
    const auto members = readTar(snapshot.archive);
    ASSERT_EQ(members.size(), 2 + records * 2);
    EXPECT_EQ(nlohmann::json::parse(members.front().bytes).at("RecordCount"),
              records);
    store->finishSnapshot(snapshot);
    EXPECT_LE(store->allocatedBytes(), config.totalBytes);
    EXPECT_EQ(segments(), retained);
}

// Each storage-pressure and mount fixture gets a private tmpfs.
class STELPrivateMountTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        if (unshare(CLONE_NEWNS) != 0)
        {
            GTEST_SKIP() << "Requires a private mount namespace";
        }
        ASSERT_EQ(mount(nullptr, "/", nullptr, MS_REC | MS_PRIVATE, nullptr),
                  0);
        auto directory = std::to_array("/dev/shm/stel-mount-XXXXXX");
        const auto* created = mkdtemp(directory.data());
        ASSERT_NE(created, nullptr);
        root = created;
        ASSERT_EQ(mount("tmpfs", root.c_str(), "tmpfs", MS_NOSUID | MS_NODEV,
                        "size=4m,nr_inodes=8192"),
                  0);
        mounted = true;
        config = {root / "diagnostics/stel",
                  root,
                  256ULL * 1024,
                  200ULL * 1024,
                  512ULL * 1024,
                  1024ULL * 1024,
                  32768,
                  0};
    }
    void TearDown() override
    {
        if (mounted)
        {
            EXPECT_EQ(umount2(root.c_str(), MNT_DETACH), 0);
        }
        if (!root.empty())
        {
            fs::remove_all(root);
        }
    }
    static void put(const fs::path& path, const std::string& bytes = "evidence")
    {
        fs::create_directories(path.parent_path());
        test::writeFile(path, bytes);
    }
    void fill(const fs::path& path)
    {
        const int fd = open(path.c_str(), O_WRONLY | O_CREAT, 0600);
        ASSERT_GE(fd, 0);
        const std::array<char, 65536> bytes{};
        while (write(fd, bytes.data(), bytes.size()) > 0)
        {}
        const auto error = errno;
        close(fd);
        ASSERT_EQ(error, ENOSPC);
    }
    fs::path root;
    Config config{};
    bool mounted = false;
};

TEST_F(STELPrivateMountTest, StartupPreservesExistingFdr)
{
    const std::vector<fs::path> files{
        root / "BootCount_1_DateStamp_123/GPU.sensors.dat",
        root / "Bookkeeper/BootCount.txt",
        root / "dumps/fdr/1/obmcdump_1_123.tar",
        root / "diagnostics/gsp/future.bin"};
    for (const auto& path : files)
    {
        put(path);
    }
    EXPECT_NO_THROW(Store(config, "test-boot"));
    for (const auto& path : files)
    {
        std::ifstream input(path);
        EXPECT_EQ(std::string(std::istreambuf_iterator<char>(input), {}),
                  "evidence");
    }
}

class STELTelemetryReclaimTest : public STELPrivateMountTest
{
  protected:
    void SetUp() override
    {
        STELPrivateMountTest::SetUp();
        if (!mounted)
        {
            return;
        }
        config.fdrTelemetryReclaimHelper = root / "reclaim.sh";
    }
    void helper(const std::string& body)
    {
        put(config.fdrTelemetryReclaimHelper, "#!/bin/sh\nset -eu\n" + body);
        ASSERT_EQ(chmod(config.fdrTelemetryReclaimHelper.c_str(), 0700), 0);
    }
    void successfulHelper()
    {
        helper("rm -f '" + (root / "old-telemetry").string() +
               "'\nprintf '%s' \"$1\" > '" + (root / "target").string() +
               "'\n");
    }
    fs::path tracePath() const
    {
        return root.parent_path() / (root.filename().string() + "-trace");
    }
    void lockingHelper(const std::string& finish)
    {
        fs::create_directory(tracePath());
        const auto trace = tracePath().string();
        helper("exec 9<'" + root.string() + "'\nflock -x 9\n" +
               "(sleep 6; printf late > '" + trace + "/late'; sleep 30) &\n" +
               "printf '%s' \"$!\" > '" + trace + "/descendant'\n" +
               "printf '%s' \"$PPID\" > '" + trace + "/supervisor'\n" +
               "printf '%s' \"$$\" > '" + trace + "/leader'\n" + finish);
    }
    pid_t tracedPid(const char* name) const
    {
        std::ifstream input(tracePath() / name);
        pid_t pid = -1;
        input >> pid;
        return pid;
    }
    bool waitForTrace() const
    {
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (tracedPid("supervisor") > 0 && tracedPid("descendant") > 0 &&
                tracedPid("leader") > 0)
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    }
    void expectLeaseReleased()
    {
        const auto fd = open(root.c_str(), O_RDONLY | O_DIRECTORY);
        ASSERT_GE(fd, 0);
        EXPECT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0);
        close(fd);
        const auto descendant = tracedPid("descendant");
        ASSERT_GT(descendant, 0);
        EXPECT_EQ(kill(descendant, 0), -1);
        EXPECT_EQ(errno, ESRCH);
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        EXPECT_FALSE(fs::exists(tracePath() / "late"));
    }
    void TearDown() override
    {
        if (!root.empty())
        {
            fs::remove_all(tracePath());
        }
        STELPrivateMountTest::TearDown();
    }
    uint64_t requestedTarget() const
    {
        std::ifstream input(root / "target");
        uint64_t target = 0;
        input >> target;
        return target;
    }
};

TEST_F(STELTelemetryReclaimTest, DoesNotInvokeHelperWithoutCapacityPressure)
{
    helper("exit 99\n");
    EXPECT_NO_THROW(Store(config, "test-boot"));
    EXPECT_FALSE(fs::exists(root / "target"));
}

TEST_F(STELTelemetryReclaimTest, ImpossibleBudgetDoesNotInvokeHelper)
{
    successfulHelper();
    put(root / "old-telemetry");
    struct statvfs space{};
    ASSERT_EQ(statvfs(root.c_str(), &space), 0);
    const auto capacity =
        static_cast<uint64_t>(space.f_blocks) * space.f_frsize;
    for (const auto reserve : {0ULL, 1ULL})
    {
        config.totalBytes = capacity + (reserve == 0 ? 1 : 0);
        config.filesystemReserveBytes = reserve;
        ASSERT_NO_THROW(config.validate());
        EXPECT_THROW(Store(config, "test-boot"), ReclaimError);
        EXPECT_TRUE(fs::exists(root / "old-telemetry"));
        EXPECT_FALSE(fs::exists(root / "target"));
        EXPECT_FALSE(fs::exists(config.path));
    }
}

TEST_F(STELTelemetryReclaimTest, ResidentStoreDoesNotHideImpossibleBudget)
{
    successfulHelper();
    const std::vector<uint8_t> wire(266, 0xa5);
    {
        Store store(config, "first-boot");
        ASSERT_EQ(store.append(wire, metadata(wire.size())), 1);
    }
    const auto segment =
        fs::directory_iterator(config.path / "resident")->path();
    const auto before = fs::last_write_time(segment);
    put(root / "old-telemetry");
    struct statvfs space{};
    ASSERT_EQ(statvfs(root.c_str(), &space), 0);
    config.totalBytes = static_cast<uint64_t>(space.f_blocks) * space.f_frsize;
    config.filesystemReserveBytes = 1;
    // The remaining target fits because resident data exceeds one byte, but
    // TotalBytes + reserve is still an impossible physical footprint.
    EXPECT_THROW(Store(config, "second-boot"), ReclaimError);
    EXPECT_TRUE(fs::exists(root / "old-telemetry"));
    EXPECT_FALSE(fs::exists(root / "target"));
    EXPECT_EQ(fs::last_write_time(segment), before);
    const auto retained = Store::readSegment(segment);
    ASSERT_EQ(retained.size(), 1);
    EXPECT_EQ(retained.front().id, 1);
    EXPECT_EQ(retained.front().wire, wire);
}

TEST_F(STELTelemetryReclaimTest, FeasibleTargetMayPartiallyReclaimThenRefuse)
{
    helper("rm -f '" + (root / "old-telemetry").string() +
           "'\nprintf '%s' \"$1\" > '" + (root / "target").string() +
           "'\nexit 1\n");
    put(root / "old-telemetry", std::string(65536, 'x'));
    ASSERT_NO_FATAL_FAILURE(fill(root / "protected-data"));
    const auto protectedSize = fs::file_size(root / "protected-data");
    EXPECT_THROW(Store(config, "test-boot"), ReclaimError);
    EXPECT_EQ(requestedTarget(), config.totalBytes);
    EXPECT_FALSE(fs::exists(root / "old-telemetry"));
    EXPECT_EQ(fs::file_size(root / "protected-data"), protectedSize);
    EXPECT_FALSE(fs::exists(config.path));
}

TEST_F(STELTelemetryReclaimTest, ReclaimsBeforeCreatingStoreOnFullFilesystem)
{
    config.filesystemReserveBytes = 65536;
    successfulHelper();
    put(root / "diagnostics/gsp/preserve.bin");
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    ASSERT_FALSE(fs::exists(config.path));
    Store store(config, "test-boot");
    EXPECT_EQ(requestedTarget(), config.totalBytes + 65536);
    EXPECT_TRUE(fs::exists(root / "diagnostics/gsp/preserve.bin"));
    const std::vector<uint8_t> wire(266, 0xa5);
    EXPECT_EQ(store.append(wire, metadata(wire.size())), 1);
}

TEST_F(STELTelemetryReclaimTest, SubtractsPhysicalStoreUsageFromRequiredFree)
{
    successfulHelper();
    uint64_t physical = 0;
    {
        Store store(config, "first-boot");
        const std::vector<uint8_t> wire(266, 0xa5);
        EXPECT_EQ(store.append(wire, metadata(wire.size())), 1);
        physical = store.allocatedBytes();
    }
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    Store recovered(config, "second-boot");
    EXPECT_EQ(requestedTarget(), config.totalBytes - physical);
    EXPECT_GT(physical, 0);
    EXPECT_TRUE(fs::exists(root / "target"));
}

TEST_F(STELTelemetryReclaimTest, DoesNotSubtractUnwrittenArchiveReservation)
{
    successfulHelper();
    Store store(config, "test-boot");
    const std::vector<uint8_t> wire(266, 0xa5);
    EXPECT_EQ(store.append(wire, metadata(wire.size())), 1);
    const auto snapshot = store.snapshot(71);
    const auto accounted = store.allocatedBytes();
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    EXPECT_EQ(store.append(wire, metadata(wire.size())), 2);
    // allocatedBytes includes future archive growth. It is deliberately not
    // the physical allocation used to calculate the helper's target.
    EXPECT_GT(requestedTarget(), config.totalBytes - accounted);
    EXPECT_LT(requestedTarget(), config.totalBytes);
    store.finishSnapshot(snapshot);
}

TEST_F(STELTelemetryReclaimTest, NonzeroAndFalseSuccessFailWithoutCreatingStore)
{
    helper("exit 75\n");
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    EXPECT_THROW(Store(config, "test-boot"), QuotaError);
    EXPECT_FALSE(fs::exists(config.path));
    EXPECT_TRUE(fs::exists(root / "old-telemetry"));
    // Overwrite an existing block, so the full fixture needs no extra space.
    helper("exit 0\n");
    EXPECT_THROW(Store(config, "test-boot"), QuotaError);
    EXPECT_FALSE(fs::exists(config.path));
    EXPECT_TRUE(fs::exists(root / "old-telemetry"));
}

TEST_F(STELTelemetryReclaimTest, FailedReclaimBacksOffUntilSpaceReturns)
{
    fs::create_directory(tracePath());
    const auto calls = tracePath() / "calls";
    helper("printf x >> '" + calls.string() + "'\nexit 75\n");
    Store store(config, "test-boot");
    const auto pressure = root / "old-telemetry";
    ASSERT_NO_FATAL_FAILURE(fill(pressure));

    const std::vector<uint8_t> wire(266, 0xa5);
    const auto fields = metadata(wire.size());
    EXPECT_THROW(store.append(wire, fields), ReclaimError);
    ASSERT_EQ(fs::file_size(calls), 1);
    EXPECT_THROW(store.append(wire, fields), ReclaimError);
    EXPECT_EQ(fs::file_size(calls), 1);

    ASSERT_TRUE(fs::remove(pressure));
    EXPECT_EQ(store.append(wire, fields), 1);
    EXPECT_EQ(fs::file_size(calls), 1);
}

TEST_F(STELTelemetryReclaimTest, CleansLockHoldingDescendantsAfterSuccess)
{
    lockingHelper(
        "rm -f '" + (root / "old-telemetry").string() + "'\nexit 0\n");
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    EXPECT_NO_THROW(Store(config, "test-boot"));
    expectLeaseReleased();
}

TEST_F(STELTelemetryReclaimTest, CleansLockHoldingDescendantsAfterRefusal)
{
    lockingHelper("exit 75\n");
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    EXPECT_THROW(Store(config, "test-boot"), ReclaimError);
    expectLeaseReleased();
}

TEST_F(STELTelemetryReclaimTest, WatchdogBoundsStalledHelperAndItsDescendants)
{
    lockingHelper("wait\n");
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    const auto start = std::chrono::steady_clock::now();
    EXPECT_THROW(Store(config, "test-boot"), ReclaimError);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_GE(elapsed, std::chrono::seconds(4));
    EXPECT_LT(elapsed, std::chrono::seconds(8));
    EXPECT_FALSE(fs::exists(config.path));
    EXPECT_TRUE(fs::exists(root / "old-telemetry"));
    expectLeaseReleased();
}

TEST_F(STELTelemetryReclaimTest, WorkerDeathCleansDescendantsAndDirectoryLease)
{
    lockingHelper("wait\n");
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    int previous = 0;
    ASSERT_EQ(prctl(PR_GET_CHILD_SUBREAPER, &previous), 0);
    ASSERT_EQ(prctl(PR_SET_CHILD_SUBREAPER, 1), 0);
    const auto worker = fork();
    ASSERT_GE(worker, 0);
    if (worker == 0)
    {
        try
        {
            Store store(config, "dying-worker");
        }
        catch (...)
        {
            _exit(1);
        }
        _exit(1);
    }
    const auto ready = waitForTrace();
    EXPECT_TRUE(ready);
    EXPECT_EQ(kill(worker, SIGKILL), 0);
    EXPECT_EQ(waitpid(worker, nullptr, 0), worker);
    if (ready)
    {
        const auto supervisor = tracedPid("supervisor");
        const auto descendant = tracedPid("descendant");
        const auto exited = [](pid_t pid) {
            const auto deadline =
                std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (std::chrono::steady_clock::now() < deadline)
            {
                siginfo_t status{};
                if (waitid(P_PID, pid, &status, WEXITED | WNOHANG | WNOWAIT) ==
                        0 &&
                    status.si_pid == pid)
                {
                    return true;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            return false;
        };
        // Prove parent-death supervision killed both before fixture cleanup.
        // WNOWAIT keeps the group anchor pinned throughout these observations.
        EXPECT_TRUE(exited(supervisor));
        EXPECT_TRUE(exited(descendant));
        kill(-supervisor, SIGKILL);
        while (waitpid(-supervisor, nullptr, 0) > 0 || errno == EINTR)
        {}
        expectLeaseReleased();
    }
    EXPECT_EQ(prctl(PR_SET_CHILD_SUBREAPER, previous), 0);
}

TEST_F(STELTelemetryReclaimTest, SupervisorDeathCannotLeaveADeleterOrLease)
{
    lockingHelper("wait\n");
    ASSERT_NO_FATAL_FAILURE(fill(root / "old-telemetry"));
    const auto worker = fork();
    ASSERT_GE(worker, 0);
    if (worker == 0)
    {
        try
        {
            Store store(config, "supervisor-loss");
            _exit(2);
        }
        catch (const ReclaimError&)
        {
            _exit(0);
        }
        catch (...)
        {
            _exit(3);
        }
    }
    const auto ready = waitForTrace();
    EXPECT_TRUE(ready);
    if (ready)
    {
        EXPECT_EQ(kill(tracedPid("supervisor"), SIGKILL), 0);
    }
    int status = 0;
    pid_t reaped = 0;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while ((reaped = waitpid(worker, &status, WNOHANG)) == 0 &&
           std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_EQ(reaped, worker);
    if (reaped == 0)
    {
        if (ready)
        {
            kill(-tracedPid("supervisor"), SIGKILL);
        }
        kill(worker, SIGKILL);
        waitpid(worker, &status, 0);
    }
    EXPECT_TRUE(WIFEXITED(status));
    EXPECT_EQ(WEXITSTATUS(status), 0);
    if (ready)
    {
        expectLeaseReleased();
    }
}

TEST_F(STELTelemetryReclaimTest, InitializationWaitsForExistingDirectoryLease)
{
    helper("exit 99\n");
    const auto fd = open(root.c_str(), O_RDONLY | O_DIRECTORY);
    ASSERT_GE(fd, 0);
    ASSERT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0);
    EXPECT_THROW(Store(config, "test-boot"), std::system_error);
    EXPECT_FALSE(fs::exists(config.path));
    close(fd);
    EXPECT_NO_THROW(Store(config, "test-boot"));
}

TEST_F(STELTelemetryReclaimTest, RejectsUnsafeConfiguration)
{
    for (const auto* path : {"relative/helper", "/", "/usr/bin/../helper"})
    {
        auto invalid = config;
        invalid.fdrTelemetryReclaimHelper = path;
        EXPECT_THROW(invalid.validate(), std::invalid_argument);
    }
    auto invalid = config;
    invalid.path = root / "other/stel";
    EXPECT_THROW(invalid.validate(), std::invalid_argument);
    invalid = config;
    invalid.filesystemReserveBytes = std::numeric_limits<uint64_t>::max();
    EXPECT_THROW(Store(invalid, "test-boot"), QuotaError);
}
TEST_F(STELStoreTest, ImpossibleReserveDoesNotEvictRetainedHistory)
{
    for (size_t index = 0; index < 100; ++index)
    {
        ASSERT_EQ(store->append(wire, metadata(wire.size())), index + 1);
    }
    const auto retained = segments();
    ASSERT_GT(retained.size(), 1);
    const auto read = [](const fs::path& path) {
        std::ifstream input;
        input.exceptions(std::ios::badbit | std::ios::failbit);
        input.open(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    std::map<fs::path, std::string> before;
    for (const auto& path : retained)
    {
        before.emplace(path, read(path));
    }
    const auto cursor = read(config.path / ".sequence");
    store.reset();
    config.highWaterBytes = config.segmentBytes;
    config.filesystemReserveBytes =
        fs::space(config.path).capacity + config.historyBytes;
    store = std::make_unique<Store>(config, "test-boot-id");
    EXPECT_THROW(store->append(wire, metadata(wire.size())), QuotaError);
    EXPECT_FALSE(store->requiresRecovery());
    EXPECT_EQ(segments(), retained);
    for (const auto& [path, bytes] : before)
    {
        EXPECT_EQ(read(path), bytes);
    }
    EXPECT_EQ(read(config.path / ".sequence"), cursor);

    store.reset();
    config.filesystemReserveBytes = 0;
    store = std::make_unique<Store>(config, "test-boot-id");
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 101);
    EXPECT_LT(segments().size(), retained.size());
}

TEST_F(STELStoreTest, RetirementSyncFailureRequiresRecovery)
{
    for (size_t index = 0; index < 100; ++index)
    {
        ASSERT_EQ(store->append(wire, metadata(wire.size())), index + 1);
    }
    const auto retained = segments();
    ASSERT_GT(retained.size(), 1);

    store.reset();
    config.highWaterBytes = config.segmentBytes;
    store = std::make_unique<Store>(config, "test-boot-id");

    failingDirectorySyncs = 1;
    EXPECT_THROW(store->append(wire, metadata(wire.size())), std::system_error);
    EXPECT_EQ(std::exchange(failingDirectorySyncs, 0), 0);
    EXPECT_TRUE(store->requiresRecovery());
    EXPECT_FALSE(fs::exists(retained.front()));
    EXPECT_THROW(store->append(wire, metadata(wire.size())),
                 std::runtime_error);

    store.reset();
    store = std::make_unique<Store>(config, "test-boot-id");
    EXPECT_EQ(store->append(wire, metadata(wire.size())), 101);
}

TEST_F(STELPrivateMountTest, RejectsRedirectedAncestors)
{
    const auto parent = root / "diagnostics";
    const auto other = root / "other";
    fs::create_directories(parent);
    fs::create_directories(other);
    for (const bool sameDevice : {false, true})
    {
        if (sameDevice)
        {
            ASSERT_EQ(mount(other.c_str(), parent.c_str(), nullptr, MS_BIND,
                            nullptr),
                      0);
        }
        else
        {
            ASSERT_EQ(mount("tmpfs", parent.c_str(), "tmpfs",
                            MS_NOSUID | MS_NODEV, "size=1m"),
                      0);
        }
        EXPECT_THROW(Store(config, "test-boot"), std::runtime_error);
        EXPECT_FALSE(fs::exists(config.path));
        EXPECT_EQ(umount2(parent.c_str(), MNT_DETACH), 0);
    }
}

TEST_F(STELPrivateMountTest, RejectsRedirectedResidentBeforeAppend)
{
    Store storage(config, "test-boot");
    const auto other = root / "other";
    fs::create_directories(other);
    const auto resident = config.path / "resident";
    ASSERT_EQ(mount(other.c_str(), resident.c_str(), nullptr, MS_BIND, nullptr),
              0);
    const std::vector<uint8_t> wire(266, 0xa5);
    EXPECT_THROW(storage.append(wire, metadata(wire.size())),
                 std::runtime_error);
    EXPECT_TRUE(fs::is_empty(other));
    EXPECT_FALSE(fs::exists(config.path / ".sequence"));
    ASSERT_EQ(umount2(resident.c_str(), MNT_DETACH), 0);
    EXPECT_EQ(storage.append(wire, metadata(wire.size())), 1);
}
} // namespace
} // namespace nsm::stel
