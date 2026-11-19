/*
 * SPDX-FileCopyrightText: Copyright (c) 2023-2024 NVIDIA CORPORATION &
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

#include "nsmPCIePort.hpp"

#include "nsmPriorityMapping.h"

#include "dBusAsyncUtils.hpp"
#include "nsmObjectFactory.hpp"
#include "nsmPCIeErrors.hpp"
#include "nsmPCIeLinkSpeed.hpp"
#include "nsmPortInfo.hpp"

#include <phosphor-logging/lg2.hpp>
#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/PortState/server.hpp>
#include <xyz/openbmc_project/Inventory/Item/Port/server.hpp>
#include <xyz/openbmc_project/State/Decorator/Health/server.hpp>

namespace nsm
{

using sdbusplus::server::object_t;
using namespace sdbusplus::server::xyz::openbmc_project;
using AssociationDefinitionsInft = object_t<Association::server::Definitions>;
using PortIntf = object_t<Inventory::Item::server::Port>;
using PortStateIntf = object_t<Inventory::Decorator::server::PortState>;
using HealthIntf = object_t<State::Decorator::server::Health>;

requester::Coroutine createNsmPCIePort(SensorManager& manager,
                                       const std::string& interface,
                                       const std::string& objPath)
{
    auto allCurrentIfaceProperties = co_await utils::coGetAllDbusProperty(
        utils::entityManagerServiceStr, objPath.c_str(), interface.c_str());

    std::string inventoryObjPath{};
    if (allCurrentIfaceProperties.count("InventoryObjPath"))
    {
        inventoryObjPath = std::get<std::string>(
            allCurrentIfaceProperties.at("InventoryObjPath"));
    }
    uuid_t uuid{};
    if (allCurrentIfaceProperties.count("UUID"))
    {
        uuid = std::get<uuid_t>(allCurrentIfaceProperties.at("UUID"));
    }
    auto device = manager.getNsmDeviceFromStaticUUID(uuid);

    std::vector<utils::Association> associations{};
    co_await utils::coGetAssociations(objPath, interface + ".Associations",
                                      associations);
    std::string health{};
    if (allCurrentIfaceProperties.count("Health"))
    {
        health = std::get<std::string>(allCurrentIfaceProperties.at("Health"));
    }
    std::string portType{};
    if (allCurrentIfaceProperties.count("PortType"))
    {
        portType =
            std::get<std::string>(allCurrentIfaceProperties.at("PortType"));
    }
    std::string portProtocol{};
    if (allCurrentIfaceProperties.count("PortProtocol"))
    {
        portProtocol =
            std::get<std::string>(allCurrentIfaceProperties.at("PortProtocol"));
    }
    std::string linkState{};
    if (allCurrentIfaceProperties.count("LinkState"))
    {
        linkState =
            std::get<std::string>(allCurrentIfaceProperties.at("LinkState"));
    }
    std::string linkStatus{};
    if (allCurrentIfaceProperties.count("LinkStatus"))
    {
        linkStatus =
            std::get<std::string>(allCurrentIfaceProperties.at("LinkStatus"));
    }
    uint64_t upstreamPortCount{};
    if (allCurrentIfaceProperties.count("UpstreamPortCount"))
    {
        upstreamPortCount = std::get<uint64_t>(
            allCurrentIfaceProperties.at("UpstreamPortCount"));
        // The count covers zero-based indexes in the 7-bit NSM request field.
        constexpr uint64_t maxUpstreamPortCount = 128;
        if (upstreamPortCount > maxUpstreamPortCount)
        {
            lg2::error(
                "NSM_PCIePort UpstreamPortCount {UPSTREAM_PORT_COUNT} exceeds {MAX_UPSTREAM_PORT_COUNT} and will be clamped",
                "UPSTREAM_PORT_COUNT", upstreamPortCount,
                "MAX_UPSTREAM_PORT_COUNT", maxUpstreamPortCount);
            upstreamPortCount = maxUpstreamPortCount;
        }
    }
    const bool isMultiPciePort = upstreamPortCount > 0;

    auto associationsObject =
        std::make_shared<NsmPCIePort<AssociationDefinitionsInft>>(
            inventoryObjPath);
    auto healthObject =
        std::make_shared<NsmPCIePort<HealthIntf>>(inventoryObjPath);
    auto portObject = std::make_shared<NsmPCIePort<PortIntf>>(inventoryObjPath);
    auto portStateObject =
        std::make_shared<NsmPCIePort<PortStateIntf>>(inventoryObjPath);
    auto portInfoObject = NsmPCIePort<NsmPortInfoIntf>(inventoryObjPath);
    auto pcieLinkSpeed = std::make_shared<NsmPCIeLinkSpeed<NsmPortInfoIntf>>(
        portInfoObject, static_cast<uint8_t>(upstreamPortCount),
        isMultiPciePort);
    auto portPCIeEccObject = NsmPCIePort<PCIeEccIntf>(inventoryObjPath);
    auto pcieErrorsGroup2 = std::make_shared<NsmPCIeErrors>(portPCIeEccObject,
                                                            0, GROUP_ID_2);
    auto pcieErrorsGroup3 = std::make_shared<NsmPCIeErrors>(portPCIeEccObject,
                                                            0, GROUP_ID_3);
    auto pcieErrorsGroup4 = std::make_shared<NsmPCIeErrors>(portPCIeEccObject,
                                                            0, GROUP_ID_4);

    associationsObject->invoke(pdiMethod(associations),
                               utils::getAssociations(associations));
    healthObject->invoke(pdiMethod(health),
                         HealthIntf::convertHealthTypeFromString(health));
    portInfoObject.invoke(pdiMethod(type),
                          PortInfoIntf::convertPortTypeFromString(portType));
    portInfoObject.invoke(
        pdiMethod(protocol),
        PortInfoIntf::convertPortProtocolFromString(portProtocol));
    portStateObject->invoke(
        pdiMethod(linkState),
        PortStateIntf::convertLinkStatesFromString(linkState));
    portStateObject->invoke(
        pdiMethod(linkStatus),
        PortStateIntf::convertLinkStatusTypeFromString(linkStatus));

    device->addDeviceSensors(associationsObject);
    device->addDeviceSensors(healthObject);
    device->addDeviceSensors(portObject);
    device->addDeviceSensors(portStateObject);
    device->addSensor(pcieLinkSpeed, PCIE_PORT_LINK_SPEED_PRIORITY);
    device->addSensor(pcieErrorsGroup2, PCIE_PORT_ERRORS_PRIORITY);
    device->addSensor(pcieErrorsGroup3, PCIE_PORT_ERRORS_PRIORITY);
    device->addSensor(pcieErrorsGroup4, PCIE_PORT_ERRORS_PRIORITY);

    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

REGISTER_NSM_CREATION_FUNCTION(createNsmPCIePort,
                               "xyz.openbmc_project.Configuration.NSM_PCIePort")

} // namespace nsm
