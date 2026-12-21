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
#ifdef NVIDIA_SHMEM
#include "nsmCommon/sharedMemCommon.hpp"
#endif

#include <nst/definitions.hpp>

#include <limits>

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
    // The same device type in the role of the GPU SMA and in the role of
    // the SMA of a processor module (a baseboard SMA has that role too).
    MockNsmDevice gpuSma{NSM_DEV_ID_MCTP_BRIDGE, 0,
                         "NSM_DEVICE_INSTANCE_NUMBER", "0",
                         NSM_MCTP_BRIDGE_DEV_ROLE_SXM_SMA};
    MockNsmDevice moduleSma{NSM_DEV_ID_MCTP_BRIDGE, 0,
                            "NSM_DEVICE_INSTANCE_NUMBER", "0",
                            NSM_MCTP_BRIDGE_DEV_ROLE_HPM_SMA};
    // An SMA on an IO board (managed by the BMC).
    MockNsmDevice boardSma{NSM_DEV_ID_MCTP_BRIDGE, 0,
                           "NSM_DEVICE_INSTANCE_NUMBER", "0",
                           NSM_MCTP_BRIDGE_DEV_ROLE_CX_SMA};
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
        nst::definitionFor(sensor("GPU_0_Energy_0", "NSM_Energy", 0), gpu),
        &tal::nst::gpu::energy);
    EXPECT_EQ(
        nst::definitionFor(sensor("GPU_0_Voltage_0", "NSM_Voltage", 0), gpu),
        &tal::nst::gpu::voltage);
}

TEST_F(NstDefinitionsTest, GpuPeakPowerRow)
{
    // The peak value sensor of a power sensor has its own type.
    EXPECT_EQ(nst::definitionFor(
                  sensor("GPU_0_Power_0", "NSM_Power_PeakValue", 0), gpu),
              &tal::nst::gpu::peak_power);
    EXPECT_EQ(nst::definitionFor(
                  sensor("GPU_0_Power_1", "NSM_Power_PeakValue", 1), gpu),
              nullptr);
}

TEST_F(NstDefinitionsTest, GpuSensorsOutsideTheRuleAreNotStreamed)
{
    // Not a mapped type.
    EXPECT_EQ(
        nst::definitionFor(sensor("GPU_0_Current_0", "NSM_Current", 0), gpu),
        nullptr);
    // Mapped type, unmapped id: the GPU voltage is sensor id 0.
    EXPECT_EQ(
        nst::definitionFor(sensor("GPU_0_Voltage_1", "NSM_Voltage", 1), gpu),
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

TEST_F(NstDefinitionsTest, GpuSmaHotSwapControllerRowsByRoleTypeAndId)
{
    // The names are the ones the GPU SMA features give the sensors; the
    // rule does not read them.
    const std::string m = "HGX_ProcessorModule_0_";
    EXPECT_EQ(nst::definitionFor(sensor(m + "HSCC_0_Temp_0", "NSM_Temp", 168),
                                 gpuSma),
              &tal::nst::gpu_sma::hscc_temperature);
    EXPECT_EQ(
        nst::definitionFor(sensor(m + "HSC_0_Temp_0", "NSM_Temp", 192), gpuSma),
        &tal::nst::gpu_sma::hsc_temperature);
    EXPECT_EQ(nst::definitionFor(sensor(m + "HSC_0_Power_0", "NSM_Power", 128),
                                 gpuSma),
              &tal::nst::gpu_sma::hsc_power);
    EXPECT_EQ(nst::definitionFor(sensor(m + "HSCC_0_Power_0", "NSM_Power", 192),
                                 gpuSma),
              &tal::nst::gpu_sma::hscc_power);
    EXPECT_EQ(
        nst::definitionFor(
            sensor(m + "HSC_0_OutputVoltage_0", "NSM_Voltage", 128), gpuSma),
        &tal::nst::gpu_sma::hsc_output_voltage);
    EXPECT_EQ(
        nst::definitionFor(
            sensor(m + "HSC_0_InputVoltage_0", "NSM_Voltage", 192), gpuSma),
        &tal::nst::gpu_sma::hsc_input_voltage);
    EXPECT_EQ(
        nst::definitionFor(
            sensor(m + "HSCC_0_OutputVoltage_0", "NSM_Voltage", 208), gpuSma),
        &tal::nst::gpu_sma::hscc_output_voltage);
    EXPECT_EQ(
        nst::definitionFor(
            sensor(m + "HSCC_0_InputVoltage_0", "NSM_Voltage", 224), gpuSma),
        &tal::nst::gpu_sma::hscc_input_voltage);
    // The die temperature of the GPU SMA keeps its row.
    EXPECT_EQ(nst::definitionFor(sensor("HGX_GPU_SMA_0_Temp_0", "NSM_Temp", 17),
                                 gpuSma),
              &tal::nst::gpu_sma::die_temperature);

    // The same sensor id under another type, and an id next to a mapped one.
    EXPECT_EQ(nst::definitionFor(sensor(m + "X", "NSM_Power", 168), gpuSma),
              nullptr);
    EXPECT_EQ(nst::definitionFor(sensor(m + "X", "NSM_Voltage", 168), gpuSma),
              nullptr);
    EXPECT_EQ(nst::definitionFor(sensor(m + "X", "NSM_Temp", 193), gpuSma),
              nullptr);
    EXPECT_EQ(nst::definitionFor(sensor(m + "X", "NSM_Energy", 128), gpuSma),
              nullptr);
}

TEST_F(NstDefinitionsTest, HotSwapControllerOfAnotherBoardIsNotAGpuSmaRow)
{
    // A baseboard SMA (the role of a processor module SMA) and an IO board
    // SMA have hot-swap controller sensors with the same names and ids.
    const std::string b = "HGX_Baseboard_0_";
    for (MockNsmDevice* other : {&moduleSma, &boardSma, &sma})
    {
        EXPECT_EQ(nst::definitionFor(
                      sensor(b + "HSCC_0_Temp_0", "NSM_Temp", 168), *other),
                  nullptr);
        EXPECT_EQ(nst::definitionFor(
                      sensor(b + "HSC_0_Temp_0", "NSM_Temp", 192), *other),
                  nullptr);
        EXPECT_EQ(nst::definitionFor(
                      sensor(b + "HSC_0_Power_0", "NSM_Power", 128), *other),
                  nullptr);
        EXPECT_EQ(nst::definitionFor(
                      sensor(b + "HSCC_0_Power_0", "NSM_Power", 192), *other),
                  nullptr);
        EXPECT_EQ(nst::definitionFor(
                      sensor(b + "HSC_0_OutputVoltage_0", "NSM_Voltage", 128),
                      *other),
                  nullptr);
    }
    // A GPU has no hot-swap controller rows either.
    EXPECT_EQ(nst::definitionFor(
                  sensor("GPU_0_Voltage_128", "NSM_Voltage", 128), gpu),
              nullptr);
}

TEST_F(NstDefinitionsTest, ProcessorModuleRowsOfTheSmaRoleBySensorId)
{
    const std::string m = "HGX_ProcessorModule_0_";
    EXPECT_EQ(nst::definitionFor(sensor(m + "BusBar_Temp_0", "NSM_Temp", 19),
                                 moduleSma),
              &tal::nst::processor_module::busbar_temperature);
    EXPECT_EQ(nst::definitionFor(
                  sensor(m + "CPU_0_Die_0_Temp_0", "NSM_Temp", 216), moduleSma),
              &tal::nst::processor_module::cpu_die_temperature);
    EXPECT_EQ(nst::definitionFor(sensor(m + "CPU_0_SocTemp_0", "NSM_Temp", 217),
                                 moduleSma),
              &tal::nst::processor_module::cpu_soc_temperature);
    // The three rows it had keep their rule.
    EXPECT_EQ(nst::definitionFor(
                  sensor("HGX_ProcessorModule_SMA_0_Temp_0", "NSM_Temp", 17),
                  moduleSma),
              &tal::nst::processor_module::sma_die_temperature);
    EXPECT_EQ(
        nst::definitionFor(sensor(m + "External_SMA_0_Temp_0", "NSM_Temp", 16),
                           moduleSma),
        &tal::nst::processor_module::external_sma_temperature);
    EXPECT_EQ(nst::definitionFor(sensor(m + "GPU_VR_Temp_0", "NSM_Temp", 18),
                                 moduleSma),
              &tal::nst::processor_module::gpu_vr_temperature);

    // Only temperatures, and only in that role.
    EXPECT_EQ(nst::definitionFor(sensor(m + "X", "NSM_Power", 19), moduleSma),
              nullptr);
    EXPECT_EQ(
        nst::definitionFor(sensor(m + "X", "NSM_Voltage", 216), moduleSma),
        nullptr);
    for (MockNsmDevice* other : {&gpuSma, &boardSma, &sma})
    {
        EXPECT_EQ(nst::definitionFor(
                      sensor(m + "BusBar_Temp_0", "NSM_Temp", 19), *other),
                  nullptr);
        EXPECT_EQ(
            nst::definitionFor(
                sensor(m + "CPU_0_Die_0_Temp_0", "NSM_Temp", 216), *other),
            nullptr);
        EXPECT_EQ(nst::definitionFor(
                      sensor(m + "CPU_0_SocTemp_0", "NSM_Temp", 217), *other),
                  nullptr);
    }
}

TEST_F(NstDefinitionsTest, TotalGpuPowerIsTheCompositeOfTheModuleSma)
{
    const std::string total = totalGpuPowerSensorPath.filename().string();
    EXPECT_EQ(total, "HGX_Chassis_0_TotalGPU_Power_0");
    EXPECT_EQ(nst::definitionForComposite(total, "hmc_hpm_sma"),
              &tal::nst::processor_module::total_gpu_power);
    // The composite of the same name on a baseboard SMA, and on any other
    // device kind, is not the processor module row.
    EXPECT_EQ(nst::definitionForComposite(total, "baseboard_sma"), nullptr);
    EXPECT_EQ(nst::definitionForComposite(total, "bmc_hpm_sma"), nullptr);
    EXPECT_EQ(nst::definitionForComposite(total, "gpu"), nullptr);
    EXPECT_EQ(nst::definitionForComposite(total, ""), nullptr);
    // Another composite of that device kind.
    EXPECT_EQ(nst::definitionForComposite("HGX_Chassis_0_TotalCPU_Power_0",
                                          "hmc_hpm_sma"),
              nullptr);
    EXPECT_EQ(nst::definitionForComposite("", "hmc_hpm_sma"), nullptr);
}

TEST_F(NstDefinitionsTest, AddedRowsKeepTheirCatalogOffsets)
{
    // A receiver decodes a value by (schema id, offset).
    EXPECT_EQ(tal::nst::gpu::voltage.idOffset, 13u);
    EXPECT_EQ(tal::nst::gpu::operating_speed.idOffset, 14u);
    EXPECT_EQ(tal::nst::gpu::dram_operating_speed.idOffset, 15u);
    EXPECT_EQ(tal::nst::gpu_sma::hscc_temperature.idOffset, 2u);
    EXPECT_EQ(tal::nst::gpu_sma::hsc_temperature.idOffset, 3u);
    EXPECT_EQ(tal::nst::gpu_sma::hsc_power.idOffset, 4u);
    EXPECT_EQ(tal::nst::gpu_sma::hscc_power.idOffset, 5u);
    EXPECT_EQ(tal::nst::gpu_sma::hsc_output_voltage.idOffset, 6u);
    EXPECT_EQ(tal::nst::gpu_sma::hsc_input_voltage.idOffset, 7u);
    EXPECT_EQ(tal::nst::gpu_sma::hscc_output_voltage.idOffset, 8u);
    EXPECT_EQ(tal::nst::gpu_sma::hscc_input_voltage.idOffset, 9u);
    EXPECT_EQ(tal::nst::processor_module::busbar_temperature.idOffset, 4u);
    EXPECT_EQ(tal::nst::processor_module::cpu_die_temperature.idOffset, 5u);
    EXPECT_EQ(tal::nst::processor_module::cpu_soc_temperature.idOffset, 6u);
    EXPECT_EQ(tal::nst::processor_module::total_gpu_power.idOffset, 7u);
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

TEST_F(NstDefinitionsTest, BoardSmaStreamsItsDieTemperature)
{
    // Role 2: the SMA of an IO board or of bay C, on the BMC.
    MockNsmDevice boardSma{5, 0, "NSM_DEVICE_INSTANCE_NUMBER", "0", 2};
    EXPECT_EQ(nst::definitionFor(
                  sensor("IO_Board_SMA_0_Temp_0", "NSM_Temp", 17), boardSma),
              &tal::nst::io_board_sma::die_temperature);
    EXPECT_EQ(nst::definitionFor(sensor("Bay_C_SMA_0_Temp_0", "NSM_Temp", 17),
                                 boardSma),
              &tal::nst::bay_c_sma::die_temperature);
    // No other sensor of such a device is a catalog row, and neither
    // is a role 2 device with another name.
    EXPECT_EQ(nst::definitionFor(
                  sensor("IO_Board_SMA_0_Temp_0", "NSM_Temp", 16), boardSma),
              nullptr);
    EXPECT_EQ(nst::definitionFor(
                  sensor("IO_Board_SMA_0_Temp_0", "NSM_Temp", 18), boardSma),
              nullptr);
    EXPECT_EQ(nst::definitionFor(sensor("Other_SMA_0_Temp_0", "NSM_Temp", 17),
                                 boardSma),
              nullptr);
}

TEST_F(NstDefinitionsTest, BayCSmaIsKnownByItsOwnRole)
{
    MockNsmDevice bayC{5, 0, "NSM_DEVICE_INSTANCE_NUMBER", "0",
                       NSM_MCTP_BRIDGE_DEV_ROLE_BAY_C_SMA};
    // The role decides, whatever the entity-manager name is.
    EXPECT_EQ(
        nst::definitionFor(sensor("Bay_C_SMA_0_Temp_0", "NSM_Temp", 17), bayC),
        &tal::nst::bay_c_sma::die_temperature);
    EXPECT_EQ(
        nst::definitionFor(sensor("Any_Name_Temp_0", "NSM_Temp", 17), bayC),
        &tal::nst::bay_c_sma::die_temperature);
    EXPECT_EQ(
        nst::definitionFor(sensor("Bay_C_SMA_0_Temp_0", "NSM_Temp", 16), bayC),
        nullptr);
}

#ifdef NVIDIA_SHMEM
TEST_F(NstDefinitionsTest, PeakValueIsFedOnlyWithARowAndAReading)
{
    const std::string objPath = "/xyz/openbmc_project/sensors/power/GPU_0_Pk";
    auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;
    batch.clear();
    MockNsmDevice discovered{NSM_DEV_ID_GPU, 0, "MCTP_UUID",
                             "11111111-1111-1111-1111-111111111111", 0};

    // No row: nothing is handed to nvidia-tal.
    NsmNumericSensorShmemPeakValue plain{objPath};
    plain.updateReading(410.5);
    EXPECT_TRUE(batch.empty());

    NsmNumericSensorShmemPeakValue peak{objPath};
    peak.setNstFacts(&tal::nst::gpu::peak_power, &discovered);
    // Not a reading.
    peak.updateReading(std::numeric_limits<double>::quiet_NaN());
    EXPECT_TRUE(batch.empty());

    peak.updateReading(410.5);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].devicePath, objPath);
    EXPECT_EQ(batch[0].interface, std::string(PeakValueIntf::interface));
    EXPECT_EQ(batch[0].propName, "PeakValue");
    EXPECT_EQ(std::get<double>(batch[0].value), 410.5);
    EXPECT_EQ(batch[0].rc, 0);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::peak_power);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    batch.clear();
}
#endif

TEST_F(NstDefinitionsTest, OtherDeviceTypesAreNotStreamed)
{
    MockNsmDevice nvswitch{NSM_DEV_ID_SWITCH, 0, "NSM_DEVICE_INSTANCE_NUMBER",
                           "0", 0};
    EXPECT_EQ(nst::definitionFor(sensor("NVSwitch_0_TEMP_0", "NSM_Temp", 0),
                                 nvswitch),
              nullptr);
}

} // namespace

// The period a record states is the loop the sensor is polled in: both
// values are nsmd build options, so they follow the image.
TEST(NstPeriod, FollowsThePollingLoopOfTheSensor)
{
    EXPECT_EQ(nst::periodMs(true), static_cast<uint32_t>(SENSOR_POLLING_TIME));
    EXPECT_EQ(nst::periodMs(false),
              static_cast<uint32_t>(DEFAULT_RR_REFRESH_LIMIT_IN_MS));
}
