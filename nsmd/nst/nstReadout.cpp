/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#include "nstReadout.hpp"

#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/message.hpp>
#include <tal.hpp>

#include <algorithm>
#include <map>
#include <tuple>
#include <utility>
#include <variant>

namespace nsm::nst
{

namespace
{

using DeviceIntf = sdbusplus::com::nvidia::Telemetry::Nst::server::Device;
using KnobTuple = std::tuple<std::string, uint32_t>;
using PeriodTuple = std::tuple<int32_t, uint32_t>;

std::vector<KnobTuple> knobTuples(const std::vector<tal::nst::KnobReadout>& in)
{
    std::vector<KnobTuple> out;
    out.reserve(in.size());
    for (const auto& knob : in)
    {
        out.emplace_back(knob.type, knob.locatorIndex);
    }
    return out;
}

/** Device.SensorPeriods: (sensor id, period in ms) for every sensor of
 *  the read-out, in sensorIds order. The module hands the two lists over
 *  in step; an id it gave no period for reads 0 (not stated). */
std::vector<PeriodTuple> periodTuples(const tal::nst::DeviceReadout& readout)
{
    std::vector<PeriodTuple> out;
    out.reserve(readout.sensorIds.size());
    for (size_t i = 0; i < readout.sensorIds.size(); ++i)
    {
        out.emplace_back(readout.sensorIds[i],
                         i < readout.sensorPeriodsMs.size()
                             ? readout.sensorPeriodsMs[i]
                             : 0);
    }
    return out;
}

/** The value of one read-out property as PropertiesChanged carries it. */
using PropertyValue =
    std::variant<uint32_t, std::string, std::vector<int32_t>,
                 std::vector<PeriodTuple>, std::vector<KnobTuple>>;
using ChangedProperties = std::map<std::string, PropertyValue>;

/** One org.freedesktop.DBus.Properties.PropertiesChanged signal naming
 *  every changed property of the object: the coalesced form of what the
 *  setters would have sent one by one. Nothing invalidated. */
void emitPropertiesChanged(sdbusplus::bus_t& bus, const std::string& path,
                           const char* interface,
                           const ChangedProperties& changed)
{
    if (changed.empty())
    {
        return;
    }
    auto signal = bus.new_signal(
        path.c_str(), "org.freedesktop.DBus.Properties", "PropertiesChanged");
    signal.append(std::string(interface), changed, std::vector<std::string>{});
    signal.signal_send();
}

} // namespace

std::string readoutObjectPath(std::string_view deviceUuidv8)
{
    if (deviceUuidv8.empty())
    {
        return {};
    }
    std::string path(readoutRoot);
    path += "/devices/";
    for (const char c : deviceUuidv8)
    {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9');
        path += ok ? c : '_';
    }
    return path;
}

std::string sensorPeriodsText(const tal::nst::DeviceReadout& readout)
{
    std::string text;
    const size_t count = std::min(readout.sensorIds.size(),
                                  readout.sensorPeriodsMs.size());
    for (size_t i = 0; i < count; ++i)
    {
        if (!text.empty())
        {
            text += ' ';
        }
        text += std::to_string(readout.sensorIds[i]);
        text += ':';
        text += std::to_string(readout.sensorPeriodsMs[i]);
    }
    return text;
}

struct ReadoutPublisher::State
{
    explicit State(sdbusplus::bus_t& bus) :
        bus(bus), manager(bus, std::string(readoutRoot).c_str())
    {}

    sdbusplus::bus_t& bus;
    /** InterfacesAdded/Removed for everything below readoutRoot: the mapper
     *  learns of objects created after nsmd acquired its name. */
    sdbusplus::server::manager_t manager;
    // identity text -> the object; identities the module reports are the
    // device position texts nsmd fed ("GPU_0", NsmDevice::nstIdentity()),
    // unique per device
    std::map<std::string, ReadoutObject, std::less<>> objects;

    ReadoutChange apply(const tal::nst::DeviceReadout& readout, bool removed);
    ReadoutChange create(const tal::nst::DeviceReadout& readout,
                         const std::string& path);
    static ReadoutChange update(ReadoutObject& entry,
                                const tal::nst::DeviceReadout& readout,
                                sdbusplus::bus_t& bus);
};

ReadoutChange
    ReadoutPublisher::State::apply(const tal::nst::DeviceReadout& readout,
                                   bool removed)
{
    ReadoutChange change;
    const auto it = objects.find(readout.identity);

    if (removed)
    {
        if (it == objects.end())
        {
            return change; // never published: nothing to drop
        }
        lg2::info("NST read-out: {PATH} removed (device {ID} withdrawn)",
                  "PATH", it->second.path, "ID", readout.identity);
        objects.erase(it); // ~object_t emits InterfacesRemoved
        change.kind = ReadoutChange::Kind::Removed;
        return change;
    }

    const std::string path = readoutObjectPath(readout.deviceUuidv8);
    if (path.empty())
    {
        lg2::warning("NST read-out: device {ID} reported without a URN", "ID",
                     readout.identity);
        return change;
    }

    if (it != objects.end())
    {
        if (it->second.path == path)
        {
            return update(it->second, readout, bus);
        }
        // The URN of a known identity changed (not expected: the module
        // derives it from the identity): republish at the new path.
        lg2::warning("NST read-out: URN of {ID} changed, {OLD} -> {NEW}", "ID",
                     readout.identity, "OLD", it->second.path, "NEW", path);
        objects.erase(it);
    }
    else
    {
        lg2::info(
            "NST read-out: {PATH} for device {ID} ({SENSORS} sensors, {KNOBS} knobs)",
            "PATH", path, "ID", readout.identity, "SENSORS",
            readout.sensorIds.size(), "KNOBS", readout.knobs.size());
    }
    return create(readout, path);
}

ReadoutChange
    ReadoutPublisher::State::create(const tal::nst::DeviceReadout& readout,
                                    const std::string& path)
{
    // Every property is set before the object is announced: the one
    // InterfacesAdded carries the complete read-out, no PropertiesChanged.
    // serialNumber and catalogueRevision have no property (field audit of
    // 17 Nov 2026); DeviceId is the read-out's deviceId (DeviceDetail.id as
    // sent). The read-out identity keys the object here and has no
    // property.
    auto object = std::make_unique<ReadoutIntf>(
        bus, path.c_str(), ReadoutIntf::action::defer_emit);
    object->schemaId(readout.schemaId, true);
    object->deviceUUIDv8(readout.deviceUuidv8, true);
    object->deviceId(readout.deviceId, true);
    object->sensorIds(readout.sensorIds, true);
    object->sensorPeriods(periodTuples(readout), true);
    object->knobs(knobTuples(readout.knobs), true);
    object->emit_object_added();

    objects.insert_or_assign(readout.identity,
                             ReadoutObject{readout.identity, path,
                                           std::move(object),
                                           readout.sensorPeriodsMs});
    if (!readout.sensorPeriodsMs.empty())
    {
        // A device that registers before its first sensor has no period
        // to name yet; the update that brings the sensors logs them.
        lg2::info("NST read-out: device {ID} sensor periods (id:ms) {PERIODS}",
                  "ID", readout.identity, "PERIODS",
                  sensorPeriodsText(readout));
    }
    ReadoutChange change;
    change.kind = ReadoutChange::Kind::Created;
    return change;
}

ReadoutChange
    ReadoutPublisher::State::update(ReadoutObject& entry,
                                    const tal::nst::DeviceReadout& readout,
                                    sdbusplus::bus_t& bus)
{
    // Each setter skips its own signal; what changed goes out in one
    // PropertiesChanged at the end: one signal per callback.
    ChangedProperties changed;
    ReadoutChange change;
    if (entry.sensorPeriodsMs != readout.sensorPeriodsMs)
    {
        // SensorPeriods below carries the periods; the journal names them
        // too, once per change (a sensor registered, or moved to another
        // polling loop), so they can be read without a Redfish layer.
        entry.sensorPeriodsMs = readout.sensorPeriodsMs;
        lg2::info("NST read-out: device {ID} sensor periods (id:ms) {PERIODS}",
                  "ID", readout.identity, "PERIODS",
                  sensorPeriodsText(readout));
    }
    auto& object = *entry.object;
    auto set = [&](const char* name, auto value, auto get, auto setter) {
        if ((object.*get)() != value)
        {
            (object.*setter)(value, true);
            change.changed.emplace_back(name);
            changed.emplace(name, std::move(value));
        }
    };

    using Dev = DeviceIntf;
    set("SchemaId", readout.schemaId,
        static_cast<uint32_t (Dev::*)() const>(&Dev::schemaId),
        static_cast<uint32_t (Dev::*)(uint32_t, bool)>(&Dev::schemaId));
    set("DeviceUUIDv8", readout.deviceUuidv8,
        static_cast<std::string (Dev::*)() const>(&Dev::deviceUUIDv8),
        static_cast<std::string (Dev::*)(std::string, bool)>(
            &Dev::deviceUUIDv8));
    set("DeviceId", readout.deviceId,
        static_cast<std::string (Dev::*)() const>(&Dev::deviceId),
        static_cast<std::string (Dev::*)(std::string, bool)>(&Dev::deviceId));
    set("SensorIds", readout.sensorIds,
        static_cast<std::vector<int32_t> (Dev::*)() const>(&Dev::sensorIds),
        static_cast<std::vector<int32_t> (Dev::*)(std::vector<int32_t>, bool)>(
            &Dev::sensorIds));
    set("SensorPeriods", periodTuples(readout),
        static_cast<std::vector<PeriodTuple> (Dev::*)() const>(
            &Dev::sensorPeriods),
        static_cast<std::vector<PeriodTuple> (Dev::*)(
            std::vector<PeriodTuple>, bool)>(&Dev::sensorPeriods));
    set("Knobs", knobTuples(readout.knobs),
        static_cast<std::vector<KnobTuple> (Dev::*)() const>(&Dev::knobs),
        static_cast<std::vector<KnobTuple> (Dev::*)(std::vector<KnobTuple>,
                                                    bool)>(&Dev::knobs));

    if (changed.empty())
    {
        change.kind = ReadoutChange::Kind::Unchanged;
        return change;
    }
    emitPropertiesChanged(bus, entry.path, Dev::interface, changed);
    change.kind = ReadoutChange::Kind::Updated;
    return change;
}

ReadoutPublisher::ReadoutPublisher(sdbusplus::bus_t& bus) :
    state(std::make_shared<State>(bus))
{}

ReadoutPublisher::~ReadoutPublisher() = default;

tal::nst::DeviceReadoutChanged ReadoutPublisher::callback() const
{
    // Weak: the module keeps the callback for the life of the process and
    // may post one more change while nsmd tears down; it then finds no
    // publisher and does nothing. The callback runs on nsmd's loop through
    // the poster and never under a module lock (tal.hpp).
    std::weak_ptr<State> weak = state;
    return [weak](const tal::nst::DeviceReadout& readout, bool removed) {
        if (auto locked = weak.lock())
        {
            try
            {
                locked->apply(readout, removed);
            }
            catch (const std::exception& e)
            {
                lg2::error("NST read-out: publishing {ID} failed: {E}", "ID",
                           readout.identity, "E", e.what());
            }
        }
    };
}

void ReadoutPublisher::start(tal::nst::LoopPost post) noexcept
{
    if (started)
    {
        return;
    }
    started = true;
    tal::TelemetryAggregator::onNstDeviceChanged(callback(), std::move(post));
}

ReadoutChange ReadoutPublisher::apply(const tal::nst::DeviceReadout& readout,
                                      bool removed) noexcept
{
    try
    {
        return state->apply(readout, removed);
    }
    catch (const std::exception& e)
    {
        lg2::error("NST read-out: publishing {ID} failed: {E}", "ID",
                   readout.identity, "E", e.what());
        return {};
    }
}

const ReadoutObject* ReadoutPublisher::find(std::string_view identity) const
{
    const auto it = state->objects.find(identity);
    return it == state->objects.end() ? nullptr : &it->second;
}

size_t ReadoutPublisher::size() const
{
    return state->objects.size();
}

ReadoutPublisher& readout()
{
    static ReadoutPublisher publisher(utils::DBusHandler::getBus());
    return publisher;
}

} // namespace nsm::nst
