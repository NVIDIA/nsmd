/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <com/nvidia/Telemetry/Nst/Device/server.hpp>
#include <nst/types.hpp>
#include <sdbusplus/bus.hpp>
#include <sdbusplus/server/manager.hpp>
#include <sdbusplus/server/object.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

/**
 * NST device read-out on nsmd's own D-Bus tree.
 *
 * The nvidia-tal NST module reports every device it holds a registration
 * for as a tal::nst::DeviceReadout (identity, URN, detail as sent, sensor
 * ids, announced knobs) and serves nothing on D-Bus itself. nsmd publishes
 * that read-out as one com.nvidia.Telemetry.Nst.Device object per
 * device (SchemaId, DeviceUUIDv8, DeviceId, SensorIds, SensorPeriods, Knobs)
 * under its own
 * service xyz.openbmc_project.NSM. A Redfish layer finds the objects by
 * interface through the object mapper, any service, any path, and composes
 * the NST SensorManifest and KnobManifest views from them. The read-out's
 * serialNumber and catalogueRevision fields have no property and are not
 * published.
 *
 * Placement (decided 17 Nov 2026, uniform for every producer): the
 * object of a device is
 *   /xyz/openbmc_project/telemetry/nst/devices/<DeviceUUIDv8, '-' as '_'>
 * exactly as pldmd publishes its CPUs, with an ObjectManager at
 * /xyz/openbmc_project/telemetry/nst so the mapper learns of objects that
 * appear after nsmd acquired its name. The path needs no identity-to-
 * inventory mapping, is identical across producers, and a device can never
 * be missing because of how its inventory objects are named. The read-out
 * identity (the device position text nsmd puts on its records, e.g.
 * "GPU_0", NsmDevice::nstIdentity(); the text the URN device id is hashed
 * from) keys the objects here and has no property of its own: the URN
 * identifies the device to every reader. An
 * Association from the object to the device's inventory object is a
 * possible later addition, not part of this change.
 *
 * Thread rule: the one subscription hands the module nsmd's LoopPost (the
 * same poster the knob Apply uses), so apply() always runs on nsmd's
 * sd_event loop, never under a module lock, never on the module's worker.
 * It serves objects and emits signals only: no D-Bus call, no call into the
 * module, nothing blocking. The callback is bound weakly, so a change the
 * module posts after the publisher is gone is dropped.
 *
 * Signals: an object is created with the five properties set before one
 * InterfacesAdded; an update sets each changed property with skipSignal and
 * then emits one PropertiesChanged naming them (nothing when nothing
 * changed); removal destroys the object (one InterfacesRemoved).
 */
namespace nsm::nst
{

/** The root the read-out objects hang from, and the ObjectManager path. */
inline constexpr std::string_view readoutRoot =
    "/xyz/openbmc_project/telemetry/nst";

/** The object path of one device's read-out: readoutRoot + "/devices/" +
 *  the device URN text (Device.DeviceUUIDv8) with every character outside
 *  [A-Za-z0-9] written as '_' (the D-Bus path element alphabet); '-' is
 *  the one such character a UUID text has. Empty for an empty URN. */
std::string readoutObjectPath(std::string_view deviceUuidv8);

/** The sensor periods of a read-out as one journal text: "<id>:<ms>" per
 *  sensor in sensorIds order, space separated ("1:150 8:30000"); a period
 *  nsmd did not state reads 0. Device.SensorPeriods carries the same
 *  pairs; the journal line shows them without a D-Bus or Redfish client. */
std::string sensorPeriodsText(const tal::nst::DeviceReadout& readout);

using ReadoutIntf = sdbusplus::server::object_t<
    sdbusplus::com::nvidia::Telemetry::Nst::server::Device>;

/** One published device: its path and the object serving the interface. */
struct ReadoutObject
{
    std::string identity;
    std::string path;
    std::unique_ptr<ReadoutIntf> object;
    /** the periods last written to the journal for this device */
    std::vector<uint32_t> sensorPeriodsMs{};
};

/** What one apply() did; the test pins the coalescing rule with it. */
struct ReadoutChange
{
    enum class Kind
    {
        Skipped,   /**< empty URN, or removal of an unpublished device:
                    *   no object touched */
        Created,   /**< object created; one InterfacesAdded with every
                    *   property, no PropertiesChanged */
        Unchanged, /**< every property equal: no signal */
        Updated,   /**< the setters run with their signal skipped, then one
                    *   PropertiesChanged naming what changed */
        Removed    /**< object destroyed: one InterfacesRemoved */
    };
    Kind kind = Kind::Skipped;
    /** the property names in the one PropertiesChanged signal, in interface
     *  order: SchemaId, DeviceUUIDv8, DeviceId, SensorIds, SensorPeriods,
     *  Knobs */
    std::vector<std::string> changed;
};

/**
 * Publishes the NST read-out of every device nsmd registered, one
 * sdbusplus object per device under readoutRoot. Create it once per process
 * after SharedMemoryManager::initTALNamespace (the module drops a
 * subscription made before it) and call start().
 */
class ReadoutPublisher
{
  public:
    /** @param bus - nsmd's bus; the objects are served on it */
    explicit ReadoutPublisher(sdbusplus::bus_t& bus);
    ~ReadoutPublisher();
    ReadoutPublisher(const ReadoutPublisher&) = delete;
    ReadoutPublisher& operator=(const ReadoutPublisher&) = delete;

    /** Subscribe once with tal::TelemetryAggregator::onNstDeviceChanged,
     *  delivering callback() through `post` (nsmd's loop). The module
     *  replays the current devices. A second call is a no-op. Never
     *  throws. */
    void start(tal::nst::LoopPost post) noexcept;

    /** The change callback handed to the module: apply() bound weakly to
     *  this publisher's state, so a call after the publisher is destroyed
     *  does nothing. Public for the unit test. */
    tal::nst::DeviceReadoutChanged callback() const;

    /** The callback body: create, update or destroy the object of one
     *  device. Public for the unit test, which hands in a fake read-out.
     *  Loop thread only. Never throws. */
    ReadoutChange apply(const tal::nst::DeviceReadout& readout,
                        bool removed) noexcept;

    /** The published object of an identity; nullptr when none. */
    const ReadoutObject* find(std::string_view identity) const;
    /** Published devices. */
    size_t size() const;

  private:
    struct State;
    std::shared_ptr<State> state;
    bool started = false;
};

/** The process publisher on nsmd's bus (utils::DBusHandler::getBus()). */
ReadoutPublisher& readout();

} // namespace nsm::nst
