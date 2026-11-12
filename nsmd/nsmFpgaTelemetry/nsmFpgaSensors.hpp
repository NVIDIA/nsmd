// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

#pragma once

#include "fpga/fpga-tables.h"

#include "nsmDbusIfaceOverride/nsmAssetIntf.hpp"
#include "nsmFpgaController.hpp"
#include "nsmFpgaPort.hpp"
#include "nsmFpgaStatus.hpp"
#include "nsmNumericSensor/nsmNumericSensor.hpp"
#include "nsmObject.hpp"
#include "nsmObjectFactory.hpp"
#include "nsmPort/nsmPort.hpp"
#include "utils.hpp"

#include <com/nvidia/OpticalLaneStatus/server.hpp>
#include <sdbusplus/asio/object_server.hpp>
#include <sdbusplus/server/object.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/Revision/server.hpp>
#include <xyz/openbmc_project/State/Decorator/PowerState/server.hpp>

#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace nsm
{

// Interfaces nsmd has no alias for yet, the rest come from the nsmd headers
using FpgaRevisionIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Inventory::Decorator::server::Revision>;
using FpgaLaneStatusIntf = sdbusplus::server::object_t<
    sdbusplus::server::com::nvidia::OpticalLaneStatus>;
using FpgaPowerStateIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::State::Decorator::server::PowerState>;

// Identity of one NSM_FpgaTelemetry entry; the rule decides the output
struct FpgaSensorInfo
{
    std::string name;
    std::string type;
    std::string objectPath;
    std::string chassisAssociation;
    std::string physicalContext;
    const nsm_fpga_rule* rule = nullptr;
    std::vector<utils::Association> associations;
    // How often the group holding this item is read (RefreshIntervalMs)
    uint64_t refreshIntervalUsec = RR_REFRESH_LIMIT_IN_USEC;
    // Fitted shunt for a per-milliohm rule (ShuntMicroOhms), zero if none
    uint64_t shuntMicroOhms = 0;
    // Also publish the state as a PowerState word (PowerState EM flag)
    bool powerState = false;
    // A link item: the Port property it feeds and the port's type and
    // protocol (PortProperty, PortType and PortProtocol EM entries)
    std::string portProperty;
    std::string portType;
    std::string portProtocol;
    // Interfaces published by name on the object path (Interfaces EM entry)
    std::vector<std::string> interfaces;
    // Static property values of those interfaces (InterfaceProperties EM entry)
    std::map<std::string, std::vector<std::pair<std::string, dbus::Value>>>
        interfaceProperties;
    // Property a numeric item feeds in place of a sensor (ValueProperty)
    std::string valueProperty;
    // Redfish reading range of a numeric sensor (MaxValue, MinValue)
    std::optional<double> maxValue;
    std::optional<double> minValue;
};

// One generic FPGA telemetry sensor; the rule picks the output: a state object
// (OperationalStatus and Health), a numeric Sensor.Value, identity text on
// Asset, a per-lane vector, or one property of a Port object. Items may share
// one object path, so the interfaces several items publish on are shared by
// path.
class NsmFpgaSensor : public NsmObject
{
  public:
    NsmFpgaSensor(sdbusplus::bus_t& bus, const FpgaSensorInfo& info,
                  std::shared_ptr<NsmFpgaStatus> status,
                  std::shared_ptr<NsmFpgaController> controller);

    // Standalone read: one episode for this item alone
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;
    // Read inside the group's round that started at roundStartUsec
    requester::Coroutine updateInRound(std::shared_ptr<NsmDevice> nsmDevice,
                                       uint64_t roundStartUsec);

    // Decode a state word through the rule's state map and publish it
    void publish(uint32_t value);
    // OperationalStatus and Health from the map's state and health codes
    void publishState(uint8_t state, uint8_t health);
    // The group's setup check ended the round: publish its state
    void publishGroupState(uint8_t state, uint8_t health);
    // No valid reading this round: numeric NaN, state UnavailableOffline,
    // identity text and vectors empty
    void markUnavailable();

    const nsm_fpga_rule* getRule() const
    {
        return rule;
    }
    bool hasReading() const
    {
        return haveReading;
    }
    uint32_t lastRaw() const
    {
        return raw;
    }
    uint64_t refreshIntervalUsec() const
    {
        return refreshInterval;
    }
    // ValueProperty that publishes a frequency as the processor OperatingSpeed
    static constexpr auto operatingSpeedProperty = "OperatingSpeed";
    // OperatingSpeed in MHz of a frequency in Hz, the type maximum when unknown
    static uint32_t operatingSpeedMHz(double hertz);
    // Sensor type of a numeric rule published as a Metric.Value in seconds
    static constexpr auto timeSensorType = "time";
    // Metric.Value reading of a time item, NaN without one
    double metricReading() const
    {
        return metricValue;
    }
    // Sensor.Value object of a numeric rule, null for other kinds
    std::shared_ptr<NsmNumericSensorValueAggregate> valueObject() const
    {
        return sensorValue;
    }
    // Due inside its group's round: never read, or its own interval ago
    bool isDue(uint64_t nowUsec) const
    {
        return lastReadUsec == 0 || nowUsec - lastReadUsec > refreshInterval;
    }

    // Sensor.Value unit for a sensor type; nullopt if unsupported
    static std::optional<SensorUnit>
        unitForSensorType(const std::string& sensorType);
    // Value of the captured bytes under the rule's numeric spec, nullopt
    // when the field does not fit, is not finite or is out of range
    static std::optional<double> decode(const nsm_fpga_rule& rule,
                                        std::span<const uint8_t> capture,
                                        std::span<const uint8_t> group = {},
                                        uint64_t shuntMicroOhms = 0);

  private:
    // Publish the outcome of a read and log once per change
    int finish(int rc, uint32_t value);
    // Decode the capture for the rule's kind and publish, false when it
    // does not decode
    bool publishCapture(uint32_t value);
    // Publish the elements of an ARRAY rule on its vector property
    void publishArray(const std::vector<double>& elements);
    // Blank every identity field the rule names
    void clearIdentity();

    const nsm_fpga_rule* rule;
    std::string objectPath;
    std::shared_ptr<NsmFpgaStatus> status;
    std::shared_ptr<NsmFpgaController> controller;
    bool haveReading = false;
    // Sensor.Value already holds NaN
    bool nanPublished = false;
    uint32_t raw = 0;
    // Outcome of the last read; unset until the first one
    std::optional<bool> lastReadOk;
    // Start of the last round that read the item; zero until the first one
    uint64_t lastReadUsec = 0;
    const uint64_t refreshInterval;
    const uint64_t shuntMicroOhms;
    // State output, built for a state rule
    std::unique_ptr<FpgaOperationalStatusIntf> operationalStatusIntf;
    std::unique_ptr<FpgaHealthIntf> healthIntf;
    // Available only while the last read decoded a state; false on failure
    std::unique_ptr<AvailabilityIntf> availabilityIntf;
    // Power word of a module state object: On, PoweringOn, Off or Unknown
    std::unique_ptr<FpgaPowerStateIntf> powerStateIntf;
    // Port output of a link item: the state feeds one property of the port
    std::shared_ptr<NsmFpgaPortObject> port;
    NsmFpgaPortObject::Role portRole = NsmFpgaPortObject::Role::LinkStatus;
    std::shared_ptr<AssociationDefinitionsInft> associationIntf;
    // Numeric output, built for a numeric rule
    std::shared_ptr<NsmNumericSensorValueAggregate> sensorValue;
    // OperatingConfig output of an OperatingSpeed item
    std::shared_ptr<sdbusplus::asio::dbus_interface> speedIntf;
    // Metric.Value output of a time item, and its last published value
    std::shared_ptr<sdbusplus::asio::dbus_interface> metricIntf;
    double metricValue = std::numeric_limits<double>::quiet_NaN();
    // Identifier output, built for an identity rule
    std::shared_ptr<AssetIntf> assetIntf;
    std::shared_ptr<FpgaRevisionIntf> revisionIntf;
    // Vector output, built for an array rule; the rule's vector picks one
    std::shared_ptr<PortOpticalModuleMetricsIntf> metricsIntf;
    std::shared_ptr<FpgaLaneStatusIntf> laneStatusIntf;
    // The entry's Interfaces, published by name without properties
    std::vector<std::shared_ptr<sdbusplus::asio::dbus_interface>> itemIntfs;
    // Set the Asset property an identity field names
    void publishIdentity(const nsm_fpga_identity_field& field,
                         const std::string& text);
};

// One telemetry group of an FPGA: the scheduled unit. update() reads its
// items in series inside one controller session; once the episode has used
// its slice the remaining items go to the next round, which is due at once.
// An identity item runs until it has a reading and again once cleared.
class NsmFpgaGroup : public NsmObject
{
  public:
    explicit NsmFpgaGroup(const std::string& name);

    // The controller that runs the round and the map's group record, if any
    void bind(std::shared_ptr<NsmFpgaController> controller,
              const nsm_fpga_group* definition);
    void addItem(std::shared_ptr<NsmFpgaSensor> item);
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;
    // Due after the shortest item interval, or the round robin limit if settled
    bool needsUpdate(const uint64_t& nowUsec) const override;

    bool isSettled() const
    {
        return settled;
    }
    size_t itemCount() const
    {
        return items.size();
    }
    uint64_t refreshIntervalUsec() const
    {
        return refreshInterval;
    }

    // One group object per FPGA device and group id, looked up by STATIC UUID.
    static std::shared_ptr<NsmFpgaGroup> getOrCreate(const uuid_t& uuid,
                                                     const std::string& group,
                                                     bool& created);
    static void clear();

  private:
    std::vector<std::shared_ptr<NsmFpgaSensor>> items;
    std::shared_ptr<NsmFpgaController> controller;
    const nsm_fpga_group* definition = nullptr;
    // The shortest interval of the items, whatever the round robin default
    uint64_t refreshInterval = RR_REFRESH_LIMIT_IN_USEC;
    uint64_t lastRoundUsec = 0;
    // The last round ended at the setup with a decided state
    bool settled = false;
    // Items the last round left for the next one, starting at nextItem
    bool pending = false;
    size_t nextItem = 0;
};

requester::Coroutine createNsmFpgaTelemetry(SensorManager& manager,
                                            const std::string& interface,
                                            const std::string& objPath);

} // namespace nsm
