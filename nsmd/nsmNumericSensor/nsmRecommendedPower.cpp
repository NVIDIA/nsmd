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

#include "config.h"

#include "nsmRecommendedPower.hpp"

#include "platform-environmental.h"

#include "nsmDevice.hpp"
#include "utils.hpp"

#ifdef NVIDIA_SHMEM
#include "sharedMemCommon.hpp"
#endif

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <cmath>

namespace nsm
{
std::optional<std::string_view> recommendedPowerLeaf(uint8_t sensorId)
{
    switch (sensorId)
    {
        case recommendedPowerLimitSensorId:
            return "GPURecommendedPowerLimitWatts";
        case recommendedBasePowerSensorId:
            return "GPURecommendedBasePowerWatts";
        default:
            return std::nullopt;
    }
}

NsmRecommendedPowerCapValue::NsmRecommendedPowerCapValue(
    sdbusplus::bus::bus& bus, const std::string& objPath,
    const std::string& inventoryObjPath) :
    objPath(objPath),
    powerCapIntf(std::make_unique<RecommendedPowerCapIntf>(
        bus, objPath.c_str(), RecommendedPowerCapIntf::action::defer_emit)),
    associationIntf(std::make_unique<RecommendedPowerAssociationIntf>(
        bus, objPath.c_str(),
        RecommendedPowerAssociationIntf::action::defer_emit))
{
    powerCapIntf->powerCap(INVALID_POWER_LIMIT, true);
    associationIntf->associations(
        {{"", std::string(computedPowerLimitsAssociation), inventoryObjPath}},
        true);
    powerCapIntf->emit_object_added();
    associationIntf->emit_object_added();
}

void NsmRecommendedPowerCapValue::updateReading(double value,
                                                uint64_t /*timestamp*/)
{
    // value is in watts: the device reports milliwatts, and its invalid
    // marker INVALID_POWER_LIMIT has already been divided by 1000 too.
    const bool invalid = std::isnan(value) || value < 0 ||
                         value >= INVALID_POWER_LIMIT / 1000.0;
    const uint32_t cap = invalid ? INVALID_POWER_LIMIT
                                 : static_cast<uint32_t>(std::lround(value));
    powerCapIntf->powerCap(cap);

#ifdef NVIDIA_SHMEM
    if (!definition)
    {
        return;
    }
    // rc 1 keeps an unavailable reading off the NST stream.
    std::vector<uint8_t> smbusData{};
    nv::sensor_aggregation::DbusVariantType variant{cap};
    nsm_shmem_utils::SharedMemoryManager::cacheTALData(
        objPath, std::string(powerCapIntf->interface), "PowerCap", smbusData,
        variant, "", invalid ? 1 : 0, definition,
        device ? device->nstIdentity() : std::string_view{});
#endif
}

NsmRecommendedPower::NsmRecommendedPower(sdbusplus::bus::bus& bus,
                                         const std::string& name,
                                         const std::string& type,
                                         uint8_t sensorId,
                                         const std::string& powerCapObjPath,
                                         const std::string& inventoryObjPath) :
    NsmNumericSensor(name, type, sensorId,
                     std::make_shared<NsmNumericSensorValueAggregate>(
                         std::make_unique<NsmRecommendedPowerCapValue>(
                             bus, powerCapObjPath, inventoryObjPath)))
{}

std::optional<std::vector<uint8_t>>
    NsmRecommendedPower::genRequestMsg(eid_t eid, uint8_t instanceId)
{
    std::vector<uint8_t> request(sizeof(nsm_msg_hdr) +
                                 sizeof(nsm_get_current_power_draw_req));
    auto requestPtr = reinterpret_cast<struct nsm_msg*>(request.data());
    auto rc = encode_get_current_power_draw_req(instanceId, sensorId, 0,
                                                requestPtr);
    if (rc)
    {
        lg2::debug("encode_get_current_power_draw_req failed. "
                   "eid={EID} rc={RC}",
                   "EID", eid, "RC", rc);
        return std::nullopt;
    }

    return request;
}

uint8_t
    NsmRecommendedPower::handleResponseMsg(const struct nsm_msg* responseMsg,
                                           size_t responseLen)
{
    uint8_t cc = NSM_SUCCESS;
    uint16_t reasonCode = ERR_NULL;
    uint32_t reading = 0;

    auto rc = decode_get_current_power_draw_resp(responseMsg, responseLen, &cc,
                                                 &reasonCode, &reading);

    LG2_ERROR_FLT(
        "decode_get_current_power_draw_resp failure | reasonCode: {REASONCODE}, cc: {CC}, rc: {RC}",
        "REASONCODE", reasonCode, "CC", cc, "RC", rc);
    // unit of power is milliwatt in NSM Command Response and PowerCap is in
    // Watts.
    auto value = rc == NSM_SW_SUCCESS && cc == NSM_SUCCESS &&
                         reading != INVALID_POWER_LIMIT
                     ? reading / 1000.0
                     : std::numeric_limits<double>::quiet_NaN();
    sensorValue->updateReading(value, utils::getCurrentSteadyClockTimestamp());

    return cc ? cc : rc;
}

std::shared_ptr<NsmNumericSensor>
    makeRecommendedPowerSensor(sdbusplus::bus::bus& bus,
                               const NumericSensorInfo& info)
{
    auto leaf = recommendedPowerLeaf(info.sensorId);
    if (!leaf)
    {
        return nullptr;
    }

    auto it = std::find_if(info.associations.begin(), info.associations.end(),
                           [](const utils::Association& association) {
        return association.backward == computedPowerLimitsAssociation &&
               !association.absolutePath.empty();
    });
    if (it == info.associations.end())
    {
        lg2::warning(
            "NSM_Power sensor {NAME} with SensorId {ID} has no {ASSOC} association, creating it as a power sensor",
            "NAME", info.name, "ID", info.sensorId, "ASSOC",
            std::string(computedPowerLimitsAssociation));
        return nullptr;
    }

    const auto& inventoryObjPath = it->absolutePath;
    const auto deviceName =
        inventoryObjPath.substr(inventoryObjPath.find_last_of('/') + 1);
    const auto powerCapObjPath = "/xyz/openbmc_project/control/" + deviceName +
                                 "/" + std::string(*leaf);

    return std::make_shared<NsmRecommendedPower>(bus, info.name, info.type,
                                                 info.sensorId, powerCapObjPath,
                                                 inventoryObjPath);
}

} // namespace nsm
