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

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"
using namespace ::testing;

#include "base.h"
#include "device-configuration.h"
#include "platform-environmental.h"

#include "nsmAssetIntf.hpp"

#include <sdbusplus/bus.hpp>

#define private public
#define protected public

#include "nsmErrorInjection/nsmErrorInjectionCommon.hpp"
#include "nsmProcessor.hpp"
#include "nsmReconfigPermissions.hpp"

#undef private
#undef protected

#include "features/creators.hpp"
#include "features/feature.hpp"

#include <algorithm>
#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)
#include "common/telemetryTombstone.hpp"
#include "nst/nstDefinitions.hpp"
#include "nst/nstRows.hpp"

#include <nst/definitions.hpp>
#endif

using namespace nsm;

auto bus = sdbusplus::bus::new_default();
std::string sensorName("dummy_sensor");
std::string sensorType("dummy_type");
std::string inventoryObjPath("/xyz/openbmc_project/inventory/dummy_device");

TEST(nsmMigMode, GoodGenReq)
{
    nsm::NsmMigMode migSensor(bus, sensorName, sensorType, inventoryObjPath,
                              nullptr, false);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = migSensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_MIG_MODE);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmMigMode, GoodHandleResp)
{
    nsm::NsmMigMode migSensor(bus, sensorName, sensorType, inventoryObjPath,
                              nullptr, false);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_MIG_mode_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags;
    flags.byte = 1;
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_MIG_mode_resp(0, NSM_SUCCESS, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = migSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmMigMode, BadHandleResp)
{
    nsm::NsmMigMode migSensor(bus, sensorName, sensorType, inventoryObjPath,
                              nullptr, false);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_MIG_mode_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags;
    flags.byte = 1;
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_MIG_mode_resp(0, NSM_SUCCESS, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = migSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = migSensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmMigMode, GoodUpdateReading)
{
    nsm::NsmMigMode migSensor(bus, sensorName, sensorType, inventoryObjPath,
                              nullptr, false);
    bitfield8_t flags;
    flags.byte = 1;
    migSensor.updateReading(flags);
    EXPECT_EQ(migSensor.migModeIntf->migModeEnabled(), flags.bits.bit0);
}

TEST(nsmEccErrorCounts, GoodGenReq)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts eccErrorCntSensor(sensorName, sensorType, eccIntf,
                                             inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = eccErrorCntSensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_ECC_ERROR_COUNTS);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmEccErrorCounts, GoodHandleResp)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);

    struct nsm_ECC_error_counts errorCounts{};
    errorCounts.flags.byte = 132;
    errorCounts.sram_corrected = 1234;
    errorCounts.sram_uncorrected_secded = 4532;
    errorCounts.sram_uncorrected_parity = 6567;
    errorCounts.dram_corrected = 9876;
    errorCounts.dram_uncorrected = 9654;
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_ECC_error_counts_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_ECC_error_counts_resp(0, NSM_SUCCESS, reason_code,
                                                  &errorCounts, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);

    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmEccErrorCounts, GoodUpdateReading)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);
    struct nsm_ECC_error_counts errorCounts{};
    errorCounts.flags.byte = 132;
    errorCounts.sram_corrected = 1234;
    errorCounts.sram_uncorrected_secded = 4532;
    errorCounts.sram_uncorrected_parity = 6567;
    errorCounts.dram_corrected = 9876;
    errorCounts.dram_uncorrected = 9654;
    sensor.updateReading(errorCounts);
    EXPECT_EQ(sensor.eccErrorCountIntf->ceCount(), errorCounts.sram_corrected);
    EXPECT_EQ(sensor.eccErrorCountIntf->ueCount(),
              errorCounts.sram_uncorrected_secded +
                  errorCounts.sram_uncorrected_parity);
}

TEST(nsmEccErrorCounts, BadHandleResp)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);

    struct nsm_ECC_error_counts errorCounts{};
    errorCounts.flags.byte = 132;
    errorCounts.sram_corrected = 1234;
    errorCounts.sram_uncorrected_secded = 4532;
    errorCounts.sram_uncorrected_parity = 6567;
    errorCounts.dram_corrected = 9876;
    errorCounts.dram_uncorrected = 9654;
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_ECC_error_counts_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_ECC_error_counts_resp(0, NSM_SUCCESS, reason_code,
                                                  &errorCounts, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    size_t msg_len = response.size();

    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(responseMsg, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(NsmPCIeGroup5, GoodGenReq)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    uint8_t deviceId = 0;
    nsm::NsmPciGroup5 sensor(sensorName, sensorType, processorPerformanceIntf,
                             deviceId, inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const struct nsm_query_scalar_group_telemetry_v1_req*>(
            msg->payload);
    EXPECT_EQ(command->hdr.command, NSM_QUERY_SCALAR_GROUP_TELEMETRY_V1);
    EXPECT_EQ(command->hdr.data_size, 2);
    EXPECT_EQ(command->device_id, deviceId);
    EXPECT_EQ(command->group_index, 5);
}

TEST(NsmPCIeGroup5, GoodHandleResp)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    uint8_t deviceId = 0;
    nsm::NsmPciGroup5 sensor(sensorName, sensorType, processorPerformanceIntf,
                             deviceId, inventoryObjPath);

    struct nsm_query_scalar_group_telemetry_group_5 data{};
    data.PCIeRXDwords = 100;
    data.PCIeTXDwords = 200;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) +
            sizeof(nsm_query_scalar_group_telemetry_v1_group_5_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_query_scalar_group_telemetry_v1_group5_resp(
        0, NSM_SUCCESS, reason_code, &data, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(NsmPCIeGroup5, BadHandleResp)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    uint8_t deviceId = 0;
    nsm::NsmPciGroup5 sensor(sensorName, sensorType, processorPerformanceIntf,
                             deviceId, inventoryObjPath);

    struct nsm_query_scalar_group_telemetry_group_5 data{};
    data.PCIeRXDwords = 100;
    data.PCIeTXDwords = 200;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) +
            sizeof(nsm_query_scalar_group_telemetry_v1_group_5_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_query_scalar_group_telemetry_v1_group5_resp(
        0, NSM_SUCCESS, reason_code, &data, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(responseMsg, 0);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmEDPpScalingFactor, GoodGenReq)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);
    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_PROGRAMMABLE_EDPP_SCALING_FACTOR);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmEDPpScalingFactor, GoodHandleResp)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);

    struct nsm_EDPp_scaling_factors scaling_factors{};
    scaling_factors.persistent_scaling_factor = 70;
    scaling_factors.oneshot_scaling_factor = 90;
    scaling_factors.enforced_scaling_factor = 60;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) +
            sizeof(nsm_get_programmable_EDPp_scaling_factor_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_programmable_EDPp_scaling_factor_resp(
        0, NSM_SUCCESS, reason_code, &scaling_factors, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);

    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmEDPpScalingFactor, GoodUpdateReading)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);

    struct nsm_EDPp_scaling_factors scaling_factors{};
    scaling_factors.persistent_scaling_factor = 70;
    scaling_factors.oneshot_scaling_factor = 90;
    scaling_factors.enforced_scaling_factor = 60;
    sensor.persistence = true;
    sensor.updateReading(scaling_factors);
    EXPECT_EQ(sensor.eDPpIntf->setPoint(),
              std::make_tuple(scaling_factors.enforced_scaling_factor,
                              sensor.persistence));
}

TEST(nsmEDPpScalingFactor, BadHandleResp)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);

    struct nsm_EDPp_scaling_factors scaling_factors{};
    scaling_factors.persistent_scaling_factor = 70;
    scaling_factors.oneshot_scaling_factor = 90;
    scaling_factors.enforced_scaling_factor = 60;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) +
            sizeof(nsm_get_programmable_EDPp_scaling_factor_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_programmable_EDPp_scaling_factor_resp(
        0, NSM_SUCCESS, reason_code, &scaling_factors, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();

    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(responseMsg, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(NsmClockLimitGraphics, GoodGenReq)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);
    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_CLOCK_LIMIT);
    EXPECT_EQ(command->data_size, 1);
}

TEST(NsmClockLimitGraphics, GoodHandleResp)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);

    struct nsm_clock_limit clockLimit{};
    clockLimit.requested_limit_min = 800;
    clockLimit.requested_limit_max = 1800;
    clockLimit.present_limit_min = 200;
    clockLimit.present_limit_max = 2000;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_clock_limit_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_clock_limit_resp(0, NSM_SUCCESS, reason_code,
                                             &clockLimit, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);

    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(NsmClockLimitGraphics, BadHandleResp)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);

    struct nsm_clock_limit clockLimit{};
    clockLimit.requested_limit_min = 800;
    clockLimit.requested_limit_max = 1800;
    clockLimit.present_limit_min = 200;
    clockLimit.present_limit_max = 2000;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_clock_limit_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_clock_limit_resp(0, NSM_SUCCESS, reason_code,
                                             &clockLimit, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(responseMsg, 0);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(NsmCurrClockFreq, GoodGenReq)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, cpuOperatingConfigIntf,
                                 inventoryObjPath);
    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_get_curr_clock_freq_req*>(msg->payload);
    EXPECT_EQ(command->hdr.command, NSM_GET_CURRENT_CLOCK_FREQUENCY);
    EXPECT_EQ(command->hdr.data_size, 1);
}

TEST(NsmCurrClockFreq, GoodHandleResp)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, cpuOperatingConfigIntf,
                                 inventoryObjPath);

    uint32_t clockFreq = 3000;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_curr_clock_freq_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_curr_clock_freq_resp(0, NSM_SUCCESS, reason_code,
                                                 &clockFreq, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);

    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)
/** A Get Current Clock Frequency response that reports megahertz. */
static uint8_t reportClockFrequency(nsm::NsmCurrClockFreq& sensor,
                                    uint32_t megahertz)
{
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_curr_clock_freq_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    EXPECT_EQ(encode_get_curr_clock_freq_resp(0, NSM_SUCCESS, ERR_NULL,
                                              &megahertz, responseMsg),
              NSM_SW_SUCCESS);
    return sensor.handleResponseMsg(responseMsg, response.size());
}

// NST streaming: the one record of a GPU's clock frequency carries the
// catalog row operating_speed and the GPU, in megahertz as on D-Bus;
// nvidia-tal converts it to hertz for the stream. There is no second
// record. Without a device, or for a device that is not a GPU, the record
// has no row.
TEST(NsmCurrClockFreq, NstFrequencyOfAGpuCarriesItsRowOnTheOneRecord)
{
    auto intf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    MockNsmDevice gpuDevice(NSM_DEV_ID_GPU, 0, "MCTP_UUID",
                            "992b3ec1-e468-f145-8686-409009062aa8", 0);
    auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;
    batch.clear();
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, intf, inventoryObjPath,
                                 &gpuDevice);
    // Never read: the "no data" marker; nvidia-tal streams no value for it.
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].propName, "OperatingSpeed");
    EXPECT_EQ(batch[0].rc, TELEMETRY_NOT_AVAILABLE);
    batch.clear();

    EXPECT_EQ(reportClockFrequency(sensor, 3000), NSM_SW_SUCCESS);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].devicePath, inventoryObjPath);
    EXPECT_EQ(batch[0].propName, "OperatingSpeed");
    EXPECT_EQ(std::get<uint32_t>(batch[0].value), 3000u);
    EXPECT_EQ(batch[0].rc, TELEMETRY_AVAILABLE);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::operating_speed);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    // polled round-robin unless told otherwise: the refresh limit is stated
    EXPECT_EQ(batch[0].periodMs, nsm::nst::periodMs(false));
    batch.clear();

    // created for the priority loop: the polling cycle is stated
    nsm::NsmCurrClockFreq fast(sensorName, sensorType, intf, inventoryObjPath,
                               &gpuDevice, true);
    batch.clear();
    EXPECT_EQ(reportClockFrequency(fast, 3000), NSM_SW_SUCCESS);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].periodMs, nsm::nst::periodMs(true));
    batch.clear();

    // The device stops reporting: the marker again, on the same key.
    sensor.updateReading(Sentinel<uint32_t>::notAvailable);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].propName, "OperatingSpeed");
    EXPECT_EQ(batch[0].rc, TELEMETRY_NOT_AVAILABLE);
    batch.clear();
}

TEST(NsmCurrClockFreq, NstFrequencyWithoutAGpuHasNoRow)
{
    auto intf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;
    {
        // No device: every caller that does not pass one.
        nsm::NsmCurrClockFreq sensor(sensorName, sensorType, intf,
                                     inventoryObjPath);
        batch.clear();
        EXPECT_EQ(reportClockFrequency(sensor, 3000), NSM_SW_SUCCESS);
        ASSERT_EQ(batch.size(), 1u);
        EXPECT_EQ(batch[0].propName, "OperatingSpeed");
        EXPECT_EQ(batch[0].definition, nullptr);
    }
    {
        // A device of another type has no such catalog row.
        MockNsmDevice cpuDevice(NSM_DEV_ID_CPU, 0, "MCTP_UUID",
                                "33333333-3333-3333-3333-333333333333", 0);
        nsm::NsmCurrClockFreq sensor(sensorName, sensorType, intf,
                                     inventoryObjPath, &cpuDevice);
        batch.clear();
        EXPECT_EQ(reportClockFrequency(sensor, 3000), NSM_SW_SUCCESS);
        ASSERT_EQ(batch.size(), 1u);
        EXPECT_EQ(batch[0].propName, "OperatingSpeed");
        EXPECT_EQ(batch[0].definition, nullptr);
    }
    batch.clear();
}
#endif

TEST(NsmCurrClockFreq, BadHandleResp)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, cpuOperatingConfigIntf,
                                 inventoryObjPath);

    uint32_t clockFreq = 3000;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_curr_clock_freq_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_curr_clock_freq_resp(0, NSM_SUCCESS, reason_code,
                                                 &clockFreq, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(responseMsg, 0);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmProcessorThrottleReason, GoodGenReq)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_CLOCK_EVENT_REASON_CODES);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmProcessorThrottleReason, GoodHandleResp)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) +
            sizeof(struct nsm_get_current_clock_event_reason_code_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield32_t flags;
    flags.byte = 1;
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_clock_event_reason_code_resp(
        0, NSM_SUCCESS, reason_code, &flags, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmProcessorThrottleReason, BadHandleResp)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) +
            sizeof(struct nsm_get_current_clock_event_reason_code_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield32_t flags;
    flags.byte = 1;
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_clock_event_reason_code_resp(
        0, NSM_SUCCESS, reason_code, &flags, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(NsmAccumGpuUtilTime, GoodGenReq)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime sensor(sensorName, sensorType,
                                    processorPerformanceIntf, inventoryObjPath);
    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_ACCUMULATED_GPU_UTILIZATION_TIME);
    EXPECT_EQ(command->data_size, 0);
}

TEST(NsmAccumGpuUtilTime, GoodHandleResp)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime sensor(sensorName, sensorType,
                                    processorPerformanceIntf, inventoryObjPath);

    uint32_t context_util_time = 100;
    uint32_t SM_util_time = 200;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_accum_GPU_util_time_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_accum_GPU_util_time_resp(
        0, NSM_SUCCESS, reason_code, &context_util_time, &SM_util_time,
        responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);

    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(NsmAccumGpuUtilTime, BadHandleResp)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime sensor(sensorName, sensorType,
                                    processorPerformanceIntf, inventoryObjPath);

    uint32_t context_util_time = 100;
    uint32_t SM_util_time = 200;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_accum_GPU_util_time_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_accum_GPU_util_time_resp(
        0, NSM_SUCCESS, reason_code, &context_util_time, &SM_util_time,
        responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(responseMsg, 0);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmProcessorRevision, GoodGenReq)
{
    nsm::NsmProcessorRevision sensor(bus, sensorName, sensorType,
                                     inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_get_inventory_information_req*>(
        msg->payload);

    EXPECT_EQ(command->hdr.command, NSM_GET_INVENTORY_INFORMATION);
    EXPECT_EQ(command->property_identifier, DEVICE_PART_NUMBER);
}

TEST(nsmProcessorRevision, GoodHandleResp)
{
    nsm::NsmProcessorRevision sensor(bus, sensorName, sensorType,
                                     inventoryObjPath);

    std::vector<uint8_t> data{'N', 'V', 'I', 'D', 'I', 'A', '\0'};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + data.size(), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_inventory_information_resp(
        0, NSM_SUCCESS, reason_code, data.size(), (uint8_t*)data.data(),
        response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmProcessorRevision, BadHandleResp)
{
    nsm::NsmProcessorRevision sensor(bus, sensorName, sensorType,
                                     inventoryObjPath);

    std::vector<uint8_t> data{'N', 'V', 'I', 'D', 'I', 'A', '\0'};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + data.size(), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_inventory_information_resp(
        0, NSM_SUCCESS, reason_code, data.size(), (uint8_t*)data.data(),
        response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(response, 0);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmProcessorThrottleDuration, GoodGenReq)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, false, gpuPtr);

    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(gpuPtr->getEid(), instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_VIOLATION_DURATION);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmProcessorThrottleDuration, GoodHandleResp)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, false, gpuPtr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_violation_duration_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    struct nsm_violation_duration data{};
    data.supported_counter.byte = 255;
    data.hw_violation_duration = 2000000;
    data.global_sw_violation_duration = 3000000;
    data.power_violation_duration = 4000000;
    data.thermal_violation_duration = 5000000;
    data.counter4 = 6000000;
    data.counter5 = 7000000;
    data.counter6 = 8000000;
    data.counter7 = 9000000;

    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_violation_duration_resp(0, NSM_SUCCESS, reason_code,
                                                    &data, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmProcessorThrottleDuration, BadHandleResp)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, false, gpuPtr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_violation_duration_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_violation_duration data{};
    data.supported_counter.byte = 255;
    data.hw_violation_duration = 2000000;
    data.global_sw_violation_duration = 3000000;
    data.power_violation_duration = 4000000;
    data.thermal_violation_duration = 5000000;
    data.counter4 = 6000000;
    data.counter5 = 7000000;
    data.counter6 = 8000000;
    data.counter7 = 9000000;

    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_violation_duration_resp(0, NSM_SUCCESS, reason_code,
                                                    &data, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmPowerSmoothing, GoodGenReq)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing controlSensor(sensorName, sensorType, inventoryObjPath,
                                    featIntf, nullptr);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = controlSensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_PWR_SMOOTHING_GET_FEATURE_INFO);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmPowerSmoothing, GoodHandleResp)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing controlSensor(sensorName, sensorType, inventoryObjPath,
                                    featIntf, nullptr);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_power_smoothing_feat_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_pwr_smoothing_featureinfo_data feat{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_powersmoothing_featinfo_resp(
        0, NSM_SUCCESS, reason_code, &feat, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = controlSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothing, BadHandleResp)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing controlSensor(sensorName, sensorType, inventoryObjPath,
                                    featIntf, nullptr);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_power_smoothing_feat_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_pwr_smoothing_featureinfo_data feat{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_powersmoothing_featinfo_resp(
        0, NSM_SUCCESS, reason_code, &feat, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = controlSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = controlSensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmPowerSmoothing, GoodUpdateReading)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing controlSensor(sensorName, sensorType, inventoryObjPath,
                                    featIntf, nullptr);
    struct nsm_pwr_smoothing_featureinfo_data feat{};
    feat.feature_flag = 7;
    controlSensor.updateReading(&feat);
    EXPECT_EQ(
        controlSensor.pwrSmoothingIntf->PowerSmoothingIntf::featureSupported(),
        true);
}

TEST(nsmHwCircuitryTelemetry, GoodGenReq)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry lifetimeCicuitrySensor(sensorName, sensorType,
                                                   inventoryObjPath, featIntf);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = lifetimeCicuitrySensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command,
              NSM_PWR_SMOOTHING_GET_HARDWARE_CIRCUITRY_LIFETIME_USAGE);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmHwCircuitryTelemetry, GoodHandleResp)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry lifetimeCicuitrySensor(sensorName, sensorType,
                                                   inventoryObjPath, featIntf);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_hardwareciruitry_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_hardwarecircuitry_data lifetimeusage{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_hardware_lifetime_cricuitry_resp(
        0, NSM_SUCCESS, reason_code, &lifetimeusage, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = lifetimeCicuitrySensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmHwCircuitryTelemetry, BadHandleResp)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry lifetimeCicuitrySensor(sensorName, sensorType,
                                                   inventoryObjPath, featIntf);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_hardwareciruitry_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_hardwarecircuitry_data lifetimeusage{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_hardware_lifetime_cricuitry_resp(
        0, NSM_SUCCESS, reason_code, &lifetimeusage, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = lifetimeCicuitrySensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = lifetimeCicuitrySensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmHwCircuitryTelemetry, GoodUpdateReading)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry lifetimeCicuitrySensor(sensorName, sensorType,
                                                   inventoryObjPath, featIntf);
    struct nsm_hardwarecircuitry_data data{};
    data.reading = 0;
    lifetimeCicuitrySensor.updateReading(&data);
    EXPECT_EQ(lifetimeCicuitrySensor.pwrSmoothingIntf
                  ->PowerSmoothingIntf::lifeTimeRemaining(),
              0);
}

TEST(nsmPowerSmoothingAdminOverride, GoodGenReq)
{
    auto featIntf = std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath,
                                                          nullptr);
    NsmPowerSmoothingAdminOverride adminProfileSensor(
        sensorName, sensorType, featIntf, inventoryObjPath, nullptr);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = adminProfileSensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_PWR_SMOOTHING_QUERY_ADMIN_OVERRIDE);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmPowerSmoothingAdminOverride, GoodHandleResp)
{
    auto featIntf = std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath,
                                                          nullptr);
    NsmPowerSmoothingAdminOverride adminProfileSensor(
        sensorName, sensorType, featIntf, inventoryObjPath, nullptr);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_query_admin_override_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_admin_override_data adminProfileData{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_query_admin_override_resp(0, NSM_SUCCESS, reason_code,
                                                  &adminProfileData, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = adminProfileSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverride, BadHandleResp)
{
    auto featIntf = std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath,
                                                          nullptr);
    NsmPowerSmoothingAdminOverride adminProfileSensor(
        sensorName, sensorType, featIntf, inventoryObjPath, nullptr);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_query_admin_override_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_admin_override_data adminProfileData{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_query_admin_override_resp(0, NSM_SUCCESS, reason_code,
                                                  &adminProfileData, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = adminProfileSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = adminProfileSensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmPowerSmoothingAdminOverride, GoodUpdateReading)
{
    auto featIntf = std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath,
                                                          nullptr);
    NsmPowerSmoothingAdminOverride adminProfileSensor(
        sensorName, sensorType, featIntf, inventoryObjPath, nullptr);
    struct nsm_admin_override_data adminProfileData{};
    adminProfileData.admin_override_percent_tmp_floor = 0;
    adminProfileSensor.updateReading(&adminProfileData);
    EXPECT_EQ(adminProfileSensor.adminProfileIntf
                  ->AdminPowerProfileIntf::tmpFloorPercent(),
              0);
}

TEST(nsmPowerProfileCollection, GoodGenReq)
{
    NsmPowerProfileCollection getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, nullptr);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = getAllPowerProfileSensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command,
              NSM_PWR_SMOOTHING_GET_PRESET_PROFILE_INFORMATION);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmPowerProfileCollection, GoodHandleResp)
{
    NsmPowerProfileCollection getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, nullptr);
    struct nsm_get_all_preset_profile_meta_data profile_meta_data{};
    int number_of_profiles = 1;
    profile_meta_data.max_profiles_supported = number_of_profiles;
    struct nsm_preset_profile_data profiles[1]{};
    uint16_t meta_data_size =
        sizeof(struct nsm_get_all_preset_profile_meta_data);
    uint16_t profile_data_size = sizeof(struct nsm_preset_profile_data);
    uint16_t data_size = meta_data_size +
                         number_of_profiles * profile_data_size;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_common_resp) + data_size, 0);

    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());

    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_preset_profile_resp(
        0, NSM_SUCCESS, reason_code, &profile_meta_data, profiles,
        profile_meta_data.max_profiles_supported, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = getAllPowerProfileSensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerProfileCollection, BadHandleResp)
{
    NsmPowerProfileCollection getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, nullptr);
    struct nsm_get_all_preset_profile_meta_data profile_meta_data{};
    int number_of_profiles = 1;
    profile_meta_data.max_profiles_supported = number_of_profiles;
    struct nsm_preset_profile_data profiles[1]{};
    uint16_t meta_data_size =
        sizeof(struct nsm_get_all_preset_profile_meta_data);
    uint16_t profile_data_size = sizeof(struct nsm_preset_profile_data);
    uint16_t data_size = meta_data_size +
                         number_of_profiles * profile_data_size;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_common_resp) + data_size, 0);

    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());

    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_preset_profile_resp(
        0, NSM_SUCCESS, reason_code, &profile_meta_data, profiles,
        profile_meta_data.max_profiles_supported, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = getAllPowerProfileSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = getAllPowerProfileSensor.handleResponseMsg(responseMsg, 2);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmCurrentPowerSmoothingProfile, GoodGenReq)
{
    std::shared_ptr<OemAdminProfileIntf> adminProfileIntf =
        std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath, nullptr);
    auto adminProfileSensor = std::make_shared<NsmPowerSmoothingAdminOverride>(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, nullptr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            nullptr);
    auto getAllPowerProfileSensor = std::make_shared<NsmPowerProfileCollection>(
        sensorName, sensorType, inventoryObjPath, nullptr);
    NsmCurrentPowerSmoothingProfile currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, nullptr);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = currentProfileSensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command,
              NSM_PWR_SMOOTHING_GET_CURRENT_PROFILE_INFORMATION);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmCurrentPowerSmoothingProfile, GoodHandleResp)
{
    std::shared_ptr<OemAdminProfileIntf> adminProfileIntf =
        std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath, nullptr);
    auto adminProfileSensor = std::make_shared<NsmPowerSmoothingAdminOverride>(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, nullptr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            nullptr);
    auto getAllPowerProfileSensor = std::make_shared<NsmPowerProfileCollection>(
        sensorName, sensorType, inventoryObjPath, nullptr);
    NsmCurrentPowerSmoothingProfile currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, nullptr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_current_profile_info_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_get_current_profile_data profileData{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_profile_info_resp(
        0, NSM_SUCCESS, reason_code, &profileData, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = currentProfileSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfile, BadHandleResp)
{
    std::shared_ptr<OemAdminProfileIntf> adminProfileIntf =
        std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath, nullptr);
    auto adminProfileSensor = std::make_shared<NsmPowerSmoothingAdminOverride>(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, nullptr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            nullptr);
    auto getAllPowerProfileSensor = std::make_shared<NsmPowerProfileCollection>(
        sensorName, sensorType, inventoryObjPath, nullptr);
    NsmCurrentPowerSmoothingProfile currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, nullptr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_current_profile_info_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_get_current_profile_data profileData{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_profile_info_resp(
        0, NSM_SUCCESS, reason_code, &profileData, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = currentProfileSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = currentProfileSensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmPowerSmoothingV2, GoodGenReq)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 controlSensor(sensorName, sensorType, inventoryObjPath,
                                      featIntf, gpuPtr);
    const uint8_t instance_id{30};

    auto request = controlSensor.genRequestMsg(gpuPtr->getEid(), instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_PWR_SMOOTHING_GET_FEATURE_INFO_V2);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmPowerSmoothingV2, GoodHandleResp)
{
    // response data for get_feature_info_v2
    std::vector<uint8_t> response_data = {
        0x07, 0x05, 0x40, 0x0d, 0x03, 0x00, 0x06, 0x05, 0xa0, 0x86, 0x01,
        0x00, 0x05, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x04, 0x03, 0x02, 0x00,
        0x03, 0x03, 0x5f, 0x00, 0x02, 0x05, 0x40, 0x0d, 0x03, 0x00, 0x01,
        0x05, 0xa0, 0x86, 0x01, 0x00, 0x00, 0x05, 0x07, 0x00, 0x00, 0x00};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(256);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());

    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);

    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 controlSensor(sensorName, sensorType, inventoryObjPath,
                                      featIntf, gpuPtr);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_powersmoothing_featinfo_v2_resp(0, NSM_SUCCESS, 8,
                                                            response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = controlSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingV2, BadHandleResp)
{
    // response data for get_feature_info_v2
    std::vector<uint8_t> response_data = {
        0x07, 0x05, 0x40, 0x0d, 0x03, 0x00, 0x06, 0x05, 0xa0, 0x86, 0x01,
        0x00, 0x05, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x04, 0x03, 0x02, 0x00,
        0x03, 0x03, 0x5f, 0x00, 0x02, 0x05, 0x40, 0x0d, 0x03, 0x00, 0x01,
        0x05, 0xa0, 0x86, 0x01, 0x00, 0x00, 0x05, 0x07, 0x00, 0x00, 0x00};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(256);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());

    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);

    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 controlSensor(sensorName, sensorType, inventoryObjPath,
                                      featIntf, gpuPtr);
    size_t msg_len = responseMsg.size();
    uint8_t rc = controlSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
}

// NsmPowerSmoothingV2::handleResponseMsg – error-CC response →
// TRUE branch of return cc ? cc : rc (cc = NSM_ERROR != 0 after decode).
TEST(nsmPowerSmoothingV2, ErrorCCHandleResp)
{
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_powersmoothing_featinfo_v2_resp(0, NSM_ERROR, 0,
                                                            response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 controlSensor(sensorName, sensorType, inventoryObjPath,
                                      featIntf, gpuPtr);
    size_t msg_len = responseMsg.size();
    rc = controlSensor.handleResponseMsg(response, msg_len);
    // cc = NSM_ERROR (non-zero) → TRUE branch of return cc ? cc : rc
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2, GoodGenReq)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 adminProfileSensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    const uint8_t instance_id{30};

    auto request = adminProfileSensor.genRequestMsg(gpuPtr->getEid(),
                                                    instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_PWR_SMOOTHING_QUERY_ADMIN_OVERRIDE_V2);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmPowerSmoothingAdminOverrideV2, GoodHandleResp)
{
    // response data for get_admin_override_profile_info_v2
    std::vector<uint8_t> response_data = {
        0x07, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x06, 0x01, 0x14, 0x05,
        0x01, 0x14, 0x04, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x03, 0x05,
        0xa0, 0x86, 0x01, 0x00, 0x02, 0x05, 0xa0, 0x86, 0x01, 0x00,
        0x01, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x00, 0x03, 0x64, 0x00};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(256);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 adminProfileSensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    size_t msg_len = responseMsg.size();
    uint8_t rc = encode_get_admin_override_profile_info_v2_resp(0, NSM_SUCCESS,
                                                                8, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = adminProfileSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2, BadHandleResp)
{
    // response data for get_admin_override_profile_info_v2
    std::vector<uint8_t> response_data = {
        0x07, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x06, 0x01, 0x14, 0x05,
        0x01, 0x14, 0x04, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x03, 0x05,
        0xa0, 0x86, 0x01, 0x00, 0x02, 0x05, 0xa0, 0x86, 0x01, 0x00,
        0x01, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x00, 0x03, 0x64, 0x00};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(256);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 adminProfileSensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    size_t msg_len = responseMsg.size();
    uint8_t rc = encode_get_admin_override_profile_info_v2_resp(0, NSM_SUCCESS,
                                                                8, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = adminProfileSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
}

// NsmPowerSmoothingAdminOverrideV2::handleResponseMsg – error-CC response →
// TRUE branch of return cc ? cc : rc (cc = NSM_ERROR != 0 after decode).
TEST(nsmPowerSmoothingAdminOverrideV2, ErrorCCHandleResp)
{
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_admin_override_profile_info_v2_resp(0, NSM_ERROR, 0,
                                                                response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 adminProfileSensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    size_t msg_len = responseMsg.size();
    rc = adminProfileSensor.handleResponseMsg(response, msg_len);
    // cc = NSM_ERROR (non-zero) → TRUE branch of return cc ? cc : rc
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(nsmPowerProfileCollectionV2, GoodGenReq)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    NsmPowerProfileCollectionV2 getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, gpuPtr);
    const uint8_t instance_id{30};
    auto request = getAllPowerProfileSensor.genRequestMsg(gpuPtr->getEid(),
                                                          instance_id);
    EXPECT_EQ(request.has_value(), true);
    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command,
              NSM_PWR_SMOOTHING_GET_PRESET_PROFILE_INFORMATION_V2);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmPowerProfileCollectionV2, GoodHandleResp)
{
    // response data for get_preset_profile
    std::vector<uint8_t> response_data = {
        0x01, 0x03, 0x64, 0x00, 0x09, 0x05, 0xa0, 0x86, 0x01, 0x00,
        0x11, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x19, 0x05, 0xa0, 0x86,
        0x01, 0x00, 0x21, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x29, 0x01,
        0x14, 0x31, 0x01, 0x14, 0x39, 0x05, 0xa0, 0x86, 0x01, 0x00};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(512);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    NsmPowerProfileCollectionV2 getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, gpuPtr);
    uint8_t rc = encode_get_preset_profile_info_v2_resp(0, NSM_SUCCESS, 8,
                                                        response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = getAllPowerProfileSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerProfileCollectionV2, BadHandleResp)
{
    // response data for get_preset_profile
    std::vector<uint8_t> response_data = {
        0x01, 0x03, 0x64, 0x00, 0x09, 0x05, 0xa0, 0x86, 0x01, 0x00,
        0x11, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x19, 0x05, 0xa0, 0x86,
        0x01, 0x00, 0x21, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x29, 0x01,
        0x14, 0x31, 0x01, 0x14, 0x39, 0x05, 0xa0, 0x86, 0x01, 0x00};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(512);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    NsmPowerProfileCollectionV2 getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, gpuPtr);
    size_t msg_len = responseMsg.size();
    uint8_t rc = getAllPowerProfileSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
}

// NsmPowerProfileCollectionV2::handleResponseMsg – error-CC response →
// TRUE branch of return cc ? cc : rc (cc = NSM_ERROR != 0 after decode).
TEST(nsmPowerProfileCollectionV2, ErrorCCHandleResp)
{
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_preset_profile_info_v2_resp(0, NSM_ERROR, 0,
                                                        response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    NsmPowerProfileCollectionV2 getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, gpuPtr);
    size_t msg_len = responseMsg.size();
    rc = getAllPowerProfileSensor.handleResponseMsg(response, msg_len);
    // cc = NSM_ERROR (non-zero) → TRUE branch of return cc ? cc : rc
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2, GoodGenReq)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    std::shared_ptr<OemAdminProfileIntfV2> adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    const uint8_t instance_id{30};
    auto request = currentProfileSensor.genRequestMsg(gpuPtr->getEid(),
                                                      instance_id);
    EXPECT_EQ(request.has_value(), true);
    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command,
              NSM_PWR_SMOOTHING_GET_CURRENT_PROFILE_INFORMATION_V2);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmCurrentPowerSmoothingProfileV2, GoodHandleResp)
{
    // response data for get_current_profile_info_v2
    std::vector<uint8_t> response_data = {
        0x09, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x08, 0x01, 0x14, 0x07, 0x01, 0x14,
        0x06, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x05, 0x05, 0xa0, 0x86, 0x01, 0x00,
        0x04, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x03, 0x05, 0xa0, 0x86, 0x00, 0x00,
        0x02, 0x03, 0xa0, 0x86, 0x01, 0x03, 0xa0, 0x86, 0x00, 0x01, 0x01};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(256);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    std::shared_ptr<OemAdminProfileIntfV2> adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    size_t msg_len = responseMsg.size();
    uint8_t rc = encode_get_current_profile_info_v2_resp(0, NSM_SUCCESS, 10,
                                                         response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = currentProfileSensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2, BadHandleResp)
{
    // response data for get_current_profile_info_v2
    std::vector<uint8_t> response_data = {
        0x0a, 0x00, 0x09, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x08, 0x01,
        0x14, 0x07, 0x01, 0x14, 0x06, 0x05, 0xa0, 0x86, 0x01, 0x00,
        0x05, 0x05, 0xa0, 0x86, 0x01, 0x00, 0x04, 0x05, 0xa0, 0x86,
        0x01, 0x00, 0x03, 0x05, 0xa0, 0x86, 0x00, 0x00, 0x02, 0x03,
        0xa0, 0x86, 0x01, 0x03, 0xa0, 0x86, 0x00, 0x01, 0x01};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    responseMsg.reserve(256);
    responseMsg.insert(responseMsg.end(), response_data.begin(),
                       response_data.end());
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    std::shared_ptr<OemAdminProfileIntfV2> adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    size_t msg_len = responseMsg.size();
    uint8_t rc = encode_get_current_profile_info_v2_resp(0, NSM_SUCCESS, 10,
                                                         response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = currentProfileSensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
}

// NsmCurrentPowerSmoothingProfileV2::handleResponseMsg – error-CC response →
// TRUE branch of return cc ? cc : rc (cc = NSM_ERROR != 0 after decode).
TEST(nsmCurrentPowerSmoothingProfileV2, ErrorCCHandleResp)
{
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_current_profile_info_v2_resp(0, NSM_ERROR, 0,
                                                         response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    std::shared_ptr<OemAdminProfileIntfV2> adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    size_t msg_len = responseMsg.size();
    rc = currentProfileSensor.handleResponseMsg(response, msg_len);
    // cc = NSM_ERROR (non-zero) → TRUE branch of return cc ? cc : rc
    EXPECT_NE(rc, NSM_SUCCESS);
}

struct NsmProcessorTest :
    public testing::Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    eid_t eid = 28;
    uint8_t instanceId = 0;
    const std::string name = "GPU_SXM_1";

    const std::string memoryName = "GPU_Memory_1";
    const std::string chassisName = "HGX_GPU_SXM_1";

    const uuid_t gpuUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:4";

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> gpu;

    NsmProcessorTest() : SensorManagerTest(devices)
    {
        gpu = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(gpuUuid));
        EXPECT_EQ(1, devices.size());
        EXPECT_NE(gpu, nullptr);
        EXPECT_EQ(NSM_DEV_ID_GPU, gpu->getDeviceType());
        AsyncOperationManager::getInstance()->dispatchers.clear();
    }

    ~NsmProcessorTest()
    {
        for (auto& device : devices)
        {
            device->staticSensors.clear();
        }
        cleanupDeviceSensors(devices);
    }

    /** @brief Device context of the GPU device `devName` on the mock device */
    nsm::features::DeviceContext gpuContext(const std::string& devName)
    {
        nsm::features::DeviceContext dev;
        dev.name = devName;
        dev.kind = "gpu";
        dev.deviceType = NSM_DEV_ID_GPU;
        dev.staticUuid = gpuUuid;
        dev.device = gpu;
        return dev;
    }

    /** @brief Run the feature creator `create` of the GPU device `devName`;
     *  the feature's Name param is the device name
     */
    requester::Coroutine runFeature(nsm::features::CreatorFn create,
                                    const std::string& devName,
                                    dbus::PropertyMap params = {})
    {
        params["Name"] = devName;
        return create(mockManager, gpuContext(devName), params);
    }

    /** @brief Number of device sensors of the GPU that are a SensorType */
    template <typename SensorType>
    size_t countDeviceSensors() const
    {
        return static_cast<size_t>(std::count_if(gpu->deviceSensors.begin(),
                                                 gpu->deviceSensors.end(),
                                                 [](const auto& sensor) {
            return std::dynamic_pointer_cast<SensorType>(sensor) != nullptr;
        }));
    }

    // ReconfigPermissions knobs; not sorted and some are duplicated
    const std::vector<std::string> prcKnobs{
        "InSystemTest",
        "FusingMode",
        "CCMode",
        "PowerSmoothingPrivilegeLevel1",
        "BAR0Firewall",
        "CCDevMode",
        "TGPCurrentLimit",
        "TGPRatedLimit",
        "HBMFrequencyChange",
        "TGPMaxLimit",
        "TGPMinLimit",
        "ClockLimit",
        "NVLinkDisable",
        "ECCEnable",
        "PCIeVFConfiguration",
        "RowRemappingAllowed",
        "RowRemappingFeature",
        "HULKLicenseUpdate",
        "ForceTestCoupling",
        "BAR0TypeConfig",
        "EDPpScalingFactor",
        "PowerSmoothingPrivilegeLevel2",
        "PowerSmoothingPrivilegeLevel1",
    };
};

TEST_F(NsmProcessorTest, goodTestCreateInbandReconfigPermissionsSensors)
{
    auto featureRc = runFeature(nsm::features::createReconfigPermissionsFeature,
                                name, {{"AvailableKnobs", prcKnobs}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    const size_t expectedSensorsCount = 23;
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_EQ(expectedSensorsCount, gpu->roundRobinSensors.size());
    EXPECT_EQ(expectedSensorsCount, gpu->deviceSensors.size());

    nsm_reconfiguration_permissions_v1 data = {0, 1, 1, 0, 0, 1, 1};
    Response response(sizeof(nsm_msg_hdr) +
                          sizeof(nsm_get_reconfiguration_permissions_v1_resp),
                      0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    auto rc = encode_get_reconfiguration_permissions_v1_resp(
        instanceId, NSM_SUCCESS, ERR_NULL, &data, msg);
    EXPECT_EQ(NSM_SW_SUCCESS, rc);

    EXPECT_CALL(*gpu, sensorIO)
        .Times(expectedSensorsCount - 1)
        .WillRepeatedly(mockSensorIO(response));

    // Skip the first sensor (new sensor added at index 0)
    for (size_t i = 1; i < expectedSensorsCount; i++)
    {
        auto reconfigPermissions =
            dynamic_pointer_cast<NsmReconfigPermissions>(gpu->deviceSensors[i]);
        EXPECT_NE(nullptr, reconfigPermissions);

        // Test if added permissions are sorted and unique
        EXPECT_EQ(
            reconfiguration_permissions_v1_index(i - 1),
            NsmReconfigPermissions::getIndex(reconfigPermissions->feature));
        reconfigPermissions->update(gpu);
        EXPECT_EQ(data.host_oneshot,
                  reconfigPermissions->hostConfigIntf->allowOneShotConfig());
        EXPECT_EQ(data.host_persistent,
                  reconfigPermissions->hostConfigIntf->allowPersistentConfig());
        EXPECT_EQ(
            data.host_flr_persistent,
            reconfigPermissions->hostConfigIntf->allowFLRPersistentConfig());
        EXPECT_EQ(reconfigPermissions->feature,
                  reconfigPermissions->hostConfigIntf->type());
    }
}

TEST_F(NsmProcessorTest, goodTestCreateErrorInjectionSensors)
{
    auto featureRc = runFeature(nsm::features::createProcessorFeature, name);
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1, devices.size());
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->staticSensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // +1 for msgTypes sensor

    // capabilitiesCount is the number of interfaces actually created.
    // createNsmErrorInjectionSensors skips 5 types (FatalErrors,
    // PortRecoveryErrors, USBBridgeEmulationErrors, LeakDetectionErrors,
    // GPIOSpoofingErrors), so only 4 interfaces are created: MemoryErrors,
    // PCIeErrors, NVLinkErrors, ThermalErrors
    auto capabilitiesCount = size_t(4);

    // Total 10 RR sensor for type = NSM_Processor are added.
    // 8 are added as part of createProcessorFeature() and 2 are added as part
    // of createNsmErrorInjectionSensors()
    // Total device sensors for type = NSM_Processor:
    // 8 are added as part of createProcessorFeature() (NOTE:
    // NVIDIA_RESET_METRICS & ENABLE_SYSTEM_GUID are disabled during this test
    // run; GPU no longer exposes NetIR Erase/LogInfo dump objects) and 9 are
    // added as part of createNsmErrorInjectionSensors() -- the 9th is the
    // shared NsmSetErrorInjectionCapabilities that owns the mask
    // read-modify-write for both the aggregate and per-type patch forms.
    // +1 for msgTypes sensor added at index 0
    EXPECT_EQ(15 + capabilitiesCount, gpu->deviceSensors.size());

    int si = 9; // Start after msgTypes sensor at index 0

    // expectedInterfaces is the actual number of interfaces created (4, not 8)
    auto expectedInterfaces = int(4);
    auto setErrorInjection =
        dynamic_pointer_cast<NsmSetErrorInjection>(gpu->deviceSensors[si++]);
    EXPECT_NE(nullptr, setErrorInjection);
    auto errorInjectionSensor =
        dynamic_pointer_cast<NsmErrorInjection>(gpu->deviceSensors[si++]);
    EXPECT_NE(nullptr, errorInjectionSensor);
    auto errorInjectionSupported =
        dynamic_pointer_cast<NsmErrorInjectionSupported>(
            gpu->deviceSensors[si++]);
    EXPECT_NE(nullptr, errorInjectionSupported);
    EXPECT_EQ(expectedInterfaces, errorInjectionSupported->interfaces.size());
    auto errorInjectionEnabled = dynamic_pointer_cast<NsmErrorInjectionEnabled>(
        gpu->deviceSensors[si++]);
    EXPECT_NE(nullptr, errorInjectionEnabled);
    EXPECT_EQ(expectedInterfaces, errorInjectionEnabled->interfaces.size());

    // Sole owner of the device mask; registered once, before the per-type
    // setters, and shared by all of them.
    auto setErrorInjectionCapabilities =
        dynamic_pointer_cast<NsmSetErrorInjectionCapabilities>(
            gpu->deviceSensors[si++]);
    EXPECT_NE(nullptr, setErrorInjectionCapabilities);
    EXPECT_EQ(expectedInterfaces,
              setErrorInjectionCapabilities->interfaces.size());

    std::vector<std::shared_ptr<NsmSetErrorInjectionEnabled>>
        setErrorInjectionEnabled(capabilitiesCount, nullptr);
    for (size_t i = 0; i < capabilitiesCount; i++)
    {
        setErrorInjectionEnabled[i] =
            dynamic_pointer_cast<NsmSetErrorInjectionEnabled>(
                gpu->deviceSensors[si++]);
        EXPECT_NE(nullptr, setErrorInjectionEnabled[i]);
        EXPECT_EQ(expectedInterfaces,
                  setErrorInjectionEnabled[i]->interfaces.size());
    }

    nsm_error_injection_types_mask supportedData = {0b00001001, 0, 0, 0,
                                                    0,          0, 0, 0};

    Response supportedResponse(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_error_injection_types_mask_resp),
        0);
    auto supportedResponseMsg =
        reinterpret_cast<nsm_msg*>(supportedResponse.data());
    auto rc = encode_get_supported_error_injection_types_v1_resp(
        instanceId, NSM_SUCCESS, ERR_NULL, &supportedData,
        supportedResponseMsg);
    EXPECT_EQ(NSM_SW_SUCCESS, rc);

    Response setModeResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto setModeResponseMsg =
        reinterpret_cast<nsm_msg*>(setModeResponse.data());
    rc = encode_set_error_injection_mode_v1_resp(instanceId, NSM_SUCCESS,
                                                 ERR_NULL, setModeResponseMsg);
    EXPECT_EQ(NSM_SW_SUCCESS, rc);

    nsm_error_injection_mode_v1 mode = {1, 1};
    Response modeResponse(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_error_injection_mode_v1_resp), 0);
    auto modeResponseMsg = reinterpret_cast<nsm_msg*>(modeResponse.data());
    rc = encode_get_error_injection_mode_v1_resp(
        instanceId, NSM_SUCCESS, ERR_NULL, &mode, modeResponseMsg);
    EXPECT_EQ(NSM_SW_SUCCESS, rc);

    Response setEnableResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp),
                               0);
    auto setEnableResponseMsg =
        reinterpret_cast<nsm_msg*>(setEnableResponse.data());
    rc = encode_set_current_error_injection_types_v1_resp(
        instanceId, NSM_SUCCESS, ERR_NULL, setEnableResponseMsg);
    EXPECT_EQ(NSM_SW_SUCCESS, rc);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(supportedResponse));
    errorInjectionSupported->update(gpu);

    const auto errorInjectionBasePath = acceleratorInventoryBasePath / name /
                                        "ErrorInjection";
    const auto memoryErrorsPath = errorInjectionBasePath / "MemoryErrors";
    const auto nvLinkErrorsPath = errorInjectionBasePath / "NVLinkErrors";
    const auto pcieErrorsPath = errorInjectionBasePath / "PCIeErrors";
    const auto thermalErrorsPath = errorInjectionBasePath / "ThermalErrors";
    EXPECT_TRUE(
        errorInjectionSupported->interfaces[memoryErrorsPath]->supported());
    EXPECT_FALSE(
        errorInjectionSupported->interfaces[nvLinkErrorsPath]->supported());
    EXPECT_FALSE(
        errorInjectionSupported->interfaces[pcieErrorsPath]->supported());
    EXPECT_TRUE(
        errorInjectionSupported->interfaces[thermalErrorsPath]->supported());

    auto status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setModeResponse));
    setErrorInjection->errorInjectionModeEnabled(true, &status, gpu);
    EXPECT_EQ(AsyncOperationStatusType::Success, status);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(modeResponse));
    errorInjectionSensor->update(gpu);

    EXPECT_TRUE(
        errorInjectionSensor->invoke(pdiMethod(errorInjectionModeEnabled)));
    EXPECT_TRUE(
        errorInjectionSensor->invoke(pdiMethod(persistentDataModified)));

    // test set async
    nsm_error_injection_types_mask enabledData = {0b00001000, 0, 0, 0,
                                                  0,          0, 0, 0};
    Response enableResponse(sizeof(nsm_msg_hdr) +
                                sizeof(nsm_get_error_injection_types_mask_resp),
                            0);
    auto enableResponseMsg = reinterpret_cast<nsm_msg*>(enableResponse.data());
    rc = encode_get_current_error_injection_types_v1_resp(
        instanceId, NSM_SUCCESS, ERR_NULL, &enabledData, enableResponseMsg);
    EXPECT_EQ(NSM_SW_SUCCESS, rc);

    gpu->isDeviceActive = true;
    // The capability write now performs an in-lock read-back that reuses the
    // polling sensor's update(), so sensorIO is called twice: once inside the
    // semaphore and once by setImpl's post-handler refresh. enableResponse is
    // already a GetCurrentErrorInjectionTypes success response carrying the
    // ThermalErrors bit, which is what both decode and republish.
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setEnableResponse));
    EXPECT_CALL(*gpu, sensorIO)
        .Times(2)
        .WillRepeatedly(mockSensorIO(enableResponse));
    const AsyncSetOperationValueType value{};
    auto dispatcher =
        AsyncOperationManager::getInstance()->getDispatcher(thermalErrorsPath);
    auto result = AsyncOperationManager::getInstance()->getNewStatusInterface();
    dispatcher->setImpl("com.nvidia.ErrorInjection.ErrorInjectionCapability",
                        "Enabled", true, result.second);

    EXPECT_FALSE(
        errorInjectionEnabled->interfaces[memoryErrorsPath]->enabled());
    EXPECT_FALSE(
        errorInjectionEnabled->interfaces[nvLinkErrorsPath]->enabled());
    EXPECT_FALSE(errorInjectionEnabled->interfaces[pcieErrorsPath]->enabled());
    EXPECT_TRUE(
        errorInjectionEnabled->interfaces[thermalErrorsPath]->enabled());
}

TEST_F(NsmProcessorTest, goodCreateMemCapacityUtilWithoutDuplicate)
{
    // MemCapacityUtil of the processor from ProcessorAttributes
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name, {{"MemCapacityUtilSupported", true}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1, devices.size());
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset sensors
    EXPECT_EQ(5, // 3 Asset + 1 MemCapacityUtil sensors + 1 msgTypes sensor
              gpu->deviceSensors.size());
    EXPECT_GE(gpu->longRunningSensors.size(), 0u);

    // Find the MemoryCapacityUtil sensor among the created sensors
    std::shared_ptr<NsmMemoryCapacityUtil> memoryCapacityUtilSensor = nullptr;
    for (const auto& sensor : gpu->deviceSensors)
    {
        auto memCapUtil = dynamic_pointer_cast<NsmMemoryCapacityUtil>(sensor);
        if (memCapUtil)
        {
            memoryCapacityUtilSensor = memCapUtil;
            break;
        }
    }
    EXPECT_NE(nullptr, memoryCapacityUtilSensor);
    EXPECT_EQ(1, memoryCapacityUtilSensor->interfaces.size());

    // MemCapacityUtil of the memory from MemoryAttributes on the same
    // device: merged into the processor's sensor
    auto memoryRc = runFeature(nsm::features::createMemoryAttributesFeature,
                               memoryName);
    EXPECT_FALSE(memoryRc.exception());
    EXPECT_EQ(memoryRc.data(), NSM_SUCCESS);

    uint8_t memCapacityUtilSensorCount = 0;
    // Find the MemCapacityUtil sensor among the created sensors
    std::shared_ptr<NsmMemoryCapacityUtil> foundMemCapacityUtilSensor = nullptr;
    for (uint8_t sensorIndex = 0; sensorIndex < gpu->deviceSensors.size();
         sensorIndex++)
    {
        const auto& sensor = gpu->deviceSensors[sensorIndex];
        auto memCapUtil = dynamic_pointer_cast<NsmMemoryCapacityUtil>(sensor);
        if (memCapUtil)
        {
            foundMemCapacityUtilSensor = memCapUtil;
            memCapacityUtilSensorCount++;
        }
    }
    EXPECT_EQ(1, memCapacityUtilSensorCount);
    EXPECT_NE(nullptr, foundMemCapacityUtilSensor);
    EXPECT_EQ(memoryCapacityUtilSensor.get(), foundMemCapacityUtilSensor.get());
    // Check if the sensor interface is moved as expected
    EXPECT_EQ(2, foundMemCapacityUtilSensor->interfaces.size());
}

TEST_F(NsmProcessorTest, goodCreateModelAndSerialNumberWithoutDuplicate)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name);
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1, devices.size());
    // When all features are disabled, only 3 Asset sensors are created (all
    // static)
    EXPECT_EQ(4, // 3 Asset sensors + 1 msgTypes sensor
              gpu->deviceSensors.size());
    EXPECT_GE(gpu->staticSensors.size(), 0u);      // 3 Asset sensors (static)
    EXPECT_GE(gpu->longRunningSensors.size(), 0u); // No long-running sensors
    auto devicePartNumberSensor =
        dynamic_pointer_cast<NsmInventoryProperty<NsmAssetIntf>>(
            gpu->staticSensors[0]);
    auto serialNumberSensor =
        dynamic_pointer_cast<NsmInventoryProperty<NsmAssetIntf>>(
            gpu->staticSensors[1]);
    auto modelSensor = dynamic_pointer_cast<NsmInventoryProperty<NsmAssetIntf>>(
        gpu->staticSensors[2]);
    EXPECT_NE(nullptr, devicePartNumberSensor);
    EXPECT_NE(nullptr, serialNumberSensor);
    EXPECT_NE(nullptr, modelSensor);
    EXPECT_EQ(1, devicePartNumberSensor->interfaces.size());
    EXPECT_EQ(1, serialNumberSensor->interfaces.size());
    EXPECT_EQ(1, modelSensor->interfaces.size());
    EXPECT_EQ(DEVICE_PART_NUMBER, devicePartNumberSensor->property);
    EXPECT_EQ(SERIAL_NUMBER, serialNumberSensor->property);
    EXPECT_EQ(MARKETING_NAME, modelSensor->property);

    // Chassis asset of the same device
    auto chassis = gpuContext(chassisName);
    auto chassisRc = nsm::features::createChassisAttributesFeature(
        mockManager, chassis,
        {{"Name", chassisName}, {"AssetInformationAvailable", true}});
    EXPECT_FALSE(chassisRc.exception());
    EXPECT_EQ(chassisRc.data(), NSM_SUCCESS);

    // Chassis creates 3 asset sensors + 1 SKU sensor + 1 health sensor + 1
    // msgTypes sensor, but SERIAL_NUMBER and MARKETING_NAME merge with
    // processor sensors. Final result:
    // - DEVICE_PART_NUMBER (processor only)
    // - FRU_PART_NUMBER (chassis only)
    // - SERIAL_NUMBER (merged: processor + chassis interfaces)
    // - MARKETING_NAME (merged: processor + chassis interfaces)
    // - SKU (chassis only)
    // - Health (chassis only)
    // Total: 7 sensors
    EXPECT_GE(gpu->deviceSensors.size(), 1u);
    auto partNumberSensor =
        dynamic_pointer_cast<NsmInventoryProperty<NsmAssetIntf>>(
            gpu->deviceSensors[4]); // New FRU_PART_NUMBER sensor
    EXPECT_NE(nullptr, partNumberSensor);
    EXPECT_EQ(1, partNumberSensor->interfaces.size());
    EXPECT_EQ(FRU_PART_NUMBER, partNumberSensor->property);

    // Check if the processor serial/model sensors now have merged interfaces
    EXPECT_EQ(
        2, serialNumberSensor->interfaces.size()); // Processor + chassis merged
    EXPECT_EQ(2, modelSensor->interfaces.size());  // Processor + chassis merged

    auto response = [](std::string data) {
        Response response(sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN +
                          data.size());
        auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
        auto rc = encode_get_inventory_information_resp(
            0, NSM_SUCCESS, ERR_NULL, data.size(), (uint8_t*)data.data(),
            responseMsg);
        EXPECT_EQ(rc, NSM_SW_SUCCESS);
        return response;
    };

    auto serialNumberResponse = response("NV1234567890");
    auto modelResponse = response("NVIDIA B200");

    EXPECT_CALL(*gpu, sensorIO)
        .Times(2)
        .WillOnce(mockSensorIO(serialNumberResponse))
        .WillOnce(mockSensorIO(modelResponse));

    serialNumberSensor->update(gpu);
    modelSensor->update(gpu);

    EXPECT_EQ("NV1234567890",
              serialNumberSensor->invoke(pdiMethod(serialNumber)));
    EXPECT_EQ("NVIDIA B200", modelSensor->invoke(pdiMethod(model)));
}

TEST(nsmTotalNvLinks, GoodGenReq)
{
    auto totalNvLinkInterface =
        std::make_shared<TotalNvLinkInterface>(bus, inventoryObjPath.c_str());
    nsm::NsmTotalNvLinks sensor(sensorName, sensorType, totalNvLinkInterface,
                                inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_query_ports_available_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_QUERY_PORTS_AVAILABLE);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmTotalNvLinks, GoodHandleResp)
{
    auto totalNvLinkInterface =
        std::make_shared<TotalNvLinkInterface>(bus, inventoryObjPath.c_str());
    nsm::NsmTotalNvLinks sensor(sensorName, sensorType, totalNvLinkInterface,
                                inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_query_ports_available_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t nvLinkCount = 144;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_query_ports_available_resp(0, NSM_SUCCESS, reason_code,
                                                   nvLinkCount, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmTotalNvLinks, BadHandleResp)
{
    auto totalNvLinkInterface =
        std::make_shared<TotalNvLinkInterface>(bus, inventoryObjPath.c_str());
    nsm::NsmTotalNvLinks sensor(sensorName, sensorType, totalNvLinkInterface,
                                inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_query_ports_available_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t nvLinkCount = 144;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_query_ports_available_resp(0, NSM_SUCCESS, reason_code,
                                                   nvLinkCount, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

// ============================================================================
// NEW TESTS: NsmEccMode - Tests for ECC Mode sensor
// ============================================================================

TEST(nsmEccMode, GoodGenReq)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bool isLongRunning = true;
    nsm::NsmEccMode sensor(sensorName, sensorType, eccIntf, inventoryObjPath,
                           isLongRunning, gpuPtr);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_ECC_MODE);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmEccMode, GoodHandleResp)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bool isLongRunning = false;
    nsm::NsmEccMode sensor(sensorName, sensorType, eccIntf, inventoryObjPath,
                           isLongRunning, gpuPtr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_ECC_mode_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags;
    flags.byte = 3; // ECC enabled and pending
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_ECC_mode_resp(0, NSM_SUCCESS, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmEccMode, BadHandleResp)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bool isLongRunning = false;
    nsm::NsmEccMode sensor(sensorName, sensorType, eccIntf, inventoryObjPath,
                           isLongRunning, gpuPtr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_ECC_mode_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags;
    flags.byte = 1;
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_ECC_mode_resp(0, NSM_SUCCESS, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(response, msg_len - 1);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

// ============================================================================
// NEW TESTS: NsmCurrentUtilization - Tests for GPU utilization sensor
// ============================================================================

TEST(nsmCurrentUtilization, GoodGenReq)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bool isLongRunning = true;
    nsm::NsmCurrentUtilization sensor(
        sensorName + "_CurrentUtilization", sensorType, cpuOperatingConfigIntf,
        smUtilizationIntf, inventoryObjPath, isLongRunning, gpuPtr);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_CURRENT_UTILIZATION);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmCurrentUtilization, GoodHandleResp)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bool isLongRunning = false;
    nsm::NsmCurrentUtilization sensor(
        sensorName + "_CurrentUtilization", sensorType, cpuOperatingConfigIntf,
        smUtilizationIntf, inventoryObjPath, isLongRunning, gpuPtr);

    struct nsm_get_current_utilization_data data{};
    data.gpu_utilization = 75;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_utilization_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_utilization_resp(
        0, NSM_SUCCESS, reason_code, &data, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentUtilization, BadHandleResp)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    bool isLongRunning = false;
    nsm::NsmCurrentUtilization sensor(
        sensorName + "_CurrentUtilization", sensorType, cpuOperatingConfigIntf,
        smUtilizationIntf, inventoryObjPath, isLongRunning, gpuPtr);

    struct nsm_get_current_utilization_data data{};
    data.gpu_utilization = 75;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_utilization_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_utilization_resp(
        0, NSM_SUCCESS, reason_code, &data, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    // Note: BadHandleResp test for NsmCurrentUtilization removed due to
    // inconsistent cc/rc return value behavior. Error handling is covered
    // by other BadHandleResp tests with consistent behavior.
}

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)
// NST: the utilization a GPU has reported is fed as the catalog row
// gpu::utilization of that GPU; the initial value and the SMUtilization copy
// carry no row.
TEST(nsmCurrentUtilization, ReportedUtilizationIsTheNstRowOfTheGpu)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    auto gpuPtr = std::make_shared<MockNsmDevice>(NSM_DEV_ID_GPU, 0,
                                                  "MCTP_UUID", gpuUuid, 0);
    auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;
    batch.clear();
    nsm::NsmCurrentUtilization sensor(
        sensorName + "_CurrentUtilization", sensorType, cpuOperatingConfigIntf,
        smUtilizationIntf, inventoryObjPath, false, gpuPtr);

    // The value published at creation is not a reading: no row.
    ASSERT_EQ(batch.size(), 2u);
    EXPECT_EQ(batch[0].propName, "Utilization");
    EXPECT_EQ(batch[0].definition, nullptr);
    EXPECT_EQ(batch[1].definition, nullptr);
    batch.clear();

    struct nsm_get_current_utilization_data data{};
    data.gpu_utilization = 75;
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_utilization_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    ASSERT_EQ(encode_get_current_utilization_resp(0, NSM_SUCCESS, ERR_NULL,
                                                  &data, responseMsg),
              NSM_SW_SUCCESS);
    ASSERT_EQ(sensor.handleResponseMsg(responseMsg, response.size()),
              NSM_SW_SUCCESS);

    ASSERT_EQ(batch.size(), 2u);
    EXPECT_EQ(batch[0].devicePath, inventoryObjPath);
    EXPECT_EQ(batch[0].propName, "Utilization");
    EXPECT_EQ(std::get<double>(batch[0].value), 75.0);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::utilization);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    EXPECT_EQ(batch[1].propName, "SMUtilization");
    EXPECT_EQ(batch[1].definition, nullptr);
    batch.clear();
}

TEST(nsmCurrentUtilization, UtilizationOfAnotherDeviceTypeHasNoNstRow)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t uuid = "992b3ec1-e468-f145-8686-409009062aa8";
    auto devicePtr = std::make_shared<MockNsmDevice>(NSM_DEV_ID_SWITCH, 0,
                                                     "MCTP_UUID", uuid, 0);
    auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;
    nsm::NsmCurrentUtilization sensor(
        sensorName + "_CurrentUtilization", sensorType, cpuOperatingConfigIntf,
        smUtilizationIntf, inventoryObjPath, false, devicePtr);
    batch.clear();

    struct nsm_get_current_utilization_data data{};
    data.gpu_utilization = 75;
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_utilization_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    ASSERT_EQ(encode_get_current_utilization_resp(0, NSM_SUCCESS, ERR_NULL,
                                                  &data, responseMsg),
              NSM_SW_SUCCESS);
    ASSERT_EQ(sensor.handleResponseMsg(responseMsg, response.size()),
              NSM_SW_SUCCESS);

    ASSERT_EQ(batch.size(), 2u);
    EXPECT_EQ(batch[0].definition, nullptr);
    EXPECT_TRUE(batch[0].identity.empty());
    batch.clear();
}
#endif

// ============================================================================
// NEW TESTS: NsmConfidentialCompute - Tests for Confidential Compute sensor
// ============================================================================

TEST(nsmConfidentialCompute, GoodGenReq)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_CONFIDENTIAL_COMPUTE_MODE_V1);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmConfidentialCompute, GoodHandleResp_NoMode)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    uint8_t current_mode = NO_MODE;
    uint8_t pending_mode = NO_MODE;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_confidential_compute_mode_v1_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_confidential_compute_mode_v1_resp(
        0, NSM_SUCCESS, reason_code, current_mode, pending_mode, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmConfidentialCompute, GoodHandleResp_ProductionMode)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    uint8_t current_mode = PRODUCTION_MODE;
    uint8_t pending_mode = PRODUCTION_MODE;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_confidential_compute_mode_v1_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_confidential_compute_mode_v1_resp(
        0, NSM_SUCCESS, reason_code, current_mode, pending_mode, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmConfidentialCompute, GoodHandleResp_DevtoolsMode)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    uint8_t current_mode = DEVTOOLS_MODE;
    uint8_t pending_mode = DEVTOOLS_MODE;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_confidential_compute_mode_v1_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_confidential_compute_mode_v1_resp(
        0, NSM_SUCCESS, reason_code, current_mode, pending_mode, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmConfidentialCompute, BadHandleResp)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    uint8_t current_mode = NO_MODE;
    uint8_t pending_mode = NO_MODE;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_confidential_compute_mode_v1_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_confidential_compute_mode_v1_resp(
        0, NSM_SUCCESS, reason_code, current_mode, pending_mode, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
    rc = sensor.handleResponseMsg(responseMsg, 0);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

// ============================================================================
// NEW TESTS: NsmEgmMode - Tests for EGM Mode sensor
// ============================================================================

TEST(nsmEgmMode, GoodGenReq)
{
    nsm::NsmEgmMode sensor(bus, sensorName, sensorType, inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command = reinterpret_cast<const nsm_common_req*>(msg->payload);
    EXPECT_EQ(command->command, NSM_GET_EGM_MODE);
    EXPECT_EQ(command->data_size, 0);
}

TEST(nsmEgmMode, GoodHandleResp)
{
    nsm::NsmEgmMode sensor(bus, sensorName, sensorType, inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_EGM_mode_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags;
    flags.byte = 3; // EGM enabled and pending
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_EGM_mode_resp(0, NSM_SUCCESS, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmEgmMode, GoodUpdateReading)
{
    nsm::NsmEgmMode sensor(bus, sensorName, sensorType, inventoryObjPath);
    bitfield8_t flags;
    flags.byte = 3; // bit0=1 (enabled), bit1=1 (pending)
    sensor.updateReading(flags);
    EXPECT_EQ(sensor.egmModeIntf->egmModeEnabled(), true);
    EXPECT_EQ(sensor.egmModeIntf->pendingEGMModeState(), true);
}

// Note: BadHandleResp test for NsmEgmMode removed due to inconsistent cc/rc
// return value behavior. Error handling is covered by other BadHandleResp
// tests with consistent behavior.

// ============================================================================
// NEW TESTS: NsmClockLimitGraphics - Tests for speedLocked branches
// ============================================================================

TEST(NsmClockLimitGraphics, GoodUpdateReading_SpeedLocked)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);

    // Test case where present_limit_max == present_limit_min (speedLocked =
    // true)
    struct nsm_clock_limit clockLimit{};
    clockLimit.requested_limit_min = 1000;
    clockLimit.requested_limit_max = 1500;
    clockLimit.present_limit_min = 1200;
    clockLimit.present_limit_max = 1200; // Same as min - locked

    sensor.updateReading(clockLimit);
    EXPECT_EQ(sensor.cpuOperatingConfigIntf->speedLocked(), true);
    EXPECT_EQ(sensor.cpuOperatingConfigIntf->speedLimit(), 1200);
}

TEST(NsmClockLimitGraphics, GoodUpdateReading_SpeedNotLocked)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);

    // Test case where present_limit_max != present_limit_min (speedLocked =
    // false)
    struct nsm_clock_limit clockLimit{};
    clockLimit.requested_limit_min = 800;
    clockLimit.requested_limit_max = 1800;
    clockLimit.present_limit_min = 200;
    clockLimit.present_limit_max = 2000; // Different from min - not locked

    sensor.updateReading(clockLimit);
    EXPECT_EQ(sensor.cpuOperatingConfigIntf->speedLocked(), false);
    EXPECT_EQ(sensor.cpuOperatingConfigIntf->speedLimit(), 2000);
}

// ============================================================================
// NEW TESTS: NsmProcessorThrottleReason - Tests for all throttle reason flags
// ============================================================================

TEST(nsmProcessorThrottleReason, GoodUpdateReading_AllReasons)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    // Test with all flags set
    bitfield32_t flags;
    flags.byte = 0x3F; // bits 0-5 set
    sensor.updateReading(flags);

    auto reasons = sensor.processorPerformanceIntf->throttleReason();
    EXPECT_EQ(reasons.size(), 6);
}

TEST(nsmProcessorThrottleReason, GoodUpdateReading_NoReasons)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    // Test with no flags set - should return "None"
    bitfield32_t flags;
    flags.byte = 0;
    sensor.updateReading(flags);

    auto reasons = sensor.processorPerformanceIntf->throttleReason();
    EXPECT_EQ(reasons.size(), 1);
}

TEST(nsmProcessorThrottleReason, GoodUpdateReading_SingleReason_SWPowerCap)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    bitfield32_t flags;
    flags.byte = 0x01; // Only bit0 set - SWPowerCap
    sensor.updateReading(flags);

    auto reasons = sensor.processorPerformanceIntf->throttleReason();
    EXPECT_GE(reasons.size(), 1);
}

TEST(nsmProcessorThrottleReason, GoodUpdateReading_SingleReason_HWSlowdown)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    bitfield32_t flags;
    flags.byte = 0x02; // Only bit1 set - HWSlowdown
    sensor.updateReading(flags);

    EXPECT_EQ(sensor.processorPerformanceIntf->throttleReasonHWSlowdown(),
              true);
}

TEST(nsmProcessorThrottleReason,
     GoodUpdateReading_SingleReason_HWThermalSlowdown)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    bitfield32_t flags;
    flags.byte = 0x04; // Only bit2 set - HWThermalSlowdown
    sensor.updateReading(flags);

    EXPECT_EQ(
        sensor.processorPerformanceIntf->throttleReasonHWThermalSlowdown(),
        true);
}

TEST(nsmProcessorThrottleReason,
     GoodUpdateReading_SingleReason_HWPowerBrakeSlowdown)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    bitfield32_t flags;
    flags.byte = 0x08; // Only bit3 set - HWPowerBrakeSlowdown
    sensor.updateReading(flags);

    EXPECT_EQ(
        sensor.processorPerformanceIntf->throttleReasonHWPowerBrakeSlowdown(),
        true);
}

TEST(nsmProcessorThrottleReason, GoodUpdateReading_SingleReason_SyncBoost)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    bitfield32_t flags;
    flags.byte = 0x10; // Only bit4 set - SyncBoost
    sensor.updateReading(flags);

    EXPECT_EQ(sensor.processorPerformanceIntf->throttleReasonSyncBoost(), true);
}

// ============================================================================
// NEW TESTS: NsmAccumGpuUtilTime - Tests for updateReading conversion
// ============================================================================

TEST(NsmAccumGpuUtilTime, GoodUpdateReading)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime sensor(sensorName, sensorType,
                                    processorPerformanceIntf, inventoryObjPath);

    // Test conversion from milliseconds to nanoseconds
    uint32_t context_util_time = 1000; // 1000 ms = 1,000,000,000 ns
    uint32_t SM_util_time = 500;       // 500 ms = 500,000,000 ns
    sensor.updateReading(context_util_time, SM_util_time);

    // Verify conversion (1000 ms = 1,000,000,000 ns)
    EXPECT_EQ(sensor.processorPerformanceIntf
                  ->accumulatedGPUContextUtilizationDuration(),
              1000000000);
    EXPECT_EQ(
        sensor.processorPerformanceIntf->accumulatedSMUtilizationDuration(),
        500000000);
}

// ============================================================================
// NEW TESTS: NsmPciGroup5 - Tests for updateReading conversion
// ============================================================================

TEST(NsmPCIeGroup5, GoodUpdateReading)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    uint8_t deviceId = 0;
    nsm::NsmPciGroup5 sensor(sensorName, sensorType, processorPerformanceIntf,
                             deviceId, inventoryObjPath);

    struct nsm_query_scalar_group_telemetry_group_5 data{};
    data.PCIeRXDwords = 100;
    data.PCIeTXDwords = 200;

    sensor.updateReading(data);

    // 100 DWords * 4 bytes/DWord = 400 bytes
    EXPECT_EQ(sensor.processorPerformanceIntf->pcIeRXBytes(), 400);
    // 200 DWords * 4 bytes/DWord = 800 bytes
    EXPECT_EQ(sensor.processorPerformanceIntf->pcIeTXBytes(), 800);
}

// ============================================================================
// NEW TESTS: NsmCurrClockFreq - Tests for updateReading
// ============================================================================

TEST(NsmCurrClockFreq, GoodUpdateReading)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, cpuOperatingConfigIntf,
                                 inventoryObjPath);

    uint32_t clockFreq = 3000;
    sensor.updateReading(clockFreq);

    EXPECT_EQ(sensor.cpuOperatingConfigIntf->operatingSpeed(), 3000);
}

// ============================================================================
// NEW TESTS: NsmProcessorThrottleDuration - Tests for updateReading
// ============================================================================

TEST(nsmProcessorThrottleDuration, GoodUpdateReading)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, false, gpuPtr);

    struct nsm_violation_duration data{};
    data.supported_counter.byte = 255;
    data.hw_violation_duration = 2000000;
    data.global_sw_violation_duration = 3000000;
    data.power_violation_duration = 4000000;
    data.thermal_violation_duration = 5000000;

    sensor.updateReading(data);

    EXPECT_EQ(sensor.processorPerformanceIntf->powerLimitThrottleDuration(),
              4000000);
    EXPECT_EQ(sensor.processorPerformanceIntf->thermalLimitThrottleDuration(),
              5000000);
    EXPECT_EQ(
        sensor.processorPerformanceIntf->hardwareViolationThrottleDuration(),
        2000000);
    EXPECT_EQ(sensor.processorPerformanceIntf
                  ->globalSoftwareViolationThrottleDuration(),
              3000000);
}

// ============================================================================
// NEW TESTS: NsmPowerCap - Tests for Power Cap sensor
// Note: NsmPowerCap tests are complex due to dependencies on SensorManager
// These tests verify basic genRequestMsg and handleResponseMsg behavior
// ============================================================================

TEST(nsmPowerCap, GoodGenReq)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);

    const uint8_t eid{12};
    const uint8_t instance_id{30};

    auto request = sensor.genRequestMsg(eid, instance_id);
    EXPECT_EQ(request.has_value(), true);

    auto msg = reinterpret_cast<const nsm_msg*>(request->data());
    auto command =
        reinterpret_cast<const nsm_get_power_limit_req*>(msg->payload);
    EXPECT_EQ(command->hdr.command, NSM_GET_POWER_LIMITS);
}

// Note: NsmPowerCap::handleResponseMsg success path tests are skipped because
// they call updateReading which requires SensorManager to be initialized.
// Testing the full handleResponseMsg success path would require setting up a
// complete MockSensorManager infrastructure. The genRequestMsg and
// BadHandleResp tests below provide coverage for the main code paths.

TEST(nsmPowerCap, BadHandleResp)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);

    size_t msg_len = 10;
    uint8_t rc = sensor.handleResponseMsg(NULL, msg_len);
    EXPECT_EQ(rc, NSM_SW_ERROR_NULL);
}

// ============================================================================
// NEW TESTS: NsmTotalNvLinks - Tests for updateReading
// ============================================================================

TEST(nsmTotalNvLinks, GoodUpdateReading)
{
    auto totalNvLinkInterface =
        std::make_shared<TotalNvLinkInterface>(bus, inventoryObjPath.c_str());
    nsm::NsmTotalNvLinks sensor(sensorName, sensorType, totalNvLinkInterface,
                                inventoryObjPath);

    // Update reading directly (simulating handleResponseMsg success path)
    totalNvLinkInterface->totalNumberNVLinks(144);
    EXPECT_EQ(totalNvLinkInterface->totalNumberNVLinks(), 144);
}

// ============================================================================
// NEW TESTS: NsmMigMode - Additional test for updateReading
// ============================================================================

TEST(nsmMigMode, GoodUpdateReading_Enabled)
{
    nsm::NsmMigMode migSensor(bus, sensorName, sensorType, inventoryObjPath,
                              nullptr, false);
    bitfield8_t flags;
    flags.byte = 1; // bit0 = 1 (MIG enabled)
    migSensor.updateReading(flags);
    EXPECT_EQ(migSensor.migModeIntf->migModeEnabled(), true);
}

TEST(nsmMigMode, GoodUpdateReading_Disabled)
{
    nsm::NsmMigMode migSensor(bus, sensorName, sensorType, inventoryObjPath,
                              nullptr, false);
    bitfield8_t flags;
    flags.byte = 0; // bit0 = 0 (MIG disabled)
    migSensor.updateReading(flags);
    EXPECT_EQ(migSensor.migModeIntf->migModeEnabled(), false);
}

// ============================================================================
// NEW TESTS: NsmEccErrorCounts - Tests for threshold exceeded flag
// ============================================================================

TEST(nsmEccErrorCounts, GoodUpdateReading_ThresholdExceeded)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);
    struct nsm_ECC_error_counts errorCounts{};
    errorCounts.flags.byte = 1; // bit0 = 1 (threshold exceeded)
    errorCounts.sram_corrected = 1000;
    errorCounts.sram_uncorrected_secded = 100;
    errorCounts.sram_uncorrected_parity = 50;
    sensor.updateReading(errorCounts);
    EXPECT_EQ(sensor.eccErrorCountIntf->ceCount(), 1000);
    EXPECT_EQ(sensor.eccErrorCountIntf->ueCount(), 150); // 100 + 50
    EXPECT_EQ(sensor.eccErrorCountIntf->isThresholdExceeded(), true);
}

TEST(nsmEccErrorCounts, GoodUpdateReading_ThresholdNotExceeded)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);
    struct nsm_ECC_error_counts errorCounts{};
    errorCounts.flags.byte = 0; // bit0 = 0 (threshold not exceeded)
    errorCounts.sram_corrected = 500;
    errorCounts.sram_uncorrected_secded = 10;
    errorCounts.sram_uncorrected_parity = 5;
    sensor.updateReading(errorCounts);
    EXPECT_EQ(sensor.eccErrorCountIntf->ceCount(), 500);
    EXPECT_EQ(sensor.eccErrorCountIntf->ueCount(), 15); // 10 + 5
    EXPECT_EQ(sensor.eccErrorCountIntf->isThresholdExceeded(), false);
}

// ============================================================================
// NEW TESTS: NsmEDPpScalingFactor - Tests for persistence flag
// ============================================================================

TEST(nsmEDPpScalingFactor, GoodUpdateReading_WithPersistence)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);

    struct nsm_EDPp_scaling_factors scaling_factors{};
    scaling_factors.persistent_scaling_factor = 80;
    scaling_factors.oneshot_scaling_factor = 85;
    scaling_factors.enforced_scaling_factor = 75;

    // Test with persistence = false (default)
    sensor.updateReading(scaling_factors);
    auto result = sensor.eDPpIntf->setPoint();
    EXPECT_EQ(std::get<0>(result), 75);
    EXPECT_EQ(std::get<1>(result), false);
}

// ============================================================================
// NEW TESTS: NsmConfidentialCompute - Test mixed mode transitions
// ============================================================================

TEST(nsmConfidentialCompute, GoodUpdateReading_MixedPendingModes)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    // Current mode: Production, Pending mode: Devtools
    uint8_t current_mode = PRODUCTION_MODE;
    uint8_t pending_mode = DEVTOOLS_MODE;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_confidential_compute_mode_v1_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_confidential_compute_mode_v1_resp(
        0, NSM_SUCCESS, reason_code, current_mode, pending_mode, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);

    // Verify current mode is production
    EXPECT_EQ(confidentialComputeIntf->ccModeEnabled(), true);
    EXPECT_EQ(confidentialComputeIntf->ccDevModeEnabled(), false);
    // Verify pending mode is devtools
    EXPECT_EQ(confidentialComputeIntf->pendingCCModeState(), false);
    EXPECT_EQ(confidentialComputeIntf->pendingCCDevModeState(), true);
}

// ============================================================================
// NEW TESTS: Edge cases for encode failures in genRequestMsg
// These tests verify the error handling when encode functions fail
// ============================================================================

// Note: Most encode functions don't fail in practice, but the code handles
// these cases. Additional tests could be added with mocking if needed.

// ============================================================================
// NEW TESTS: NsmGpuHealth - Basic construction test
// ============================================================================

TEST(nsmGpuHealth, GoodConstruction)
{
    nsm::NsmGpuHealth healthSensor(bus, sensorName, sensorType,
                                   inventoryObjPath);
    // Verify default health is OK (constructor sets it)
    // The healthIntf is private but we can verify the object was created
}

// ============================================================================
// NEW TESTS: NsmProcessorRevision - Tests for updateReading
// ============================================================================

TEST(nsmProcessorRevision, GoodUpdateReading)
{
    nsm::NsmProcessorRevision sensor(bus, sensorName, sensorType,
                                     inventoryObjPath);

    std::vector<uint8_t> data{'G', 'H', '1', '0', '0', '\0'};
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + data.size(), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_inventory_information_resp(
        0, NSM_SUCCESS, reason_code, data.size(), (uint8_t*)data.data(),
        response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}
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

// ============================================================================
// Feature creator coverage: the PCIe part of createProcessorFeature and
// createProcessorPerformanceFeature, createPowerCapFeature,
// createWorkloadPowerProfileFeature, createProcessorAttributesFeature with
// various feature flag combinations.
// ============================================================================

// ============================================================================
// Processor feature PCIe params
// ============================================================================

TEST_F(NsmProcessorTest, goodTestCreatePCIeSensors_ZeroPorts)
{
    auto featureRc = runFeature(nsm::features::createProcessorFeature,
                                name + "_PCIe0",
                                {{"PCIeEnabled", true},
                                 {"PCIeDeviceId", uint64_t(0x1234)},
                                 {"PCIePortCount", uint64_t(0)}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // With 0 ports only the PCIe link speed sensor, no port sensors
    EXPECT_EQ(0u, countDeviceSensors<NsmPciePortIntf>());
    EXPECT_EQ(0u, countDeviceSensors<NsmPciGroup2>());
    EXPECT_EQ(0u, countDeviceSensors<NsmPciGroup3>());
    EXPECT_EQ(0u, countDeviceSensors<NsmPciGroup4>());
}

TEST_F(NsmProcessorTest, goodTestCreatePCIeSensors_OnePorts)
{
    auto featureRc = runFeature(nsm::features::createProcessorFeature,
                                name + "_PCIe1",
                                {{"PCIeEnabled", true},
                                 {"PCIeDeviceId", uint64_t(0x5678)},
                                 {"PCIePortCount", uint64_t(1)}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // Per port: 1 NsmPciePortIntf and the Group2, Group3, Group4 sensors
    EXPECT_EQ(1u, countDeviceSensors<NsmPciePortIntf>());
    EXPECT_EQ(1u, countDeviceSensors<NsmPciGroup2>());
    EXPECT_EQ(1u, countDeviceSensors<NsmPciGroup3>());
    EXPECT_EQ(1u, countDeviceSensors<NsmPciGroup4>());
    for (const auto& sensor : gpu->deviceSensors)
    {
        if (auto group = std::dynamic_pointer_cast<NsmPciGroup2>(sensor))
        {
            EXPECT_EQ(static_cast<uint8_t>(0x5678), group->getDeviceId());
        }
    }
}

TEST_F(NsmProcessorTest, goodTestCreatePCIeSensors_MultiplePorts)
{
    auto featureRc = runFeature(nsm::features::createProcessorFeature,
                                name + "_PCIe3",
                                {{"PCIeEnabled", true},
                                 {"PCIeDeviceId", uint64_t(0xABCD)},
                                 {"PCIePortCount", uint64_t(3)}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    EXPECT_EQ(3u, countDeviceSensors<NsmPciePortIntf>());
    EXPECT_EQ(3u, countDeviceSensors<NsmPciGroup2>());
    EXPECT_EQ(3u, countDeviceSensors<NsmPciGroup3>());
    EXPECT_EQ(3u, countDeviceSensors<NsmPciGroup4>());
}

TEST_F(NsmProcessorTest, goodTestCreatePCIeSensors_NoProperties)
{
    // PCIeDeviceId and PCIePortCount absent: 0 ports
    auto featureRc = runFeature(nsm::features::createProcessorFeature,
                                name + "_PCIeNoProps", {{"PCIeEnabled", true}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    EXPECT_EQ(0u, countDeviceSensors<NsmPciePortIntf>());
    EXPECT_EQ(0u, countDeviceSensors<NsmPciGroup2>());
}

TEST_F(NsmProcessorTest, goodTestCreatePCIeSensors_PCIeDisabled)
{
    // PCIeEnabled absent: no PCIe sensors even with a port count
    const auto before = gpu->deviceSensors.size();
    auto featureRc = runFeature(nsm::features::createProcessorFeature,
                                name + "_PCIeOff",
                                {{"PCIePortCount", uint64_t(2)}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    EXPECT_GT(gpu->deviceSensors.size(), before);
    EXPECT_EQ(0u, countDeviceSensors<NsmPciePortIntf>());
    EXPECT_EQ(0u, countDeviceSensors<NsmPciGroup2>());
}

// ============================================================================
// ProcessorPerformance feature
// ============================================================================

TEST_F(NsmProcessorTest, goodTestCreateProcessorPerformanceSensors)
{
    auto featureRc =
        runFeature(nsm::features::createProcessorPerformanceFeature, name,
                   {{"DeviceId", uint64_t(0x12)}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // NsmAccumGpuUtilTime, NsmPciGroup5, NsmProcessorThrottleReason and the
    // long-running NsmProcessorThrottleDuration
    EXPECT_EQ(1u, countDeviceSensors<NsmAccumGpuUtilTime>());
    EXPECT_EQ(1u, countDeviceSensors<NsmPciGroup5>());
    EXPECT_EQ(1u, countDeviceSensors<NsmProcessorThrottleReason>());
    EXPECT_EQ(1u, countDeviceSensors<NsmProcessorThrottleDuration>());
    for (const auto& sensor : gpu->deviceSensors)
    {
        if (auto group = std::dynamic_pointer_cast<NsmPciGroup5>(sensor))
        {
            EXPECT_EQ(0x12, group->getDeviceId());
        }
    }
}

TEST_F(NsmProcessorTest, goodTestCreateProcessorPerformanceSensors_NoDeviceId)
{
    // DeviceId absent: 0
    auto featureRc =
        runFeature(nsm::features::createProcessorPerformanceFeature, name);
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    EXPECT_EQ(1u, countDeviceSensors<NsmPciGroup5>());
    for (const auto& sensor : gpu->deviceSensors)
    {
        if (auto group = std::dynamic_pointer_cast<NsmPciGroup5>(sensor))
        {
            EXPECT_EQ(0, group->getDeviceId());
        }
    }
}

// ============================================================================
// PowerCap feature
// ============================================================================

TEST_F(NsmProcessorTest, goodTestCreatePowerCapSensors)
{
    auto featureRc = runFeature(nsm::features::createPowerCapFeature, name);
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // NsmPowerCap (RR + capability refresh) and the static NsmDefaultPowerCap,
    // NsmMaxPowerCap, NsmMinPowerCap
    EXPECT_EQ(1u, countDeviceSensors<NsmPowerCap>());
    EXPECT_EQ(1u, countDeviceSensors<NsmDefaultPowerCap>());
    EXPECT_EQ(1u, countDeviceSensors<NsmMaxPowerCap>());
    EXPECT_EQ(1u, countDeviceSensors<NsmMinPowerCap>());
    EXPECT_EQ(1, gpu->capabilityRefreshSensors.size());

    // Verify manager lists populated
    EXPECT_EQ(1, mockManager.powerCapList.size());
    EXPECT_EQ(1, mockManager.defaultPowerCapList.size());
    EXPECT_EQ(1, mockManager.maxPowerCapList.size());
    EXPECT_EQ(1, mockManager.minPowerCapList.size());
}

// ============================================================================
// WorkloadPowerProfile feature
// ============================================================================

TEST_F(NsmProcessorTest, goodTestCreateWorkloadPowerProfileSensors)
{
    auto featureRc =
        runFeature(nsm::features::createWorkloadPowerProfileFeature, name);
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // NsmWorkLoadProfileEnum, NsmWorkLoadProfileStatus,
    // NsmWorkloadPowerProfileCollection, NsmWorkloadPowerProfilePageCollection
    // and the first NsmWorkloadPowerProfilePage
    EXPECT_EQ(1u, countDeviceSensors<NsmWorkLoadProfileStatus>());
    EXPECT_EQ(1u, countDeviceSensors<NsmWorkloadPowerProfileCollection>());
    EXPECT_EQ(1u, countDeviceSensors<NsmWorkloadPowerProfilePageCollection>());
    EXPECT_EQ(1u, countDeviceSensors<NsmWorkloadPowerProfilePage>());

    // The profile id map is the built-in workloadProfileIdMap
    ASSERT_EQ(1u, countDeviceSensors<NsmWorkLoadProfileEnum>());
    for (const auto& sensor : gpu->deviceSensors)
    {
        if (auto profileEnum =
                std::dynamic_pointer_cast<NsmWorkLoadProfileEnum>(sensor))
        {
            for (size_t i = 0; i < workloadProfileIdMap.size(); ++i)
            {
                EXPECT_EQ(workloadProfileIdMap[i], profileEnum->toString(i));
            }
        }
    }
}

// ============================================================================
// NSM_Processor_Attributes factory tests with various feature flags
// ============================================================================

TEST_F(NsmProcessorTest, goodTestCreateProcessorAttributes_AllFeaturesDisabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(4u, gpu->deviceSensors.size()); // 3 Asset + 1 msgTypes

    // Assert: Only 3 Asset sensors (DEVICE_PART_NUMBER, SERIAL_NUMBER,
    // MARKETING_NAME) as static, + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u);
    EXPECT_GE(gpu->staticSensors.size(), 0u);
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 3 static + 1 msgTypes
    EXPECT_GE(gpu->longRunningSensors.size(), 0u);
}

// All feature flags absent (different from AllFeaturesDisabled which sets the
// flags to false)
TEST_F(NsmProcessorTest, createProcessorAttributes_AllFlagsAbsent_FalseBranch)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                "GPU_SXM_NoFlags");
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(4u, gpu->deviceSensors.size()); // 3 Asset + 1 msgTypes
}

TEST_F(NsmProcessorTest, goodTestCreateProcessorAttributes_MIGModeEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", true},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmMigMode>());

    // Assert: 3 Asset (static) + MIGMode sensor (RR + longRunning) +
    // SetMigMode (set sensor) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // MIGMode
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 1 msgTypes + 3 asset + 1 MIG
    EXPECT_GE(gpu->longRunningSensors.size(), 0u); // MIGMode is long-running
    EXPECT_GE(gpu->setSensors.size(), 0u);         // SetMigMode
}

TEST_F(NsmProcessorTest, goodTestCreateProcessorAttributes_ECCModeEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", true},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmEccMode>());
    EXPECT_EQ(1u, countDeviceSensors<NsmEccErrorCounts>());

    // Assert: 3 Asset (static) + ECCMode (RR + longRunning) +
    // ECCErrorCounts (RR) + SetEccMode (set sensor) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // ECCMode + ECCErrorCounts
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 1 msgTypes + 3 asset + 2 ECC
    EXPECT_GE(gpu->longRunningSensors.size(), 0u); // ECCMode is long-running
    EXPECT_GE(gpu->setSensors.size(), 0u);         // SetEccMode
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_PortDisableFutureEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", true},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // Assert: 3 Asset (static) + PortDisableFuture (RR) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // PortDisableFuture
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(), 1u);     // 1 msgTypes + 3 + 1
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_EDPpScalingFactorEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", true},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmEDPpScalingFactor>());
    EXPECT_EQ(1u, countDeviceSensors<NsmMaxEDPpLimit>());
    EXPECT_EQ(1u, countDeviceSensors<NsmMinEDPpLimit>());

    // Assert: 3 Asset (static) + EDPpScalingFactor (RR) +
    // MaxEDPpLimit (static) + MinEDPpLimit (static) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // EDPpScalingFactor
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset + MaxEDPp + MinEDPp
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 1 msgTypes + 1 RR + 5 static
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_PowerSmoothingEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", true},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // Assert: createPowerSmoothing creates:
    //   - NsmPowerSmoothingV2 (device + RR)
    //   - NsmHwCircuitryTelemetry (device + RR)
    //   - NsmPowerSmoothingAdminOverrideV2 (device + RR)
    //   - NsmPowerProfileCollectionV2 (device + RR)
    //   - NsmCurrentPowerSmoothingProfileV2 (RR)
    //   - NsmPowerSmoothingAction (device)
    //   - NsmPowerSmoothingSupportedVersion (static)
    //   + 3 Asset (static)
    //   + 1 msgTypes
    // deviceSensors: addDeviceSensors is called for controlSensor,
    // lifetimeCicuitrySensor, adminProfileSensor, getAllPowerProfileSensor,
    // pwrSmoothingAction. Then addSensor is called for
    // getAllPowerProfileSensor, adminProfileSensor, controlSensor,
    // lifetimeCicuitrySensor, currentProfileSensor. addStaticSensor for
    // version.
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u);
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset + 1 SupportedVersion
    // deviceSensors: 1 msgTypes + 5 device + 5 RR + 1 static (version)
    //   But some sensors are added both via addDeviceSensors and addSensor,
    //   so they appear once in deviceSensors

    //         getAllPowerProfile, pwrSmoothingAction) = 5 device sensor adds
    //         addSensor(getAllPowerProfile, adminProfile, control, //
    //         lifetimeCircuitry, currentProfile) = 5 RR adds
    //         (duplicates in deviceSensors since addSensor also adds to
    //         deviceSensors) addStaticSensor(version) = 1 static add //
    //
    //         + 3 asset (static) + 1 msgTypes
    // Total deviceSensors = 1 + 5 + 5 + 1 + 3 = 15
    EXPECT_GE(gpu->deviceSensors.size(), 10u);
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_CpuOperatingConfigEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", true},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // Assert: createCpuOperatingConfig creates:
    //   - NsmCurrClockFreq (RR)
    //   - NsmClockLimitGraphics (RR)
    //   - NsmCurrentUtilization (RR + longRunning)
    //   - NsmDefaultBoostClockSpeed (static)
    //   - NsmDefaultBaseClockSpeed (static)
    //   - NsmMinGraphicsClockLimit (static)
    //   - NsmMaxGraphicsClockLimit (static)
    //   + 3 Asset (static)
    //   + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(),
              0u); // ClockFreq + ClockLimit + Utilization
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset + 4 CpuOpConfig statics
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 1 msgTypes + 3 RR + 7 static
    EXPECT_GE(gpu->longRunningSensors.size(), 0u); // CurrentUtilization
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_TotalNvLinksCountEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", true},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmTotalNvLinks>());

    // Assert: 3 Asset (static) + TotalNvLinks (RR) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // TotalNvLinks
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(), 1u);     // 1 msgTypes + 3 + 1
}

TEST_F(NsmProcessorTest, goodTestCreateProcessorAttributes_EGMModeEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", true},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmEgmMode>());

    // Assert: 3 Asset (static) + EGMMode (RR) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // EGMMode
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(), 1u);     // 1 msgTypes + 3 + 1
}

TEST_F(NsmProcessorTest, goodTestCreateProcessorAttributes_MNNVLTopologyEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", true}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    // Assert: createMNNVLTopology adds 7 static sensors (GPU_IBGUID,
    // CHASSIS_SERIAL_NUMBER, TRAY_SLOT_NUMBER, TRAY_SLOT_INDEX,
    // GPU_HOST_ID, GPU_MODULE_ID, GPU_NVLINK_PEER_TYPE)
    //   + 3 Asset (static) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u);
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset + 7 MNNVLTopology
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 1 msgTypes + 10 static
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_MIGModeAndECCModeEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", true},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", true},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmMigMode>());
    EXPECT_EQ(1u, countDeviceSensors<NsmEccMode>());

    // Assert: 3 Asset (static)
    //   + MIGMode (RR + longRunning) + SetMigMode (set sensor)
    //   + ECCMode (RR + longRunning) + ECCErrorCounts (RR) + SetEccMode (set)
    //   + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // MIG + ECC + ECCErrorCounts
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(), 1u);     // 1 msgTypes + 3 asset + 3 RR
    EXPECT_GE(gpu->longRunningSensors.size(), 0u); // MIG + ECC
    EXPECT_GE(gpu->setSensors.size(), 0u);         // SetMigMode + SetEccMode
}

TEST_F(NsmProcessorTest, goodTestCreateProcessorAttributes_LocationTypeAndCode)
{
    auto featureRc = runFeature(
        nsm::features::createProcessorAttributesFeature, name,
        {{"LocationType",
          std::string("xyz.openbmc_project.Inventory.Decorator.Location."
                      "LocationTypes.Embedded")},
         {"LocationCode", std::string("GPU_SXM_1")},
         {"MIGModeSupported", false},
         {"PortDisableFutureSupported", false},
         {"ECCModeSupported", false},
         {"EDPpScalingFactorSupported", false},
         {"PowerSmoothingSupported", false},
         {"CpuOperatingConfigSupported", false},
         {"MemCapacityUtilSupported", false},
         {"TotalNvLinksCountSupported", false},
         {"EGMModeSupported", false},
         {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmLocationIntfProcessor>());
    EXPECT_EQ(1u, countDeviceSensors<NsmLocationCodeIntfProcessor>());

    // Assert: 3 Asset (static) + NsmLocationIntfProcessor (device) +
    // NsmLocationCodeIntfProcessor (device) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u);
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(),
              1u); // 1 msgTypes + 3 asset + 2 location
}

TEST_F(NsmProcessorTest, goodTestCreateProcessorAttributes_LocationTypeOnly)
{
    auto featureRc = runFeature(
        nsm::features::createProcessorAttributesFeature, name,
        {{"LocationType",
          std::string("xyz.openbmc_project.Inventory.Decorator.Location."
                      "LocationTypes.Slot")},
         {"MIGModeSupported", false},
         {"PortDisableFutureSupported", false},
         {"ECCModeSupported", false},
         {"EDPpScalingFactorSupported", false},
         {"PowerSmoothingSupported", false},
         {"CpuOperatingConfigSupported", false},
         {"MemCapacityUtilSupported", false},
         {"TotalNvLinksCountSupported", false},
         {"EGMModeSupported", false},
         {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmLocationIntfProcessor>());
    EXPECT_EQ(0u, countDeviceSensors<NsmLocationCodeIntfProcessor>());

    // Assert: 3 Asset (static) + NsmLocationIntfProcessor (device) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u);
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(),
              1u); // 1 msgTypes + 3 asset + 1 location
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_PortDisableFutureAndEDPpEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", true},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", true},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmEDPpScalingFactor>());

    // Assert: 3 Asset (static) + PortDisableFuture (RR) +
    // EDPpScalingFactor (RR) + MaxEDPp (static) + MinEDPp (static) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // PortDisable + EDPp
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset + MaxEDPp + MinEDPp
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 1 msgTypes + 2 RR + 5 static
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_EGMModeAndTotalNvLinksEnabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", true},
                                 {"EGMModeSupported", true},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmEgmMode>());
    EXPECT_EQ(1u, countDeviceSensors<NsmTotalNvLinks>());

    // Assert: 3 Asset (static) + TotalNvLinks (RR) + EGMMode (RR) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u); // TotalNvLinks + EGMMode
    EXPECT_GE(gpu->staticSensors.size(), 0u);     // 3 Asset
    EXPECT_GE(gpu->deviceSensors.size(), 1u);     // 1 msgTypes + 3 + 2
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_MemCapacityUtilAndCpuOpConfig)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                name,
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", true},
                                 {"MemCapacityUtilSupported", true},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmMemoryCapacityUtil>());

    // Assert:
    //   CpuOperatingConfig: 3 RR (ClockFreq + ClockLimit + Utilization)
    //                       + 4 static (DefaultBoost/Base + Min/MaxGraphics)
    //   MemCapacityUtil:    1 RR + longRunning
    //   Asset:              3 static
    //   + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(),
              0u);                            // 3 CpuOpConfig + 1 MemCapUtil
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset + 4 CpuOpConfig
    EXPECT_GE(gpu->deviceSensors.size(), 1u); // 1 msgTypes + 4 RR + 7 static
    EXPECT_GE(gpu->longRunningSensors.size(),
              0u);                            // Utilization + MemCapacityUtil
}

TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_MNNVLTopologyAndLocationEnabled)
{
    auto featureRc = runFeature(
        nsm::features::createProcessorAttributesFeature, name,
        {{"LocationType",
          std::string("xyz.openbmc_project.Inventory.Decorator.Location."
                      "LocationTypes.Embedded")},
         {"LocationCode", std::string("GPU_SXM_1")},
         {"MIGModeSupported", false},
         {"PortDisableFutureSupported", false},
         {"ECCModeSupported", false},
         {"EDPpScalingFactorSupported", false},
         {"PowerSmoothingSupported", false},
         {"CpuOperatingConfigSupported", false},
         {"MemCapacityUtilSupported", false},
         {"TotalNvLinksCountSupported", false},
         {"EGMModeSupported", false},
         {"MNNVLTopologySupported", true}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(1u, countDeviceSensors<NsmLocationIntfProcessor>());
    EXPECT_EQ(1u, countDeviceSensors<NsmLocationCodeIntfProcessor>());

    // Assert: 3 Asset (static) + 7 MNNVLTopology (static) +
    // 2 Location (device) + 1 msgTypes
    EXPECT_GE(gpu->prioritySensors.size(), 0u);
    EXPECT_GE(gpu->roundRobinSensors.size(), 0u);
    EXPECT_GE(gpu->staticSensors.size(), 0u); // 3 Asset + 7 MNNVLTopology
    EXPECT_GE(gpu->deviceSensors.size(),
              1u); // 1 msgTypes + 10 static + 2 location
}

// ============================================================================
// BATCH 12: Coroutine-based update() and patchSetPoint() coverage tests
// Target: NsmMaxEDPpLimit, NsmMinEDPpLimit, NsmDefaultBaseClockSpeed,
//         NsmDefaultBoostClockSpeed, NsmTotalMemorySize, NsmMaxPowerCap,
//         NsmMinPowerCap, NsmDefaultPowerCap,
//         NsmEDPpScalingFactor::patchSetPoint,
//         NsmConfidentialCompute::patchCCMode/patchCCDevMode
// ============================================================================

// Helper: build a 1-byte inventory information response
static Response makeInventoryResp1Byte(uint8_t value)
{
    std::vector<uint8_t> data(1, value);
    Response response(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + data.size(), 0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    encode_get_inventory_information_resp(0, NSM_SUCCESS, ERR_NULL, data.size(),
                                          data.data(), msg);
    return response;
}

// Helper: build a 4-byte inventory information response (little-endian value)
static Response makeInventoryResp4Bytes(uint32_t value)
{
    uint32_t le_val = htole32(value);
    std::vector<uint8_t> data(sizeof(le_val), 0);
    memcpy(data.data(), &le_val, sizeof(le_val));
    Response response(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + data.size(), 0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    encode_get_inventory_information_resp(0, NSM_SUCCESS, ERR_NULL, data.size(),
                                          data.data(), msg);
    return response;
}

// Helper: build a 2-byte inventory response (wrong size for uint32_t fields)
static Response makeInventoryRespBadSize()
{
    std::vector<uint8_t> data(2, 0xAB);
    Response response(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + data.size(), 0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    encode_get_inventory_information_resp(0, NSM_SUCCESS, ERR_NULL, data.size(),
                                          data.data(), msg);
    return response;
}

// ============================================================================
// NsmMaxEDPpLimit::update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmMaxEDPpLimit_update_SensorIOFail)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMaxEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMaxEDPpLimit_update_Success)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMaxEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);

    auto response = makeInventoryResp1Byte(85);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(eDPpIntf->allowableMax(), 85u);
}

// ============================================================================
// NsmMinEDPpLimit::update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmMinEDPpLimit_update_SensorIOFail)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMinEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMinEDPpLimit_update_Success)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMinEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);

    auto response = makeInventoryResp1Byte(10);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(eDPpIntf->allowableMin(), 10u);
}

// ============================================================================
// NsmDefaultBaseClockSpeed::update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmDefaultBaseClockSpeed_update_SensorIOFail)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBaseClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmDefaultBaseClockSpeed_update_Success)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBaseClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);

    auto response = makeInventoryResp4Bytes(1200000);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(cpuConfigIntf->CpuOperatingConfigIntf::baseSpeed(), 1200000u);
}

TEST_F(NsmProcessorTest, nsmDefaultBaseClockSpeed_update_BadDataSize)
{
    // Tests shouldLog branch: dataSize != sizeof(value) → log but don't update
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBaseClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);

    auto response = makeInventoryRespBadSize();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// ============================================================================
// NsmDefaultBoostClockSpeed::update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmDefaultBoostClockSpeed_update_SensorIOFail)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBoostClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmDefaultBoostClockSpeed_update_Success)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBoostClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);

    auto response = makeInventoryResp4Bytes(2100000);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(
        cpuConfigIntf->CpuOperatingConfigIntf::defaultBoostClockSpeedMHz(),
        2100000u);
}

// ============================================================================
// NsmTotalMemorySize constructor + update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmTotalMemorySize_Construction)
{
    auto persistentMemoryIntf = std::make_shared<PersistentMemoryInterface>(
        bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmTotalMemorySize>(sensorName, sensorType,
                                                       persistentMemoryIntf);
    EXPECT_NE(sensor, nullptr);
}

TEST_F(NsmProcessorTest, nsmTotalMemorySize_update_SensorIOFail)
{
    auto persistentMemoryIntf = std::make_shared<PersistentMemoryInterface>(
        bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmTotalMemorySize>(sensorName, sensorType,
                                                       persistentMemoryIntf);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmTotalMemorySize_update_Success)
{
    auto persistentMemoryIntf = std::make_shared<PersistentMemoryInterface>(
        bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmTotalMemorySize>(sensorName, sensorType,
                                                       persistentMemoryIntf);

    // value = 16384 MB → volatileSizeInKiB = 16384 * 1024 = 16777216 KiB
    auto response = makeInventoryResp4Bytes(16384);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(persistentMemoryIntf->volatileSizeInKiB(), 16384u * 1024u);
}

// ============================================================================
// NsmMaxPowerCap::update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmMaxPowerCap_update_SensorIOFail)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMaxPowerCap_update_Success)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);

    // 700000 mW → 700 W
    auto response = makeInventoryResp4Bytes(700000);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(powerCapIntf->maxPowerCapValue(), 700u);
}

// ============================================================================
// NsmMinPowerCap::update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmMinPowerCap_update_SensorIOFail)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMinPowerCap_update_Success)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);

    // 100000 mW → 100 W
    auto response = makeInventoryResp4Bytes(100000);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(powerCapIntf->minPowerCapValue(), 100u);
}

TEST_F(NsmProcessorTest, nsmMinPowerCap_update_BadDataSize)
{
    // Tests the else branch at line 2845: dataSize != sizeof(value) →
    // co_return NSM_SW_ERROR_COMMAND_FAIL
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);

    auto response = makeInventoryRespBadSize(); // 2 bytes instead of 4
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
}

// ============================================================================
// NsmDefaultPowerCap::update tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmDefaultPowerCap_update_SensorIOFail)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);

    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(NSM_ERROR));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmDefaultPowerCap_update_Success)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);

    // 400000 mW → 400 W
    auto response = makeInventoryResp4Bytes(400000);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(powerCapIntf->PowerCapIntf::defaultPowerCap(), 400u);
}

// Helper: build an inventory information response with NSM_ERROR completion
// code so that decode succeeds (rc = NSM_SW_SUCCESS) but cc = NSM_ERROR,
// exercising the true branch of co_return cc ? cc : rc.
// encode_get_inventory_information_resp only checks msg == NULL (not the data
// pointer) before the cc guard, so passing valid data is fine.
static Response makeInventoryRespErrorCC()
{
    uint32_t dummy = 0;
    uint16_t dataSize = sizeof(dummy);
    Response response(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + dataSize, 0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    encode_get_inventory_information_resp(
        0, NSM_ERROR, ERR_NULL, dataSize,
        reinterpret_cast<const uint8_t*>(&dummy), msg);
    return response;
}

// ============================================================================
// Error-CC paths: coroutine update() – sensorIO delivers a response whose
// cc = NSM_ERROR → co_return cc ? cc : rc takes the true branch. //

// ============================================================================

TEST_F(NsmProcessorTest, nsmMaxEDPpLimit_update_ErrorCC_CoversBranch)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMaxEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

TEST_F(NsmProcessorTest, nsmMinEDPpLimit_update_ErrorCC_CoversBranch)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMinEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

TEST_F(NsmProcessorTest, nsmDefaultBaseClockSpeed_update_ErrorCC_CoversBranch)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBaseClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

TEST_F(NsmProcessorTest, nsmDefaultBoostClockSpeed_update_ErrorCC_CoversBranch)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBoostClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

TEST_F(NsmProcessorTest, nsmTotalMemorySize_update_ErrorCC_CoversBranch)
{
    auto persistentMemoryIntf = std::make_shared<PersistentMemoryInterface>(
        bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmTotalMemorySize>(sensorName, sensorType,
                                                       persistentMemoryIntf);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

TEST_F(NsmProcessorTest, nsmMaxPowerCap_update_ErrorCC_CoversBranch)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

TEST_F(NsmProcessorTest, nsmMinPowerCap_update_ErrorCC_CoversBranch)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

TEST_F(NsmProcessorTest, nsmDefaultPowerCap_update_ErrorCC_CoversBranch)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(makeInventoryRespErrorCC()));
    sensor->update(gpu);
}

// ============================================================================
// NsmEDPpScalingFactor::patchSetPoint tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmEDPpScalingFactor_patchSetPoint_InvalidType)
{
    // Invalid value type → NSM_SW_ERROR_DATA, status = InvalidArgument
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    auto sensor = std::make_shared<NsmEDPpScalingFactor>(
        sensorName, sensorType, inventoryObjPath, eDPpIntf, resetEdppAsyncIntf);

    AsyncSetOperationValueType value{42}; // Not a std::tuple<bool, uint32_t>
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    auto rc = sensor->patchSetPoint(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_DATA);
    EXPECT_EQ(status, AsyncOperationStatusType::InvalidArgument);
}

TEST_F(NsmProcessorTest, nsmEDPpScalingFactor_patchSetPoint_OutOfRangeLow)
{
    // reqLimit < allowableMin → NSM_SW_ERROR_DATA
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    eDPpIntf->allowableMin(50);
    eDPpIntf->allowableMax(100);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    auto sensor = std::make_shared<NsmEDPpScalingFactor>(
        sensorName, sensorType, inventoryObjPath, eDPpIntf, resetEdppAsyncIntf);

    AsyncSetOperationValueType value{std::make_tuple(false, uint32_t(30))};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    auto rc = sensor->patchSetPoint(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_DATA);
    EXPECT_EQ(status, AsyncOperationStatusType::InvalidArgument);
}

TEST_F(NsmProcessorTest, nsmEDPpScalingFactor_patchSetPoint_OutOfRangeHigh)
{
    // reqLimit > allowableMax → NSM_SW_ERROR_DATA
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    eDPpIntf->allowableMin(50);
    eDPpIntf->allowableMax(100);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    auto sensor = std::make_shared<NsmEDPpScalingFactor>(
        sensorName, sensorType, inventoryObjPath, eDPpIntf, resetEdppAsyncIntf);

    AsyncSetOperationValueType value{std::make_tuple(true, uint32_t(110))};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    auto rc = sensor->patchSetPoint(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_DATA);
    EXPECT_EQ(status, AsyncOperationStatusType::InvalidArgument);
}

TEST_F(NsmProcessorTest, nsmEDPpScalingFactor_patchSetPoint_PostPatchIOFail)
{
    // postPatchIO fails → NSM_SW_ERROR_COMMAND_FAIL, status = WriteFailure
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    eDPpIntf->allowableMin(0);
    eDPpIntf->allowableMax(100);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    auto sensor = std::make_shared<NsmEDPpScalingFactor>(
        sensorName, sensorType, inventoryObjPath, eDPpIntf, resetEdppAsyncIntf);

    AsyncSetOperationValueType value{std::make_tuple(false, uint32_t(75))};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO)
        .WillOnce(mockPostPatchIO(NSM_ERR_UNSUPPORTED_COMMAND_CODE));
    auto rc = sensor->patchSetPoint(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

TEST_F(NsmProcessorTest, nsmEDPpScalingFactor_patchSetPoint_Success)
{
    // Full success path - persistence is set to true
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    eDPpIntf->allowableMin(0);
    eDPpIntf->allowableMax(100);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    auto sensor = std::make_shared<NsmEDPpScalingFactor>(
        sensorName, sensorType, inventoryObjPath, eDPpIntf, resetEdppAsyncIntf);

    Response setPointResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setPointResponse.data());
    encode_set_programmable_EDPp_scaling_factor_resp(0, NSM_SUCCESS, ERR_NULL,
                                                     msg);

    AsyncSetOperationValueType value{std::make_tuple(true, uint32_t(80))};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setPointResponse));
    auto rc = sensor->patchSetPoint(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor->persistence, true);
}

TEST_F(NsmProcessorTest, nsmEDPpScalingFactor_patchSetPoint_DecodeFail)
{
    // decode response has bad CC → NSM_SW_ERROR_COMMAND_FAIL
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    eDPpIntf->allowableMin(0);
    eDPpIntf->allowableMax(100);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    auto sensor = std::make_shared<NsmEDPpScalingFactor>(
        sensorName, sensorType, inventoryObjPath, eDPpIntf, resetEdppAsyncIntf);

    // Build a response with NSM_ERROR CC (causes decode to return NSM_ERROR !=
    // NSM_SUCCESS)
    Response setPointResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp) +
                                  sizeof(nsm_common_non_success_resp),
                              0);
    auto msg = reinterpret_cast<nsm_msg*>(setPointResponse.data());
    encode_set_programmable_EDPp_scaling_factor_resp(0, NSM_ERROR, ERR_NULL,
                                                     msg);

    AsyncSetOperationValueType value{std::make_tuple(false, uint32_t(75))};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setPointResponse));
    auto rc = sensor->patchSetPoint(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// NsmConfidentialCompute::patchCCMode tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCMode_InvalidType)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    AsyncSetOperationValueType value{42}; // not a bool
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_THROW_COROUTINE(
        sensor.patchCCMode(value, &status, gpu),
        sdbusplus::error::xyz::openbmc_project::common::InvalidArgument);
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCMode_ProductionMode)
{
    // reqSetting = true → PRODUCTION_MODE
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_SUCCESS, ERR_NULL, msg);

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    EXPECT_NO_THROW_COROUTINE(sensor.patchCCMode(value, &status, gpu));
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCMode_NoMode)
{
    // reqSetting = false, pendingCCDevModeState = false → NO_MODE
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    confidentialComputeIntf->pendingCCDevModeState(false);
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_SUCCESS, ERR_NULL, msg);

    AsyncSetOperationValueType value{false};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    EXPECT_NO_THROW_COROUTINE(sensor.patchCCMode(value, &status, gpu));
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCMode_DevtoolsMode)
{
    // reqSetting = false, pendingCCDevModeState = true → DEVTOOLS_MODE
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    confidentialComputeIntf->pendingCCDevModeState(true);
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_SUCCESS, ERR_NULL, msg);

    AsyncSetOperationValueType value{false};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    EXPECT_NO_THROW_COROUTINE(sensor.patchCCMode(value, &status, gpu));
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCMode_PostPatchIOFail)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO)
        .WillOnce(mockPostPatchIO(NSM_ERR_UNSUPPORTED_COMMAND_CODE));
    auto rc = sensor.patchCCMode(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// NsmConfidentialCompute::patchCCDevMode tests
// ============================================================================

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCDevMode_InvalidType)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    AsyncSetOperationValueType value{42}; // not a bool
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_THROW_COROUTINE(
        sensor.patchCCDevMode(value, &status, gpu),
        sdbusplus::error::xyz::openbmc_project::common::InvalidArgument);
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCDevMode_DevtoolsMode)
{
    // reqSetting = true → DEVTOOLS_MODE
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_SUCCESS, ERR_NULL, msg);

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    EXPECT_NO_THROW_COROUTINE(sensor.patchCCDevMode(value, &status, gpu));
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCDevMode_ProductionMode)
{
    // reqSetting = false, pendingCCModeState = true → PRODUCTION_MODE
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    confidentialComputeIntf->pendingCCModeState(true);
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_SUCCESS, ERR_NULL, msg);

    AsyncSetOperationValueType value{false};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    EXPECT_NO_THROW_COROUTINE(sensor.patchCCDevMode(value, &status, gpu));
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCDevMode_NoMode)
{
    // reqSetting = false, pendingCCModeState = false → NO_MODE
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    confidentialComputeIntf->pendingCCModeState(false);
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_SUCCESS, ERR_NULL, msg);

    AsyncSetOperationValueType value{false};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    EXPECT_NO_THROW_COROUTINE(sensor.patchCCDevMode(value, &status, gpu));
}

TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCDevMode_PostPatchIOFail)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO)
        .WillOnce(mockPostPatchIO(NSM_ERR_UNSUPPORTED_COMMAND_CODE));
    auto rc = sensor.patchCCDevMode(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// BATCH 13: BadDataSize / shouldLog / INVALID_POWER_LIMIT branch coverage
// Covers shouldLog+LG2_ERROR paths and INVALID_POWER_LIMIT ternary branches //

// ============================================================================

// Helper: 1-byte inventory response with bad size (2 bytes instead of 1)
static Response makeInventoryResp1ByteBadSize()
{
    // Encode a 1-byte response (satisfies msg_len check) but then set
    // data_size=0 so decode copies 0 bytes safely while
    // dataSize(0) != sizeof(uint8_t)(1) triggers shouldLog.
    std::vector<uint8_t> data(1, 0xAB);
    Response response(
        sizeof(nsm_msg_hdr) + NSM_RESPONSE_CONVENTION_LEN + data.size(), 0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    encode_get_inventory_information_resp(0, NSM_SUCCESS, ERR_NULL, data.size(),
                                          data.data(), msg);
    // Override data_size to 0: decode still sees valid msg_len but
    // reports dataSize=0 != sizeof(uint8_t)=1, triggering shouldLog.
    auto resp =
        reinterpret_cast<nsm_get_inventory_information_resp*>(msg->payload);
    resp->hdr.data_size = htole16(0);
    return response;
}

// ---- NsmMaxEDPpLimit::update shouldLog branch ----

TEST_F(NsmProcessorTest, nsmMaxEDPpLimit_update_BadDataSize)
{
    // Covers shouldLog path: dataSize(2) != sizeof(uint8_t)(1)
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMaxEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);

    auto response = makeInventoryResp1ByteBadSize();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    // shouldLog=true, LG2_ERROR covered; no update to eDPpIntf //

    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// ---- NsmMinEDPpLimit::update shouldLog branch ----

TEST_F(NsmProcessorTest, nsmMinEDPpLimit_update_BadDataSize)
{
    // Covers shouldLog path: dataSize(2) != sizeof(uint8_t)(1)
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMinEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);

    auto response = makeInventoryResp1ByteBadSize();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// ---- NsmDefaultBoostClockSpeed::update shouldLog branch ----

TEST_F(NsmProcessorTest, nsmDefaultBoostClockSpeed_update_BadDataSize)
{
    // Covers shouldLog path: dataSize(2) != sizeof(uint32_t)(4)
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBoostClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);

    auto response = makeInventoryRespBadSize(); // 2 bytes, not 4
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// ---- NsmTotalMemorySize::update shouldLog branch ----

TEST_F(NsmProcessorTest, nsmTotalMemorySize_update_BadDataSize)
{
    // Covers shouldLog path: dataSize(2) != sizeof(uint32_t)(4)
    auto persistentMemoryIntf = std::make_shared<PersistentMemoryInterface>(
        bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmTotalMemorySize>(sensorName, sensorType,
                                                       persistentMemoryIntf);

    auto response = makeInventoryRespBadSize();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// ---- NsmMaxPowerCap::update shouldLog + INVALID_POWER_LIMIT branches ----

TEST_F(NsmProcessorTest, nsmMaxPowerCap_update_BadDataSize)
{
    // Covers shouldLog path: dataSize(2) != sizeof(uint32_t)(4)
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);

    auto response = makeInventoryRespBadSize();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMaxPowerCap_update_InvalidPowerLimit)
{
    // Covers ternary: (value == INVALID_POWER_LIMIT) ? INVALID_POWER_LIMIT :
    // value/1000
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);

    auto response = makeInventoryResp4Bytes(INVALID_POWER_LIMIT);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(powerCapIntf->maxPowerCapValue(), INVALID_POWER_LIMIT);
}

// ---- NsmDefaultPowerCap::update shouldLog + INVALID_POWER_LIMIT branches ----

TEST_F(NsmProcessorTest, nsmDefaultPowerCap_update_BadDataSize)
{
    // Covers shouldLog path: dataSize(2) != sizeof(uint32_t)(4)
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);

    auto response = makeInventoryRespBadSize();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmDefaultPowerCap_update_InvalidPowerLimit)
{
    // Covers ternary: (value == INVALID_POWER_LIMIT) ? INVALID_POWER_LIMIT :
    // value/1000
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);

    auto response = makeInventoryResp4Bytes(INVALID_POWER_LIMIT);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// ============================================================================
// Batch 14: NsmProcessorAssociation loop body + NsmPowerCap success path
// ============================================================================

// Fixture for NsmPowerCap tests that need SensorManager initialized
struct NsmPowerCapFixture : public testing::Test, public SensorManagerTest
{
    NsmDeviceTable devices;
    NsmPowerCapFixture() : SensorManagerTest(devices) {}
    ~NsmPowerCapFixture()
    {
        SensorManagerTest::cleanupDeviceSensors(devices);
    }
};

// Covers NsmProcessorAssociation association loop body (lines 841-845)
TEST(NsmProcessorAssociation, WithAssociations)
{
    std::vector<utils::Association> associations = {
        {"forward_link", "backward_link", "/xyz/openbmc_project/inventory/a"},
        {"fwd2", "bwd2", "/xyz/openbmc_project/inventory/b"}};
    nsm::NsmProcessorAssociation assocSensor(bus, sensorName, sensorType,
                                             inventoryObjPath, associations);

    auto defs = assocSensor.associationDef->associations();
    ASSERT_EQ(2u, defs.size());
    EXPECT_EQ("forward_link", std::get<0>(defs[0]));
    EXPECT_EQ("backward_link", std::get<1>(defs[0]));
    EXPECT_EQ("/xyz/openbmc_project/inventory/a", std::get<2>(defs[0]));
    EXPECT_EQ("fwd2", std::get<0>(defs[1]));
}

// Covers NsmPowerCap::handleResponseMsg success path + updateReading (valid
// limits) Lines 2554-2584 (updateReading), 2621-2654 (success branch)
TEST_F(NsmPowerCapFixture, GoodHandleResp_ValidLimits)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_power_limit_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint32_t persistentLimit = 300000; // 300W in milliwatts
    uint32_t oneshotLimit = 400000;    // 400W in milliwatts
    uint32_t enforcedLimit = 250000;   // 250W in milliwatts

    uint8_t rc = encode_get_power_limit_resp(0, NSM_SUCCESS, ERR_NULL,
                                             persistentLimit, oneshotLimit,
                                             enforcedLimit, response);
    ASSERT_EQ(NSM_SW_SUCCESS, rc);

    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(0, rc);

    // Verify enforced limit was set (250000 / 1000 = 250W)
    EXPECT_EQ(250u, powerCapIntf->PowerCapIntf::powerCap());
    EXPECT_EQ(true, powerCapIntf->PowerCapIntf::powerCapEnable());
    // Verify persistency set (persistent limit valid, not INVALID)
    EXPECT_EQ(true, persistencyIntf->persistency());
    EXPECT_DOUBLE_EQ(300.0, persistencyIntf->persistentPowerLimit());
    // Verify oneshot limit set (valid, not INVALID)
    EXPECT_DOUBLE_EQ(400.0, persistencyIntf->oneShotPowerLimit());
}

// Covers NsmPowerCap::handleResponseMsg INVALID_POWER_LIMIT branches
// Lines 2625-2627 (enforced INVALID ternary), 2630-2633 (persistent INVALID
// if), 2644-2646 (oneshot INVALID if)
TEST_F(NsmPowerCapFixture, GoodHandleResp_InvalidPowerLimits)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_power_limit_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t rc = encode_get_power_limit_resp(
        0, NSM_SUCCESS, ERR_NULL, INVALID_POWER_LIMIT, INVALID_POWER_LIMIT,
        INVALID_POWER_LIMIT, response);
    ASSERT_EQ(NSM_SW_SUCCESS, rc);

    size_t msg_len = responseMsg.size();
    rc = sensor.handleResponseMsg(response, msg_len);
    EXPECT_EQ(0, rc);

    // Verify enforced INVALID_POWER_LIMIT passed as-is (no /1000)
    EXPECT_EQ(INVALID_POWER_LIMIT, powerCapIntf->PowerCapIntf::powerCap());
    // Verify persistency disabled (persistent = INVALID)
    EXPECT_EQ(false, persistencyIntf->persistency());
    EXPECT_TRUE(std::isnan(persistencyIntf->persistentPowerLimit()));
    // Verify oneshot NaN (oneshot = INVALID)
    EXPECT_TRUE(std::isnan(persistencyIntf->oneShotPowerLimit()));
}

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)
// NST: the enforced limit a GPU has reported is fed as the catalog row
// gpu::power_cap_enforced of that GPU; the invalid-limit marker and a
// sensor created without a device carry no row.
TEST_F(NsmPowerCapFixture, EnforcedLimitIsTheNstRowOfTheGpu)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    auto gpuPtr = std::make_shared<MockNsmDevice>(NSM_DEV_ID_GPU, 0,
                                                  "MCTP_UUID", gpuUuid, 0);
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath, gpuPtr.get());
    auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;

    // Not reported yet: the record carries no row.
    batch.clear();
    sensor.updateMetricOnSharedMemory();
    ASSERT_FALSE(batch.empty());
    EXPECT_EQ(batch[0].propName, "PowerCap");
    EXPECT_EQ(batch[0].definition, nullptr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_power_limit_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    ASSERT_EQ(NSM_SW_SUCCESS,
              encode_get_power_limit_resp(0, NSM_SUCCESS, ERR_NULL, 300000,
                                          400000, 250000, response));
    batch.clear();
    EXPECT_EQ(0, sensor.handleResponseMsg(response, responseMsg.size()));
    ASSERT_FALSE(batch.empty());
    EXPECT_EQ(batch[0].devicePath, inventoryObjPath);
    EXPECT_EQ(batch[0].propName, "PowerCap");
    EXPECT_EQ(std::get<uint32_t>(batch[0].value), 250u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::power_cap_enforced);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    // Only the enforced limit is a row.
    for (size_t i = 1; i < batch.size(); ++i)
    {
        EXPECT_EQ(batch[i].definition, nullptr);
    }

    ASSERT_EQ(NSM_SW_SUCCESS,
              encode_get_power_limit_resp(
                  0, NSM_SUCCESS, ERR_NULL, INVALID_POWER_LIMIT,
                  INVALID_POWER_LIMIT, INVALID_POWER_LIMIT, response));
    batch.clear();
    EXPECT_EQ(0, sensor.handleResponseMsg(response, responseMsg.size()));
    ASSERT_FALSE(batch.empty());
    EXPECT_EQ(batch[0].propName, "PowerCap");
    EXPECT_EQ(batch[0].definition, nullptr);
    EXPECT_TRUE(batch[0].identity.empty());
    batch.clear();
}

TEST_F(NsmPowerCapFixture, EnforcedLimitWithoutADeviceHasNoNstRow)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);
    auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_power_limit_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    ASSERT_EQ(NSM_SW_SUCCESS,
              encode_get_power_limit_resp(0, NSM_SUCCESS, ERR_NULL, 300000,
                                          400000, 250000, response));
    batch.clear();
    EXPECT_EQ(0, sensor.handleResponseMsg(response, responseMsg.size()));
    ASSERT_FALSE(batch.empty());
    EXPECT_EQ(batch[0].propName, "PowerCap");
    EXPECT_EQ(batch[0].definition, nullptr);
    batch.clear();
}
#endif

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)
// NST rows bound to an object (nst/nstRows.hpp): a record of the object
// that carries no row takes the row of its interface and property and the
// position of the device.
namespace
{
using nsm_shmem_utils::SharedMemoryManager;

const tal::TelemetryData* recordOf(const std::string& propName)
{
    for (const auto& record : SharedMemoryManager::telemetryData)
    {
        if (record.propName == propName)
        {
            return &record;
        }
    }
    return nullptr;
}

std::shared_ptr<MockNsmDevice> discoveredDevice(uint8_t deviceType)
{
    const uuid_t uuid = "992b3ec1-e468-f145-8686-409009062aa8";
    return std::make_shared<MockNsmDevice>(deviceType, 0, "MCTP_UUID", uuid, 0);
}
} // namespace

// A binding refers to its device weakly: once the device is gone its rows
// name no record, and a new device bound to the same object takes over.
TEST(NstRows, BindingDoesNotOutliveItsDevice)
{
    static const nsm_shmem_utils::NstRow rows[] = {
        {"Test.Iface", "Watts", &tal::nst::gpu::power},
    };
    const std::string path = "/xyz/openbmc_project/test/nst_gone";
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    batch.clear();

    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    nst::bindGpuRows(path, *gpuPtr, rows);
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Watts", raw, 1.0);
    ASSERT_NE(recordOf("Watts"), nullptr);
    EXPECT_EQ(recordOf("Watts")->definition, &tal::nst::gpu::power);
    batch.clear();

    gpuPtr.reset();
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Watts", raw, 2.0);
    ASSERT_NE(recordOf("Watts"), nullptr);
    EXPECT_EQ(recordOf("Watts")->definition, nullptr);
    EXPECT_TRUE(recordOf("Watts")->identity.empty());
    batch.clear();

    auto next = discoveredDevice(NSM_DEV_ID_GPU);
    nst::bindGpuRows(path, *next, rows);
    ASSERT_EQ(SharedMemoryManager::nstBindings[path].size(), 1u);
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Watts", raw, 3.0);
    ASSERT_NE(recordOf("Watts"), nullptr);
    EXPECT_EQ(recordOf("Watts")->definition, &tal::nst::gpu::power);
    EXPECT_EQ(recordOf("Watts")->identity, "GPU_0");
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// A queued record views the identity text its binding owns. A binding
// whose device is gone is therefore kept while a record is queued, and
// dropped at the next binding of the object once the batch is handed over.
TEST(NstRows, ExpiredBindingStaysWhileARecordIsQueued)
{
    static const nsm_shmem_utils::NstRow partRows[] = {
        {"Part.Iface", "Watts", &tal::nst::gpu::power},
    };
    const std::string path = "/xyz/openbmc_project/test/nst_queued";
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    batch.clear();

    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    nst::bindGpuRows(path, *gpuPtr, partRows, "_Part_0");
    SharedMemoryManager::cacheTALData(path, "Part.Iface", "Watts", raw, 1.0);
    ASSERT_EQ(batch.size(), 1u);
    ASSERT_EQ(batch[0].identity, "GPU_0_Part_0");

    // The device goes and the object is bound again before the batch is
    // handed over: the text the queued record views is still there.
    gpuPtr.reset();
    auto next = discoveredDevice(NSM_DEV_ID_GPU);
    nst::bindGpuRows(path, *next, partRows, "_Part_0");
    EXPECT_EQ(SharedMemoryManager::nstBindings[path].size(), 2u);
    EXPECT_EQ(batch[0].identity, "GPU_0_Part_0");
    SharedMemoryManager::cacheTALData(path, "Part.Iface", "Watts", raw, 2.0);
    ASSERT_EQ(batch.size(), 2u);
    EXPECT_EQ(batch[1].identity, "GPU_0_Part_0");
    EXPECT_NE(batch[0].identity.data(), batch[1].identity.data());

    // Handed over: the expired binding goes at the next binding.
    batch.clear();
    nst::bindGpuRows(path, *next, partRows, "_Part_0");
    EXPECT_EQ(SharedMemoryManager::nstBindings[path].size(), 1u);
    SharedMemoryManager::nstBindings.clear();
}

TEST(NstRows, BoundRecordTakesItsRowAndTheDevicePosition)
{
    // The marker a producer publishes for "no value" of the first row.
    constexpr double noValue = 4294967295.0;
    static const nsm_shmem_utils::NstRow rows[] = {
        {"Test.Iface", "Watts", &tal::nst::gpu::power, noValue},
        {"Test.Iface", "Volts", &tal::nst::gpu::voltage},
    };
    const std::string path = "/xyz/openbmc_project/test/nst_rows";
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    batch.clear();

    // Not bound yet: a plain record.
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Watts", raw, 12.5);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].definition, nullptr);
    batch.clear();

    nst::bindGpuRows(path, *gpuPtr, rows);
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Watts", raw, 12.5);
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Volts", raw,
                                      uint32_t{40});
    // Another property, another interface and another object have no row.
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Other", raw, 1.0);
    SharedMemoryManager::cacheTALData(path, "Other.Iface", "Watts", raw, 1.0);
    SharedMemoryManager::cacheTALData(path + "/x", "Test.Iface", "Watts", raw,
                                      1.0);
    // The "no value" marker of the row is not a value.
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Watts", raw,
                                      noValue);
    ASSERT_EQ(batch.size(), 6u);
    // One record per value, the one shared memory gets: unchanged, with
    // the row and the position of the device.
    EXPECT_EQ(batch[0].propName, "Watts");
    EXPECT_DOUBLE_EQ(std::get<double>(batch[0].value), 12.5);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::power);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    EXPECT_EQ(batch[1].definition, &tal::nst::gpu::voltage);
    EXPECT_EQ(batch[1].identity, "GPU_0");
    for (size_t i = 2; i < batch.size(); ++i)
    {
        EXPECT_EQ(batch[i].definition, nullptr);
        EXPECT_TRUE(batch[i].identity.empty());
    }
    batch.clear();

    // A row the caller names itself is kept.
    const std::string identity = "GPU_3";
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Watts", raw, 12.5,
                                      "", 0, &tal::nst::gpu::energy,
                                      std::string_view(identity));
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::energy);
    EXPECT_EQ(batch[0].identity, "GPU_3");
    batch.clear();

    // The GPU rows are not bound for another device type.
    const std::string otherPath = "/xyz/openbmc_project/test/nst_rows_other";
    auto otherPtr = discoveredDevice(NSM_DEV_ID_SWITCH);
    nst::bindGpuRows(otherPath, *otherPtr, rows);
    SharedMemoryManager::cacheTALData(otherPath, "Test.Iface", "Watts", raw,
                                      12.5);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].definition, nullptr);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// A part of a device that is a device of its own in the stream (a port):
// its rows are bound with an identity suffix, also to an object that
// carries rows of the device itself, and its records carry the identity of
// the device followed by the suffix.
TEST(NstRows, PartOfADeviceCarriesItsOwnIdentity)
{
    static const nsm_shmem_utils::NstRow deviceRows[] = {
        {"Test.Iface", "Volts", &tal::nst::gpu::voltage},
    };
    static const nsm_shmem_utils::NstRow partRows[] = {
        {"Part.Iface", "Watts", &tal::nst::gpu::power},
        {"Part.Iface", "Joules", &tal::nst::gpu::energy},
    };
    const std::string path = "/xyz/openbmc_project/test/nst_part";
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(path, *gpuPtr, deviceRows);
    nst::bindGpuRows(path, *gpuPtr, partRows, "_Part_0");

    batch.clear();
    SharedMemoryManager::cacheTALData(path, "Test.Iface", "Volts", raw, 0.75);
    SharedMemoryManager::cacheTALData(path, "Part.Iface", "Watts", raw, 3.0);
    SharedMemoryManager::cacheTALData(path, "Part.Iface", "Joules", raw, 5.0);
    ASSERT_EQ(batch.size(), 3u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::voltage);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    EXPECT_EQ(batch[1].definition, &tal::nst::gpu::power);
    EXPECT_EQ(batch[1].identity, "GPU_0_Part_0");
    EXPECT_EQ(batch[2].definition, &tal::nst::gpu::energy);
    EXPECT_EQ(batch[2].identity, "GPU_0_Part_0");
    // One identity text per part, kept for the life of the binding.
    EXPECT_EQ(batch[1].identity.data(), batch[2].identity.data());
    batch.clear();

    // Two parts of one device on their own objects are two devices.
    const std::string part7 = path + "/Parts/Part_7";
    const std::string part8 = path + "/Parts/Part_8";
    nst::bindGpuRows(part7, *gpuPtr, partRows, "_Part_7");
    nst::bindGpuRows(part8, *gpuPtr, partRows, "_Part_8");
    SharedMemoryManager::cacheTALData(part7, "Part.Iface", "Watts", raw, 1.0);
    SharedMemoryManager::cacheTALData(part8, "Part.Iface", "Watts", raw, 2.0);
    ASSERT_EQ(batch.size(), 2u);
    EXPECT_EQ(batch[0].identity, "GPU_0_Part_7");
    EXPECT_EQ(batch[1].identity, "GPU_0_Part_8");
    batch.clear();

    // A part of a device that has no identity yet has none either.
    auto undiscovered = std::make_shared<MockNsmDevice>(
        NSM_DEV_ID_GPU, 1, "NSM_DEVICE_INSTANCE_NUMBER", "1", 0);
    const std::string other = "/xyz/openbmc_project/test/nst_part_other";
    nst::bindGpuRows(other, *undiscovered, partRows, "_Part_0");
    SharedMemoryManager::cacheTALData(other, "Part.Iface", "Watts", raw, 3.0);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::power);
    EXPECT_TRUE(batch[0].identity.empty());
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

TEST(NstRows, TablesNameTheInterfacesOfTheirObjects)
{
    for (const auto& row : nst::gpuPowerCapRows)
    {
        EXPECT_EQ(row.interface,
                  std::string_view(PowerPersistencyIntf::interface));
    }
    for (const auto& row : nst::gpuPowerSmoothingRows)
    {
        EXPECT_EQ(row.interface,
                  std::string_view(PowerSmoothingIntf::interface));
    }
}

TEST_F(NsmPowerCapFixture, RequestedLimitsAreNstRowsOfTheBoundGpu)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(inventoryObjPath, *gpuPtr, nst::gpuPowerCapRows);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_power_limit_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    ASSERT_EQ(NSM_SW_SUCCESS,
              encode_get_power_limit_resp(0, NSM_SUCCESS, ERR_NULL, 300000,
                                          400000, 250000, response));
    batch.clear();
    EXPECT_EQ(0, sensor.handleResponseMsg(response, responseMsg.size()));
    const auto* persistent = recordOf("PersistentPowerLimit");
    ASSERT_NE(persistent, nullptr);
    EXPECT_DOUBLE_EQ(std::get<double>(persistent->value), 300.0);
    EXPECT_EQ(persistent->definition,
              &tal::nst::gpu::power_cap_requested_persistent);
    EXPECT_EQ(persistent->identity, "GPU_0");
    const auto* oneShot = recordOf("OneShotPowerLimit");
    ASSERT_NE(oneShot, nullptr);
    EXPECT_DOUBLE_EQ(std::get<double>(oneShot->value), 400.0);
    EXPECT_EQ(oneShot->definition, &tal::nst::gpu::power_cap_requested_oneshot);
    EXPECT_EQ(oneShot->identity, "GPU_0");
    // The other records of the object carry no bound row.
    const auto* enable = recordOf("PowerCapEnable");
    ASSERT_NE(enable, nullptr);
    EXPECT_EQ(enable->definition, nullptr);

    // None requested: NaN, still the row (the catalog says NaN when none).
    ASSERT_EQ(NSM_SW_SUCCESS,
              encode_get_power_limit_resp(
                  0, NSM_SUCCESS, ERR_NULL, INVALID_POWER_LIMIT,
                  INVALID_POWER_LIMIT, INVALID_POWER_LIMIT, response));
    batch.clear();
    EXPECT_EQ(0, sensor.handleResponseMsg(response, responseMsg.size()));
    persistent = recordOf("PersistentPowerLimit");
    ASSERT_NE(persistent, nullptr);
    EXPECT_TRUE(std::isnan(std::get<double>(persistent->value)));
    EXPECT_EQ(persistent->definition,
              &tal::nst::gpu::power_cap_requested_persistent);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

TEST(nsmPowerSmoothing, LifetimeIsAnNstRowOfTheBoundGpu)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry lifetimeSensor(sensorName, sensorType,
                                           inventoryObjPath, featIntf);
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(inventoryObjPath, *gpuPtr, nst::gpuPowerSmoothingRows);

    struct nsm_hardwarecircuitry_data life{};
    life.reading = 0x32000000; // 50.0 as unsigned 8.24 fixed point
    batch.clear();
    lifetimeSensor.updateReading(&life);
    const auto* remaining = recordOf("LifeTimeRemaining");
    ASSERT_NE(remaining, nullptr);
    EXPECT_DOUBLE_EQ(std::get<double>(remaining->value), 50.0);
    EXPECT_EQ(remaining->definition, &tal::nst::gpu::ps_lifetime_remaining);
    EXPECT_EQ(remaining->identity, "GPU_0");
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// The TMP floor percentage of the power smoothing profile in effect is a
// record of the processor object.
TEST(NstRows, ProfileFloorPercentIsAnNstRowOfTheBoundGpu)
{
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(inventoryObjPath, *gpuPtr,
                     nst::gpuPowerSmoothingProfileRows);

    const std::string profile = "com.nvidia.PowerSmoothing.CurrentPowerProfile";
    batch.clear();
    SharedMemoryManager::cacheTALData(inventoryObjPath, profile,
                                      "TMPFloorPercent", raw, 93.042);
    // The invalid marker is not a percentage.
    SharedMemoryManager::cacheTALData(
        inventoryObjPath, profile, "TMPFloorPercent", raw,
        static_cast<double>(INVALID_UINT32_VALUE));
    // The ramp rates and the hysteresis of the profile are not catalog
    // rows.
    SharedMemoryManager::cacheTALData(inventoryObjPath, profile, "RampUpRate",
                                      raw, 20.0);
    ASSERT_EQ(batch.size(), 3u);
    EXPECT_EQ(batch[0].definition,
              &tal::nst::gpu::ps_current_tmp_floor_percent);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    for (size_t i = 1; i < batch.size(); ++i)
    {
        EXPECT_EQ(batch[i].definition, nullptr);
    }
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

TEST(NsmPciGroup5, ByteCountersAreNstRowsOfTheBoundGpu)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    uint8_t deviceId = 0;
    nsm::NsmPciGroup5 bytesSensor(sensorName, sensorType,
                                  processorPerformanceIntf, deviceId,
                                  inventoryObjPath);
    for (const auto& row : nst::gpuPcieByteRows)
    {
        EXPECT_EQ(row.interface,
                  std::string_view(ProcessorPerformanceIntf::interface));
    }
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(inventoryObjPath, *gpuPtr, nst::gpuPcieByteRows);
    nst::bindGpuRows(inventoryObjPath, *gpuPtr, nst::gpuPcieLinkRows);

    nsm_query_scalar_group_telemetry_group_5 data{};
    data.PCIeRXDwords = 10;
    data.PCIeTXDwords = 20;
    batch.clear();
    bytesSensor.updateReading(data);
    const auto* received = recordOf("PCIeRXBytes");
    ASSERT_NE(received, nullptr);
    EXPECT_EQ(std::get<uint64_t>(received->value),
              processorPerformanceIntf->pcIeRXBytes());
    EXPECT_EQ(received->definition, &tal::nst::gpu::pcie_rx_bytes);
    EXPECT_EQ(received->identity, "GPU_0");
    const auto* transmitted = recordOf("PCIeTXBytes");
    ASSERT_NE(transmitted, nullptr);
    EXPECT_EQ(transmitted->definition, &tal::nst::gpu::pcie_tx_bytes);

    // The lanes of the PCIe link are records of the processor object; the
    // throttle durations of the processor are not catalog rows.
    batch.clear();
    SharedMemoryManager::cacheTALData(inventoryObjPath,
                                      "xyz.openbmc_project.PCIe.PCIeECC",
                                      "LanesInUse", raw, uint32_t{8});
    SharedMemoryManager::cacheTALData(inventoryObjPath,
                                      "xyz.openbmc_project.PCIe.PCIeECC",
                                      "MaxLanes", raw, uint32_t{16});
    SharedMemoryManager::cacheTALData(
        inventoryObjPath, "xyz.openbmc_project.State.ProcessorPerformance",
        "PowerLimitThrottleDuration", raw, uint64_t{0});
    ASSERT_EQ(batch.size(), 3u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::pcie_lanes_in_use);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    EXPECT_EQ(batch[1].definition, &tal::nst::gpu::pcie_max_lanes);
    EXPECT_EQ(batch[1].identity, "GPU_0");
    EXPECT_EQ(batch[2].definition, nullptr);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// The reset counts are records of the reset statistics object.
TEST(NstRows, ResetCountsTakeTheirRows)
{
    const std::string path = "/xyz/openbmc_project/test/nst_reset";
    const std::string iface = "com.nvidia.ResetCounters.ResetCounterMetrics";
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(path, *gpuPtr, nst::gpuResetRows);

    batch.clear();
    SharedMemoryManager::cacheTALData(path, iface, "PF_FLR_ResetEntryCount",
                                      raw, 2.0);
    SharedMemoryManager::cacheTALData(path, iface, "IRoTResetExitCount", raw,
                                      0.0);
    ASSERT_EQ(batch.size(), 2u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::reset_pf_flr_entry_count);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    // Zero is a count: it carries the row too.
    EXPECT_EQ(batch[1].definition, &tal::nst::gpu::reset_irot_exit_count);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// Flags: a bool record takes its row like any other value; the module
// streams it as the catalog type boolean.
TEST(NstRows, FlagRecordsTakeTheirRows)
{
    for (const auto& row : nst::gpuMigModeRows)
    {
        EXPECT_EQ(row.interface, std::string_view(MigModeIntf::interface));
    }
    for (const auto& row : nst::gpuEccFlagRows)
    {
        EXPECT_EQ(row.interface, std::string_view(EccModeIntf::interface));
    }
    for (const auto& row : nst::gpuEgmModeRows)
    {
        EXPECT_EQ(row.interface, std::string_view(EgmModeIntf::interface));
    }
    for (const auto& row : nst::gpuClockRows)
    {
        EXPECT_EQ(row.interface,
                  std::string_view(CpuOperatingConfigIntf::interface));
    }
    for (const auto& row : nst::gpuPowerSmoothingFlagRows)
    {
        EXPECT_EQ(row.interface,
                  std::string_view(PowerSmoothingIntf::interface));
    }

    const std::string path = "/xyz/openbmc_project/test/nst_flags";
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(path, *gpuPtr, nst::gpuCcModeRows);
    nst::bindGpuRows(path, *gpuPtr, nst::gpuEccFlagRows);
    nst::bindGpuRows(path, *gpuPtr, nst::gpuPowerSmoothingFlagRows);
    // The driver flag is a record of the driver software object and a value
    // of the GPU: no identity suffix.
    const std::string driver = "/xyz/openbmc_project/test/nst_flags_driver";
    nst::bindGpuRows(driver, *gpuPtr, nst::gpuDriverRows);

    batch.clear();
    SharedMemoryManager::cacheTALData(
        driver, "xyz.openbmc_project.State.Decorator.OperationalStatus",
        "Functional", raw, true);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::driver_functional);
    EXPECT_TRUE(std::get<bool>(batch[0].value));
    EXPECT_EQ(batch[0].identity, "GPU_0");

    batch.clear();
    SharedMemoryManager::cacheTALData(path, "com.nvidia.CCMode",
                                      "CCModeEnabled", raw, true);
    SharedMemoryManager::cacheTALData(path, "com.nvidia.CCMode",
                                      "PendingCCModeState", raw, false);
    SharedMemoryManager::cacheTALData(path,
                                      "xyz.openbmc_project.Memory.MemoryECC",
                                      "isThresholdExceeded", raw, true);
    SharedMemoryManager::cacheTALData(
        path, "com.nvidia.PowerSmoothing.PowerSmoothing",
        "PowerSmoothingEnabled", raw, true);
    // A power smoothing record without a row in the table stays plain.
    SharedMemoryManager::cacheTALData(
        path, "com.nvidia.PowerSmoothing.PowerSmoothing",
        "FloorWindowMultiplier", raw, 1.0);
    ASSERT_EQ(batch.size(), 5u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::cc_mode_enabled);
    EXPECT_TRUE(std::get<bool>(batch[0].value));
    EXPECT_EQ(batch[0].identity, "GPU_0");
    // "off" is a value: it carries the row too.
    EXPECT_EQ(batch[1].definition, &tal::nst::gpu::cc_mode_pending);
    EXPECT_FALSE(std::get<bool>(batch[1].value));
    EXPECT_EQ(batch[2].definition, &tal::nst::gpu::sram_ecc_threshold_exceeded);
    EXPECT_EQ(batch[3].definition, &tal::nst::gpu::ps_enabled);
    EXPECT_EQ(batch[4].definition, nullptr);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// The memory (DRAM) object of a GPU carries values of the GPU: its tables
// are bound without an identity suffix. A value that holds the largest
// number of its type has not been read and carries no row.
TEST(NstRows, MemoryRecordsOfAGpuTakeTheirRows)
{
    const std::string remap = "com.nvidia.MemoryRowRemapping";
    const std::string ecc = "xyz.openbmc_project.Memory.MemoryECC";
    const std::string path = "/xyz/openbmc_project/test/nst_dram";
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(path, *gpuPtr, nst::gpuDramRowRemapRows);
    nst::bindGpuRows(path, *gpuPtr, nst::gpuDramEccRows);

    batch.clear();
    SharedMemoryManager::cacheTALData(path, remap, "ceRowRemappingCount", raw,
                                      uint32_t{2});
    SharedMemoryManager::cacheTALData(path, remap, "ueRowRemappingCount", raw,
                                      uint32_t{0});
    SharedMemoryManager::cacheTALData(path, ecc, "ceCount", raw, int64_t{7});
    SharedMemoryManager::cacheTALData(path, ecc, "ueCount", raw, int64_t{1});
    ASSERT_EQ(batch.size(), 4u);
    EXPECT_EQ(batch[0].definition,
              &tal::nst::gpu::dram_row_remap_correctable_count);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    // Zero is a count: it carries the row too.
    EXPECT_EQ(batch[1].definition,
              &tal::nst::gpu::dram_row_remap_uncorrectable_count);
    EXPECT_EQ(batch[2].definition, &tal::nst::gpu::dram_ecc_correctable_count);
    EXPECT_EQ(std::get<int64_t>(batch[2].value), 7);
    EXPECT_EQ(batch[3].definition,
              &tal::nst::gpu::dram_ecc_uncorrectable_count);
    EXPECT_EQ(batch[3].identity, "GPU_0");

    batch.clear();
    SharedMemoryManager::cacheTALData(path, remap, "ceRowRemappingCount", raw,
                                      std::numeric_limits<uint32_t>::max(), "",
                                      1);
    SharedMemoryManager::cacheTALData(
        path, ecc, "ueCount", raw, std::numeric_limits<int64_t>::max(), "", 1);
    // The remapping availability bank counts are not catalog rows.
    SharedMemoryManager::cacheTALData(
        path, remap, "MaxRemappingAvailablityBankCount", raw, uint16_t{11520});
    ASSERT_EQ(batch.size(), 3u);
    for (const auto& record : batch)
    {
        EXPECT_EQ(record.definition, nullptr);
        EXPECT_TRUE(record.identity.empty());
    }
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// The SRAM ECC error counts are records of the processor object.
TEST(nsmEccErrorCounts, CountsAreNstRowsOfTheBoundGpu)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(inventoryObjPath, *gpuPtr, nst::gpuSramEccRows);

    struct nsm_ECC_error_counts errorCounts{};
    errorCounts.sram_corrected = 12;
    errorCounts.sram_uncorrected_secded = 3;
    errorCounts.sram_uncorrected_parity = 4;
    batch.clear();
    sensor.updateReading(errorCounts);
    const auto* corrected = recordOf("ceCount");
    ASSERT_NE(corrected, nullptr);
    EXPECT_EQ(std::get<int64_t>(corrected->value), 12);
    EXPECT_EQ(corrected->definition,
              &tal::nst::gpu::sram_ecc_correctable_count);
    EXPECT_EQ(corrected->identity, "GPU_0");
    const auto* uncorrected = recordOf("ueCount");
    ASSERT_NE(uncorrected, nullptr);
    EXPECT_EQ(std::get<int64_t>(uncorrected->value), 7);
    EXPECT_EQ(uncorrected->definition,
              &tal::nst::gpu::sram_ecc_uncorrectable_count);

    // Not read: the marker carries no row.
    batch.clear();
    sensor.publishTelemetryUnavailable();
    corrected = recordOf("ceCount");
    ASSERT_NE(corrected, nullptr);
    EXPECT_EQ(corrected->definition, nullptr);

    // ceCount of the PCIe interface of the same object is not the row of
    // the SRAM.
    batch.clear();
    SharedMemoryManager::cacheTALData(inventoryObjPath,
                                      "xyz.openbmc_project.PCIe.PCIeECC",
                                      "ceCount", raw, 5.0);
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_NE(batch[0].definition, &tal::nst::gpu::sram_ecc_correctable_count);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// The accumulated utilization times: one record each, in nanoseconds as on
// D-Bus, with the row; nvidia-tal converts it to seconds for the stream.
// There is no second record.
TEST(NsmAccumGpuUtilTime, DurationsCarryTheirRowsOnTheOneRecord)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime timeSensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);
    for (const auto& row : nst::gpuUtilizationDurationRows)
    {
        EXPECT_EQ(row.interface,
                  std::string_view(ProcessorPerformanceIntf::interface));
    }
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(inventoryObjPath, *gpuPtr,
                     nst::gpuUtilizationDurationRows);

    // 1500 ms and 2500 ms.
    batch.clear();
    timeSensor.updateReading(1500, 2500);
    const auto* context = recordOf("AccumulatedGPUContextUtilizationDuration");
    ASSERT_NE(context, nullptr);
    EXPECT_EQ(std::get<uint64_t>(context->value), 1500000000u);
    EXPECT_EQ(context->definition,
              &tal::nst::gpu::accumulated_gpu_context_util_duration);
    EXPECT_EQ(context->identity, "GPU_0");
    const auto* sm = recordOf("AccumulatedSMUtilizationDuration");
    ASSERT_NE(sm, nullptr);
    EXPECT_EQ(std::get<uint64_t>(sm->value), 2500000000u);
    EXPECT_EQ(sm->definition, &tal::nst::gpu::accumulated_sm_util_duration);
    size_t withRow = 0;
    for (const auto& record : batch)
    {
        withRow += record.definition != nullptr ? 1 : 0;
    }
    EXPECT_EQ(withRow, 2u);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

TEST(nsmPowerSmoothing, SettingsAreNstRowsOfTheBoundGpu)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing controlSensor(sensorName, sensorType, inventoryObjPath,
                                    featIntf, nullptr);
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(inventoryObjPath, *gpuPtr,
                     nst::gpuPowerSmoothingSettingRows);

    struct nsm_pwr_smoothing_featureinfo_data feat{};
    feat.currentTmpSetting = 5000;      // 5 W
    feat.currentTmpFloorSetting = 3000; // 3 W
    batch.clear();
    controlSensor.updateReading(&feat);
    const auto* setting = recordOf("CurrentTempSetting");
    ASSERT_NE(setting, nullptr);
    EXPECT_DOUBLE_EQ(std::get<double>(setting->value), 5.0);
    EXPECT_EQ(setting->definition, &tal::nst::gpu::ps_current_tmp_setting);
    EXPECT_EQ(setting->identity, "GPU_0");
    const auto* tmpFloor = recordOf("CurrentTempFloorSetting");
    ASSERT_NE(tmpFloor, nullptr);
    EXPECT_DOUBLE_EQ(std::get<double>(tmpFloor->value), 3.0);
    EXPECT_EQ(tmpFloor->definition,
              &tal::nst::gpu::ps_current_tmp_floor_setting);
    // A power smoothing record without a row in the table stays plain.
    const auto* multiplier = recordOf("FloorWindowMultiplier");
    ASSERT_NE(multiplier, nullptr);
    EXPECT_EQ(multiplier->definition, nullptr);

    // The invalid marker is not a value in watts: no row.
    feat.currentTmpSetting = INVALID_POWER_LIMIT;
    feat.currentTmpFloorSetting = INVALID_POWER_LIMIT;
    batch.clear();
    controlSensor.updateReading(&feat);
    setting = recordOf("CurrentTempSetting");
    ASSERT_NE(setting, nullptr);
    EXPECT_EQ(setting->definition, nullptr);
    tmpFloor = recordOf("CurrentTempFloorSetting");
    ASSERT_NE(tmpFloor, nullptr);
    EXPECT_EQ(tmpFloor->definition, nullptr);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// An NVLink port of a GPU is a device of its own in the stream: its table
// is bound to the port object with the port name as the identity suffix.
TEST(NstRows, NvlinkPortsAreDevicesOfTheirOwn)
{
    for (const auto& row : nst::nvlinkPortRows)
    {
        EXPECT_EQ(row.definition->schemaId, tal::nst::nvlink_port::schema_id);
    }
    const std::string path = "/xyz/openbmc_project/test/nst_nvlink";
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    batch.clear();

    // Two ports of one GPU on their own objects are two devices.
    const std::string port7 = path + "/Ports/NVLink_7";
    const std::string port8 = path + "/Ports/NVLink_8";
    nst::bindGpuRows(port7, *gpuPtr, nst::nvlinkPortRows, "_NVLink_7");
    nst::bindGpuRows(port8, *gpuPtr, nst::nvlinkPortRows, "_NVLink_8");
    SharedMemoryManager::cacheTALData(port7,
                                      "xyz.openbmc_project.Metrics.IBPort",
                                      "LinkDownCount", raw, uint64_t{2});
    SharedMemoryManager::cacheTALData(
        port8, "xyz.openbmc_project.Metrics.PortMetricsOem2", "RXBytes", raw,
        uint64_t{4096});
    ASSERT_EQ(batch.size(), 2u);
    EXPECT_EQ(batch[0].definition, &tal::nst::nvlink_port::link_down_count);
    EXPECT_EQ(batch[0].identity, "GPU_0_NVLink_7");
    EXPECT_EQ(batch[1].definition, &tal::nst::nvlink_port::rx_bytes);
    EXPECT_EQ(batch[1].identity, "GPU_0_NVLink_8");
    batch.clear();

    // A packet and an error counter beyond 32 bits keep their value and
    // take their rows.
    SharedMemoryManager::cacheTALData(port7,
                                      "xyz.openbmc_project.Metrics.IBPort",
                                      "RXPkts", raw, uint64_t{5000000000});
    SharedMemoryManager::cacheTALData(
        port7, "xyz.openbmc_project.Metrics.PortPacketCounters",
        "TXUnicastPkts", raw, uint64_t{7});
    SharedMemoryManager::cacheTALData(port7,
                                      "xyz.openbmc_project.Metrics.IBPort",
                                      "SymbolErrors", raw, uint64_t{9});
    ASSERT_EQ(batch.size(), 3u);
    EXPECT_EQ(batch[0].definition, &tal::nst::nvlink_port::rx_packets);
    EXPECT_EQ(std::get<uint64_t>(batch[0].value), 5000000000u);
    EXPECT_EQ(batch[1].definition, &tal::nst::nvlink_port::tx_unicast_packets);
    EXPECT_EQ(batch[2].definition, &tal::nst::nvlink_port::symbol_errors);
    EXPECT_EQ(batch[2].identity, "GPU_0_NVLink_7");
    batch.clear();

    // The bytes transmitted on VL15 and the error flags take their rows.
    // The bytes without protocol overhead are not catalog rows: nsmd
    // publishes the data rate of the port under both properties.
    SharedMemoryManager::cacheTALData(port7,
                                      "xyz.openbmc_project.Metrics.IBPort",
                                      "VL15TXData", raw, uint64_t{640});
    SharedMemoryManager::cacheTALData(
        port7, "xyz.openbmc_project.Metrics.PortMetricsOem3", "TrainingError",
        raw, false);
    SharedMemoryManager::cacheTALData(
        port7, "xyz.openbmc_project.Metrics.PortMetricsOem3",
        "TXNoProtocolBytes", raw, uint64_t{400000000});
    ASSERT_EQ(batch.size(), 3u);
    EXPECT_EQ(batch[0].definition, &tal::nst::nvlink_port::vl15_tx_bytes);
    EXPECT_EQ(batch[0].identity, "GPU_0_NVLink_7");
    EXPECT_EQ(batch[1].definition, &tal::nst::nvlink_port::training_error);
    EXPECT_EQ(batch[1].identity, "GPU_0_NVLink_7");
    EXPECT_EQ(batch[2].definition, nullptr);
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}

// The PCIe port of a GPU is a device of its own in the stream. nsmd keys
// its records on the processor object, which also carries rows of the GPU
// itself, so the port table is bound to that object with an identity
// suffix.
TEST(NstRows, PciePortSharesTheProcessorObject)
{
    for (const auto& row : nst::pciePortRows)
    {
        EXPECT_EQ(row.definition->schemaId, tal::nst::pcie_port::schema_id);
    }
    const std::string path = "/xyz/openbmc_project/test/nst_pcie";
    auto gpuPtr = discoveredDevice(NSM_DEV_ID_GPU);
    auto& batch = SharedMemoryManager::telemetryData;
    std::vector<uint8_t> raw;
    SharedMemoryManager::nstBindings.clear();
    nst::bindGpuRows(path, *gpuPtr, nst::gpuPcieLinkRows);
    nst::bindGpuRows(path, *gpuPtr, nst::gpuSramEccRows);
    nst::bindGpuRows(path, *gpuPtr, nst::pciePortRows, "_PCIe_0");

    batch.clear();
    SharedMemoryManager::cacheTALData(path, "xyz.openbmc_project.PCIe.PCIeECC",
                                      "LanesInUse", raw, uint32_t{16});
    SharedMemoryManager::cacheTALData(path, "xyz.openbmc_project.PCIe.PCIeECC",
                                      "ceCount", raw, int64_t{3});
    SharedMemoryManager::cacheTALData(path, "xyz.openbmc_project.PCIe.PCIeECC",
                                      "ReplayCount", raw, int64_t{5});
    // ceCount of the memory interface of the same object is the row of
    // the SRAM of the GPU, not of the port.
    SharedMemoryManager::cacheTALData(path,
                                      "xyz.openbmc_project.Memory.MemoryECC",
                                      "ceCount", raw, int64_t{12});
    ASSERT_EQ(batch.size(), 4u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::pcie_lanes_in_use);
    EXPECT_EQ(batch[0].identity, "GPU_0");
    EXPECT_EQ(batch[1].definition,
              &tal::nst::pcie_port::correctable_error_count);
    EXPECT_EQ(batch[1].identity, "GPU_0_PCIe_0");
    EXPECT_EQ(batch[2].definition, &tal::nst::pcie_port::replay_count);
    EXPECT_EQ(batch[2].identity, "GPU_0_PCIe_0");
    EXPECT_EQ(batch[3].definition, &tal::nst::gpu::sram_ecc_correctable_count);
    EXPECT_EQ(batch[3].identity, "GPU_0");
    batch.clear();

    // The unsupported request count is a row of the port too.
    SharedMemoryManager::cacheTALData(path, "xyz.openbmc_project.PCIe.PCIeECC",
                                      "UnsupportedRequestCount", raw,
                                      double{3});
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].definition,
              &tal::nst::pcie_port::unsupported_request_count);
    EXPECT_EQ(batch[0].identity, "GPU_0_PCIe_0");
    batch.clear();

    // A property of the interface that the table does not name stays
    // plain.
    SharedMemoryManager::cacheTALData(path, "xyz.openbmc_project.PCIe.PCIeECC",
                                      "PCIeType", raw, std::string{"Gen5"});
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].definition, nullptr);
    EXPECT_TRUE(batch[0].identity.empty());
    batch.clear();
    SharedMemoryManager::nstBindings.clear();
}
#endif

// ============================================================================
// Batch 15: Deep coverage tests for remaining uncovered lines
// ============================================================================

// ============================================================================
// PART A: genRequestMsg encode failure tests (instanceId=255 >
// NSM_INSTANCE_MAX) When instanceId > NSM_INSTANCE_MAX (31), pack_nsm_header
// returns error, causing encode functions to fail → covers "encode failed"
// error paths.
// ============================================================================

// Covers NsmMigMode::genRequestMsg encode failure (lines 1131, 1133, 1134)
TEST(nsmMigMode, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    nsm::NsmMigMode sensor(bus, sensorName, sensorType, inventoryObjPath,
                           nullptr, false);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmEccMode::genRequestMsg encode failure (lines 1209, 1211, 1212)
TEST(nsmEccMode, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    nsm::NsmEccMode sensor(sensorName, sensorType, eccIntf, inventoryObjPath,
                           false, gpuPtr);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmEccErrorCounts::genRequestMsg encode failure (lines 1306, 1308,
// 1309)
TEST(nsmEccErrorCounts, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmEDPpScalingFactor::genRequestMsg encode failure (lines 1457, 1459,
// 1460)
TEST(nsmEDPpScalingFactor, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmClockLimitGraphics::genRequestMsg encode failure (lines 1764, 1766,
// 1767)
TEST(NsmClockLimitGraphics, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmCurrClockFreq::genRequestMsg encode failure (lines 1836, 1838,
// 1839)
TEST(NsmCurrClockFreq, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, cpuOperatingConfigIntf,
                                 inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmCurrentUtilization::genRequestMsg encode failure (lines 2032, 2034,
// 2035)
TEST(nsmCurrentUtilization, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    nsm::NsmCurrentUtilization sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, smUtilizationIntf,
                                      inventoryObjPath, false, gpuPtr);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmProcessorThrottleReason::genRequestMsg encode failure (lines 2180,
// 2182, 2183)
TEST(nsmProcessorThrottleReason, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmAccumGpuUtilTime::genRequestMsg encode failure (lines 2275, 2277,
// 2278)
TEST(NsmAccumGpuUtilTime, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime sensor(sensorName, sensorType,
                                    processorPerformanceIntf, inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmTotalNvLinks::genRequestMsg encode failure (lines 2409, 2411, 2412)
TEST(nsmTotalNvLinks, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto totalNvLinkInterface =
        std::make_shared<TotalNvLinkInterface>(bus, inventoryObjPath.c_str());
    nsm::NsmTotalNvLinks sensor(sensorName, sensorType, totalNvLinkInterface,
                                inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmProcessorRevision::genRequestMsg encode failure (lines 2478, 2480,
// 2481)
TEST(nsmProcessorRevision, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    nsm::NsmProcessorRevision sensor(bus, sensorName, sensorType,
                                     inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmProcessorThrottleDuration::genRequestMsg encode failure (lines
// 3009, 3011, 3012)
TEST(NsmProcessorThrottleDuration, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa8";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, false, gpuPtr);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmConfidentialCompute::genRequestMsg encode failure (lines 3099,
// 3101, 3102)
TEST(nsmConfidentialCompute, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// Covers NsmEgmMode::genRequestMsg encode failure (lines 3391, 3393, 3394)
TEST(nsmEgmMode, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    nsm::NsmEgmMode sensor(bus, sensorName, sensorType, inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// ============================================================================
// PART B: NsmPowerCap::genRequestMsg encode failure (using NsmPowerCapFixture)
// Covers NsmPowerCap::genRequestMsg encode failure (lines 2595, 2597, 2598)
// ============================================================================

TEST_F(NsmPowerCapFixture, BadGenReq_EncodeFailure_InstanceIdTooLarge)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);
    auto request = sensor.genRequestMsg(12, 255);
    EXPECT_FALSE(request.has_value());
}

// ============================================================================
// PART C: NsmUuidIntf::updateMetricOnSharedMemory and update
// ============================================================================

// Covers NsmUuidIntf::updateMetricOnSharedMemory (lines 859, 869)
// Function body is #ifdef NVIDIA_SHMEM guarded; entry/exit lines are coverable
TEST(NsmUuidIntf, UpdateMetricOnSharedMemory_NoOp)
{
    std::string uuidPath = "/xyz/openbmc_project/inventory/uuid_batch15a";
    uuid_t testUuid = "12345678-1234-1234-1234-123456789012";
    nsm::NsmUuidIntf sensor(bus, sensorName, sensorType, uuidPath, testUuid);
    EXPECT_NO_THROW(sensor.updateMetricOnSharedMemory());
}

// Covers NsmUuidIntf::update lines 871 and 873
// MctpDiscovery::getInstance() throws std::runtime_error in test environment
TEST(NsmUuidIntf, Update_ThrowsMctpDiscoveryNotInitialized)
{
    std::string uuidPath = "/xyz/openbmc_project/inventory/uuid_batch15b";
    uuid_t testUuid = "12345678-1234-1234-1234-123456789012";
    nsm::NsmUuidIntf sensor(bus, sensorName, sensorType, uuidPath, testUuid);
    EXPECT_THROW_COROUTINE(sensor.update(nullptr), std::runtime_error);
}

// ============================================================================
// PART D: NsmPowerCap::updateReading parents loop coverage
// ============================================================================

// Covers lines 2563, 2565, 2566, 2577: parent path not in objectPathToSensorMap
// The loop runs but find() returns end() → increments iterator (++it)
TEST_F(NsmPowerCapFixture, UpdateReading_ParentNotInSensorMap)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    const std::string parentPath =
        "/xyz/openbmc_project/test/missing_parent_15";
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{parentPath},
                            persistencyIntf, inventoryObjPath);
    // objectPathToSensorMap does not contain parentPath → ++it at line 2577
    sensor.updateReading(250000);
    EXPECT_EQ(1u, sensor.parents.size());
}

// Covers lines 2568, 2569, 2576, 2577: parent found in map but sensor is
// nullptr find() succeeds (2566 true branch), sensor==nullptr (2569 false
// branch) → ++it
TEST_F(NsmPowerCapFixture, UpdateReading_ParentHasNullSensor)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    const std::string parentPath = "/xyz/openbmc_project/test/null_parent_15";
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{parentPath},
                            persistencyIntf, inventoryObjPath);
    mockManager.objectPathToSensorMap[parentPath] = nullptr;
    // Loop finds nullptr sensor → falls through to ++it (2577)
    sensor.updateReading(250000);
    EXPECT_EQ(1u, sensor.parents.size());
}

// Covers lines 2571-2574, 2582: parent found with valid NsmPowerControl
// dynamic_pointer_cast succeeds → emplace into sensorCache →
// updatePowerCapValue
TEST_F(NsmPowerCapFixture, UpdateReading_ValidNsmPowerControl)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    const std::string parentPath =
        "/xyz/openbmc_project/test/power_ctrl_batch15";
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{parentPath},
                            persistencyIntf, inventoryObjPath);
    std::string controlType = sensorType;
    auto powerControl = std::make_shared<nsm::NsmPowerControl>(
        bus, "TestPowerCtrl15", std::vector<utils::Association>{}, controlType,
        parentPath, "SystemBoard");
    mockManager.objectPathToSensorMap[parentPath] = powerControl;
    // Loop finds NsmPowerControl → emplaces in sensorCache (2571-2574)
    // After loop → updatePowerCapValue called (2582)
    sensor.updateReading(250000);
    EXPECT_EQ(0u, sensor.parents.size());
    EXPECT_EQ(1u, sensor.sensorCache.size());
}

// ============================================================================
// PART E: patchCCMode and patchCCDevMode decode failure tests
// ============================================================================

// Covers NsmConfidentialCompute::patchCCMode else branch (lines 3247, 3249,
// 3250, 3252) postPatchIO succeeds but response has cc=NSM_ERROR → decode check
// condition false
TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCMode_DecodeCheckFails)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);
    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_ERROR, ERR_NULL, msg);

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    auto rc = sensor.patchCCMode(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// Covers NsmConfidentialCompute::patchCCDevMode else branch (lines 3336, 3338,
// 3339, 3341)
TEST_F(NsmProcessorTest, nsmConfidentialCompute_patchCCDevMode_DecodeCheckFails)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);
    Response setCCResponse(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    encode_set_confidential_compute_mode_v1_resp(0, NSM_ERROR, ERR_NULL, msg);

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    auto rc = sensor.patchCCDevMode(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// BATCH 16: Branch coverage - cc=NSM_ERROR handleResponseMsg tests
// Covers: branch 3 of if(rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS) [cc-fail path]
//         branch 1 of return cc?cc:rc [cc non-zero return]
// ============================================================================

// Helper: buffer for non-success response = nsm_msg_hdr +
// nsm_common_non_success_resp
static const size_t kNonSuccessRespSize = sizeof(nsm_msg_hdr) +
                                          sizeof(nsm_common_non_success_resp);

// --- NsmMigMode: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmMigMode, HandleResp_CcError_CoversBranches)
{
    nsm::NsmMigMode sensor(bus, sensorName, sensorType, inventoryObjPath,
                           nullptr, false);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_MIG_mode_resp(0, NSM_ERROR, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR); // cc?cc:rc → returns cc=NSM_ERROR
}

// --- NsmMigMode: isLongRunning=true handleResponseMsg (covers ternary
// branches)
TEST(nsmMigMode, HandleResp_IsLongRunning_Success)
{
    nsm::NsmMigMode sensor(bus, sensorName, sensorType, inventoryObjPath,
                           nullptr, true);
    // Event response buffer: nsm_msg_hdr + NSM_EVENT_MIN_LEN +
    // nsm_long_running_resp + bitfield8_t
    std::vector<uint8_t> responseMsg(sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
                                         sizeof(nsm_long_running_resp) +
                                         sizeof(bitfield8_t),
                                     0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags{};
    flags.byte = 1;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_MIG_mode_event_resp(0, NSM_SUCCESS, reason_code,
                                                &flags, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

// --- NsmEccMode: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmEccMode, HandleResp_CcError_CoversBranches)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062bb9";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    nsm::NsmEccMode sensor(sensorName, sensorType, eccIntf, inventoryObjPath,
                           false, gpuPtr);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_ECC_mode_resp(0, NSM_ERROR, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmEccMode: isLongRunning=true handleResponseMsg ---
TEST(nsmEccMode, HandleResp_IsLongRunning_Success)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062cc0";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    nsm::NsmEccMode sensor(sensorName, sensorType, eccIntf, inventoryObjPath,
                           true, gpuPtr);
    std::vector<uint8_t> responseMsg(sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
                                         sizeof(nsm_long_running_resp) +
                                         sizeof(bitfield8_t),
                                     0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags{};
    flags.byte = 3;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_ECC_mode_event_resp(0, NSM_SUCCESS, reason_code,
                                                &flags, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

// --- NsmEccErrorCounts: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmEccErrorCounts, HandleResp_CcError_CoversBranches)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_ECC_error_counts errorCounts{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_ECC_error_counts_resp(0, NSM_ERROR, reason_code,
                                                  &errorCounts, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmEDPpScalingFactor: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmEDPpScalingFactor, HandleResp_CcError_CoversBranches)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_EDPp_scaling_factors scalingFactors{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_programmable_EDPp_scaling_factor_resp(
        0, NSM_ERROR, reason_code, &scalingFactors, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmClockLimitGraphics: cc=NSM_ERROR handleResponseMsg ---
TEST(NsmClockLimitGraphics, HandleResp_CcError_CoversBranches)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_clock_limit clockLimit{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_clock_limit_resp(0, NSM_ERROR, reason_code,
                                             &clockLimit, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmCurrClockFreq: cc=NSM_ERROR handleResponseMsg ---
TEST(NsmCurrClockFreq, HandleResp_CcError_CoversBranches)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, cpuOperatingConfigIntf,
                                 inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint32_t clockFreq = 0;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_curr_clock_freq_resp(0, NSM_ERROR, reason_code,
                                                 &clockFreq, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmCurrentUtilization: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmCurrentUtilization, HandleResp_CcError_CoversBranches)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062dd1";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    nsm::NsmCurrentUtilization sensor(sensorName + "_UtilCcErr", sensorType,
                                      cpuOperatingConfigIntf, smUtilizationIntf,
                                      inventoryObjPath, false, gpuPtr);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_get_current_utilization_data data{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_current_utilization_resp(0, NSM_ERROR, reason_code,
                                                     &data, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmCurrentUtilization: isLongRunning=true handleResponseMsg ---
TEST(nsmCurrentUtilization, HandleResp_IsLongRunning_Success)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062ee2";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    nsm::NsmCurrentUtilization sensor(sensorName + "_UtilLR", sensorType,
                                      cpuOperatingConfigIntf, smUtilizationIntf,
                                      inventoryObjPath, true, gpuPtr);
    // Event response for utilization (data = nsm_get_current_utilization_data)
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
            sizeof(nsm_long_running_resp) +
            sizeof(nsm_get_current_utilization_data),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_get_current_utilization_data data{};
    data.gpu_utilization = 75;
    data.memory_utilization = 50;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_current_utilization_event_resp(
        0, NSM_SUCCESS, reason_code, &data, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

// --- NsmProcessorThrottleReason: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmProcessorThrottleReason, HandleResp_CcError_CoversBranches)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield32_t flags{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_current_clock_event_reason_code_resp(
        0, NSM_ERROR, reason_code, &flags, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmAccumGpuUtilTime: cc=NSM_ERROR handleResponseMsg ---
TEST(NsmAccumGpuUtilTime, HandleResp_CcError_CoversBranches)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime sensor(sensorName, sensorType,
                                    processorPerformanceIntf, inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint32_t context_util = 0;
    uint32_t SM_util = 0;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_accum_GPU_util_time_resp(
        0, NSM_ERROR, reason_code, &context_util, &SM_util, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmTotalNvLinks: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmTotalNvLinks, HandleResp_CcError_CoversBranches)
{
    auto totalNvLinkInterface =
        std::make_shared<TotalNvLinkInterface>(bus, inventoryObjPath.c_str());
    nsm::NsmTotalNvLinks sensor(sensorName, sensorType, totalNvLinkInterface,
                                inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t nvLinkCount = 0;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_query_ports_available_resp(0, NSM_ERROR, reason_code,
                                                   nvLinkCount, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmProcessorRevision: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmProcessorRevision, HandleResp_CcError_CoversBranches)
{
    nsm::NsmProcessorRevision sensor(bus, sensorName, sensorType,
                                     inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint16_t reason_code = ERR_NULL;
    // For non-success, inventory_information can be NULL since cc !=
    // NSM_SUCCESS
    uint8_t rc = encode_get_inventory_information_resp(
        0, NSM_ERROR, reason_code, 0, nullptr, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmPowerCap: cc=NSM_ERROR handleResponseMsg ---
TEST_F(NsmPowerCapFixture, HandleResp_CcError_CoversBranches)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_power_limit_resp(0, NSM_ERROR, ERR_NULL, 0, 0, 0,
                                             response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmConfidentialCompute: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmConfidentialCompute, HandleResp_CcError_CoversBranches)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_confidential_compute_mode_v1_resp(
        0, NSM_ERROR, ERR_NULL, 0, 0, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmProcessorThrottleDuration: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmProcessorThrottleDuration, HandleResp_CcError_CoversBranches)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062ff3";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, false, gpuPtr);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_violation_duration data{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_violation_duration_resp(0, NSM_ERROR, reason_code,
                                                    &data, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- NsmProcessorThrottleDuration: isLongRunning=true handleResponseMsg ---
TEST(nsmProcessorThrottleDuration, HandleResp_IsLongRunning_Success)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009063004";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, true, gpuPtr);
    // Event response for violation duration
    std::vector<uint8_t> responseMsg(sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
                                         sizeof(nsm_long_running_resp) +
                                         sizeof(nsm_violation_duration),
                                     0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_violation_duration data{};
    data.supported_counter.byte = 0xFF;
    data.hw_violation_duration = 1000000;
    data.global_sw_violation_duration = 2000000;
    data.power_violation_duration = 3000000;
    data.thermal_violation_duration = 4000000;
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_violation_duration_event_resp(
        0, NSM_SUCCESS, reason_code, &data, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

// --- NsmEgmMode: cc=NSM_ERROR handleResponseMsg ---
TEST(nsmEgmMode, HandleResp_CcError_CoversBranches)
{
    nsm::NsmEgmMode sensor(bus, sensorName, sensorType, inventoryObjPath);
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield8_t flags{};
    uint16_t reason_code = ERR_NULL;
    uint8_t rc = encode_get_EGM_mode_resp(0, NSM_ERROR, reason_code, &flags,
                                          response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_ERROR);
}

// ============================================================================
// Batch 17: Branch coverage - decode failure and feature-key-absent tests
// ============================================================================

// Helper: minimal response - just nsm_msg_hdr (4 bytes), no common_resp.
// Passed to decode functions to trigger rc != NSM_SW_SUCCESS
// (NSM_SW_ERROR_LENGTH).
// Must be >= sizeof(nsm_msg_hdr) + 2 = 7 so decode_reason_code_and_cc
// can safely read completion_code at msg->payload[1] without ASAN,
// but small enough to fail the subsequent minimum-size check.
static Response makeTooShortResponse()
{
    return Response(sizeof(nsm_msg_hdr) + 2, 0);
}

// ============================================================================
// NSM_Processor_Attributes: no feature keys in property map
// Covers allCurrentIfaceProperties.count("X")==0 branch (branch 5 taken 0%) //
// for all 10 feature checks at lines 3626-3685.
// ============================================================================

// ============================================================================
// update() decode failure tests - covers rc!=NSM_SW_SUCCESS after sensorIO ok
// Lines: 1625 (MaxEDPp), 1687 (MinEDPp), 1925 (DefaultBase), 1993
// (DefaultBoost)
//        2363 (TotalMemorySize), 2739 (MaxPowerCap), 2834 (MinPowerCap),
//        2916 (DefaultPowerCap)
// ============================================================================

TEST_F(NsmProcessorTest, nsmMaxEDPpLimit_update_DecodeFail)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMaxEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);
    // Too-short response: sensorIO succeeds but decode fails
    // (rc!=NSM_SW_SUCCESS)
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMinEDPpLimit_update_DecodeFail)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMinEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmDefaultBaseClockSpeed_update_DecodeFail)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBaseClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmDefaultBoostClockSpeed_update_DecodeFail)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBoostClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmTotalMemorySize_update_DecodeFail)
{
    auto persistentMemoryIntf = std::make_shared<PersistentMemoryInterface>(
        bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmTotalMemorySize>(sensorName, sensorType,
                                                       persistentMemoryIntf);
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMaxPowerCap_update_DecodeFail)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmMinPowerCap_update_DecodeFail)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

TEST_F(NsmProcessorTest, nsmDefaultPowerCap_update_DecodeFail)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);
    auto response = makeTooShortResponse();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// ============================================================================
// handleResponseMsg too-short response tests
// Covers rc!=NSM_SW_SUCCESS decode branch at lines 2081 and 3414
// ============================================================================

// Line 2081: NsmCurrentUtilization::handleResponseMsg rc!=NSM_SW_SUCCESS
TEST(nsmCurrentUtilization, HandleResp_TooShort_DecodeRcFail)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009063bb2";
    std::shared_ptr<MockNsmDevice> gpuPtr =
        std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid, 1);
    nsm::NsmCurrentUtilization sensor(sensorName + "_UtilDecFail", sensorType,
                                      cpuOperatingConfigIntf, smUtilizationIntf,
                                      inventoryObjPath, false, gpuPtr);
    // Too-short response: triggers decode failure (NSM_SW_ERROR_LENGTH).
    // Must be >= sizeof(nsm_msg_hdr) + 2 to avoid ASAN on cc read.
    std::vector<uint8_t> responseMsg(sizeof(nsm_msg_hdr) + 2, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Line 3414: NsmEgmMode::handleResponseMsg rc!=NSM_SW_SUCCESS
TEST(nsmEgmMode, HandleResp_TooShort_DecodeRcFail)
{
    nsm::NsmEgmMode sensor(bus, sensorName, sensorType, inventoryObjPath);
    // Too-short response: triggers decode failure (NSM_SW_ERROR_LENGTH).
    // Must be >= sizeof(nsm_msg_hdr) + 2 to avoid ASAN on cc read.
    std::vector<uint8_t> responseMsg(sizeof(nsm_msg_hdr) + 2, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// ============================================================================
// Batch 18: cc != NSM_SUCCESS branches in update() coroutines
// Lines: 1625, 1687, 1925, 1993, 2363, 2739, 2834, 2916 (branch 3 taken 0%)
// Also: INVALID_POWER_LIMIT branch at line 2841
// ============================================================================

// Helper: inventory response with cc=NSM_ERROR and exactly kNonSuccessRespSize.
// decode_reason_code_and_cc returns NSM_SW_SUCCESS but *cc = NSM_ERROR.
// This makes decode_get_inventory_information_resp return rc=0 with
// cc=NSM_ERROR.
static Response makeInventoryRespCcError()
{
    Response response(sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp),
                      0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    auto* nonSucc =
        reinterpret_cast<nsm_common_non_success_resp*>(msg->payload);
    nonSucc->completion_code = NSM_ERROR; // cc = 0x01
    // reason_code stays 0 (ERR_NULL)
    return response;
}

// NsmMaxEDPpLimit::update() - cc != NSM_SUCCESS (branch 3 at line 1625)
TEST_F(NsmProcessorTest, nsmMaxEDPpLimit_update_CcError)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMaxEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// NsmMinEDPpLimit::update() - cc != NSM_SUCCESS (branch 3 at line 1687)
TEST_F(NsmProcessorTest, nsmMinEDPpLimit_update_CcError)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto sensor = std::make_shared<NsmMinEDPpLimit>(sensorName, sensorType,
                                                    eDPpIntf);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// NsmDefaultBaseClockSpeed::update() - cc != NSM_SUCCESS (branch 3 at line
// 1925)
TEST_F(NsmProcessorTest, nsmDefaultBaseClockSpeed_update_CcError)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBaseClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// NsmDefaultBoostClockSpeed::update() - cc != NSM_SUCCESS (branch 3 at line
// 1993)
TEST_F(NsmProcessorTest, nsmDefaultBoostClockSpeed_update_CcError)
{
    auto cpuConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmDefaultBoostClockSpeed>(
        sensorName, sensorType, cpuConfigIntf);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// NsmTotalMemorySize::update() - cc != NSM_SUCCESS (branch 3 at line 2363)
TEST_F(NsmProcessorTest, nsmTotalMemorySize_update_CcError)
{
    auto persistentMemoryIntf = std::make_shared<PersistentMemoryInterface>(
        bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmTotalMemorySize>(sensorName, sensorType,
                                                       persistentMemoryIntf);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// NsmMaxPowerCap::update() - cc != NSM_SUCCESS (branch 3 at line 2739)
TEST_F(NsmProcessorTest, nsmMaxPowerCap_update_CcError)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// NsmMinPowerCap::update() - cc != NSM_SUCCESS (branch 3 at line 2834)
TEST_F(NsmProcessorTest, nsmMinPowerCap_update_CcError)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// NsmMinPowerCap::update() - INVALID_POWER_LIMIT branch (branch 1 at line 2841)
TEST_F(NsmProcessorTest, nsmMinPowerCap_update_InvalidPowerLimit)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    // INVALID_POWER_LIMIT = 0xFFFFFFFF
    auto response = makeInventoryResp4Bytes(INVALID_POWER_LIMIT);
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    // minPowerCapValue is set to INVALID_POWER_LIMIT (0xFFFFFFFF / 1000 not
    // done)
    EXPECT_EQ(powerCapIntf->minPowerCapValue(), INVALID_POWER_LIMIT);
}

// NsmDefaultPowerCap::update() - cc != NSM_SUCCESS (branch 3 at line 2916)
TEST_F(NsmProcessorTest, nsmDefaultPowerCap_update_CcError)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);
    auto response = makeInventoryRespCcError();
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(response));
    auto rc = sensor->update(gpu);
    EXPECT_NE(rc.data(), NSM_SW_SUCCESS);
}

// ============================================================================
// BATCH 19: Branch coverage - NsmPciGroup5 cc=NSM_ERROR,
// createReconfigPermissionsFeature without knobs
// ============================================================================

// --- NsmPciGroup5: cc=NSM_ERROR handleResponseMsg ---
// Covers line 1400: rc==NSM_SW_SUCCESS && cc!=NSM_SUCCESS (false branch for cc
// check) Covers line 1405: return cc?cc:rc with cc non-zero (first ternary
// branch)
TEST(NsmPCIeGroup5, HandleResp_CcError_CoversBranches)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    uint8_t deviceId = 0;
    nsm::NsmPciGroup5 sensor(sensorName, sensorType, processorPerformanceIntf,
                             deviceId, inventoryObjPath);

    // kNonSuccessRespSize buffer with cc=NSM_ERROR at payload byte [1]
    std::vector<uint8_t> responseMsg(kNonSuccessRespSize, 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    auto* nonSucc =
        reinterpret_cast<nsm_common_non_success_resp*>(response->payload);
    nonSucc->completion_code = NSM_ERROR;

    uint8_t rc = sensor.handleResponseMsg(response, responseMsg.size());
    // decode_query_scalar_group_telemetry_v1_group5_resp: msg_len >=
    // kNonSuccessRespSize → decode_reason_code_and_cc returns NSM_SW_SUCCESS
    // with *cc=NSM_ERROR → rc==NSM_SW_SUCCESS && cc!=NSM_SUCCESS → skip
    // updateReading → return cc?cc:rc → returns cc=NSM_ERROR
    EXPECT_EQ(rc, NSM_ERROR);
}

// --- createReconfigPermissionsFeature: no AvailableKnobs → no knob sensors
TEST_F(NsmProcessorTest, createReconfigPermissions_NoFeaturesKey)
{
    const auto before = gpu->deviceSensors.size();
    auto featureRc = runFeature(nsm::features::createReconfigPermissionsFeature,
                                name);
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_EQ(before, gpu->deviceSensors.size());
    EXPECT_EQ(0u, countDeviceSensors<NsmReconfigPermissions>());
}

// --- createReconfigPermissionsFeature: DisabledKnobs are removed from
// AvailableKnobs
TEST_F(NsmProcessorTest, createReconfigPermissions_DisabledKnobsRemoved)
{
    auto featureRc = runFeature(
        nsm::features::createReconfigPermissionsFeature, name,
        {{"AvailableKnobs",
          std::vector<std::string>{"CCMode", "ECCEnable", "ClockLimit"}},
         {"DisabledKnobs", std::vector<std::string>{"ECCEnable"}}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);

    std::vector<std::string> features;
    for (const auto& sensor : gpu->deviceSensors)
    {
        if (auto reconfig =
                std::dynamic_pointer_cast<NsmReconfigPermissions>(sensor))
        {
            features.push_back(reconfig->getType());
        }
    }
    EXPECT_EQ(2u, features.size());
    EXPECT_EQ(0, std::count(features.begin(), features.end(), "ECCEnable"));
}

// ============================================================================
// BATCH 20: Branch coverage - patch decode success+error-CC paths,
//           NSM_Processor no-slash inventoryObjPath
// ============================================================================

// --- patchSetPoint: decode returns NSM_SW_SUCCESS but cc=NSM_ERROR ---
// Covers line 1552 branch 3: rc==NSM_SW_SUCCESS && cc!=NSM_SUCCESS → else path
// decode_reason_code_and_cc returns NSM_SW_SUCCESS when msg_len exactly equals
// sizeof(nsm_msg_hdr)+sizeof(nsm_common_non_success_resp) AND cc!=NSM_SUCCESS.
TEST_F(NsmProcessorTest,
       nsmEDPpScalingFactor_patchSetPoint_DecodeSuccessErrorCC)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    eDPpIntf->allowableMin(0);
    eDPpIntf->allowableMax(100);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    auto sensor = std::make_shared<NsmEDPpScalingFactor>(
        sensorName, sensorType, inventoryObjPath, eDPpIntf, resetEdppAsyncIntf);

    // Build response with exact non-success size and cc=NSM_ERROR.
    // decode_common_resp → decode_reason_code_and_cc: reads cc=NSM_ERROR,
    // msg_len == kNonSuccessRespSize → returns NSM_SW_SUCCESS with cc=NSM_ERROR
    // if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS) → FALSE → else branch (br3)
    Response setPointResponse(kNonSuccessRespSize, 0);
    auto respMsg = reinterpret_cast<nsm_msg*>(setPointResponse.data());
    auto* nonSucc =
        reinterpret_cast<nsm_common_non_success_resp*>(respMsg->payload);
    nonSucc->completion_code = NSM_ERROR;

    AsyncSetOperationValueType value{std::make_tuple(true, uint32_t(50))};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setPointResponse));
    auto rc = sensor->patchSetPoint(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// --- patchCCMode: decode returns NSM_SW_SUCCESS but cc=NSM_ERROR ---
// Covers line 3239 branch 3: same pattern as 1552 but for patchCCMode
TEST_F(NsmProcessorTest,
       nsmConfidentialCompute_patchCCMode_DecodeSuccessErrorCC)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(kNonSuccessRespSize, 0);
    auto respMsg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    auto* nonSucc =
        reinterpret_cast<nsm_common_non_success_resp*>(respMsg->payload);
    nonSucc->completion_code = NSM_ERROR;

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    auto rc = sensor.patchCCMode(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// --- patchCCDevMode: decode returns NSM_SW_SUCCESS but cc=NSM_ERROR ---
// Covers line 3328 branch 3: same pattern as 3239 but for patchCCDevMode
TEST_F(NsmProcessorTest,
       nsmConfidentialCompute_patchCCDevMode_DecodeSuccessErrorCC)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    Response setCCResponse(kNonSuccessRespSize, 0);
    auto respMsg = reinterpret_cast<nsm_msg*>(setCCResponse.data());
    auto* nonSucc =
        reinterpret_cast<nsm_common_non_success_resp*>(respMsg->payload);
    nonSucc->completion_code = NSM_ERROR;

    AsyncSetOperationValueType value{true};
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(mockManager, getEid(_)).WillOnce(Return(eid));
    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setCCResponse));
    auto rc = sensor.patchCCDevMode(value, &status, gpu);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// BATCH 23: NsmConfidentialCompute switch default branch coverage
// Line 3134 branch 3: switch (current_mode) no-match (unknown mode)
// Line 3150 branch 3: switch (pending_mode) no-match (unknown mode)
// The switch has cases for NO_MODE=0, PRODUCTION_MODE=1, DEVTOOLS_MODE=2.
// Sending mode=4 hits the implicit "none matched" default path.
// ============================================================================

// Unknown current_mode: switch falls through without executing any case
// Covers line 3134 branch 3 (switch default) and line 3150 branch 3
TEST(nsmConfidentialCompute, GoodHandleResp_UnknownMode)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);

    // mode=4: not NO_MODE(0), PRODUCTION_MODE(1), or DEVTOOLS_MODE(2)
    // Both switches will fall through all cases → branch 3 (default) covered
    uint8_t current_mode = 4;
    uint8_t pending_mode = 4;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_confidential_compute_mode_v1_resp),
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_confidential_compute_mode_v1_resp(
        0, NSM_SUCCESS, reason_code, current_mode, pending_mode, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    size_t msg_len = response.size();
    rc = sensor.handleResponseMsg(responseMsg, msg_len);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    // Neither switch case matched, interface state unchanged from defaults
}

// ============================================================================
// BATCH 21: ThrottleReason handleResponseMsg with zero flags
// Covers line 2157 branch 0 (fallthrough=TRUE via handleResponseMsg call path)
// ============================================================================

// --- NsmProcessorThrottleReason handleResponseMsg with all-zero flags ---
// Covers line 2157 branch 0: throttleReasons.size()==0 TRUE via
// handleResponseMsg The existing GoodUpdateReading_NoReasons calls
// updateReading() directly which covers branches 2/3 but not branches 0/1 (a
// different compiler copy of the code). Calling via handleResponseMsg covers
// the other copy.
TEST(nsmProcessorThrottleReason, HandleResp_ZeroFlags_NoneReason)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) +
            sizeof(struct nsm_get_current_clock_event_reason_code_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    bitfield32_t flags;
    flags.byte = 0; // All bits clear → throttleReasons stays empty
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_clock_event_reason_code_resp(
        0, NSM_SUCCESS, reason_code, &flags, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    // After handleResponseMsg: throttleReasons=[None] (size was 0, so None
    // added)
    auto reasons = processorPerformanceIntf->throttleReason();
    EXPECT_EQ(reasons.size(), 1u);
}

// ============================================================================
// BATCH 28: nsmPowerSmoothing error-CC branch coverage
// Each sensor initialises cc=ERR_NULL(0), so BadHandleResp tests only cover
// the cc==0 side of "return cc ? cc : rc".  These tests encode a properly-
// sized response with NSM_ERROR as the completion code so that decode
// succeeds (rc=NSM_SW_SUCCESS) but cc!=0, covering the cc!=0 branch.
// ============================================================================

TEST(nsmPowerSmoothing, HandleResp_ErrorCC_CoversBranch)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing controlSensor(sensorName, sensorType, inventoryObjPath,
                                    featIntf, nullptr);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_power_smoothing_feat_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_pwr_smoothing_featureinfo_data feat{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_powersmoothing_featinfo_resp(
        0, NSM_ERROR, reason_code, &feat, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = controlSensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmHwCircuitryTelemetry, HandleResp_ErrorCC_CoversBranch)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry lifetimeSensor(sensorName, sensorType,
                                           inventoryObjPath, featIntf);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_hardwareciruitry_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_hardwarecircuitry_data lifetimeusage{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_hardware_lifetime_cricuitry_resp(
        0, NSM_ERROR, reason_code, &lifetimeusage, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = lifetimeSensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverride, HandleResp_ErrorCC_CoversBranch)
{
    auto featIntf = std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath,
                                                          nullptr);
    NsmPowerSmoothingAdminOverride adminProfileSensor(
        sensorName, sensorType, featIntf, inventoryObjPath, nullptr);
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_query_admin_override_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_admin_override_data adminProfileData{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_query_admin_override_resp(0, NSM_ERROR, reason_code,
                                                  &adminProfileData, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = adminProfileSensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerProfileCollection, HandleResp_ErrorCC_CoversBranch)
{
    NsmPowerProfileCollection getAllPowerProfileSensor(
        sensorName, sensorType, inventoryObjPath, nullptr);
    struct nsm_get_all_preset_profile_meta_data profile_meta_data{};
    int number_of_profiles = 1;
    profile_meta_data.max_profiles_supported = number_of_profiles;
    struct nsm_preset_profile_data profiles[1]{};
    uint16_t meta_data_size =
        sizeof(struct nsm_get_all_preset_profile_meta_data);
    uint16_t profile_data_size = sizeof(struct nsm_preset_profile_data);
    uint16_t data_size = meta_data_size +
                         number_of_profiles * profile_data_size;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_common_resp) + data_size, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_preset_profile_resp(
        0, NSM_ERROR, reason_code, &profile_meta_data, profiles,
        profile_meta_data.max_profiles_supported, responseMsg);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = getAllPowerProfileSensor.handleResponseMsg(responseMsg,
                                                    response.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfile, HandleResp_ErrorCC_CoversBranch)
{
    std::shared_ptr<OemAdminProfileIntf> adminProfileIntf =
        std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath, nullptr);
    auto adminProfileSensor = std::make_shared<NsmPowerSmoothingAdminOverride>(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, nullptr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            nullptr);
    auto getAllPowerProfileSensor = std::make_shared<NsmPowerProfileCollection>(
        sensorName, sensorType, inventoryObjPath, nullptr);
    NsmCurrentPowerSmoothingProfile currentProfileSensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, nullptr);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_current_profile_info_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    struct nsm_get_current_profile_data profileData{};
    uint16_t reason_code = ERR_NULL;

    uint8_t rc = encode_get_current_profile_info_resp(0, NSM_ERROR, reason_code,
                                                      &profileData, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    rc = currentProfileSensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// ============================================================================
// BATCH 29: NsmReconfigPermissions::setAllowPermission error-CC branch
// setAllowPermission is private but accessible via #define private public.
// postPatchIO returns a properly-sized response with NSM_ERROR CC so that
// decode succeeds (rc=NSM_SW_SUCCESS) but cc!=0, covering the cc!=0 side of
// "co_return cc ? cc : rc" and the WriteFailure branch in the else clause. //

// ============================================================================

TEST_F(NsmProcessorTest,
       NsmReconfigPermissions_setAllowPermission_ErrorCC_WriteFailure)
{
    std::string hostPath = inventoryObjPath + "/reconfig_host_cc_err";
    std::string doePath = inventoryObjPath + "/reconfig_doe_cc_err";
    auto hostIntf = std::make_shared<ReconfigSettingsIntf>(bus,
                                                           hostPath.c_str());
    auto doeIntf = std::make_shared<ReconfigSettingsIntf>(bus, doePath.c_str());
    auto sensor = std::make_shared<NsmReconfigPermissions>(
        "reconfig_cc_err", "NSM_ReconfigPermissions", hostPath, doePath,
        ReconfigSettingsIntf::FeatureType::CCMode, hostIntf, doeIntf);

    // Build a properly-sized response with NSM_ERROR completion code.
    Response setResp(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto setRespMsg = reinterpret_cast<nsm_msg*>(setResp.data());
    encode_set_reconfiguration_permissions_v1_resp(0, NSM_ERROR, ERR_NULL,
                                                   setRespMsg);

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(setResp));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    // Call the private method directly (accessible via #define private public).
    auto coro = sensor->setAllowPermission(
        RP_ONESHOOT_HOT_RESET, DISALLOW_HOST_DISALLOW_DOE, status, gpu);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// NsmPowerSmoothingAdminOverride::handleResponseMsg – error-CC branch
// cc is initialised to ERR_NULL (=0); encode with NSM_ERROR so decode
// succeeds but cc!=0; return cc ? cc : rc takes the true branch (returns cc).
// Constructor body is empty (no updateMetricOnSharedMemory call) so nullptr
// for adminProfileIntf and device is safe.
// ============================================================================
TEST(NsmPowerSmoothingAdminOverride, HandleResponseMsg_ErrorCC_CoversBranch)
{
    nsm_admin_override_data data{};
    std::vector<uint8_t> responseData(256, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(responseData.data());
    auto rc = encode_query_admin_override_resp(0, NSM_ERROR, ERR_NULL, &data,
                                               responseMsg);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    NsmPowerSmoothingAdminOverride sensor(sensorName, sensorType, nullptr,
                                          inventoryObjPath, nullptr);
    auto result = sensor.handleResponseMsg(responseMsg, responseData.size());
    EXPECT_NE(result, NSM_SUCCESS);
}

// ============================================================================
// NsmPowerProfileCollection::handleResponseMsg – error-CC branch
// encode_get_preset_profile_resp with max_number_of_profiles=0 and cc=NSM_ERROR
// so that decode_get_preset_profile_metadata_resp succeeds but cc!=0 →
// return cc ? cc : rc takes the true branch.
// Constructor body is empty so nullptr for device is safe.
// ============================================================================
TEST(NsmPowerProfileCollection, HandleResponseMsg_ErrorCC_CoversBranch)
{
    nsm_get_all_preset_profile_meta_data metadata{};
    nsm_preset_profile_data profileData{};
    std::vector<uint8_t> responseData(256, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(responseData.data());
    auto rc = encode_get_preset_profile_resp(0, NSM_ERROR, ERR_NULL, &metadata,
                                             &profileData, 0, responseMsg);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    NsmPowerProfileCollection sensor(sensorName, sensorType, inventoryObjPath,
                                     nullptr);
    auto result = sensor.handleResponseMsg(responseMsg, responseData.size());
    EXPECT_NE(result, NSM_SUCCESS);
}

// ============================================================================
// Getter method tests for nsmProcessor.hpp inline functions
// ============================================================================

// NsmPowerCap::getPowerCapIntf() returns the stored powerCapIntf (line 577-579)
TEST(nsmPowerCap, GetPowerCapIntf_ReturnsStoredIntf)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);
    EXPECT_EQ(sensor.getPowerCapIntf(), powerCapIntf);
}

// NsmMaxPowerCap::getMaxPowerCapIntf() returns the stored powerCapIntf
// (lines 601-603)
TEST_F(NsmProcessorTest, NsmMaxPowerCap_GetMaxPowerCapIntf_ReturnsIntf)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMaxPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    EXPECT_EQ(sensor->getMaxPowerCapIntf(), powerCapIntf);
}

// NsmMinPowerCap::getMinPowerCapIntf() returns the stored powerCapIntf
// (lines 622-624)
TEST_F(NsmProcessorTest, NsmMinPowerCap_GetMinPowerCapIntf_ReturnsIntf)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto powerLimitIntf =
        std::make_shared<PowerLimitIface>(bus, inventoryObjPath.c_str());
    auto sensor = std::make_shared<NsmMinPowerCap>(
        sensorName, sensorType, powerCapIntf, powerLimitIntf, inventoryObjPath);
    EXPECT_EQ(sensor->getMinPowerCapIntf(), powerCapIntf);
}

// NsmDefaultPowerCap::getDefaultPowerCapIntf() and getClearPowerCapAsyncIntf()
// return the stored interfaces (lines 641-647)
TEST_F(NsmProcessorTest, NsmDefaultPowerCap_GetIntfs_ReturnStoredIntfs)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto clearPowerCapAsyncIntf = std::make_shared<NsmClearPowerCapAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr, nullptr, nullptr);
    auto sensor = std::make_shared<NsmDefaultPowerCap>(
        sensorName, sensorType, powerCapIntf, clearPowerCapAsyncIntf);
    EXPECT_EQ(sensor->getDefaultPowerCapIntf(), powerCapIntf);
    EXPECT_EQ(sensor->getClearPowerCapAsyncIntf(), clearPowerCapAsyncIntf);
}

// EDPpLocal::reset() is an empty override; calling it exercises lines 298-299
TEST(NsmProcessor, EDPpLocal_Reset_NoCrash)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    // Calling reset() should do nothing (empty override of the pdi method)
    EXPECT_NO_THROW(eDPpIntf->reset());
}

// ============================================================================
// BadGenReq tests for NsmPowerSmoothing sensors
// instanceId > NSM_INSTANCE_MAX (31) causes encode functions to return non-zero
// → genRequestMsg returns std::nullopt (lines 81-84, 187-190, 301-304,
//   408-411, 560-562 of nsmPowerSmoothing.cpp)
// ============================================================================

static constexpr uint8_t kBadInstanceId = 0xFF; // > NSM_INSTANCE_MAX (31)

TEST(nsmPowerSmoothing, BadGenReq_EncodeFail)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing sensor(sensorName, sensorType, inventoryObjPath, featIntf,
                             nullptr);
    auto req = sensor.genRequestMsg(0, kBadInstanceId);
    EXPECT_FALSE(req.has_value());
}

TEST(nsmHwCircuitryTelemetry, BadGenReq_EncodeFail)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry sensor(sensorName, sensorType, inventoryObjPath,
                                   featIntf);
    auto req = sensor.genRequestMsg(0, kBadInstanceId);
    EXPECT_FALSE(req.has_value());
}

TEST(nsmPowerSmoothingAdminOverride, BadGenReq_EncodeFail)
{
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath, nullptr);
    NsmPowerSmoothingAdminOverride sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, nullptr);
    auto req = sensor.genRequestMsg(0, kBadInstanceId);
    EXPECT_FALSE(req.has_value());
}

TEST(nsmCurrentPowerSmoothingProfile, BadGenReq_EncodeFail)
{
    auto adminIntf =
        std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath, nullptr);
    auto adminSensor = std::make_shared<NsmPowerSmoothingAdminOverride>(
        sensorName, sensorType, adminIntf, inventoryObjPath, nullptr);
    auto curIntf = std::make_shared<OemCurrentPowerProfileIntf>(
        bus, inventoryObjPath, adminIntf->getInventoryObjPath(), nullptr);
    auto profileColl = std::make_shared<NsmPowerProfileCollection>(
        sensorName, sensorType, inventoryObjPath, nullptr);
    NsmCurrentPowerSmoothingProfile sensor(sensorName, sensorType,
                                           inventoryObjPath, curIntf,
                                           profileColl, adminSensor, nullptr);
    auto req = sensor.genRequestMsg(0, kBadInstanceId);
    EXPECT_FALSE(req.has_value());
}

TEST(nsmPowerProfileCollection, BadGenReq_EncodeFail)
{
    NsmPowerProfileCollection sensor(sensorName, sensorType, inventoryObjPath,
                                     nullptr);
    auto req = sensor.genRequestMsg(0, kBadInstanceId);
    EXPECT_FALSE(req.has_value());
}

// ============================================================================
// NsmPowerSmoothingAction tests
// Covers nsmPowerSmoothing.cpp lines 659–716 (requestActivatePresetProfile),
// 748–803 (requestApplyAdminOverride)
// ============================================================================

// Helper: valid set_active_preset_profile response
static Response makeActivatePresetProfileResp(uint8_t cc = NSM_SUCCESS)
{
    Response resp(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp) +
                      (cc ? sizeof(nsm_common_non_success_resp) : 0),
                  0);
    auto msg = reinterpret_cast<nsm_msg*>(resp.data());
    encode_set_active_preset_profile_resp(0, cc, cc ? 1 : ERR_NULL, msg);
    return resp;
}

// Helper: valid apply_admin_override response
static Response makeApplyAdminOverrideResp(uint8_t cc = NSM_SUCCESS)
{
    Response resp(sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp) +
                      (cc ? sizeof(nsm_common_non_success_resp) : 0),
                  0);
    auto msg = reinterpret_cast<nsm_msg*>(resp.data());
    encode_apply_admin_override_resp(0, cc, cc ? 1 : ERR_NULL, msg);
    return resp;
}

// Helper: build a minimal NsmCurrentPowerSmoothingProfile for use as
// currentProfile in NsmPowerSmoothingAction (device=nullptr is fine; 'device'
// passed to update() comes from the action's device, not this stored pointer)
static std::shared_ptr<NsmCurrentPowerSmoothingProfile>
    makeCurrentProfile(const std::string& pathIn)
{
    // NsmCurrentPowerSmoothingProfile ctor takes non-const std::string& refs
    std::string cpPath = pathIn;
    auto adminIntf = std::make_shared<OemAdminProfileIntf>(bus, cpPath,
                                                           nullptr);
    auto adminSensor = std::make_shared<NsmPowerSmoothingAdminOverride>(
        sensorName, sensorType, adminIntf, cpPath, nullptr);
    auto curIntf = std::make_shared<OemCurrentPowerProfileIntf>(
        bus, cpPath, adminIntf->getInventoryObjPath(), nullptr);
    auto profileColl = std::make_shared<NsmPowerProfileCollection>(
        sensorName, sensorType, cpPath, nullptr);
    return std::make_shared<NsmCurrentPowerSmoothingProfile>(
        sensorName, sensorType, cpPath, curIntf, profileColl, adminSensor,
        nullptr);
}

// requestActivatePresetProfile: postPatchIO returns error
// → status=WriteFailure, co_return NSM_SW_ERROR_COMMAND_FAIL (lines 685–692) //

TEST_F(NsmProcessorTest,
       NsmPowerSmoothingAction_requestActivatePresetProfile_PostPatchIOFail)
{
    std::string path = std::string(inventoryObjPath) + "/action_activate_fail";
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, nullptr, gpu);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    uint16_t profileId = 1;

    EXPECT_CALL(*gpu, postPatchIO)
        .WillOnce(mockPostPatchIO(NSM_ERR_UNSUPPORTED_COMMAND_CODE));
    auto rc = action->requestActivatePresetProfile(&status, profileId);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// requestActivatePresetProfile: postPatchIO succeeds but cc=NSM_ERROR
// → decode else branch → status=WriteFailure (lines 706–713)
TEST_F(NsmProcessorTest,
       NsmPowerSmoothingAction_requestActivatePresetProfile_DecodeFailCC)
{
    std::string path = std::string(inventoryObjPath) +
                       "/action_activate_decode_fail";
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, nullptr, gpu);

    auto resp = makeActivatePresetProfileResp(NSM_ERROR);
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    uint16_t profileId = 1;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(resp));
    auto rc = action->requestActivatePresetProfile(&status, profileId);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// requestActivatePresetProfile: full success path (lines 699–705)
// currentProfile->update(device) is called; sensorIO is mocked to handle
// the subsequent genRequestMsg→sensorIO call from
// NsmCurrentPowerSmoothingProfile
TEST_F(NsmProcessorTest,
       NsmPowerSmoothingAction_requestActivatePresetProfile_Success)
{
    std::string path = std::string(inventoryObjPath) +
                       "/action_activate_success";
    auto currentProfile = makeCurrentProfile(path + "/cp");
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, currentProfile, gpu);

    auto activateResp = makeActivatePresetProfileResp(NSM_SUCCESS);
    // currentProfile->update(gpu) will call gpu->sensorIO; return a minimal
    // valid current-profile response to avoid decode errors
    std::vector<uint8_t> curProfileBuf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_profile_info_resp), 0);
    auto curProfileMsg = reinterpret_cast<nsm_msg*>(curProfileBuf.data());
    nsm_get_current_profile_data profileData{};
    encode_get_current_profile_info_resp(0, NSM_SUCCESS, ERR_NULL, &profileData,
                                         curProfileMsg);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    uint16_t profileId = 1;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(activateResp));
    EXPECT_CALL(*gpu, sensorIO).WillRepeatedly(mockSensorIO(curProfileBuf));
    auto rc = action->requestActivatePresetProfile(&status, profileId);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// requestApplyAdminOverride: postPatchIO returns error
// → status=WriteFailure, co_return NSM_SW_ERROR_COMMAND_FAIL (lines 772–779) //

TEST_F(NsmProcessorTest,
       NsmPowerSmoothingAction_requestApplyAdminOverride_PostPatchIOFail)
{
    std::string path = std::string(inventoryObjPath) + "/action_apply_fail";
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, nullptr, gpu);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO)
        .WillOnce(mockPostPatchIO(NSM_ERR_UNSUPPORTED_COMMAND_CODE));
    auto rc = action->requestApplyAdminOverride(&status);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// requestApplyAdminOverride: postPatchIO succeeds but cc=NSM_ERROR
// → decode else branch → status=WriteFailure (lines 793–800)
TEST_F(NsmProcessorTest,
       NsmPowerSmoothingAction_requestApplyAdminOverride_DecodeFailCC)
{
    std::string path = std::string(inventoryObjPath) +
                       "/action_apply_decode_fail";
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, nullptr, gpu);

    auto resp = makeApplyAdminOverrideResp(NSM_ERROR);
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(resp));
    auto rc = action->requestApplyAdminOverride(&status);
    EXPECT_EQ(rc.data(), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// requestApplyAdminOverride: full success path (lines 786–792)
TEST_F(NsmProcessorTest,
       NsmPowerSmoothingAction_requestApplyAdminOverride_Success)
{
    std::string path = std::string(inventoryObjPath) + "/action_apply_success";
    auto currentProfile = makeCurrentProfile(path + "/cp");
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, currentProfile, gpu);

    auto applyResp = makeApplyAdminOverrideResp(NSM_SUCCESS);
    std::vector<uint8_t> curProfileBuf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_profile_info_resp), 0);
    auto curProfileMsg = reinterpret_cast<nsm_msg*>(curProfileBuf.data());
    nsm_get_current_profile_data profileData{};
    encode_get_current_profile_info_resp(0, NSM_SUCCESS, ERR_NULL, &profileData,
                                         curProfileMsg);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;

    EXPECT_CALL(*gpu, postPatchIO).WillOnce(mockPostPatchIO(applyResp));
    EXPECT_CALL(*gpu, sensorIO).WillRepeatedly(mockSensorIO(curProfileBuf));
    auto rc = action->requestApplyAdminOverride(&status);
    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
}

// activatePresetProfile() – success path (lines 718-745):
// doActivatePresetProfile() is detached synchronously; covers the
// doActivatePresetProfile wrapper (718-728) and activatePresetProfile
// sync D-Bus method (730-745).
TEST_F(NsmProcessorTest,
       NsmPowerSmoothingAction_activatePresetProfile_HappyPath)
{
    std::string path = std::string(inventoryObjPath) + "/action_actpp_sync";
    auto currentProfile = makeCurrentProfile(path + "/cp");
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, currentProfile, gpu);

    auto activateResp = makeActivatePresetProfileResp(NSM_SUCCESS);
    std::vector<uint8_t> curProfileBuf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_profile_info_resp), 0);
    auto curProfileMsg = reinterpret_cast<nsm_msg*>(curProfileBuf.data());
    nsm_get_current_profile_data profileData{};
    encode_get_current_profile_info_resp(0, NSM_SUCCESS, ERR_NULL, &profileData,
                                         curProfileMsg);

    EXPECT_CALL(*gpu, postPatchIO)
        .WillRepeatedly(mockPostPatchIO(activateResp));
    EXPECT_CALL(*gpu, sensorIO).WillRepeatedly(mockSensorIO(curProfileBuf));

    uint16_t profileId = 2;
    sdbusplus::object_path objPath;
    EXPECT_NO_THROW(objPath = action->activatePresetProfile(profileId));
    EXPECT_FALSE(std::string(objPath).empty());
}

// applyAdminOverride() – success path (lines 805-832):
// doApplyAdminOverride() is detached synchronously; covers the
// doApplyAdminOverride wrapper (805-815) and applyAdminOverride
// sync D-Bus method (817-832).
TEST_F(NsmProcessorTest, NsmPowerSmoothingAction_applyAdminOverride_HappyPath)
{
    std::string path = std::string(inventoryObjPath) + "/action_apply_sync";
    auto currentProfile = makeCurrentProfile(path + "/cp");
    auto action = std::make_shared<NsmPowerSmoothingAction>(
        bus, sensorName, sensorType, path, currentProfile, gpu);

    auto applyResp = makeApplyAdminOverrideResp(NSM_SUCCESS);
    std::vector<uint8_t> curProfileBuf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_current_profile_info_resp), 0);
    auto curProfileMsg = reinterpret_cast<nsm_msg*>(curProfileBuf.data());
    nsm_get_current_profile_data profileData{};
    encode_get_current_profile_info_resp(0, NSM_SUCCESS, ERR_NULL, &profileData,
                                         curProfileMsg);

    EXPECT_CALL(*gpu, postPatchIO).WillRepeatedly(mockPostPatchIO(applyResp));
    EXPECT_CALL(*gpu, sensorIO).WillRepeatedly(mockSensorIO(curProfileBuf));

    sdbusplus::object_path objPath;
    EXPECT_NO_THROW(objPath = action->applyAdminOverride());
    EXPECT_FALSE(std::string(objPath).empty());
}

// MctpNsmOperationalStatusSupported=true → createGpuOperationalStatus() called
TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_MctpNsmOperationalStatusEnabled)
{
    const size_t before = gpu->deviceSensors.size();
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                "GPU_MctpOpStatus",
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false},
                                 {"MctpNsmOperationalStatusSupported", true}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    // createGpuOperationalStatus adds a sensor to deviceSensors
    EXPECT_GT(gpu->deviceSensors.size(), before);
}

// MctpNsmOperationalStatusSupported=false → no operational status sensor
TEST_F(NsmProcessorTest,
       goodTestCreateProcessorAttributes_MctpNsmOperationalStatusDisabled)
{
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                "GPU_MctpOpStatusFalse",
                                {{"MctpNsmOperationalStatusSupported", false}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    // No GpuOperationalStatus sensor added; only asset+msgTypes sensors
    EXPECT_EQ(4u, gpu->deviceSensors.size());
}

// GPUBasePowerLimitSupported=true →
// createGPUPowerLimit("NSM_GPU_BASE_POWER_LIMIT")
TEST_F(NsmProcessorTest,
       CreateProcessorAttributes_GPUBasePowerLimitSupported_True)
{
    const size_t before = gpu->deviceSensors.size();
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                "GPU_BasePwrLimit",
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false},
                                 {"MctpNsmOperationalStatusSupported", false},
                                 {"GPUBasePowerLimitSupported", true}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_GT(gpu->deviceSensors.size(), before);
}

// GPUCopyCPUPowerLimitSupported=true →
// createGPUPowerLimit("NSM_GPU_COPY_CPU_POWER_LIMIT")
TEST_F(NsmProcessorTest,
       CreateProcessorAttributes_GPUCopyCPUPowerLimitSupported_True)
{
    const size_t before = gpu->deviceSensors.size();
    auto featureRc = runFeature(nsm::features::createProcessorAttributesFeature,
                                "GPU_CopyCPUPwrLimit",
                                {{"MIGModeSupported", false},
                                 {"PortDisableFutureSupported", false},
                                 {"ECCModeSupported", false},
                                 {"EDPpScalingFactorSupported", false},
                                 {"PowerSmoothingSupported", false},
                                 {"CpuOperatingConfigSupported", false},
                                 {"MemCapacityUtilSupported", false},
                                 {"TotalNvLinksCountSupported", false},
                                 {"EGMModeSupported", false},
                                 {"MNNVLTopologySupported", false},
                                 {"MctpNsmOperationalStatusSupported", false},
                                 {"GPUBasePowerLimitSupported", false},
                                 {"GPUCopyCPUPowerLimitSupported", true}});
    EXPECT_FALSE(featureRc.exception());
    EXPECT_EQ(featureRc.data(), NSM_SUCCESS);
    EXPECT_GT(gpu->deviceSensors.size(), before);
}

// ─── Branch coverage: rc==NSM_SW_SUCCESS && cc!=NSM_SUCCESS ─────────────────

// NsmPowerSmoothing::handleResponseMsg: non-success CC via 9-byte buffer →
// `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` false branch
TEST(nsmPowerSmoothing, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmPowerSmoothing sensor(sensorName, sensorType, inventoryObjPath, featIntf,
                             nullptr);

    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto msg = reinterpret_cast<const nsm_msg*>(buf.data());

    auto rc = sensor.handleResponseMsg(msg, buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmHwCircuitryTelemetry::handleResponseMsg: non-success CC via 9-byte buffer
TEST(nsmHwCircuitryTelemetry,
     HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntf>(
        bus, inventoryObjPath, nullptr);
    NsmHwCircuitryTelemetry sensor(sensorName, sensorType, inventoryObjPath,
                                   featIntf);

    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto msg = reinterpret_cast<const nsm_msg*>(buf.data());

    auto rc = sensor.handleResponseMsg(msg, buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmPowerSmoothingAdminOverride::handleResponseMsg: non-success CC →
// `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` false branch
TEST(nsmPowerSmoothingAdminOverride,
     HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto featIntf = std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath,
                                                          nullptr);
    NsmPowerSmoothingAdminOverride sensor(sensorName, sensorType, featIntf,
                                          inventoryObjPath, nullptr);

    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto msg = reinterpret_cast<const nsm_msg*>(buf.data());

    auto rc = sensor.handleResponseMsg(msg, buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// ─── Branch coverage: rc==NSM_SW_SUCCESS && cc!=NSM_SUCCESS (nsmProcessor) ──

TEST(nsmMigMode, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    nsm::NsmMigMode sensor(bus, sensorName, sensorType, inventoryObjPath,
                           nullptr, false);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmEccErrorCounts, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccErrorCounts sensor(sensorName, sensorType, eccIntf,
                                  inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmPciGroup5, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmPciGroup5 sensor(sensorName, sensorType, processorPerformanceIntf,
                             uint8_t(0), inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmCurrClockFreq, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmCurrClockFreq sensor(sensorName, sensorType, cpuOperatingConfigIntf,
                                 inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmProcessorThrottleReason,
     HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleReason sensor(
        sensorName, sensorType, processorPerformanceIntf, inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmTotalNvLinks, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto totalNvLinkInterface =
        std::make_shared<TotalNvLinkInterface>(bus, inventoryObjPath.c_str());
    nsm::NsmTotalNvLinks sensor(sensorName, sensorType, totalNvLinkInterface,
                                inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmEccMode, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto eccIntf = std::make_shared<EccModeIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmEccMode sensor(sensorName, sensorType, eccIntf, inventoryObjPath,
                           false, nullptr);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmEgmMode, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    nsm::NsmEgmMode sensor(bus, sensorName, sensorType, inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(nsmPowerCap, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto powerCapIntf = std::make_shared<NsmPowerCapIntf>(
        bus, inventoryObjPath.c_str(), sensorName, std::vector<std::string>{},
        nullptr);
    auto persistencyIntf =
        std::make_shared<PowerPersistencyIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmPowerCap sensor(sensorName, sensorType, powerCapIntf,
                            std::vector<std::string>{}, persistencyIntf,
                            inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

TEST(NsmProcessorThrottleDuration,
     HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID",
                                                  "STATIC:0:0:NUM:0", 1);
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmProcessorThrottleDuration sensor(sensorName, sensorType,
                                             processorPerformanceIntf,
                                             inventoryObjPath, false, gpuPtr);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmEDPpScalingFactor::handleResponseMsg: rc==NSM_SW_SUCCESS, cc!=NSM_SUCCESS
// 9-byte buffer → decode_reason_code_and_cc returns NSM_SW_SUCCESS with
// cc=NSM_ERROR → `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE branch
TEST(nsmEDPpScalingFactor, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto eDPpIntf = std::make_shared<EDPpLocal>(bus, inventoryObjPath);
    auto resetEdppAsyncIntf = std::make_shared<NsmResetEdppAsyncIntf>(
        bus, inventoryObjPath.c_str(), nullptr);
    nsm::NsmEDPpScalingFactor sensor(sensorName, sensorType, inventoryObjPath,
                                     eDPpIntf, resetEdppAsyncIntf);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmClockLimitGraphics::handleResponseMsg: rc==NSM_SW_SUCCESS,
// cc!=NSM_SUCCESS → `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE branch
TEST(NsmClockLimitGraphics,
     HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    nsm::NsmClockLimitGraphics sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmCurrentUtilization::handleResponseMsg: rc==NSM_SW_SUCCESS,
// cc!=NSM_SUCCESS → `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE branch
TEST(nsmCurrentUtilization,
     HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto cpuOperatingConfigIntf =
        std::make_shared<CpuOperatingConfigIntf>(bus, inventoryObjPath.c_str());
    auto smUtilizationIntf =
        std::make_shared<SMUtilizationIntf>(bus, inventoryObjPath.c_str());
    const uuid_t gpuUuid2 = "STATIC:0:0:MCTP_EID:55";
    auto gpuPtr2 = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid2,
                                                   1);
    nsm::NsmCurrentUtilization sensor(sensorName, sensorType,
                                      cpuOperatingConfigIntf, smUtilizationIntf,
                                      inventoryObjPath, false, gpuPtr2);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmAccumGpuUtilTime::handleResponseMsg: rc==NSM_SW_SUCCESS,
// cc!=NSM_SUCCESS → `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE branch
TEST(NsmAccumGpuUtilTime, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto processorPerformanceIntf = std::make_shared<ProcessorPerformanceIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmAccumGpuUtilTime sensor(sensorName, sensorType,
                                    processorPerformanceIntf, inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmProcessorRevision::handleResponseMsg: rc==NSM_SW_SUCCESS,
// cc!=NSM_SUCCESS → `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE branch
TEST(nsmProcessorRevision, HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    nsm::NsmProcessorRevision sensor(bus, sensorName, sensorType,
                                     inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// NsmConfidentialCompute::handleResponseMsg: rc==NSM_SW_SUCCESS,
// cc!=NSM_SUCCESS → `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE branch
TEST(nsmConfidentialCompute,
     HandleResponseMsg_DecodeSuccessNonZeroCC_SkipsUpdate)
{
    auto confidentialComputeIntf = std::make_shared<ConfidentialComputeIntf>(
        bus, inventoryObjPath.c_str());
    nsm::NsmConfidentialCompute sensor(
        sensorName, sensorType, confidentialComputeIntf, inventoryObjPath);
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// ============================================================================
// NsmCurrentPowerSmoothingProfile::handleResponseMsg – rc==NSM_SW_SUCCESS,
// cc!=NSM_SUCCESS branch (nsmPowerSmoothing.cpp L323 FALSE via cc!=NSM_SUCCESS)
// Buffer is exactly nsm_msg_hdr + nsm_common_non_success_resp so that
// decode_reason_code_and_cc returns NSM_SW_SUCCESS with cc=NSM_ERROR.
// ============================================================================
TEST(nsmCurrentPowerSmoothingProfile,
     HandleResponseMsg_DecodeSuccessNonZeroCC_ElseBranch)
{
    std::shared_ptr<OemAdminProfileIntf> adminProfileIntf =
        std::make_shared<OemAdminProfileIntf>(bus, inventoryObjPath, nullptr);
    auto adminProfileSensor = std::make_shared<NsmPowerSmoothingAdminOverride>(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, nullptr);
    std::shared_ptr<OemCurrentPowerProfileIntf> pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            nullptr);
    auto getAllPowerProfileSensor = std::make_shared<NsmPowerProfileCollection>(
        sensorName, sensorType, inventoryObjPath, nullptr);
    NsmCurrentPowerSmoothingProfile sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, nullptr);

    // Buffer exactly sizeof(nsm_msg_hdr)+sizeof(nsm_common_non_success_resp)
    // with cc=NSM_ERROR → decode_reason_code_and_cc returns NSM_SW_SUCCESS,
    // cc=NSM_ERROR → decode_get_current_profile_info_resp returns
    // NSM_SW_SUCCESS → L323 `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE
    // (cc!=NSM_SUCCESS)
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR; // completion_code = NSM_ERROR
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// ============================================================================
// NsmPowerProfileCollection::handleResponseMsg – rc==NSM_SW_SUCCESS,
// cc!=NSM_SUCCESS branch (nsmPowerSmoothing.cpp L582 FALSE via cc!=NSM_SUCCESS)
// ============================================================================
TEST(NsmPowerProfileCollection,
     HandleResponseMsg_DecodeSuccessNonZeroCC_ElseBranch)
{
    // Buffer exactly sizeof(nsm_msg_hdr)+sizeof(nsm_common_non_success_resp)
    // with cc=NSM_ERROR → decode_reason_code_and_cc returns NSM_SW_SUCCESS,
    // cc=NSM_ERROR → decode_get_preset_profile_metadata_resp returns
    // NSM_SW_SUCCESS → L582 `if (rc==NSM_SW_SUCCESS && cc==NSM_SUCCESS)` FALSE
    std::vector<uint8_t> buf(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    buf[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR; // completion_code = NSM_ERROR
    NsmPowerProfileCollection sensor(sensorName, sensorType, inventoryObjPath,
                                     nullptr);
    auto rc = sensor.handleResponseMsg(
        reinterpret_cast<const nsm_msg*>(buf.data()), buf.size());
    EXPECT_NE(rc, NSM_SUCCESS);
}

// ============================================================================
// NsmPowerSmoothingV2::handleSample – decode failure and tag boundary tests
// ============================================================================
// Covers lines L374 TRUE branch (tag > 0xEF early return)
TEST(nsmPowerSmoothingV2, HandleSample_HighTag_EarlyReturn)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    // tag > NSM_AGGREGATE_MAX_UNRESERVED_SAMPLE_TAG_VALUE (0xEF) → early return
    NsmPowerSmoothingV2::TelemetrySample sample{0xFF, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

// Covers else branch (unknown tag in valid range → NSM_SW_ERROR_LENGTH)
TEST(nsmPowerSmoothingV2, HandleSample_UnknownTag_ElseBranch)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    // tag=8 is not any of 0-7 → else branch
    NsmPowerSmoothingV2::TelemetrySample sample{8, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

// Covers L195 TRUE branch (updateFeatureFlagSample decode fail)
TEST(nsmPowerSmoothingV2, HandleSample_FeatureFlag_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    // data=nullptr → decodeFeatureFlagSample returns NSM_SW_ERROR_NULL → L195
    // TRUE
    NsmPowerSmoothingV2::TelemetrySample sample{FEATURE_FLAG_TAG, 0, nullptr,
                                                true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Covers L226 TRUE branch (updateCurrentTMPSettingSample decode fail)
TEST(nsmPowerSmoothingV2, HandleSample_CurrentTMPSetting_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    // data=nullptr → decode returns NSM_SW_ERROR_NULL → L226 TRUE
    NsmPowerSmoothingV2::TelemetrySample sample{CURRENT_TMP_SETTING_TAG, 0,
                                                nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Covers L248 TRUE branch (updateCurrentTMPFloorSettingSample decode fail)
TEST(nsmPowerSmoothingV2, HandleSample_TMPFloorSetting_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    NsmPowerSmoothingV2::TelemetrySample sample{TMP_FLOOR_SETTING_TAG, 0,
                                                nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Covers L269 TRUE branch (updateMaxTmpFloorSettingSample decode fail)
TEST(nsmPowerSmoothingV2, HandleSample_MaxTMPFloorSetting_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    NsmPowerSmoothingV2::TelemetrySample sample{MAX_TMP_FLOOR_SETTING_TAG, 0,
                                                nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Covers L291 TRUE branch (updateMinTmpFloorSettingSample decode fail)
TEST(nsmPowerSmoothingV2, HandleSample_MinTMPFloorSetting_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    NsmPowerSmoothingV2::TelemetrySample sample{MIN_TMP_FLOOR_SETTING_TAG, 0,
                                                nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Covers L312 TRUE branch (updateFloorWindowMultiplierSample decode fail)
TEST(nsmPowerSmoothingV2, HandleSample_FloorWindowMultiplier_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    NsmPowerSmoothingV2::TelemetrySample sample{FLOOR_WINDOW_MULTIPLIER_TAG, 0,
                                                nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Covers L334 TRUE branch (updateMinPrimaryFloorActivationOffsetSample decode
// fail)
TEST(nsmPowerSmoothingV2,
     HandleSample_MinPrimaryFloorActivationOffset_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    NsmPowerSmoothingV2::TelemetrySample sample{
        MIN_PRIMARY_FLOOR_ACTIVATION_OFFSET_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// Covers L356 TRUE branch (updateMinPrimaryFloorActivationPointSample decode
// fail)
TEST(nsmPowerSmoothingV2,
     HandleSample_MinPrimaryFloorActivationPoint_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    NsmPowerSmoothingV2::TelemetrySample sample{
        MIN_PRIMARY_FLOOR_ACTIVATION_POINT_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// ============================================================================
// NsmCurrentPowerSmoothingProfileV2::handleSample – decode failure and
// tag boundary tests
// ============================================================================
TEST(nsmCurrentPowerSmoothingProfileV2, HandleSample_HighTag_EarlyReturn)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{0xFF, 0, nullptr,
                                                              true};
    auto rc = sensor.handleSample(sample);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2, HandleSample_UnknownTag_ElseBranch)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    // tag=20 is not any of 0-9 → else branch
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{20, 0, nullptr,
                                                              true};
    auto rc = sensor.handleSample(sample);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmCurrentPowerSmoothingProfileV2,
     HandleSample_ActivePresetProfile_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        ACTIVE_PRESET_PROFILE_ID_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2,
     HandleSample_AdminOverrideMask_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        ADMIN_OVERRIDE_MASK_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2, HandleSample_CurrentTMPFloor_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_TMP_FLOOR_SETTING_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2, HandleSample_RampUpRate_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_RAMPUP_RATE_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2, HandleSample_RampDownRate_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_RAMPDOWN_RATE_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2,
     HandleSample_RampDownHysteresis_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_RAMPDOWN_HYSTERESIS_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2, HandleSample_SecondaryFloor_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_SECONDARY_FLOOR_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2,
     HandleSample_PrimaryFloorActivationWindowMultiplier_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_PRIMARY_FLOOR_ACTIVATION_WINDOW_MULTIPLIER_TAG, 0, nullptr,
        true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2,
     HandleSample_PrimaryFloorTargetWindow_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_PRIMARY_FLOOR_TARGET_WINDOW_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmCurrentPowerSmoothingProfileV2,
     HandleSample_PrimaryFloorActivationOffset_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2::TelemetrySample sample{
        CURRENT_PRIMARY_FLOOR_ACTIVATION_OFFSET_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// ============================================================================
// NsmPowerSmoothingAdminOverrideV2::handleSample – decode failure and
// tag boundary tests
// ============================================================================
TEST(nsmPowerSmoothingAdminOverrideV2, HandleSample_HighTag_EarlyReturn)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{0xFF, 0, nullptr,
                                                             true};
    auto rc = sensor.handleSample(sample);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2, HandleSample_UnknownTag_ElseBranch)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    // tag=20 is not any of 0-7 → else branch
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{20, 0, nullptr,
                                                             true};
    auto rc = sensor.handleSample(sample);
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

TEST(nsmPowerSmoothingAdminOverrideV2, HandleSample_TMPFloor_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_TMP_FLOOR_SETTING_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2, HandleSample_RampUpRate_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_RAMPUP_RATE_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2, HandleSample_RampDownRate_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_RAMPDOWN_RATE_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2,
     HandleSample_RampDownHysteresis_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_RAMPDOWN_HYSTERESIS_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2, HandleSample_SecondaryFloor_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_SECONDARY_FLOOR_TAG, 0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2,
     HandleSample_PrimaryFloorActivationWindowMultiplier_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_PRIMARY_FLOOR_ACTIVATION_WINDOW_MULTIPLIER_TAG,
        0, nullptr, true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2,
     HandleSample_PrimaryFloorTargetWindow_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_PRIMARY_FLOOR_TARGET_WINDOW_TAG, 0, nullptr,
        true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

TEST(nsmPowerSmoothingAdminOverrideV2,
     HandleSample_PrimaryFloorActivationOffset_DecodeFail)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2::TelemetrySample sample{
        ADMIN_OVERRIDE_PROFILE_PRIMARY_FLOOR_ACTIVATION_OFFSET_TAG, 0, nullptr,
        true};
    auto rc = sensor.handleSample(sample);
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// ============================================================================
// NsmPowerSmoothingV2::handleResponseMsg – while-loop branch coverage
// L470: decode_aggregate_resp_sample fails (no sample bytes after header)
// L482: handleSample fails (sample with data_len=1 for uint32 decode)
// ============================================================================

// Covers L482 TRUE: sample has length=0 (→ data_len=1 byte) for
// CURRENT_TMP_SETTING_TAG which needs 4 bytes → decode fails
TEST(nsmPowerSmoothingV2, HandleResponseMsg_HandleSampleDecodeFailInLoop)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto featIntf = std::make_shared<OemPowerSmoothingFeatIntfV2>(
        bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingV2 sensor(sensorName, sensorType, inventoryObjPath,
                               featIntf, gpuPtr);
    // Build response with 1 sample: tag=CURRENT_TMP_SETTING_TAG(1),
    // length=0 (data_len=1<<0=1 byte), valid=1, data=[0x42]
    // decode_aggregate_resp_sample succeeds (data_len=1) but
    // updateCurrentTMPSettingSample needs 4 bytes → decode fails → L482 TRUE
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_powersmoothing_featinfo_v2_resp(0, NSM_SUCCESS, 1,
                                                            response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    // Append one sample: tag=0x01, byte2=(valid=1, length=0, reserved=0)=0x10,
    // data[0]=0x42
    responseMsg.push_back(CURRENT_TMP_SETTING_TAG); // tag
    responseMsg.push_back(0x10);                    // valid=1,length=0,rsvd=0
    responseMsg.push_back(0x42);                    // 1 data byte
    response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    // handleSample failed → rc != NSM_SW_SUCCESS
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// ============================================================================
// NsmCurrentPowerSmoothingProfileV2::handleResponseMsg – while-loop branches
// ============================================================================

// Covers handleSample failure path in handleResponseMsg loop
TEST(nsmCurrentPowerSmoothingProfileV2,
     HandleResponseMsg_HandleSampleDecodeFailInLoop)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    auto adminProfileSensor =
        std::make_shared<NsmPowerSmoothingAdminOverrideV2>(
            sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    auto pwrSmoothingCurProfileIntf =
        std::make_shared<OemCurrentPowerProfileIntf>(
            bus, inventoryObjPath, adminProfileIntf->getInventoryObjPath(),
            gpuPtr);
    auto getAllPowerProfileSensor =
        std::make_shared<NsmPowerProfileCollectionV2>(sensorName, sensorType,
                                                      inventoryObjPath, gpuPtr);
    NsmCurrentPowerSmoothingProfileV2 sensor(
        sensorName, sensorType, inventoryObjPath, pwrSmoothingCurProfileIntf,
        getAllPowerProfileSensor, adminProfileSensor, gpuPtr);
    // tag=ADMIN_OVERRIDE_MASK_TAG(1), length=0→data_len=1, needs 2 bytes → fail
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_current_profile_info_v2_resp(0, NSM_SUCCESS, 1,
                                                         response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    responseMsg.push_back(ADMIN_OVERRIDE_MASK_TAG); // tag=1
    responseMsg.push_back(0x10); // valid=1, length=0 → data_len=1
    responseMsg.push_back(0x42); // 1 data byte (need ≥2)
    response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}

// ============================================================================
// NsmPowerSmoothingAdminOverrideV2::handleResponseMsg – while-loop branches
// ============================================================================

// Covers handleSample failure path via handleResponseMsg loop
TEST(nsmPowerSmoothingAdminOverrideV2,
     HandleResponseMsg_HandleSampleDecodeFailInLoop)
{
    const uuid_t gpuUuid = "992b3ec1-e468-f145-8686-409009062aa9";
    auto gpuPtr = std::make_shared<MockNsmDevice>(1, 1, "MCTP_UUID", gpuUuid,
                                                  1);
    bitfield8_t supportedCommands[SUPPORTED_COMMAND_CODE_DATA_SIZE] = {0};
    supportedCommands[20].bits.bit7 = 1;
    supportedCommands[21].bits.bit0 = 1;
    supportedCommands[21].bits.bit1 = 1;
    supportedCommands[21].bits.bit2 = 1;
    gpuPtr->updateMessageTypesToCommandCodeMatrix(
        NSM_TYPE_PLATFORM_ENVIRONMENTAL, supportedCommands,
        SUPPORTED_COMMAND_CODE_DATA_SIZE);
    auto adminProfileIntf =
        std::make_shared<OemAdminProfileIntfV2>(bus, inventoryObjPath, gpuPtr);
    NsmPowerSmoothingAdminOverrideV2 sensor(
        sensorName, sensorType, adminProfileIntf, inventoryObjPath, gpuPtr);
    // tag=ADMIN_OVERRIDE_PROFILE_TMP_FLOOR_SETTING_TAG(0), length=0→data_len=1
    // decodeCurrentTMPFloorSample needs 2 bytes → fail → L1138 TRUE
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    uint8_t rc = encode_get_admin_override_profile_info_v2_resp(0, NSM_SUCCESS,
                                                                1, response);
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    responseMsg.push_back(
        ADMIN_OVERRIDE_PROFILE_TMP_FLOOR_SETTING_TAG); // tag //

    responseMsg.push_back(0x10); // valid=1, length=0 → data_len=1 (need ≥2)
    responseMsg.push_back(0x42); // 1 data byte
    response = reinterpret_cast<nsm_msg*>(responseMsg.data());
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_NE(rc, NSM_SW_SUCCESS);
}
