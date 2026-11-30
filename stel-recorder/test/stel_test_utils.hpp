// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#pragma once

#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string_view>
#include <utility>

namespace nsm::stel::test
{
template <typename Callback>
class ScopeExit
{
  public:
    explicit ScopeExit(Callback callback) : callback(std::move(callback)) {}
    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;
    ~ScopeExit()
    {
        callback();
    }

  private:
    Callback callback;
};

class OwnedFd
{
  public:
    explicit OwnedFd(int value) : value(value) {}
    OwnedFd(const OwnedFd&) = delete;
    OwnedFd& operator=(const OwnedFd&) = delete;
    ~OwnedFd()
    {
        if (value >= 0)
            close(value);
    }
    int get() const
    {
        return value;
    }
    void reset()
    {
        if (value >= 0)
            close(std::exchange(value, -1));
    }

  private:
    int value;
};

// Optional standard codec in the external CI image. Codec-free tests still
// execute when it is absent; individual archive tests report explicit skips.
inline bool hasZstd()
{
    const auto* path = std::getenv("PATH");
    std::istringstream paths(path ? path : "");
    std::string directory;
    while (std::getline(paths, directory, ':'))
    {
        const auto candidate =
            std::filesystem::path(directory.empty() ? "." : directory) / "zstd";
        if (access(candidate.c_str(), X_OK) == 0)
            return true;
    }
    return false;
}

inline std::ofstream outputFile(const std::filesystem::path& path,
                                std::ios::openmode mode = std::ios::binary |
                                                          std::ios::trunc)
{
    std::ofstream output;
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.open(path, mode);
    return output;
}

inline void writeFile(const std::filesystem::path& path, std::string_view bytes,
                      std::ios::openmode mode = std::ios::binary |
                                                std::ios::trunc)
{
    auto output = outputFile(path, mode);
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    output.close();
}
} // namespace nsm::stel::test
