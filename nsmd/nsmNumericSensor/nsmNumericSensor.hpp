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

#pragma once

#include "nsmAsioInterface/nsmAsioSensorTypeInterface.hpp"
#include "nsmNumericSensorComposite.hpp"
#include "nsmSensor.hpp"

#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/Area/server.hpp>
#include <xyz/openbmc_project/Sensor/Description/server.hpp>
#include <xyz/openbmc_project/Sensor/PeakValue/server.hpp>
#include <xyz/openbmc_project/Sensor/Value/server.hpp>
#include <xyz/openbmc_project/State/Decorator/Availability/server.hpp>
#include <xyz/openbmc_project/State/Decorator/OperationalStatus/server.hpp>
#include <xyz/openbmc_project/Time/EpochTime/server.hpp>

#include <limits>
#include <memory>
#include <string_view>

namespace tal::nst
{
struct Definition; // nvidia-tal nst/types.hpp: a generated constant
}

namespace utils
{
struct Association;
}

namespace nsm
{
class NsmNumericSensorComposite;
class NsmNumericSensorDbusStatus;
class NsmThresholdEvaluator;
using SensorUnit = sdbusplus::xyz::openbmc_project::Sensor::server::Value::Unit;
using ValueIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Sensor::server::Value>;
// Sensor.Type publication is delegated to NsmAsioSensorTypeInterface
// (selective per-property Boost-ASIO registration).
using PeakValueIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Sensor::server::PeakValue>;
using DescriptionIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Sensor::server::Description>;
using AvailabilityIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::State::Decorator::server::Availability>;
using DecoratorAreaIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Inventory::Decorator::server::Area>;
using OperationalStatusIntf =
    sdbusplus::server::object_t<sdbusplus::xyz::openbmc_project::State::
                                    Decorator::server::OperationalStatus>;
using AssociationDefinitionsInft = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Association::server::Definitions>;
using TimestampIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Time::server::EpochTime>;

/** @class NsmNumericSensorValue
 *
 * Abstract class for Observers of Numeric sensor reading and timestamp.
 * If you want to observe a sensor reading (for example to compute total power
 * output), derive publically from this class and add it to the sensorValue
 * member data of Numeric sensor classes (NsmPower, NsmVoltage, etc).
 */
class NsmNumericSensorValue
{
  public:
    virtual ~NsmNumericSensorValue() = default;
    virtual void updateReading(double value, uint64_t timestamp = 0) = 0;

    /**
     * @brief Attach a threshold evaluator to this sensor value object, if
     * this concrete type supports one.
     *
     * No-op for observers that don't own D-Bus threshold interfaces (e.g.
     * NsmNumericSensorValueAggregate, NsmNumericSensorShmem). Overridden by
     * NsmNumericSensorDbusValue, the only type that actually attaches one.
     *
     * @param evaluator  Evaluator to attach. Only consumed (moved from) when
     * this returns true, so callers can keep trying other objects in an
     * aggregate on false.
     * @return true if the evaluator was attached, false otherwise.
     */
    virtual bool
        setThresholdEvaluator(std::unique_ptr<NsmThresholdEvaluator>& evaluator)
    {
        (void)evaluator;
        return false;
    }

    /**
     * @brief Hand this value object the two static NST facts of its sensor
     * (producer contract v3): the catalog definition and the device
     * the value belongs to. No-op for observers that do not feed nvidia-tal;
     * NsmNumericSensorShmem stores them and puts them on every record it
     * caches. nullptr definition: the value is not streamed.
     */
    virtual void setNstFacts(const tal::nst::Definition* definition,
                             const NsmDevice* device)
    {
        (void)definition;
        (void)device;
    }

    /**
     * @brief Tell this value object how often its sensor is polled, in
     * milliseconds (nsm::nst::periodMs()): the third NST fact, apart from
     * the two above because it can change after creation (an aggregator
     * moved to the priority loop takes its earlier sensors with it). No-op
     * for observers that do not feed nvidia-tal.
     */
    virtual void setNstPeriod(uint32_t periodMs)
    {
        (void)periodMs;
    }

    /**
     * @brief Deassert the threshold alarms of this sensor value object.
     *
     * No-op for observers without a threshold evaluator.
     *
     * @return true if at least one alarm was cleared.
     */
    virtual bool clearThresholdAlarms()
    {
        return false;
    }
};

class NsmNumericSensorDbusValue : public NsmNumericSensorValue
{
  public:
    NsmNumericSensorDbusValue(
        sdbusplus::bus_t& bus, const std::string& name,
        const std::string& sensor_type, const SensorUnit unit,
        const std::vector<utils::Association>& association,
        const std::string& physicalContext, const std::string* implementation,
        const double maxAllowableValue, const double maxValue,
        const double minValue, const std::string* readingBasis,
        const std::string* description);
    ~NsmNumericSensorDbusValue();
    void updateReading(double value, uint64_t timestamp = 0) override;
    bool canUpdate(const uint64_t& timestamp) const;

    static void calculateNextUpdateTimestamp(const uint64_t& timestamp,
                                             uint64_t& nextUpdateTimestamp);

    /**
     * @brief Attach a threshold evaluator to this sensor value object.
     *
     * The evaluator is called from updateReading() on every valid (non-NaN)
     * reading. Must be called at most once, after D-Bus threshold interfaces
     * are created by NsmThresholdFactory.
     */
    bool setThresholdEvaluator(
        std::unique_ptr<NsmThresholdEvaluator>& evaluator) override;

    /**
     * @brief Deassert the alarms of the attached threshold evaluator. The
     * Deasserted signals carry the current reading.
     */
    bool clearThresholdAlarms() override;

  private:
    uint64_t nextUpdateTimestamp = 0;
    double previousValue = std::numeric_limits<double>::quiet_NaN();
    ValueIntf valueIntf;
    AssociationDefinitionsInft associationDefinitionsIntf;
    DecoratorAreaIntf decoratorAreaIntf;
    // Created by NsmAsioSensorTypeInterface::create() iff implementation
    // and/or readingBasis is non-null; stays nullptr otherwise.
    std::unique_ptr<NsmAsioSensorTypeInterface> sensorTypeAsioIntf{};
    std::unique_ptr<DescriptionIntf> descriptionIntf{};
    // Functional is false while the reading is NaN, i.e. while the sensor
    // cannot be read.
    std::unique_ptr<NsmNumericSensorDbusStatus> status;
    // Threshold evaluator — null when no threshold interfaces are configured.
    // Attached by NsmThresholdFactory after the threshold D-Bus interfaces
    // are created. Evaluate() is called inline on every valid reading.
    std::unique_ptr<NsmThresholdEvaluator> thresholdEvaluator{};
};

class NsmNumericSensorDbusValueTimestamp : public NsmNumericSensorDbusValue
{
  public:
    NsmNumericSensorDbusValueTimestamp(
        sdbusplus::bus_t& bus, const std::string& name,
        const std::string& sensor_type, const SensorUnit unit,
        const std::vector<utils::Association>& association,
        const std::string& physicalContext, const std::string* implementation,
        const double maxAllowableValue, const double maxValue,
        const double minValue, const std::string* readingBasis,
        const std::string* description);
    void updateReading(double value, uint64_t timestamp) final;

  private:
    TimestampIntf timestampIntf;
};

class NsmNumericSensorDbusPeakValueTimestamp : public NsmNumericSensorValue
{
  public:
    NsmNumericSensorDbusPeakValueTimestamp(sdbusplus::bus_t& bus,
                                           const char* objectPath);

    void updateReading(double value, uint64_t timestamp = 0) final;

  private:
    PeakValueIntf peakValueIntf;
};

class NsmNumericSensorValueAggregate : public NsmNumericSensorValue
{
  public:
    template <typename... Args>
    NsmNumericSensorValueAggregate(Args&&... args)
    {
        (objects.emplace_back(std::forward<Args>(args)), ...);
    }

    void append(std::unique_ptr<NsmNumericSensorValue> elem);

    void updateReading(double value, uint64_t timestamp = 0) override;

    /** @brief Clear the threshold alarms of every object in the aggregate. */
    bool clearThresholdAlarms() override;

    /** @brief Forward the NST facts to every object in the aggregate. */
    void setNstFacts(const tal::nst::Definition* definition,
                     const NsmDevice* device) override;

    /** @brief Forward the NST period to every object in the aggregate. */
    void setNstPeriod(uint32_t periodMs) override;

    const std::vector<std::unique_ptr<NsmNumericSensorValue>>&
        getObjects() const
    {
        return objects;
    }

  private:
    std::vector<std::unique_ptr<NsmNumericSensorValue>> objects;
};

class NsmNumericSensor : public NsmSensor
{
  public:
    NsmNumericSensor(
        const std::string& name, const std::string& type, uint8_t sensorId,
        std::shared_ptr<NsmNumericSensorValueAggregate> sensorValue) :
        NsmSensor(name, type), sensorId(sensorId), sensorValue(sensorValue) {};

    std::shared_ptr<NsmNumericSensorValueAggregate> getSensorValueObject()
    {
        return sensorValue;
    }

    void handleOfflineState() override
    {
        if (sensorValue)
        {
            sensorValue->updateReading(
                std::numeric_limits<double>::quiet_NaN());
        }
    }

    bool clearThresholdAlarms() override
    {
        return sensorValue && sensorValue->clearThresholdAlarms();
    }

    virtual std::string getSensorType() = 0;
    // Override the update function
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;

  protected:
    uint8_t sensorId;
    std::shared_ptr<NsmNumericSensorValueAggregate> sensorValue;
};

class NsmNumericSensorStatus
{
  public:
    virtual ~NsmNumericSensorStatus() = default;
    virtual void updateStatus(bool available, bool functional) = 0;
};

class NsmNumericSensorDbusStatus : public NsmNumericSensorStatus
{
  public:
    NsmNumericSensorDbusStatus(sdbusplus::bus_t& bus, const std::string& name,
                               const std::string& sensor_type);
    void updateStatus(bool available, bool functional) final;

  private:
    AvailabilityIntf availabilityIntf;
    OperationalStatusIntf operationalStatusIntf;
};

class SMBusSensorBytesConverter
{
  public:
    virtual ~SMBusSensorBytesConverter() = default;
    virtual std::vector<uint8_t> convert(double val) = 0;
};

class SMBPBIPowerSMBusSensorBytesConverter : public SMBusSensorBytesConverter
{
  public:
    std::vector<uint8_t> convert(double val) final;
};

class SMBPBIEnergySMBusSensorBytesConverter : public SMBusSensorBytesConverter
{
  public:
    std::vector<uint8_t> convert(double val) final;
};

class SMBPBIVoltageSMBusSensorBytesConverter : public SMBusSensorBytesConverter
{
  public:
    std::vector<uint8_t> convert(double val) final;
};

class Uint64SMBusSensorBytesConverter : public SMBusSensorBytesConverter
{
  public:
    std::vector<uint8_t> convert(double val) final;
};

class SFxP24F8SMBusSensorBytesConverter : public SMBusSensorBytesConverter
{
  public:
    std::vector<uint8_t> convert(double val) final;
};

using SMBPBITempSMBusSensorBytesConverter = SFxP24F8SMBusSensorBytesConverter;

class NsmNumericSensorShmem : public NsmNumericSensorValue
{
  public:
    NsmNumericSensorShmem(
        const std::string& name, const std::string& sensor_type,
        const std::string& association,
        std::unique_ptr<SMBusSensorBytesConverter> smbusSensorBytesConverter);
    void updateReading(double value, uint64_t timestamp = 0) final;
    void setNstFacts(const tal::nst::Definition* definition,
                     const NsmDevice* device) final
    {
        this->definition = definition;
        this->device = device;
    }
    void setNstPeriod(uint32_t periodMs) final
    {
        this->periodMs = periodMs;
    }

  private:
    static const std::string valueInterface;
    static const std::string valueProperty;

    const std::string objPath;
    const std::string association;
    std::unique_ptr<SMBusSensorBytesConverter> smbusSensorBytesConverter;
    // NST facts (contract v3): put on every cached record; the identity
    // (the device position, NsmDevice::nstIdentity()) is taken from `device`
    // per call, so it is empty until the device is discovered.
    const tal::nst::Definition* definition = nullptr;
    const NsmDevice* device = nullptr;
    // how often the sensor is polled (setNstPeriod()); 0 until told
    uint32_t periodMs = 0;
};

/** @class NsmNumericSensorShmemPeakValue
 *
 *  Hands the peak value of a numeric sensor to nvidia-tal, for NST only:
 *  a record is cached when the sensor has a catalog row and the value is a
 *  reading. The record is keyed on the PeakValue property of the sensor
 *  object. Without a row nothing is cached.
 */
class NsmNumericSensorShmemPeakValue : public NsmNumericSensorValue
{
  public:
    explicit NsmNumericSensorShmemPeakValue(const std::string& objPath);
    void updateReading(double value, uint64_t timestamp = 0) final;
    void setNstFacts(const tal::nst::Definition* definition,
                     const NsmDevice* device) final
    {
        this->definition = definition;
        this->device = device;
    }

  private:
    const std::string objPath;
    const tal::nst::Definition* definition = nullptr;
    const NsmDevice* device = nullptr;
};

/** @class NsmNumericSensorCompositeChildValue
 *
 *  Class for composite value observers of Numeric sensor reading and timestamp.
 *  Whenever any senosr value is updated all the parents are notified of the
 *  change. With this class we do not have to worry about wether parent sensors
 *  are created or not.
 */
class NsmNumericSensorCompositeChildValue : public NsmNumericSensorValue
{
  public:
    NsmNumericSensorCompositeChildValue(
        const std::string& name, const std::string& sensorType,
        const std::vector<std::string>& parents);
    void updateReading(double value, uint64_t timestamp = 0) override;

  private:
    std::string name;
    std::string sensorType;
    std::vector<std::string> parents;
    std::vector<std::shared_ptr<NsmNumericSensorComposite>> sensorCache;
};
} // namespace nsm
