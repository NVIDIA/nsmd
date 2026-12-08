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

#include "nsmPowerControl.hpp"

#include "dBusAsyncUtils.hpp"
#include "features/associations.hpp"
#include "nsmChassisFeatures.hpp"
#include "nsmd/nsmProcessor/nsmProcessor.hpp"
#include "sensorManager.hpp"

#include <phosphor-logging/lg2.hpp>

#include <cmath>
#include <optional>
#include <vector>

namespace nsm
{

NsmPowerControl::NsmPowerControl(
    sdbusplus::bus_t& bus, const std::string& name,
    const std::vector<utils::Association>& associations, std::string& type,
    const std::string& path, const std::string& physicalContext) :
    NsmObject(name, type), PowerCapIntf(bus, path.c_str()),
    ClearPowerCapIntf(bus, path.c_str())
{
    decoratorAreaIntf = std::make_unique<DecoratorAreaIntf>(bus, path.c_str());
    decoratorAreaIntf->physicalContext(
        sdbusplus::common::xyz::openbmc_project::inventory::decorator::Area::
            convertPhysicalContextTypeFromString(
                "xyz.openbmc_project.Inventory.Decorator.Area.PhysicalContextType." +
                physicalContext));
    // add all interfaces
    associationDefinitionsInft =
        std::make_unique<AssociationDefinitionsInft>(bus, path.c_str());
    powerModeIntf = std::make_unique<PowerModeIntf>(bus, path.c_str());
    powerModeIntf->powerMode(Mode::PowerMode::OEM);
    PowerCapIntf::powerCapEnable(true);
    // handle associations
    std::vector<std::tuple<std::string, std::string, std::string>>
        associations_list;
    for (const auto& association : associations)
    {
        associations_list.emplace_back(association.forward,
                                       association.backward,
                                       association.absolutePath);
    }
    associationDefinitionsInft->associations(associations_list);
    clearPowerCapAsyncIntf =
        std::make_unique<NsmChassisClearPowerCapAsyncIntf>(bus, path.c_str());
}

// customer set for power cap
requester::Coroutine NsmPowerControl::setPowerCap(
    const AsyncSetOperationValueType& value, AsyncOperationStatusType* status,
    [[maybe_unused]] std::shared_ptr<NsmDevice> device)
{
    const uint32_t* powerLimit = std::get_if<uint32_t>(&value);

    if (!powerLimit)
    {
        throw sdbusplus::error::xyz::openbmc_project::common::InvalidArgument{};
    }

    if (*powerLimit > maxPowerCapValue() || *powerLimit < minPowerCapValue())
    {
        *status = AsyncOperationStatusType::InvalidArgument;
        // coverity[missing_return]
        co_return NSM_SW_ERROR_COMMAND_FAIL;
    }

    SensorManager& manager = SensorManager::getInstance();

    auto size = manager.powerCapList.size();

    for (const auto& powerCapSensor : manager.powerCapList)
    {
        AsyncOperationStatusType deviceStatus{
            AsyncOperationStatusType::Success};

        co_await powerCapSensor->getPowerCapIntf()->setPowerCapOnDevice(
            *powerLimit / size, &deviceStatus);

        if (deviceStatus != AsyncOperationStatusType::Success)
        {
            *status = deviceStatus;
        }
    }
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

// called when individual gpu processor is updated
void NsmPowerControl::updatePowerCapValue(const std::string& childName,
                                          uint32_t value)
{
    powerCapChildValues[childName] = value;
    uint32_t totalValue = 0;

    for (const auto& pair : powerCapChildValues)
    {
        totalValue += pair.second;
    }
    // calling parent powercap to initialize the value on dbus
    PowerCapIntf::powerCap(totalValue);
    PowerCapIntf::powerCapEnable(true);
}

// custom get for maxPowerValue
uint32_t NsmPowerControl::maxPowerCapValue() const
{
    SensorManager& manager = SensorManager::getInstance();
    uint32_t valueTotal = 0;
    for (const auto& powerCapSensor : manager.maxPowerCapList)
    {
        valueTotal += powerCapSensor->getMaxPowerCapIntf()
                          ->PowerCapIntf::maxPowerCapValue();
    }
    return valueTotal;
}

// custom get fir minPowerValue
uint32_t NsmPowerControl::minPowerCapValue() const
{
    SensorManager& manager = SensorManager::getInstance();
    uint32_t valueTotal = 0;
    for (const auto& powerCapSensor : manager.minPowerCapList)
    {
        valueTotal += powerCapSensor->getMinPowerCapIntf()
                          ->PowerCapIntf::minPowerCapValue();
    }
    return valueTotal;
}

// custom get for defaultPowerCap
uint32_t NsmPowerControl::defaultPowerCap() const
{
    SensorManager& manager = SensorManager::getInstance();
    uint32_t valueTotal = 0;
    for (const auto& powerCapSensor : manager.defaultPowerCapList)
    {
        valueTotal += powerCapSensor->getDefaultPowerCapIntf()
                          ->PowerCapIntf::defaultPowerCap();
    }
    return valueTotal;
}

requester::Coroutine
    doClearPowerCap(std::shared_ptr<AsyncStatusIntf> statusInterface)
{
    AsyncOperationStatusType status{AsyncOperationStatusType::Success};

    SensorManager& manager = SensorManager::getInstance();

    for (const auto& powerCapSensor : manager.defaultPowerCapList)
    {
        AsyncOperationStatusType deviceStatus{
            AsyncOperationStatusType::Success};

        co_await powerCapSensor->getClearPowerCapAsyncIntf()
            ->clearPowerCapOnDevice(&deviceStatus);

        if (deviceStatus != AsyncOperationStatusType::Success)
        {
            status = deviceStatus;
        }
    }

    statusInterface->status(status);
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

int32_t NsmPowerControl::clearPowerCap()
{
    return 0;
}

sdbusplus::object_path NsmChassisClearPowerCapAsyncIntf::clearPowerCap()
{
    const auto [objectPath, statusInterface, valueInterface] =
        AsyncOperationManager::getInstance()->getNewStatusValueInterface();

    if (objectPath.empty())
    {
        throw sdbusplus::error::xyz::openbmc_project::common::Unavailable{};
    }

    doClearPowerCap(statusInterface).detach();

    return objectPath;
}

requester::Coroutine createControlGpuPower(SensorManager& manager,
                                           const std::string& interface,
                                           const std::string& objPath)
{
    auto& bus = utils::DBusHandler::getBus();
    auto allCurrentIfaceProperties = co_await utils::coGetAllDbusProperty(
        utils::entityManagerServiceStr, objPath.c_str(), interface.c_str());

    std::string name{};
    if (allCurrentIfaceProperties.count("Name"))
    {
        name = std::get<std::string>(allCurrentIfaceProperties.at("Name"));
    }

    uuid_t uuid{};
    if (allCurrentIfaceProperties.count("UUID"))
    {
        uuid = std::get<uuid_t>(allCurrentIfaceProperties.at("UUID"));
    }

    auto type = interface.substr(interface.find_last_of('.') + 1);

    std::vector<utils::Association> associations{};
    co_await utils::coGetAssociations(objPath, interface + ".Associations",
                                      associations);
    std::string physicalContext{};
    if (allCurrentIfaceProperties.count("PhysicalContext"))
    {
        physicalContext = std::get<std::string>(
            allCurrentIfaceProperties.at("PhysicalContext"));
    }

    auto nsmDevice = manager.getNsmDeviceFromStaticUUID(uuid);

    if (!nsmDevice)
    {
        // cannot found a nsmDevice for the sensor
        lg2::error(
            "The UUID of CreateFPGATotalGPUPower PDI matches no NsmDevice : UUID={UUID}, Name={NAME}, Type={TYPE}",
            "UUID", uuid, "NAME", name, "TYPE", type);
        // coverity[missing_return]
        co_return NSM_ERROR;
    }

    auto nsmFPGAControlTotalGPUPowerPath =
        "/xyz/openbmc_project/inventory/system/chassis/power/control/" + name;

    auto fpgaControlTotalGpuPower = std::make_shared<NsmPowerControl>(
        bus, name, associations, type, nsmFPGAControlTotalGPUPowerPath,
        physicalContext);
    nsmDevice->addDeviceSensors(fpgaControlTotalGpuPower);
    manager.objectPathToSensorMap[nsmFPGAControlTotalGPUPowerPath] =
        fpgaControlTotalGpuPower;

    AsyncOperationManager::getInstance()
        ->getDispatcher(nsmFPGAControlTotalGPUPowerPath)
        ->addAsyncSetOperation(
            fpgaControlTotalGpuPower->PowerCapIntf::interface, "PowerCap",
            AsyncSetOperationInfo{std::bind_front(&NsmPowerControl::setPowerCap,
                                                  fpgaControlTotalGpuPower),
                                  {},
                                  nsmDevice});
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

REGISTER_NSM_CREATION_FUNCTION(
    createControlGpuPower,
    "xyz.openbmc_project.Configuration.NSM_ControlTotalGPUPower")
} // namespace nsm

namespace nsm::features
{

requester::Coroutine createPowerControlFeature(SensorManager& manager,
                                               const DeviceContext& dev,
                                               const dbus::PropertyMap& params)
{
    if (!dev.device)
    {
        lg2::error("Power control of {NAME}: no NsmDevice", "NAME", dev.name);
        co_return NSM_ERROR;
    }

    auto name = std::get<std::string>(params.at("Name"));
    auto physicalContext =
        param<std::string>(params, "PhysicalContext").value_or("");

    std::vector<utils::Association> associations;
    // The controlled sensor, relative to sensorsBasePath
    addAssociations(associations, params, "SensorAssociationPaths", "sensor",
                    "control", sensorsBasePath);

    addAssociations(associations, params, "ChassisAssociationPaths", "chassis",
                    "power_controls");

    addAssociations(associations, params, "PrimaryChassisAssociationPaths",
                    "chassis", "primary_power_control");

    std::string type = "NSM_ControlTotalGPUPower";
    auto path = (controlBasePath / name).string();

    auto control = std::make_shared<NsmPowerControl>(
        utils::DBusHandler::getBus(), name, associations, type, path,
        physicalContext);
    dev.device->addDeviceSensors(control);
    manager.objectPathToSensorMap[path] = control;

    AsyncOperationManager::getInstance()
        ->getDispatcher(path)
        ->addAsyncSetOperation(
            control->PowerCapIntf::interface, "PowerCap",
            AsyncSetOperationInfo{
                std::bind_front(&NsmPowerControl::setPowerCap, control),
                {},
                dev.device});

    co_return NSM_SUCCESS;
}

} // namespace nsm::features
