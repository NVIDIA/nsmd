// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#pragma once

#include "tar_compress_lock.hpp"

#include <phosphor-logging/lg2.hpp>

#include <cstdint>
#include <stdexcept>

namespace nsm::stel
{
/** Own the existing shared compression lock for commands or streamed codecs. */
class CompressionLock
{
  public:
    explicit CompressionLock(
        const char* path,
        std::chrono::milliseconds lockWait =
            phosphor::dump::compression::defaultLockWait)
    {
        fd = open(path, O_CREAT | O_CLOEXEC | O_RDWR, 0644);
        if (fd < 0)
        {
            throw std::runtime_error("Cannot open dump compression lock");
        }
        const auto deadline = std::chrono::steady_clock::now() + lockWait;
        bool waitingLogged = false;
        while (flock(fd, LOCK_EX | LOCK_NB) != 0)
        {
            if ((errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR) ||
                std::chrono::steady_clock::now() >= deadline)
            {
                close(fd);
                fd = -1;
                throw std::runtime_error(
                    "Cannot acquire dump compression lock");
            }
            if (!waitingLogged)
            {
                lg2::debug(
                    "Waiting up to {WAIT_MS} ms for dump compression lock "
                    "{LOCK_PATH}",
                    "WAIT_MS", static_cast<uint64_t>(lockWait.count()),
                    "LOCK_PATH", path);
                waitingLogged = true;
            }
            std::this_thread::sleep_for(
                phosphor::dump::compression::lockRetryInterval);
        }
    }
    ~CompressionLock()
    {
        if (fd >= 0)
        {
            close(fd);
        }
    }
    CompressionLock(const CompressionLock&) = delete;
    CompressionLock& operator=(const CompressionLock&) = delete;

  private:
    int fd = -1;
};

} // namespace nsm::stel
