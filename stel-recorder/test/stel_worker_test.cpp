// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#include "stel_worker.hpp"
#include "stel_test_utils.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <csignal>
#include <fstream>
#include <memory>
#include <optional>
#include <thread>

#include <gtest/gtest.h>

namespace nsm::stel
{
namespace
{
namespace fs = std::filesystem;
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;

static Metadata testMetadata(size_t bytes)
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
    result["NSM_MESSAGE_LENGTH"] = static_cast<uint64_t>(bytes);
    result["STEL_NATIVE_OFFSET"] = uint64_t{19};
    result["STEL_NATIVE_LENGTH"] = static_cast<uint64_t>(bytes - 19);
    result["NSM_CONFIGURATION_DEVICE_KEY"] = std::string("WORKER_TEST_GPU1");
    result["GPU_INVENTORY_PATH"] =
        std::string("/xyz/openbmc_project/inventory/GPU_1");
    return result;
}

class STELWorkerTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        sigset_t mask;
        sigemptyset(&mask);
        sigaddset(&mask, SIGCHLD);
        ASSERT_EQ(sigprocmask(SIG_BLOCK, &mask, &oldMask), 0);
        maskCaptured = true;
        ASSERT_GE(sd_event_new(&event), 0);
        auto directory = std::to_array("/dev/shm/stel-worker-test-XXXXXX");
        const auto* created = mkdtemp(directory.data());
        ASSERT_NE(created, nullptr);
        root = created;
        config = {root / "store",
                  "/dev/shm",
                  64ULL * 1024 * 1024,
                  60ULL * 1024 * 1024,
                  64ULL * 1024 * 1024,
                  128ULL * 1024 * 1024,
                  32768,
                  0};
    }

    void TearDown() override
    {
        if (stopped > 0)
        {
            kill(stopped, SIGCONT);
        }
        worker.reset();
        for (const auto pid : owned)
        {
            // Every PID here was forked by this fixture; do not reap or signal
            // another service's process. The Linux test runner is isolated.
            const auto deadline = Clock::now() + std::chrono::seconds(3);
            int status = 0;
            while (waitpid(pid, &status, WNOHANG) == 0)
            {
                if (Clock::now() >= deadline)
                {
                    kill(pid, SIGKILL);
                    waitpid(pid, &status, 0);
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        sd_event_unref(event);
        if (maskCaptured)
        {
            EXPECT_EQ(sigprocmask(SIG_SETMASK, &oldMask, nullptr), 0);
        }
        if (!root.empty())
        {
            fs::remove_all(root);
        }
    }

    bool until(const std::function<bool()>& predicate, int seconds = 10)
    {
        const auto deadline = Clock::now() + std::chrono::seconds(seconds);
        while (!predicate() && Clock::now() < deadline)
        {
            if (sd_event_run(event, 10000) < 0)
            {
                return false;
            }
        }
        return predicate();
    }

    pid_t child() const
    {
        std::ifstream input(
            "/proc/self/task/" + std::to_string(getpid()) + "/children");
        pid_t result = -1;
        input >> result;
        return result;
    }

    void start(int readinessSeconds = 10)
    {
        worker = std::make_unique<Worker>(event, config);
        worker->start();
        EXPECT_FALSE(worker->available());
        const auto pid = child();
        ASSERT_GT(pid, 0);
        owned.push_back(pid);
        ASSERT_TRUE(
            until([&] { return worker->available(); }, readinessSeconds));
    }

    void pauseWorker()
    {
        stopped = child();
        ASSERT_GT(stopped, 0);
        ASSERT_EQ(kill(stopped, SIGSTOP), 0);
        ASSERT_TRUE(until([&] {
            std::ifstream input("/proc/" + std::to_string(stopped) + "/stat");
            std::string line;
            std::getline(input, line);
            const auto end = line.rfind(')');
            return end != std::string::npos && line.substr(end + 2, 1) == "T";
        }));
    }

    void resumeWorker()
    {
        ASSERT_GT(stopped, 0);
        ASSERT_EQ(kill(stopped, SIGCONT), 0);
        stopped = -1;
    }

    Json appendArguments() const
    {
        return {{"Wire", Json::binary(wire)},
                {"Metadata", encodeMetadata(testMetadata(wire.size()))}};
    }

    std::vector<Record> records() const
    {
        std::vector<Record> result;
        for (const auto& path :
             fs::directory_iterator(config.path / "resident"))
        {
            auto part = Store::readSegment(path.path());
            result.insert(result.end(), part.begin(), part.end());
        }
        std::sort(result.begin(), result.end(),
                  [](const auto& a, const auto& b) { return a.id < b.id; });
        return result;
    }

    fs::path root;
    Config config{};
    sd_event* event = nullptr;
    sigset_t oldMask{};
    bool maskCaptured = false;
    std::unique_ptr<Worker> worker;
    std::vector<pid_t> owned;
    pid_t stopped = -1;
    std::vector<uint8_t> wire = std::vector<uint8_t>(266, 0xa5);
};

TEST_F(STELWorkerTest,
       SuccessFollowsDurableRecordAndStoppedWorkerDoesNotBlockLoop)
{
    start();
    pauseWorker();
    std::optional<Worker::Result> reply;
    ASSERT_TRUE(worker->submit("Append", appendArguments(), [&](auto value) {
        reply = std::move(value);
    }));
    bool timerFired = false;
    sd_event_source* timer = nullptr;
    uint64_t now = 0;
    ASSERT_GE(sd_event_now(event, CLOCK_MONOTONIC, &now), 0);
    ASSERT_GE(sd_event_add_time(
                  event, &timer, CLOCK_MONOTONIC, now + 20000, 0,
                  [](sd_event_source*, uint64_t, void* context) {
                      *static_cast<bool*>(context) = true;
                      return 0;
                  },
                  &timerFired),
              0);
    EXPECT_TRUE(until([&] { return timerFired; }));
    sd_event_source_unref(timer);
    EXPECT_FALSE(reply.has_value());
    EXPECT_TRUE(records().empty());
    resumeWorker();
    if (!until([&] { return reply.has_value(); }) || !reply)
    {
        FAIL() << "STEL worker did not reply";
    }
    ASSERT_TRUE(static_cast<bool>(*reply)) << reply->detail;
    EXPECT_EQ(reply->value, 1);
    const auto stored = records();
    ASSERT_EQ(stored.size(), 1);
    EXPECT_EQ(stored[0].id, 1);
    EXPECT_EQ(stored[0].wire, wire);
    std::ifstream cursor(config.path / ".sequence");
    uint64_t id = 0;
    cursor >> id;
    EXPECT_EQ(id, 1);
}

TEST_F(STELWorkerTest, ClearHistoryIsOrderedAndRepliesAfterDeletion)
{
    start();
    pauseWorker();
    std::optional<Worker::Result> first;
    std::optional<Worker::Result> cleared;
    ASSERT_TRUE(worker->submit("Append", appendArguments(), [&](auto result) {
        first = std::move(result);
    }));
    ASSERT_TRUE(
        worker->submit("ClearHistory", nlohmann::json::object(),
                       [&](auto result) { cleared = std::move(result); }));
    EXPECT_FALSE(cleared.has_value());
    resumeWorker();
    if (!until([&] { return cleared.has_value(); }) || !cleared)
    {
        FAIL() << "STEL worker did not reply";
    }
    ASSERT_TRUE(first && *first);
    ASSERT_TRUE(static_cast<bool>(*cleared)) << cleared->detail;
    EXPECT_TRUE(records().empty());

    std::optional<Worker::Result> next;
    ASSERT_TRUE(worker->submit("Append", appendArguments(), [&](auto result) {
        next = std::move(result);
    }));
    if (!until([&] { return next.has_value(); }) || !next)
    {
        FAIL() << "STEL worker did not reply";
    }
    ASSERT_TRUE(static_cast<bool>(*next)) << next->detail;
    EXPECT_EQ(next->value, 2);
}

TEST_F(STELWorkerTest, CountAdmissionRejectsExcessWithoutConsumingStorageIds)
{
    start();
    pauseWorker();
    std::vector<Worker::Result> replies;
    size_t rejected = 0;
    for (size_t i = 0; i < Worker::maxPending + 5; ++i)
    {
        if (!worker->submit("Append", appendArguments(), [&](auto value) {
                replies.push_back(std::move(value));
            }))
        {
            ++rejected;
        }
    }
    EXPECT_EQ(rejected, 6);
    EXPECT_TRUE(replies.empty());
    std::optional<Worker::Result> control;
    ASSERT_TRUE(worker->submit("Archives", {{"Offset", 0}}, [&](auto value) {
        control = std::move(value);
    }));
    resumeWorker();
    ASSERT_TRUE(until([&] {
        return replies.size() == Worker::maxPending - 1 && control.has_value();
    }));
    ASSERT_TRUE(control && *control);
    for (size_t i = 0; i < replies.size(); ++i)
    {
        ASSERT_TRUE(static_cast<bool>(replies[i])) << replies[i].detail;
        EXPECT_EQ(replies[i].value, i + 1);
    }
    EXPECT_EQ(records().size(), Worker::maxPending - 1);
}

TEST_F(STELWorkerTest, ByteAdmissionAndOversizedFrameRejectBeforeSending)
{
    start();
    pauseWorker();
    size_t completed = 0;
    size_t accepted = 0;
    auto callback = [&](Worker::Result reply) {
        EXPECT_EQ(reply.error, "InvalidArgument");
        ++completed;
    };
    // This is deliberately synthetic internal IPC, not valid NSM input.
    // Valid AppendRecord sizes reach the count cap before the byte cap.
    const Json synthetic{{"Padding", std::string(24ULL * 1024, 'x')}};
    for (size_t i = 0; i < Worker::maxPending; ++i)
    {
        if (worker->submit("UnknownTestOperation", synthetic, callback))
        {
            ++accepted;
        }
    }
    EXPECT_GT(accepted, 0);
    EXPECT_LT(accepted, Worker::maxPending);
    EXPECT_FALSE(worker->submit("Append", appendArguments(), callback));
    EXPECT_FALSE(worker->submit(
        "UnknownTestOperation",
        {{"Padding", std::string(Worker::maxFrameBytes, 'x')}}, callback));
    resumeWorker();
    ASSERT_TRUE(until([&] { return completed == accepted; }));
    EXPECT_TRUE(records().empty());
    std::optional<Worker::Result> valid;
    ASSERT_TRUE(worker->submit("Append", appendArguments(), [&](auto value) {
        valid = std::move(value);
    }));
    if (!until([&] { return valid.has_value(); }) || !valid)
    {
        FAIL() << "STEL worker did not reply";
    }
    ASSERT_TRUE(static_cast<bool>(*valid));
    EXPECT_EQ(valid->value, 1);
}

TEST_F(STELWorkerTest, DeadWorkerFailsEveryPendingCallAndCanRecover)
{
    start();
    pauseWorker();
    std::vector<Worker::Result> replies;
    for (size_t i = 0; i < 3; ++i)
    {
        ASSERT_TRUE(
            worker->submit("Append", appendArguments(), [&](auto value) {
                replies.push_back(std::move(value));
            }));
    }
    const auto oldChild = stopped;
    ASSERT_EQ(kill(oldChild, SIGKILL), 0);
    stopped = -1;
    ASSERT_TRUE(until([&] { return replies.size() == 3; }));
    for (const auto& reply : replies)
    {
        EXPECT_EQ(reply.error, "Unavailable");
        EXPECT_TRUE(reply.value.is_null());
    }
    EXPECT_TRUE(records().empty());
    ASSERT_TRUE(until([&] {
        worker->start();
        return worker->available();
    }));
    const auto newChild = child();
    ASSERT_NE(newChild, oldChild);
    owned.push_back(newChild);
    std::optional<Worker::Result> reply;
    ASSERT_TRUE(worker->submit("Append", appendArguments(), [&](auto value) {
        reply = std::move(value);
    }));
    if (!until([&] { return reply.has_value(); }) || !reply)
    {
        FAIL() << "STEL worker did not reply";
    }
    ASSERT_TRUE(static_cast<bool>(*reply));
    EXPECT_EQ(reply->value, 1);
}

TEST_F(STELWorkerTest, SnapshotWithThousandSegmentsUsesBoundedReply)
{
    auto fields = testMetadata(wire.size());
    for (const auto* key :
         {"NSM_CONFIGURATION_DEVICE_KEY", "GPU_INVENTORY_PATH",
          "GPU_DEVICE_UUID", "MCTP_ENDPOINT_UUID"})
    {
        fields[key] = std::string(1024, '\x01');
    }
    {
        // Escaped bounded metadata creates one record per 32 KiB segment.
        // This exercises a real history whose path list exceeds IPC capacity.
        Store seed(config, "fixture-boot");
        for (uint64_t id = 1; id <= 1000; ++id)
        {
            ASSERT_EQ(seed.append(wire, fields), id);
        }
    }
    // Instrumented recovery of 1,000 metadata-heavy segments is slower than
    // the empty-store fixture. This bounds only test readiness waiting.
    start(60);
    std::optional<Worker::Result> reply;
    ASSERT_TRUE(worker->submit("Snapshot", {{"Id", 9}}, [&](auto value) {
        reply = std::move(value);
    }));
    if (!until([&] { return reply.has_value(); }, 30) || !reply)
    {
        FAIL() << "STEL worker did not reply";
    }
    ASSERT_TRUE(static_cast<bool>(*reply)) << reply->detail;
    EXPECT_LT(Json::to_cbor(reply->value).size(), Worker::maxFrameBytes);
    auto snapshot = decodeSnapshot(reply->value);
    EXPECT_TRUE(snapshot.segments.empty());
    loadSnapshotSegments(snapshot);
    EXPECT_EQ(snapshot.segments.size(), 1000);
    EXPECT_EQ(Json::parse(snapshot.manifest).at("RecordCount"), 1000);
    std::optional<Worker::Result> finish;
    ASSERT_TRUE(worker->submit("Finish", {{"Id", 9}}, [&](auto value) {
        finish = std::move(value);
    }));
    if (!until([&] { return finish.has_value(); }) || !finish)
    {
        FAIL() << "STEL worker did not reply";
    }
    ASSERT_TRUE(static_cast<bool>(*finish));
    EXPECT_EQ(records().size(), 1000);
}

TEST_F(STELWorkerTest, ArchiveChildRetainsFenceAfterManagerAndWorkerRelease)
{
    start();
    const auto workerPid = child();
    const auto ready = root / "archive-ready";
    const auto release = root / "archive-release";
    const auto archivePid = fork();
    ASSERT_GE(archivePid, 0);
    if (archivePid == 0)
    {
        // This method deliberately closes unrelated descriptors. Use a new
        // filesystem marker rather than an inherited test-only pipe.
        worker->closeChannelInChild();
        try
        {
            test::writeFile(ready, "ready\n");
        }
        catch (...)
        {
            _exit(126);
        }
        const auto deadline = Clock::now() + std::chrono::seconds(5);
        while (!fs::exists(release) && Clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        _exit(fs::exists(release) ? 0 : 1);
    }
    owned.push_back(archivePid);
    ASSERT_TRUE(until([&] { return fs::exists(ready); }));
    worker.reset();
    int status = 0;
    ASSERT_EQ(waitpid(workerPid, &status, 0), workerPid);
    EXPECT_THROW(Store(config, "archive-still-active"), std::system_error);
    test::writeFile(release, "release\n");
    ASSERT_EQ(waitpid(archivePid, &status, 0), archivePid);
    ASSERT_TRUE(WIFEXITED(status));
    EXPECT_EQ(WEXITSTATUS(status), 0);
    EXPECT_NO_THROW(Store(config, "after-last-lock-holder"));
}
} // namespace
} // namespace nsm::stel
