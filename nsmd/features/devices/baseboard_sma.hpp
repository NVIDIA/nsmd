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

#pragma once

#include "common/globals.hpp"
#include "features/creators.hpp"
#include "features/feature.hpp"

#include <string>
#include <vector>

namespace nsm::features
{

/** @brief Features of a Baseboard SMA (MCTP bridge), in creation order */
inline FeatureList baseboardSmaFeatures()
{
    using namespace std::string_literals;

    FeatureList features;

    // Chassis: Common.UUID and MCTP.UUID
    features.push_back({.id = "Chassis",
                        .create = createChassisFeature,
                        .params = {{"Name", "{device}"s}}});
    // ContainedBy the chassis the SMA sits on; Contains its IRoT comes from
    // IRoTAssociations
    features.push_back(
        {.id = "ChassisAssociations",
         .create = createChassisAssociationsFeature,
         .params = {{"Name", "{device}"s},
                    {"ParentChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}}}});

    // Chassis attributes; SKU and Health are always created
    features.push_back(
        {.id = "ChassisAttributes",
         .create = createChassisAttributesFeature,
         .params = {
             {"Name", "{device}"s},
             {"AssetInformationAvailable", true},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s},
             {"ChassisType",
              "xyz.openbmc_project.Inventory.Item.Chassis.ChassisType.Component"s},
             {"ResetMetricsSupported", true},
             {"ErrorInjectionSupported", true},
             {"DeviceDiagnosticsSupported", true},
             {"SoCPowerSmoothingSupported", true}}});

    features.push_back(
        {.id = "Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{device}_Temp_0"s},
                    {"SensorId", u64(17)},
                    {"PhysicalContext", "Backplane"s},
                    {"Description", "Internal Chassis SMA temperature values"s},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"chassis/{device}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperFatal", 100.0}}});

    // Sensors of the chassis the SMA sits on
    features.push_back(
        {.id = "PCB_0_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_PCB_0_Temp_0"s},
                    {"SensorId", u64(144)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 125.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(144)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "PCB_1_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_PCB_1_Temp_0"s},
                    {"SensorId", u64(145)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 125.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(145)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "PCB_2_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_PCB_2_Temp_0"s},
                    {"SensorId", u64(146)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 125.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(146)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "PCB_3_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_PCB_3_Temp_0"s},
                    {"SensorId", u64(147)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 125.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(147)},
                    {"UpperCriticalPeriodicUpdate", false}}});

    // Total GPU power: the sum of the GPU Power_0 readings; the GPUs add the
    // total_power links
    features.push_back(
        {.id = "TotalGpuPower",
         .create = createNumericCompositeSensorFeature,
         .params = {{"Name", totalGpuPowerSensorPath.filename().string()},
                    {"SensorType", "power"s},
                    {"ChassisName", "{parentChassisName}"s},
                    {"PhysicalContext", "GPU"s},
                    {"Implementation", "Synthesized"s}}});
    // Power cap of the total GPU power, on the chassis the SMA sits on
    features.push_back(
        {.id = "ControlTotalGpuPower",
         .create = createPowerControlFeature,
         .params = {
             {"Name", totalGpuPowerControlPath.filename().string()},
             {"PhysicalContext", "GPU"s},
             {"SensorAssociationPaths",
              std::vector<std::string>{
                  "power/" + totalGpuPowerSensorPath.filename().string()}},
             {"ChassisAssociationPaths",
              std::vector<std::string>{"{parentChassis}"}},
             {"PrimaryChassisAssociationPaths",
              std::vector<std::string>{"{parentChassis}"}}}});
    // Total HSC power: the sum of the HSC and HSCC Power_0 readings; the
    // members add the total_power links
    features.push_back(
        {.id = "TotalHscPower",
         .create = createNumericCompositeSensorFeature,
         .params = {{"Name", "{parentChassisName}_TotalHSC_Power_0"s},
                    {"SensorType", "power"s},
                    {"ChassisName", "{parentChassisName}"s},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"Implementation", "Synthesized"s}}});

    features.push_back(
        {.id = "HSC_0_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_HSC_0_Temp_0"s},
                    {"SensorId", u64(192)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 256.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(192)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "HSC_1_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_HSC_1_Temp_0"s},
                    {"SensorId", u64(193)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 256.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(193)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "HSC_2_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_HSC_2_Temp_0"s},
                    {"SensorId", u64(194)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 256.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(194)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "HSC_3_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_HSC_3_Temp_0"s},
                    {"SensorId", u64(195)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 256.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(195)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "StandbyHSC_0_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_StandbyHSC_0_Temp_0"s},
                    {"SensorId", u64(196)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 256.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(196)},
                    {"UpperCriticalPeriodicUpdate", false}}});

    features.push_back(
        {.id = "HSC_0_Power_0",
         .create = createPowerFeature,
         .params = {{"Name", "{parentChassisName}_HSC_0_Power_0"s},
                    {"SensorId", u64(128)},
                    {"AveragingInterval", u64(0)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 2072.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"CompositeSensorPaths",
                     std::vector<std::string>{
                         "power/{parentChassisName}_TotalHSC_Power_0"}}}});
    features.push_back(
        {.id = "HSC_1_Power_0",
         .create = createPowerFeature,
         .params = {{"Name", "{parentChassisName}_HSC_1_Power_0"s},
                    {"SensorId", u64(129)},
                    {"AveragingInterval", u64(0)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 2072.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"CompositeSensorPaths",
                     std::vector<std::string>{
                         "power/{parentChassisName}_TotalHSC_Power_0"}}}});
    features.push_back(
        {.id = "HSC_2_Power_0",
         .create = createPowerFeature,
         .params = {{"Name", "{parentChassisName}_HSC_2_Power_0"s},
                    {"SensorId", u64(130)},
                    {"AveragingInterval", u64(0)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 2072.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"CompositeSensorPaths",
                     std::vector<std::string>{
                         "power/{parentChassisName}_TotalHSC_Power_0"}}}});
    features.push_back(
        {.id = "HSC_3_Power_0",
         .create = createPowerFeature,
         .params = {{"Name", "{parentChassisName}_HSC_3_Power_0"s},
                    {"SensorId", u64(131)},
                    {"AveragingInterval", u64(0)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 2072.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"CompositeSensorPaths",
                     std::vector<std::string>{
                         "power/{parentChassisName}_TotalHSC_Power_0"}}}});
    features.push_back(
        {.id = "StandbyHSC_0_Power_0",
         .create = createPowerFeature,
         .params = {{"Name", "{parentChassisName}_StandbyHSC_0_Power_0"s},
                    {"SensorId", u64(138)},
                    {"AveragingInterval", u64(0)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 2072.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"CompositeSensorPaths",
                     std::vector<std::string>{
                         "power/{parentChassisName}_TotalHSC_Power_0"}}}});

    // Power supplies of the chassis the SMA sits on, with their sensors
    features.push_back(
        {.id = "HSC_0_PowerSupply",
         .create = createPowerSupplyFeature,
         .params = {
             {"Name", "HSC_0"s},
             {"PowerSupplyType",
              "com.nvidia.PowerSupply.PowerSupplyInfo.PowerSupplyTypes.DCRegulator"s},
             {"PoweredChassisAssociationPaths",
              std::vector<std::string>{"{parentChassis}"}},
             {"SensorAssociationPaths",
              std::vector<std::string>{
                  "temperature/{parentChassisName}_HSC_0_Temp_0",
                  "power/{parentChassisName}_HSC_0_Power_0"}}}});
    features.push_back(
        {.id = "StandbyHSC_0_PowerSupply",
         .create = createPowerSupplyFeature,
         .params = {
             {"Name", "StandbyHSC_0"s},
             {"PowerSupplyType",
              "com.nvidia.PowerSupply.PowerSupplyInfo.PowerSupplyTypes.DCRegulator"s},
             {"PoweredChassisAssociationPaths",
              std::vector<std::string>{"{parentChassis}"}},
             {"SensorAssociationPaths",
              std::vector<std::string>{
                  "temperature/{parentChassisName}_StandbyHSC_0_Temp_0",
                  "power/{parentChassisName}_StandbyHSC_0_Power_0"}}}});

    features.push_back(
        {.id = "HSCC_0_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_HSCC_0_Temp_0"s},
                    {"SensorId", u64(168)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 256.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(168)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "HSCC_1_Temp_0",
         .create = createTempFeature,
         .params = {{"Name", "{parentChassisName}_HSCC_1_Temp_0"s},
                    {"SensorId", u64(169)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 256.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"ThresholdsEnabled", true},
                    {"UpperCriticalParameterId", u64(169)},
                    {"UpperCriticalPeriodicUpdate", false}}});
    features.push_back(
        {.id = "HSCC_0_Power_0",
         .create = createPowerFeature,
         .params = {{"Name", "{parentChassisName}_HSCC_0_Power_0"s},
                    {"SensorId", u64(192)},
                    {"AveragingInterval", u64(0)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 2072.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"CompositeSensorPaths",
                     std::vector<std::string>{
                         "power/{parentChassisName}_TotalHSC_Power_0"}}}});
    features.push_back(
        {.id = "HSCC_1_Power_0",
         .create = createPowerFeature,
         .params = {{"Name", "{parentChassisName}_HSCC_1_Power_0"s},
                    {"SensorId", u64(193)},
                    {"AveragingInterval", u64(0)},
                    {"PhysicalContext", "GPUSubsystem"s},
                    {"MaxAllowableOperatingValue", 2072.0},
                    {"Aggregated", true},
                    {"Priority", true},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"CompositeSensorPaths",
                     std::vector<std::string>{
                         "power/{parentChassisName}_TotalHSC_Power_0"}}}});

    // Leak detection; polled through the SMA, published under
    // chassis/<LeakDetectorChassis>
    features.push_back(
        {.id = "LeakDetection",
         .create = createLeakDetectionFeature,
         .params = {
             {"Name", "{LeakDetectorChassis}_LeakDetection"s},
             {"ChassisName", var<std::string>("{LeakDetectorChassis}")},
             {"SensorIdMap", std::vector<uint64_t>{0, 1}},
             {"SensorNameMap",
              std::vector<std::string>{"{LeakDetectorChassis}_LeakDetector_0",
                                       "{LeakDetectorChassis}_LeakDetector_1"}},
             {"PhysicalContextMap", std::vector<std::string>{"Board", "Board"}},
             {"MinThresholdsmV", std::vector<uint64_t>{165, 165}},
             {"CriticalThresholdsmV", std::vector<uint64_t>{1650, 1650}},
             {"MaxThresholdsmV", std::vector<uint64_t>{1815, 1815}}}});

    // IRoT chassis with its slots; one array per slot field, element i is
    // slot i + 1
    features.push_back(
        {.id = "RoT",
         .create = createRoTFeature,
         .params = {
             {"Name", "{platformPrefix}IRoT_{deviceBase}"s},
             {"ImageCopyEnabled", true},
             {"ImageCopyStateEnabled", true},
             {"SlotChassisName",
              std::vector<std::string>{"{deviceBase}", "{deviceBase}",
                                       "CPLD_{instance}"}},
             {"SlotFirmwareType", std::vector<std::string>{"AP", "AP", "AP"}},
             {"SlotType",
              std::vector<std::string>{"Active", "InActive", "Active"}},
             {"SlotComponentClassification", std::vector<uint64_t>{10, 10, 10}},
             {"SlotComponentIdentifier",
              std::vector<uint64_t>{65282, 65282, 65283}},
             {"SlotComponentIndex", std::vector<uint64_t>{0, 0, 0}},
             {"SlotReportSkuWithNsm", std::vector<uint64_t>{1, 0, 1}},
             {"SlotSkuInventoryPath",
              std::vector<std::string>{
                  "chassis/{device}", "",
                  "component/{platformPrefix}CPLD_{instance}"}},
             {"SlotSoftwareName", std::vector<std::string>{
                                      "{platformPrefix}FW_{deviceBase}",
                                      "{platformPrefix}FW_{deviceBase}",
                                      "{platformPrefix}FW_CPLD_{instance}"}}}});

    // IRoT responder objects, all on chassis/<platformPrefix>IRoT_<deviceBase>
    // UUID object; its update adds SPDMResponder once the device UUID is read
    features.push_back(
        {.id = "IRoTSPDMResponder",
         .create = createIRoTSPDMResponderFeature,
         .params = {{"Name", "{platformPrefix}IRoT_{deviceBase}"s}}});
    features.push_back(
        {.id = "IRoTAssociations",
         .create = createIRoTAssociationsFeature,
         .params = {{"Name", "{platformPrefix}IRoT_{deviceBase}"s},
                    {"ParentChassisAssociationPaths",
                     std::vector<std::string>{"chassis/{device}"}},
                    {"RoTInventoryAssociationPaths",
                     std::vector<std::string>{"chassis/{device}"}},
                    {"InventoryChassisAssociationPaths",
                     std::vector<std::string>{"chassis/{device}"}}}});
    features.push_back(
        {.id = "IRoTAsset",
         .create = createIRoTAssetFeature,
         .params = {{"Name", "{platformPrefix}IRoT_{deviceBase}"s},
                    {"AssetName", "{device} IRoT"s}}});
    features.push_back(
        {.id = "IRoTHealth",
         .create = createIRoTHealthFeature,
         .params = {{"Name", "{platformPrefix}IRoT_{deviceBase}"s}}});
    features.push_back(
        {.id = "IRoTLocationType",
         .create = createIRoTLocationTypeFeature,
         .params = {
             {"Name", "{platformPrefix}IRoT_{deviceBase}"s},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s}}});
    features.push_back(
        {.id = "IRoTChassisType",
         .create = createIRoTChassisTypeFeature,
         .params = {
             {"Name", "{platformPrefix}IRoT_{deviceBase}"s},
             {"ChassisType",
              "xyz.openbmc_project.Inventory.Item.Chassis.ChassisType.Component"s}}});

#ifdef ENABLE_DEBUG_TOKEN
    features.push_back(
        {.id = "DebugToken",
         .create = createDebugTokenFeature,
         .params = {{"ChassisName", "{platformPrefix}IRoT_{deviceBase}"s},
                    {"DebugTokenType", std::vector<std::string>{"Unified"}},
                    {"DebugTokenDeviceType", "SMA"s}}});
#endif

    // Firmware component type: no nsmd consumer found, placeholder
    features.push_back({.id = "FWComponentType",
                        .create = createFWComponentTypeFeature,
                        .params = {{"Name", "AP"s}, {"ComponentType", "AP"s}}});

    return features;
}

} // namespace nsm::features
