/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

/**
 * The knob bridge (producer contract v3): the glue between the NST
 * module's KnobApply shape and nsmd's asynchronous set operations. Pinned
 * here: the status mapping, the value converters (any converter's value
 * reaches the handler, a refused number is InvalidValue without a write; the
 * power-limit converter's check, rounding and persistency), the outcome
 * reported once through done() (success, device unreachable, timeout, a
 * throwing setter), the refresh of the operation's sensor after the outcome
 * as the PATCH does it, and the loop-post hook that runs a job on nsmd's
 * default sd_event loop.
 * The module side (held knob, bind by anchor, Apply through the poster) is
 * tested in nvidia-tal (lib/nst/test/nst_knobs_test.cpp).
 */

#include "test/commonMock.hpp"
#include "test/mockDBusHandler.hpp"

#include <gtest/gtest.h>

using namespace ::testing;

#include "nst/nstKnobBridge.hpp"

#include <sdeventplus/event.hpp>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <vector>

using namespace nsm;
using tal::nst::KnobStatus;

namespace
{

/** A setter that records its arguments and reports a chosen status, the
 *  way nsmd's setters do: the status is written on a failure path only,
 *  a successful write leaves it as the caller initialized it. */
struct FakeSetter
{
    std::vector<std::tuple<bool, uint32_t>> calls;
    std::optional<AsyncOperationStatusType> failure;

    AsyncSetOperationHandler setter()
    {
        return [this](const AsyncSetOperationValueType& value,
                      AsyncOperationStatusType* status,
                      std::shared_ptr<NsmDevice>) -> requester::Coroutine {
            calls.push_back(std::get<std::tuple<bool, uint32_t>>(value));
            if (failure)
            {
                *status = *failure;
                co_return NSM_SW_ERROR_COMMAND_FAIL;
            }
            co_return NSM_SW_SUCCESS;
        };
    }
};

/** The control's sensor: records each refresh and how many outcomes were
 *  already reported when it ran. */
class RecordingSensor : public MockSensor
{
  public:
    explicit RecordingSensor(const std::vector<KnobStatus>& reported) :
        MockSensor("recordingSensor", "TestType"), reported(reported)
    {}

    requester::Coroutine update(std::shared_ptr<NsmDevice> device) override
    {
        devices.push_back(device);
        reportedBefore.push_back(reported.size());
        co_return NSM_SW_SUCCESS;
    }

    const std::vector<KnobStatus>& reported;
    std::vector<std::shared_ptr<NsmDevice>> devices;
    std::vector<size_t> reportedBefore;
};

struct NstKnobBridgeTest : testing::Test, utils::DBusTest
{
    std::shared_ptr<MockNsmDevice> gpu = std::make_shared<MockNsmDevice>(
        NSM_DEV_ID_GPU, 0, "NSM_DEVICE_INSTANCE_NUMBER", "0", 0);
    FakeSetter fake;
    std::vector<KnobStatus> reported;
    std::shared_ptr<RecordingSensor> sensor =
        std::make_shared<RecordingSensor>(reported);

    tal::nst::KnobDone done()
    {
        return [this](KnobStatus status) { reported.push_back(status); };
    }

    /** The control's set operation on the GPU, as registered for its PATCH;
     *  without a sensor unless one is given. */
    AsyncSetOperationInfo operation(AsyncSetOperationHandler handler,
                                    std::shared_ptr<NsmObject> withSensor = {})
    {
        return AsyncSetOperationInfo{std::move(handler), std::move(withSensor),
                                     gpu};
    }
};

TEST_F(NstKnobBridgeTest, StatusMapping)
{
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::Success),
              KnobStatus::Ok);
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::InvalidArgument),
              KnobStatus::InvalidValue);
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::UnsupportedRequest),
              KnobStatus::Unsupported);
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::Timeout),
              KnobStatus::Timeout);
    // Everything else is a failure the controller cannot act on.
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::InternalFailure),
              KnobStatus::Failed);
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::WriteFailure),
              KnobStatus::Failed);
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::Unavailable),
              KnobStatus::Failed);
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::ResourceNotFound),
              KnobStatus::Failed);
    EXPECT_EQ(nst::knobStatus(AsyncOperationStatusType::InProgress),
              KnobStatus::Failed);
}

TEST_F(NstKnobBridgeTest, ApplyRunsTheSetterWithTheRoundedWattsAndReportsOk)
{
    auto apply = nst::makeApply(operation(fake.setter()),
                                nst::powerLimitValue(true));
    apply(1799.6, done());
    ASSERT_EQ(fake.calls.size(), 1u);
    EXPECT_EQ(fake.calls[0], std::make_tuple(true, 1800u));
    ASSERT_EQ(reported.size(), 1u);
    EXPECT_EQ(reported[0], KnobStatus::Ok);
}

TEST_F(NstKnobBridgeTest, OneShotKnobWritesNotPersistent)
{
    auto apply = nst::makeApply(operation(fake.setter()),
                                nst::powerLimitValue(false));
    apply(1700.4, done());
    ASSERT_EQ(fake.calls.size(), 1u);
    EXPECT_EQ(fake.calls[0], std::make_tuple(false, 1700u));
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Ok});
}

TEST_F(NstKnobBridgeTest, BoundaryValuesAreWritten)
{
    auto apply = nst::makeApply(operation(fake.setter()),
                                nst::powerLimitValue(true));
    apply(0.0, done());
    apply(static_cast<double>(std::numeric_limits<uint32_t>::max()), done());
    ASSERT_EQ(fake.calls.size(), 2u);
    EXPECT_EQ(std::get<1>(fake.calls[0]), 0u);
    EXPECT_EQ(std::get<1>(fake.calls[1]), std::numeric_limits<uint32_t>::max());
    EXPECT_EQ(reported,
              (std::vector<KnobStatus>{KnobStatus::Ok, KnobStatus::Ok}));
}

TEST_F(NstKnobBridgeTest, OutOfRangeIsRejectedWithoutAWrite)
{
    auto apply = nst::makeApply(operation(fake.setter()),
                                nst::powerLimitValue(true));
    apply(-1.0, done());
    apply(std::numeric_limits<double>::quiet_NaN(), done());
    apply(5e9, done());
    apply(std::numeric_limits<double>::infinity(), done());
    EXPECT_TRUE(fake.calls.empty());
    EXPECT_EQ(reported, (std::vector<KnobStatus>{KnobStatus::InvalidValue,
                                                 KnobStatus::InvalidValue,
                                                 KnobStatus::InvalidValue,
                                                 KnobStatus::InvalidValue}));
}

TEST_F(NstKnobBridgeTest, UnreachableDeviceIsReportedFailed)
{
    // The write to a device that is gone fails in postPatchIO: the setter
    // reports WriteFailure; an unavailable device reports Unavailable.
    fake.failure = AsyncOperationStatusType::WriteFailure;
    auto apply = nst::makeApply(operation(fake.setter()),
                                nst::powerLimitValue(true));
    apply(1800.0, done());
    fake.failure = AsyncOperationStatusType::Unavailable;
    apply(1800.0, done());
    EXPECT_EQ(fake.calls.size(), 2u);
    EXPECT_EQ(reported, (std::vector<KnobStatus>{KnobStatus::Failed,
                                                 KnobStatus::Failed}));
}

TEST_F(NstKnobBridgeTest, TimeoutAndRejectionsKeepTheirMeaning)
{
    auto apply = nst::makeApply(operation(fake.setter()),
                                nst::powerLimitValue(false));
    fake.failure = AsyncOperationStatusType::Timeout;
    apply(1800.0, done());
    fake.failure = AsyncOperationStatusType::InvalidArgument;
    apply(1800.0, done());
    fake.failure = AsyncOperationStatusType::UnsupportedRequest;
    apply(1800.0, done());
    EXPECT_EQ(reported, (std::vector<KnobStatus>{KnobStatus::Timeout,
                                                 KnobStatus::InvalidValue,
                                                 KnobStatus::Unsupported}));
}

TEST_F(NstKnobBridgeTest, ThrowingSetterIsReportedFailedAndTheProcessSurvives)
{
    // A setter that fails before its coroutine starts (the std::function
    // itself throws) is caught by the bridge and reported Failed, once.
    AsyncSetOperationHandler throwing =
        [](const AsyncSetOperationValueType&, AsyncOperationStatusType*,
           std::shared_ptr<NsmDevice>) -> requester::Coroutine {
        throw std::runtime_error("setter failed");
    };
    auto apply = nst::makeApply(operation(throwing),
                                nst::powerLimitValue(true));
    EXPECT_NO_THROW(apply(1800.0, done()));
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Failed});
}

TEST_F(NstKnobBridgeTest, WriteIsReadBackAfterTheOutcome)
{
    // As the PATCH: the handler, then the refresh of the operation's sensor
    // on the same device; the outcome is reported before the refresh.
    auto apply = nst::makeApply(operation(fake.setter(), sensor),
                                nst::powerLimitValue(false));
    apply(1500.0, done());
    EXPECT_EQ(fake.calls, (std::vector<std::tuple<bool, uint32_t>>{
                              std::make_tuple(false, 1500u)}));
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Ok});
    ASSERT_EQ(sensor->devices.size(), 1u);
    EXPECT_EQ(sensor->devices[0], gpu);
    EXPECT_EQ(sensor->reportedBefore, std::vector<size_t>{1u});
}

TEST_F(NstKnobBridgeTest, RefusedWriteIsReadBackLikeThePatch)
{
    // The PATCH refreshes after a refused write too; the outcome stays the
    // refusal.
    fake.failure = AsyncOperationStatusType::WriteFailure;
    auto apply = nst::makeApply(operation(fake.setter(), sensor),
                                nst::powerLimitValue(false));
    apply(1500.0, done());
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Failed});
    EXPECT_EQ(sensor->devices.size(), 1u);
}

TEST_F(NstKnobBridgeTest, ThrowingSetterIsNotReadBack)
{
    AsyncSetOperationHandler throwing =
        [](const AsyncSetOperationValueType&, AsyncOperationStatusType*,
           std::shared_ptr<NsmDevice>) -> requester::Coroutine {
        throw std::runtime_error("setter failed");
    };
    auto apply = nst::makeApply(operation(throwing, sensor),
                                nst::powerLimitValue(false));
    EXPECT_NO_THROW(apply(1500.0, done()));
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Failed});
    EXPECT_TRUE(sensor->devices.empty());
}

TEST_F(NstKnobBridgeTest, InvalidArgumentFromTheSetterIsInvalidValue)
{
    // As in setImpl: a setter that throws InvalidArgument is an invalid
    // value, not a failure; nothing is read back.
    AsyncSetOperationHandler refusing =
        [](const AsyncSetOperationValueType&, AsyncOperationStatusType*,
           std::shared_ptr<NsmDevice>) -> requester::Coroutine {
        throw sdbusplus::error::xyz::openbmc_project::common::InvalidArgument{};
    };
    auto apply = nst::makeApply(operation(refusing, sensor),
                                nst::powerLimitValue(false));
    EXPECT_NO_THROW(apply(1500.0, done()));
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::InvalidValue});
    EXPECT_TRUE(sensor->devices.empty());
}

TEST_F(NstKnobBridgeTest, OfflineDeviceIsNotReadBack)
{
    gpu->initDeviceDiscovery();
    ASSERT_FALSE(gpu->isOnline());
    auto apply = nst::makeApply(operation(fake.setter(), sensor),
                                nst::powerLimitValue(false));
    apply(1500.0, done());
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Ok});
    EXPECT_TRUE(sensor->devices.empty());
}

/** A sensor whose refresh fails before its coroutine starts. */
class ThrowingSensor : public MockSensor
{
  public:
    ThrowingSensor() : MockSensor("throwingSensor", "TestType") {}

    requester::Coroutine update(std::shared_ptr<NsmDevice>) override
    {
        throw std::runtime_error("read-back failed");
    }
};

TEST_F(NstKnobBridgeTest, ThrowingReadBackKeepsTheOutcome)
{
    // The refresh runs after the reply and has no handler of its own: its
    // exception leaves applyKnob. requester::Coroutine logs and keeps it; in
    // the coverage build, where coroutines are plain functions, it reaches
    // this caller. Either way the reply already sent is the only one.
    auto apply = nst::makeApply(
        operation(fake.setter(), std::make_shared<ThrowingSensor>()),
        nst::powerLimitValue(false));
    try
    {
        apply(1500.0, done());
    }
    catch (const std::runtime_error&)
    {}
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Ok});
}

// The generic part: any control's operation with its own converter.

TEST_F(NstKnobBridgeTest, AnyConverterValueReachesTheHandler)
{
    // A knob whose handler takes a bool: the converter's value is what the
    // handler gets, and the operation's sensor is refreshed as for any knob.
    std::vector<AsyncSetOperationValueType> values;
    AsyncSetOperationHandler handler =
        [&values](const AsyncSetOperationValueType& value,
                  AsyncOperationStatusType*,
                  std::shared_ptr<NsmDevice>) -> requester::Coroutine {
        values.push_back(value);
        co_return NSM_SW_SUCCESS;
    };
    nst::KnobValue toBool =
        [](double v) -> std::optional<AsyncSetOperationValueType> {
        return v != 0.0;
    };
    auto apply = nst::makeApply(operation(handler, sensor), toBool);
    apply(1.0, done());
    apply(0.0, done());
    ASSERT_EQ(values.size(), 2u);
    EXPECT_EQ(std::get<bool>(values[0]), true);
    EXPECT_EQ(std::get<bool>(values[1]), false);
    EXPECT_EQ(reported,
              (std::vector<KnobStatus>{KnobStatus::Ok, KnobStatus::Ok}));
    EXPECT_EQ(sensor->devices.size(), 2u);
}

TEST_F(NstKnobBridgeTest, RefusedValueIsInvalidWithoutAWrite)
{
    // A converter that refuses the number: InvalidValue, no handler, no
    // refresh.
    nst::KnobValue refuse =
        [](double) -> std::optional<AsyncSetOperationValueType> {
        return std::nullopt;
    };
    auto apply = nst::makeApply(operation(fake.setter(), sensor), refuse);
    apply(1500.0, done());
    EXPECT_TRUE(fake.calls.empty());
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::InvalidValue});
    EXPECT_TRUE(sensor->devices.empty());
}

TEST(NstKnobValue, PowerLimitValueChecksAndRounds)
{
    // The power-limit converter: 0 to the largest uint32_t, rounded to the
    // nearest watt, as tuple{persistent, watts}.
    using PowerLimit = std::tuple<bool, uint32_t>;
    auto oneShot = nst::powerLimitValue(false);
    auto persistent = nst::powerLimitValue(true);
    EXPECT_EQ(std::get<PowerLimit>(*oneShot(1799.6)),
              std::make_tuple(false, 1800u));
    EXPECT_EQ(std::get<PowerLimit>(*persistent(1700.4)),
              std::make_tuple(true, 1700u));
    EXPECT_EQ(std::get<PowerLimit>(*oneShot(0.0)), std::make_tuple(false, 0u));
    EXPECT_FALSE(oneShot(-1.0));
    EXPECT_FALSE(oneShot(std::numeric_limits<double>::quiet_NaN()));
    EXPECT_FALSE(oneShot(5e9));
    EXPECT_FALSE(oneShot(std::numeric_limits<double>::infinity()));
}

TEST_F(NstKnobBridgeTest, LoopPostRunsTheJobOnTheDefaultLoop)
{
    // One poster for the process: both posts deliver to the same loop; a
    // job is queued, not run on the caller, and runs when the loop turns.
    auto post1 = nst::loopPost();
    auto post2 = nst::loopPost();
    int ran = 0;
    post1([&ran] { ran += 1; });
    post2([&ran] { ran += 10; });
    EXPECT_EQ(ran, 0);
    auto event = sdeventplus::Event::get_default();
    for (int i = 0; i < 20 && ran != 11; ++i)
    {
        event.run(std::chrono::milliseconds(50));
    }
    EXPECT_EQ(ran, 11);
}

} // namespace
