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

#include "NVLinkManagementNICSWInventory.hpp"

#include "dBusAsyncUtils.hpp"
#include "features/associations.hpp"
#include "nsmAssetIntf.hpp"
#include "nsmFwSwInventoryFeatures.hpp"

#include <phosphor-logging/lg2.hpp>

#include <optional>
#include <vector>

namespace nsm
{
NsmSWInventoryDriverVersionAndStatus::NsmSWInventoryDriverVersionAndStatus(
    sdbusplus::bus_t& bus, const std::string& name,
    const std::vector<utils::Association>& associations,
    const std::string& type, const std::string& manufacturer) :
    NsmSensor(name, type)
{
    auto NVLinkManagementNICFWInvBasePath =
        std::string(sotwareInventoryBasePath) + "/" + name;

    lg2::info("NsmSWInventoryDriverVersionAndStatus: create sensor:{NAME}",
              "NAME", name.c_str());
    softwareVer_ = std::make_unique<SoftwareIntf>(
        bus, NVLinkManagementNICFWInvBasePath.c_str());
    operationalStatus_ = std::make_unique<OperationalStatusIntf>(
        bus, NVLinkManagementNICFWInvBasePath.c_str());
    // add all interfaces
    associationDef_ = std::make_unique<AssociationDefinitionsInft>(
        bus, NVLinkManagementNICFWInvBasePath.c_str());
    // handle associations
    std::vector<std::tuple<std::string, std::string, std::string>>
        associations_list;
    for (const auto& association : associations)
    {
        associations_list.emplace_back(association.forward,
                                       association.backward,
                                       association.absolutePath);
    }
    associationDef_->associations(associations_list);
    asset_ = std::make_unique<NsmAssetIntf>(
        bus, NVLinkManagementNICFWInvBasePath.c_str());
    asset_->manufacturer(manufacturer);
}

void NsmSWInventoryDriverVersionAndStatus::updateValue(
    enum8 driverState, std::string driverVersion)
{
    softwareVer_->version(driverVersion);
    switch (static_cast<int>(driverState))
    {
        case 2:
            operationalStatus_->functional(true);
            break;
        default:
            operationalStatus_->functional(false);
            break;
    }

    // to be consumed by unit tests
    driverState_ = driverState;
    driverVersion_ = driverVersion;
}

std::optional<std::vector<uint8_t>>
    NsmSWInventoryDriverVersionAndStatus::genRequestMsg(eid_t eid,
                                                        uint8_t instanceId)
{
    std::vector<uint8_t> request(sizeof(nsm_msg_hdr) + sizeof(nsm_common_req));
    auto requestPtr = reinterpret_cast<struct nsm_msg*>(request.data());
    auto rc = encode_get_driver_info_req(instanceId, requestPtr);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::debug("encode_get_driverVersion_req failed. eid={EID} rc={RC}",
                   "EID", eid, "RC", rc);
        return std::nullopt;
    }
    return request;
}

uint8_t NsmSWInventoryDriverVersionAndStatus::handleResponseMsg(
    const struct nsm_msg* responseMsg, size_t responseLen)
{
    uint8_t cc = NSM_ERROR;
    uint16_t reasonCode = ERR_NULL;
    enum8 driverState = 0;
    char driverVersion[MAX_VERSION_STRING_SIZE] = {0};

    auto rc = decode_get_driver_info_resp(responseMsg, responseLen, &cc,
                                          &reasonCode, &driverState,
                                          driverVersion);

    LG2_ERROR_FLT(
        "decode_get_driver_info_resp failure | reasonCode: {REASONCODE}, cc: {CC}, rc: {RC}",
        "REASONCODE", reasonCode, "CC", cc, "RC", rc);
    if (rc == NSM_SW_SUCCESS && cc == NSM_SUCCESS)
    {
        std::string version(driverVersion);
        updateValue(driverState, version);
    }

    return cc ? cc : rc;
}

requester::Coroutine
    createNsmNVLinkManagerDriverSensor(SensorManager& manager,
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
    bool priority{};
    if (allCurrentIfaceProperties.count("Priority"))
    {
        priority = std::get<bool>(allCurrentIfaceProperties.at("Priority"));
    }
    uuid_t uuid{};
    if (allCurrentIfaceProperties.count("UUID"))
    {
        uuid = std::get<uuid_t>(allCurrentIfaceProperties.at("UUID"));
    }
    std::string manufacturer{};
    if (allCurrentIfaceProperties.count("Manufacturer"))
    {
        manufacturer =
            std::get<std::string>(allCurrentIfaceProperties.at("Manufacturer"));
    }

    std::vector<utils::Association> associations{};
    co_await utils::coGetAssociations(objPath, interface + ".Associations",
                                      associations);
    auto type = interface.substr(interface.find_last_of('.') + 1);

    auto nsmDevice = manager.getNsmDeviceFromStaticUUID(uuid);
    if (!nsmDevice)
    {
        // cannot found a nsmDevice for the sensor
        lg2::error(
            "The UUID of NSM_NVLinkManagementSWInventory PDI matches no NsmDevice : UUID={UUID}, Name={NAME}, Type={TYPE}",
            "UUID", uuid, "NAME", name, "TYPE", type);
        // coverity[missing_return]
        co_return NSM_ERROR;
    }

    auto sensor = std::make_shared<NsmSWInventoryDriverVersionAndStatus>(
        bus, name, associations, type, manufacturer);

    nsmDevice->addSensor(sensor, priority);
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

REGISTER_NSM_CREATION_FUNCTION(
    createNsmNVLinkManagerDriverSensor,
    "xyz.openbmc_project.Configuration.NSM_NVLinkManagementSWInventory")

namespace features
{

requester::Coroutine createNVLinkManagementSWInventoryFeature(
    [[maybe_unused]] SensorManager& manager, const DeviceContext& dev,
    const dbus::PropertyMap& params)
{
    if (!dev.device)
    {
        lg2::error(
            "NVLinkManagementSWInventory feature of {NAME}: no NsmDevice",
            "NAME", dev.name);
        co_return NSM_ERROR;
    }

    auto name = param<std::string>(params, "Name").value_or("");

    std::vector<utils::Association> associations{};
    addAssociations(associations, params, "InventoryAssociationPaths",
                    "inventory", "software");

    if (param<bool>(params, "SoftwareVersionAssociationsEnabled")
            .value_or(false))
    {
        associations.push_back({"software_version", "updateable",
                                firmwareInventoryBasePath.string()});
    }

    auto sensor = std::make_shared<NsmSWInventoryDriverVersionAndStatus>(
        utils::DBusHandler::getBus(), name, associations,
        "NSM_NVLinkManagementSWInventory",
        param<std::string>(params, "Manufacturer").value_or(""));
    dev.device->addSensor(sensor,
                          param<bool>(params, "Priority").value_or(false));

    co_return NSM_SUCCESS;
}

} // namespace features

} // namespace nsm
