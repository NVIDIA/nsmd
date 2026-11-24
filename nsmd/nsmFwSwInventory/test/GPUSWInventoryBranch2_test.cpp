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

/*
 * Additional branch coverage for GPUSWInventory.cpp:
 *
 * Targets uncovered code paths:
 * - NsmGPUSWInventoryDriverVersionAndStatus constructor: with associations
 * - update(): encode_get_driver_info_req fails (not reachable normally,
 *   but verify the success path encoding)
 * - update(): decode success, cc != NSM_SUCCESS -> keeps previous version,
 *   state change triggers updateNsmDevice
 *
 * createGPUSWInventoryFeature is covered in GPUSWInventory_test.cpp
 */

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"
using namespace ::testing;

#include "platform-environmental.h"

#define private public
#define protected public

#include "GPUSWInventory.hpp"

#undef private
#undef protected

using namespace nsm;

// ============================================================================
// Fixture
// ============================================================================

struct GPUSWInventoryBranch2Test :
    public Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    const uuid_t gpuUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:0";

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> gpu;

    GPUSWInventoryBranch2Test() : SensorManagerTest(devices)
    {
        gpu = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(gpuUuid));
        EXPECT_NE(gpu, nullptr);
    }

    ~GPUSWInventoryBranch2Test()
    {
        cleanupDeviceSensors(devices);
    }

    // Sensor configured the way B40 vHMC opts in to DriverState / PState
    std::shared_ptr<NsmGPUSWInventoryDriverVersionAndStatus>
        createDriverSensor(const std::string& sensorName)
    {
        std::vector<utils::Association> associations;
        auto sensor = std::make_shared<NsmGPUSWInventoryDriverVersionAndStatus>(
            utils::DBusHandler::getBus(), sensorName, associations,
            "NSM_GPUSWInventory", "NVIDIA", "GPU_",
            "/xyz/openbmc_project/inventory/system/processors/");
        sensor->nsmDeviceFound = std::static_pointer_cast<NsmDevice>(gpu);
        return sensor;
    }

    Response driverInfoResponse(uint8_t cc, uint8_t driverState,
                                const std::string& version)
    {
        std::vector<uint8_t> driverInfoData;
        driverInfoData.push_back(driverState);
        driverInfoData.insert(driverInfoData.end(), version.begin(),
                              version.end());
        driverInfoData.push_back('\0');

        Response resp(sizeof(nsm_msg_hdr) + sizeof(nsm_get_driver_info_resp) +
                          driverInfoData.size(),
                      0);
        auto msg = reinterpret_cast<nsm_msg*>(resp.data());
        [[maybe_unused]] auto rc = encode_get_driver_info_resp(
            0, cc, ERR_NULL, driverInfoData.size(), driverInfoData.data(), msg);
        return resp;
    }

    // Helper for mocking the second sensorIO call that update() makes
    // whenever the driver state resolves to Loaded (Cmd 0x42 GetPState).
    Response pstateResponse(uint8_t cc, uint32_t pstate)
    {
        Response resp(sizeof(nsm_msg_hdr) + sizeof(nsm_get_pstate_resp), 0);
        auto msg = reinterpret_cast<nsm_msg*>(resp.data());
        [[maybe_unused]] auto rc = encode_get_pstate_resp(0, cc, ERR_NULL,
                                                          pstate, msg);
        return resp;
    }

    // Non-success Cmd 0x42 response (header + cc + reason code)
    Response pstateErrorResponse(uint8_t cc)
    {
        Response resp(sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp),
                      0);
        auto msg = reinterpret_cast<nsm_msg*>(resp.data());
        [[maybe_unused]] auto rc = encode_get_pstate_resp(0, cc, ERR_NULL, 0,
                                                          msg);
        return resp;
    }

    // Driver already Loaded, so update() goes straight on to Cmd 0x42
    // without a state change
    std::shared_ptr<NsmGPUSWInventoryDriverVersionAndStatus>
        loadedSensor(const std::string& sensorName)
    {
        auto sensor = createDriverSensor(sensorName);
        sensor->updateValue(DriverLoaded, "550.54.14");
        sensor->publishPState(PStateType::P5);
        return sensor;
    }

    void expectPStateExchange(const Response& pstateResp,
                              nsm_completion_codes code = NSM_SUCCESS)
    {
        auto resp = driverInfoResponse(NSM_SUCCESS, DriverLoaded, "550.54.14");
        EXPECT_CALL(*gpu, sensorIO)
            .WillOnce(mockSensorIO(resp, Response{}))
            .WillOnce(mockSensorIO(pstateResp, code));
    }
};

// ============================================================================
// Constructor: with associations
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test, Constructor_WithAssociations)
{
    auto& bus = utils::DBusHandler::getBus();
    std::vector<utils::Association> associations;
    associations.push_back(
        {"parent_gpu", "driver", "/xyz/openbmc_project/inventory/gpu0"});
    associations.push_back(
        {"device", "software", "/xyz/openbmc_project/inventory/dev0"});

    auto sensor = std::make_shared<NsmGPUSWInventoryDriverVersionAndStatus>(
        bus, "GPU_Br2_Assoc", associations, "NSM_GPUSWInventory", "TestMfr");

    EXPECT_EQ(sensor->getName(), "GPU_Br2_Assoc");
    EXPECT_NE(sensor->softwareVer, nullptr);
    EXPECT_NE(sensor->operationalStatus, nullptr);
    EXPECT_NE(sensor->associationDef, nullptr);
    EXPECT_NE(sensor->asset, nullptr);
}

// ============================================================================
// Constructor: empty associations (for-loop not entered)
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test, Constructor_EmptyAssociations)
{
    auto& bus = utils::DBusHandler::getBus();
    std::vector<utils::Association> emptyAssociations;

    auto sensor = std::make_shared<NsmGPUSWInventoryDriverVersionAndStatus>(
        bus, "GPU_Br2_Empty", emptyAssociations, "NSM_GPUSWInventory",
        "NVIDIA");

    EXPECT_EQ(sensor->getName(), "GPU_Br2_Empty");
    EXPECT_EQ(sensor->driverState, DriverStateUnknown);
    EXPECT_EQ(sensor->driverVersion, "");
}

// ============================================================================
// update(): state changed from NotLoaded to Loaded
// Exercises: stateChanged = true, calls updateNsmDevice +
// refreshCapabilitySensor
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test,
       Update_StateChangedFromNotLoadedToLoaded_CallsDeviceUpdate)
{
    auto sensor = createDriverSensor("GPU_Br2_NL2L");
    sensor->updateValue(DriverNotLoaded, "");
    EXPECT_EQ(sensor->driverState, DriverNotLoaded);
    EXPECT_FALSE(sensor->operationalStatus->functional());

    auto resp = driverInfoResponse(NSM_SUCCESS, DriverLoaded, "555.42.02");
    auto pResp = pstateResponse(NSM_SUCCESS, /*pstate=*/0);
    EXPECT_CALL(*gpu, sensorIO)
        .WillOnce(mockSensorIO(resp, Response{}))   // Cmd 0x0E driver info
        .WillOnce(mockSensorIO(pResp, Response{})); // Cmd 0x42 P-state
    EXPECT_CALL(*gpu, updateNsmDevice()).WillOnce([]() -> requester::Coroutine {
        co_return NSM_SUCCESS;
    });
    EXPECT_CALL(*gpu, refreshCapabilitySensor())
        .WillOnce([]() -> requester::Coroutine { co_return NSM_SUCCESS; });

    sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(sensor->driverState, DriverLoaded);
    EXPECT_TRUE(sensor->operationalStatus->functional());
}

// ============================================================================
// update(): state changed from Loaded to NotLoaded
// Exercises: stateChanged = true, but goes to non-functional
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test,
       Update_StateChangedFromLoadedToNotLoaded_CallsDeviceUpdate)
{
    auto sensor = createDriverSensor("GPU_Br2_L2NL");
    sensor->updateValue(DriverLoaded, "555.42.02");
    EXPECT_EQ(sensor->driverState, DriverLoaded);

    auto resp = driverInfoResponse(NSM_SUCCESS, DriverNotLoaded, "");
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(resp, Response{}));
    EXPECT_CALL(*gpu, updateNsmDevice()).WillOnce([]() -> requester::Coroutine {
        co_return NSM_SUCCESS;
    });
    EXPECT_CALL(*gpu, refreshCapabilitySensor())
        .WillOnce([]() -> requester::Coroutine { co_return NSM_SUCCESS; });

    sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(sensor->driverState, DriverNotLoaded);
    EXPECT_FALSE(sensor->operationalStatus->functional());
}

// ============================================================================
// updateMetricOnSharedMemory: verify it does not crash when called
// (NVIDIA_SHMEM may or may not be defined)
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test, UpdateMetricOnSharedMemory_NoCrash)
{
    auto sensor = createDriverSensor("GPU_Br2_Shmem");
    sensor->updateValue(DriverLoaded, "550.54.14");

    // Calling updateMetricOnSharedMemory should not crash
    EXPECT_NO_THROW(sensor->updateMetricOnSharedMemory());
}

// ============================================================================
// handleOfflineState: everything published goes back to Unknown
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test, HandleOfflineState_PublishesUnknown)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_Offline");
    ASSERT_NE(sensor->driverStateAndPState, nullptr);
    sensor->publishDriverState(DriverStateType::Loaded);

    sensor->handleOfflineState();

    EXPECT_EQ(sensor->driverState, DriverStateUnknown);
    EXPECT_EQ(sensor->driverVersion, "");
    EXPECT_EQ(sensor->driverStateAndPState->driverState(),
              DriverStateType::Unknown);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
    EXPECT_EQ(sensor->swDriverState->driverState(), DriverStateType::Unknown);
}

// ============================================================================
// getProcessorPath: names that give no processor object
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test, ProcessorPath_UnusableNames)
{
    auto sensor = createDriverSensor("HGX_Driver_GPU_Br2_Path");
    EXPECT_EQ(sensor->getProcessorPath("HGX_Driver_GPU_Br2_Path"),
              "/xyz/openbmc_project/inventory/system/processors/GPU_Br2_Path");
    // Token absent
    EXPECT_EQ(sensor->getProcessorPath("HGX_Driver_Br2_Path"), std::nullopt);
    // Token with no instance after it
    EXPECT_EQ(sensor->getProcessorPath("HGX_Driver_GPU_"), std::nullopt);

    sensor->deviceNameToken.clear();
    EXPECT_EQ(sensor->getProcessorPath("HGX_Driver_GPU_Br2_Path"),
              std::nullopt);
}

TEST_F(GPUSWInventoryBranch2Test, Constructor_NoProcessorPath_NoGpuInterfaces)
{
    // Configured, but the name carries no "GPU_" instance
    auto sensor = createDriverSensor("HGX_Driver_Br2_NoToken");

    EXPECT_EQ(sensor->driverStateAndPState, nullptr);
    EXPECT_EQ(sensor->swDriverState, nullptr);
    EXPECT_NO_THROW(sensor->publishDriverState(DriverStateType::Loaded));
    EXPECT_NO_THROW(sensor->publishPState(PStateType::P0));
}

TEST_F(GPUSWInventoryBranch2Test, Update_NotOptedIn_SkipsPStateQuery)
{
    // A platform that does not set DeviceNameToken / ProcessorBasePath:
    // with the driver Loaded only Cmd 0x0E is sent, never Cmd 0x42.
    std::vector<utils::Association> associations;
    auto sensor = std::make_shared<NsmGPUSWInventoryDriverVersionAndStatus>(
        utils::DBusHandler::getBus(), "HGX_Driver_GPU_Br2_NotOptedIn",
        associations, "NSM_GPUSWInventory", "NVIDIA");
    sensor->nsmDeviceFound = std::static_pointer_cast<NsmDevice>(gpu);
    sensor->updateValue(DriverLoaded, "550.54.14");
    EXPECT_EQ(sensor->driverStateAndPState, nullptr);
    EXPECT_EQ(sensor->swDriverState, nullptr);

    auto resp = driverInfoResponse(NSM_SUCCESS, DriverLoaded, "550.54.14");
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(resp, Response{}));

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor->driverState, DriverLoaded);
    EXPECT_TRUE(sensor->operationalStatus->functional());
}

// ============================================================================
// update(): Cmd 0x42 (GetPState) outcomes with the driver Loaded
// ============================================================================

TEST_F(GPUSWInventoryBranch2Test, PState_Success_PublishesPState)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsOk");
    expectPStateExchange(pstateResponse(NSM_SUCCESS, 8));

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::P8);
    EXPECT_EQ(sensor->driverStateAndPState->driverState(),
              DriverStateType::Loaded);
    EXPECT_EQ(sensor->swDriverState->driverState(), DriverStateType::Loaded);
}

TEST_F(GPUSWInventoryBranch2Test, PState_DriverNotLoaded_PublishesUnknown)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsNL");
    ASSERT_EQ(sensor->driverStateAndPState->pState(), PStateType::P5);
    auto resp = driverInfoResponse(NSM_SUCCESS, DriverNotLoaded, "");
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(resp, Response{}));
    EXPECT_CALL(*gpu, updateNsmDevice()).WillOnce([]() -> requester::Coroutine {
        co_return NSM_SUCCESS;
    });
    EXPECT_CALL(*gpu, refreshCapabilitySensor())
        .WillOnce([]() -> requester::Coroutine { co_return NSM_SUCCESS; });

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
    EXPECT_EQ(sensor->driverStateAndPState->driverState(),
              DriverStateType::NotLoaded);
}

TEST_F(GPUSWInventoryBranch2Test, PState_DeviceOffline_NoCmd0x42)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsOff");
    gpu->initDeviceDiscovery();
    ASSERT_FALSE(gpu->isOnline());
    auto resp = driverInfoResponse(NSM_SUCCESS, DriverLoaded, "550.54.14");
    EXPECT_CALL(*gpu, sensorIO).WillOnce(mockSensorIO(resp, Response{}));

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_ERR_UNSUPPORTED_COMMAND_CODE);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
}

TEST_F(GPUSWInventoryBranch2Test, PState_SendRecvFailure_Unknown)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsIO");
    expectPStateExchange(Response{}, NSM_ERROR);

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_ERROR);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
    // The driver state from Cmd 0x0E is kept
    EXPECT_EQ(sensor->driverStateAndPState->driverState(),
              DriverStateType::Loaded);
}

TEST_F(GPUSWInventoryBranch2Test, PState_TruncatedResponse_LengthError)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsLen");
    expectPStateExchange(Response(sizeof(nsm_msg_hdr), 0));

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_SW_ERROR_LENGTH);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
}

TEST_F(GPUSWInventoryBranch2Test, PState_UnsupportedCommand_ReturnsCc)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsUns");
    expectPStateExchange(pstateErrorResponse(NSM_ERR_UNSUPPORTED_COMMAND_CODE));

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_ERR_UNSUPPORTED_COMMAND_CODE);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
}

TEST_F(GPUSWInventoryBranch2Test, PState_ErrorCc_ReturnsCc)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsCc");
    expectPStateExchange(pstateErrorResponse(NSM_ERROR));

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_ERROR);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
}

TEST_F(GPUSWInventoryBranch2Test, PState_OutOfRange_DataError)
{
    auto sensor = loadedSensor("HGX_Driver_GPU_Br2_PsRange");
    expectPStateExchange(pstateResponse(NSM_SUCCESS, 16));

    auto rc = sensor->update(std::static_pointer_cast<NsmDevice>(gpu));

    EXPECT_EQ(rc.data(), NSM_SW_ERROR_DATA);
    EXPECT_EQ(sensor->driverStateAndPState->pState(), PStateType::Unknown);
}
