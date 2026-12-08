/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "common/event.hpp"
#include "features/feature.hpp"
#include "features/featureDriver.hpp"
#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

#include <sdbusplus/bus.hpp>
#include <sdbusplus/bus/match.hpp>
#include <sdeventplus/source/event.hpp>

#include <chrono>
#include <coroutine>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#define private public
#include "features/deviceCoordinator.hpp"
#include "features/discovery/telemetryDiscovery.hpp"
#include "features/policy/policyStore.hpp"
#undef private

using namespace nsm;
using namespace nsm::features;

namespace
{

struct ThrowingMockSensorManager : public MockSensorManager
{
    ThrowingMockSensorManager(NsmDeviceTable& d) : MockSensorManager(d) {}
    std::shared_ptr<NsmDevice>
        getNsmDeviceFromStaticUUID(uuid_t /*uuid*/) override
    {
        throw std::runtime_error("binding failed");
    }
};

} // namespace

class DeviceCoordinatorTest :
    public ::testing::Test,
    public utils::DBusTest,
    public SensorManagerTest
{
  protected:
    NsmDeviceTable devices;
    common::Event event;

    DeviceCoordinatorTest() : SensorManagerTest(devices)
    {
        EmWatcher::instance().isFilled = true;
    }

    ~DeviceCoordinatorTest()
    {
        EmWatcher::instance().reset();
        cleanupDeviceSensors(devices);
    }

    static DiscoveredDevice makeDevice(std::string kind)
    {
        DiscoveredDevice device;
        device.telemetryPath =
            "/xyz/openbmc_project/inventory/system/board/Test/NSM_Telemetry";
        device.name = "ProcessorModule_SMA_0";
        device.kind = std::move(kind);
        device.instance = 0;
        return device;
    }

    void drive(const requester::Coroutine& co)
    {
        for (int i = 0; i < 1000 && !co.done(); ++i)
        {
            event.run(std::chrono::microseconds(10000));
        }
        ASSERT_TRUE(co.done());
    }

    // Runs the event loop until the queue task finishes
    void driveQueue(DeviceCoordinator& coordinator)
    {
        for (int i = 0; i < 1000 && coordinator.taskHandle &&
                        !coordinator.taskHandle.done();
             ++i)
        {
            event.run(std::chrono::microseconds(10000));
        }
        ASSERT_TRUE(!coordinator.taskHandle || coordinator.taskHandle.done());
        // A finished task stays suspended at final_suspend; nothing else
        // frees its frame
        if (coordinator.taskHandle)
        {
            coordinator.taskHandle.destroy();
            coordinator.taskHandle = nullptr;
        }
    }
};

TEST_F(DeviceCoordinatorTest, UnknownKind_ReturnsErrorData)
{
    DeviceCoordinator coordinator(mockManager, utils::DBusHandler::getBus(),
                                  event, {});
    YieldBudget budget(event);

    auto co = coordinator.resolveAndCreate(makeDevice("no_such_kind"), budget);
    drive(co);
    EXPECT_FALSE(co.exception());
    EXPECT_EQ(co.data(), NSM_SW_ERROR_DATA);
}

TEST_F(DeviceCoordinatorTest, BindingThrows_ReturnsError)
{
    ThrowingMockSensorManager throwingManager(devices);
    DeviceCoordinator coordinator(throwingManager, utils::DBusHandler::getBus(),
                                  event, {});
    YieldBudget budget(event);

    auto co = coordinator.resolveAndCreate(makeDevice("bmc_hpm_sma"), budget);
    drive(co);
    EXPECT_FALSE(co.exception());
    EXPECT_EQ(co.data(), NSM_SW_ERROR);
}

TEST_F(DeviceCoordinatorTest, NoDeviceWithEid_ReturnsError)
{
    NullReturnMockSensorManager nullManager(devices);
    DeviceCoordinator coordinator(nullManager, utils::DBusHandler::getBus(),
                                  event, {});
    YieldBudget budget(event);

    auto device = makeDevice("bmc_hpm_sma");
    device.eid = 30;
    auto co = coordinator.resolveAndCreate(std::move(device), budget);
    drive(co);
    EXPECT_FALSE(co.exception());
    EXPECT_EQ(co.data(), NSM_SW_ERROR);
}

TEST_F(DeviceCoordinatorTest, KnownKind_CreatesDeviceFeatures)
{
    DeviceCoordinator coordinator(mockManager, utils::DBusHandler::getBus(),
                                  event, {});
    YieldBudget budget(event);

    // LeakDetectorChassis is left unset, so the only feature is skipped
    auto co = coordinator.resolveAndCreate(makeDevice("bmc_hpm_sma"), budget);
    drive(co);
    EXPECT_FALSE(co.exception());
    EXPECT_EQ(co.data(), NSM_SW_SUCCESS);
}

TEST_F(DeviceCoordinatorTest, PolicyNotReady_DeviceQueued)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, utils::DBusHandler::getBus(),
                                  event, [&created]() { ++created; });
    // Already armed: no TopologyReadiness lookup
    coordinator.policy.armed = true;

    coordinator.discovery.onDevice(makeDevice("bmc_hpm_sma"));
    EXPECT_EQ(coordinator.pending.size(), 1u);
    EXPECT_FALSE(coordinator.taskHandle);
    EXPECT_EQ(created, 0);
}

TEST_F(DeviceCoordinatorTest, PolicyReadyLater_QueuedDeviceCreated)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, utils::DBusHandler::getBus(),
                                  event, [&created]() { ++created; });
    coordinator.policy.armed = true;

    coordinator.onDevice(makeDevice("bmc_hpm_sma"));
    ASSERT_EQ(coordinator.pending.size(), 1u);

    coordinator.policy.isReady = true;
    coordinator.policy.onReady();
    driveQueue(coordinator);
    EXPECT_TRUE(coordinator.pending.empty());
    EXPECT_EQ(created, 1);
}

TEST_F(DeviceCoordinatorTest, PolicyReady_DevicesProcessedInOrder)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, utils::DBusHandler::getBus(),
                                  event, [&created]() { ++created; });
    coordinator.policy.armed = true;
    coordinator.policy.isReady = true;

    auto unknown = makeDevice("no_such_kind");
    coordinator.discovery.seen.insert(unknown.telemetryPath);
    coordinator.onDevice(std::move(unknown));
    coordinator.onDevice(makeDevice("bmc_hpm_sma"));
    driveQueue(coordinator);

    EXPECT_TRUE(coordinator.pending.empty());
    // The unknown kind is not created and is forgotten for a retry
    EXPECT_EQ(created, 1);
    EXPECT_TRUE(coordinator.discovery.seen.empty());
}

TEST_F(DeviceCoordinatorTest, NoCreatedCallback_DeviceProcessed)
{
    DeviceCoordinator coordinator(mockManager, utils::DBusHandler::getBus(),
                                  event, {});
    coordinator.policy.armed = true;
    coordinator.policy.isReady = true;

    coordinator.onDevice(makeDevice("bmc_hpm_sma"));
    driveQueue(coordinator);
    EXPECT_TRUE(coordinator.pending.empty());
}
