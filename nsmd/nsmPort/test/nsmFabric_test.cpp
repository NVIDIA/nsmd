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
 * Unit tests for NsmTopology (the EM topology entries and zones) and the
 * NsmFabric registry with the Fabrics feature. The mock D-Bus reads complete
 * synchronously, so the coroutines are done on return.
 */

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"
using namespace ::testing;

#define private public
#define protected public

#include "features/discovery/emWatcher.hpp"
#include "features/feature.hpp"
#include "nsmFabric.hpp"
#include "nsmPortFeatures.hpp"
#include "nsmTopology.hpp"

#include <gtest/gtest.h>

using namespace nsm;

namespace
{

using Assoc = std::tuple<std::string, std::string, std::string>;

const std::string service = "xyz.openbmc_project.EntityManager";
const std::string topologyRoot =
    "/xyz/openbmc_project/inventory/system/topology";
const std::string linksInterface =
    "xyz.openbmc_project.Configuration.NVLinkLinks";
const std::string zonesInterface =
    "xyz.openbmc_project.Configuration.FabricZones";
const std::string inventoryRoot = "/xyz/openbmc_project/inventory/system";
const std::string fabricPath = inventoryRoot + "/fabrics/Fabric_T";
const std::string nvlinkType =
    "xyz.openbmc_project.Inventory.Item.Fabric.FabricType.NVLink";
const std::string defaultZone =
    "xyz.openbmc_project.Inventory.Item.Zone.ZoneType.Default";
const std::string gpu0 = inventoryRoot + "/accelerator/GPU_0";
const std::string gpu1 = inventoryRoot + "/accelerator/GPU_1";

/** @brief The startup fill of the topology watch, from the mock D-Bus data;
 *  once something is cached */
void fillCache()
{
    auto& watcher = features::EmWatcher::instance();
    auto [begin, end] = watcher.range(topologyRoot);
    if (begin == end)
    {
        auto task = watcher.takeSnapshot();
        EXPECT_TRUE(task.done());
    }
}

struct NsmFabricTest : public Test, public utils::DBusTest
{
    GetSubTreeResponse subtree;

    NsmFabricTest()
    {
        NsmTopology::reset();
        NsmFabric::reset();
    }

    ~NsmFabricTest() override
    {
        Mock::VerifyAndClearExpectations(&mockDBus);
        NsmTopology::reset();
        NsmFabric::reset();
    }

    void expose(const std::string& objPath, const dbus::Interfaces& interfaces)
    {
        subtree.push_back({objPath, {{service, interfaces}}});
    }

    void publish()
    {
        EXPECT_CALL(mockDBus, getSubtree(topologyRoot, 0, _))
            .WillRepeatedly(Return(subtree));
    }

    static void link(const std::string& objPath, const std::string& element,
                     const std::string& peerDevice,
                     std::vector<std::string> ports,
                     std::vector<std::string> peerPorts)
    {
        auto& map = utils::MockDbusAsync::propertyMap(objPath, element);
        map["PeerDevice"] = peerDevice;
        map["Port"] = std::move(ports);
        map["PeerPort"] = std::move(peerPorts);
    }

    static void zone(const std::string& element, bool routingEnabled,
                     std::vector<std::string> endpoints,
                     std::vector<std::string> entities)
    {
        auto& map = utils::MockDbusAsync::propertyMap(
            topologyRoot + "/Fabric_T/Zones", element);
        map["Type"] = defaultZone;
        map["RoutingEnabled"] = routingEnabled;
        map["Endpoints"] = std::move(endpoints);
        map["Entities"] = std::move(entities);
    }

    /** @brief Zone 0 with GPU_0 and GPU_1, zone 1 with GPU_1 */
    void twoZones()
    {
        expose(topologyRoot + "/Fabric_T/Zones",
               {zonesInterface, zonesInterface + ".Zones0",
                zonesInterface + ".Zones1"});
        zone(zonesInterface + ".Zones0", true, {"GPU_0", "GPU_1"},
             {"accelerator/GPU_0", "accelerator/GPU_1"});
        zone(zonesInterface + ".Zones1", false, {"GPU_1"},
             {"accelerator/GPU_1"});
    }

    static std::shared_ptr<NsmFabric>
        load(const std::string& fabricType = nvlinkType)
    {
        fillCache();
        std::shared_ptr<NsmFabric> fabric;
        auto task = NsmFabric::getOrCreate("Fabric_T", fabricType, fabric);
        EXPECT_TRUE(task.done());
        return fabric;
    }

    static std::vector<Assoc> associations(const NsmFabric& fabric,
                                           const std::string& entity)
    {
        auto endpoint = fabric.endpoint(entity);
        return endpoint ? endpoint->associationDefIntf->associations()
                        : std::vector<Assoc>{};
    }
};

std::optional<TopologyEntry> find(const std::string& device,
                                  const std::string& linkInterface)
{
    fillCache();
    std::optional<TopologyEntry> entry;
    auto task = NsmTopology::findEntry(device, linkInterface, entry);
    EXPECT_TRUE(task.done());
    return entry;
}

} // namespace

TEST_F(NsmFabricTest, FindEntry_LinksInIndexOrder_InvalidSkipped)
{
    const auto entryPath = topologyRoot + "/Fabric_T/GPU_0";
    expose(entryPath, {linksInterface, linksInterface + ".Links0",
                       linksInterface + ".Links10", linksInterface + ".Links2",
                       linksInterface + ".Links3"});
    publish();
    link(entryPath, linksInterface + ".Links0", "fabrics/Fabric_T/Switches/A",
         {"NVLink_0"}, {"NVLink_10"});
    link(entryPath, linksInterface + ".Links10", "fabrics/Fabric_T/Switches/C",
         {"NVLink_2"}, {"NVLink_12"});
    link(entryPath, linksInterface + ".Links2", "fabrics/Fabric_T/Switches/B",
         {"NVLink_1"}, {"NVLink_11"});
    // Port and PeerPort of different sizes
    link(entryPath, linksInterface + ".Links3", "fabrics/Fabric_T/Switches/D",
         {"NVLink_3", "NVLink_4"}, {"NVLink_13"});

    auto entry = find("GPU_0", "NVLinkLinks");
    ASSERT_TRUE(entry.has_value());
    EXPECT_EQ(entry->fabric, "Fabric_T");
    ASSERT_EQ(entry->links.size(), 3u);
    EXPECT_EQ(entry->links[0].peerDevice, "fabrics/Fabric_T/Switches/A");
    EXPECT_EQ(entry->links[1].peerDevice, "fabrics/Fabric_T/Switches/B");
    EXPECT_EQ(entry->links[2].peerDevice, "fabrics/Fabric_T/Switches/C");
    EXPECT_EQ(entry->links[2].ports, std::vector<std::string>{"NVLink_2"});
    EXPECT_EQ(entry->links[2].peerPorts, std::vector<std::string>{"NVLink_12"});
}

TEST_F(NsmFabricTest, FindEntry_NoEntryOrOtherInterface)
{
    const auto entryPath = topologyRoot + "/Fabric_T/GPU_0";
    expose(entryPath, {linksInterface, linksInterface + ".Links0"});
    publish();
    link(entryPath, linksInterface + ".Links0", "fabrics/Fabric_T/Switches/A",
         {"NVLink_0"}, {"NVLink_10"});

    EXPECT_FALSE(find("GPU_1", "NVLinkLinks").has_value());
    EXPECT_FALSE(find("GPU_0", "PCIeLinks").has_value());
    EXPECT_TRUE(find("GPU_0", "NVLinkLinks").has_value());
}

TEST_F(NsmFabricTest, FindEntry_ReadFromCacheOnce_NoDBus)
{
    const auto entryPath = topologyRoot + "/Fabric_T/GPU_0";
    // The topology comes from the EM snapshot; lookups make no D-Bus call
    EXPECT_CALL(mockDBus, getSubtree(_, _, _)).Times(0);
    link(entryPath, linksInterface + ".Links0", "fabrics/Fabric_T/Switches/A",
         {"NVLink_0"}, {"NVLink_10"});

    ASSERT_TRUE(find("GPU_0", "NVLinkLinks").has_value());
    // A later change is not read again
    link(entryPath, linksInterface + ".Links0", "fabrics/Fabric_T/Switches/Z",
         {"NVLink_0"}, {"NVLink_10"});
    auto entry = find("GPU_0", "NVLinkLinks");
    ASSERT_TRUE(entry.has_value());
    EXPECT_EQ(entry->links[0].peerDevice, "fabrics/Fabric_T/Switches/A");
}

TEST_F(NsmFabricTest, HostedFabrics_ByFabricHostDevice)
{
    const std::string hostInterface =
        "xyz.openbmc_project.Configuration.FabricHost";
    expose(topologyRoot + "/Fabric_A", {hostInterface});
    expose(topologyRoot + "/Fabric_B", {hostInterface});
    expose(topologyRoot + "/Fabric_C", {hostInterface});
    // No Device: ignored
    expose(topologyRoot + "/Fabric_D", {hostInterface});
    // Not on a record path: ignored
    expose(topologyRoot + "/Fabric_E/Zones", {hostInterface});
    publish();
    utils::MockDbusAsync::propertyMap(topologyRoot + "/Fabric_A",
                                      hostInterface)["Device"] =
        std::string("ConnectX_1");
    utils::MockDbusAsync::propertyMap(topologyRoot + "/Fabric_B",
                                      hostInterface)["Device"] =
        std::string("ConnectX_7");
    utils::MockDbusAsync::propertyMap(topologyRoot + "/Fabric_C",
                                      hostInterface)["Device"] =
        std::string("ConnectX_1");
    utils::MockDbusAsync::propertyMap(topologyRoot + "/Fabric_E/Zones",
                                      hostInterface)["Device"] =
        std::string("ConnectX_1");

    auto hosted = [](const std::string& device) {
        fillCache();
        std::vector<std::string> fabrics;
        auto task = NsmTopology::hostedFabrics(device, fabrics);
        EXPECT_TRUE(task.done());
        return fabrics;
    };
    EXPECT_EQ(hosted("ConnectX_1"),
              (std::vector<std::string>{"Fabric_A", "Fabric_C"}));
    EXPECT_EQ(hosted("ConnectX_7"), std::vector<std::string>{"Fabric_B"});
    EXPECT_TRUE(hosted("ConnectX_0").empty());
    EXPECT_TRUE(hosted("").empty());
}

TEST_F(NsmFabricTest, HostedFabrics_NoTopologyData)
{
    publish();
    fillCache();

    std::vector<std::string> fabrics{"stale"};
    auto task = NsmTopology::hostedFabrics("ConnectX_1", fabrics);
    ASSERT_TRUE(task.done());
    EXPECT_TRUE(fabrics.empty());
}

TEST_F(NsmFabricTest, Load_CreatesFabricZonesAndEndpoints)
{
    twoZones();
    publish();

    auto fabric = load();
    ASSERT_NE(fabric, nullptr);
    ASSERT_TRUE(fabric->created());
    EXPECT_EQ(fabric->fabricIntf->type(), FabricItemIntf::FabricType::NVLink);
    ASSERT_EQ(fabric->zones.size(), 2u);
    EXPECT_TRUE(fabric->zones[0]->zoneIntf->routingEnabled());
    EXPECT_FALSE(fabric->zones[1]->zoneIntf->routingEnabled());

    EXPECT_EQ(associations(*fabric, gpu0),
              (std::vector<Assoc>{
                  {"entity_link", "endpoint", gpu0},
                  {"zone", "zone_endpoints", fabricPath + "/zones/0"}}));
    EXPECT_EQ(associations(*fabric, gpu1),
              (std::vector<Assoc>{
                  {"entity_link", "endpoint", gpu1},
                  {"zone", "zone_endpoints", fabricPath + "/zones/0"},
                  {"zone", "zone_endpoints", fabricPath + "/zones/1"}}));

    // A second caller gets the same, loaded fabric
    EXPECT_EQ(load(), fabric);
}

TEST_F(NsmFabricTest, Load_ZoneNamedByItsIndex)
{
    expose(topologyRoot + "/Fabric_T/Zones",
           {zonesInterface, zonesInterface + ".Zones2",
            zonesInterface + ".Zones0"});
    zone(zonesInterface + ".Zones0", true, {"GPU_0"}, {"accelerator/GPU_0"});
    zone(zonesInterface + ".Zones2", true, {"GPU_1"}, {"accelerator/GPU_1"});
    // EM publishes an all-digit Name as a number; the index names the zone.
    // dbus() rather than propertyMap(), which clears the map.
    utils::MockDbusAsync::dbus()[topologyRoot + "/Fabric_T/Zones"]
                                [zonesInterface + ".Zones2"]["Name"] =
                                    uint64_t{7};
    publish();

    auto fabric = load();
    ASSERT_NE(fabric, nullptr);
    ASSERT_EQ(fabric->zones.size(), 2u);
    EXPECT_EQ(fabric->zones[0]->getName(), "Fabric_T_Zone_0");
    EXPECT_EQ(fabric->zones[1]->getName(), "Fabric_T_Zone_2");
    EXPECT_EQ(associations(*fabric, gpu1),
              (std::vector<Assoc>{
                  {"entity_link", "endpoint", gpu1},
                  {"zone", "zone_endpoints", fabricPath + "/zones/2"}}));
}

TEST_F(NsmFabricTest, Load_ZoneWithoutTypeAndRouting_Defaults)
{
    expose(topologyRoot + "/Fabric_T/Zones",
           {zonesInterface, zonesInterface + ".Zones0"});
    auto& map = utils::MockDbusAsync::propertyMap(
        topologyRoot + "/Fabric_T/Zones", zonesInterface + ".Zones0");
    map["Endpoints"] = std::vector<std::string>{"GPU_0"};
    map["Entities"] = std::vector<std::string>{"accelerator/GPU_0"};
    publish();

    auto fabric = load();
    ASSERT_NE(fabric, nullptr);
    ASSERT_EQ(fabric->zones.size(), 1u);
    EXPECT_EQ(fabric->zones[0]->zoneIntf->type(), ZoneIntf::ZoneType::Default);
    EXPECT_TRUE(fabric->zones[0]->zoneIntf->routingEnabled());
    EXPECT_EQ(associations(*fabric, gpu0),
              (std::vector<Assoc>{
                  {"entity_link", "endpoint", gpu0},
                  {"zone", "zone_endpoints", fabricPath + "/zones/0"}}));
}

TEST_F(NsmFabricTest, Load_NoTopologyRecord_NoFabricObject)
{
    publish();

    auto fabric = load();
    ASSERT_NE(fabric, nullptr);
    EXPECT_FALSE(fabric->created());
    EXPECT_TRUE(fabric->zones.empty());
    EXPECT_EQ(fabric->endpoint(gpu0), nullptr);
    // Associations are kept, not published
    fabric->addAssociations({{"parent_chassis", "fabrics", "/c"}});
    EXPECT_FALSE(fabric->associationDefIntf);
    EXPECT_EQ(fabric->associations.size(), 1u);
}

TEST_F(NsmFabricTest, Load_InvalidFabricType_NoFabricZonesOrEndpoints)
{
    twoZones();
    publish();

    auto fabric =
        load("xyz.openbmc_project.Inventory.Item.Fabric.FabricType.Bogus");
    ASSERT_NE(fabric, nullptr);
    // Nothing is published: no fabric with a default type, and no zone or
    // endpoint pointing at it
    EXPECT_FALSE(fabric->created());
    EXPECT_FALSE(fabric->associationDefIntf);
    EXPECT_TRUE(fabric->zones.empty());
    EXPECT_EQ(fabric->endpoint(gpu0), nullptr);
    EXPECT_EQ(fabric->endpoint(gpu1), nullptr);

    // Not retried: a later caller with a valid type gets the same, empty
    // fabric
    EXPECT_EQ(load(), fabric);
    EXPECT_FALSE(fabric->created());
    EXPECT_TRUE(fabric->zones.empty());
}

TEST_F(NsmFabricTest, Load_EndpointSwitchLinksFromItsEntry)
{
    twoZones();
    const auto entryPath = topologyRoot + "/Fabric_T/GPU_0";
    expose(entryPath, {linksInterface, linksInterface + ".Links0",
                       linksInterface + ".Links1"});
    // The GPU_0 entry of another fabric is not the endpoint's
    const auto otherPath = topologyRoot + "/Fabric_O/GPU_0";
    expose(otherPath, {linksInterface, linksInterface + ".Links0"});
    publish();
    const std::string switch0 = fabricPath + "/Switches/NVSwitch_0";
    const std::string switch1 = fabricPath + "/Switches/NVSwitch_1";
    link(entryPath, linksInterface + ".Links0",
         "fabrics/Fabric_T/Switches/NVSwitch_0", {"NVLink_0", "NVLink_1"},
         {"NVLink_10", "NVLink_11"});
    link(entryPath, linksInterface + ".Links1",
         "fabrics/Fabric_T/Switches/NVSwitch_1", {"NVLink_2"}, {"NVLink_12"});
    link(otherPath, linksInterface + ".Links0",
         "fabrics/Fabric_O/Switches/NVSwitch_9", {"NVLink_0"}, {"NVLink_19"});

    auto fabric = load();
    ASSERT_NE(fabric, nullptr);
    EXPECT_EQ(
        associations(*fabric, gpu0),
        (std::vector<Assoc>{{"entity_link", "endpoint", gpu0},
                            {"zone", "zone_endpoints", fabricPath + "/zones/0"},
                            {"switch", "all_endpoints", switch0},
                            {"connected_port", "associated_endpoint",
                             switch0 + "/Ports/NVLink_10"},
                            {"connected_port", "associated_endpoint",
                             switch0 + "/Ports/NVLink_11"},
                            {"switch", "all_endpoints", switch1},
                            {"connected_port", "associated_endpoint",
                             switch1 + "/Ports/NVLink_12"}}));
    // GPU_1 has no entry: no switch links
    EXPECT_EQ(associations(*fabric, gpu1).size(), 3u);
}

struct NsmFabricsFeatureTest : public NsmFabricTest, public SensorManagerTest
{
    NsmDeviceTable devices;

    NsmFabricsFeatureTest() : SensorManagerTest(devices) {}

    requester::Coroutine run(const std::string& deviceName)
    {
        nsm::features::DeviceContext dev;
        dev.name = deviceName;
        dbus::PropertyMap params{
            {"FabricName", std::string("Fabric_T")},
            {"FabricType", nvlinkType},
            {"ParentChassisAssociationPaths",
             std::vector<std::string>{"chassis/" + deviceName}}};
        fillCache();
        return nsm::features::createFabricsFeature(mockManager, dev, params);
    }
};

TEST_F(NsmFabricsFeatureTest, EverySwitchAddsItsChassis)
{
    twoZones();
    publish();

    auto first = run("HGX_NVSwitch_0");
    auto second = run("HGX_NVSwitch_1");
    ASSERT_TRUE(first.done());
    ASSERT_TRUE(second.done());
    EXPECT_EQ(first.data(), NSM_SUCCESS);
    EXPECT_EQ(second.data(), NSM_SUCCESS);

    auto fabric = load();
    ASSERT_TRUE(fabric->created());
    EXPECT_EQ(
        fabric->associationDefIntf->associations(),
        (std::vector<Assoc>{{"parent_chassis", "fabrics",
                             inventoryRoot + "/chassis/HGX_NVSwitch_0"},
                            {"parent_chassis", "fabrics",
                             inventoryRoot + "/chassis/HGX_NVSwitch_1"}}));
}

TEST_F(NsmFabricsFeatureTest, NoFabricName_Error)
{
    nsm::features::DeviceContext dev;
    dev.name = "HGX_NVSwitch_0";
    auto task = nsm::features::createFabricsFeature(mockManager, dev, {});
    ASSERT_TRUE(task.done());
    EXPECT_EQ(task.data(), NSM_ERROR);
}
