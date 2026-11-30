// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#pragma once

#include "stel_store.hpp"

#include <unistd.h>

#include <cerrno>
#include <functional>
#include <iosfwd>
#include <span>
#include <system_error>

namespace nsm::stel::detail
{

constexpr size_t maxWireBytes = 266;
constexpr size_t legacyWirePrefixBytes = 19;
constexpr size_t maxMetadataFields = 32;
constexpr size_t maxMetadataBytes = 64 * 1024;

class FD
{
  public:
    explicit FD(int value) : value(value)
    {
        if (value < 0)
        {
            throw std::system_error(errno, std::generic_category(),
                                    "STEL open");
        }
    }
    ~FD()
    {
        close(value);
    }
    FD(const FD&) = delete;
    FD& operator=(const FD&) = delete;
    FD(FD&&) = delete;
    FD& operator=(FD&&) = delete;
    int value;
};

void checked(int result, const char* operation);
void syncDirectory(const std::filesystem::path& path);
uint64_t roundUp(uint64_t value, uint64_t unit);
uint64_t unsignedField(const nlohmann::json& object, const char* key);
// Filesystem and streaming totals may exceed size_t on 32-bit HMCs.
void addSize(uint64_t& size, uint64_t added);
std::span<const uint8_t> nativeData(const Record& record);
nlohmann::json exportMetadata(const Record& record);

struct Scan
{
    uint64_t validBytes = 0;
    uint64_t firstId = 0;
    uint64_t lastId = 0;
    uint64_t records = 0;
    uint64_t metadataBytes = 0;
    uint64_t nativeBytes = 0;
    bool partial = false;
};

Scan scan(std::istream& input, std::optional<uint64_t> length = std::nullopt,
          std::vector<Record>* records = nullptr,
          const std::function<void(const Record&)>& visitor = {},
          bool accountExport = true);
Scan scan(const std::filesystem::path& path,
          std::vector<Record>* records = nullptr,
          const std::function<void(const Record&)>& visitor = {},
          bool accountExport = true);

} // namespace nsm::stel::detail
