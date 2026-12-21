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

#include "nsmFabric.hpp"

#include "common/types.hpp"
#include "features/associations.hpp"
#include "globals.hpp"
#include "nsmPortFeatures.hpp"
#include "nsmTopology.hpp"

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <optional>
#include <set>
#include <utility>

namespace nsm
{

namespace
{

std::map<std::string, std::shared_ptr<NsmFabric>>& fabrics()
{
    static std::map<std::string, std::shared_ptr<NsmFabric>> registry;
    return registry;
}

} // namespace

NsmFabric::NsmFabric(const std::string& name) :
    name(name), objPath((fabricsInventoryBasePath / name).string())
{}

std::shared_ptr<NsmFabric>& NsmFabric::entry(const std::string& name)
{
    auto& fabric = fabrics()[name];
    if (!fabric)
    {
        fabric = std::shared_ptr<NsmFabric>(new NsmFabric(name));
    }
    return fabric;
}

requester::Coroutine NsmFabric::getOrCreate(const std::string& name,
                                            const std::string& fabricType,
                                            std::shared_ptr<NsmFabric>& fabric)
{
    auto self = entry(name);
    fabric = self;
    co_await self->loadSemaphore.acquire(0);
    if (!self->ready)
    {
        try
        {
            // load() logs why it failed; rc is not needed here
            auto loading = self->load(fabricType);
            [[maybe_unused]] uint8_t rc = co_await loading;
            if (loading.exception())
            {
                lg2::error(
                    "NsmFabric::getOrCreate: fabric {NAME} load failed; fabric left incomplete",
                    "NAME", name);
            }
        }
        catch (const std::exception& e)
        {
            lg2::error(
                "NsmFabric::getOrCreate: fabric {NAME} load not started: {ERROR}",
                "NAME", name, "ERROR", e);
        }
        // Never retried: every load failure is config or code (see load), so
        // a retry would fail the same way. A failed load leaves nothing on
        // D-Bus.
        self->ready = true;
    }
    self->loadSemaphore.release();
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

requester::Coroutine NsmFabric::load(const std::string& fabricType)
{
    std::optional<std::vector<ZoneData>> zoneData;
    co_await NsmTopology::readZones(name, zoneData);
    if (!zoneData)
    {
        lg2::info("No topology record for fabric {NAME}; no fabric object",
                  "NAME", name);
    }
    else
    {
        // A fabric that cannot be created leaves nothing on D-Bus: no zone
        // or endpoint points at a missing or wrongly typed fabric. Every
        // cause is config or code, so the load is not retried.
        FabricItemIntf::FabricType type{};
        try
        {
            type = FabricItemIntf::convertFabricTypeFromString(fabricType);
        }
        catch (const sdbusplus::exception::InvalidEnumString&)
        {
            lg2::error(
                "Fabric {NAME}: invalid FabricType {TYPE}; no fabric, zones or endpoints",
                "NAME", name, "TYPE", fabricType);
            // coverity[missing_return]
            co_return NSM_SW_ERROR_DATA;
        }

        auto& bus = utils::DBusHandler::getBus();
        try
        {
            associationDefIntf =
                std::make_unique<AssociationDefIntf>(bus, objPath.c_str());
            associationDefIntf->associations(associations);
            fabricIntf = std::make_unique<FabricItemIntf>(bus, objPath.c_str());
            fabricIntf->type(type);
        }
        catch (const std::exception& e)
        {
            fabricIntf.reset();
            associationDefIntf.reset();
            lg2::error(
                "NsmFabric::load: fabric {NAME} not created on {OBJECT_PATH}: {ERROR}; no zones or endpoints",
                "NAME", name, "OBJECT_PATH", objPath, "ERROR", e);
            // coverity[missing_return]
            co_return NSM_SW_ERROR;
        }

        // Per endpoint name: its entity, then zone to each zone listing it
        std::map<std::string,
                 std::pair<std::string, std::vector<utils::Association>>>
            members;
        for (const auto& zone : *zoneData)
        {
            try
            {
                zones.push_back(std::make_shared<NsmZone>(
                    bus, name + "_Zone_" + zone.name, "NSM_FabricsZone",
                    objPath, zone.type, zone.name, zone.routingEnabled));
            }
            catch (const std::exception& e)
            {
                lg2::error("Fabric {NAME}: zone {ZONE} not created: {ERROR}",
                           "NAME", name, "ZONE", zone.name, "ERROR", e);
                continue;
            }
            const auto zonePath = objPath + "/zones/" + zone.name;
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
                        "Fabric {NAME}: endpoint {ENDPOINT} has entities {FIRST} and {OTHER}; {OTHER} ignored",
                        "NAME", name, "ENDPOINT", zone.endpoints[i], "FIRST",
                        memberEntity, "OTHER", entity);
                }
                memberLinks.push_back({"zone", "zone_endpoints", zonePath});
            }
        }
        for (auto& [endpointName, member] : members)
        {
            auto& [entity, links] = member;
            if (endpoints.contains(entity))
            {
                lg2::error(
                    "NsmFabric::load: fabric {NAME}: endpoint {ENDPOINT} has the entity {ENTITY} of another endpoint; ignored",
                    "NAME", name, "ENDPOINT", endpointName, "ENTITY", entity);
                continue;
            }
            links.insert(links.begin(),
                         utils::Association{"entity_link", "endpoint", entity});
            co_await addSwitchLinks(endpointName, links);
            try
            {
                endpoints[entity] = std::make_shared<NsmEndpoint>(
                    bus, endpointName, "NSM_FabricsEndpoint", links, objPath);
            }
            catch (const std::exception& e)
            {
                lg2::error(
                    "NsmFabric::load: fabric {NAME}: endpoint {ENDPOINT} not created: {ERROR}",
                    "NAME", name, "ENDPOINT", endpointName, "ERROR", e);
            }
        }
    }

    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

requester::Coroutine
    NsmFabric::addSwitchLinks(const std::string& endpointName,
                              std::vector<utils::Association>& links)
{
    std::optional<TopologyEntry> entry;
    co_await NsmTopology::readEntry(name, endpointName, entry);
    if (!entry)
    {
        lg2::info("Fabric {NAME}: no topology entry for endpoint {ENDPOINT}",
                  "NAME", name, "ENDPOINT", endpointName);
        co_return NSM_SUCCESS;
    }
    std::set<std::string> peerDevices;
    for (const auto& link : entry->links)
    {
        auto peerDevice = features::associationTarget(link.peerDevice);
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

void NsmFabric::addAssociations(
    const std::vector<utils::Association>& newAssociations)
{
    for (const auto& association : newAssociations)
    {
        std::tuple<std::string, std::string, std::string> entry{
            association.forward, association.backward,
            association.absolutePath};
        if (std::ranges::find(associations, entry) == associations.end())
        {
            associations.push_back(std::move(entry));
        }
    }
    if (associationDefIntf)
    {
        associationDefIntf->associations(associations);
    }
}

std::shared_ptr<NsmEndpoint>
    NsmFabric::endpoint(const std::string& entity) const
{
    auto it = endpoints.find(entity);
    return it == endpoints.end() ? nullptr : it->second;
}

void NsmFabric::reset()
{
    fabrics().clear();
}

} // namespace nsm

namespace nsm::features
{

requester::Coroutine
    createFabricsFeature([[maybe_unused]] SensorManager& manager,
                         const DeviceContext& dev,
                         const dbus::PropertyMap& params)
{
    auto fabricName = param<std::string>(params, "FabricName").value_or("");
    auto fabricType = param<std::string>(params, "FabricType").value_or("");
    if (fabricName.empty())
    {
        lg2::error("Fabrics feature of {NAME}: no FabricName", "NAME",
                   dev.name);
        co_return NSM_ERROR;
    }

    std::shared_ptr<NsmFabric> fabric;
    co_await NsmFabric::getOrCreate(fabricName, fabricType, fabric);

    std::vector<utils::Association> associations;
    addAssociations(associations, params, "ParentChassisAssociationPaths",
                    "parent_chassis", "fabrics");
    fabric->addAssociations(associations);
    co_return NSM_SUCCESS;
}

} // namespace nsm::features
