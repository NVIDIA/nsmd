/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

/**
 * The knob bridge (producer contract v3): the glue between the NST
 * module's KnobApply shape and nsmd's asynchronous power-limit setters.
 * Pinned here: the status mapping, the value check and rounding, the
 * setter call with the right persistency, the outcome reported once
 * through done() (success, device unreachable, timeout, a throwing setter),
 * and the loop-post hook that runs a job on nsmd's default sd_event loop.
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
#include <limits>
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

    nst::KnobSetter setter()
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

struct NstKnobBridgeTest : testing::Test, utils::DBusTest
{
    std::shared_ptr<MockNsmDevice> gpu = std::make_shared<MockNsmDevice>(
        NSM_DEV_ID_GPU, 0, "NSM_DEVICE_INSTANCE_NUMBER", "0", 0);
    FakeSetter fake;
    std::vector<KnobStatus> reported;

    tal::nst::KnobDone done()
    {
        return [this](KnobStatus status) { reported.push_back(status); };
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
    auto apply = nst::makeApply(fake.setter(), gpu, true);
    apply(1799.6, done());
    ASSERT_EQ(fake.calls.size(), 1u);
    EXPECT_EQ(fake.calls[0], std::make_tuple(true, 1800u));
    ASSERT_EQ(reported.size(), 1u);
    EXPECT_EQ(reported[0], KnobStatus::Ok);
}

TEST_F(NstKnobBridgeTest, OneShotKnobWritesNotPersistent)
{
    auto apply = nst::makeApply(fake.setter(), gpu, false);
    apply(1700.4, done());
    ASSERT_EQ(fake.calls.size(), 1u);
    EXPECT_EQ(fake.calls[0], std::make_tuple(false, 1700u));
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Ok});
}

TEST_F(NstKnobBridgeTest, BoundaryValuesAreWritten)
{
    auto apply = nst::makeApply(fake.setter(), gpu, true);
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
    auto apply = nst::makeApply(fake.setter(), gpu, true);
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
    auto apply = nst::makeApply(fake.setter(), gpu, true);
    apply(1800.0, done());
    fake.failure = AsyncOperationStatusType::Unavailable;
    apply(1800.0, done());
    EXPECT_EQ(fake.calls.size(), 2u);
    EXPECT_EQ(reported, (std::vector<KnobStatus>{KnobStatus::Failed,
                                                 KnobStatus::Failed}));
}

TEST_F(NstKnobBridgeTest, TimeoutAndRejectionsKeepTheirMeaning)
{
    auto apply = nst::makeApply(fake.setter(), gpu, false);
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
    nst::KnobSetter throwing =
        [](const AsyncSetOperationValueType&, AsyncOperationStatusType*,
           std::shared_ptr<NsmDevice>) -> requester::Coroutine {
        throw std::runtime_error("setter failed");
    };
    auto apply = nst::makeApply(throwing, gpu, true);
    EXPECT_NO_THROW(apply(1800.0, done()));
    EXPECT_EQ(reported, std::vector<KnobStatus>{KnobStatus::Failed});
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
