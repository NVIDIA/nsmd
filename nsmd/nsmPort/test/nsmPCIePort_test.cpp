/*
 * SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION &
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
 * Branch coverage tests for nsmd/nsmPort/nsmPCIePort.cpp
 *
 * Covers createNsmPCIePort factory function:
 *   - TRUE/FALSE branches for each optional property:
 *     InventoryObjPath, UUID, Health, PortType, PortProtocol,
 *     LinkState, LinkStatus
 */

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

#include <sdbusplus/exception.hpp>

using namespace ::testing;

#define private public
#define protected public

#include "nsmPCIeLinkSpeed.hpp"
#include "nsmPCIePort.hpp"

namespace nsm
{
requester::Coroutine createNsmPCIePort(SensorManager& manager,
                                       const std::string& interface,
                                       const std::string& objPath);
} // namespace nsm

using namespace nsm;

// ============================================================================
// Test fixture
// ============================================================================

struct NsmPCIePortTest :
    public testing::Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    const std::string intf = "xyz.openbmc_project.Configuration.NSM_PCIePort";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/pcie/port0";
    const std::string inventoryObjPath =
        "/xyz/openbmc_project/inventory/system/pcie/port0/port";

    const uuid_t gpuUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:0";
    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> gpu;

    NsmPCIePortTest() : SensorManagerTest(devices)
    {
        gpu = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(gpuUuid));
        EXPECT_NE(gpu, nullptr);
    }

    ~NsmPCIePortTest()
    {
        cleanupDeviceSensors(devices);
    }

    std::shared_ptr<NsmPCIeLinkSpeed<NsmPortInfoIntf>> findLinkSpeed()
    {
        std::shared_ptr<NsmPCIeLinkSpeed<NsmPortInfoIntf>> linkSpeed;
        for (auto& sensor : gpu->deviceSensors)
        {
            if (auto ls = std::dynamic_pointer_cast<
                    NsmPCIeLinkSpeed<NsmPortInfoIntf>>(sensor))
            {
                linkSpeed = ls;
            }
        }
        return linkSpeed;
    }

    // Set all required properties in the property map
    void setAllProperties(dbus::PropertyMap& pm,
                          bool withInventoryObjPath = true,
                          bool withUUID = true, bool withHealth = true,
                          bool withPortType = true,
                          bool withPortProtocol = true,
                          bool withLinkState = true, bool withLinkStatus = true)
    {
        if (withInventoryObjPath)
        {
            pm["InventoryObjPath"] = inventoryObjPath;
        }
        if (withUUID)
        {
            pm["UUID"] = gpuUuid;
        }
        if (withHealth)
        {
            pm["Health"] = std::string(
                "xyz.openbmc_project.State.Decorator.Health"
                ".HealthType.OK");
        }
        if (withPortType)
        {
            pm["PortType"] = std::string(
                "xyz.openbmc_project.Inventory.Decorator.PortInfo"
                ".PortType.BidirectionalPort");
        }
        if (withPortProtocol)
        {
            pm["PortProtocol"] = std::string(
                "xyz.openbmc_project.Inventory.Decorator.PortInfo"
                ".PortProtocol.PCIe");
        }
        if (withLinkState)
        {
            pm["LinkState"] = std::string(
                "xyz.openbmc_project.Inventory.Decorator.PortState"
                ".LinkStates.Enabled");
        }
        if (withLinkStatus)
        {
            pm["LinkStatus"] = std::string(
                "xyz.openbmc_project.Inventory.Decorator.PortState"
                ".LinkStatusType.LinkUp");
        }
    }
};

// ============================================================================
// All properties present → all 7 TRUE branches covered
// ============================================================================

TEST_F(NsmPCIePortTest, AllPropertiesPresent_CreatesSensors)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm);

    size_t deviceSensorsBefore = gpu->deviceSensors.size();
    // PCIE_PORT_LINK_SPEED_PRIORITY and PCIE_PORT_ERRORS_PRIORITY are false,
    // so addSensor sends to roundRobinSensors
    size_t roundRobinBefore = gpu->roundRobinSensors.size();

    createNsmPCIePort(mockManager, intf, objPath);

    // addDeviceSensors adds 4 sensors (associations, health, port, portState)
    // addSensor also pushes to deviceSensors: 4 more (linkSpeed + 3 errors)
    EXPECT_EQ(gpu->deviceSensors.size(), deviceSensorsBefore + 8);
    // PCIE_PORT_*_PRIORITY = false → addSensor uses RoundRobin
    EXPECT_EQ(gpu->roundRobinSensors.size(), roundRobinBefore + 4);
}

// UpstreamPortCount absent → single-port query on device index 0
TEST_F(NsmPCIePortTest, NoUpstreamPortCount_SinglePort)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm);

    createNsmPCIePort(mockManager, intf, objPath);

    auto linkSpeed = findLinkSpeed();
    ASSERT_NE(nullptr, linkSpeed);
    EXPECT_FALSE(linkSpeed->isMultiPciePortEnabled);
    EXPECT_EQ(linkSpeed->deviceIndex, 0u);
}

// UpstreamPortCount set → multi-port query (CX9 host uplink ports)
TEST_F(NsmPCIePortTest, UpstreamPortCount_MultiPortOnlyDevice_ReadsLink)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm);
    pm["UpstreamPortCount"] = uint64_t(1);

    createNsmPCIePort(mockManager, intf, objPath);

    auto linkSpeed = findLinkSpeed();
    ASSERT_NE(nullptr, linkSpeed);
    EXPECT_TRUE(linkSpeed->isMultiPciePortEnabled);
    EXPECT_EQ(linkSpeed->upstreamPortCount, 1u);

    nsm_query_scalar_group_telemetry_group_1 data{};
    data.negotiated_link_speed = NSM_PCIE_LINK_SPEED_CODE_GEN4;
    data.negotiated_link_width = 2; // x2
    data.max_link_speed = NSM_PCIE_LINK_SPEED_CODE_GEN4;
    data.max_link_width = 2;        // x2

    Response response(sizeof(nsm_msg_hdr) +
                      sizeof(nsm_query_scalar_group_telemetry_v1_resp) +
                      sizeof(data));
    auto* responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    ASSERT_EQ(encode_query_scalar_group_telemetry_v1_group1_resp(
                  0, NSM_SUCCESS, ERR_NULL, &data, responseMsg),
              NSM_SW_SUCCESS);
    reinterpret_cast<nsm_common_resp*>(responseMsg->payload)->command =
        NSM_MULTIPORT_QUERY_SCALAR_GROUP_TELEMETRY_V2;

    // The mock supplies data only for a group 1 multi-port query to port 0.
    auto isMultiPortQuery = Truly([](const Request& request) {
        if (request.size() !=
            sizeof(nsm_msg_hdr) +
                sizeof(nsm_multiport_query_scalar_group_telemetry_v2_req))
        {
            return false;
        }
        const auto* msg = reinterpret_cast<const nsm_msg*>(request.data());
        const auto* query = reinterpret_cast<
            const nsm_multiport_query_scalar_group_telemetry_v2_req*>(
            msg->payload);
        return query->hdr.command ==
                   NSM_MULTIPORT_QUERY_SCALAR_GROUP_TELEMETRY_V2 &&
               query->data.upstream_port_index == 0 &&
               query->data.type == NSM_PORT_TYPE_UPSTREAM &&
               query->data.index == 0 && query->data.group_index == GROUP_ID_1;
    });
    EXPECT_CALL(*gpu, sensorIO(_, isMultiPortQuery, _, _, _))
        .WillOnce(mockSensorIO(response));

    auto rc = linkSpeed->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_DOUBLE_EQ(linkSpeed->invoke(pdiMethod(currentSpeed)),
                     NSM_PCIE_SPEED_GBPS_GEN4);
    EXPECT_DOUBLE_EQ(linkSpeed->invoke(pdiMethod(maxSpeed)),
                     NSM_PCIE_SPEED_GBPS_GEN4);
    EXPECT_EQ(linkSpeed->invoke(pdiMethod(activeWidth)), 2u);
    EXPECT_EQ(linkSpeed->invoke(pdiMethod(width)), 2u);
}

// A count of 129 would query index 128, which cannot fit in the request.
TEST_F(NsmPCIePortTest, UpstreamPortCount_AboveProtocolLimit_Clamps)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm);
    pm["UpstreamPortCount"] = uint64_t(129);

    createNsmPCIePort(mockManager, intf, objPath);

    auto linkSpeed = findLinkSpeed();
    ASSERT_NE(nullptr, linkSpeed);
    EXPECT_TRUE(linkSpeed->isMultiPciePortEnabled);
    EXPECT_EQ(linkSpeed->upstreamPortCount, 128u);
}

// ============================================================================
// InventoryObjPath absent → FALSE branch for that if-check
// (inventoryObjPath stays ""; sdbusplus rejects empty D-Bus path → throws)
// ============================================================================

TEST_F(NsmPCIePortTest, InventoryObjPathAbsent_FalseBranch_Throws)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm, /*withInventoryObjPath=*/false);

    // FALSE branch executed (inventoryObjPath stays ""), then D-Bus object
    // creation at "" fails with an invalid-argument exception
    EXPECT_THROW_COROUTINE(createNsmPCIePort(mockManager, intf, objPath),
                           std::exception);
}

// ============================================================================
// UUID absent → FALSE branch for UUID if-check
// (uuid stays ""; parseStaticUuid("") fails → throws std::runtime_error)
// ============================================================================

TEST_F(NsmPCIePortTest, UUIDAbsent_FalseBranch_Throws)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm, /*withInventoryObjPath=*/true, /*withUUID=*/false);

    // FALSE branch executed (uuid stays ""), then
    // getNsmDeviceFromStaticUUID("") calls parseStaticUuid("") which throws
    // std::runtime_error
    EXPECT_THROW_COROUTINE(createNsmPCIePort(mockManager, intf, objPath),
                           std::runtime_error);
}

// ============================================================================
// Health absent → FALSE branch; empty string → convert throws
// ============================================================================

TEST_F(NsmPCIePortTest, HealthAbsent_FalseBranch_Throws)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm, /*withInventoryObjPath=*/true, /*withUUID=*/true,
                     /*withHealth=*/false);

    EXPECT_THROW_COROUTINE(createNsmPCIePort(mockManager, intf, objPath),
                           sdbusplus::exception::InvalidEnumString);
}

// ============================================================================
// PortType absent → FALSE branch; empty string → convert throws
// ============================================================================

TEST_F(NsmPCIePortTest, PortTypeAbsent_FalseBranch_Throws)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm, /*withInventoryObjPath=*/true, /*withUUID=*/true,
                     /*withHealth=*/true, /*withPortType=*/false);

    EXPECT_THROW_COROUTINE(createNsmPCIePort(mockManager, intf, objPath),
                           sdbusplus::exception::InvalidEnumString);
}

// ============================================================================
// PortProtocol absent → FALSE branch; empty string → convert throws
// ============================================================================

TEST_F(NsmPCIePortTest, PortProtocolAbsent_FalseBranch_Throws)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm, /*withInventoryObjPath=*/true, /*withUUID=*/true,
                     /*withHealth=*/true, /*withPortType=*/true,
                     /*withPortProtocol=*/false);

    EXPECT_THROW_COROUTINE(createNsmPCIePort(mockManager, intf, objPath),
                           sdbusplus::exception::InvalidEnumString);
}

// ============================================================================
// LinkState absent → FALSE branch; empty string → convert throws
// ============================================================================

TEST_F(NsmPCIePortTest, LinkStateAbsent_FalseBranch_Throws)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm, /*withInventoryObjPath=*/true, /*withUUID=*/true,
                     /*withHealth=*/true, /*withPortType=*/true,
                     /*withPortProtocol=*/true, /*withLinkState=*/false);

    EXPECT_THROW_COROUTINE(createNsmPCIePort(mockManager, intf, objPath),
                           sdbusplus::exception::InvalidEnumString);
}

// ============================================================================
// LinkStatus absent → FALSE branch; empty string → convert throws
// ============================================================================

TEST_F(NsmPCIePortTest, LinkStatusAbsent_FalseBranch_Throws)
{
    auto& pm = utils::MockDbusAsync::propertyMap(objPath, intf);
    setAllProperties(pm, /*withInventoryObjPath=*/true, /*withUUID=*/true,
                     /*withHealth=*/true, /*withPortType=*/true,
                     /*withPortProtocol=*/true, /*withLinkState=*/true,
                     /*withLinkStatus=*/false);

    EXPECT_THROW_COROUTINE(createNsmPCIePort(mockManager, intf, objPath),
                           sdbusplus::exception::InvalidEnumString);
}
