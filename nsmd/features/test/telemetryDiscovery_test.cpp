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

#include "libnsm/base.h"

#include "common/event.hpp"
#include "features/feature.hpp"
#include "features/overrides/overrideDecode.hpp"
#include "test/mockDBusHandler.hpp"

#include <sdbusplus/bus.hpp>
#include <sdbusplus/bus/match.hpp>
#include <sdeventplus/source/event.hpp>

#include <coroutine>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#define private public
#include "features/discovery/telemetryDiscovery.hpp"
#undef private

using namespace nsm;
using namespace nsm::features;
using namespace std::string_literals;

namespace
{

constexpr auto probeInterface = "xyz.openbmc_project.Configuration.Probe";
constexpr auto entityPath =
    "/xyz/openbmc_project/inventory/system/board/HGX_GPU_0";
constexpr auto recordPath =
    "/xyz/openbmc_project/inventory/system/board/HGX_GPU_0/NSM_Telemetry";

} // namespace

class TelemetryDiscoveryTest : public ::testing::Test, public utils::DBusTest
{
  protected:
    common::Event event;
    std::vector<DiscoveredDevice> found;
    TelemetryDiscovery discovery{event, [this](DiscoveredDevice device) {
        found.push_back(std::move(device));
    }};

    ~TelemetryDiscoveryTest() override
    {
        EmWatcher::instance().reset();
    }

    static void publishProbe()
    {
        utils::MockDbusAsync::serviceMap() = {
            {EmWatcher::entityManagerService,
             dbus::Interfaces{telemetryInterface}}};
        utils::MockDbusAsync::propertyMap(entityPath, probeInterface)["Name"] =
            "HGX_GPU_0"s;
    }

    // Publishes the entity Name and caches a minimal record (no onAdded
    // callback); returns the cached record
    static CachedProperties& publish()
    {
        publishProbe();
        auto& record = EmWatcher::instance()
                           .cache[recordPath]
                           .interfaces[telemetryInterface];
        record["Kind"] = "gpu_sxm"s;
        record["InstanceNumber"] = uint64_t(0);
        return record;
    }

    static void listOverrides()
    {
        utils::MockDbusAsync::serviceMap() = {
            {EmWatcher::entityManagerService,
             dbus::Interfaces{telemetryInterface,
                              telemetryOverridesInterface}}};
    }

    static dbus::PropertyMap& probe()
    {
        return utils::MockDbusAsync::dbus()[sdbusplus::object_path(entityPath)]
                                           [probeInterface];
    }

    uint8_t read(DiscoveredDevice& out)
    {
        auto co = discovery.readDevice(recordPath, out);
        EXPECT_TRUE(co.done());
        EXPECT_FALSE(co.exception());
        return co.data();
    }

    uint8_t read()
    {
        DiscoveredDevice out;
        return read(out);
    }
};

TEST_F(TelemetryDiscoveryTest, FullRecord_DeviceRead)
{
    auto& record = publish();
    record["Name"] = "NSM_Telemetry"s;
    record["Type"] = "NSM_Telemetry"s;
    record["InstanceNumber"] = uint64_t(3);
    record["EID"] = uint64_t(12);
    record["ParentChassis"] = "HGX_Baseboard_0"s;
    record["PlatformPrefix"] = "HGX_"s;
    record["GpuIndex"] = uint64_t(5);
    record["device"] = "ignored"s;

    DiscoveredDevice out;
    EXPECT_EQ(read(out), NSM_SW_SUCCESS);
    EXPECT_EQ(out.telemetryPath, recordPath);
    EXPECT_EQ(out.name, "HGX_GPU_0");
    EXPECT_EQ(out.kind, "gpu_sxm");
    EXPECT_EQ(out.instance, 3);
    ASSERT_TRUE(out.eid);
    EXPECT_EQ(*out.eid, 12);
    EXPECT_EQ(out.parentChassis, "HGX_Baseboard_0");
    EXPECT_EQ(out.platformPrefix, "HGX_");
    EXPECT_TRUE(out.variables.contains("GpuIndex"));
    EXPECT_FALSE(out.variables.contains("device"));
    EXPECT_FALSE(out.variables.contains("Kind"));
    EXPECT_FALSE(out.variables.contains("EID"));
    EXPECT_FALSE(out.variables.contains("ParentChassis"));
    EXPECT_TRUE(out.telemetry.empty());
}

TEST_F(TelemetryDiscoveryTest, MinimalRecord_NoOptionalFields)
{
    publish();

    DiscoveredDevice out;
    EXPECT_EQ(read(out), NSM_SW_SUCCESS);
    EXPECT_FALSE(out.eid);
    EXPECT_TRUE(out.parentChassis.empty());
    EXPECT_TRUE(out.platformPrefix.empty());
    EXPECT_TRUE(out.variables.empty());
}

TEST_F(TelemetryDiscoveryTest, NotCached_ReturnsErrorData)
{
    publishProbe();
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, OverridesNotRead_ReturnsErrorData)
{
    publish();
    listOverrides();
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
    EXPECT_FALSE(
        EmWatcher::instance().find(recordPath, telemetryOverridesInterface));
}

TEST_F(TelemetryDiscoveryTest, OverridesNotCached_ReadAndCached)
{
    publish();
    listOverrides();
    utils::MockDbusAsync::propertyMap(recordPath,
                                      telemetryOverridesInterface)["Power"] =
        "not a{sv}"s;

    DiscoveredDevice out;
    EXPECT_EQ(read(out), NSM_SW_SUCCESS);
    EXPECT_TRUE(
        EmWatcher::instance().find(recordPath, telemetryOverridesInterface));
    EXPECT_TRUE(out.telemetry.empty());
}

TEST_F(TelemetryDiscoveryTest, OverridesCached_Decoded)
{
    publish();
    EmWatcher::instance()
        .cache[recordPath]
        .interfaces[telemetryOverridesInterface]["Power"] =
        FeatureOverrides{{"MaxValue", 5.0}};

    DiscoveredDevice out;
    EXPECT_EQ(read(out), NSM_SW_SUCCESS);
    ASSERT_EQ(out.telemetry.size(), 1u);
    EXPECT_EQ(out.telemetry[0].feature, "Power");
    EXPECT_EQ(out.telemetry[0].action, Override::Action::Set);
}

TEST_F(TelemetryDiscoveryTest, MissingName_ReturnsErrorData)
{
    publish();
    probe().erase("Name");
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, NameNotString_ReturnsErrorData)
{
    publish();
    probe()["Name"] = uint64_t(1);
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, MissingKind_ReturnsErrorData)
{
    publish().erase("Kind");
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, KindNotString_ReturnsErrorData)
{
    publish()["Kind"] = uint64_t(1);
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, MissingInstance_ReturnsErrorData)
{
    publish().erase("InstanceNumber");
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, InstanceNotInteger_ReturnsErrorData)
{
    auto& record = publish();
    for (const AddedValue& value :
         {AddedValue("0"s), AddedValue(true), AddedValue(1.0)})
    {
        record["InstanceNumber"] = value;
        EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
    }
}

TEST_F(TelemetryDiscoveryTest, InstanceNegative_ReturnsErrorData)
{
    auto& record = publish();
    for (const AddedValue& value :
         {AddedValue(int16_t(-1)), AddedValue(int32_t(-1)),
          AddedValue(int64_t(-1))})
    {
        record["InstanceNumber"] = value;
        EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
    }
}

TEST_F(TelemetryDiscoveryTest, InstanceOutOfRange_ReturnsErrorData)
{
    publish()["InstanceNumber"] = uint64_t(256);
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, InstanceAnyIntegerType_Accepted)
{
    auto& record = publish();
    for (const AddedValue& value :
         {AddedValue(uint8_t(7)), AddedValue(int16_t(7)),
          AddedValue(uint16_t(7)), AddedValue(int32_t(7)),
          AddedValue(uint32_t(7)), AddedValue(int64_t(7)),
          AddedValue(uint64_t(7))})
    {
        record["InstanceNumber"] = value;
        DiscoveredDevice out;
        EXPECT_EQ(read(out), NSM_SW_SUCCESS);
        EXPECT_EQ(out.instance, 7);
    }
}

TEST_F(TelemetryDiscoveryTest, InvalidEid_ReturnsErrorData)
{
    auto& record = publish();
    for (const AddedValue& value :
         {AddedValue(uint64_t(256)), AddedValue("12"s),
          AddedValue(int32_t(-1))})
    {
        record["EID"] = value;
        EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
    }
}

TEST_F(TelemetryDiscoveryTest, Enqueue_DeviceReported)
{
    publish();
    discovery.enqueue(recordPath);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].name, "HGX_GPU_0");
    EXPECT_TRUE(discovery.seen.contains(recordPath));
    EXPECT_TRUE(discovery.pending.empty());
}

TEST_F(TelemetryDiscoveryTest, EnqueueTwice_ReportedOnce)
{
    publish();
    discovery.enqueue(recordPath);
    discovery.enqueue(recordPath);
    EXPECT_EQ(found.size(), 1u);
}

TEST_F(TelemetryDiscoveryTest, Forget_ReportedAgain)
{
    publish();
    discovery.enqueue(recordPath);
    discovery.forget(recordPath);
    EXPECT_FALSE(discovery.seen.contains(recordPath));
    discovery.enqueue(recordPath);
    EXPECT_EQ(found.size(), 2u);
}

TEST_F(TelemetryDiscoveryTest, ReadFails_NotReportedAndForgotten)
{
    discovery.enqueue(recordPath);
    EXPECT_TRUE(found.empty());
    EXPECT_FALSE(discovery.seen.contains(recordPath));
}

TEST_F(TelemetryDiscoveryTest, NoCallback_DeviceStillHandled)
{
    TelemetryDiscovery silent(event, {});
    publish();
    silent.enqueue(recordPath);
    EXPECT_TRUE(silent.seen.contains(recordPath));
    EXPECT_TRUE(silent.pending.empty());
}

TEST_F(TelemetryDiscoveryTest, RecordCached_DeviceReported)
{
    publishProbe();
    EXPECT_TRUE(EmWatcher::instance().insert(
        recordPath, telemetryInterface,
        CachedProperties{{"Kind", "gpu_sxm"s},
                         {"InstanceNumber", uint64_t(0)}}));
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].name, "HGX_GPU_0");
}

TEST_F(TelemetryDiscoveryTest, OtherInterfaceCached_NotReported)
{
    publishProbe();
    EmWatcher::instance().insert(recordPath, telemetryOverridesInterface, {});
    EXPECT_TRUE(found.empty());
    EXPECT_FALSE(discovery.seen.contains(recordPath));
}

TEST_F(TelemetryDiscoveryTest, Scan_CachedRecordsReported)
{
    publish();
    EmWatcher::instance().cache[entityPath].interfaces[probeInterface];
    discovery.scan();
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].telemetryPath, recordPath);
}

TEST_F(TelemetryDiscoveryTest, DestroyedDiscovery_NotCalled)
{
    publishProbe();
    std::vector<DiscoveredDevice> other;
    {
        TelemetryDiscovery gone(event, [&other](DiscoveredDevice device) {
            other.push_back(std::move(device));
        });
    }
    EmWatcher::instance().insert(recordPath, telemetryInterface,
                                 CachedProperties{{"Kind", "gpu_sxm"s},
                                                  {"InstanceNumber",
                                                   uint64_t(0)}});
    EXPECT_TRUE(other.empty());
    EXPECT_EQ(found.size(), 1u);
}
