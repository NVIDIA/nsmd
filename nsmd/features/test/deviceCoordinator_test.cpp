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

#include <chrono>
#include <coroutine>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#define private public
#include "features/deviceCoordinator.hpp"
#include "features/discovery/emWatcher.hpp"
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

constexpr auto platformPath =
    "/xyz/openbmc_project/inventory/system/platform/P";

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
        EmWatcher::instance().reset();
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
            "/xyz/openbmc_project/inventory/system/board/Test/Test";
        device.name = "ProcessorModule_SMA_0";
        device.kind = std::move(kind);
        device.instance = 0;
        return device;
    }

    /** @brief Cache an NSM_Telemetry record named name */
    static void publish(const std::string& name,
                        const std::string& kind = "bmc_hpm_sma",
                        uint64_t instance = 0)
    {
        auto& record =
            EmWatcher::instance()
                .cache["/xyz/openbmc_project/inventory/system/board/" + name +
                       "/" + name]
                .interfaces[telemetryInterface];
        record["Name"] = name;
        record["Kind"] = kind;
        record["InstanceNumber"] = instance;
    }

    void drive(const requester::Coroutine& co)
    {
        for (int i = 0; i < 1000 && !co.done(); ++i)
        {
            event.run(std::chrono::microseconds(10000));
        }
        ASSERT_TRUE(co.done());
    }

    // Runs the event loop until the round runner finishes
    void driveRounds(DeviceCoordinator& coordinator)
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
    DeviceCoordinator coordinator(mockManager, event, {});
    YieldBudget budget(event);

    auto co = coordinator.resolveAndCreate(makeDevice("no_such_kind"), budget);
    drive(co);
    EXPECT_FALSE(co.exception());
    EXPECT_EQ(co.data(), NSM_SW_ERROR_DATA);
}

TEST_F(DeviceCoordinatorTest, BindingThrows_ReturnsError)
{
    ThrowingMockSensorManager throwingManager(devices);
    DeviceCoordinator coordinator(throwingManager, event, {});
    YieldBudget budget(event);

    auto co = coordinator.resolveAndCreate(makeDevice("bmc_hpm_sma"), budget);
    drive(co);
    EXPECT_FALSE(co.exception());
    EXPECT_EQ(co.data(), NSM_SW_ERROR);
}

TEST_F(DeviceCoordinatorTest, NoDeviceWithEid_ReturnsError)
{
    NullReturnMockSensorManager nullManager(devices);
    DeviceCoordinator coordinator(nullManager, event, {});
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
    DeviceCoordinator coordinator(mockManager, event, {});
    YieldBudget budget(event);

    // LeakDetectorChassis is left unset, so the only feature is skipped
    auto co = coordinator.resolveAndCreate(makeDevice("bmc_hpm_sma"), budget);
    drive(co);
    EXPECT_FALSE(co.exception());
    EXPECT_EQ(co.data(), NSM_SW_SUCCESS);
}

TEST_F(DeviceCoordinatorTest, NoReadiness_NothingCreated)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    publish("SMA_0");
    EXPECT_FALSE(coordinator.taskHandle);
    EXPECT_EQ(created, 0);
    EXPECT_EQ(coordinator.round, 0u);
}

TEST_F(DeviceCoordinatorTest, Round_CreatesAllCachedDevices)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    publish("SMA_0", "bmc_hpm_sma", 0);
    publish("SMA_1", "bmc_hpm_sma", 1);

    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    EXPECT_EQ(created, 2);
    EXPECT_EQ(coordinator.round, 1u);
}

TEST_F(DeviceCoordinatorTest, SecondReadiness_NothingNew_NothingCreated)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    publish("SMA_0");
    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    // EM restart: everything published again, then the marker
    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    EXPECT_EQ(created, 1);
    EXPECT_EQ(coordinator.round, 2u);
}

TEST_F(DeviceCoordinatorTest, SecondReadiness_OnlyNewDeviceCreated)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    publish("SMA_0", "bmc_hpm_sma", 0);
    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    publish("SMA_1", "bmc_hpm_sma", 1);
    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    EXPECT_EQ(created, 2);
    EXPECT_TRUE(coordinator.discovery.isHandled("SMA_1"));
}

// Needs real suspension: in coverage builds co_await is a no-op, so round 1
// finishes inside the first onReadiness() and no event arrives during it.
#ifndef COVERAGE_DISABLE_COROUTINES
TEST_F(DeviceCoordinatorTest, ReadinessDuringRound_OneMoreRound)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    publish("SMA_0");

    // The first event starts round 1, which suspends at its first yield;
    // the others arrive while it runs and make one more round
    coordinator.onReadiness(platformPath);
    ASSERT_TRUE(coordinator.taskHandle);
    ASSERT_FALSE(coordinator.taskHandle.done());
    coordinator.onReadiness(platformPath);
    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    EXPECT_EQ(coordinator.round, 2u);
    EXPECT_EQ(created, 1);
    EXPECT_FALSE(coordinator.runAgain);
}
#endif // COVERAGE_DISABLE_COROUTINES

TEST_F(DeviceCoordinatorTest, SameStaticUuid_BothDevicesCreated)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    // Same Kind, InstanceNumber and no EID: one static UUID, two devices
    publish("SMA_A", "bmc_hpm_sma", 0);
    publish("SMA_B", "bmc_hpm_sma", 0);

    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    EXPECT_EQ(created, 2);
}

TEST_F(DeviceCoordinatorTest, UnknownKind_NotCreatedNotRetried)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    publish("X_0", "no_such_kind");
    publish("SMA_0");

    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);
    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    EXPECT_EQ(created, 1);
    EXPECT_TRUE(coordinator.discovery.isHandled("X_0"));
}

TEST_F(DeviceCoordinatorTest, Round_LoadsPolicyFromCache)
{
    DeviceCoordinator coordinator(mockManager, event, {});
    auto& policy =
        EmWatcher::instance()
            .cache["/xyz/openbmc_project/inventory/system/platform/P/Policy"]
            .interfaces;
    policy[policyInterface]["Kind"] = std::string("bmc_hpm_sma");

    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);

    EXPECT_TRUE(coordinator.policy.byKind.contains("bmc_hpm_sma"));
}

TEST_F(DeviceCoordinatorTest, ReadinessFromWatcher_StartsRound)
{
    int created = 0;
    DeviceCoordinator coordinator(mockManager, event,
                                  [&created]() { ++created; });
    publish("SMA_0");
    auto& watcher = EmWatcher::instance();
    auto snapshot = watcher.takeSnapshot();
    ASSERT_TRUE(snapshot.done());

    AddedInterfaces marker;
    marker[topologyReadinessInterface];
    watcher.added(platformPath, marker);
    driveRounds(coordinator);

    EXPECT_EQ(created, 1);
}

TEST_F(DeviceCoordinatorTest, NoCreatedCallback_DeviceProcessed)
{
    DeviceCoordinator coordinator(mockManager, event, {});
    publish("SMA_0");
    coordinator.onReadiness(platformPath);
    driveRounds(coordinator);
    EXPECT_TRUE(coordinator.discovery.isHandled("SMA_0"));
}
