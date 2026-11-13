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

#include "base.h"
#include "platform-environmental.h"

#include "utils.hpp"

#include <sdbusplus/bus.hpp>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#define private public
#define protected public

#include "nsmAltitudePressure.hpp"
#include "nsmEnergy.hpp"
#include "nsmNumericSensorComposite.hpp"
#include "nsmNumericSensorValue_mock.hpp"
#include "nsmPeakPower.hpp"
#include "nsmPower.hpp"
#include "nsmTemp.hpp"
#include "nsmThreshold.hpp"
#include "nsmVoltage.hpp"
#include "test/mockSensorManager.hpp"
#ifdef NVIDIA_SHMEM
#include "sharedMemCommon.hpp"
#endif

// Fixture that initializes the SensorManager singleton so sensor ctors
// (which call SensorManager::getInstance().getObjServer() to publish
// Sensor.Type via Boost-ASIO) succeed under gtest.
namespace
{
struct NumericSensorDevicesStorage
{
    NsmDeviceTable nsmDevices;
};

struct NumericSensorFixtureBase :
    private NumericSensorDevicesStorage,
    public ::testing::Test,
    public SensorManagerTest
{
    NumericSensorFixtureBase() : SensorManagerTest(nsmDevices) {}
    ~NumericSensorFixtureBase() override
    {
        cleanupDeviceSensors(nsmDevices);
    }
};
} // namespace

using nsmTempFixture = NumericSensorFixtureBase;
using nsmPowerFixture = NumericSensorFixtureBase;
using nsmPeakPowerFixture = NumericSensorFixtureBase;
using nsmEnergyFixture = NumericSensorFixtureBase;
using nsmVoltageFixture = NumericSensorFixtureBase;
using nsmAltitudePressureFixture = NumericSensorFixtureBase;
using nsmThresholdFixture = NumericSensorFixtureBase;
using NsmNumericSensorCompositeFixture = NumericSensorFixtureBase;

static auto& bus = utils::DBusHandler::getBus();
static const std::string sensorName("dummy_sensor");
static const std::string sensorType("dummy_type");
static const std::vector<utils::Association>
    associations({{"chassis", "all_sensors",
                   "/xyz/openbmc_project/inventory/dummy_device"}});
static const std::string physicalContexnt("GPU");
static const double maxAllowableValue{std::numeric_limits<double>::infinity()};
static const double maxValue{std::numeric_limits<double>::infinity()};
static const double minValue{std::numeric_limits<double>::lowest()};
static const std::string readingBasis("Headroom");
static const std::string description("dummy_sensor");

TEST_F(nsmTempFixture, GoodGenReq)
{
    nsm::NsmTemp sensor{bus,
                        sensorName,
                        sensorType,
                        1,
                        associations,
                        associations[0].absolutePath,
                        physicalContexnt,
                        nullptr,
                        maxAllowableValue,
                        maxValue,
                        minValue,
                        &readingBasis,
                        &description};

    EXPECT_EQ(sensor.sensorId, 1);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_get_temperature_reading_req*>(msg->payload);
    EXPECT_EQ(command->hdr.command, NSM_GET_TEMPERATURE_READING);
    EXPECT_EQ(command->hdr.data_size, 1);
    EXPECT_EQ(command->sensor_id, 1);
}

TEST_F(nsmTempFixture, GoodHandleResp)
{
    nsm::NsmTemp sensor{bus,
                        sensorName,
                        sensorType,
                        1,
                        associations,
                        associations[0].absolutePath,
                        physicalContexnt,
                        nullptr,
                        maxAllowableValue,
                        maxValue,
                        minValue,
                        &readingBasis,
                        &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_temperature_reading_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint8_t cc = NSM_SUCCESS;
    const uint16_t reason_code = ERR_NULL;
    const double reading{3843.358};

    auto rc = encode_get_temperature_reading_resp(instance_id, cc, reason_code,
                                                  reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(testing::DoubleNear(reading, 0.01),
                                      testing::Gt(0)))
        .Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmTempFixture, BadHandleResp)
{
    nsm::NsmTemp sensor{bus,
                        sensorName,
                        sensorType,
                        1,
                        associations,
                        associations[0].absolutePath,
                        physicalContexnt,
                        nullptr,
                        maxAllowableValue,
                        maxValue,
                        minValue,
                        &readingBasis,
                        &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_temperature_reading_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    uint8_t cc = NSM_ERROR;
    const uint16_t reason_code = ERR_NOT_SUPPORTED;
    const double reading{3843.348};
    uint8_t rc = NSM_SW_SUCCESS;

    rc = sensor.handleResponseMsg(nullptr, msg_size);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);

    rc = sensor.handleResponseMsg(msg, msg_size - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);

    rc = encode_get_temperature_reading_resp(instance_id, cc, reason_code,
                                             reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    cc = sensor.handleResponseMsg(msg, msg_size);
    EXPECT_EQ(cc, NSM_ERROR);
}

TEST_F(nsmPowerFixture, GoodGenReq)
{
    nsm::NsmPower sensor{bus,
                         sensorName,
                         sensorType,
                         1,
                         1,
                         associations,
                         associations[0].absolutePath,
                         physicalContexnt,
                         nullptr,
                         maxAllowableValue,
                         maxValue,
                         minValue,
                         &readingBasis,
                         &description};

    EXPECT_EQ(sensor.sensorId, 1);
    EXPECT_EQ(sensor.averagingInterval, 1);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_get_current_power_draw_req*>(msg->payload);

    EXPECT_EQ(command->hdr.command, NSM_GET_POWER);
    EXPECT_EQ(command->hdr.data_size, 2);
    EXPECT_EQ(command->sensor_id, 1);
    EXPECT_EQ(command->averaging_interval, 1);
}

TEST_F(nsmPowerFixture, GoodHandleResp)
{
    nsm::NsmPower sensor{bus,
                         sensorName,
                         sensorType,
                         1,
                         1,
                         associations,
                         associations[0].absolutePath,
                         physicalContexnt,
                         nullptr,
                         maxAllowableValue,
                         maxValue,
                         minValue,
                         &readingBasis,
                         &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_current_power_draw_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint8_t cc = NSM_SUCCESS;
    const uint16_t reason_code = ERR_NULL;
    const uint32_t reading{34320};

    auto rc = encode_get_current_power_draw_resp(instance_id, cc, reason_code,
                                                 reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(reading / 1000.0, testing::Gt(0)))
        .Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmPowerFixture, BadHandleResp)
{
    nsm::NsmPower sensor{bus,
                         sensorName,
                         sensorType,
                         1,
                         1,
                         associations,
                         associations[0].absolutePath,
                         physicalContexnt,
                         nullptr,
                         maxAllowableValue,
                         maxValue,
                         minValue,
                         &readingBasis,
                         &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_current_power_draw_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    uint8_t cc = NSM_ERR_NOT_READY;
    const uint16_t reason_code = ERR_TIMEOUT;
    const uint32_t reading{34320};
    uint8_t rc = NSM_SW_SUCCESS;

    rc = sensor.handleResponseMsg(nullptr, msg_size);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);

    rc = sensor.handleResponseMsg(msg, msg_size - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);

    rc = encode_get_current_power_draw_resp(instance_id, cc, reason_code,
                                            reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    cc = sensor.handleResponseMsg(msg, msg_size);
    EXPECT_EQ(cc, NSM_ERR_NOT_READY);
}

TEST_F(nsmPeakPowerFixture, GoodGenReq)
{
    nsm::NsmPeakPower sensor{bus, sensorName, sensorType, 1, 1};

    EXPECT_EQ(sensor.sensorId, 1);
    EXPECT_EQ(sensor.averagingInterval, 1);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_get_max_observed_power_req*>(msg->payload);

    EXPECT_EQ(command->hdr.command, NSM_GET_MAX_OBSERVED_POWER);
    EXPECT_EQ(command->hdr.data_size, 2);
    EXPECT_EQ(command->sensor_id, 1);
    EXPECT_EQ(command->averaging_interval, 1);
}

TEST_F(nsmPeakPowerFixture, GoodHandleResp)
{
    nsm::NsmPeakPower sensor{bus, sensorName, sensorType, 1, 1};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_max_observed_power_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint8_t cc = NSM_SUCCESS;
    const uint16_t reason_code = ERR_NULL;
    const uint32_t reading{34320};

    auto rc = encode_get_max_observed_power_resp(instance_id, cc, reason_code,
                                                 reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(reading / 1000.0, testing::Gt(0)))
        .Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmPeakPowerFixture, BadHandleResp)
{
    nsm::NsmPeakPower sensor{bus, sensorName, sensorType, 1, 1};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_max_observed_power_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    uint8_t cc = NSM_ERR_NOT_READY;
    const uint16_t reason_code = ERR_TIMEOUT;
    const uint32_t reading{34320};
    uint8_t rc = NSM_SW_SUCCESS;

    rc = sensor.handleResponseMsg(nullptr, msg_size);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);

    rc = sensor.handleResponseMsg(msg, msg_size - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);

    rc = encode_get_max_observed_power_resp(instance_id, cc, reason_code,
                                            reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    cc = sensor.handleResponseMsg(msg, msg_size);
    EXPECT_EQ(cc, NSM_ERR_NOT_READY);
}

TEST_F(nsmEnergyFixture, GoodGenReq)
{
    nsm::NsmEnergy sensor{bus,
                          sensorName,
                          sensorType,
                          1,
                          associations,
                          associations[0].absolutePath,
                          physicalContexnt,
                          nullptr,
                          maxAllowableValue,
                          maxValue,
                          minValue,
                          &readingBasis,
                          &description};

    EXPECT_EQ(sensor.sensorId, 1);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_get_current_energy_count_req*>(msg->payload);

    EXPECT_EQ(command->hdr.command, NSM_GET_ENERGY_COUNT);
    EXPECT_EQ(command->hdr.data_size, 1);
    EXPECT_EQ(command->sensor_id, 1);
}

TEST_F(nsmEnergyFixture, GoodHandleResp)
{
    nsm::NsmEnergy sensor{bus,
                          sensorName,
                          sensorType,
                          1,
                          associations,
                          associations[0].absolutePath,
                          physicalContexnt,
                          nullptr,
                          maxAllowableValue,
                          maxValue,
                          minValue,
                          &readingBasis,
                          &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size =
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_energy_count_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint8_t cc = NSM_SUCCESS;
    const uint16_t reason_code = ERR_NULL;
    const uint64_t reading{34320907};
    double readingInJoules = (double)reading / 1000.0;

    auto rc = encode_get_current_energy_count_resp(instance_id, cc, reason_code,
                                                   reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(readingInJoules, testing::Gt(0)))
        .Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmEnergyFixture, BadHandleResp)
{
    nsm::NsmEnergy sensor{bus,
                          sensorName,
                          sensorType,
                          1,
                          associations,
                          associations[0].absolutePath,
                          physicalContexnt,
                          nullptr,
                          maxAllowableValue,
                          maxValue,
                          minValue,
                          &readingBasis,
                          &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size =
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_energy_count_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    uint8_t cc = NSM_ERROR;
    const uint16_t reason_code = ERR_NOT_SUPPORTED;
    const uint64_t reading{34320907};
    uint8_t rc = NSM_SW_SUCCESS;

    rc = sensor.handleResponseMsg(nullptr, msg_size);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);

    rc = sensor.handleResponseMsg(msg, msg_size - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);

    rc = encode_get_current_energy_count_resp(instance_id, cc, reason_code,
                                              reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    cc = sensor.handleResponseMsg(msg, msg_size);
    EXPECT_EQ(cc, NSM_ERROR);
}

TEST_F(nsmVoltageFixture, GoodGenReq)
{
    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           associations[0].absolutePath,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};

    EXPECT_EQ(sensor.sensorId, 1);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_get_voltage_req*>(msg->payload);

    EXPECT_EQ(command->hdr.command, NSM_GET_VOLTAGE);
    EXPECT_EQ(command->hdr.data_size, 1);
    EXPECT_EQ(command->sensor_id, 1);
}

TEST_F(nsmVoltageFixture, GoodHandleResp)
{
    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           associations[0].absolutePath,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_voltage_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint8_t cc = NSM_SUCCESS;
    const uint16_t reason_code = ERR_NULL;
    const uint32_t reading{4345787};

    auto rc = encode_get_voltage_resp(instance_id, cc, reason_code, reading,
                                      msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(reading / 1'000'000.0, testing::Gt(0)))
        .Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmVoltageFixture, BadHandleResp)
{
    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           associations[0].absolutePath,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_voltage_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    uint8_t cc = NSM_ERR_NOT_READY;
    const uint16_t reason_code = ERR_TIMEOUT;
    const uint32_t reading{4345787};
    uint8_t rc = NSM_SW_SUCCESS;

    rc = sensor.handleResponseMsg(nullptr, msg_size);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);

    rc = sensor.handleResponseMsg(msg, msg_size - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);

    rc = encode_get_voltage_resp(instance_id, cc, reason_code, reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    cc = sensor.handleResponseMsg(msg, msg_size);
    EXPECT_EQ(cc, NSM_ERR_NOT_READY);
}

// Regression for nvbug 7092153: the shared-memory producer must be keyed on
// the caller-supplied chassis_association (mirroring NsmPower), not an empty
// string. An empty key caused the first valid sample to be rejected by
// nv-shmem for sensors/voltage/* paths.
TEST_F(nsmVoltageFixture, GoodHandleResp_WithChassisAssociation)
{
    const std::string chassisAssoc{
        "/xyz/openbmc_project/inventory/chassis/HGX_Chassis_0"};
#ifdef NVIDIA_SHMEM
    nsm_shmem_utils::SharedMemoryManager::telemetryData.clear();
#endif
    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           chassisAssoc,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};

#ifdef NVIDIA_SHMEM
    // NsmVoltage builds an internal NsmNumericSensorShmem whose ctor emits an
    // initial NaN sample keyed on chassisAssoc. Asserting the TAL cache entry
    // directly catches regressions where chassis_association is silently
    // dropped — the mock-based updateReading() assertions below cannot detect
    // that because replacing sensorValue with a mock removes the shmem child.
    ASSERT_FALSE(nsm_shmem_utils::SharedMemoryManager::telemetryData.empty());
    EXPECT_EQ(nsm_shmem_utils::SharedMemoryManager::telemetryData.back()
                  .associatedEntityPath,
              chassisAssoc);
#endif

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();
    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_voltage_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint32_t reading{4345787};

    auto rc = encode_get_voltage_resp(instance_id, NSM_SUCCESS, ERR_NULL,
                                      reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(reading / 1'000'000.0, testing::Gt(0)))
        .Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmVoltageFixture, BadHandleResp_WithChassisAssociation_WritesNaN)
{
    const std::string chassisAssoc{
        "/xyz/openbmc_project/inventory/chassis/HGX_Chassis_0"};
#ifdef NVIDIA_SHMEM
    nsm_shmem_utils::SharedMemoryManager::telemetryData.clear();
#endif
    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           chassisAssoc,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};

#ifdef NVIDIA_SHMEM
    // See sibling GoodHandleResp_WithChassisAssociation for rationale —
    // replacing sensorValue with a mock removes the shmem child, so the
    // ctor-time TAL cache entry is the only direct evidence that
    // chassis_association was threaded through.
    ASSERT_FALSE(nsm_shmem_utils::SharedMemoryManager::telemetryData.empty());
    EXPECT_EQ(nsm_shmem_utils::SharedMemoryManager::telemetryData.back()
                  .associatedEntityPath,
              chassisAssoc);
#endif

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();
    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_voltage_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint32_t reading{4345787};

    auto rc = encode_get_voltage_resp(instance_id, NSM_ERR_NOT_READY,
                                      ERR_TIMEOUT, reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value,
                updateReading(testing::NanSensitiveDoubleEq(
                                  std::numeric_limits<double>::quiet_NaN()),
                              testing::Gt(0)))
        .Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

#ifdef NVIDIA_SHMEM
// Uses the real shared-memory observer (no mock): the startup and error
// samples must publish NaN with rc=1 and tombstone bytes, never a cast of NaN.
TEST_F(nsmVoltageFixture, ShmemPublishesTombstoneForInvalidReadings)
{
    const std::string chassisAssoc{
        "/xyz/openbmc_project/inventory/chassis/HGX_Chassis_0"};
    const std::vector<uint8_t> tombstone(sizeof(uint32_t), 0xFF);
    auto& telemetry = nsm_shmem_utils::SharedMemoryManager::telemetryData;
    telemetry.clear();

    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           chassisAssoc,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};

    ASSERT_EQ(telemetry.size(), 1u);
    EXPECT_EQ(telemetry.back().rc, 1);
    EXPECT_EQ(telemetry.back().rawData, tombstone);
    EXPECT_TRUE(std::isnan(std::get<double>(telemetry.back().value)));

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_voltage_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());

    // 49760976 uV = 49.760976 V -> 49760 mV = 0x0000C260
    telemetry.clear();
    ASSERT_EQ(encode_get_voltage_resp(30, NSM_SUCCESS, ERR_NULL, 49760976, msg),
              NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.handleResponseMsg(msg, msg_size), NSM_SUCCESS);
    ASSERT_EQ(telemetry.size(), 1u);
    EXPECT_EQ(telemetry.back().rc, 0);
    EXPECT_EQ(telemetry.back().rawData,
              (std::vector<uint8_t>{0x60, 0xC2, 0x00, 0x00}));

    telemetry.clear();
    ASSERT_EQ(
        encode_get_voltage_resp(30, NSM_ERR_NOT_READY, ERR_TIMEOUT, 0, msg),
        NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.handleResponseMsg(msg, msg_size), NSM_ERR_NOT_READY);
    ASSERT_EQ(telemetry.size(), 1u);
    EXPECT_EQ(telemetry.back().rc, 1);
    EXPECT_EQ(telemetry.back().rawData, tombstone);
    EXPECT_TRUE(std::isnan(std::get<double>(telemetry.back().value)));
}
#endif

TEST_F(nsmAltitudePressureFixture, GoodGenReq)
{
    nsm::NsmAltitudePressure sensor{
        bus,     sensorName,        sensorType, associations, physicalContexnt,
        nullptr, maxAllowableValue, maxValue,   minValue};

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);

    EXPECT_EQ(command->command, NSM_GET_ALTITUDE_PRESSURE);
    EXPECT_EQ(command->data_size, 0);
}

TEST_F(nsmAltitudePressureFixture, GoodHandleResp)
{
    nsm::NsmAltitudePressure sensor{
        bus,     sensorName,        sensorType, associations, physicalContexnt,
        nullptr, maxAllowableValue, maxValue,   minValue};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_altitude_pressure_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint8_t cc = NSM_SUCCESS;
    const uint16_t reason_code = ERR_NULL;
    const uint32_t reading{9834};

    auto rc = encode_get_altitude_pressure_resp(instance_id, cc, reason_code,
                                                reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(reading * 100.0, 0)).Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmAltitudePressureFixture, BadHandleResp)
{
    nsm::NsmAltitudePressure sensor{
        bus,     sensorName,        sensorType, associations, physicalContexnt,
        nullptr, maxAllowableValue, maxValue,   minValue};

    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();

    sensor.sensorValue = value;

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_get_altitude_pressure_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    uint8_t cc = NSM_ERR_NOT_READY;
    const uint16_t reason_code = ERR_TIMEOUT;
    const uint32_t reading{9380};
    uint8_t rc = NSM_SW_SUCCESS;

    rc = sensor.handleResponseMsg(nullptr, msg_size);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);

    rc = sensor.handleResponseMsg(msg, msg_size - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);

    rc = encode_get_altitude_pressure_resp(instance_id, cc, reason_code,
                                           reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    cc = sensor.handleResponseMsg(msg, msg_size);
    EXPECT_EQ(cc, NSM_ERR_NOT_READY);
}

TEST_F(nsmThresholdFixture, GoodGenReq)
{
    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();
    nsm::NsmThreshold sensor{sensorName, sensorType, 1, value};

    EXPECT_EQ(sensor.sensorId, 1);

    const uint8_t eid{12};
    const uint8_t instance_id{15};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_read_thermal_parameter_req*>(msg->payload);

    EXPECT_EQ(command->hdr.command, NSM_READ_THERMAL_PARAMETER);
    EXPECT_EQ(command->hdr.data_size, 1);
    EXPECT_EQ(command->parameter_id, 1);
}

TEST_F(nsmThresholdFixture, GoodHandleResp)
{
    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();
    nsm::NsmThreshold sensor{sensorName, sensorType, 1, value};

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_read_thermal_parameter_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    const uint8_t cc = NSM_SUCCESS;
    const uint16_t reason_code = ERR_NULL;
    const int32_t reading{-40};

    auto rc = encode_read_thermal_parameter_resp(instance_id, cc, reason_code,
                                                 reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_CALL(*value, updateReading(reading, 0)).Times(1);

    sensor.handleResponseMsg(msg, msg_size);
}

TEST_F(nsmThresholdFixture, BadHandleResp)
{
    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();
    nsm::NsmThreshold sensor{sensorName, sensorType, 1, value};

    static constexpr size_t msg_size = sizeof(nsm_msg_hdr) +
                                       sizeof(nsm_read_thermal_parameter_resp);
    std::array<char, msg_size> request{};
    auto msg = reinterpret_cast<nsm_msg*>(request.data());
    const uint8_t instance_id{30};
    uint8_t cc = NSM_ERR_NOT_READY;
    const uint16_t reason_code = ERR_TIMEOUT;
    const int32_t reading{85};
    uint8_t rc = NSM_SW_SUCCESS;

    rc = sensor.handleResponseMsg(nullptr, msg_size);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);

    rc = sensor.handleResponseMsg(msg, msg_size - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);

    rc = encode_read_thermal_parameter_resp(instance_id, cc, reason_code,
                                            reading, msg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    cc = sensor.handleResponseMsg(msg, msg_size);
    EXPECT_EQ(cc, NSM_ERR_NOT_READY);
}

// =============================================================================
// NsmNumericSensorComposite Tests
// =============================================================================

static auto& compositeBus = utils::DBusHandler::getBus();
static const std::string
    compositePath("/xyz/openbmc_project/sensors/power/composite_test");
static const std::string compositePhysicalContext("GPU");
static const std::string compositeImplementation("PhysicalSensor");

TEST_F(NsmNumericSensorCompositeFixture, Constructor_CreatesObject)
{
    std::string name = "composite_power";
    std::string type = "NSM_Power";
    std::vector<utils::Association> associations = {
        {"chassis", "all_sensors",
         "/xyz/openbmc_project/inventory/dummy_device"}};

    nsm::NsmNumericSensorComposite sensor(
        compositeBus, name, associations, type, compositePath,
        compositePhysicalContext, compositeImplementation
#ifdef NVIDIA_SHMEM
        ,
        nullptr
#endif
    );
    EXPECT_EQ(sensor.getName(), name);
    EXPECT_EQ(sensor.getType(), type);
}

TEST_F(NsmNumericSensorCompositeFixture,
       UpdateCompositeReading_SingleChild_SetsValue)
{
    std::string name = "composite_power2";
    std::string type = "NSM_Power";
    std::string path = "/xyz/openbmc_project/sensors/power/composite_test2";
    std::vector<utils::Association> associations = {
        {"chassis", "all_sensors",
         "/xyz/openbmc_project/inventory/dummy_device"}};

    nsm::NsmNumericSensorComposite sensor(compositeBus, name, associations,
                                          type, path, compositePhysicalContext,
                                          compositeImplementation
#ifdef NVIDIA_SHMEM
                                          ,
                                          nullptr
#endif
    );
    // Update with a single child value
    sensor.updateCompositeReading("child1", 100.0);
}

TEST_F(NsmNumericSensorCompositeFixture,
       UpdateCompositeReading_MultipleChildren_UpdatesAll)
{
    std::string name = "composite_power3";
    std::string type = "NSM_Power";
    std::string path = "/xyz/openbmc_project/sensors/power/composite_test3";
    std::vector<utils::Association> associations;

    nsm::NsmNumericSensorComposite sensor(compositeBus, name, associations,
                                          type, path, compositePhysicalContext,
                                          compositeImplementation
#ifdef NVIDIA_SHMEM
                                          ,
                                          nullptr
#endif
    );
    // Update multiple children
    sensor.updateCompositeReading("child1", 50.0);
    sensor.updateCompositeReading("child2", 75.0);
    sensor.updateCompositeReading("child1", 60.0); // Update existing child
}

// When any child value is NaN, updateCompositeReading sets totalValue to NaN
// (hits the hasNaN branch) and writes NaN to valueIntf.
TEST_F(NsmNumericSensorCompositeFixture,
       UpdateCompositeReading_NaNChild_SetsNaN)
{
    std::string name = "composite_power4";
    std::string type = "NSM_Power";
    std::string path = "/xyz/openbmc_project/sensors/power/composite_test4";
    std::vector<utils::Association> associations;

    nsm::NsmNumericSensorComposite sensor(compositeBus, name, associations,
                                          type, path, compositePhysicalContext,
                                          compositeImplementation
#ifdef NVIDIA_SHMEM
                                          ,
                                          nullptr
#endif
    );
    // First child valid — sets nextUpdateTimestamp to a future value
    sensor.updateCompositeReading("child1", 50.0);

    // Reset timestamp window so the NaN update reaches valueIntf
    sensor.nextUpdateTimestamp = 0;

    // Second child is NaN → triggers hasNaN=true branch; totalValue = NaN
    sensor.updateCompositeReading("child2",
                                  std::numeric_limits<double>::quiet_NaN());

    // The composite value on the D-Bus interface should now be NaN
    EXPECT_TRUE(std::isnan(sensor.valueIntf->value()));
}

// =============================================================================
// getSensorType() tests — covers inline virtual override in each hpp
// =============================================================================

TEST_F(nsmTempFixture, GetSensorType)
{
    nsm::NsmTemp sensor{bus,
                        sensorName,
                        sensorType,
                        1,
                        associations,
                        associations[0].absolutePath,
                        physicalContexnt,
                        nullptr,
                        maxAllowableValue,
                        maxValue,
                        minValue,
                        &readingBasis,
                        &description};
    EXPECT_EQ(sensor.getSensorType(), "temperature");
}

TEST_F(nsmPowerFixture, GetSensorType)
{
    nsm::NsmPower sensor{bus,
                         sensorName,
                         sensorType,
                         1,
                         1,
                         associations,
                         associations[0].absolutePath,
                         physicalContexnt,
                         nullptr,
                         maxAllowableValue,
                         maxValue,
                         minValue,
                         &readingBasis,
                         &description};
    EXPECT_EQ(sensor.getSensorType(), "power");
}

TEST_F(nsmPeakPowerFixture, GetSensorType)
{
    nsm::NsmPeakPower sensor{bus, sensorName, sensorType, 1, 1};
    EXPECT_EQ(sensor.getSensorType(), "peak_power");
}

TEST_F(nsmEnergyFixture, GetSensorType)
{
    nsm::NsmEnergy sensor{bus,
                          sensorName,
                          sensorType,
                          1,
                          associations,
                          associations[0].absolutePath,
                          physicalContexnt,
                          nullptr,
                          maxAllowableValue,
                          maxValue,
                          minValue,
                          &readingBasis,
                          &description};
    EXPECT_EQ(sensor.getSensorType(), "energy");
}

TEST_F(nsmVoltageFixture, GetSensorType)
{
    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           associations[0].absolutePath,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};
    EXPECT_EQ(sensor.getSensorType(), "voltage");
}

TEST_F(nsmAltitudePressureFixture, GetSensorType)
{
    nsm::NsmAltitudePressure sensor{
        bus,     sensorName,        sensorType, associations, physicalContexnt,
        nullptr, maxAllowableValue, maxValue,   minValue};
    EXPECT_EQ(sensor.getSensorType(), "altitude");
}

TEST_F(nsmThresholdFixture, GetSensorType)
{
    auto value = std::make_shared<MockNsmNumericSensorValueAggregate>();
    nsm::NsmThreshold sensor{sensorName, sensorType, 1, value};
    EXPECT_EQ(sensor.getSensorType(), "threshold");
}

// =============================================================================
// PeakPowerSensorBuilder::makeAggregator() — public builder in nsmPeakPower.hpp
// =============================================================================

// genRequestMsg failure: instanceId > NSM_INSTANCE_MAX makes
// encode_get_max_observed_power_req fail → if(rc) TRUE → return nullopt.
// Covers lines 58-61 in nsmPeakPower.cpp.
TEST_F(nsmPeakPowerFixture, BadGenReq_InvalidInstanceId_ReturnsNullopt)
{
    nsm::NsmPeakPower sensor{bus, sensorName, sensorType, 1, 1};
    // NSM_INSTANCE_MAX + 1 causes encode to fail
    auto request = sensor.genRequestMsg(1, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// genRequestMsg failure: instanceId > NSM_INSTANCE_MAX makes
// encode_get_current_power_draw_req fail → if(rc) TRUE → return nullopt.
// Covers lines 72,74-75 in nsmPower.cpp.
TEST_F(nsmPowerFixture, BadGenReq_InvalidInstanceId_ReturnsNullopt)
{
    nsm::NsmPower sensor{bus,
                         sensorName,
                         sensorType,
                         1,
                         1,
                         associations,
                         associations[0].absolutePath,
                         physicalContexnt,
                         nullptr,
                         maxAllowableValue,
                         maxValue,
                         minValue,
                         &readingBasis,
                         &description};
    auto request = sensor.genRequestMsg(1, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// genRequestMsg failure: instanceId > NSM_INSTANCE_MAX makes
// encode_get_altitude_pressure_req fail → if(rc) TRUE → return nullopt.
// Covers lines 36,38-39 in nsmAltitudePressure.cpp.
TEST_F(nsmAltitudePressureFixture, BadGenReq_InvalidInstanceId_ReturnsNullopt)
{
    nsm::NsmAltitudePressure sensor{
        bus,     sensorName,        sensorType, associations, physicalContexnt,
        nullptr, maxAllowableValue, maxValue,   minValue};
    auto request = sensor.genRequestMsg(1, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// genRequestMsg failure: instanceId > NSM_INSTANCE_MAX makes
// encode_get_current_energy_count_req fail → if(rc) TRUE → return nullopt.
// Covers lines 67,69-70 in nsmEnergy.cpp.
TEST_F(nsmEnergyFixture, BadGenReq_InvalidInstanceId_ReturnsNullopt)
{
    nsm::NsmEnergy sensor{bus,
                          sensorName,
                          sensorType,
                          1,
                          associations,
                          associations[0].absolutePath,
                          physicalContexnt,
                          nullptr,
                          maxAllowableValue,
                          maxValue,
                          minValue,
                          &readingBasis,
                          &description};
    auto request = sensor.genRequestMsg(1, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// genRequestMsg failure: instanceId > NSM_INSTANCE_MAX makes
// encode_get_temperature_reading_req fail → if(rc) TRUE → return nullopt.
// Covers lines 66,68-69 in nsmTemp.cpp.
TEST_F(nsmTempFixture, BadGenReq_InvalidInstanceId_ReturnsNullopt)
{
    nsm::NsmTemp sensor{bus,
                        sensorName,
                        sensorType,
                        1,
                        associations,
                        associations[0].absolutePath,
                        physicalContexnt,
                        nullptr,
                        maxAllowableValue,
                        maxValue,
                        minValue,
                        &readingBasis,
                        &description};
    auto request = sensor.genRequestMsg(1, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// genRequestMsg failure: instanceId > NSM_INSTANCE_MAX makes
// encode_get_voltage_req fail → if(rc) TRUE → return nullopt.
// Covers lines 57,59-60 in nsmVoltage.cpp.
TEST_F(nsmVoltageFixture, BadGenReq_InvalidInstanceId_ReturnsNullopt)
{
    nsm::NsmVoltage sensor{bus,
                           sensorName,
                           sensorType,
                           1,
                           associations,
                           associations[0].absolutePath,
                           physicalContexnt,
                           nullptr,
                           maxAllowableValue,
                           maxValue,
                           minValue,
                           &readingBasis,
                           &description};
    auto request = sensor.genRequestMsg(1, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

TEST_F(nsmPeakPowerFixture, PeakPowerBuilder_MakeAggregator)
{
    nsm::PeakPowerSensorBuilder builder;
    nsm::NumericSensorInfo info;
    info.name = "test_peak_power";
    info.type = "NSM_PeakPower";
    info.priority = false;

    auto aggregator = builder.makeAggregator(info);
    EXPECT_NE(aggregator, nullptr);
}
