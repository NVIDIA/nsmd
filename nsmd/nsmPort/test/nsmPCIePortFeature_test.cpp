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

/*
 * Unit tests for the generic PCIe port feature creator of nsmPCIePort.cpp
 * (createPCIePortFeature) and its use in the NVLink management NIC list.
 */

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/PortState/server.hpp>
#include <xyz/openbmc_project/State/Decorator/Health/server.hpp>

#include <algorithm>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using namespace ::testing;

#define private public
#define protected public

#include "features/creators.hpp"
#include "features/devices/nvlink_mgmt_nic.hpp"
#include "features/feature.hpp"
#include "nsmPCIePort.hpp"

#undef private
#undef protected

using namespace nsm;

namespace
{

using AssocIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Association::server::Definitions>;
using HealthPortIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::State::Decorator::server::Health>;
using PortStatePortIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Inventory::Decorator::server::PortState>;

constexpr auto adapterPath =
    "/xyz/openbmc_project/inventory/system/chassis/HGX_NVLinkManagementNIC_0/"
    "NetworkAdapters/NVLinkManagementNIC_0";
constexpr auto portPath =
    "/xyz/openbmc_project/inventory/system/chassis/HGX_NVLinkManagementNIC_0/"
    "NetworkAdapters/NVLinkManagementNIC_0/Ports/PCIe_0";

} // namespace

struct PCIePortFeatureTest :
    public Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    const uuid_t nicUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:0";

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> nic;

    PCIePortFeatureTest() : SensorManagerTest(devices)
    {
        nic = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(nicUuid));
        EXPECT_NE(nic, nullptr);
    }

    ~PCIePortFeatureTest() override
    {
        cleanupDeviceSensors(devices);
    }

    features::DeviceContext makeDev(bool withDevice = true) const
    {
        features::DeviceContext dev;
        dev.name = "HGX_NVLinkManagementNIC_0";
        dev.kind = "nvlink_mgmt_nic";
        dev.platformPrefix = "HGX_";
        dev.staticUuid = nicUuid;
        if (withDevice)
        {
            dev.device = nic;
        }
        return dev;
    }

    static dbus::PropertyMap params()
    {
        return {
            {"Name", std::string("PCIe_0")},
            {"ParentObjPath", std::string(adapterPath)},
            {"Health",
             std::string(
                 "xyz.openbmc_project.State.Decorator.Health.HealthType.OK")},
            {"PortType",
             std::string("xyz.openbmc_project.Inventory.Decorator.PortInfo."
                         "PortType.UpstreamPort")},
            {"PortProtocol",
             std::string("xyz.openbmc_project.Inventory.Decorator.PortInfo."
                         "PortProtocol.PCIe")},
            {"LinkState",
             std::string("xyz.openbmc_project.Inventory.Decorator.PortState."
                         "LinkStates.Enabled")},
            {"LinkStatus",
             std::string("xyz.openbmc_project.Inventory.Decorator.PortState."
                         "LinkStatusType.LinkUp")},
            {"ParentDeviceAssociationPaths",
             std::vector<std::string>{"chassis/HGX_NVLinkManagementNIC_0/"
                                      "NetworkAdapters/"
                                      "NVLinkManagementNIC_0"}}};
    }

    // Objects of interface I added to deviceSensors from index from
    template <typename I>
    size_t countOf(size_t from) const
    {
        size_t count = 0;
        for (size_t i = from; i < nic->deviceSensors.size(); ++i)
        {
            if (std::dynamic_pointer_cast<NsmPCIePort<I>>(
                    nic->deviceSensors[i]))
            {
                ++count;
            }
        }
        return count;
    }

    size_t sensorCount() const
    {
        return nic->deviceSensors.size() + nic->roundRobinSensors.size() +
               nic->staticSensors.size();
    }
};

// All values set: the 4 static objects and the 4 polled sensors are created
// on <ParentObjPath>/Ports/<Name>, with parent_device to the adapter
TEST_F(PCIePortFeatureTest, AllValuesCreatesPort)
{
    const size_t deviceBefore = nic->deviceSensors.size();
    const size_t roundRobinBefore = nic->roundRobinSensors.size();

    auto rc = features::createPCIePortFeature(mockManager, makeDev(), params());
    EXPECT_EQ(rc.data(), NSM_SUCCESS);

    // 4 addDeviceSensors + 4 addSensor (link speed, error groups 2, 3, 4)
    EXPECT_EQ(nic->deviceSensors.size(), deviceBefore + 8);
    EXPECT_EQ(nic->roundRobinSensors.size(), roundRobinBefore + 4);

    std::shared_ptr<NsmPCIePort<AssocIntf>> associations;
    for (const auto& sensor : nic->deviceSensors)
    {
        if (auto object =
                std::dynamic_pointer_cast<NsmPCIePort<AssocIntf>>(sensor))
        {
            associations = object;
        }
    }
    ASSERT_NE(associations, nullptr);
    auto defs = associations->invoke(pdiMethod(associations));
    ASSERT_EQ(defs.size(), 1u);
    EXPECT_EQ(std::get<0>(defs[0]), "parent_device");
    EXPECT_EQ(std::get<1>(defs[0]), "all_states");
    EXPECT_EQ(std::get<2>(defs[0]), adapterPath);
    std::vector<std::string> paths;
    associations->invoke([&paths](const std::string& objPath, AssocIntf&) {
        paths.push_back(objPath);
    });
    EXPECT_EQ(paths, std::vector<std::string>{portPath});
}

// An empty or missing value leaves out only what it feeds; the rest of the
// port is still created
TEST_F(PCIePortFeatureTest, EmptyHealthLeavesOutHealthOnly)
{
    auto p = params();
    p["Health"] = std::string{};
    const size_t deviceBefore = nic->deviceSensors.size();
    auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    // associations, Item.Port, PortState + 4 polled sensors
    EXPECT_EQ(nic->deviceSensors.size(), deviceBefore + 7);
    EXPECT_EQ(countOf<HealthPortIntf>(deviceBefore), 0u);
    EXPECT_EQ(countOf<PortStatePortIntf>(deviceBefore), 1u);
}

TEST_F(PCIePortFeatureTest, MissingHealthLeavesOutHealthOnly)
{
    auto p = params();
    p.erase("Health");
    const size_t deviceBefore = nic->deviceSensors.size();
    auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(nic->deviceSensors.size(), deviceBefore + 7);
    EXPECT_EQ(countOf<HealthPortIntf>(deviceBefore), 0u);
    EXPECT_EQ(countOf<PortStatePortIntf>(deviceBefore), 1u);
}

TEST_F(PCIePortFeatureTest, EmptyLinkStateKeepsPortState)
{
    auto p = params();
    p["LinkState"] = std::string{};
    const size_t deviceBefore = nic->deviceSensors.size();
    auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(nic->deviceSensors.size(), deviceBefore + 8);
    EXPECT_EQ(countOf<PortStatePortIntf>(deviceBefore), 1u);
}

TEST_F(PCIePortFeatureTest, EmptyLinkStateAndStatusLeavesOutPortState)
{
    auto p = params();
    p["LinkState"] = std::string{};
    p["LinkStatus"] = std::string{};
    const size_t deviceBefore = nic->deviceSensors.size();
    auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(nic->deviceSensors.size(), deviceBefore + 7);
    EXPECT_EQ(countOf<PortStatePortIntf>(deviceBefore), 0u);
    EXPECT_EQ(countOf<HealthPortIntf>(deviceBefore), 1u);
}

TEST_F(PCIePortFeatureTest, EmptyPortTypeAndProtocolKeepsPolling)
{
    auto p = params();
    p["PortType"] = std::string{};
    p.erase("PortProtocol");
    const size_t deviceBefore = nic->deviceSensors.size();
    const size_t roundRobinBefore = nic->roundRobinSensors.size();
    auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(nic->deviceSensors.size(), deviceBefore + 8);
    // link speed/width and the 3 error groups are still polled
    EXPECT_EQ(nic->roundRobinSensors.size(), roundRobinBefore + 4);
}

TEST_F(PCIePortFeatureTest, AllValuesEmptyKeepsPortAndPolling)
{
    auto p = params();
    for (const auto* key :
         {"Health", "PortType", "PortProtocol", "LinkState", "LinkStatus"})
    {
        p[key] = std::string{};
    }
    const size_t deviceBefore = nic->deviceSensors.size();
    const size_t roundRobinBefore = nic->roundRobinSensors.size();
    auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    // associations, Item.Port + 4 polled sensors
    EXPECT_EQ(nic->deviceSensors.size(), deviceBefore + 6);
    EXPECT_EQ(nic->roundRobinSensors.size(), roundRobinBefore + 4);
    EXPECT_EQ(countOf<HealthPortIntf>(deviceBefore), 0u);
    EXPECT_EQ(countOf<PortStatePortIntf>(deviceBefore), 0u);
}

// An invalid enum string fails the feature and creates nothing
TEST_F(PCIePortFeatureTest, InvalidValueFailsWithoutObjects)
{
    auto p = params();
    p["LinkState"] = std::string("NotALinkState");
    const size_t before = sensorCount();
    auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
    EXPECT_EQ(rc.data(), NSM_ERROR);
    EXPECT_EQ(sensorCount(), before);
}

TEST_F(PCIePortFeatureTest, MissingNameOrParentFails)
{
    for (const auto* key : {"Name", "ParentObjPath"})
    {
        auto p = params();
        p[key] = std::string{};
        const size_t before = sensorCount();
        auto rc = features::createPCIePortFeature(mockManager, makeDev(), p);
        EXPECT_EQ(rc.data(), NSM_ERROR) << key;
        EXPECT_EQ(sensorCount(), before) << key;
    }
}

TEST_F(PCIePortFeatureTest, NoDeviceFails)
{
    auto rc = features::createPCIePortFeature(mockManager, makeDev(false),
                                              params());
    EXPECT_EQ(rc.data(), NSM_ERROR);
}

// The NVLink management NIC list has PCIe_0 on its network adapter
TEST(NVLinkMgmtNicFeatureList, PCIePortOnAdapter)
{
    auto list = features::nvlinkMgmtNicFeatures();
    auto it = std::ranges::find_if(
        list, [](const auto& f) { return f.id == "PCIePort"; });
    ASSERT_NE(it, list.end());
    EXPECT_TRUE(it->enabled);
    EXPECT_EQ(std::get<std::string>(it->params.at("Name").value), "PCIe_0");
    EXPECT_EQ(std::get<std::string>(it->params.at("ParentObjPath").value),
              "/xyz/openbmc_project/inventory/system/chassis/{device}/"
              "NetworkAdapters/{NetworkAdapterName}");
}
