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
#include "features/associations.hpp"
#include "nsmObjectFactory.hpp"
#include "nsmPCIeErrors.hpp"
#include "nsmPCIeLinkSpeed.hpp"
#include "nsmPortFeatures.hpp"
#include "nsmPortInfo.hpp"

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
        portInfoObject, 0, false);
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

namespace nsm::features
{

requester::Coroutine
    createPCIePortFeature([[maybe_unused]] SensorManager& manager,
                          const DeviceContext& dev,
                          const dbus::PropertyMap& params)
{
    if (!dev.device)
    {
        lg2::error("PCIePort feature of {NAME}: no NsmDevice", "NAME",
                   dev.name);
        co_return NSM_ERROR;
    }

    const auto name = param<std::string>(params, "Name").value_or("");
    const auto parentObjPath =
        param<std::string>(params, "ParentObjPath").value_or("");
    if (name.empty() || parentObjPath.empty())
    {
        lg2::error("PCIePort feature of {NAME}: Name and ParentObjPath are "
                   "required",
                   "NAME", dev.name);
        co_return NSM_ERROR;
    }

    // Each value is optional: an empty or missing one leaves out only what it
    // feeds. Health -> the Health interface; LinkState / LinkStatus -> that
    // PortState property (no PortState interface when both are empty);
    // PortType / PortProtocol -> that PortInfo property (PortInfo / PortWidth
    // stay, they carry the polled link speed and width). An invalid value
    // fails the feature before anything is created.
    const auto health = param<std::string>(params, "Health").value_or("");
    const auto portType = param<std::string>(params, "PortType").value_or("");
    const auto portProtocol =
        param<std::string>(params, "PortProtocol").value_or("");
    const auto linkState = param<std::string>(params, "LinkState").value_or("");
    const auto linkStatus =
        param<std::string>(params, "LinkStatus").value_or("");

    bool valid = true;
    auto convert = [&](const std::string& value, const char* key,
                       auto&& fn) -> decltype(fn(value)) {
        if (value.empty())
        {
            return std::nullopt;
        }
        auto converted = fn(value);
        if (!converted)
        {
            lg2::error("PCIePort {PORT} of {NAME}: invalid {KEY} {VALUE}",
                       "PORT", name, "NAME", dev.name, "KEY", key, "VALUE",
                       value);
            valid = false;
        }
        return converted;
    };

    auto healthValue = convert(health, "Health", [](const std::string& v) {
        return HealthIntf::convertStringToHealthType(v);
    });

    auto portTypeValue = convert(portType, "PortType",
                                 [](const std::string& v) {
        return PortInfoIntf::convertStringToPortType(v);
    });

    auto portProtocolValue = convert(portProtocol, "PortProtocol",
                                     [](const std::string& v) {
        return PortInfoIntf::convertStringToPortProtocol(v);
    });

    auto linkStateValue = convert(linkState, "LinkState",
                                  [](const std::string& v) {
        return PortStateIntf::convertStringToLinkStates(v);
    });

    auto linkStatusValue = convert(linkStatus, "LinkStatus",
                                   [](const std::string& v) {
        return PortStateIntf::convertStringToLinkStatusType(v);
    });

    if (!valid)
    {
        co_return NSM_ERROR;
    }

    const auto inventoryObjPath =
        (path(parentObjPath) / "Ports" / name).string();

    std::vector<utils::Association> associations;
    addAssociations(associations, params, "ParentDeviceAssociationPaths",
                    "parent_device", "all_states");

    auto device = dev.device;

    // Always: Item.Port, associations, PortInfo / PortWidth with the polled
    // link speed and width, PCIeECC with the polled error counters
    auto associationsObject =
        std::make_shared<NsmPCIePort<AssociationDefinitionsInft>>(
            inventoryObjPath);
    associationsObject->invoke(pdiMethod(associations),
                               utils::getAssociations(associations));
    device->addDeviceSensors(associationsObject);

    device->addDeviceSensors(
        std::make_shared<NsmPCIePort<PortIntf>>(inventoryObjPath));

    if (healthValue)
    {
        auto healthObject =
            std::make_shared<NsmPCIePort<HealthIntf>>(inventoryObjPath);
        healthObject->invoke(pdiMethod(health), *healthValue);
        device->addDeviceSensors(healthObject);
    }

    if (linkStateValue || linkStatusValue)
    {
        auto portStateObject =
            std::make_shared<NsmPCIePort<PortStateIntf>>(inventoryObjPath);
        if (linkStateValue)
        {
            portStateObject->invoke(pdiMethod(linkState), *linkStateValue);
        }

        if (linkStatusValue)
        {
            portStateObject->invoke(pdiMethod(linkStatus), *linkStatusValue);
        }
        device->addDeviceSensors(portStateObject);
    }

    auto portInfoObject = NsmPCIePort<NsmPortInfoIntf>(inventoryObjPath);
    if (portTypeValue)
    {
        portInfoObject.invoke(pdiMethod(type), *portTypeValue);
    }

    if (portProtocolValue)
    {
        portInfoObject.invoke(pdiMethod(protocol), *portProtocolValue);
    }

    device->addSensor(std::make_shared<NsmPCIeLinkSpeed<NsmPortInfoIntf>>(
                          portInfoObject, 0, false),
                      PCIE_PORT_LINK_SPEED_PRIORITY);

    auto portPCIeEccObject = NsmPCIePort<PCIeEccIntf>(inventoryObjPath);
    for (auto group : {GROUP_ID_2, GROUP_ID_3, GROUP_ID_4})
    {
        device->addSensor(
            std::make_shared<NsmPCIeErrors>(portPCIeEccObject, 0, group),
            PCIE_PORT_ERRORS_PRIORITY);
    }

    co_return NSM_SUCCESS;
}

} // namespace nsm::features
