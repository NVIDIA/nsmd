// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#pragma once

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace nsm::stel
{
using Metadata = std::map<std::string, std::variant<std::string, uint64_t>>;
inline constexpr auto snapshotManifestName = "manifest.json";

struct Config
{
    std::filesystem::path path;
    std::filesystem::path requiredMount;
    uint64_t historyBytes;
    uint64_t highWaterBytes;
    uint64_t exportBytes;
    uint64_t totalBytes;
    uint64_t segmentBytes;
    uint64_t filesystemReserveBytes;
    // Trusted platform policy; empty disables reclamation of live FDR
    // telemetry.
    std::filesystem::path fdrTelemetryReclaimHelper{};

    // The System Dump collector owns published archives in this mode.
    bool externalExports = false;

    void validate() const;
};

class QuotaError : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

// This particular quota refusal can be retried after freeing export bytes.
class ExportReclaimRequired : public QuotaError
{
  public:
    using QuotaError::QuotaError;
};

// Clean helper refusal is Unavailable, not STEL archive quota pressure.
class ReclaimError : public QuotaError
{
  public:
    using QuotaError::QuotaError;
};

class ArchiveBusy : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

struct Record
{
    uint64_t id;
    nlohmann::json metadata;
    std::vector<uint8_t> wire;
};

struct Snapshot
{
    std::filesystem::path directory;
    std::filesystem::path archive;
    std::vector<std::filesystem::path> segments;
    std::string manifest;
    // Reserved compressed output cap, not an estimate of the final file size.
    uint64_t archiveBytes = 0;
};

/** Files only: no object per event, segment or GPU. The STEL recorder owns
 * the storage child. Archive generation runs in a PDC child process.
 */
class Store
{
    static constexpr uint64_t maxDecodedArchiveBytes = 1ULL << 32;

  public:
    explicit Store(Config config, std::string bootId);
    ~Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    Store(Store&&) = delete;
    Store& operator=(Store&&) = delete;

    uint64_t append(const std::vector<uint8_t>& wire, const Metadata& metadata);
    bool requiresRecovery() const noexcept;
    Snapshot snapshot(uint32_t dumpId);
    void finishSnapshot(const Snapshot& snapshot);
    void clearHistory();
    void deleteArchive(uint32_t dumpId, const std::string& filename);
    static void writeArchive(const Snapshot& snapshot);
    static void writeArchive(const Snapshot& snapshot, int output);
    static void
        reconcileArchive(const std::filesystem::path& archive,
                         uint64_t maxDecodedBytes = maxDecodedArchiveBytes);
    static std::vector<Record> readSegment(const std::filesystem::path& path);
    static void validateRecord(const std::vector<uint8_t>& wire,
                               const Metadata& metadata);

    const Config& configuration() const;
    int duplicateLock() const;
    uint64_t allocatedBytes() const;
    std::vector<std::filesystem::path> archives() const;
    std::filesystem::path reassignArchive(const std::filesystem::path& archive,
                                          uint32_t dumpId);

  private:
    struct SegmentSize
    {
        uint64_t lastId = 0;
        uint64_t records = 0;
        uint64_t metadataBytes = 0;
        uint64_t nativeBytes = 0;
    };

    struct Usage
    {
        uint64_t total = 0;
        uint64_t resident = 0;
        uint64_t exports = 0;
    };

    void checkMount() const;
    void reclaimTelemetryIfNeeded(std::optional<uint64_t> physical = {});
    void recover();
    void makeRoom(uint64_t recordBytes, uint64_t allocation, bool newSegment);
    Usage measureUsage() const;
    uint64_t reservation() const;
    void checkTotalAdmission(uint64_t used, uint64_t allocation) const;
    void checkAdmission(uint64_t used, uint64_t allocation,
                        uint64_t reclaimable = 0);

    Config config;
    std::string bootId;
    uint64_t mountId = 0;
    int lockFd = -1;
    uint64_t lastId = 0;
    bool healthy = true;
    std::chrono::steady_clock::time_point nextTelemetryReclaim =
        std::chrono::steady_clock::time_point::min();
    std::map<uint64_t, std::filesystem::path> segments;
    std::map<uint64_t, SegmentSize> segmentSizes;
    std::optional<Snapshot> activeSnapshot;
};
} // namespace nsm::stel
