/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

/**
 * NST read-out publisher: the read-outs the nvidia-tal module would
 * deliver are fed straight into ReadoutPublisher::apply on a mocked
 * sdbusplus bus, so no module, loop or D-Bus daemon is needed. The LoopPost
 * delivery, coalescing and replay are the module's and are tested in
 * nvidia-tal (lib/nst/test).
 */
#include "nst/nstReadout.hpp"

#include <sdbusplus/test/sdbus_mock.hpp>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using namespace nsm::nst;
using ::testing::_;
using ::testing::NiceMock;
using ::testing::StrEq;

namespace
{

using Knobs = std::vector<std::tuple<std::string, uint32_t>>;
using Periods = std::vector<std::tuple<int32_t, uint32_t>>;

// Identities as nsmd feeds them: the device position (NsmDevice::
// nstIdentity(), decided 19 Nov 2026), not the MCTP UUID.
constexpr auto gpuIdentity = "GPU_0";
constexpr auto smaIdentity = "MCTPBRIDGE_0";
constexpr auto gpuUrn = "0000164a-0100-8000-8000-0000000a1b2c";
constexpr auto smaUrn = "0000164a-0300-8000-8000-0000000a1b2d";
const std::string gpuPath =
    "/xyz/openbmc_project/telemetry/nst/devices/0000164a_0100_8000_8000_0000000a1b2c";
const std::string smaPath =
    "/xyz/openbmc_project/telemetry/nst/devices/0000164a_0300_8000_8000_0000000a1b2d";

tal::nst::DeviceReadout gpuReadout()
{
    tal::nst::DeviceReadout r;
    r.identity = gpuIdentity;
    r.schemaId = 0x100;
    r.deviceUuidv8 = gpuUrn;
    r.deviceId = "9a7d5c2e-1111-2222-3333-444455556666";
    r.serialNumber = "SN-GPU-0";
    r.catalogueRevision = "2026.11";
    r.sensorIds = {1, 2, 3};
    r.sensorPeriodsMs = {150, 150, 30000};
    r.knobs = {{"GPUPower", 0xFFFFFFFF}, {"GPUPower", 1}};
    return r;
}

tal::nst::DeviceReadout smaReadout()
{
    tal::nst::DeviceReadout r;
    r.identity = smaIdentity;
    r.schemaId = 0x300;
    r.deviceUuidv8 = smaUrn;
    r.deviceId = "cafecafe-0000-0000-0000-000000000002";
    r.sensorIds = {16, 17, 18};
    return r;
}

} // namespace

TEST(NstReadoutPath, UrnDashesBecomeUnderscoresUnderTheNstRoot)
{
    EXPECT_EQ(readoutObjectPath(gpuUrn), gpuPath);
    EXPECT_EQ(readoutObjectPath(""), "");
    // every character outside the path-element alphabet is '_'
    EXPECT_EQ(readoutObjectPath("a.b:c-d"),
              "/xyz/openbmc_project/telemetry/nst/devices/a_b_c_d");
}

class NstReadoutTest : public ::testing::Test
{
  protected:
    NiceMock<sdbusplus::SdBusMock> mock;
    sdbusplus::bus_t bus = sdbusplus::get_mocked_new(&mock);
    ReadoutPublisher publisher{bus};
};

TEST_F(NstReadoutTest, DeviceAppearsOnTheNstPathWithItsSixProperties)
{
    EXPECT_CALL(mock, sd_bus_emit_object_added(_, StrEq(gpuPath))).Times(1);
    EXPECT_CALL(mock, sd_bus_message_new_signal(_, _, _, _, _)).Times(0);
    EXPECT_CALL(mock, sd_bus_emit_properties_changed_strv(_, _, _, _)).Times(0);

    const auto readout = gpuReadout();
    const auto change = publisher.apply(readout, false);
    EXPECT_EQ(change.kind, ReadoutChange::Kind::Created);
    EXPECT_TRUE(change.changed.empty());

    ASSERT_EQ(publisher.size(), 1u);
    const auto* entry = publisher.find(gpuIdentity);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->path, gpuPath);
    const auto& object = *entry->object;
    EXPECT_EQ(object.schemaId(), 0x100u);
    EXPECT_EQ(object.deviceUUIDv8(), readout.deviceUuidv8);
    EXPECT_EQ(object.deviceId(), readout.deviceId);
    EXPECT_EQ(object.sensorIds(), (std::vector<int32_t>{1, 2, 3}));
    // each sensor id beside the period nsmd stated for it
    const Periods periods{{1, 150}, {2, 150}, {3, 30000}};
    EXPECT_EQ(object.sensorPeriods(), periods);
    const Knobs knobs{{"GPUPower", 0xFFFFFFFF}, {"GPUPower", 1}};
    EXPECT_EQ(object.knobs(), knobs);
}

TEST_F(NstReadoutTest, ChangedPropertiesAreOnePropertiesChanged)
{
    auto readout = gpuReadout();
    publisher.apply(readout, false);

    // a new device id, one more sensor and one more knob in one callback:
    // a single PropertiesChanged on the object naming exactly those, and
    // SensorPeriods, which follows SensorIds (SchemaId and DeviceUUIDv8
    // unchanged, not named); no
    // per-property signal from the setters
    EXPECT_CALL(mock, sd_bus_message_new_signal(
                          _, _, StrEq(gpuPath),
                          StrEq("org.freedesktop.DBus.Properties"),
                          StrEq("PropertiesChanged")))
        .Times(1);
    EXPECT_CALL(mock, sd_bus_send(_, _, _)).Times(1);
    EXPECT_CALL(mock, sd_bus_emit_properties_changed_strv(_, _, _, _)).Times(0);

    readout.deviceId = "cafecafe-0000-0000-0000-000000000001";
    readout.sensorIds.push_back(4);
    readout.sensorPeriodsMs.push_back(30000);
    readout.knobs.push_back({"GPUPower", 2});
    const auto change = publisher.apply(readout, false);
    EXPECT_EQ(change.kind, ReadoutChange::Kind::Updated);
    EXPECT_EQ(change.changed,
              (std::vector<std::string>{"DeviceId", "SensorIds",
                                        "SensorPeriods", "Knobs"}));

    const auto& object = *publisher.find(gpuIdentity)->object;
    EXPECT_EQ(object.deviceId(), readout.deviceId);
    EXPECT_EQ(object.sensorIds(), (std::vector<int32_t>{1, 2, 3, 4}));
    const Periods periods{{1, 150}, {2, 150}, {3, 30000}, {4, 30000}};
    EXPECT_EQ(object.sensorPeriods(), periods);
    EXPECT_EQ(object.knobs().size(), 3u);
    EXPECT_EQ(object.schemaId(), 0x100u);
}

TEST_F(NstReadoutTest, UnchangedReadoutEmitsNothing)
{
    auto readout = gpuReadout();
    publisher.apply(readout, false);

    EXPECT_CALL(mock, sd_bus_message_new_signal(_, _, _, _, _)).Times(0);
    EXPECT_CALL(mock, sd_bus_send(_, _, _)).Times(0);
    EXPECT_CALL(mock, sd_bus_emit_properties_changed_strv(_, _, _, _)).Times(0);

    // the same read-out again, then a change only in the fields the
    // interface does not carry
    EXPECT_EQ(publisher.apply(readout, false).kind,
              ReadoutChange::Kind::Unchanged);
    readout.serialNumber = "other";
    readout.catalogueRevision = "other";
    EXPECT_EQ(publisher.apply(readout, false).kind,
              ReadoutChange::Kind::Unchanged);
    EXPECT_EQ(publisher.size(), 1u);
}

TEST(NstReadoutPeriods, TextPairsEachSensorIdWithItsPeriod)
{
    EXPECT_EQ(sensorPeriodsText(gpuReadout()), "1:150 2:150 3:30000");
    // a producer that states none: zeros, still one entry per sensor
    auto none = gpuReadout();
    none.sensorPeriodsMs = {0, 0, 0};
    EXPECT_EQ(sensorPeriodsText(none), "1:0 2:0 3:0");
    // lists of different lengths (not expected): the common part only
    auto shorter = gpuReadout();
    shorter.sensorPeriodsMs = {150};
    EXPECT_EQ(sensorPeriodsText(shorter), "1:150");
    EXPECT_EQ(sensorPeriodsText(tal::nst::DeviceReadout{}), "");
}

TEST_F(NstReadoutTest, APeriodChangeAloneIsOnePropertiesChanged)
{
    auto readout = gpuReadout();
    publisher.apply(readout, false);

    // sensor 3 moved to the priority loop: one PropertiesChanged naming
    // SensorPeriods only, SensorIds untouched
    EXPECT_CALL(mock, sd_bus_message_new_signal(
                          _, _, StrEq(gpuPath),
                          StrEq("org.freedesktop.DBus.Properties"),
                          StrEq("PropertiesChanged")))
        .Times(1);
    EXPECT_CALL(mock, sd_bus_send(_, _, _)).Times(1);
    EXPECT_CALL(mock, sd_bus_emit_properties_changed_strv(_, _, _, _)).Times(0);

    readout.sensorPeriodsMs = {150, 150, 150};
    const auto change = publisher.apply(readout, false);
    EXPECT_EQ(change.kind, ReadoutChange::Kind::Updated);
    EXPECT_EQ(change.changed, (std::vector<std::string>{"SensorPeriods"}));

    const auto& object = *publisher.find(gpuIdentity)->object;
    const Periods periods{{1, 150}, {2, 150}, {3, 150}};
    EXPECT_EQ(object.sensorPeriods(), periods);
    EXPECT_EQ(object.sensorIds(), (std::vector<int32_t>{1, 2, 3}));
}

TEST_F(NstReadoutTest, ASensorWithNoStatedPeriodIsPublishedWithZero)
{
    // a period list shorter than the id list (not expected from the
    // module): every id still has an entry, 0 for the ones not stated
    auto readout = gpuReadout();
    readout.sensorPeriodsMs = {150};
    publisher.apply(readout, false);

    const auto& object = *publisher.find(gpuIdentity)->object;
    const Periods periods{{1, 150}, {2, 0}, {3, 0}};
    EXPECT_EQ(object.sensorPeriods(), periods);
}

TEST_F(NstReadoutTest, RemovalDeletesTheObject)
{
    const auto readout = gpuReadout();
    publisher.apply(readout, false);
    ASSERT_EQ(publisher.size(), 1u);

    EXPECT_CALL(mock, sd_bus_emit_object_removed(_, StrEq(gpuPath))).Times(1);
    EXPECT_EQ(publisher.apply(readout, true).kind,
              ReadoutChange::Kind::Removed);
    EXPECT_EQ(publisher.size(), 0u);
    EXPECT_EQ(publisher.find(gpuIdentity), nullptr);

    // a removal for a device never published is a no-op
    EXPECT_EQ(publisher.apply(readout, true).kind,
              ReadoutChange::Kind::Skipped);
    EXPECT_EQ(publisher.size(), 0u);
}

TEST_F(NstReadoutTest, ReadoutWithoutUrnIsSkipped)
{
    auto readout = gpuReadout();
    readout.deviceUuidv8.clear();
    EXPECT_CALL(mock, sd_bus_emit_object_added(_, _)).Times(0);
    EXPECT_EQ(publisher.apply(readout, false).kind,
              ReadoutChange::Kind::Skipped);
    EXPECT_EQ(publisher.size(), 0u);
}

TEST_F(NstReadoutTest, TwoDevicesAreTwoObjects)
{
    EXPECT_CALL(mock, sd_bus_emit_object_added(_, StrEq(gpuPath))).Times(1);
    EXPECT_CALL(mock, sd_bus_emit_object_added(_, StrEq(smaPath))).Times(1);

    publisher.apply(gpuReadout(), false);
    publisher.apply(smaReadout(), false);

    EXPECT_EQ(publisher.size(), 2u);
    EXPECT_EQ(publisher.find(gpuIdentity)->path, gpuPath);
    EXPECT_EQ(publisher.find(smaIdentity)->path, smaPath);
    EXPECT_EQ(publisher.find(gpuIdentity)->object->schemaId(), 0x100u);
    EXPECT_EQ(publisher.find(smaIdentity)->object->schemaId(), 0x300u);
    EXPECT_TRUE(publisher.find(smaIdentity)->object->knobs().empty());
}

TEST(NstReadoutLifetime, ChangePostedAfterThePublisherIsGoneIsDropped)
{
    NiceMock<sdbusplus::SdBusMock> mock;
    sdbusplus::bus_t bus = sdbusplus::get_mocked_new(&mock);
    tal::nst::DeviceReadoutChanged cb;
    {
        ReadoutPublisher publisher{bus};
        cb = publisher.callback();
        cb(gpuReadout(), false); // alive: publishes
        EXPECT_EQ(publisher.size(), 1u);
    } // the object goes with the publisher (InterfacesRemoved)

    EXPECT_CALL(mock, sd_bus_emit_object_added(_, _)).Times(0);
    cb(gpuReadout(), false); // late post: no publisher, nothing happens
    cb(gpuReadout(), true);
}
