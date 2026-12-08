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
 * Additional branch coverage tests for createNsmSwitchDI factory.
 *
 * Targets FALSE branches of .count() checks and type-dispatch paths //
 * not yet exercised in nsmSwitch_extended_test.cpp or
 * nsmSwitchBranch_test.cpp.
 */

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using namespace ::testing;

#define private public
#define protected public

#include "base.h"
#include "device-configuration.h"
#include "network-ports.h"

#include "features/devices/nvswitch.hpp"
#include "nsmDeviceInventory/nsmDeviceInventoryFeatures.hpp"
#include "nsmDeviceInventory/nsmSwitch.hpp"

#undef private
#undef protected

namespace nsm
{
requester::Coroutine createNsmSwitchDI(SensorManager& manager,
                                       const std::string& interface,
                                       const std::string& objPath);
} // namespace nsm

using namespace nsm;

// ============================================================================
// Fixture
// ============================================================================

class NsmSwitchFactoryBranchTest :
    public Test,
    public utils::DBusTest,
    public SensorManagerTest
{
  protected:
    static constexpr const char* baseIntf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch";
    const uuid_t switchUuid = "STATIC:514:0:NSM_DEVICE_INSTANCE_NUMBER:0";
    const std::string switchName = "NVSwitch_FBr";
    const std::string inventoryPath =
        "/xyz/openbmc_project/inventory/system/fabr/nvswitch/";

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> nvswitch;

    NsmSwitchFactoryBranchTest() : SensorManagerTest(devices)
    {
        nvswitch = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(switchUuid));
        EXPECT_NE(nvswitch, nullptr);
    }

    ~NsmSwitchFactoryBranchTest()
    {
        cleanupDeviceSensors(devices);
    }

    void setupBaseProperties(const std::string& path,
                             dbus::PropertyMap extra = {})
    {
        auto& pm = utils::MockDbusAsync::propertyMap(path, baseIntf);
        pm["Name"] = switchName;
        pm["UUID"] = switchUuid;
        pm["InventoryObjPath"] = inventoryPath;
        for (auto& [k, v] : extra)
        {
            pm[k] = v;
        }
    }

    void setupCurrentProperties(const std::string& path,
                                const std::string& intf,
                                dbus::PropertyMap props)
    {
        auto& pm = utils::MockDbusAsync::propertyMap(path, intf);
        pm = props;
    }
};

// ============================================================================
// Missing "Type" from current properties -> type="" -> no type branch matches
// -> falls through all if/else if -> NSM_SUCCESS returned, no sensors added
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, Factory_MissingType_NoSensorCreated)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.PortDisableFuture";
    const std::string path = "/test/switchfbr/no_type";

    setupBaseProperties(path);
    setupCurrentProperties(path, intf, {});
    // "Type" omitted -> count("Type") FALSE branch

    const size_t before = nvswitch->deviceSensors.size() +
                          nvswitch->roundRobinSensors.size() +
                          nvswitch->staticSensors.size();
    createNsmSwitchDI(mockManager, intf, path);
    EXPECT_EQ(nvswitch->deviceSensors.size() +
                  nvswitch->roundRobinSensors.size() +
                  nvswitch->staticSensors.size(),
              before);
}

// ============================================================================
// Missing "UUID" from base -> uuid="" -> getNsmDeviceFromStaticUUID returns
// a new device (mock behavior). Sensor creation still proceeds.
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, DISABLED_Factory_MissingUUID_FalseBranch)
{
    const std::string path = "/test/switchfbr/no_uuid";
    auto& pm = utils::MockDbusAsync::propertyMap(path, baseIntf);
    pm["Name"] = switchName;
    // "UUID" omitted -> count("UUID") FALSE branch -> uuid=""
    pm["InventoryObjPath"] = inventoryPath + "nouuid/";
    pm["Type"] = std::string("NSM_Chassis_Attributes");

    try
    {
        createNsmSwitchDI(mockManager, baseIntf, path);
    }
    catch (const std::exception&)
    {}
}

// ============================================================================
// NSM_PortDisableFuture with missing Priority -> priority=false (default)
// Covers: L843 count("Priority") FALSE branch
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PortDisableFuture_MissingPriority)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.PortDisableFuture";
    const std::string path = "/test/switchfbr/pdf_no_prio";

    setupBaseProperties(path);
    setupCurrentProperties(path, intf,
                           {{"Type", std::string("NSM_PortDisableFuture")}});
    // "Priority" omitted -> count("Priority") FALSE -> priority=false

    const size_t before = nvswitch->roundRobinSensors.size();
    createNsmSwitchDI(mockManager, intf, path);
    // Sensor added with priority=false -> roundRobin
    EXPECT_GT(nvswitch->roundRobinSensors.size(), before);
}

// ============================================================================
// NSM_PortDisableFuture with Priority=true -> priority sensor
// Covers: L843 count("Priority") TRUE branch, priority=true
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PortDisableFuture_WithPriorityTrue)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.PortDisableFuture";
    const std::string path = "/test/switchfbr/pdf_prio_true";

    setupBaseProperties(path);
    setupCurrentProperties(path, intf,
                           {{"Type", std::string("NSM_PortDisableFuture")},
                            {"Priority", bool(true)}});

    const size_t before = nvswitch->prioritySensors.size();
    createNsmSwitchDI(mockManager, intf, path);
    EXPECT_GT(nvswitch->prioritySensors.size(), before);
}

// ============================================================================
// NSM_PowerMode with missing Priority -> priority=false
// Covers: L871 count("Priority") FALSE branch
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PowerMode_MissingPriority)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.PowerMode";
    const std::string path = "/test/switchfbr/pm_no_prio";

    setupBaseProperties(path);
    setupCurrentProperties(path, intf,
                           {{"Type", std::string("NSM_PowerMode")}});
    // "Priority" omitted -> priority=false

    const size_t before = nvswitch->roundRobinSensors.size();
    createNsmSwitchDI(mockManager, intf, path);
    EXPECT_GT(nvswitch->roundRobinSensors.size(), before);
}

// ============================================================================
// NSM_PowerMode with Priority=true
// Covers: L871 count("Priority") TRUE branch, priority=true
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PowerMode_WithPriorityTrue)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.PowerMode";
    const std::string path = "/test/switchfbr/pm_prio_true";

    setupBaseProperties(path);
    setupCurrentProperties(
        path, intf,
        {{"Type", std::string("NSM_PowerMode")}, {"Priority", bool(true)}});

    const size_t before = nvswitch->prioritySensors.size();
    createNsmSwitchDI(mockManager, intf, path);
    EXPECT_GT(nvswitch->prioritySensors.size(), before);
}

// ============================================================================
// NSM_Switch with missing SwitchType -> switchType="" (FALSE branch)
// Covers: L949 count("SwitchType") FALSE
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, DISABLED_Switch_MissingSwitchType)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.Switch";
    const std::string path = "/test/switchfbr/sw_no_type";

    setupBaseProperties(path);
    setupCurrentProperties(
        path, intf,
        {{"Type", std::string("NSM_Switch")},
         {"SwitchSupportedProtocols",
          std::vector<std::string>{
              "xyz.openbmc_project.Inventory.Item.Switch.SwitchType.OEM"}}});
    // "SwitchType" omitted -> switchType="" -> convertSwitchTypeFromString("")
    try
    {
        createNsmSwitchDI(mockManager, intf, path);
    }
    catch (const std::exception&)
    {}
}

// ============================================================================
// NSM_FabricManager with missing Name (current) -> nameFM="" (FALSE branch)
// Covers: L989 count("Name") FALSE
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, DISABLED_FabricManager_MissingName)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.FabricManager";
    const std::string path = "/test/switchfbr/fm_no_name";

    setupBaseProperties(path);
    setupCurrentProperties(
        path, intf,
        {{"Type", std::string("NSM_FabricManager")},
         {"InventoryObjPath",
          std::string(
              "/xyz/openbmc_project/inventory/system/fabricmanager_noname/")},
         {"Description", std::string("FM no name")}});
    // "Name" omitted -> count("Name") FALSE -> nameFM=""
    try
    {
        createNsmSwitchDI(mockManager, intf, path);
    }
    catch (const std::exception&)
    {}
}

// ============================================================================
// NSM_FabricManager with missing InventoryObjPath -> inventoryObjPathFM=""
// Covers: L995 count("InventoryObjPath") FALSE
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       DISABLED_FabricManager_MissingInventoryObjPath)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.FabricManager";
    const std::string path = "/test/switchfbr/fm_no_inv";

    setupBaseProperties(path);
    setupCurrentProperties(path, intf,
                           {{"Type", std::string("NSM_FabricManager")},
                            {"Name", std::string("FM_noInv")},
                            {"Description", std::string("FM no invpath")}});
    // "InventoryObjPath" omitted -> count("InventoryObjPath") FALSE
    try
    {
        createNsmSwitchDI(mockManager, intf, path);
    }
    catch (const std::exception&)
    {}
}

// ============================================================================
// NSM_FabricManager with missing Description -> description="" (FALSE branch)
// Covers: L1001 count("Description") FALSE
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, FabricManager_MissingDescription)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.FabricManager";
    const std::string path = "/test/switchfbr/fm_no_desc";

    setupBaseProperties(path);
    setupCurrentProperties(
        path, intf,
        {{"Type", std::string("NSM_FabricManager")},
         {"Name", std::string("FM_noDesc")},
         {"InventoryObjPath",
          std::string(
              "/xyz/openbmc_project/inventory/system/fabricmanager_nodesc/")}});
    // "Description" omitted -> count("Description") FALSE

    const size_t before = nvswitch->roundRobinSensors.size();
    createNsmSwitchDI(mockManager, intf, path);
    EXPECT_GT(nvswitch->roundRobinSensors.size(), before);
}

// ============================================================================
// Unknown type -> none of the if/else if branches match
// -> falls through to co_return NSM_SUCCESS with no sensor added //

// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, Factory_UnknownType_NoSensor)
{
    const std::string intf =
        "xyz.openbmc_project.Configuration.NSM_NVSwitch.ChassisAttributes";
    const std::string path = "/test/switchfbr/unknown";

    setupBaseProperties(path);
    setupCurrentProperties(path, intf,
                           {{"Type", std::string("NSM_UnknownType_XYZ")}});

    const size_t before = nvswitch->deviceSensors.size() +
                          nvswitch->roundRobinSensors.size() +
                          nvswitch->staticSensors.size();
    createNsmSwitchDI(mockManager, intf, path);
    EXPECT_EQ(nvswitch->deviceSensors.size() +
                  nvswitch->roundRobinSensors.size() +
                  nvswitch->staticSensors.size(),
              before);
}

// ============================================================================
// NsmSwitchIsolationMode::handleResponseMsg with
// SWITCH_COMMUNICATION_MODE_DISABLED Covers L429: else if (isolationMode ==
// SWITCH_COMMUNICATION_MODE_DISABLED)
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, IsolationMode_HandleResponse_DisabledMode)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto isolationIntf = std::make_shared<SwitchIsolationIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/iso_disabled_handleresp");
    NsmSwitchIsolationMode sensor("IsoSw_disabled_hr", "NSM_NVSwitch",
                                  isolationIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_switch_isolation_mode_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    auto rc = encode_get_switch_isolation_mode_resp(
        0, NSM_SUCCESS, ERR_NULL, SWITCH_COMMUNICATION_MODE_DISABLED, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_EQ(isolationIntf->isolationMode(),
              SwitchCommunicationMode::SwitchCommunicationDisabled);
}

// ============================================================================
// NsmSwitchIsolationMode::handleResponseMsg with ENABLED mode
// Covers L423: if (isolationMode == SWITCH_COMMUNICATION_MODE_ENABLED)
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, IsolationMode_HandleResponse_EnabledMode)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto isolationIntf = std::make_shared<SwitchIsolationIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/iso_enabled_handleresp");
    NsmSwitchIsolationMode sensor("IsoSw_enabled_hr", "NSM_NVSwitch",
                                  isolationIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_switch_isolation_mode_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    auto rc = encode_get_switch_isolation_mode_resp(
        0, NSM_SUCCESS, ERR_NULL, SWITCH_COMMUNICATION_MODE_ENABLED, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_EQ(isolationIntf->isolationMode(),
              SwitchCommunicationMode::SwitchCommunicationEnabled);
}

// ============================================================================
// NsmSwitchIsolationMode::handleResponseMsg with unknown mode value
// Covers L434: else -> SwitchCommunicationUnknown
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, IsolationMode_HandleResponse_UnknownMode)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto isolationIntf = std::make_shared<SwitchIsolationIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/iso_unknown_handleresp");
    NsmSwitchIsolationMode sensor("IsoSw_unknown_hr", "NSM_NVSwitch",
                                  isolationIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_switch_isolation_mode_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    // Use value 99 which is neither ENABLED nor DISABLED
    auto rc = encode_get_switch_isolation_mode_resp(0, NSM_SUCCESS, ERR_NULL,
                                                    99, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_EQ(isolationIntf->isolationMode(),
              SwitchCommunicationMode::SwitchCommunicationUnknown);
}

// ============================================================================
// NsmSwitchIsolationMode::setSwitchIsolationMode with invalid string
// Covers: L464 else -> invalid isolation mode -> WriteFailure
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       SetSwitchIsolationMode_InvalidMode_WriteFailure)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto isolationIntf = std::make_shared<SwitchIsolationIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/iso_invalid_mode");
    NsmSwitchIsolationMode sensor("IsoSw_invalid", "NSM_NVSwitch",
                                  isolationIntf);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value = std::string("InvalidModeName");

    sensor.setSwitchIsolationMode(value, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// NsmSwitchIsolationMode::genRequestMsg encode fail
// Covers: L397 rc != NSM_SW_SUCCESS -> return nullopt
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, IsolationMode_GenRequestMsg_EncodeFail)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto isolationIntf = std::make_shared<SwitchIsolationIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/iso_genreq_fail");
    NsmSwitchIsolationMode sensor("IsoSw_genreq", "NSM_NVSwitch",
                                  isolationIntf);

    auto request = sensor.genRequestMsg(12, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// ============================================================================
// NsmSwitchL1PredictionMode::genRequestMsg encode fail
// Covers: L531 rc != NSM_SW_SUCCESS -> return nullopt
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, L1PredictionMode_GenRequestMsg_EncodeFail)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto enableIntf = std::make_shared<EnableIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_genreq_fail");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_genreq_fail");
    NsmSwitchL1PredictionMode sensor("Pred_genreq", "NSM_NVSwitch", enableIntf,
                                     assocIntf);

    auto request = sensor.genRequestMsg(12, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// ============================================================================
// NsmSwitchL1PredictionMode::handleResponseMsg success with ENABLED
// Covers: L554 predictionMode == ENABLED -> enabled(true)
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, L1PredictionMode_HandleResponse_Enabled)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto enableIntf = std::make_shared<EnableIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_enabled_hr");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_enabled_hr");
    NsmSwitchL1PredictionMode sensor("Pred_en_hr", "NSM_NVSwitch", enableIntf,
                                     assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_device_mode_setting_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    nsm_l1_prediction_mode_config mode = nsm_l1_prediction_mode_config::ENABLED;
    auto rc = encode_get_device_mode_settings_resp(0, NSM_SUCCESS, ERR_NULL,
                                                   mode, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_TRUE(enableIntf->enabled());
}

// ============================================================================
// NsmSwitchL1PredictionMode::handleResponseMsg success with DISABLED
// Covers: L558 else -> enabled(false)
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, L1PredictionMode_HandleResponse_Disabled)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto enableIntf = std::make_shared<EnableIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_disabled_hr");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_disabled_hr");
    NsmSwitchL1PredictionMode sensor("Pred_dis_hr", "NSM_NVSwitch", enableIntf,
                                     assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(struct nsm_get_device_mode_setting_resp),
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    nsm_l1_prediction_mode_config mode =
        nsm_l1_prediction_mode_config::DISABLED;
    auto rc = encode_get_device_mode_settings_resp(0, NSM_SUCCESS, ERR_NULL,
                                                   mode, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_FALSE(enableIntf->enabled());
}

// ============================================================================
// NsmSwitchDIPowerMode::setL1PowerDevice -- decode fail
// Covers L219-231: else branch (rc!=SUCCESS || cc!=SUCCESS)
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, SetL1PowerDevice_DecodeFail_WriteFailure)
{
    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    nsm_power_mode_data data = {};

    std::vector<uint8_t> responseData(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    responseData[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;

    EXPECT_CALL(*nvswitch, postPatchIO(_, _, _, _))
        .WillOnce(mockPostPatchIO(responseData));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    pm->setL1PowerDevice(data, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// NsmSwitchDIPowerMode::setL1PowerModePatch -- wrong value type
// Covers L254: if (!patchRequestedValues) -> throws InvalidArgument
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, SetL1PowerModePatch_WrongType_Throws)
{
    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    // Pass a string instead of PatchValueList
    AsyncSetOperationValueType value = std::string("wrong type");

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

// ============================================================================
// NsmSwitchDIPowerMode::setL1PowerModePatch -- empty list
// Covers L261: if (patchRequestedValues->empty()) -> throws InvalidArgument
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, SetL1PowerModePatch_EmptyList_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value = PatchValueList{};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

// ============================================================================
// NsmSwitchDIPowerMode::setL1PowerModePatch -- unrecognized property key
// Covers L358: else -> Unrecognized property -> throws InvalidArgument
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, SetL1PowerModePatch_UnrecognizedKey_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"BogusProperty", bool{true}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

// ============================================================================
// NsmSwitchDIPowerMode::setL1PowerModePatch -- wrong type for HWModeControl
// Covers L272: if (!l1HWModeControl) -> throws InvalidArgument
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_HWModeControl_WrongType_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    // HWModeControl expects bool, pass uint32_t
    AsyncSetOperationValueType value =
        PatchValueList{{"HWModeControl", uint32_t{1}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

// ============================================================================
// Wrong types for FWThrottlingMode, PredictionMode, HWThreshold, etc.
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_FWThrottlingMode_WrongType_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"FWThrottlingMode", uint32_t{1}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_PredictionMode_WrongType_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"PredictionMode", uint32_t{1}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_HWThreshold_WrongType_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"HWThreshold", bool{true}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_HWActiveTime_WrongType_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"HWActiveTime", bool{false}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_HWInactiveTime_WrongType_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"HWInactiveTime", bool{false}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_HWPredictionInactiveTime_WrongType_Throws)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"HWPredictionInactiveTime", bool{false}}};

    EXPECT_THROW_COROUTINE(pm->setL1PowerModePatch(value, &status, nvswitch),
                           std::exception);
}

// ============================================================================
// NsmSwitchDIPowerMode::setL1PowerModePatch -- asyncPatchInProgress
// Covers L241: if (asyncPatchInProgress) -> Unavailable
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       SetL1PowerModePatch_AlreadyInProgress_Unavailable)
{
    using PatchTupleValue =
        std::variant<bool, uint32_t, double, std::vector<uint8_t>>;
    using PatchValueList =
        std::vector<std::tuple<std::string, PatchTupleValue>>;

    auto pm = std::make_shared<NsmSwitchDIPowerMode>(switchName, inventoryPath);
    pm->invoke(pdiMethod(hwModeControl), false);
    pm->invoke(pdiMethod(hwThreshold), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(fwThrottlingMode), false);
    pm->invoke(pdiMethod(predictionMode), false);
    pm->invoke(pdiMethod(hwActiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwInactiveTime), static_cast<uint64_t>(0));
    pm->invoke(pdiMethod(hwPredictionInactiveTime), static_cast<uint64_t>(0));

    pm->asyncPatchInProgress = true;

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PatchValueList{{"HWModeControl", bool{true}}};

    pm->setL1PowerModePatch(value, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::Unavailable);
}

// ============================================================================
// NsmSwitchIsolationMode::setSwitchIsolationMode -- decode fail
// Covers L513-520: else branch (rc!=SUCCESS || cc!=SUCCESS) -> WriteFailure
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       SetSwitchIsolationMode_DecodeFail_WriteFailure)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto isolationIntf = std::make_shared<SwitchIsolationIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/iso_decode_fail");
    NsmSwitchIsolationMode sensor("IsoSw_decfail", "NSM_NVSwitch",
                                  isolationIntf);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        std::string("SwitchCommunicationEnabled");

    std::vector<uint8_t> responseData(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    responseData[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;

    EXPECT_CALL(*nvswitch, postPatchIO(_, _, _, _))
        .WillOnce(mockPostPatchIO(responseData));

    sensor.setSwitchIsolationMode(value, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// ============================================================================
// NsmSwitchL1PredictionMode::setL1PredictionMode -- decode fail
// Covers L633-638: else branch (rc!=SUCCESS || cc!=SUCCESS) -> WriteFailure
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, SetL1PredictionMode_DecodeFail_WriteFailure)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto enableIntf = std::make_shared<EnableIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_decode_fail");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pred_decode_fail");
    NsmSwitchL1PredictionMode sensor("Pred_decfail", "NSM_NVSwitch", enableIntf,
                                     assocIntf);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value = bool{true};

    std::vector<uint8_t> responseData(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    responseData[sizeof(nsm_msg_hdr) + 1] = NSM_ERROR;

    EXPECT_CALL(*nvswitch, postPatchIO(_, _, _, _))
        .WillOnce(mockPostPatchIO(responseData));

    sensor.setL1PredictionMode(value, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::WriteFailure);
}

// Get Device Mode (index 27) reply; pending is omitted when not given.
static std::vector<uint8_t>
    encodePowerCappingModeResp(uint8_t current,
                               std::optional<uint8_t> pending = std::nullopt)
{
    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            POWER_CAPPING_MODE_DATA_SIZE * 2,
        0);
    uint8_t pendingMode = pending.value_or(0);
    EXPECT_EQ(NSM_SW_SUCCESS,
              encode_get_device_mode_settings_v2_resp(
                  0, NSM_SUCCESS, ERR_NULL, &current,
                  POWER_CAPPING_MODE_DATA_SIZE,
                  pending ? &pendingMode : nullptr,
                  pending ? POWER_CAPPING_MODE_DATA_SIZE : 0,
                  reinterpret_cast<nsm_msg*>(responseMsg.data())));
    if (!pending)
    {
        responseMsg.resize(responseMsg.size() - POWER_CAPPING_MODE_DATA_SIZE);
    }
    return responseMsg;
}

static void readPowerCappingMode(NsmSwitchPowerCappingMode& sensor,
                                 uint8_t current,
                                 std::optional<uint8_t> pending = std::nullopt)
{
    auto response = encodePowerCappingModeResp(current, pending);
    ASSERT_EQ(NSM_SW_SUCCESS, sensor.handleResponseMsg(
                                  reinterpret_cast<nsm_msg*>(response.data()),
                                  response.size()));
    ASSERT_NE(nullptr, sensor.dbusInterface());
}

// ============================================================================
// NsmSwitchPowerCappingMode::genRequestMsg encode fail
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PowerCappingMode_GenRequestMsg_EncodeFail)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_genreq_fail");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_genreq", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_genreq_fail", assocIntf);

    auto request = sensor.genRequestMsg(12, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

// ============================================================================
// NsmSwitchPowerCappingMode::handleResponseMsg maps Enabled/Disabled only
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PowerCappingMode_HandleResponse_AllModes)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_all_modes");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_modes", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_all_modes", assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            POWER_CAPPING_MODE_DATA_SIZE * 2,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = NSM_POWER_CAPPING_MODE_ENABLED;
    uint8_t pendingMode = NSM_POWER_CAPPING_MODE_DISABLED;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, POWER_CAPPING_MODE_DATA_SIZE,
        &pendingMode, POWER_CAPPING_MODE_DATA_SIZE, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    EXPECT_EQ(nullptr, sensor.dbusInterface());
    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    auto* powerCapIntf = sensor.dbusInterface();
    ASSERT_NE(nullptr, powerCapIntf);
    EXPECT_EQ(powerCapIntf->currentMode(), PowerCapMode::Enabled);
    EXPECT_EQ(powerCapIntf->pendingMode(), PowerCapMode::Disabled);
    EXPECT_TRUE(powerCapIntf->isModeConfigurable());
}

// ============================================================================
// NsmSwitchPowerCappingMode::handleResponseMsg resolves wire Default to Enabled
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       PowerCappingMode_HandleResponse_DefaultWireResolved)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_default_wire");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_defwire", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_default_wire", assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            POWER_CAPPING_MODE_DATA_SIZE * 2,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = NSM_POWER_CAPPING_MODE_DEFAULT;
    uint8_t pendingMode = NSM_POWER_CAPPING_MODE_DEFAULT;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, POWER_CAPPING_MODE_DATA_SIZE,
        &pendingMode, POWER_CAPPING_MODE_DATA_SIZE, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    auto* powerCapIntf = sensor.dbusInterface();
    ASSERT_NE(nullptr, powerCapIntf);
    EXPECT_EQ(powerCapIntf->currentMode(), PowerCapMode::Enabled);
    EXPECT_EQ(powerCapIntf->pendingMode(), PowerCapMode::Enabled);
}

// ============================================================================
// NsmSwitchPowerCappingMode::handleResponseMsg invalid NSM mode byte
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PowerCappingMode_HandleResponse_InvalidMode)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_invalid_mode");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_invalid", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_invalid_mode", assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            POWER_CAPPING_MODE_DATA_SIZE,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = 99;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, POWER_CAPPING_MODE_DATA_SIZE,
        nullptr, 0, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_ERROR_DATA);
    EXPECT_EQ(nullptr, sensor.dbusInterface());
}

// ============================================================================
// NsmSwitchPowerCappingMode::setPowerCappingMode -- NotAllowed when not
// configurable
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       SetPowerCappingMode_NotConfigurable_NotAllowed)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_not_cfg");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_nocfg", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_not_cfg", assocIntf);
    readPowerCappingMode(sensor, NSM_POWER_CAPPING_MODE_ENABLED);
    sensor.dbusInterface()->isModeConfigurable(false);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PowerCappingModeServer::convertPowerCapModeToString(
            PowerCapMode::Default);

    EXPECT_THROW_COROUTINE(
        sensor.setPowerCappingMode(value, &status, nvswitch),
        sdbusplus::error::xyz::openbmc_project::common::NotAllowed);
    EXPECT_EQ(status, AsyncOperationStatusType::Unavailable);
}

// ============================================================================
// NsmSwitchPowerCappingMode::setPowerCappingMode -- Default success
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, SetPowerCappingMode_Default_Success)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_set_default");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_setdef", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_set_default", assocIntf);
    readPowerCappingMode(sensor, NSM_POWER_CAPPING_MODE_DISABLED);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PowerCappingModeServer::convertPowerCapModeToString(
            PowerCapMode::Default);

    std::vector<uint8_t> responseData(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto* responseMsg = reinterpret_cast<nsm_msg*>(responseData.data());
    encode_set_device_mode_settings_v2_resp(0, NSM_SUCCESS, ERR_NULL,
                                            responseMsg);

    EXPECT_CALL(*nvswitch, postPatchIO(_, _, _, _))
        .WillOnce(mockPostPatchIO(responseData));

    sensor.setPowerCappingMode(value, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::Success);
    EXPECT_EQ(sensor.dbusInterface()->pendingMode(), PowerCapMode::Enabled);
}

// ============================================================================
// NsmSwitchPowerCappingMode::setPowerCappingMode -- before the first read the
// device still gets the request; the interface is added by the next read.
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, SetPowerCappingMode_BeforeFirstRead)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_set_unread");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_setunread", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_set_unread", assocIntf);

    std::vector<uint8_t> responseData(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    encode_set_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL,
        reinterpret_cast<nsm_msg*>(responseData.data()));
    EXPECT_CALL(*nvswitch, postPatchIO(_, _, _, _))
        .WillOnce(mockPostPatchIO(responseData));

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        PowerCappingModeServer::convertPowerCapModeToString(
            PowerCapMode::Disabled);
    sensor.setPowerCappingMode(value, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::Success);
    EXPECT_EQ(nullptr, sensor.dbusInterface());
}

// ============================================================================
// NsmSwitchPowerCappingMode::handleOfflineState removes the interface; the
// next successful read adds it again with the device values.
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PowerCappingMode_OfflineRemovesInterface)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_offline");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_offline", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_offline", assocIntf);
    readPowerCappingMode(sensor, NSM_POWER_CAPPING_MODE_DISABLED);

    sensor.handleOfflineState();
    EXPECT_EQ(nullptr, sensor.dbusInterface());

    readPowerCappingMode(sensor, NSM_POWER_CAPPING_MODE_ENABLED);
    EXPECT_EQ(sensor.dbusInterface()->currentMode(), PowerCapMode::Enabled);
    EXPECT_EQ(sensor.dbusInterface()->pendingMode(), PowerCapMode::Enabled);
}

// ============================================================================
// NsmSwitchPowerCappingMode::update -- a reply to a request sent before the
// device went offline is dropped, whether or not the device has reconnected.
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest, PowerCappingMode_ReplyAfterOfflineIsDropped)
{
    static auto& testBus = utils::DBusHandler::getBus();
    for (bool reconnect : {false, true})
    {
        SCOPED_TRACE(reconnect ? "reconnected" : "still offline");
        auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
            testBus, "/xyz/openbmc_project/inventory/fabr/pcap_stale");
        NsmSwitchPowerCappingMode sensor(
            "Pcap_stale", "NSM_NVSwitch", testBus,
            "/xyz/openbmc_project/inventory/fabr/pcap_stale", assocIntf);
        readPowerCappingMode(sensor, NSM_POWER_CAPPING_MODE_DISABLED);

        EXPECT_CALL(*nvswitch, sensorIO(_, _, _, _, _))
            .WillOnce(mockSensorIOAcrossOffline(
                *nvswitch, sensor,
                encodePowerCappingModeResp(NSM_POWER_CAPPING_MODE_ENABLED),
                reconnect));
        sensor.update(nvswitch);
        EXPECT_EQ(nullptr, sensor.dbusInterface());

        // The next poll after reconnecting publishes again.
        nvswitch->isDeviceActive = true;
        EXPECT_CALL(*nvswitch, sensorIO(_, _, _, _, _))
            .WillOnce(mockSensorIO(
                encodePowerCappingModeResp(NSM_POWER_CAPPING_MODE_ENABLED)));
        sensor.update(nvswitch);
        ASSERT_NE(nullptr, sensor.dbusInterface());
        EXPECT_EQ(sensor.dbusInterface()->currentMode(), PowerCapMode::Enabled);
    }
}

// ============================================================================
// createNsmSwitchDI gate: SupportPowerCappingMode true/false
//
// NSM_NVSwitch adds several round-robin sensors whose number depends on build
// options, so count the power-capping sensor itself instead of the queue size.
// ============================================================================

static size_t
    countPowerCappingSensors(const std::shared_ptr<MockNsmDevice>& dev)
{
    size_t count = 0;
    for (const auto& sensor : dev->roundRobinSensors)
    {
        if (std::dynamic_pointer_cast<NsmSwitchPowerCappingMode>(sensor))
        {
            ++count;
        }
    }
    return count;
}

TEST_F(NsmSwitchFactoryBranchTest, Factory_NVSwitch_SupportPowerCappingModeTrue)
{
    const std::string path = inventoryPath + "nvs_pcap_true";
    setupBaseProperties(path, {{"Type", std::string("NSM_NVSwitch")},
                               {"SupportL1PredictionMode", bool(false)},
                               {"SupportPowerCappingMode", bool(true)}});

    ASSERT_EQ(countPowerCappingSensors(nvswitch), 0u);
    createNsmSwitchDI(mockManager, baseIntf, path);
    EXPECT_EQ(countPowerCappingSensors(nvswitch), 1u);
}

TEST_F(NsmSwitchFactoryBranchTest,
       Factory_NVSwitch_SupportPowerCappingModeFalse)
{
    const std::string path = inventoryPath + "nvs_pcap_false";
    setupBaseProperties(path, {{"Type", std::string("NSM_NVSwitch")},
                               {"SupportL1PredictionMode", bool(false)},
                               {"SupportPowerCappingMode", bool(false)}});

    const size_t before = nvswitch->roundRobinSensors.size();
    createNsmSwitchDI(mockManager, baseIntf, path);
    // Gate closed for power capping, other NVSwitch sensors still created.
    EXPECT_EQ(countPowerCappingSensors(nvswitch), 0u);
    EXPECT_GT(nvswitch->roundRobinSensors.size(), before);
}

TEST_F(NsmSwitchFactoryBranchTest,
       Factory_NVSwitch_SupportPowerCappingModeAbsent)
{
    const std::string path = inventoryPath + "nvs_pcap_absent";
    // SupportPowerCappingMode omitted entirely from the base properties.
    setupBaseProperties(path, {{"Type", std::string("NSM_NVSwitch")},
                               {"SupportL1PredictionMode", bool(false)}});

    const size_t before = nvswitch->roundRobinSensors.size();
    createNsmSwitchDI(mockManager, baseIntf, path);
    EXPECT_EQ(countPowerCappingSensors(nvswitch), 0u);
    EXPECT_GT(nvswitch->roundRobinSensors.size(), before);
}

// ============================================================================
// pendingModeLength == 0 clears stale PendingMode to resolved CurrentMode
// ============================================================================
TEST_F(NsmSwitchFactoryBranchTest,
       PowerCappingMode_HandleResponse_NoPendingSyncsPending)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_no_pending");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_nopending", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_no_pending", assocIntf);
    // Stale pending from a prior read.
    readPowerCappingMode(sensor, NSM_POWER_CAPPING_MODE_ENABLED,
                         NSM_POWER_CAPPING_MODE_DISABLED);
    auto* powerCapIntf = sensor.dbusInterface();
    ASSERT_EQ(powerCapIntf->pendingMode(), PowerCapMode::Disabled);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            POWER_CAPPING_MODE_DATA_SIZE,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = NSM_POWER_CAPPING_MODE_ENABLED;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, POWER_CAPPING_MODE_DATA_SIZE,
        nullptr, 0, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_EQ(powerCapIntf->currentMode(), PowerCapMode::Enabled);
    EXPECT_EQ(powerCapIntf->pendingMode(), PowerCapMode::Enabled);
}

TEST_F(NsmSwitchFactoryBranchTest, PowerCappingMode_HandleResponse_BadLength)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/pcap_bad_len");
    NsmSwitchPowerCappingMode sensor(
        "Pcap_badlen", "NSM_NVSwitch", testBus,
        "/xyz/openbmc_project/inventory/fabr/pcap_bad_len", assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) + 4,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    // Two source bytes so the encoder stays in bounds while still emitting a
    // 2-byte current payload, which is malformed for enum8 index 27.
    uint8_t currentMode[2] = {NSM_POWER_CAPPING_MODE_ENABLED, 0};
    uint8_t pendingMode = NSM_POWER_CAPPING_MODE_DISABLED;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, currentMode, uint16_t(sizeof(currentMode)),
        &pendingMode, POWER_CAPPING_MODE_DATA_SIZE, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
    EXPECT_EQ(nullptr, sensor.dbusInterface());
}

// ============================================================================
// NsmSwitchTAVMode -- NSM Type 5 Device Mode index 20 coverage.
// ============================================================================

TEST_F(NsmSwitchFactoryBranchTest, TAVMode_GenRequestMsg_EncodeFail)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_genreq_fail");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_genreq_fail");
    NsmSwitchTAVMode sensor("Tav_genreq", "NSM_NVSwitch", tavIntf, assocIntf);

    auto request = sensor.genRequestMsg(12, NSM_INSTANCE_MAX + 1);
    EXPECT_FALSE(request.has_value());
}

TEST_F(NsmSwitchFactoryBranchTest, TAVMode_HandleResponse_AllModes)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_all_modes");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_all_modes");
    NsmSwitchTAVMode sensor("Tav_modes", "NSM_NVSwitch", tavIntf, assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            TAV_MODE_DATA_SIZE * 2,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = NSM_TAV_MODE_ENABLED;
    uint8_t pendingMode = NSM_TAV_MODE_DISABLED;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, TAV_MODE_DATA_SIZE,
        &pendingMode, TAV_MODE_DATA_SIZE, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_EQ(tavIntf->currentMode(), TAVMode::Enabled);
    EXPECT_EQ(tavIntf->pendingMode(), TAVMode::Disabled);
}

TEST_F(NsmSwitchFactoryBranchTest,
       TAVMode_HandleResponse_DefaultWirePassedThrough)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_default_wire");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_default_wire");
    NsmSwitchTAVMode sensor("Tav_defwire", "NSM_NVSwitch", tavIntf, assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            TAV_MODE_DATA_SIZE * 2,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = NSM_TAV_MODE_DEFAULT;
    uint8_t pendingMode = NSM_TAV_MODE_DEFAULT;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, TAV_MODE_DATA_SIZE,
        &pendingMode, TAV_MODE_DATA_SIZE, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    // nsmd never resolves Default -- it publishes the wire value as-is and
    // leaves resolution to the device / to bmcweb's not-yet-resolved
    // handling (skip on Settings, error on the active resource).
    EXPECT_EQ(tavIntf->currentMode(), TAVMode::Default);
    EXPECT_EQ(tavIntf->pendingMode(), TAVMode::Default);
}

TEST_F(NsmSwitchFactoryBranchTest, TAVMode_HandleResponse_InvalidMode)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_invalid_mode");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_invalid_mode");
    NsmSwitchTAVMode sensor("Tav_invalid", "NSM_NVSwitch", tavIntf, assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            TAV_MODE_DATA_SIZE,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = 99;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, TAV_MODE_DATA_SIZE, nullptr, 0,
        response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_ERROR_DATA);
}

TEST_F(NsmSwitchFactoryBranchTest, SetTAVMode_NotConfigurable_NotAllowed)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_not_cfg");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_not_cfg");
    tavIntf->isModeConfigurable(false);
    NsmSwitchTAVMode sensor("Tav_nocfg", "NSM_NVSwitch", tavIntf, assocIntf);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        TAVModeServer::convertTAVModeValueToString(TAVMode::Default);

    EXPECT_THROW_COROUTINE(
        sensor.setTAVMode(value, &status, nvswitch),
        sdbusplus::error::xyz::openbmc_project::common::NotAllowed);
    EXPECT_EQ(status, AsyncOperationStatusType::Unavailable);
}

TEST_F(NsmSwitchFactoryBranchTest, SetTAVMode_Default_Success)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_set_default");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_set_default");
    // The factory publishes IsModeConfigurable true; the PDI default is false.
    tavIntf->isModeConfigurable(true);
    NsmSwitchTAVMode sensor("Tav_setdef", "NSM_NVSwitch", tavIntf, assocIntf);

    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    AsyncSetOperationValueType value =
        TAVModeServer::convertTAVModeValueToString(TAVMode::Default);

    std::vector<uint8_t> responseData(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_resp), 0);
    auto* responseMsg = reinterpret_cast<nsm_msg*>(responseData.data());
    encode_set_device_mode_settings_v2_resp(0, NSM_SUCCESS, ERR_NULL,
                                            responseMsg);

    EXPECT_CALL(*nvswitch, postPatchIO(_, _, _, _))
        .WillOnce(mockPostPatchIO(responseData));

    sensor.setTAVMode(value, &status, nvswitch);

    EXPECT_EQ(status, AsyncOperationStatusType::Success);
    // A reset-to-default request publishes Default on PendingMode -- it is
    // genuinely pending until the device reports a resolved value on a
    // later poll; nsmd does not guess Enabled.
    EXPECT_EQ(tavIntf->pendingMode(), TAVMode::Default);
}

// ============================================================================
// createNsmSwitchDI gate: SupportTAVMode true/false
// ============================================================================

static size_t countTAVModeSensors(const std::shared_ptr<MockNsmDevice>& dev)
{
    size_t count = 0;
    for (const auto& sensor : dev->roundRobinSensors)
    {
        if (std::dynamic_pointer_cast<NsmSwitchTAVMode>(sensor))
        {
            ++count;
        }
    }
    return count;
}

TEST_F(NsmSwitchFactoryBranchTest, Factory_NVSwitch_SupportTAVModeTrue)
{
    const std::string path = inventoryPath + "nvs_tav_true";
    setupBaseProperties(path, {{"Type", std::string("NSM_NVSwitch")},
                               {"SupportL1PredictionMode", bool(false)},
                               {"SupportTAVMode", bool(true)}});

    ASSERT_EQ(countTAVModeSensors(nvswitch), 0u);
    createNsmSwitchDI(mockManager, baseIntf, path);
    EXPECT_EQ(countTAVModeSensors(nvswitch), 1u);
}

TEST_F(NsmSwitchFactoryBranchTest, Factory_NVSwitch_SupportTAVModeFalse)
{
    const std::string path = inventoryPath + "nvs_tav_false";
    setupBaseProperties(path, {{"Type", std::string("NSM_NVSwitch")},
                               {"SupportL1PredictionMode", bool(false)},
                               {"SupportTAVMode", bool(false)}});

    const size_t before = nvswitch->roundRobinSensors.size();
    createNsmSwitchDI(mockManager, baseIntf, path);
    // Gate closed for TAV mode, other NVSwitch sensors still created.
    EXPECT_EQ(countTAVModeSensors(nvswitch), 0u);
    EXPECT_GT(nvswitch->roundRobinSensors.size(), before);
}

TEST_F(NsmSwitchFactoryBranchTest, Factory_NVSwitch_SupportTAVModeAbsent)
{
    const std::string path = inventoryPath + "nvs_tav_absent";
    // SupportTAVMode omitted entirely from the base properties.
    setupBaseProperties(path, {{"Type", std::string("NSM_NVSwitch")},
                               {"SupportL1PredictionMode", bool(false)}});

    const size_t before = nvswitch->roundRobinSensors.size();
    createNsmSwitchDI(mockManager, baseIntf, path);
    EXPECT_EQ(countTAVModeSensors(nvswitch), 0u);
    EXPECT_GT(nvswitch->roundRobinSensors.size(), before);
}

TEST_F(NsmSwitchFactoryBranchTest, TAVMode_HandleResponse_NoPendingSyncsPending)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_no_pending");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_no_pending");
    // Stale pending from a prior write / factory seed.
    tavIntf->pendingMode(TAVMode::Disabled);
    NsmSwitchTAVMode sensor("Tav_nopending", "NSM_NVSwitch", tavIntf,
                            assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) +
            TAV_MODE_DATA_SIZE,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    uint8_t currentMode = NSM_TAV_MODE_ENABLED;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, &currentMode, TAV_MODE_DATA_SIZE, nullptr, 0,
        response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    EXPECT_EQ(tavIntf->currentMode(), TAVMode::Enabled);
    EXPECT_EQ(tavIntf->pendingMode(), TAVMode::Enabled);
}

TEST_F(NsmSwitchFactoryBranchTest, TAVMode_HandleResponse_BadLength)
{
    static auto& testBus = utils::DBusHandler::getBus();
    auto tavIntf = std::make_shared<TAVModeIntf>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_bad_len");
    auto assocIntf = std::make_shared<AssociationDefinitionsInft>(
        testBus, "/xyz/openbmc_project/inventory/fabr/tav_bad_len");
    NsmSwitchTAVMode sensor("Tav_badlen", "NSM_NVSwitch", tavIntf, assocIntf);

    std::vector<uint8_t> responseMsg(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_device_mode_settings_v2_resp) + 4,
        0);
    auto response = reinterpret_cast<nsm_msg*>(responseMsg.data());

    // Two source bytes so the encoder stays in bounds while still emitting a
    // 2-byte current payload, which is malformed for enum8 index 20.
    uint8_t currentMode[2] = {NSM_TAV_MODE_ENABLED, 0};
    uint8_t pendingMode = NSM_TAV_MODE_DISABLED;
    auto rc = encode_get_device_mode_settings_v2_resp(
        0, NSM_SUCCESS, ERR_NULL, currentMode, uint16_t(sizeof(currentMode)),
        &pendingMode, TAV_MODE_DATA_SIZE, response);
    ASSERT_EQ(rc, NSM_SW_SUCCESS);

    rc = sensor.handleResponseMsg(response, responseMsg.size());
    EXPECT_EQ(rc, NSM_SW_ERROR_LENGTH);
}

// ============================================================================
// NVSwitchAssociations feature: the switch gets fabrics/all_switches to the
// fabric it is on, next to parent_chassis and bridged_switch
// ============================================================================

namespace
{
features::DeviceContext makeSwitchDev(std::shared_ptr<NsmDevice> device)
{
    features::DeviceContext dev;
    dev.name = "HGX_NVSwitch_0";
    dev.kind = "nvswitch";
    dev.platformPrefix = "HGX_";
    dev.device = std::move(device);
    return dev;
}

dbus::PropertyMap switchAssociationParams()
{
    return {{"Name", std::string("NVSwitch_0")},
            {"FabricName", std::string("HGX_NVLinkFabric_0")},
            {"ParentChassisAssociationPaths",
             std::vector<std::string>{"chassis/HGX_NVSwitch_0"}},
            {"BridgingSwitchAssociationPath",
             std::string("chassis/HGX_NVSwitch_SMA_0")}};
}

std::vector<utils::Association>
    switchAssociations(const std::shared_ptr<MockNsmDevice>& device)
{
    for (const auto& sensor : device->staticSensors)
    {
        auto object = std::dynamic_pointer_cast<
            NsmInterfaceProvider<AssociationDefinitionsInft>>(sensor);
        if (object)
        {
            std::vector<utils::Association> out;
            for (const auto& [forward, backward, target] :
                 object->invoke(pdiMethod(associations)))
            {
                out.push_back({forward, backward, target});
            }
            return out;
        }
    }
    return {};
}
} // namespace

TEST_F(NsmSwitchFactoryBranchTest, NVSwitchAssociations_FabricLinked)
{
    auto params = switchAssociationParams();
    params["FabricAssociationPaths"] =
        std::vector<std::string>{"fabrics/HGX_NVLinkFabric_0"};

    auto rc = features::createNVSwitchAssociationsFeature(
        mockManager, makeSwitchDev(nvswitch), params);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);

    auto associations = switchAssociations(nvswitch);
    ASSERT_EQ(associations.size(), 3u);
    EXPECT_EQ(associations[2].forward, "fabrics");
    EXPECT_EQ(associations[2].backward, "all_switches");
    EXPECT_EQ(associations[2].absolutePath,
              "/xyz/openbmc_project/inventory/system/fabrics/"
              "HGX_NVLinkFabric_0");
}

TEST_F(NsmSwitchFactoryBranchTest, NVSwitchAssociations_EmptyFabricLeftOut)
{
    auto params = switchAssociationParams();
    params["FabricAssociationPaths"] = std::vector<std::string>{""};

    auto rc = features::createNVSwitchAssociationsFeature(
        mockManager, makeSwitchDev(nvswitch), params);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);

    auto associations = switchAssociations(nvswitch);
    ASSERT_EQ(associations.size(), 2u);
    for (const auto& association : associations)
    {
        EXPECT_NE(association.forward, "fabrics");
    }
}

// The device list derives the fabric target from the FabricName variable
TEST(NVSwitchFeatureList, AssociationsLinkFabricFromFabricName)
{
    auto features = features::nvswitchFeatures();
    auto it = std::ranges::find_if(features, [](const auto& feature) {
        return feature.id == "NVSwitchAssociations";
    });
    ASSERT_NE(it, features.end());
    auto param = it->params.find("FabricAssociationPaths");
    ASSERT_NE(param, it->params.end());
    EXPECT_TRUE(param->second.var.empty());
    EXPECT_EQ(std::get<std::vector<std::string>>(param->second.value),
              std::vector<std::string>{"fabrics/{FabricName}"});
}

// The fabric manager links to the fabric it manages from FabricName
TEST(NVSwitchFeatureList, FabricManagerLinksFabricFromFabricName)
{
    auto features = features::nvswitchFeatures();
    auto it = std::ranges::find_if(features, [](const auto& feature) {
        return feature.id == "FabricManager";
    });
    ASSERT_NE(it, features.end());
    auto param = it->params.find("FabricAssociationPaths");
    ASSERT_NE(param, it->params.end());
    EXPECT_EQ(std::get<std::vector<std::string>>(param->second.value),
              std::vector<std::string>{"fabrics/{FabricName}"});
}

// Every NVSwitch runs the feature on the same manager object; the first one
// publishes manager/fabric, later ones (same or different fabric) must not
// register a second association interface on that object
TEST_F(NsmSwitchFactoryBranchTest, FabricManager_TwoSwitchesShareManager)
{
    dbus::PropertyMap params{
        {"Name", std::string("HGX_FabricManager_AssocTest")},
        {"SwitchName", std::string("NVSwitch_0")},
        {"FabricName", std::string("HGX_NVLinkFabric_0")},
        {"FabricAssociationPaths",
         std::vector<std::string>{"fabrics/HGX_NVLinkFabric_0"}},
        {"Description", std::string("FM")}};

    auto rc = features::createFabricManagerFeature(
        mockManager, makeSwitchDev(nvswitch), params);
    EXPECT_EQ(rc.data(), NSM_SUCCESS);

    params["SwitchName"] = std::string("NVSwitch_1");
    EXPECT_NO_THROW(rc = features::createFabricManagerFeature(
                        mockManager, makeSwitchDev(nvswitch), params));
    EXPECT_EQ(rc.data(), NSM_SUCCESS);

    params["SwitchName"] = std::string("NVSwitch_2");
    params["FabricAssociationPaths"] =
        std::vector<std::string>{"fabrics/Other_Fabric"};
    EXPECT_NO_THROW(rc = features::createFabricManagerFeature(
                        mockManager, makeSwitchDev(nvswitch), params));
    EXPECT_EQ(rc.data(), NSM_SUCCESS);
}
