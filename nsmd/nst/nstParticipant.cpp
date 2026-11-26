/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#include "nstParticipant.hpp"

#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/message.hpp>
#include <tal.hpp>

#include <map>
#include <utility>
#include <variant>

namespace nsm::nst
{

namespace
{

using Intf = sdbusplus::com::nvidia::Telemetry::Nst::server::Participant;

/** One PropertiesChanged naming every changed property (the coalesced
 *  form of what the setters would have sent one by one). */
void emitPropertiesChanged(sdbusplus::bus_t& bus, const std::string& path,
                           const ChangedProperties& changed)
{
    if (changed.empty())
    {
        return;
    }
    auto signal = bus.new_signal(
        path.c_str(), "org.freedesktop.DBus.Properties", "PropertiesChanged");
    signal.append(std::string(Intf::interface), changed,
                  std::vector<std::string>{});
    signal.signal_send();
}

} // namespace

ParticipantState toDbusState(tal::nst::ParticipantState state)
{
    using M = tal::nst::ParticipantState;
    switch (state)
    {
        case M::Stopped:
            return ParticipantState::Stopped;
        case M::Running:
            return ParticipantState::Running;
        case M::Failed:
            return ParticipantState::Failed;
    }
    return ParticipantState::Failed;
}

ParticipantReason toDbusReason(tal::nst::ParticipantReason reason)
{
    using M = tal::nst::ParticipantReason;
    switch (reason)
    {
        case M::None:
            return ParticipantReason::None;
        case M::Disabled:
            return ParticipantReason::Disabled;
        case M::SettingsNotRead:
            return ParticipantReason::SettingsNotRead;
        case M::LibraryNotReady:
            return ParticipantReason::LibraryNotReady;
        case M::InvalidConfiguration:
            return ParticipantReason::InvalidConfiguration;
        case M::TransportNotAllowed:
            return ParticipantReason::TransportNotAllowed;
        case M::IngressUnavailable:
            // A gateway reason; a producer never reports it, mapped so the
            // enumeration stays exhaustive.
            return ParticipantReason::IngressUnavailable;
        case M::LibraryLost:
            return ParticipantReason::LibraryLost;
    }
    return ParticipantReason::InvalidConfiguration;
}

ParticipantObject::ParticipantObject(sdbusplus::bus_t& bus, const char* path) :
    ParticipantIntf(bus, path, ParticipantIntf::action::defer_emit)
{
    // Every property is set before the object is announced: one
    // InterfacesAdded with the complete read-out. Name and Role are const
    // properties, set here once and never again. Published from daemon
    // start, before the module exists: Stopped with the reason.
    name(std::string(participantName), true);
    role(Intf::Role::Producer, true);
    state(ParticipantState::Stopped, true);
    reason(ParticipantReason::LibraryNotReady, true);
    connected(false, true);
    emit_object_added();
}

struct ParticipantPublisher::State
{
    explicit State(sdbusplus::bus_t& bus) :
        bus(bus), object(bus, std::string(participantPath).c_str())
    {}
    sdbusplus::bus_t& bus;
    // Under the ObjectManager the device read-out serves at
    // /xyz/openbmc_project/telemetry/nst (nstReadout.cpp): the mapper
    // learns of this object through it; no second manager here.
    ParticipantObject object;

    ParticipantChange apply(const tal::nst::ParticipantReadout& r)
    {
        ChangedProperties changed;
        ParticipantChange change;
        const auto st = toDbusState(r.state);
        if (object.state() != st)
        {
            object.state(st, true);
            change.changed.emplace_back("State");
            changed.emplace("State", Intf::convertStateToString(st));
        }
        const auto why = toDbusReason(r.reason);
        if (object.reason() != why)
        {
            object.reason(why, true);
            change.changed.emplace_back("Reason");
            changed.emplace("Reason", Intf::convertReasonToString(why));
        }
        if (object.connected() != r.connected)
        {
            object.connected(r.connected, true);
            change.changed.emplace_back("Connected");
            changed.emplace("Connected", r.connected);
        }
        if (!changed.empty())
        {
            lg2::info("NST participant: {STATE} {REASON} connected {CONN}",
                      "STATE", Intf::convertStateToString(st), "REASON",
                      Intf::convertReasonToString(why), "CONN", r.connected);
            emitPropertiesChanged(bus, std::string(participantPath), changed);
        }
        change.values = std::move(changed);
        return change;
    }
};

ParticipantPublisher::ParticipantPublisher(sdbusplus::bus_t& bus) :
    state(std::make_shared<State>(bus))
{}

ParticipantPublisher::~ParticipantPublisher() = default;

tal::nst::ParticipantChanged ParticipantPublisher::callback() const
{
    // Weak, as the device read-out: a change posted while nsmd tears down
    // finds no publisher and does nothing. Runs on nsmd's loop through the
    // poster, never under a module lock.
    std::weak_ptr<State> weak = state;
    return [weak](const tal::nst::ParticipantReadout& readout) {
        if (auto locked = weak.lock())
        {
            try
            {
                locked->apply(readout);
            }
            catch (const std::exception& e)
            {
                lg2::error("NST participant: publishing failed: {E}", "E",
                           e.what());
            }
        }
    };
}

void ParticipantPublisher::start(tal::nst::LoopPost post) noexcept
{
    if (started)
    {
        return;
    }
    started = true;
    tal::TelemetryAggregator::onNstParticipantChanged(callback(),
                                                      std::move(post));
}

ParticipantChange ParticipantPublisher::apply(
    const tal::nst::ParticipantReadout& readout) noexcept
{
    try
    {
        return state->apply(readout);
    }
    catch (const std::exception& e)
    {
        lg2::error("NST participant: publishing failed: {E}", "E", e.what());
        return {};
    }
}

const ParticipantObject& ParticipantPublisher::object() const
{
    return state->object;
}

ParticipantPublisher& participant()
{
    static ParticipantPublisher publisher(utils::DBusHandler::getBus());
    return publisher;
}

} // namespace nsm::nst
