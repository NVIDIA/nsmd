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

#include "nsmNumericSensor.hpp"

#include "nsmThresholdEvaluator.hpp"
#include "sensorManager.hpp"
#include "utils.hpp"

#include <endian.h>
#ifdef NVIDIA_SHMEM
#include "sharedMemCommon.hpp"

#include <tal.hpp>

#include <cmath>
#endif
namespace nsm
{
#ifdef NVIDIA_SHMEM
const std::string NsmNumericSensorShmem::valueInterface{
    "xyz.openbmc_project.Sensor.Value"};
const std::string NsmNumericSensorShmem::valueProperty{"Value"};
#endif

using namespace std::string_literals;

NsmNumericSensorDbusValue::NsmNumericSensorDbusValue(
    sdbusplus::bus_t& bus, const std::string& name,
    const std::string& sensor_type, const SensorUnit unit,
    const std::vector<utils::Association>& associations,
    const std::string& physicalContext, const std::string* implementation,
    const double maxAllowableValue, const double maxValue,
    const double minValue, const std::string* readingBasis,
    const std::string* description) :
    valueIntf(
        bus,
        ("/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name).c_str()),
    associationDefinitionsIntf(
        bus,
        ("/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name).c_str()),
    decoratorAreaIntf(
        bus,
        ("/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name).c_str()),
    status(std::make_unique<NsmNumericSensorDbusStatus>(bus, name, sensor_type))
{
    valueIntf.unit(unit);
    valueIntf.maxAllowableValue(maxAllowableValue);
    valueIntf.maxValue(maxValue);
    valueIntf.minValue(minValue);
    decoratorAreaIntf.physicalContext(
        sdbusplus::common::xyz::openbmc_project::inventory::decorator::Area::
            convertPhysicalContextTypeFromString(
                "xyz.openbmc_project.Inventory.Decorator.Area.PhysicalContextType." +
                physicalContext));

    // Selective Sensor.Type publication; nullptr if both args are null.
    sensorTypeAsioIntf = NsmAsioSensorTypeInterface::create(
        SensorManager::getInstance().getObjServer(),
        "/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name,
        implementation, readingBasis);

    if (description)
    {
        descriptionIntf = std::make_unique<DescriptionIntf>(
            bus, ("/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name)
                     .c_str());

        descriptionIntf->description(*description);
    }

    std::vector<std::tuple<std::string, std::string, std::string>>
        associations_list;
    for (const auto& association : associations)
    {
        associations_list.emplace_back(association.forward,
                                       association.backward,
                                       association.absolutePath);
    }
    associationDefinitionsIntf.associations(associations_list);

    valueIntf.value(previousValue);
}

NsmNumericSensorDbusValue::~NsmNumericSensorDbusValue() = default;

void NsmNumericSensorDbusValue::updateReading(double value, uint64_t timestamp)
{
    if (previousValue != value)
    {
        valueIntf.value(value);
        previousValue = value;
    }

    status->updateStatus(true, !std::isnan(value));

    if (std::isnan(value))
    {
        // NaN is written using the HMC wall clock but valid readings use the
        // NSM device clock. Resetting to 0 ensures the next valid update
        // always passes canUpdate regardless of which timebase it uses.
        // Alarm state is intentionally frozen at its last value: alarm
        // de-assertion during transient device outages would generate
        // spurious events. Alarms are cleared only when the device goes
        // offline (NsmDevice::updateSensorsForOffline()).
        nextUpdateTimestamp = 0;
        return;
    }

    if (thresholdEvaluator)
    {
        // Pre-conditions satisfied: value is valid (not NaN), which implies
        // the sensor is available and functional — the polling path writes
        // NaN on any MCTP error or sensor-unavailable condition.
        thresholdEvaluator->evaluate(value);
    }

    calculateNextUpdateTimestamp(timestamp, nextUpdateTimestamp);
}

bool NsmNumericSensorDbusValue::setThresholdEvaluator(
    std::unique_ptr<NsmThresholdEvaluator>& evaluator)
{
    thresholdEvaluator = std::move(evaluator);
    return true;
}

bool NsmNumericSensorDbusValue::clearThresholdAlarms()
{
    return thresholdEvaluator &&
           thresholdEvaluator->clearAlarms(valueIntf.value());
}
bool NsmNumericSensorDbusValue::canUpdate(const uint64_t& timestamp) const
{
    return timestamp >= nextUpdateTimestamp || nextUpdateTimestamp == 0;
}

void NsmNumericSensorDbusValue::calculateNextUpdateTimestamp(
    const uint64_t& timestamp, uint64_t& nextUpdateTimestamp)
{
    if (nextUpdateTimestamp == 0)
    {
        nextUpdateTimestamp = timestamp + 1000;
        return;
    }
    int64_t elapsedSec =
        static_cast<int64_t>((timestamp - nextUpdateTimestamp) / 1000);

    // Keep at least 1Hz
    // Wherever performance and staleness is concerned shared memory is
    // preferred over dbus. Unecessary faster updates on dbus lead to
    // performance hit
    nextUpdateTimestamp += 1000 * std::max<int64_t>(1, elapsedSec);
}

NsmNumericSensorDbusValueTimestamp::NsmNumericSensorDbusValueTimestamp(
    sdbusplus::bus_t& bus, const std::string& name,
    const std::string& sensor_type, const SensorUnit unit,
    const std::vector<utils::Association>& association,
    const std::string& physicalContext, const std::string* implementation,
    const double maxAllowableValue, const double maxValue,
    const double minValue, const std::string* readingBasis,
    const std::string* description) :
    NsmNumericSensorDbusValue(bus, name, sensor_type, unit, association,
                              physicalContext, implementation,
                              maxAllowableValue, maxValue, minValue,
                              readingBasis, description),
    timestampIntf(
        bus,
        ("/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name).c_str())
{}

void NsmNumericSensorDbusValueTimestamp::updateReading(double value,
                                                       uint64_t timestamp)
{
    // Stamp ReadingTime with the wall-clock time at publish. `timestamp` is a
    // monotonic value used only for pacing; publishing it renders as 1970.
    timestampIntf.elapsed(utils::getReadingTimestamp());
    NsmNumericSensorDbusValue::updateReading(value, timestamp);
}

NsmNumericSensorDbusPeakValueTimestamp::NsmNumericSensorDbusPeakValueTimestamp(
    sdbusplus::bus_t& bus, const char* objectPath) :
    peakValueIntf(bus, objectPath)
{}

void NsmNumericSensorDbusPeakValueTimestamp::updateReading(
    double value, [[maybe_unused]] uint64_t timestamp)
{
    // PeakReadingTime (Sensor.PeakValue.Timestamp) is epoch time, so stamp it
    // with the wall-clock time at publish. The monotonic `timestamp` argument
    // is not used here; publishing it would render as 1970.
    peakValueIntf.peakValue(value);
    peakValueIntf.timestamp(utils::getReadingTimestamp());
}

void NsmNumericSensorValueAggregate::append(
    std::unique_ptr<NsmNumericSensorValue> elem)
{
    objects.push_back(std::move(elem));
}

bool NsmNumericSensorValueAggregate::clearThresholdAlarms()
{
    bool cleared = false;
    for (const auto& elem : objects)
    {
        cleared |= elem->clearThresholdAlarms();
    }
    return cleared;
}

void NsmNumericSensorValueAggregate::setNstFacts(
    const tal::nst::Definition* definition, const NsmDevice* device)
{
    for (const auto& elem : objects)
    {
        elem->setNstFacts(definition, device);
    }
}

void NsmNumericSensorValueAggregate::setNstPeriod(uint32_t periodMs)
{
    for (const auto& elem : objects)
    {
        elem->setNstPeriod(periodMs);
    }
}

void NsmNumericSensorValueAggregate::updateReading(double value,
                                                   uint64_t timestamp)
{
    timestamp = timestamp > 0 ? timestamp
                              : utils::getCurrentSteadyClockTimestamp();
    for (const auto& elem : objects)
    {
        if (auto* dbusValue =
                dynamic_cast<NsmNumericSensorDbusValue*>(elem.get());
            dbusValue && !dbusValue->canUpdate(timestamp))
        {
            continue;
        }
        elem->updateReading(value, timestamp);
    }
}

NsmNumericSensorDbusStatus::NsmNumericSensorDbusStatus(
    sdbusplus::bus_t& bus, const std::string& name,
    const std::string& sensor_type) :
    availabilityIntf(
        bus,
        ("/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name).c_str()),
    operationalStatusIntf(
        bus,
        ("/xyz/openbmc_project/sensors/"s + sensor_type + '/' + name).c_str())
{
    availabilityIntf.available(true);
    operationalStatusIntf.functional(true);
}

void NsmNumericSensorDbusStatus::updateStatus(bool available, bool functional)
{
    availabilityIntf.available(available);
    operationalStatusIntf.functional(functional);
}

std::vector<uint8_t> SMBPBIPowerSMBusSensorBytesConverter::convert(double val)
{
    std::vector<uint8_t> data(4);
    // unit of power is milliwatt in SMBus Sensors and selected unit
    // in SensorValue PDI is Watts. Hence it is converted to milliwatts.
    auto smbusVal = static_cast<uint32_t>(val * 1000.0);
    smbusVal = htole32(smbusVal);
    std::memcpy(data.data(), &smbusVal, 4);

    return data;
}

std::vector<uint8_t> SMBPBIEnergySMBusSensorBytesConverter::convert(double val)
{
    std::vector<uint8_t> data(sizeof(uint64_t));
    // unit of energy is millijoules in SMBus Sensors and selected unit
    // in SensorValue PDI is Joules. Hence it is converted to millijoules.
    auto smbusVal = static_cast<uint64_t>(val * 1000.0);
    smbusVal = htole64(smbusVal);
    std::memcpy(data.data(), &smbusVal, data.size());

    return data;
}

std::vector<uint8_t> SMBPBIVoltageSMBusSensorBytesConverter::convert(double val)
{
    const double millivolts = val * 1000.0;
    // Casting NaN or an out-of-range value to uint32_t is undefined; publish
    // the all-0xFF tombstone that TAL uses for an unavailable reading instead.
    if (!(millivolts >= 0.0 &&
          millivolts <=
              static_cast<double>(std::numeric_limits<uint32_t>::max())))
    {
        return std::vector<uint8_t>(sizeof(uint32_t), 0xFF);
    }
    std::vector<uint8_t> data(sizeof(uint32_t));
    auto smbusVal = static_cast<uint32_t>(millivolts);
    smbusVal = htole32(smbusVal);
    std::memcpy(data.data(), &smbusVal, data.size());

    return data;
}

std::vector<uint8_t> SFxP24F8SMBusSensorBytesConverter::convert(double val)
{
    std::vector<uint8_t> data(4);
    auto smbusVal = static_cast<int32_t>(val * (1 << 8));
    smbusVal = htole32(smbusVal);
    std::memcpy(data.data(), &smbusVal, 4);

    return data;
}

std::vector<uint8_t> Uint64SMBusSensorBytesConverter::convert(double val)
{
    std::vector<uint8_t> data(8);
    auto smbusVal = static_cast<uint64_t>(val);
    smbusVal = htole64(smbusVal);
    std::memcpy(data.data(), &smbusVal, 8);

    return data;
}

#ifdef NVIDIA_SHMEM
NsmNumericSensorShmem::NsmNumericSensorShmem(
    const std::string& name, const std::string& sensor_type,
    const std::string& association,
    std::unique_ptr<SMBusSensorBytesConverter> smbusSensorBytesConverter) :
    objPath("/xyz/openbmc_project/sensors/" + sensor_type + '/' + name),
    association(association),
    smbusSensorBytesConverter(std::move(smbusSensorBytesConverter))
{
    updateReading(std::numeric_limits<double>::quiet_NaN());
}

void NsmNumericSensorShmem::updateReading(double value, uint64_t /*timestamp*/)
{
    nv::sensor_aggregation::DbusVariantType valueVariant{value};

    std::vector<uint8_t> smbusData = smbusSensorBytesConverter->convert(value);

    uint8_t rc = std::isnan(value) ? 1 : 0;
    // NST facts ride on the record (contract v3). The identity is the
    // device's position text (nstIdentity(): a buffer that never changes,
    // empty before MCTP discovery), taken per call so the record of an
    // undiscovered device stays identity-less and is dropped by the module.
    nsm_shmem_utils::SharedMemoryManager::cacheTALData(
        objPath, valueInterface, valueProperty, smbusData, valueVariant,
        association, rc, definition,
        device ? device->nstIdentity() : std::string_view{}, periodMs);
}

NsmNumericSensorShmemPeakValue::NsmNumericSensorShmemPeakValue(
    const std::string& objPath) : objPath(objPath)
{}

void NsmNumericSensorShmemPeakValue::updateReading(double value,
                                                   uint64_t /*timestamp*/)
{
    // The peak value is handed over for NST only: without a catalog row, or
    // without a reading, no record is cached.
    if (!definition || !device || std::isnan(value))
    {
        return;
    }
    nv::sensor_aggregation::DbusVariantType valueVariant{value};
    std::vector<uint8_t> smbusData = {};
    nsm_shmem_utils::SharedMemoryManager::cacheTALData(
        objPath, PeakValueIntf::interface, "PeakValue", smbusData, valueVariant,
        "", 0, definition, device->nstIdentity());
}
#endif

NsmNumericSensorCompositeChildValue::NsmNumericSensorCompositeChildValue(
    const std::string& name, const std::string& sensorType,
    const std::vector<std::string>& parents) :
    name(name), sensorType(sensorType), parents(parents)
{}

void NsmNumericSensorCompositeChildValue::updateReading(double value,
                                                        uint64_t /*timestamp*/)
{
    SensorManager& manager = SensorManager::getInstance();

    // Iterate through the parents vector to check if it corresponding sensor is
    // created. when all sensors are cached parents container wil be empty
    for (auto it = parents.begin(); it != parents.end();)
    {
        auto sensorIt = manager.objectPathToSensorMap.find(*it);
        if (sensorIt != manager.objectPathToSensorMap.end())
        {
            auto sensor = sensorIt->second;
            if (sensor)
            {
                sensorCache.emplace_back(
                    std::dynamic_pointer_cast<NsmNumericSensorComposite>(
                        sensor));
                it = parents.erase(it);
                continue;
            }
        }
        ++it;
    }

    // update each cached sensor
    for (const auto& sensor : sensorCache)
    {
        sensor->updateCompositeReading(name, value);
    }
}

requester::Coroutine
    NsmNumericSensor::update(std::shared_ptr<NsmDevice> nsmDevice)
{
    auto requestMsg = genRequestMsg(nsmDevice->getEid(), 0);
    if (!requestMsg.has_value())
    {
        lg2::error(
            "NsmNumericSensorComposite::update: genRequestMsg failed, name={NAME}, eid={EID}",
            "NAME", getName(), "EID", nsmDevice->getEid());
        co_return NSM_SW_ERROR;
    }

#ifdef LTTNG_TRACING
    lttng_ust_tracepoint(nsmd, sensor_polling_request_generated,
                         nsmDevice->getEid(), requestMsg.value().data(),
                         this->getName().c_str());
#endif

    std::shared_ptr<const nsm_msg> responseMsg;
    size_t responseLen = 0;
    auto rc = co_await nsmDevice->sensorIO(nsmDevice->getEid(), *requestMsg,
                                           responseMsg, responseLen, false);
    if (!rc && !responseMsg)
    {
        lg2::error(
            "NsmNumericSensor::update: null response after successful sensorIO, name={NAME}, eid={EID}, rc={RC}",
            "NAME", getName(), "EID", nsmDevice->getEid(), "RC", rc);
        rc = NSM_SW_ERROR_NULL;
    }

    if (rc)
    {
        for (const auto& sensor : sensorValue->getObjects())
        {
            sensor->updateReading(std::numeric_limits<double>::quiet_NaN());
        }

        co_return rc;
    }

    rc = handleResponseMsg(responseMsg.get(), responseLen);

#ifdef LTTNG_TRACING
    lttng_ust_tracepoint(nsmd, dbus_sensor_reading_updated, nsmDevice->getEid(),
                         responseMsg.get(), this->getName().c_str());
#endif

    co_return rc;
}
} // namespace nsm
