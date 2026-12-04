/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

/**
 * The one NST rule nsmd owns (producer contract v3): which catalog
 * row an nsmd numeric sensor is. Registration, identity, held knobs and
 * rebind are the nvidia-tal module's and are tested there
 * (lib/nst/test/nst_module_test.cpp).
 */

#include "test/commonMock.hpp"
#include "test/mockDBusHandler.hpp"

#include <gtest/gtest.h>

using namespace ::testing;

#include "nst/nstDefinitions.hpp"

#include <nst/definitions.hpp>

using namespace nsm;

namespace
{

NumericSensorInfo sensor(const std::string& name, const std::string& type,
                         uint8_t sensorId)
{
    NumericSensorInfo info;
    info.name = name;
    info.type = type;
    info.sensorId = sensorId;
    return info;
}

struct NstDefinitionsTest : testing::Test, utils::DBusTest
{
    MockNsmDevice gpu{NSM_DEV_ID_GPU, 0, "NSM_DEVICE_INSTANCE_NUMBER", "0", 0};
    // SMA / management controller: NSM device type 5 on VR-NVL.
    MockNsmDevice sma{5, 0, "NSM_DEVICE_INSTANCE_NUMBER", "0", 0};
};

TEST_F(NstDefinitionsTest, GpuRowsByTypeAndId)
{
    EXPECT_EQ(nst::definitionFor(sensor("GPU_0_TEMP_0", "NSM_Temp", 0), gpu),
              &tal::nst::gpu::tavg);
    EXPECT_EQ(nst::definitionFor(sensor("GPU_0_TEMP_2", "NSM_Temp", 2), gpu),
              &tal::nst::gpu::tlimit);
    EXPECT_EQ(nst::definitionFor(sensor("GPU_0_Power_0", "NSM_Power", 0), gpu),
              &tal::nst::gpu::power);
    EXPECT_EQ(nst::definitionFor(sensor("GPU_0_DRAM_0", "NSM_Power", 1), gpu),
              &tal::nst::gpu::dram_power);
    EXPECT_EQ(
        nst::definitionFor(
            sensor("HGX_GPU_0/GPURecommendedPowerLimitWatts", "NSM_Power", 5),
            gpu),
        &tal::nst::gpu::recommended_power_limit);
    EXPECT_EQ(
        nst::definitionFor(
            sensor("HGX_GPU_0/GPURecommendedBasePowerWatts", "NSM_Power", 6),
            gpu),
        &tal::nst::gpu::recommended_base_power);
    EXPECT_EQ(
        nst::definitionFor(sensor("GPU_0_Energy_0", "NSM_Energy", 0), gpu),
        &tal::nst::gpu::energy);
}

TEST_F(NstDefinitionsTest, GpuSensorsOutsideTheRuleAreNotStreamed)
{
    // Not a mapped type.
    EXPECT_EQ(nst::definitionFor(sensor("GPU_0_Volt_0", "NSM_Voltage", 0), gpu),
              nullptr);
    // Mapped type, unmapped id.
    EXPECT_EQ(nst::definitionFor(sensor("GPU_0_TEMP_1", "NSM_Temp", 1), gpu),
              nullptr);
    EXPECT_EQ(nst::definitionFor(sensor("GPU_0_Power_2", "NSM_Power", 2), gpu),
              nullptr);
}

TEST_F(NstDefinitionsTest, SmaRowsBySensorIdAndBoardName)
{
    // Stopgap: the entity-manager name decides between the two board schemas.
    EXPECT_EQ(nst::definitionFor(sensor("GPU_SMA_0_TEMP", "NSM_Temp", 17), sma),
              &tal::nst::gpu_sma::die_temperature);
    EXPECT_EQ(nst::definitionFor(
                  sensor("ProcessorModule_0_SMA", "NSM_Temp", 17), sma),
              &tal::nst::processor_module::sma_die_temperature);
    EXPECT_EQ(nst::definitionFor(
                  sensor("ProcessorModule_0_EXT", "NSM_Temp", 16), sma),
              &tal::nst::processor_module::external_sma_temperature);
    EXPECT_EQ(
        nst::definitionFor(sensor("ProcessorModule_0_VR", "NSM_Temp", 18), sma),
        &tal::nst::processor_module::gpu_vr_temperature);
}

TEST_F(NstDefinitionsTest, SmaSensorsOutsideTheRuleAreNotStreamed)
{
    EXPECT_EQ(
        nst::definitionFor(sensor("GPU_SMA_0_TEMP_X", "NSM_Temp", 1), sma),
        nullptr);
    EXPECT_EQ(
        nst::definitionFor(sensor("GPU_SMA_0_Power", "NSM_Power", 17), sma),
        nullptr);
}

TEST_F(NstDefinitionsTest, OtherDeviceTypesAreNotStreamed)
{
    MockNsmDevice nvswitch{NSM_DEV_ID_SWITCH, 0, "NSM_DEVICE_INSTANCE_NUMBER",
                           "0", 0};
    EXPECT_EQ(nst::definitionFor(sensor("NVSwitch_0_TEMP_0", "NSM_Temp", 0),
                                 nvswitch),
              nullptr);
}

} // namespace
