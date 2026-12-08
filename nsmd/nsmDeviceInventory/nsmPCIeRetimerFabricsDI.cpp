#include "nsmPCIeRetimerFabricsDI.hpp"

#include "dBusAsyncUtils.hpp"
#include "features/associations.hpp"
#include "globals.hpp"
#include "nsmDeviceInventoryFeatures.hpp"
#include "nsmPort/nsmEndpoint.hpp"
#include "nsmPort/nsmPortFeatures.hpp"
#include "nsmPort/nsmTopology.hpp"
#include "nsmPort/nsmZone.hpp"

#include <phosphor-logging/lg2.hpp>

#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace nsm
{
NsmPCIeRetimerFabricDI::NsmPCIeRetimerFabricDI(
    sdbusplus::bus_t& bus, const std::string& name,
    const std::vector<utils::Association>& associations,
    const std::string& type, const std::string& fabricsType) :
    NsmObject(name, type)
{
    auto inventoryObjPath = std::string(fabricsInventoryBasePath) + "/" + name;
    lg2::info("NsmPCIeRetimerFabricDI: {NAME}", "NAME", name.c_str());

    associationDefIntf = std::make_unique<AssociationDefinitionsInft>(
        bus, inventoryObjPath.c_str());
    uuidIntf = std::make_unique<UuidIntf>(bus, inventoryObjPath.c_str());
    fabricIntf = std::make_unique<FabricIntf>(bus, inventoryObjPath.c_str());

    std::vector<std::tuple<std::string, std::string, std::string>>
        associationsList;
    for (const auto& association : associations)
    {
        associationsList.emplace_back(association.forward, association.backward,
                                      association.absolutePath);
    }
    associationDefIntf->associations(associationsList);

    fabricIntf->FabricIntf::type(
        FabricIntf::convertFabricTypeFromString(fabricsType));
}

} // namespace nsm

namespace nsm::features
{

namespace
{

/** @brief Add the switches and switch ports of the endpoint's entry in
 *  fabricName
 */
requester::Coroutine addSwitchLinks(const std::string& fabricName,
                                    const std::string& endpointName,
                                    std::vector<utils::Association>& links)
{
    std::optional<TopologyEntry> entry;
    co_await NsmTopology::readEntry(fabricName, endpointName, entry);
    if (!entry)
    {
        lg2::info(
            "PCIe fabric {NAME}: no topology entry for endpoint {ENDPOINT}",
            "NAME", fabricName, "ENDPOINT", endpointName);
        co_return NSM_SUCCESS;
    }
    std::set<std::string> peerDevices;
    for (const auto& link : entry->links)
    {
        auto peerDevice = associationTarget(link.peerDevice);
        if (!peerDevice)
        {
            continue;
        }
        if (peerDevices.insert(*peerDevice).second)
        {
            links.push_back({"switch", "all_endpoints", *peerDevice});
        }
        for (const auto& peerPort : link.peerPorts)
        {
            links.push_back(
                {"connected_port", "associated_endpoint",
                 utils::makeDBusNameValid(*peerDevice + "/Ports/" + peerPort)});
        }
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

/** @brief The zones (zones/<N>) and endpoints (Endpoints/<name>) of
 *  fabricName from its EM topology record, added to the device. An endpoint
 *  gets entity_link to its entity, zone to every zone that lists it, and
 *  switch and connected_port to the peers in the record's entry of the same
 *  name. A fabric with no topology record gets none.
 */
requester::Coroutine addPCIeFabricMembers(const DeviceContext& dev,
                                          const std::string& fabricName)
{
    std::optional<std::vector<ZoneData>> zones;
    co_await NsmTopology::readZones(fabricName, zones);
    if (!zones)
    {
        lg2::info(
            "PCIe fabric {NAME}: no topology record; no zones or endpoints",
            "NAME", fabricName);
        co_return NSM_SUCCESS;
    }
    auto& bus = utils::DBusHandler::getBus();
    const auto fabricPath = (fabricsInventoryBasePath / fabricName).string();

    // Per endpoint name: its entity, then zone to each zone listing it
    std::map<std::string,
             std::pair<std::string, std::vector<utils::Association>>>
        members;
    for (const auto& zone : *zones)
    {
        try
        {
            dev.device->addDeviceSensors(std::make_shared<NsmZone>(
                bus, fabricName + "_Zone_" + zone.name, "NSM_FabricsZone",
                fabricPath, zone.type, zone.name, zone.routingEnabled));
        }
        catch (const std::exception& e)
        {
            lg2::error("PCIe fabric {NAME}: zone {ZONE} not created: {ERROR}",
                       "NAME", fabricName, "ZONE", zone.name, "ERROR", e);
            continue;
        }
        const auto zonePath = fabricPath + "/zones/" + zone.name;
        for (size_t i = 0; i < zone.endpoints.size(); i++)
        {
            auto entity = utils::makeDBusNameValid(
                (inventorySystemBasePath / zone.entities[i]).string());
            auto& [memberEntity, memberLinks] = members[zone.endpoints[i]];
            if (memberEntity.empty())
            {
                memberEntity = entity;
            }
            else if (memberEntity != entity)
            {
                lg2::error(
                    "PCIe fabric {NAME}: endpoint {ENDPOINT} has entities {FIRST} and {OTHER}; {OTHER} ignored",
                    "NAME", fabricName, "ENDPOINT", zone.endpoints[i], "FIRST",
                    memberEntity, "OTHER", entity);
            }
            memberLinks.push_back({"zone", "zone_endpoints", zonePath});
        }
    }
    for (auto& [endpointName, member] : members)
    {
        auto& [entity, links] = member;
        links.insert(links.begin(),
                     utils::Association{"entity_link", "endpoint", entity});
        co_await addSwitchLinks(fabricName, endpointName, links);
        try
        {
            dev.device->addDeviceSensors(std::make_shared<NsmEndpoint>(
                bus, endpointName, "NSM_FabricsEndpoint", links, fabricPath));
        }
        catch (const std::exception& e)
        {
            lg2::error(
                "addPCIeFabricMembers: PCIe fabric {NAME}: endpoint {ENDPOINT} not created: {ERROR}",
                "NAME", fabricName, "ENDPOINT", endpointName, "ERROR", e);
        }
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

} // namespace

requester::Coroutine
    createPCIeRetimerFabricsFeature([[maybe_unused]] SensorManager& manager,
                                    const DeviceContext& dev,
                                    const dbus::PropertyMap& params)
{
    if (!dev.device)
    {
        lg2::error("PCIeRetimerFabrics feature of {NAME}: no NsmDevice", "NAME",
                   dev.name);
        co_return NSM_ERROR;
    }
    auto& bus = utils::DBusHandler::getBus();
    const std::string type = "NSM_PCIeRetimer_Fabrics";
    auto name = param<std::string>(params, "Name").value_or("");
    auto fabricType = param<std::string>(params, "FabricType").value_or("");

    std::vector<utils::Association> associations{};
    addAssociations(associations, params, "ChassisAssociationPaths", "chassis",
                    "fabrics");

    std::shared_ptr<NsmPCIeRetimerFabricDI> retimerFabricsDi;
    try
    {
        retimerFabricsDi = std::make_shared<NsmPCIeRetimerFabricDI>(
            bus, name, associations, type, fabricType);
    }
    catch (const std::exception& e)
    {
        lg2::error(
            "PCIeRetimerFabrics feature of {NAME}: fabric {FABRIC} not created, possibly created by another device: {ERROR}",
            "NAME", dev.name, "FABRIC", name, "ERROR", e);
        co_return NSM_ERROR;
    }
    dev.device->addDeviceSensors(retimerFabricsDi);
    co_await addPCIeFabricMembers(dev, name);
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

requester::Coroutine
    createEWTrafficFabricFeature(SensorManager& manager,
                                 const DeviceContext& dev,
                                 const dbus::PropertyMap& params)
{
    if (!dev.device)
    {
        lg2::error("EWTrafficFabric feature of {NAME}: no NsmDevice", "NAME",
                   dev.name);
        co_return NSM_ERROR;
    }
    std::vector<std::string> fabricNames;
    co_await NsmTopology::hostedFabrics(deviceBaseName(dev), fabricNames);
    if (fabricNames.empty())
    {
        co_return NSM_SUCCESS;
    }

    auto& bus = utils::DBusHandler::getBus();
    auto switchName = param<std::string>(params, "SwitchName").value_or("");
    auto fabricType = param<std::string>(params, "FabricType").value_or("");
    auto chassisPaths = arrayParam<std::string>(params,
                                                "ChassisAssociationPaths");
    std::vector<utils::Association> associations{};
    addAssociations(associations, params, "ChassisAssociationPaths", "chassis",
                    "fabrics");

    for (const auto& fabricName : fabricNames)
    {
        lg2::info("EWTrafficFabric feature of {NAME}: fabric {FABRIC}", "NAME",
                  dev.name, "FABRIC", fabricName);
        try
        {
            dev.device->addDeviceSensors(
                std::make_shared<NsmPCIeRetimerFabricDI>(
                    bus, fabricName, associations, "NSM_PCIeRetimer_Fabrics",
                    fabricType));
        }
        catch (const std::exception& e)
        {
            lg2::error(
                "EWTrafficFabric feature of {NAME}: fabric {FABRIC} not created, possibly created by another device: {ERROR}",
                "NAME", dev.name, "FABRIC", fabricName, "ERROR", e);
            continue;
        }
        co_await addPCIeFabricMembers(dev, fabricName);

        // This device's switch and its ports on the fabric
        dbus::PropertyMap switchParams{
            {"Name", switchName},
            {"FabricName", fabricName},
            {"ParentChassisAssociationPaths", chassisPaths},
            {"FabricAssociationPaths",
             std::vector<std::string>{"fabrics/" + fabricName}}};
        if (auto it = params.find("DeviceInstance"); it != params.end())
        {
            switchParams.emplace(*it);
        }
        co_await createMultiPortPCIeSwitchDeviceFeature(manager, dev,
                                                        switchParams);

        dbus::PropertyMap linkParams{
            {"Name", std::string("PCIePorts")},
            {"FabricName", fabricName},
            {"SwitchName", switchName},
            {"UpstreamPortName", std::string("UP")},
            {"DownstreamPortName", std::string("DOWN")},
            {"ParentDeviceAssociationsEnabled", true}};
        if (auto it = params.find("UpstreamPortIndex"); it != params.end())
        {
            linkParams.emplace(*it);
        }
        co_await createMultiPCIeLinkFeature(manager, dev, linkParams);
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

} // namespace nsm::features
