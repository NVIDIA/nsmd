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

#include "features/feature.hpp"
#include "features/overrides/overrideDecode.hpp"

#include <map>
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

constexpr auto entityPath =
    "/xyz/openbmc_project/inventory/system/board/HGX_GPU_0";
// The record Name is "$Name", so EM publishes it under the device name
constexpr auto recordPath =
    "/xyz/openbmc_project/inventory/system/board/HGX_GPU_0/HGX_GPU_0";
constexpr auto otherRecordPath =
    "/xyz/openbmc_project/inventory/system/board/HGX_GPU_SXM_1/HGX_GPU_SXM_1";

} // namespace

class TelemetryDiscoveryTest : public ::testing::Test
{
  protected:
    TelemetryDiscovery discovery;

    TelemetryDiscoveryTest()
    {
        EmWatcher::instance().reset();
    }

    ~TelemetryDiscoveryTest() override
    {
        EmWatcher::instance().reset();
    }

    // Caches a minimal record at path; returns it
    static CachedProperties& publish(const std::string& path = recordPath,
                                     const std::string& name = "HGX_GPU_0")
    {
        auto& record =
            EmWatcher::instance().cache[path].interfaces[telemetryInterface];
        record["Name"] = name;
        record["Kind"] = "gpu_sxm"s;
        record["InstanceNumber"] = uint64_t(0);
        return record;
    }

    static uint8_t read(DiscoveredDevice& out)
    {
        return TelemetryDiscovery::readDevice(recordPath, out);
    }

    static uint8_t read()
    {
        DiscoveredDevice out;
        return read(out);
    }
};

TEST_F(TelemetryDiscoveryTest, FullRecord_DeviceRead)
{
    auto& record = publish();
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
    EXPECT_FALSE(out.variables.contains("Name"));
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
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, OverridesNotCached_Absent)
{
    publish();
    DiscoveredDevice out;
    EXPECT_EQ(read(out), NSM_SW_SUCCESS);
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

TEST_F(TelemetryDiscoveryTest, OverrideNotAsv_Ignored)
{
    publish();
    EmWatcher::instance()
        .cache[recordPath]
        .interfaces[telemetryOverridesInterface]["Power"] = "not a{sv}"s;

    DiscoveredDevice out;
    EXPECT_EQ(read(out), NSM_SW_SUCCESS);
    EXPECT_TRUE(out.telemetry.empty());
}

TEST_F(TelemetryDiscoveryTest, MissingName_ReturnsErrorData)
{
    publish().erase("Name");
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, NameNotString_ReturnsErrorData)
{
    publish()["Name"] = uint64_t(1);
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, OldRecordName_ReturnsErrorData)
{
    // A configuration that still has "Name": "NSM_Telemetry"
    publish()["Name"] = "NSM_Telemetry"s;
    EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
}

TEST_F(TelemetryDiscoveryTest, EmptyName_ReturnsErrorData)
{
    publish()["Name"] = ""s;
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
    for (const AddedValue& value : {AddedValue(uint64_t(256)),
                                    AddedValue("12"s), AddedValue(int32_t(-1))})
    {
        record["EID"] = value;
        EXPECT_EQ(read(), NSM_SW_ERROR_DATA);
    }
}

TEST_F(TelemetryDiscoveryTest, NewDevices_AllCachedRecordsInPathOrder)
{
    publish(otherRecordPath, "HGX_GPU_SXM_1");
    publish();
    EmWatcher::instance()
        .cache[entityPath]
        .interfaces[telemetryOverridesInterface];

    auto scan = discovery.newDevices();
    EXPECT_EQ(scan.total, 2u);
    EXPECT_EQ(scan.handled, 0u);
    EXPECT_EQ(scan.failed, 0u);
    ASSERT_EQ(scan.devices.size(), 2u);
    EXPECT_EQ(scan.devices[0].name, "HGX_GPU_0");
    EXPECT_EQ(scan.devices[1].name, "HGX_GPU_SXM_1");
    EXPECT_TRUE(discovery.isHandled("HGX_GPU_0"));
    EXPECT_TRUE(discovery.isHandled("HGX_GPU_SXM_1"));
}

TEST_F(TelemetryDiscoveryTest, NewDevices_SecondScan_NothingNew)
{
    publish();
    EXPECT_EQ(discovery.newDevices().devices.size(), 1u);

    auto scan = discovery.newDevices();
    EXPECT_TRUE(scan.devices.empty());
    EXPECT_EQ(scan.total, 1u);
    EXPECT_EQ(scan.handled, 1u);
}

TEST_F(TelemetryDiscoveryTest, NewDevices_OnlyNewRecordReported)
{
    publish();
    EXPECT_EQ(discovery.newDevices().devices.size(), 1u);
    publish(otherRecordPath, "HGX_GPU_SXM_1");

    auto scan = discovery.newDevices();
    ASSERT_EQ(scan.devices.size(), 1u);
    EXPECT_EQ(scan.devices[0].name, "HGX_GPU_SXM_1");
    EXPECT_EQ(scan.handled, 1u);
}

TEST_F(TelemetryDiscoveryTest, NewDevices_SameStaticUuid_BothReported)
{
    // Same Kind type/role, InstanceNumber and EID: one endpoint, two devices
    auto& first = publish();
    first["EID"] = uint64_t(49);
    auto& second = publish(otherRecordPath, "HGX_GPU_SXM_1");
    second["EID"] = uint64_t(49);

    EXPECT_EQ(discovery.newDevices().devices.size(), 2u);
}

TEST_F(TelemetryDiscoveryTest, NewDevices_SameName_ReportedOnce)
{
    publish();
    publish(otherRecordPath, "HGX_GPU_0");

    auto scan = discovery.newDevices();
    EXPECT_EQ(scan.devices.size(), 1u);
    EXPECT_EQ(scan.handled, 1u);
}

TEST_F(TelemetryDiscoveryTest,
       NewDevices_InvalidRecord_CountedAndRetriedNextScan)
{
    publish().erase("Kind");
    auto scan = discovery.newDevices();
    EXPECT_TRUE(scan.devices.empty());
    EXPECT_EQ(scan.failed, 1u);
    EXPECT_FALSE(discovery.isHandled("HGX_GPU_0"));
}

TEST_F(TelemetryDiscoveryTest, NewDevices_OtherInterfacesIgnored)
{
    EmWatcher::instance()
        .cache[recordPath]
        .interfaces[telemetryOverridesInterface];
    auto scan = discovery.newDevices();
    EXPECT_EQ(scan.total, 0u);
    EXPECT_TRUE(scan.devices.empty());
}
