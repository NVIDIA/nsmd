/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <com/nvidia/Telemetry/Nst/Participant/server.hpp>
#include <nst/types.hpp>
#include <sdbusplus/bus.hpp>
#include <sdbusplus/server/object.hpp>

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/**
 * The NST participant object of nsmd (five properties, three states).
 *
 * Every NST participant on a Manager, the gateway daemon on a BMC and
 * each producer daemon on an HMC, publishes one object with
 * com.nvidia.Telemetry.Nst.Participant on its own service: Name and Role
 * (constant), State (Stopped, Running, Failed), Reason and Connected, all
 * read-only. bmcweb finds every participant through the object mapper by
 * that interface alone, any service, any path, and composes a Status view;
 * it knows no participant's service name or path. The settings object
 * stays the only configuration contract: a participant acts on the stored
 * settings when they change, there is no trigger on this interface.
 *
 * nsmd publishes the object as soon as it owns its bus name, before the
 * nvidia-tal module exists (Stopped, Reason LibraryNotReady), so a
 * participant is never invisible to the mapper; State, Reason and
 * Connected then follow the module's participant read-out
 * (tal::TelemetryAggregator::nstParticipant, onNstParticipantChanged)
 * at /xyz/openbmc_project/telemetry/nst/participant, under the
 * ObjectManager the device read-out already serves at
 * /xyz/openbmc_project/telemetry/nst, Role Producer. Nothing here blocks
 * nsmd's loop: no D-Bus call, no wait on the module.
 *
 * Thread rule as for the device read-out: the change callback runs on
 * nsmd's loop through the LoopPost given at start(), never under a module
 * lock, never on the module's worker; apply() sets the changed properties
 * with their signal skipped and emits one PropertiesChanged naming them.
 */
namespace nsm::nst
{

/** The one participant object of this service. */
inline constexpr std::string_view participantPath =
    "/xyz/openbmc_project/telemetry/nst/participant";

using ParticipantIntf = sdbusplus::server::object_t<
    sdbusplus::com::nvidia::Telemetry::Nst::server::Participant>;
using ParticipantState =
    sdbusplus::com::nvidia::Telemetry::Nst::server::Participant::State;
using ParticipantReason =
    sdbusplus::com::nvidia::Telemetry::Nst::server::Participant::Reason;

/** The Name this service publishes: the daemon, for lists. */
inline constexpr std::string_view participantName = "nsmd";

/** The PDI enums for a module state and reason. */
ParticipantState toDbusState(tal::nst::ParticipantState state);
ParticipantReason toDbusReason(tal::nst::ParticipantReason reason);

/** The value types of the mutable Participant properties on the wire. */
using PropertyValue = std::variant<std::string, bool>;
/** The changed_properties map of one PropertiesChanged signal: name to
 *  value, enumerations as their full dotted strings. */
using ChangedProperties = std::map<std::string, PropertyValue>;

/** What one apply() did; the test pins the coalescing rule with it. */
struct ParticipantChange
{
    /** the property names in the one PropertiesChanged signal, in interface
     *  order: State, Reason, Connected; empty when nothing changed (no
     *  signal) */
    std::vector<std::string> changed;
    /** the signal's payload: exactly the changed properties with the
     *  values sent (the same names as `changed`) */
    ChangedProperties values;
};

/**
 * The object: the generated interface with Name and Role set once at
 * construction (const properties, never signalled) and the three mutable
 * properties at their daemon-start values.
 */
class ParticipantObject : public ParticipantIntf
{
  public:
    ParticipantObject(sdbusplus::bus_t& bus, const char* path);
};

/**
 * Publishes the module's participant read-out as the one object. Create it
 * once per process as soon as the bus name is owned (the object is then on
 * the bus as Stopped, LibraryNotReady); call start() after
 * SharedMemoryManager::initTALNamespace to follow the module.
 */
class ParticipantPublisher
{
  public:
    explicit ParticipantPublisher(sdbusplus::bus_t& bus);
    ~ParticipantPublisher();
    ParticipantPublisher(const ParticipantPublisher&) = delete;
    ParticipantPublisher& operator=(const ParticipantPublisher&) = delete;

    /** Subscribe once with tal::TelemetryAggregator::onNstParticipantChanged,
     *  delivering apply() through `post` (nsmd's loop). The module replays
     *  the current read-out. A second call is a no-op. Never throws. */
    void start(tal::nst::LoopPost post) noexcept;

    /** The change callback handed to the module: apply() bound weakly to
     *  this publisher's state. Public for the unit test. */
    tal::nst::ParticipantChanged callback() const;

    /** The callback body: set what changed, one PropertiesChanged. Public
     *  for the unit test. Loop thread only. Never throws. */
    ParticipantChange
        apply(const tal::nst::ParticipantReadout& readout) noexcept;

    /** The object. */
    const ParticipantObject& object() const;

  private:
    struct State;
    std::shared_ptr<State> state;
    bool started = false;
};

/** The process publisher on nsmd's bus (utils::DBusHandler::getBus()). */
ParticipantPublisher& participant();

} // namespace nsm::nst
