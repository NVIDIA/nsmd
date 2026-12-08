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

#include "features/creators.hpp"
#include "features/feature.hpp"

#include <string>

namespace nsm::features
{

/** @brief Features of an NVSwitch SMA (MCTP bridge of the NVSwitches), in
 *  creation order
 */
inline FeatureList nvswitchSmaFeatures()
{
    using namespace std::string_literals;

    FeatureList features;

    // Chassis: Common.UUID and MCTP.UUID
    features.push_back({.id = "Chassis",
                        .create = createChassisFeature,
                        .params = {{"Name", "{device}"s}}});
    // ContainedBy the chassis the SMA sits on; Contains its IRoT comes from
    // IRoTAssociations and the bridging_switch links from the NVSwitch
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
             {"DeviceDiagnosticsSupported", true}}});

    features.push_back(
        {.id = "Temp_0",
         .create = createTempFeature,
         .params = {
             {"Name", "{device}_Temp_0"s},
             {"SensorId", u64(17)},
             {"PhysicalContext", "Backplane"s},
             {"Description", "Internal NVSwitch SMA temperature values"s},
             {"Aggregated", true},
             {"Priority", true},
             {"ChassisAssociationPaths",
              std::vector<std::string>{"chassis/{device}"}},
             {"ThresholdsEnabled", true},
             {"UpperFatal", 100.0}}});

    // MGMT leak detection, polled through the SMA, published under
    // chassis/<ChassisName>; off unless the platform enables it
    features.push_back(
        {.id = "LeakDetection",
         .enabled = false,
         .create = createLeakDetectionFeature,
         .params = {
             {"Name", "MGMT_LeakDetector_0"s},
             {"ChassisName", "Chassis_0"s},
             {"SensorIdMap", std::vector<uint64_t>{4}},
             {"SensorNameMap", std::vector<std::string>{"MGMT_LeakDetector_0"}},
             {"MinValue", 0.0},
             {"MaxValue", 3.3},
             {"MinThresholdsmV", std::vector<uint64_t>{165}},
             {"CriticalThresholdsmV", std::vector<uint64_t>{800}},
             {"MaxThresholdsmV", std::vector<uint64_t>{1850}}}});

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
              std::vector<std::string>{"{deviceBase}", "{deviceBase}"}},
             {"SlotFirmwareType", std::vector<std::string>{"AP", "AP"}},
             {"SlotType", std::vector<std::string>{"Active", "InActive"}},
             {"SlotComponentClassification", std::vector<uint64_t>{10, 10}},
             {"SlotComponentIdentifier", std::vector<uint64_t>{65282, 65282}},
             {"SlotComponentIndex", std::vector<uint64_t>{0, 0}},
             {"SlotReportSkuWithNsm", std::vector<uint64_t>{1, 0}},
             // Only the active slot reports its SKU on the SMA chassis; the
             // inactive slot has no inventory_SKU association
             {"SlotSkuInventoryPath",
              std::vector<std::string>{"chassis/{device}", ""}},
             {"SlotSoftwareName",
              std::vector<std::string>{"{platformPrefix}FW_{deviceBase}",
                                       "{platformPrefix}FW_{deviceBase}"}}}});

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
