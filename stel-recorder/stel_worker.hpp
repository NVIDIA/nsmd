// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#pragma once

#include "stel_store.hpp"

#include <sys/types.h>
#include <systemd/sd-event.h>

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <memory>

namespace nsm::stel
{
/** One storage owner. Only bounded IPC and callbacks run on the manager loop.
 */
class Worker
{
  public:
    struct Result
    {
        nlohmann::json value;
        std::string error;
        std::string detail;
        // Borrowed for the duration of the callback.
        int snapshotFd = -1;
        explicit operator bool() const
        {
            return error.empty();
        }
    };
    using Callback = std::function<void(Result)>;
    static constexpr size_t maxPending = 64;
    static constexpr size_t maxPendingBytes = 1024 * 1024;
    static constexpr size_t maxFrameBytes = 64 * 1024;

    Worker(sd_event* event, Config config);
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    void start();
    bool available() const;
    bool submit(std::string operation, nlohmann::json arguments,
                Callback callback);
    void closeChannelInChild() const;
    std::function<void()> ready;
    std::function<void()> stopped;
    std::function<void(const std::string&)> failed;

  private:
    struct Pending
    {
        size_t bytes;
        uint64_t deadline;
        Callback callback;
        bool expectsSnapshotFd;
    };
    struct Outgoing
    {
        uint64_t id;
        std::vector<uint8_t> bytes;
    };
    static int ioCallback(sd_event_source*, int, uint32_t, void*);
    static int childCallback(sd_event_source*, const siginfo_t*, void*);
    static int reapCallback(sd_event_source*, uint64_t, void*);
    static int deadlineCallback(sd_event_source*, uint64_t, void*);
    void processIO(uint32_t events);
    void flush();
    void disconnect();
    void abortWorker();
    void reportFailure(const std::string& detail) noexcept;
    void failPending();
    void watchEvents();
    void armReaper();
    void watchDeadline(uint64_t deadline);
    void deferRestart();

    static constexpr auto initialRestartDelay = std::chrono::seconds(5);

    sd_event* event;
    Config config;
    sd_event_source* ioSource = nullptr;
    sd_event_source* childSource = nullptr;
    sd_event_source* reapSource = nullptr;
    sd_event_source* deadlineSource = nullptr;
    int channel = -1;
    int storeFence = -1;
    pid_t child = -1;
    bool initialized = false;
    std::chrono::steady_clock::time_point nextStart{};
    std::chrono::seconds restartDelay = initialRestartDelay;
    uint64_t nextId = 0;
    size_t pendingBytes = 0;
    std::map<uint64_t, Pending> pending;
    std::deque<Outgoing> outgoing;
};

nlohmann::json encodeSnapshot(const Snapshot& snapshot);
Snapshot decodeSnapshot(const nlohmann::json& value);
// Called only by the archive child, never by the manager event loop.
void loadSnapshotSegments(Snapshot& snapshot);
// Retain only the store fence in a one-shot archive or validator child.
void prepareArchiveChild(int fence);
nlohmann::json encodeMetadata(const Metadata& metadata);
} // namespace nsm::stel
