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

#pragma once

#include "nsmNumericSensor.hpp"
#include "nsmNumericSensorFactory.hpp"

#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/Control/Power/Cap/server.hpp>

#include <optional>
#include <string_view>

namespace nsm
{
using RecommendedPowerCapIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Control::Power::server::Cap>;
using RecommendedPowerAssociationIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Association::server::Definitions>;

constexpr uint8_t recommendedPowerLimitSensorId = 5;
constexpr uint8_t recommendedBasePowerSensorId = 6;
constexpr std::string_view computedPowerLimitsAssociation =
    "computed_power_limits";

/** @brief Control object leaf name of a recommended power sensor id, or
 * nullopt if the id is not a recommended power sensor.
 */
std::optional<std::string_view> recommendedPowerLeaf(uint8_t sensorId);

/** @class NsmRecommendedPowerCapValue
 *
 *  Publishes a recommended power reading in watts as the PowerCap of a
 *  Control.Power.Cap object, associated to its inventory object through
 *  computed_power_limits. INVALID_POWER_LIMIT marks an unavailable reading.
 */
class NsmRecommendedPowerCapValue : public NsmNumericSensorValue
{
  public:
    NsmRecommendedPowerCapValue(sdbusplus::bus::bus& bus,
                                const std::string& objPath,
                                const std::string& inventoryObjPath);

    void updateReading(double value, uint64_t timestamp = 0) override;
    void setNstFacts(const tal::nst::Definition* definition,
                     const NsmDevice* device) override
    {
        this->definition = definition;
        this->device = device;
    }

    uint32_t powerCap() const
    {
        return powerCapIntf->powerCap();
    }

    const std::string& objectPath() const
    {
        return objPath;
    }

  private:
    const std::string objPath;
    std::unique_ptr<RecommendedPowerCapIntf> powerCapIntf;
    std::unique_ptr<RecommendedPowerAssociationIntf> associationIntf;
    // Set only on NST builds; a value without a catalog row writes no
    // nvidia-tal record.
    const tal::nst::Definition* definition = nullptr;
    const NsmDevice* device = nullptr;
};

class NsmRecommendedPower : public NsmNumericSensor
{
  public:
    NsmRecommendedPower(sdbusplus::bus::bus& bus, const std::string& name,
                        const std::string& type, uint8_t sensorId,
                        const std::string& powerCapObjPath,
                        const std::string& inventoryObjPath);

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;

    std::string getSensorType() override
    {
        return "power";
    }
};

/** @brief Create the PowerCap sensor of an NSM_Power entry whose sensor id
 * is a recommended power sensor id and which carries a computed_power_limits
 * association to its inventory object.
 *
 * @return the sensor, or nullptr if the entry is a plain power sensor.
 */
std::shared_ptr<NsmNumericSensor>
    makeRecommendedPowerSensor(sdbusplus::bus::bus& bus,
                               const NumericSensorInfo& info);

} // namespace nsm
