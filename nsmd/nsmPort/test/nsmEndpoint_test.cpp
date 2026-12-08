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

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"
using namespace ::testing;

#include "features/feature.hpp"
#include "nsmEndpoint.hpp"
#include "nsmPortFeatures.hpp"

#include <sdbusplus/bus.hpp>

#include <gtest/gtest.h>

using namespace nsm;

auto bus = sdbusplus::bus::new_default();

TEST(NsmEndpoint, Constructor)
{
    std::string name = "Endpoint0";
    std::string type = "NSM_Endpoint";
    std::string fabricObjPath = "/xyz/openbmc_project/inventory/system/fabric";

    std::vector<utils::Association> associations;
    associations.push_back({"parent_fabric", "endpoint", fabricObjPath});

    NsmEndpoint endpoint(bus, name, type, associations, fabricObjPath);

    EXPECT_EQ(endpoint.getName(), name);
    EXPECT_EQ(endpoint.getType(), type);
    // Interfaces are created successfully (private fields, tested via no-crash)
}

TEST(NsmEndpoint, ConstructorWithMultipleAssociations)
{
    std::string name = "Endpoint1";
    std::string type = "NSM_Endpoint";
    std::string fabricObjPath = "/xyz/openbmc_project/inventory/system/fabric";

    std::vector<utils::Association> associations;
    associations.push_back({"parent_fabric", "endpoint", fabricObjPath});
    associations.push_back({"connected_port", "endpoint",
                            "/xyz/openbmc_project/inventory/system/port0"});

    NsmEndpoint endpoint(bus, name, type, associations, fabricObjPath);

    EXPECT_EQ(endpoint.getName(), name);
    EXPECT_EQ(endpoint.getType(), type);
}

TEST(NsmEndpoint, ConstructorWithEmptyAssociations)
{
    std::string name = "Endpoint2";
    std::string type = "NSM_Endpoint";
    std::string fabricObjPath = "/xyz/openbmc_project/inventory/system/fabric2";

    std::vector<utils::Association> associations; // Empty

    NsmEndpoint endpoint(bus, name, type, associations, fabricObjPath);

    EXPECT_EQ(endpoint.getName(), name);
    // Endpoint interface created successfully (tested via no-crash)
}

namespace nsm
{
requester::Coroutine createNsmEndpoints(SensorManager& manager,
                                        const std::string& interface,
                                        const std::string& objPath);

}; // namespace nsm

struct NsmEndpointFactoryTest :
    public Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    const uuid_t gpuUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:4";
    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> gpu;

    NsmEndpointFactoryTest() : SensorManagerTest(devices)
    {
        gpu = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(gpuUuid));
        EXPECT_NE(gpu, nullptr);
    }

    ~NsmEndpointFactoryTest()
    {
        cleanupDeviceSensors(devices);
    }
};

TEST_F(NsmEndpointFactoryTest, CreateNsmEndpointsSuccess)
{
    const std::string interface =
        "xyz.openbmc_project.Configuration.NSM_FabricsEndpoint";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/endpoint0";
    const std::string name = "Endpoint0";
    const std::string fabricsObjPath =
        "/xyz/openbmc_project/inventory/system/fabric";

    auto& propertyMap = utils::MockDbusAsync::propertyMap(objPath, interface);
    propertyMap["Name"] = name;
    propertyMap["FabricsObjPath"] = fabricsObjPath;
    propertyMap["UUID"] = gpuUuid;

    // No associations - don't set up any .Associations interfaces
    createNsmEndpoints(mockManager, interface, objPath);

    EXPECT_EQ(2, gpu->deviceSensors.size());
    // Skip first sensor (new sensor added automatically)
    auto endpoint =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[1]);
    EXPECT_NE(nullptr, endpoint);
    EXPECT_EQ(name, endpoint->getName());
}

TEST_F(NsmEndpointFactoryTest, CreateNsmEndpointsWithAssociations)
{
    const std::string interface =
        "xyz.openbmc_project.Configuration.NSM_FabricsEndpoint";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/endpoint1";
    const std::string name = "Endpoint1";
    const std::string fabricsObjPath =
        "/xyz/openbmc_project/inventory/system/fabric";

    auto& propertyMap = utils::MockDbusAsync::propertyMap(objPath, interface);
    propertyMap["Name"] = name;
    propertyMap["FabricsObjPath"] = fabricsObjPath;
    propertyMap["UUID"] = gpuUuid;

    dbus::PropertyMap association = {{"Forward", "parent_fabric"},
                                     {"Backward", "endpoint"},
                                     {"AbsolutePath", fabricsObjPath}};
    auto& propertyMapAssociation0 = utils::MockDbusAsync::propertyMap(
        objPath, interface + ".Associations0");
    propertyMapAssociation0 = association;

    createNsmEndpoints(mockManager, interface, objPath);

    EXPECT_EQ(2, gpu->deviceSensors.size());
    // Skip first sensor (new sensor added automatically)
    auto endpoint =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[1]);
    EXPECT_NE(nullptr, endpoint);
    EXPECT_EQ(name, endpoint->getName());
}

TEST_F(NsmEndpointFactoryTest, CreateNsmEndpointsInvalidUUID)
{
    const std::string interface =
        "xyz.openbmc_project.Configuration.NSM_FabricsEndpoint";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/endpoint_invalid";
    const std::string name = "EndpointInvalid";
    const std::string fabricsObjPath =
        "/xyz/openbmc_project/inventory/system/fabric";
    const uuid_t invalidUuid = "INVALID:UUID:DOES:NOT:EXIST";

    auto& propertyMap = utils::MockDbusAsync::propertyMap(objPath, interface);
    propertyMap["Name"] = name;
    propertyMap["FabricsObjPath"] = fabricsObjPath;
    propertyMap["UUID"] = invalidUuid;

    // No associations - don't set up any .Associations interfaces
    EXPECT_THROW_COROUTINE(createNsmEndpoints(mockManager, interface, objPath),
                           std::runtime_error);

    // Should have only the automatic first sensor, not the endpoint
    EXPECT_EQ(1, gpu->deviceSensors.size());
    // Verify the sensor is NOT an NsmEndpoint
    auto endpoint =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[0]);
    EXPECT_EQ(nullptr, endpoint);
}

// =============================================================================
// FALSE-branch coverage: count() checks in createNsmEndpoints
// =============================================================================

// FabricsObjPath absent → fabricsObjPath="" → inventoryObjPath="/Endpoints/X"
// (valid D-Bus path starting with "/") → sensor IS created
TEST_F(NsmEndpointFactoryTest,
       CreateEndpoints_MissingFabricsObjPath_SensorCreated)
{
    const std::string interface =
        "xyz.openbmc_project.Configuration.NSM_FabricsEndpoint";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/endpoint_no_fabrics";
    const std::string name = "Endpoint_NoFabrics";

    auto& propertyMap = utils::MockDbusAsync::propertyMap(objPath, interface);
    propertyMap["Name"] = name;
    propertyMap["UUID"] = gpuUuid;
    // "FabricsObjPath" intentionally omitted → fabricsObjPath="" → FALSE branch

    const size_t before = gpu->deviceSensors.size();
    createNsmEndpoints(mockManager, interface, objPath);
    // inventoryObjPath = "/Endpoints/Endpoint_NoFabrics" → valid path
    EXPECT_GT(gpu->deviceSensors.size(), before);
}

// Name absent → name="" → inventoryObjPath = fabricsObjPath + "/Endpoints/"
// (trailing slash) → sdbusplus throws SdBusError (InvalidArgs) →
// propagates out of coroutine (no try/catch in factory)
TEST_F(NsmEndpointFactoryTest, CreateEndpoints_MissingName_Throws)
{
    const std::string interface =
        "xyz.openbmc_project.Configuration.NSM_FabricsEndpoint";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/endpoint_no_name";
    const std::string fabricsObjPath =
        "/xyz/openbmc_project/inventory/system/fabric_no_name";

    auto& propertyMap = utils::MockDbusAsync::propertyMap(objPath, interface);
    propertyMap["FabricsObjPath"] = fabricsObjPath;
    propertyMap["UUID"] = gpuUuid;
    // "Name" intentionally omitted → FALSE branch for count("Name") → name=""
    // → NsmEndpoint registers D-Bus at path ending with "/" → SdBusError

    EXPECT_THROW_COROUTINE(createNsmEndpoints(mockManager, interface, objPath),
                           std::exception);
}

TEST_F(NsmEndpointFactoryTest, CreateNsmEndpointsMultipleAssociations)
{
    const std::string interface =
        "xyz.openbmc_project.Configuration.NSM_FabricsEndpoint";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/endpoint_multi";
    const std::string name = "EndpointMulti";
    const std::string fabricsObjPath =
        "/xyz/openbmc_project/inventory/system/fabric";

    auto& propertyMap = utils::MockDbusAsync::propertyMap(objPath, interface);
    propertyMap["Name"] = name;
    propertyMap["FabricsObjPath"] = fabricsObjPath;
    propertyMap["UUID"] = gpuUuid;

    dbus::PropertyMap association0 = {{"Forward", "parent_fabric"},
                                      {"Backward", "endpoint"},
                                      {"AbsolutePath", fabricsObjPath}};
    dbus::PropertyMap association1 = {
        {"Forward", "connected_port"},
        {"Backward", "endpoint"},
        {"AbsolutePath", "/xyz/openbmc_project/inventory/system/port0"}};
    dbus::PropertyMap association2 = {
        {"Forward", "connected_device"},
        {"Backward", "endpoint"},
        {"AbsolutePath", "/xyz/openbmc_project/inventory/system/device0"}};

    auto& propertyMapAssociation0 = utils::MockDbusAsync::propertyMap(
        objPath, interface + ".Associations0");
    propertyMapAssociation0 = association0;
    auto& propertyMapAssociation1 = utils::MockDbusAsync::propertyMap(
        objPath, interface + ".Associations1");
    propertyMapAssociation1 = association1;
    auto& propertyMapAssociation2 = utils::MockDbusAsync::propertyMap(
        objPath, interface + ".Associations2");
    propertyMapAssociation2 = association2;

    createNsmEndpoints(mockManager, interface, objPath);

    EXPECT_EQ(2, gpu->deviceSensors.size());
    // Skip first sensor (new sensor added automatically)
    auto endpoint =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[1]);
    EXPECT_NE(nullptr, endpoint);
    EXPECT_EQ(name, endpoint->getName());
}

// UUID absent → count("UUID") FALSE → uuid="" → parseStaticUuid("") throws
// std::runtime_error
TEST_F(NsmEndpointFactoryTest, CreateEndpoints_MissingUUID_Throws)
{
    const std::string interface =
        "xyz.openbmc_project.Configuration.NSM_FabricsEndpoint";
    const std::string objPath =
        "/xyz/openbmc_project/inventory/system/endpoint_no_uuid";
    const std::string name = "Endpoint_NoUUID";
    const std::string fabricsObjPath =
        "/xyz/openbmc_project/inventory/system/fabric_no_uuid";

    auto& propertyMap = utils::MockDbusAsync::propertyMap(objPath, interface);
    propertyMap["Name"] = name;
    propertyMap["FabricsObjPath"] = fabricsObjPath;
    // "UUID" intentionally omitted → count("UUID") FALSE → uuid="" →
    // parseStaticUuid("") throws std::runtime_error

    EXPECT_THROW_COROUTINE(createNsmEndpoints(mockManager, interface, objPath),
                           std::runtime_error);
}

struct NsmFabricsEndpointFeatureTest : public NsmEndpointFactoryTest
{
    requester::Coroutine create(const dbus::PropertyMap& params,
                                bool withDevice = true)
    {
        nsm::features::DeviceContext dev;
        dev.name = "HGX_ConnectX_1";
        dev.kind = "cx9_io";
        dev.staticUuid = gpuUuid;
        dev.platformPrefix = "HGX_";
        if (withDevice)
        {
            dev.device = gpu;
        }
        return nsm::features::createFabricsEndpointFeature(mockManager, dev,
                                                           params);
    }
};

// One endpoint per entry, named after the entry's last component
TEST_F(NsmFabricsEndpointFeatureTest, OneEndpointPerEntity)
{
    const size_t before = gpu->deviceSensors.size();
    auto rc = create(
        {{"FabricName", std::string("HGX_PCIeTopology_8")},
         {"SwitchName", std::string("ConnectX_Switch_1")},
         {"EntityLinkAssociationPaths",
          std::vector<std::string>{
              "fabrics/HGX_PCIeTopology_0/Switches/ConnectX_Switch_0",
              "fabrics/HGX_PCIeTopology_2/Switches/ConnectX_Switch_2"}}});

    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    ASSERT_EQ(gpu->deviceSensors.size(), before + 2);
    auto first =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[before]);
    auto second =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[before + 1]);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(first->getName(), "ConnectX_Switch_0");
    EXPECT_EQ(second->getName(), "ConnectX_Switch_2");
    EXPECT_EQ(first->getType(), "NSM_FabricsEndpoint");
}

TEST_F(NsmFabricsEndpointFeatureTest, ProcessorEntity)
{
    const size_t before = gpu->deviceSensors.size();
    auto rc = create({{"FabricName", std::string("HGX_PCIeTopology_1")},
                      {"SwitchName", std::string("ConnectX_Switch_1")},
                      {"EntityLinkAssociationPaths",
                       std::vector<std::string>{"accelerator/GPU_3"}}});

    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    ASSERT_EQ(gpu->deviceSensors.size(), before + 1);
    auto endpoint =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[before]);
    ASSERT_NE(endpoint, nullptr);
    EXPECT_EQ(endpoint->getName(), "GPU_3");
}

// The connected GPU's endpoint links accelerator/<ConnectedGpu>
TEST_F(NsmFabricsEndpointFeatureTest, ConnectedGpu)
{
    const size_t before = gpu->deviceSensors.size();
    auto rc = create({{"FabricName", std::string("HGX_PCIeTopology_1")},
                      {"SwitchName", std::string("ConnectX_Switch_1")},
                      {"ConnectedGpu", std::string("GPU_2")}});

    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    ASSERT_EQ(gpu->deviceSensors.size(), before + 1);
    auto endpoint =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[before]);
    ASSERT_NE(endpoint, nullptr);
    EXPECT_EQ(endpoint->getName(), "GPU_2");
}

TEST_F(NsmFabricsEndpointFeatureTest, EmptyEntrySkipped)
{
    const size_t before = gpu->deviceSensors.size();
    auto rc = create({{"FabricName", std::string("HGX_PCIeTopology_9")},
                      {"SwitchName", std::string("ConnectX_Switch_7")},
                      {"EntityLinkAssociationPaths",
                       std::vector<std::string>{"", "accelerator/GPU_5"}}});

    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    ASSERT_EQ(gpu->deviceSensors.size(), before + 1);
    auto endpoint =
        std::dynamic_pointer_cast<NsmEndpoint>(gpu->deviceSensors[before]);
    ASSERT_NE(endpoint, nullptr);
    EXPECT_EQ(endpoint->getName(), "GPU_5");
}

TEST_F(NsmFabricsEndpointFeatureTest, NoEntitiesNoEndpoint)
{
    const size_t before = gpu->deviceSensors.size();
    auto rc = create({{"FabricName", std::string("HGX_PCIeTopology_9")},
                      {"SwitchName", std::string("ConnectX_Switch_7")}});

    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(gpu->deviceSensors.size(), before);
}

TEST_F(NsmFabricsEndpointFeatureTest, NoNsmDevice)
{
    const size_t before = gpu->deviceSensors.size();
    auto rc = create({{"FabricName", std::string("HGX_PCIeTopology_8")},
                      {"SwitchName", std::string("ConnectX_Switch_1")},
                      {"EntityLinkAssociationPaths",
                       std::vector<std::string>{"accelerator/GPU_0"}}},
                     false);

    EXPECT_EQ(rc.data(), NSM_ERROR);
    EXPECT_EQ(gpu->deviceSensors.size(), before);
}
