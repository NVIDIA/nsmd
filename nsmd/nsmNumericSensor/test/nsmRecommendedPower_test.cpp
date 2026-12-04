/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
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

#include "base.h"
#include "platform-environmental.h"

#include "nsmNumericSensorValue_mock.hpp"
#include "utils.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#define private public
#define protected public

#include "nsmPowerAggregator.hpp"
#include "nsmRecommendedPower.hpp"

#ifdef NVIDIA_SHMEM
#include "sharedMemCommon.hpp"
#endif
#ifdef ENABLE_NST
#include <nst/definitions.hpp>
#endif

using namespace nsm;
using ::testing::_;

static auto& bus = utils::DBusHandler::getBus();
static const std::string inventoryPath =
    "/xyz/openbmc_project/inventory/system/processors/GPU_0";
static const std::string limitPath =
    "/xyz/openbmc_project/control/GPU_0/GPURecommendedPowerLimitWatts";
static const std::string basePath =
    "/xyz/openbmc_project/control/GPU_0/GPURecommendedBasePowerWatts";

static NumericSensorInfo makeInfo(uint8_t sensorId,
                                  std::vector<utils::Association> associations)
{
    NumericSensorInfo info{};
    info.name = "HGX_GPU_0/Recommended";
    info.type = "NSM_Power";
    info.sensorId = sensorId;
    info.associations = std::move(associations);
    info.chassis_association = inventoryPath;
    info.priority = true;
    info.aggregated = true;
    return info;
}

static const std::vector<utils::Association> recommendedAssociations{
    {"chassis", "computed_power_limits", inventoryPath}};

static NsmRecommendedPowerCapValue*
    capValueOf(const std::shared_ptr<NsmNumericSensor>& sensor)
{
    const auto& objects = sensor->getSensorValueObject()->getObjects();
    if (objects.size() != 1)
    {
        return nullptr;
    }
    return dynamic_cast<NsmRecommendedPowerCapValue*>(objects.front().get());
}

TEST(NsmRecommendedPower, LeafBySensorId)
{
    EXPECT_EQ(recommendedPowerLeaf(5), "GPURecommendedPowerLimitWatts");
    EXPECT_EQ(recommendedPowerLeaf(6), "GPURecommendedBasePowerWatts");
    EXPECT_FALSE(recommendedPowerLeaf(0).has_value());
    EXPECT_FALSE(recommendedPowerLeaf(1).has_value());
    EXPECT_FALSE(recommendedPowerLeaf(7).has_value());
    EXPECT_FALSE(recommendedPowerLeaf(255).has_value());
}

TEST(NsmRecommendedPower, PowerCapValueInitialAndAssociation)
{
    NsmRecommendedPowerCapValue value{bus, limitPath, inventoryPath};

    EXPECT_EQ(value.powerCap(), INVALID_POWER_LIMIT);
    const auto associations = value.associationIntf->associations();
    ASSERT_EQ(associations.size(), 1u);
    EXPECT_EQ(std::get<0>(associations[0]), "");
    EXPECT_EQ(std::get<1>(associations[0]), "computed_power_limits");
    EXPECT_EQ(std::get<2>(associations[0]), inventoryPath);
}

TEST(NsmRecommendedPower, PowerCapValueUpdateReading)
{
    NsmRecommendedPowerCapValue value{bus, limitPath, inventoryPath};

    value.updateReading(450.4);
    EXPECT_EQ(value.powerCap(), 450u);

    value.updateReading(700.5);
    EXPECT_EQ(value.powerCap(), 701u);

    value.updateReading(std::numeric_limits<double>::quiet_NaN());
    EXPECT_EQ(value.powerCap(), INVALID_POWER_LIMIT);

    value.updateReading(300.0);
    EXPECT_EQ(value.powerCap(), 300u);

    value.updateReading(-1.0);
    EXPECT_EQ(value.powerCap(), INVALID_POWER_LIMIT);

    value.updateReading(4294967.0);
    EXPECT_EQ(value.powerCap(), 4294967u);

    value.updateReading(INVALID_POWER_LIMIT / 1000.0);
    EXPECT_EQ(value.powerCap(), INVALID_POWER_LIMIT);
}

TEST(NsmRecommendedPower, FactoryCreatesLimitSensor)
{
    auto sensor = makeRecommendedPowerSensor(
        bus, makeInfo(recommendedPowerLimitSensorId, recommendedAssociations));

    ASSERT_NE(sensor, nullptr);
    EXPECT_NE(std::dynamic_pointer_cast<NsmRecommendedPower>(sensor), nullptr);
    EXPECT_EQ(sensor->getSensorType(), "power");
    auto* capValue = capValueOf(sensor);
    ASSERT_NE(capValue, nullptr);
    EXPECT_EQ(capValue->objectPath(), limitPath);
    EXPECT_EQ(capValue->powerCap(), INVALID_POWER_LIMIT);
}

TEST(NsmRecommendedPower, FactoryCreatesBaseSensor)
{
    auto sensor = makeRecommendedPowerSensor(
        bus, makeInfo(recommendedBasePowerSensorId, recommendedAssociations));

    ASSERT_NE(sensor, nullptr);
    auto* capValue = capValueOf(sensor);
    ASSERT_NE(capValue, nullptr);
    EXPECT_EQ(capValue->objectPath(), basePath);
}

TEST(NsmRecommendedPower, FactorySkipsOtherSensorIds)
{
    EXPECT_EQ(
        makeRecommendedPowerSensor(bus, makeInfo(0, recommendedAssociations)),
        nullptr);
    EXPECT_EQ(
        makeRecommendedPowerSensor(bus, makeInfo(1, recommendedAssociations)),
        nullptr);
}

TEST(NsmRecommendedPower, FactorySkipsWithoutComputedPowerLimits)
{
    EXPECT_EQ(makeRecommendedPowerSensor(
                  bus, makeInfo(recommendedPowerLimitSensorId,
                                {{"chassis", "all_sensors", inventoryPath}})),
              nullptr);
    EXPECT_EQ(makeRecommendedPowerSensor(
                  bus, makeInfo(recommendedBasePowerSensorId, {})),
              nullptr);
}

TEST(NsmRecommendedPower, GenRequestMsgUsesSensorId)
{
    NsmRecommendedPower sensor{bus,         "HGX_GPU_0/Recommended",
                               "NSM_Power", recommendedPowerLimitSensorId,
                               limitPath,   inventoryPath};

    auto request = sensor.genRequestMsg(10, 0);
    ASSERT_TRUE(request.has_value());
    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_get_current_power_draw_req*>(msg->payload);
    EXPECT_EQ(command->hdr.command, NSM_GET_POWER);
    EXPECT_EQ(command->sensor_id, recommendedPowerLimitSensorId);
    EXPECT_EQ(command->averaging_interval, 0);
}

TEST(NsmRecommendedPower, HandleResponseMsgUpdatesPowerCap)
{
    NsmRecommendedPower sensor{bus,         "HGX_GPU_0/Recommended",
                               "NSM_Power", recommendedPowerLimitSensorId,
                               limitPath,   inventoryPath};

    std::vector<uint8_t> response(sizeof(nsm_msg_hdr) +
                                  sizeof(nsm_get_current_power_draw_resp));
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    ASSERT_EQ(encode_get_current_power_draw_resp(0, NSM_SUCCESS, ERR_NULL,
                                                 600000, responseMsg),
              NSM_SW_SUCCESS);

    EXPECT_EQ(sensor.handleResponseMsg(responseMsg, response.size()),
              NSM_SW_SUCCESS);
    auto* capValue = dynamic_cast<NsmRecommendedPowerCapValue*>(
        sensor.getSensorValueObject()->getObjects().front().get());
    ASSERT_NE(capValue, nullptr);
    EXPECT_EQ(capValue->powerCap(), 600u);

    ASSERT_EQ(encode_get_current_power_draw_resp(
                  0, NSM_SUCCESS, ERR_NULL, INVALID_POWER_LIMIT, responseMsg),
              NSM_SW_SUCCESS);
    sensor.handleResponseMsg(responseMsg, response.size());
    EXPECT_EQ(capValue->powerCap(), INVALID_POWER_LIMIT);
}

TEST(NsmRecommendedPower, AggregatorRoutesByTag)
{
    NsmPowerAggregator aggregator{"Power", "NSM_Power", true, 0};
    auto gpuPower = std::make_shared<MockNsmNumericSensorValueAggregate>();
    auto recommended = makeRecommendedPowerSensor(
        bus, makeInfo(recommendedPowerLimitSensorId, recommendedAssociations));
    ASSERT_NE(recommended, nullptr);

    ASSERT_EQ(aggregator.addSensor(0, gpuPower), NSM_SW_SUCCESS);
    ASSERT_EQ(aggregator.addSensor(recommendedPowerLimitSensorId,
                                   recommended->getSensorValueObject()),
              NSM_SW_SUCCESS);

    std::array<uint8_t, sizeof(uint32_t)> sample{};
    size_t sampleLen = 0;
    ASSERT_EQ(encode_aggregate_get_current_power_draw_reading(
                  450000, sample.data(), &sampleLen),
              NSM_SW_SUCCESS);

    EXPECT_CALL(*gpuPower, updateReading(_, _)).Times(0);
    EXPECT_EQ(aggregator.handleSample({recommendedPowerLimitSensorId,
                                       static_cast<uint8_t>(sampleLen),
                                       sample.data(), true}),
              NSM_SW_SUCCESS);
    EXPECT_EQ(capValueOf(recommended)->powerCap(), 450u);
    ::testing::Mock::VerifyAndClearExpectations(gpuPower.get());

    EXPECT_CALL(*gpuPower, updateReading(450.0, _)).Times(1);
    EXPECT_EQ(aggregator.handleSample(
                  {0, static_cast<uint8_t>(sampleLen), sample.data(), true}),
              NSM_SW_SUCCESS);
    EXPECT_EQ(capValueOf(recommended)->powerCap(), 450u);

    aggregator.handleSample({recommendedPowerLimitSensorId, 0, nullptr, false});
    EXPECT_EQ(capValueOf(recommended)->powerCap(), INVALID_POWER_LIMIT);

    ASSERT_EQ(encode_aggregate_get_current_power_draw_reading(
                  450000, sample.data(), &sampleLen),
              NSM_SW_SUCCESS);
    aggregator.handleSample({recommendedPowerLimitSensorId,
                             static_cast<uint8_t>(sampleLen), sample.data(),
                             true});
    EXPECT_EQ(capValueOf(recommended)->powerCap(), 450u);

    ASSERT_EQ(encode_aggregate_get_current_power_draw_reading(
                  INVALID_POWER_LIMIT, sample.data(), &sampleLen),
              NSM_SW_SUCCESS);
    aggregator.handleSample({recommendedPowerLimitSensorId,
                             static_cast<uint8_t>(sampleLen), sample.data(),
                             true});
    EXPECT_EQ(capValueOf(recommended)->powerCap(), INVALID_POWER_LIMIT);
}

#ifdef NVIDIA_SHMEM
TEST(NsmRecommendedPower, NoSharedMemoryRecordWithoutNstFacts)
{
    auto sensor = makeRecommendedPowerSensor(
        bus, makeInfo(recommendedPowerLimitSensorId, recommendedAssociations));
    ASSERT_NE(sensor, nullptr);

    const auto before =
        nsm_shmem_utils::SharedMemoryManager::pendingTelemetryCount();
    sensor->getSensorValueObject()->updateReading(500.0);
    sensor->getSensorValueObject()->updateReading(
        std::numeric_limits<double>::quiet_NaN());
    EXPECT_EQ(nsm_shmem_utils::SharedMemoryManager::pendingTelemetryCount(),
              before);
}

#ifdef ENABLE_NST
TEST(NsmRecommendedPower, NstFactsWriteOneRecordPerReading)
{
    using nsm_shmem_utils::SharedMemoryManager;
    auto sensor = makeRecommendedPowerSensor(
        bus, makeInfo(recommendedPowerLimitSensorId, recommendedAssociations));
    ASSERT_NE(sensor, nullptr);
    sensor->getSensorValueObject()->setNstFacts(
        &tal::nst::gpu::recommended_power_limit, nullptr);

    SharedMemoryManager::telemetryData.clear();
    sensor->getSensorValueObject()->updateReading(450.0);
    ASSERT_EQ(SharedMemoryManager::telemetryData.size(), 1u);
    const auto& valid = SharedMemoryManager::telemetryData[0];
    EXPECT_EQ(valid.devicePath, limitPath);
    EXPECT_EQ(valid.interface, "xyz.openbmc_project.Control.Power.Cap");
    EXPECT_EQ(valid.propName, "PowerCap");
    EXPECT_EQ(valid.rc, 0);
    ASSERT_NE(std::get_if<uint32_t>(&valid.value), nullptr);
    EXPECT_EQ(std::get<uint32_t>(valid.value), 450u);
    EXPECT_EQ(valid.definition, &tal::nst::gpu::recommended_power_limit);
    EXPECT_TRUE(valid.identity.empty());

    sensor->getSensorValueObject()->updateReading(
        std::numeric_limits<double>::quiet_NaN());
    ASSERT_EQ(SharedMemoryManager::telemetryData.size(), 2u);
    EXPECT_EQ(SharedMemoryManager::telemetryData[1].rc, 1);
    EXPECT_EQ(std::get<uint32_t>(SharedMemoryManager::telemetryData[1].value),
              INVALID_POWER_LIMIT);

    SharedMemoryManager::telemetryData.clear();
}
#endif
#endif
