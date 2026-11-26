/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

/**
 * NST participant publisher: the read-outs the nvidia-tal module would
 * deliver are fed straight into ParticipantPublisher::apply on a mocked
 * sdbusplus bus. The LoopPost delivery and the state derivation are the
 * module's and are tested in nvidia-tal.
 */
#include "nst/nstParticipant.hpp"

#include <sdbusplus/test/sdbus_mock.hpp>

#include <cerrno>
#include <string>
#include <variant>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using namespace nsm::nst;
using ::testing::_;
using ::testing::NiceMock;
using ::testing::Return;
using ::testing::StrEq;

namespace
{

tal::nst::ParticipantReadout running()
{
    tal::nst::ParticipantReadout r;
    r.state = tal::nst::ParticipantState::Running;
    r.reason = tal::nst::ParticipantReason::None;
    r.connected = true;
    return r;
}

class NstParticipantTest : public ::testing::Test
{
  protected:
    NiceMock<sdbusplus::SdBusMock> mock;
    sdbusplus::bus_t bus = sdbusplus::get_mocked_new(&mock);
};

} // namespace

TEST(NstParticipantState, EveryModuleStateHasItsDbusValue)
{
    using M = tal::nst::ParticipantState;
    EXPECT_EQ(toDbusState(M::Stopped), ParticipantState::Stopped);
    EXPECT_EQ(toDbusState(M::Running), ParticipantState::Running);
    EXPECT_EQ(toDbusState(M::Failed), ParticipantState::Failed);
}

TEST(NstParticipantState, EveryModuleReasonHasItsDbusValue)
{
    using M = tal::nst::ParticipantReason;
    EXPECT_EQ(toDbusReason(M::None), ParticipantReason::None);
    EXPECT_EQ(toDbusReason(M::Disabled), ParticipantReason::Disabled);
    EXPECT_EQ(toDbusReason(M::SettingsNotRead),
              ParticipantReason::SettingsNotRead);
    EXPECT_EQ(toDbusReason(M::LibraryNotReady),
              ParticipantReason::LibraryNotReady);
    EXPECT_EQ(toDbusReason(M::InvalidConfiguration),
              ParticipantReason::InvalidConfiguration);
    EXPECT_EQ(toDbusReason(M::TransportNotAllowed),
              ParticipantReason::TransportNotAllowed);
    // gateway-only reason; a producer never reports it, mapped all the same
    EXPECT_EQ(toDbusReason(M::IngressUnavailable),
              ParticipantReason::IngressUnavailable);
    EXPECT_EQ(toDbusReason(M::LibraryLost), ParticipantReason::LibraryLost);
}

TEST_F(NstParticipantTest, ObjectAppearsOnTheParticipantPathAsAProducer)
{
    EXPECT_CALL(mock,
                sd_bus_emit_object_added(
                    _, StrEq("/xyz/openbmc_project/telemetry/nst/participant")))
        .Times(1);
    ParticipantPublisher publisher{bus};
    const auto& o = publisher.object();
    using Intf = sdbusplus::com::nvidia::Telemetry::Nst::server::Participant;
    EXPECT_EQ(o.name(), "nsmd");
    EXPECT_EQ(o.role(), Intf::Role::Producer);
    // From daemon start, before the module exists: Stopped with the reason.
    EXPECT_EQ(o.state(), ParticipantState::Stopped);
    EXPECT_EQ(o.reason(), ParticipantReason::LibraryNotReady);
    EXPECT_FALSE(o.connected());
}

TEST_F(NstParticipantTest, ChangedPropertiesAreOnePropertiesChanged)
{
    ParticipantPublisher publisher{bus};
    EXPECT_CALL(
        mock, sd_bus_message_new_signal(
                  _, _, StrEq("/xyz/openbmc_project/telemetry/nst/participant"),
                  StrEq("org.freedesktop.DBus.Properties"),
                  StrEq("PropertiesChanged")))
        .Times(1);
    EXPECT_CALL(mock, sd_bus_emit_properties_changed_strv(_, _, _, _)).Times(0);

    const auto change = publisher.apply(running());
    EXPECT_EQ(change.changed,
              (std::vector<std::string>{"State", "Reason", "Connected"}));
    const auto& o = publisher.object();
    EXPECT_EQ(o.state(), ParticipantState::Running);
    EXPECT_EQ(o.reason(), ParticipantReason::None);
    EXPECT_TRUE(o.connected());
    // Name and Role are const: still what the constructor set
    EXPECT_EQ(o.name(), "nsmd");
}

TEST_F(NstParticipantTest, UnchangedReadoutEmitsNothing)
{
    ParticipantPublisher publisher{bus};
    publisher.apply(running());
    EXPECT_CALL(mock, sd_bus_message_new_signal(_, _, _, _, _)).Times(0);
    const auto change = publisher.apply(running());
    EXPECT_TRUE(change.changed.empty());
}

TEST_F(NstParticipantTest, RetryingIsStillRunningWithConnectedFalse)
{
    // No Degraded state. A module retrying by itself stays Running with
    // Reason None; only Connected moves.
    ParticipantPublisher publisher{bus};
    publisher.apply(running());
    auto r = running();
    r.connected = false;
    EXPECT_CALL(mock, sd_bus_message_new_signal(_, _, _, _, _)).Times(1);
    const auto change = publisher.apply(r);
    EXPECT_EQ(change.changed, (std::vector<std::string>{"Connected"}));
    EXPECT_EQ(publisher.object().state(), ParticipantState::Running);
    EXPECT_EQ(publisher.object().reason(), ParticipantReason::None);
    EXPECT_FALSE(publisher.object().connected());
}

TEST_F(NstParticipantTest, FailedCarriesTheSettingsProblem)
{
    ParticipantPublisher publisher{bus};
    publisher.apply(running());
    auto r = running();
    r.state = tal::nst::ParticipantState::Failed;
    r.reason = tal::nst::ParticipantReason::TransportNotAllowed;
    r.connected = false;
    EXPECT_CALL(mock, sd_bus_message_new_signal(_, _, _, _, _)).Times(1);
    const auto change = publisher.apply(r);
    EXPECT_EQ(change.changed,
              (std::vector<std::string>{"State", "Reason", "Connected"}));
    EXPECT_EQ(publisher.object().state(), ParticipantState::Failed);
    EXPECT_EQ(publisher.object().reason(),
              ParticipantReason::TransportNotAllowed);
    EXPECT_FALSE(publisher.object().connected());
}

TEST(NstParticipantLifetime, ChangePostedAfterThePublisherIsGoneIsDropped)
{
    NiceMock<sdbusplus::SdBusMock> mock;
    sdbusplus::bus_t bus = sdbusplus::get_mocked_new(&mock);
    tal::nst::ParticipantChanged cb;
    {
        ParticipantPublisher publisher{bus};
        cb = publisher.callback();
    }
    EXPECT_NO_THROW(cb(running())); // weak: nothing to publish to
}

TEST_F(NstParticipantTest, SignalPayloadIsTheChangedPropertiesWithDottedEnums)
{
    // What goes on the wire: exactly the changed properties, the
    // enumerations as the interface's full dotted strings (what a Redfish
    // reader unpacks), Connected as a bool; never Name or Role.
    ParticipantPublisher publisher{bus};
    const auto first = publisher.apply(running());
    ASSERT_EQ(first.values.size(), 3u);
    EXPECT_EQ(std::get<std::string>(first.values.at("State")),
              "com.nvidia.Telemetry.Nst.Participant.State.Running");
    EXPECT_EQ(std::get<std::string>(first.values.at("Reason")),
              "com.nvidia.Telemetry.Nst.Participant.Reason.None");
    EXPECT_EQ(std::get<bool>(first.values.at("Connected")), true);
    EXPECT_FALSE(first.values.contains("Name"));
    EXPECT_FALSE(first.values.contains("Role"));
    for (const auto& name : first.changed)
    {
        EXPECT_TRUE(first.values.contains(name)) << name;
    }

    // a partial change carries only what moved
    auto r = running();
    r.state = tal::nst::ParticipantState::Failed;
    r.reason = tal::nst::ParticipantReason::LibraryLost;
    const auto second = publisher.apply(r);
    ASSERT_EQ(second.values.size(), 2u);
    EXPECT_FALSE(second.values.contains("Connected"));
    EXPECT_EQ(std::get<std::string>(second.values.at("State")),
              "com.nvidia.Telemetry.Nst.Participant.State.Failed");
    EXPECT_EQ(std::get<std::string>(second.values.at("Reason")),
              "com.nvidia.Telemetry.Nst.Participant.Reason.LibraryLost");

    // the same read-out again: no payload at all
    EXPECT_TRUE(publisher.apply(r).values.empty());
}

TEST_F(NstParticipantTest, EachModuleValueMapsToItsOwnDbusValueOnTheWire)
{
    // The exhaustive mapping as the signal carries it: every module state
    // and reason reaches the wire as its own dotted string. Consecutive
    // rows differ, so each apply() moves the property under test.
    ParticipantPublisher publisher{bus};
    using S = tal::nst::ParticipantState;
    using R = tal::nst::ParticipantReason;
    const std::vector<std::pair<S, std::string>> states = {
        {S::Running, "Running"},
        {S::Failed, "Failed"},
        {S::Stopped, "Stopped"}};
    for (const auto& [state, text] : states)
    {
        auto r = running();
        r.state = state;
        const auto change = publisher.apply(r);
        EXPECT_EQ(std::get<std::string>(change.values.at("State")),
                  "com.nvidia.Telemetry.Nst.Participant.State." + text);
    }
    const std::vector<std::pair<R, std::string>> reasons = {
        {R::Disabled, "Disabled"},
        {R::SettingsNotRead, "SettingsNotRead"},
        {R::LibraryNotReady, "LibraryNotReady"},
        {R::InvalidConfiguration, "InvalidConfiguration"},
        {R::TransportNotAllowed, "TransportNotAllowed"},
        {R::IngressUnavailable, "IngressUnavailable"},
        {R::LibraryLost, "LibraryLost"},
        {R::None, "None"}};
    for (const auto& [reason, text] : reasons)
    {
        auto r = running();
        r.state = S::Stopped;
        r.reason = reason;
        const auto change = publisher.apply(r);
        EXPECT_EQ(std::get<std::string>(change.values.at("Reason")),
                  "com.nvidia.Telemetry.Nst.Participant.Reason." + text);
    }
}

TEST_F(NstParticipantTest, AFailingSignalDoesNotPropagateOutOfApply)
{
    // The bus refuses the signal (sdbusplus throws): apply() reports no
    // change and nothing escapes to the loop; the callback path is the
    // same body behind the weak pointer.
    ParticipantPublisher publisher{bus};
    EXPECT_CALL(mock, sd_bus_message_new_signal(_, _, _, _, _))
        .WillOnce(Return(-ENOMEM))
        .WillOnce(Return(-ENOMEM));
    ParticipantChange change;
    EXPECT_NO_THROW(change = publisher.apply(running()));
    EXPECT_TRUE(change.changed.empty());
    EXPECT_TRUE(change.values.empty());
    auto r = running();
    r.connected = false;
    EXPECT_NO_THROW(publisher.callback()(r));
}
