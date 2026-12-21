/*
 * SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

#include <gtest/gtest.h>

#define private public
#define protected public

#include "features/discovery/emWatcher.hpp"
#include "nsmPCIeRetimerFabricsDI.hpp"
#include "nsmPort/nsmEndpoint.hpp"
#include "nsmPort/nsmTopology.hpp"
#include "nsmPort/nsmZone.hpp"

using namespace nsm;
using namespace ::testing;

static auto bus = sdbusplus::bus::new_default();

static constexpr auto fabricTypePCIe =
    "xyz.openbmc_project.Inventory.Item.Fabric.FabricType.PCIe";
static constexpr auto fabricTypeNVLink =
    "xyz.openbmc_project.Inventory.Item.Fabric.FabricType.NVLink";
static constexpr auto fabricTypeEthernet =
    "xyz.openbmc_project.Inventory.Item.Fabric.FabricType.Ethernet";

// ============================================================================
// Constructor Tests
// ============================================================================

TEST(NsmPCIeRetimerFabricsDITest, ConstructorBasicPCIe)
{
    std::string name = "PCIeRetimer0";
    std::string type = "NSM_PCIeRetimer_Fabrics";
    std::vector<utils::Association> associations;

    EXPECT_NO_THROW({
        NsmPCIeRetimerFabricDI obj(bus, name, associations, type,
                                   fabricTypePCIe);
        EXPECT_EQ(obj.getName(), name);
        EXPECT_EQ(obj.getType(), type);
    });
}

TEST(NsmPCIeRetimerFabricsDITest, ConstructorNVLink)
{
    std::string name = "NVLinkRetimer0";
    std::string type = "NSM_PCIeRetimer_Fabrics";
    std::vector<utils::Association> associations;

    EXPECT_NO_THROW({
        NsmPCIeRetimerFabricDI obj(bus, name, associations, type,
                                   fabricTypeNVLink);
        EXPECT_EQ(obj.getName(), name);
    });
}

TEST(NsmPCIeRetimerFabricsDITest, ConstructorEthernet)
{
    std::string name = "EthernetRetimer0";
    std::string type = "NSM_PCIeRetimer_Fabrics";
    std::vector<utils::Association> associations;

    EXPECT_NO_THROW({
        NsmPCIeRetimerFabricDI obj(bus, name, associations, type,
                                   fabricTypeEthernet);
        EXPECT_EQ(obj.getName(), name);
    });
}

TEST(NsmPCIeRetimerFabricsDITest, ConstructorWithAssociations)
{
    std::string name = "PCIeRetimerAssoc";
    std::string type = "NSM_PCIeRetimer_Fabrics";
    std::vector<utils::Association> associations;
    associations.push_back({"parent_chassis", "pcie_retimer",
                            "/xyz/openbmc_project/inventory/system/chassis"});

    NsmPCIeRetimerFabricDI obj(bus, name, associations, type, fabricTypePCIe);

    EXPECT_EQ(obj.getName(), name);
    EXPECT_EQ(obj.getType(), type);
    EXPECT_NE(obj.associationDefIntf, nullptr);
    EXPECT_NE(obj.uuidIntf, nullptr);
    EXPECT_NE(obj.fabricIntf, nullptr);
}

TEST(NsmPCIeRetimerFabricsDITest, ConstructorWithMultipleAssociations)
{
    std::string name = "PCIeRetimerMultiAssoc";
    std::string type = "NSM_PCIeRetimer_Fabrics";
    std::vector<utils::Association> associations;
    associations.push_back({"parent_chassis", "pcie_retimer",
                            "/xyz/openbmc_project/inventory/system"});
    associations.push_back(
        {"containing", "fabric", "/xyz/openbmc_project/inventory/adapters"});

    NsmPCIeRetimerFabricDI obj(bus, name, associations, type, fabricTypePCIe);

    EXPECT_EQ(obj.getName(), name);
    EXPECT_NE(obj.associationDefIntf, nullptr);
}

TEST(NsmPCIeRetimerFabricsDITest, ConstructorInterfacesNotNull)
{
    std::string name = "PCIeRetimerIfaces";
    std::string type = "NSM_PCIeRetimer_Fabrics";
    std::vector<utils::Association> associations;

    NsmPCIeRetimerFabricDI obj(bus, name, associations, type, fabricTypePCIe);

    EXPECT_NE(obj.associationDefIntf, nullptr);
    EXPECT_NE(obj.uuidIntf, nullptr);
    EXPECT_NE(obj.fabricIntf, nullptr);
}

TEST(NsmPCIeRetimerFabricsDITest, ConstructorEmptyAssociations)
{
    std::string name = "PCIeRetimerEmpty";
    std::string type = "NSM_PCIeRetimer_Fabrics";
    std::vector<utils::Association> emptyAssociations;

    NsmPCIeRetimerFabricDI obj(bus, name, emptyAssociations, type,
                               fabricTypePCIe);

    EXPECT_EQ(obj.getName(), name);
    EXPECT_EQ(obj.getType(), type);
}

// =============================================================================
// createPCIeRetimerFabricsFeature coverage
// =============================================================================

#include "features/creators.hpp"

struct NsmPCIeRetimerFabricsDIFactoryTest :
    public ::testing::Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    // UUID that maps to a MockNsmDevice (created on demand by
    // MockMctpDiscovery)
    const uuid_t retimerUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:0";

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> retimer;

    NsmPCIeRetimerFabricsDIFactoryTest() : SensorManagerTest(devices)
    {
        retimer = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(retimerUuid));
        EXPECT_NE(retimer, nullptr);
    }

    ~NsmPCIeRetimerFabricsDIFactoryTest()
    {
        cleanupDeviceSensors(devices);
    }

    nsm::features::DeviceContext makeDev()
    {
        nsm::features::DeviceContext dev;
        dev.name = "HGX_PCIeRetimer_0";
        dev.kind = "pcie_retimer";
        dev.staticUuid = retimerUuid;
        dev.platformPrefix = "HGX_";
        dev.device = retimer;
        return dev;
    }

    requester::Coroutine create(const dbus::PropertyMap& params)
    {
        return nsm::features::createPCIeRetimerFabricsFeature(
            mockManager, makeDev(), params);
    }
};

// All params present → sensor created and added
TEST_F(NsmPCIeRetimerFabricsDIFactoryTest, Feature_AllParams_SensorCreated)
{
    const size_t before = retimer->deviceSensors.size();
    auto rc = create({{"Name", std::string("FabricsDI_0")},
                      {"FabricType", std::string(fabricTypePCIe)}});
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(retimer->deviceSensors.size(), before + 1);
}

// Missing Name → name="" → D-Bus path ends with "/" (invalid) →
// sdbusplus throws, the feature catches it → NSM_ERROR, no sensor
TEST_F(NsmPCIeRetimerFabricsDIFactoryTest, Feature_MissingName_NoSensor)
{
    const size_t before = retimer->deviceSensors.size();
    auto rc = create({{"FabricType", std::string(fabricTypePCIe)}});
    EXPECT_FALSE(rc.exception());
    EXPECT_EQ(rc.data(), NSM_ERROR);
    EXPECT_EQ(before, retimer->deviceSensors.size());
}

// Missing FabricType → fabricType="" → convertFabricTypeFromString("")
// throws, the feature catches it → NSM_ERROR, no sensor
TEST_F(NsmPCIeRetimerFabricsDIFactoryTest, Feature_MissingFabricType_NoSensor)
{
    const size_t before = retimer->deviceSensors.size();
    auto rc = create({{"Name", std::string("FabricsDI_NoType")}});
    EXPECT_FALSE(rc.exception());
    EXPECT_EQ(rc.data(), NSM_ERROR);
    EXPECT_EQ(before, retimer->deviceSensors.size());
}

// NVLink fabric type → sensor created
TEST_F(NsmPCIeRetimerFabricsDIFactoryTest,
       Feature_NVLinkFabricType_SensorCreated)
{
    const size_t before = retimer->deviceSensors.size();
    auto rc = create({{"Name", std::string("FabricsDI_NVLink")},
                      {"FabricType", std::string(fabricTypeNVLink)}});
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(retimer->deviceSensors.size(), before + 1);
}

// Ethernet fabric type → sensor created
TEST_F(NsmPCIeRetimerFabricsDIFactoryTest,
       Feature_EthernetFabricType_SensorCreated)
{
    const size_t before = retimer->deviceSensors.size();
    auto rc = create({{"Name", std::string("FabricsDI_Eth")},
                      {"FabricType", std::string(fabricTypeEthernet)}});
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(retimer->deviceSensors.size(), before + 1);
}

// =============================================================================
// Zones and endpoints from the EM topology record; external PCIe fabrics
// =============================================================================

namespace
{

using Assoc = std::tuple<std::string, std::string, std::string>;

const std::string emService = "xyz.openbmc_project.EntityManager";
const std::string topologyRoot =
    "/xyz/openbmc_project/inventory/system/topology";
const std::string inventoryRoot = "/xyz/openbmc_project/inventory/system";
const std::string linksInterface =
    "xyz.openbmc_project.Configuration.PCIeLinks";
const std::string zonesInterface =
    "xyz.openbmc_project.Configuration.FabricZones";
const std::string hostInterface =
    "xyz.openbmc_project.Configuration.FabricHost";
const std::string externalFabricPath = inventoryRoot + "/fabrics/Fabric_E";
const std::string hostSwitch = externalFabricPath + "/Switches/CX_Switch_1";

} // namespace

struct NsmPCIeFabricMembersTest : public NsmPCIeRetimerFabricsDIFactoryTest
{
    GetSubTreeResponse subtree;

    NsmPCIeFabricMembersTest()
    {
        NsmTopology::reset();
    }

    ~NsmPCIeFabricMembersTest() override
    {
        Mock::VerifyAndClearExpectations(&mockDBus);
        NsmTopology::reset();
    }

    /** @brief Fabric_E hosted by ConnectX_1: zone 0 with CX_Switch_0 and
     *  CX_Switch_2, CX_Switch_0 linked to CX_Switch_1 DOWN_0
     */
    void externalRecord()
    {
        const auto recordPath = topologyRoot + "/Fabric_E";
        const auto zonesPath = recordPath + "/Zones";
        const auto entryPath = recordPath + "/CX_Switch_0";
        subtree.push_back({recordPath, {{emService, {hostInterface}}}});
        subtree.push_back(
            {zonesPath,
             {{emService, {zonesInterface, zonesInterface + ".Zones0"}}}});
        subtree.push_back(
            {entryPath,
             {{emService, {linksInterface, linksInterface + ".Links0"}}}});
        EXPECT_CALL(mockDBus, getSubtree(topologyRoot, 0, _))
            .WillRepeatedly(Return(subtree));

        utils::MockDbusAsync::propertyMap(recordPath, hostInterface)["Device"] =
            std::string("ConnectX_1");
        auto& zone = utils::MockDbusAsync::propertyMap(
            zonesPath, zonesInterface + ".Zones0");
        zone["Type"] = std::string(
            "xyz.openbmc_project.Inventory.Item.Zone.ZoneType.Default");
        zone["RoutingEnabled"] = true;
        zone["Endpoints"] = std::vector<std::string>{"CX_Switch_0",
                                                     "CX_Switch_2"};
        zone["Entities"] =
            std::vector<std::string>{"fabrics/Fabric_0/Switches/CX_Switch_0",
                                     "fabrics/Fabric_2/Switches/CX_Switch_2"};
        auto& link = utils::MockDbusAsync::propertyMap(
            entryPath, linksInterface + ".Links0");
        link["PeerDevice"] =
            std::string("fabrics/Fabric_E/Switches/CX_Switch_1");
        link["Port"] = std::vector<std::string>{"UP_1"};
        link["PeerPort"] = std::vector<std::string>{"DOWN_0"};

        // The startup snapshot, from the mock D-Bus data
        auto fill = features::EmWatcher::instance().takeSnapshot();
        EXPECT_TRUE(fill.done());
    }

    template <typename T>
    std::vector<std::shared_ptr<T>> objects() const
    {
        std::vector<std::shared_ptr<T>> found;
        for (const auto& object : retimer->deviceSensors)
        {
            if (auto typed = std::dynamic_pointer_cast<T>(object))
            {
                found.push_back(typed);
            }
        }
        return found;
    }

    std::vector<Assoc> endpointAssociations(const std::string& name) const
    {
        for (const auto& endpoint : objects<NsmEndpoint>())
        {
            if (endpoint->getName() == name)
            {
                return endpoint->associationDefIntf->associations();
            }
        }
        return {};
    }

    bool hasObject(const std::string& name) const
    {
        return std::ranges::any_of(
            retimer->deviceSensors,
            [&name](const auto& object) { return object->getName() == name; });
    }

    requester::Coroutine createExternal(const std::string& deviceName)
    {
        auto dev = makeDev();
        dev.name = deviceName;
        return nsm::features::createEWTrafficFabricFeature(
            mockManager, dev,
            {{"SwitchName", std::string("CX_Switch_1")},
             {"FabricType", std::string(fabricTypePCIe)},
             {"DeviceInstance", uint64_t{1}},
             {"ChassisAssociationPaths",
              std::vector<std::string>{"chassis/" + deviceName}},
             {"UpstreamPortIndex", uint64_t{1}}});
    }
};

TEST_F(NsmPCIeFabricMembersTest, Fabric_ZonesAndEndpointsFromItsRecord)
{
    externalRecord();

    auto rc = create({{"Name", std::string("Fabric_E")},
                      {"FabricType", std::string(fabricTypePCIe)}});
    ASSERT_TRUE(rc.done());
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(objects<NsmPCIeRetimerFabricDI>().size(), 1u);
    ASSERT_EQ(objects<NsmZone>().size(), 1u);
    ASSERT_EQ(objects<NsmEndpoint>().size(), 2u);

    const auto zonePath = externalFabricPath + "/zones/0";
    EXPECT_EQ(endpointAssociations("CX_Switch_0"),
              (std::vector<Assoc>{
                  {"entity_link", "endpoint",
                   inventoryRoot + "/fabrics/Fabric_0/Switches/CX_Switch_0"},
                  {"zone", "zone_endpoints", zonePath},
                  {"switch", "all_endpoints", hostSwitch},
                  {"connected_port", "associated_endpoint",
                   hostSwitch + "/Ports/DOWN_0"}}));
    // No entry: no switch links
    EXPECT_EQ(endpointAssociations("CX_Switch_2"),
              (std::vector<Assoc>{
                  {"entity_link", "endpoint",
                   inventoryRoot + "/fabrics/Fabric_2/Switches/CX_Switch_2"},
                  {"zone", "zone_endpoints", zonePath}}));
}

TEST_F(NsmPCIeFabricMembersTest, Fabric_NoRecord_FabricOnly)
{
    EXPECT_CALL(mockDBus, getSubtree(topologyRoot, 0, _))
        .WillRepeatedly(Return(subtree));

    auto rc = create({{"Name", std::string("Fabric_V")},
                      {"FabricType", std::string(fabricTypePCIe)}});
    ASSERT_TRUE(rc.done());
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(objects<NsmPCIeRetimerFabricDI>().size(), 1u);
    EXPECT_TRUE(objects<NsmZone>().empty());
    EXPECT_TRUE(objects<NsmEndpoint>().empty());
}

TEST_F(NsmPCIeFabricMembersTest, External_HostCreatesFabricMembersSwitchPorts)
{
    externalRecord();

    auto rc = createExternal("HGX_ConnectX_1");
    ASSERT_TRUE(rc.done());
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    auto fabrics = objects<NsmPCIeRetimerFabricDI>();
    ASSERT_EQ(fabrics.size(), 1u);
    EXPECT_EQ(fabrics[0]->getName(), "Fabric_E");
    EXPECT_EQ(
        fabrics[0]->associationDefIntf->associations(),
        (std::vector<Assoc>{{"chassis", "fabrics",
                             inventoryRoot + "/chassis/HGX_ConnectX_1"}}));
    EXPECT_EQ(objects<NsmZone>().size(), 1u);
    EXPECT_EQ(objects<NsmEndpoint>().size(), 2u);
    EXPECT_EQ(endpointAssociations("CX_Switch_0").size(), 4u);
    // The switch and its port discovery
    EXPECT_TRUE(hasObject("CX_Switch_1"));
    EXPECT_TRUE(hasObject("PCIePorts"));
}

TEST_F(NsmPCIeFabricMembersTest, External_OtherDevice_Nothing)
{
    externalRecord();
    const size_t before = retimer->deviceSensors.size();

    auto rc = createExternal("HGX_ConnectX_0");
    ASSERT_TRUE(rc.done());
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
    EXPECT_EQ(retimer->deviceSensors.size(), before);
}

TEST_F(NsmPCIeFabricMembersTest, External_NoNsmDevice_Error)
{
    auto dev = makeDev();
    dev.device = nullptr;
    auto rc = nsm::features::createEWTrafficFabricFeature(mockManager, dev, {});
    ASSERT_TRUE(rc.done());
    EXPECT_EQ(rc.data(), NSM_ERROR);
}
