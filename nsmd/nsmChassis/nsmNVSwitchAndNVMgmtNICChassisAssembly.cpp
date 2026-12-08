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

#include "nsmNVSwitchAndNVMgmtNICChassisAssembly.hpp"

#include "../../common/coroutine.hpp"
#include "../../common/utils.hpp"
#include "dBusAsyncUtils.hpp"
#include "nsmChassisFeatures.hpp"
#include "nsmDevice.hpp"
#include "nsmInventoryProperty.hpp"
#include "nsmObjectFactory.hpp"

#include <format>
#include <tuple>
#include <unordered_map>

namespace nsm
{

void createAssemblyAsset(std::shared_ptr<NsmDevice> device,
                         const std::string& chassisName,
                         const std::string& name, const std::string& baseType,
                         const dbus::PropertyMap& allCurrentIfaceProperties)
{
    std::string assemblyName =
        std::get<std::string>(allCurrentIfaceProperties.at("Name"));
    std::string vendor = MANUFACTURER_NVIDIA;
    auto assetObject = NsmNVSwitchAndNicChassisAssembly<NsmAssetIntf>(
        chassisName, name, baseType);
    assetObject.invoke(pdiMethod(name), assemblyName);
    assetObject.invoke(pdiMethod(manufacturer), vendor);
    auto partNumberSensor =
        std::make_shared<NsmInventoryProperty<NsmAssetIntf>>(
            assetObject, DEVICE_PART_NUMBER);
    auto serialNumberSensor =
        std::make_shared<NsmInventoryProperty<NsmAssetIntf>>(assetObject,
                                                             SERIAL_NUMBER);
    const auto modelProperty = getModelInventoryProperty(
        device->getDeviceType(), device->getDeviceRole());
    auto modelSensor = std::make_shared<NsmInventoryProperty<NsmAssetIntf>>(
        assetObject, modelProperty);
    auto buildDateSensor = std::make_shared<NsmInventoryProperty<NsmAssetIntf>>(
        assetObject, BUILD_DATE);
    device->addStaticSensor(partNumberSensor);
    device->addStaticSensor(serialNumberSensor);
    device->addStaticSensor(modelSensor);
    device->addStaticSensor(buildDateSensor);
}

void createPhysicalContext(std::shared_ptr<NsmDevice> device,
                           const std::string& chassisName,
                           const std::string& name, const std::string& baseType,
                           const dbus::PropertyMap& allCurrentIfaceProperties)
{
    std::string physicalContext =
        std::get<std::string>(allCurrentIfaceProperties.at("PhysicalContext"));
    auto physicalContextObject =
        std::make_shared<NsmNVSwitchAndNicChassisAssembly<AreaIntf>>(
            chassisName, name, baseType);
    physicalContextObject->invoke(
        pdiMethod(physicalContext),
        AreaIntf::convertPhysicalContextTypeFromString(physicalContext));
    device->addStaticSensor(physicalContextObject);
}

void createAssemblyHealth(std::shared_ptr<NsmDevice> device,
                          const std::string& chassisName,
                          const std::string& name, const std::string& baseType)
{
    std::string health = HEALTH_TYPE_OK;
    auto healthObject =
        std::make_shared<NsmNVSwitchAndNicChassisAssembly<HealthIntf>>(
            chassisName, name, baseType);
    healthObject->invoke(pdiMethod(health),
                         HealthIntf::convertHealthTypeFromString(health));
    device->addStaticSensor(healthObject);
}

void createLocationType(std::shared_ptr<NsmDevice> device,
                        const std::string& chassisName, const std::string& name,
                        const std::string& baseType,
                        const dbus::PropertyMap& allCurrentIfaceProperties)
{
    std::string locationType =
        std::get<std::string>(allCurrentIfaceProperties.at("LocationType"));
    auto locationObject =
        std::make_shared<NsmNVSwitchAndNicChassisAssembly<LocationIntf>>(
            chassisName, name, baseType);
    locationObject->invoke(
        pdiMethod(locationType),
        LocationIntf::convertLocationTypesFromString(locationType));
    device->addStaticSensor(locationObject);
}

requester::Coroutine createNsmChassisAssembly(SensorManager& manager,
                                              const std::string& interface,
                                              const std::string& objPath,
                                              const std::string baseType)
{
    std::string baseInterface = "xyz.openbmc_project.Configuration." + baseType;

    dbus::PropertyMap allBaseIfaceProperties;
    auto rc = co_await utils::coGetCachedBaseProperties(objPath, baseInterface,
                                                        allBaseIfaceProperties);
    if (rc != NSM_SUCCESS)
    {
        co_return rc;
    }
    auto allCurrentIfaceProperties = co_await utils::coGetAllDbusProperty(
        utils::entityManagerServiceStr, objPath.c_str(), interface.c_str());

    std::string name{};
    if (allBaseIfaceProperties.count("Name"))
    {
        name = std::get<std::string>(allBaseIfaceProperties.at("Name"));
    }
    std::string type{};
    if (allCurrentIfaceProperties.count("Type"))
    {
        type = std::get<std::string>(allCurrentIfaceProperties.at("Type"));
    }
    std::string chassisName{};
    if (allBaseIfaceProperties.count("ChassisName"))
    {
        chassisName =
            std::get<std::string>(allBaseIfaceProperties.at("ChassisName"));
    }
    uuid_t uuid{};
    if (allBaseIfaceProperties.count("UUID"))
    {
        uuid = std::get<uuid_t>(allBaseIfaceProperties.at("UUID"));
    }

    auto device = manager.getNsmDeviceFromStaticUUID(uuid);

    if (type == baseType)
    {
        lg2::debug("createNsmChassis: {NAME}, {TYPE}", "NAME", name.c_str(),
                   "TYPE", baseType.c_str());
        auto assemblyObject =
            std::make_shared<NsmNVSwitchAndNicChassisAssembly<AssemblyIntf>>(
                chassisName, name, baseType);
        device->addStaticSensor(assemblyObject);

        // add revision
        auto revisionObject = NsmNVSwitchAndNicChassisAssembly<RevisionIntf>(
            chassisName, name, baseType);
        auto versionSensor =
            std::make_shared<NsmInventoryProperty<RevisionIntf>>(
                revisionObject, INFO_ROM_VERSION);
        device->addStaticSensor(versionSensor);
    }
    else if (type == "NSM_Chassis_Attributes")
    {
        createAssemblyHealth(device, chassisName, name, baseType);
        createAssemblyAsset(device, chassisName, name, baseType,
                            allCurrentIfaceProperties);
        if (allCurrentIfaceProperties.count("PhysicalContext"))
        {
            createPhysicalContext(device, chassisName, name, baseType,
                                  allCurrentIfaceProperties);
        }
        if (allCurrentIfaceProperties.count("LocationType"))
        {
            createLocationType(device, chassisName, name, baseType,
                               allCurrentIfaceProperties);
        }
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

requester::Coroutine
    createNsmNVSwitchChassisAssembly(SensorManager& manager,
                                     const std::string& interface,
                                     const std::string& objPath)
{
    co_await createNsmChassisAssembly(manager, interface, objPath,
                                      "NSM_NVSwitch_ChassisAssembly");
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

std::vector<std::string> nvSwitchChassisAssemblyInterfaces{
    "xyz.openbmc_project.Configuration.NSM_NVSwitch_ChassisAssembly",
    "xyz.openbmc_project.Configuration.NSM_NVSwitch_ChassisAssembly.ChassisAttributes"};

REGISTER_NSM_CREATION_FUNCTION(createNsmNVSwitchChassisAssembly,
                               nvSwitchChassisAssemblyInterfaces)
} // namespace nsm

namespace nsm::features
{

namespace
{

uint8_t createNVSwitchAndNicChassisAssembly(const DeviceContext& dev,
                                            const dbus::PropertyMap& params,
                                            const std::string& baseType)
{
    if (!dev.device)
    {
        lg2::error("{TYPE} feature of {NAME}: no NsmDevice", "TYPE", baseType,
                   "NAME", dev.name);
        return NSM_SW_ERROR;
    }

    // Everything that can fail is checked before the index is taken, so a
    // failed assembly does not leave a gap or a partial object.
    for (const char* key : {"Name", "PhysicalContext", "LocationType"})
    {
        auto it = params.find(key);
        if (it != params.end() &&
            !std::holds_alternative<std::string>(it->second))
        {
            lg2::error("{TYPE} of {NAME}: {KEY} must be a string", "TYPE",
                       baseType, "NAME", dev.name, "KEY", key);
            return NSM_SW_ERROR_DATA;
        }
    }
    if (!params.contains("Name"))
    {
        lg2::error("{TYPE} of {NAME}: Name is required", "TYPE", baseType,
                   "NAME", dev.name);
        return NSM_SW_ERROR_DATA;
    }
    const bool hasArea = params.contains("PhysicalContext");
    if (hasArea)
    {
        std::ignore = AreaIntf::convertPhysicalContextTypeFromString(
            std::get<std::string>(params.at("PhysicalContext")));
    }
    const bool hasLocation = params.contains("LocationType");
    if (hasLocation)
    {
        std::ignore = LocationIntf::convertLocationTypesFromString(
            std::get<std::string>(params.at("LocationType")));
    }

    auto device = dev.device;
    const auto& chassisName = dev.name;
    const auto name = std::format("Assembly{}", dev.nextIndex("Assembly"));

    lg2::debug("createNsmChassis: {NAME}, {TYPE}", "NAME", name.c_str(), "TYPE",
               baseType.c_str());
    auto assemblyObject =
        std::make_shared<NsmNVSwitchAndNicChassisAssembly<AssemblyIntf>>(
            chassisName, name, baseType);
    device->addStaticSensor(assemblyObject);

    // add revision
    auto revisionObject = NsmNVSwitchAndNicChassisAssembly<RevisionIntf>(
        chassisName, name, baseType);
    auto versionSensor = std::make_shared<NsmInventoryProperty<RevisionIntf>>(
        revisionObject, INFO_ROM_VERSION);
    device->addStaticSensor(versionSensor);

    createAssemblyHealth(device, chassisName, name, baseType);
    createAssemblyAsset(device, chassisName, name, baseType, params);
    if (hasArea)
    {
        createPhysicalContext(device, chassisName, name, baseType, params);
    }
    if (hasLocation)
    {
        createLocationType(device, chassisName, name, baseType, params);
    }
    return NSM_SW_SUCCESS;
}

} // namespace

requester::Coroutine createNVLinkMgmtNicChassisAssemblyFeature(
    [[maybe_unused]] SensorManager& manager, const DeviceContext& dev,
    const dbus::PropertyMap& params)
{
    co_return createNVSwitchAndNicChassisAssembly(
        dev, params, "NSM_NVLinkMgmtNic_ChassisAssembly");
}

requester::Coroutine createNVSwitchChassisAssemblyFeature(
    [[maybe_unused]] SensorManager& manager, const DeviceContext& dev,
    const dbus::PropertyMap& params)
{
    co_return createNVSwitchAndNicChassisAssembly(
        dev, params, "NSM_NVSwitch_ChassisAssembly");
}

} // namespace nsm::features
