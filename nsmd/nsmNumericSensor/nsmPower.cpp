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

#include "config.h"

#include "nsmPower.hpp"

#include "platform-environmental.h"

#include "features/associations.hpp"
#include "globals.hpp"
#include "nsmDevice.hpp"
#include "nsmNumericSensorFactory.hpp"
#include "nsmNumericSensorFeatures.hpp"
#include "nsmObjectFactory.hpp"
#include "nsmPeakPower.hpp"
#include "nsmPowerAggregator.hpp"
#include "sensorManager.hpp"
#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>
#ifdef NVIDIA_SHMEM
#include <telemetry_mrd_producer.hpp>
#endif
namespace nsm
{
NsmPower::NsmPower(sdbusplus::bus_t& bus, const std::string& name,
                   const std::string& type, uint8_t sensorId,
                   uint8_t averagingInterval,
                   const std::vector<utils::Association>& association,
                   [[maybe_unused]] const std::string& chassis_association,
                   const std::string& physicalContext,
                   const std::string* implementation,
                   const double maxAllowableValue, const double maxValue,
                   const double minValue, const std::string* readingBasis,
                   const std::string* description) :
    NsmNumericSensor(
        name, type, sensorId,
        std::make_shared<NsmNumericSensorValueAggregate>(
#ifdef NVIDIA_SHMEM
            std::make_unique<NsmNumericSensorShmem>(
                name, getSensorType(), chassis_association,
                std::make_unique<SMBPBIPowerSMBusSensorBytesConverter>()),
#endif
            std::make_unique<NsmNumericSensorDbusValueTimestamp>(
                bus, name, getSensorType(), SensorUnit::Watts, association,
                physicalContext, implementation, maxAllowableValue, maxValue,
                minValue, readingBasis, description))),
    averagingInterval(averagingInterval)
{}

std::optional<std::vector<uint8_t>> NsmPower::genRequestMsg(eid_t eid,
                                                            uint8_t instanceId)
{
    std::vector<uint8_t> request(sizeof(nsm_msg_hdr) +
                                 sizeof(nsm_get_current_power_draw_req));
    auto requestPtr = reinterpret_cast<struct nsm_msg*>(request.data());
    auto rc = encode_get_current_power_draw_req(instanceId, sensorId,
                                                averagingInterval, requestPtr);
    if (rc)
    {
        lg2::debug("encode_get_current_power_draw_req failed. "
                   "eid={EID} rc={RC}",
                   "EID", eid, "RC", rc);
        return std::nullopt;
    }

    return request;
}

uint8_t NsmPower::handleResponseMsg(const struct nsm_msg* responseMsg,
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
    // unit of power is milliwatt in NSM Command Response and selected unit
    // in SensorValue PDI is Watts. Hence it is converted to Watts.
    auto value = rc == NSM_SW_SUCCESS && cc == NSM_SUCCESS
                     ? reading / 1000.0
                     : std::numeric_limits<double>::quiet_NaN();
    sensorValue->updateReading(value, utils::getCurrentSteadyClockTimestamp());

    return cc ? cc : rc;
}

class PowerSensorFactory : public NumericSensorBuilder
{
  public:
    std::shared_ptr<NsmNumericSensor>
        makeSensor([[maybe_unused]] const std::string& interface,
                   [[maybe_unused]] const std::string& objPath,
                   sdbusplus::bus_t& bus,
                   const NumericSensorInfo& info) override
    {
        auto averagingInterval = utils::DBusHandler().getDbusProperty<uint64_t>(
            objPath.c_str(), "AveragingInterval", interface.c_str());

        std::vector<std::string> candidateForList;
        try
        {
            candidateForList =
                utils::DBusHandler().getDbusProperty<std::vector<std::string>>(
                    objPath.c_str(), "CompositeNumericSensors",
                    interface.c_str());
        }
        catch (const sdbusplus::exception::SdBusError& e)
        {}

        auto sensor = std::make_shared<NsmPower>(
            bus, info.name, info.type, info.sensorId, averagingInterval,
            info.associations, info.chassis_association, info.physicalContext,
            info.implementation.get(), info.maxAllowableValue, info.maxValue,
            info.minValue, info.readingBasis.get(), info.description.get());

        if (!candidateForList.empty())
        {
            auto compositeChildValueSensor =
                std::make_unique<NsmNumericSensorCompositeChildValue>(
                    info.name, info.type, candidateForList);
            sensor->getSensorValueObject()->append(
                std::move(compositeChildValueSensor));
        }
        return sensor;
    };

    std::shared_ptr<NsmNumericAggregator>
        makeAggregator(const NumericSensorInfo& info) override
    {
        return std::make_shared<NsmPowerAggregator>(info.name, info.type,
                                                    info.priority, 0);
    };
};

} // namespace nsm

namespace nsm::features
{

requester::Coroutine createPowerFeature([[maybe_unused]] SensorManager& manager,
                                        const DeviceContext& dev,
                                        const dbus::PropertyMap& params)
{
    if (!dev.device)
    {
        lg2::error("Power feature of {NAME}: no NsmDevice", "NAME", dev.name);
        co_return NSM_ERROR;
    }

    auto featureInfo = NumericSensorFactory::makeFeatureSensorInfo(dev, params,
                                                                   "NSM_Power");
    if (!featureInfo)
    {
        co_return NSM_ERROR;
    }
    auto& info = *featureInfo;
    auto& bus = utils::DBusHandler::getBus();

    // Composite sensors this reading adds to, relative to sensorsBasePath
    std::vector<std::string> compositeSensors;
    for (const auto& relative :
         arrayParam<std::string>(params, "CompositeSensorPaths"))
    {
        if (auto target = associationTarget(relative, sensorsBasePath))
        {
            compositeSensors.push_back(*target);
            info.associations.push_back(
                {"total_power", "all_sensors", *target});
        }
    }

    auto sensor = std::make_shared<NsmPower>(
        bus, info.name, info.type, info.sensorId,
        param<uint64_t>(params, "AveragingInterval").value_or(0),
        info.associations, info.chassis_association, info.physicalContext,
        info.implementation.get(), info.maxAllowableValue, info.maxValue,
        info.minValue, info.readingBasis.get(), info.description.get());

    if (param<bool>(params, "CompositeNumericSensorsEnabled").value_or(false))
    {
        sensor->getSensorValueObject()->append(
            std::make_unique<NsmNumericSensorCompositeChildValue>(
                info.name, info.type,
                std::vector<std::string>{totalGpuPowerSensorPath.string()}));
    }

    if (!compositeSensors.empty())
    {
        sensor->getSensorValueObject()->append(
            std::make_unique<NsmNumericSensorCompositeChildValue>(
                info.name, info.type, compositeSensors));
    }

    lg2::info("Created NSM Sensor : UUID={UUID}, Name={NAME}, Type={TYPE}",
              "UUID", dev.staticUuid, "NAME", info.name, "TYPE", info.type);

    PowerSensorFactory builder;
    NumericSensorFactory::makeAggregatorAndAddSensor(
        &builder, info, sensor, dev.staticUuid, dev.device.get());

    if (param<bool>(params, "PeakValueEnabled").value_or(false))
    {
        NumericSensorInfo peakInfo{};
        peakInfo.name = info.name;
        peakInfo.type = info.type + "_PeakValue";
        peakInfo.sensorId =
            param<uint64_t>(params, "PeakValueSensorId").value_or(0);
        peakInfo.priority =
            param<bool>(params, "PeakValuePriority").value_or(false);
        peakInfo.aggregated =
            param<bool>(params, "PeakValueAggregated").value_or(false);

        auto peakSensor = std::make_shared<NsmPeakPower>(
            bus, peakInfo.name, peakInfo.type, peakInfo.sensorId,
            param<uint64_t>(params, "PeakValueAveragingInterval").value_or(0));
        lg2::info("Created NSM Sensor : UUID={UUID}, Name={NAME}, Type={TYPE}",
                  "UUID", dev.staticUuid, "NAME", peakInfo.name, "TYPE",
                  peakInfo.type);

        PeakPowerSensorBuilder peakBuilder;
        NumericSensorFactory::makeAggregatorAndAddSensor(
            &peakBuilder, peakInfo, peakSensor, dev.staticUuid,
            dev.device.get());
    }
    co_return NSM_SUCCESS;
}

} // namespace nsm::features
