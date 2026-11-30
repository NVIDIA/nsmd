// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#include "stel_worker.hpp"
#include "stel_test_utils.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

namespace
{
enum class Fault
{
    none,
    disable,
    clock,
    deadline,
    enable
};
struct Faults
{
    Fault fault = Fault::none;
    sd_event_source* timer = nullptr;
    sd_event_source* watchdog = nullptr;
    pid_t child = -1;
    size_t unrefs = 0;
    size_t armCalls = 0;
    size_t failAfter = 0;
    bool childWatchFailure = false;
    bool runningOnce = false;
    bool reaped = false;
    bool holdChild = false;
} injected;

static bool fail(Fault fault)
{
    return injected.fault == fault && injected.armCalls++ >= injected.failAfter;
}
} // namespace

// GNU ld --wrap requires these link-time symbol names.
// NOLINTBEGIN(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,readability-identifier-naming)
extern "C"
{
int __real_sd_event_add_time(sd_event*, sd_event_source**, clockid_t, uint64_t,
                             uint64_t, sd_event_time_handler_t, void*);
int __wrap_sd_event_add_time(sd_event* event, sd_event_source** source,
                             clockid_t clock, uint64_t usec, uint64_t accuracy,
                             sd_event_time_handler_t callback, void* context)
{
    const auto rc = __real_sd_event_add_time(event, source, clock, usec,
                                             accuracy, callback, context);
    if (rc >= 0)
    {
        if (injected.timer == nullptr)
        {
            injected.timer = *source;
        }
        else
        {
            injected.watchdog = *source;
        }
    }
    return rc;
}
sd_event_source* __real_sd_event_source_unref(sd_event_source*);
sd_event_source* __wrap_sd_event_source_unref(sd_event_source* source)
{
    if (source != nullptr && source == injected.timer)
    {
        ++injected.unrefs;
    }
    return __real_sd_event_source_unref(source);
}
int __real_sd_event_source_set_enabled(sd_event_source*, int);
int __wrap_sd_event_source_set_enabled(sd_event_source* source, int mode)
{
    if (source == injected.timer &&
        ((mode == SD_EVENT_OFF && fail(Fault::disable)) ||
         (mode == SD_EVENT_ONESHOT && fail(Fault::enable))))
    {
        return -EIO;
    }
    return __real_sd_event_source_set_enabled(source, mode);
}
int __real_sd_event_now(sd_event*, clockid_t, uint64_t*);
int __wrap_sd_event_now(sd_event* event, clockid_t clock, uint64_t* now)
{
    if (fail(Fault::clock))
    {
        return -EIO;
    }
    return __real_sd_event_now(event, clock, now);
}
int __real_sd_event_source_set_time(sd_event_source*, uint64_t);
int __wrap_sd_event_source_set_time(sd_event_source* source, uint64_t time)
{
    if (source == injected.timer && fail(Fault::deadline))
    {
        return -EIO;
    }
    return __real_sd_event_source_set_time(source, time);
}
int __real_sd_event_add_child(sd_event*, sd_event_source**, pid_t, int,
                              sd_event_child_handler_t, void*);
int __wrap_sd_event_add_child(sd_event* event, sd_event_source** source,
                              pid_t pid, int options,
                              sd_event_child_handler_t callback, void* context)
{
    injected.child = pid;
    if (injected.childWatchFailure)
    {
        return -EIO;
    }
    return __real_sd_event_add_child(event, source, pid, options, callback,
                                     context);
}
pid_t __real_waitpid(pid_t, int*, int);
pid_t __wrap_waitpid(pid_t pid, int* status, int options)
{
    if (pid == injected.child && options == WNOHANG && injected.runningOnce)
    {
        injected.runningOnce = false;
        return 0;
    }
    const auto result = __real_waitpid(pid, status, options);
    if (pid == injected.child && result == pid)
    {
        injected.reaped = true;
    }
    return result;
}
int __real_kill(pid_t, int);
int __wrap_kill(pid_t pid, int signal)
{
    if (pid == injected.child && signal == SIGKILL && injected.holdChild)
    {
        return 0;
    }
    return __real_kill(pid, signal);
}
}
// NOLINTEND(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,readability-identifier-naming)

namespace nsm::stel
{
namespace
{
class STELWorkerFaultTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        injected = {};
        sigset_t mask;
        sigemptyset(&mask);
        sigaddset(&mask, SIGCHLD);
        ASSERT_EQ(sigprocmask(SIG_BLOCK, &mask, &oldMask), 0);
        capturedMask = true;
        ASSERT_GE(sd_event_new(&event), 0);
    }
    void TearDown() override
    {
        injected.fault = Fault::none;
        injected.runningOnce = false;
        injected.holdChild = false;
        worker.reset();
        if (injected.child > 0 && !injected.reaped)
        {
            kill(injected.child, SIGKILL);
            while (__real_waitpid(injected.child, nullptr, 0) < 0 &&
                   errno == EINTR)
            {}
        }
        sd_event_unref(event);
        if (capturedMask)
        {
            EXPECT_EQ(sigprocmask(SIG_SETMASK, &oldMask, nullptr), 0);
        }
        if (!root.empty())
        {
            std::filesystem::remove_all(root);
        }
    }
    void create()
    {
        // Every test fails the child-watch registration before storage can
        // become available. No production path or daemon is opened by parent.
        worker = std::make_unique<Worker>(event, Config{});
        worker->failed = [&](const auto&) { ++failures; };
        injected.childWatchFailure = true;
    }
    bool runUntil(const std::function<bool()>& finished)
    {
        const auto end =
            std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (!finished() && std::chrono::steady_clock::now() < end)
        {
            if (sd_event_run(event, 10000) < 0)
            {
                return false;
            }
        }
        return finished();
    }
    std::filesystem::path root;
    sd_event* event = nullptr;
    std::unique_ptr<Worker> worker;
    sigset_t oldMask{};
    bool capturedMask = false;
    size_t failures = 0;
};

TEST_F(STELWorkerFaultTest, ConstructorDisableFailureUnrefsTimerBeforeThrow)
{
    injected.fault = Fault::disable;
    EXPECT_THROW(create(), std::system_error);
    EXPECT_EQ(injected.unrefs, 1U);
    EXPECT_EQ(injected.child, -1);
}

TEST_F(STELWorkerFaultTest, FailedChildWatchIsReapedAsynchronously)
{
    create();
    EXPECT_THROW(worker->start(), std::system_error);
    ASSERT_GT(injected.child, 0);
    EXPECT_FALSE(worker->available());
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!injected.reaped && std::chrono::steady_clock::now() < deadline)
    {
        ASSERT_GE(sd_event_run(event, 10000), 0);
    }
    EXPECT_TRUE(injected.reaped);
    EXPECT_EQ(failures, 0U);
}

TEST_F(STELWorkerFaultTest, OldestRequestExpiresWhileOwnerRemainsFenced)
{
    auto directory = std::to_array("/dev/shm/stel-worker-watchdog-XXXXXX");
    const auto* created = mkdtemp(directory.data());
    ASSERT_NE(created, nullptr);
    root = created;
    const Config config{
        root / "store",
        "/dev/shm",
        4ULL * 1024 * 1024,
        3ULL * 1024 * 1024,
        4ULL * 1024 * 1024,
        8ULL * 1024 * 1024,
        32768,
        0};
    worker = std::make_unique<Worker>(event, config);
    std::string failure;
    worker->failed = [&](const auto& error) { failure = error; };
    worker->start();
    ASSERT_TRUE(runUntil([&] { return worker->available(); }));
    const auto writer = injected.child;
    ASSERT_GT(writer, 0);
    ASSERT_EQ(kill(writer, SIGSTOP), 0);
    ASSERT_TRUE(runUntil([&] {
        std::ifstream input("/proc/" + std::to_string(writer) + "/stat");
        std::string line;
        std::getline(input, line);
        const auto end = line.rfind(')');
        return end != std::string::npos && line.substr(end + 2, 1) == "T";
    }));

    std::vector<Worker::Result> replies;
    const auto complete = [&](auto result) { replies.push_back(result); };
    ASSERT_TRUE(worker->submit("Archives", {{"Offset", 0}}, complete));
    uint64_t firstDeadline = 0;
    ASSERT_GE(sd_event_source_get_time(injected.watchdog, &firstDeadline), 0);
    ASSERT_TRUE(worker->submit("Archives", {{"Offset", 0}}, complete));
    uint64_t secondDeadline = 0;
    ASSERT_GE(sd_event_source_get_time(injected.watchdog, &secondDeadline), 0);
    EXPECT_EQ(secondDeadline, firstDeadline);

    // Simulate an expired deadline while kernel I/O prevents child exit.
    injected.holdChild = true;
    ASSERT_GE(sd_event_source_set_time(injected.watchdog, 1), 0);
    ASSERT_TRUE(runUntil([&] { return replies.size() == 2; }));
    EXPECT_FALSE(worker->available());
    EXPECT_EQ(failure, "STEL storage request timed out");
    for (const auto& result : replies)
    {
        EXPECT_EQ(result.error, "Unavailable");
    }
    EXPECT_THROW(Store(config, "old-writer"), std::system_error);
    worker->start();
    EXPECT_EQ(injected.child, writer);

    injected.holdChild = false;
    ASSERT_EQ(kill(writer, SIGKILL), 0);
    ASSERT_TRUE(
        runUntil([&] { return kill(writer, 0) < 0 && errno == ESRCH; }));
    worker->start();
    EXPECT_EQ(injected.child, writer);
    EXPECT_NO_THROW(Store(config, "after-exit"));
}

class STELWorkerArmFaultTest :
    public STELWorkerFaultTest,
    public testing::WithParamInterface<Fault>
{};
TEST_P(STELWorkerArmFaultTest, InitialArmFailureRequestsEventLoopShutdown)
{
    create();
    injected.fault = GetParam();
    EXPECT_THROW(worker->start(), std::system_error);
    EXPECT_FALSE(worker->available());
    int status = 0;
    EXPECT_GE(sd_event_get_exit_code(event, &status), 0);
    EXPECT_EQ(status, EXIT_FAILURE);
    EXPECT_EQ(failures, 1U);
}
TEST_P(STELWorkerArmFaultTest, CallbackArmFailureRequestsEventLoopShutdown)
{
    create();
    injected.fault = GetParam();
    injected.failAfter = 1;
    injected.runningOnce = true;
    EXPECT_THROW(worker->start(), std::system_error);
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(3);
    int result = 0;
    while (result >= 0 && failures == 0 &&
           std::chrono::steady_clock::now() < deadline)
    {
        result = sd_event_run(event, 10000);
    }
    EXPECT_EQ(failures, 1U);
    int status = 0;
    EXPECT_GE(sd_event_get_exit_code(event, &status), 0);
    EXPECT_EQ(status, EXIT_FAILURE);
    EXPECT_FALSE(worker->available());
}
INSTANTIATE_TEST_SUITE_P(ReaperInfrastructure, STELWorkerArmFaultTest,
                         testing::Values(Fault::clock, Fault::deadline,
                                         Fault::enable));
} // namespace
} // namespace nsm::stel
