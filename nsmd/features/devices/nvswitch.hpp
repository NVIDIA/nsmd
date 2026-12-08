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

#include <cstdint>
#include <string>
#include <vector>

namespace nsm::features
{

/** @brief Features of a NVSwitch, in creation order */
inline FeatureList nvswitchFeatures()
{
    using namespace std::string_literals;

    FeatureList features;

    // NVSwitch chassis, on chassis/<device>
    features.push_back({.id = "NVSwitchChassis",
                        .create = createNVSwitchChassisFeature,
                        .params = {{"Name", "{device}"s}}});
    features.push_back(
        {.id = "NVSwitchChassisAttributes",
         .create = createNVSwitchChassisAttributesFeature,
         .params = {
             {"Name", "{device}"s},
             {"ChassisType",
              "xyz.openbmc_project.Inventory.Item.Chassis.ChassisType.Component"s},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s},
             {"PrettyNameForChassis", "{deviceBase}"s}}});
    // ContainedBy the chassis the switch sits on (EM ParentChassis); no
    // association when the device has no ParentChassis
    features.push_back(
        {.id = "ChassisAssociations",
         .create = createChassisAssociationsFeature,
         .params = {{"Name", "{device}"s},
                    {"ParentChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}}}});
    // Assembly with its attributes, on chassis/<device>/Assembly<N>
    features.push_back(
        {.id = "NVSwitchChassisAssembly",
         .create = createNVSwitchChassisAssemblyFeature,
         .params = {
             {"Name", "NVSwitch Board Assembly"s},
             {"PhysicalContext",
              "xyz.openbmc_project.Inventory.Decorator.Area.PhysicalContextType.Board"s},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s}}});

    // Switch, on fabrics/<FabricName>/Switches/<deviceBase>; mode objects
    // only for the Support* flags that are set
    features.push_back(
        {.id = "NVSwitch",
         .create = createNVSwitchFeature,
         .params = {{"Name", "{deviceBase}"s},
                    {"FabricName", var<std::string>("{FabricName}")},
                    {"SupportNvSwitchDeviceConfiguration", true},
                    {"SupportPowerCappingMode", true},
                    {"SupportLTXMode", true},
                    {"SupportUPhyMode", true},
                    {"SupportTAVMode", true},
                    {"SupportL1PredictionMode", true},
                    {"SupportPowerProfile", false}}});
    // Switch associations: ContainedBy chassis, bridging SMA, and the fabric
    // the switch is on (fabrics/all_switches), which links the bridge
    // ProtocolBridgeForDevices to the switch
    features.push_back(
        {.id = "NVSwitchAssociations",
         .create = createNVSwitchAssociationsFeature,
         .params = {{"Name", "{deviceBase}"s},
                    {"FabricName", var<std::string>("{FabricName}")},
                    {"ParentChassisAssociationPaths",
                     std::vector<std::string>{"chassis/{device}"}},
                    {"BridgingSwitchAssociationPath",
                     optVar<std::string>("{BridgeName}")},
                    {"FabricAssociationPaths",
                     std::vector<std::string>{"fabrics/{FabricName}"}}}});
    // Switch asset: Manufacturer and model
    features.push_back(
        {.id = "NVSwitchAsset",
         .create = createNVSwitchAssetFeature,
         .params = {{"Name", "{deviceBase}"s},
                    {"FabricName", var<std::string>("{FabricName}")}}});
    // Fabric manager state and its event, on managers/<Name>; the same object
    // for every NVSwitch. The manager gets fabric to the fabric it manages
    // (ManagerForSwitches), the fabric gets fabric_manager back
    features.push_back(
        {.id = "FabricManager",
         .create = createFabricManagerFeature,
         .params = {
             {"Name", "{platformPrefix}FabricManager_0"s},
             {"SwitchName", "{deviceBase}"s},
             {"FabricName", var<std::string>("{FabricName}")},
             {"FabricAssociationPaths",
              std::vector<std::string>{"fabrics/{FabricName}"}},
             {"Description",
              "NVIDIA Fabric Manager (FM) state information reported by a software-based service managing the NVLink fabric"s}}});
    // NVLink fabric with its zones and endpoints, from the EM topology record
    // named FabricName; one object for every NVSwitch, each adds its chassis.
    // No topology record, no fabric object
    features.push_back(
        {.id = "Fabrics",
         .create = createFabricsFeature,
         .params = {
             {"FabricName", var<std::string>("{FabricName}")},
             {"FabricType",
              "xyz.openbmc_project.Inventory.Item.Fabric.FabricType.NVLink"s},
             {"ParentChassisAssociationPaths",
              std::vector<std::string>{"chassis/{device}"}}}});

    // NVLink ports, on <switch>/Ports/<Name>_<i>; port numbers are i + 1. Their
    // links come from the GPU side of the NVLink topology (the mapper adds the
    // reverse), so no topology is read here
    features.push_back(
        {.id = "NVLink",
         .create = createNVLinkFeature,
         .params = {
             {"Name", "NVLink"s},
             {"ParentObjPath",
              "/xyz/openbmc_project/inventory/system/fabrics/{FabricName}/Switches/{deviceBase}"s},
             {"Priority", false},
             {"Count", var<uint64_t>("{NvLinkCount}")}}});
    features.push_back(
        {.id = "InterswitchPort",
         .create = createNVLinkFeature,
         .params =
             {{"Name", "InterswitchPort"s},
              {"ParentObjPath",
               "/xyz/openbmc_project/inventory/system/fabrics/{FabricName}/Switches/{deviceBase}"s},
              {"Priority", false},
              {"Count", var<uint64_t>("{InterswitchPortCount}")},
              // Switch-to-switch links, from this switch's NVLink topology
              // entry (EM has each link on both switches)
              {"TopologyLinkInterface", "NVLinkLinks"s},
              {"PeerDeviceAssociation",
               std::vector<std::string>{"associated_switch", "connected_port"}},
              {"PeerPortAssociation",
               std::vector<std::string>{"switch_port", "switch_port"}}},
         // NSM port numbers differ per switch: set per device in the policy
         .optional = {{"LogicalPortNumberMap", std::vector<uint64_t>{}}}});
    features.push_back(
        {.id = "NVLinkManagementPort",
         .create = createNVLinkFeature,
         .params =
             {{"Name", "NVLinkManagement"s},
              {"ParentObjPath",
               "/xyz/openbmc_project/inventory/system/fabrics/{FabricName}/Switches/{deviceBase}"s},
              {"Priority", false},
              {"Count", var<uint64_t>("{NVLinkManagementPortCount}")}},
         // Links are owned by the management NIC; NSM port numbers differ per
         // switch: set per device in the policy
         .optional = {{"LogicalPortNumberMap", std::vector<uint64_t>{}}}});

    features.push_back({.id = "EventSetting",
                        .create = createEventSettingFeature,
                        .params = {{"Name", "GlobalEventSetting"s},
                                   {"EventGenerationSetting", u64(2)}}});
    features.push_back(
        {.id = "EventConfigNetworkPort",
         .create = createEventConfigFeature,
         .params = {{"Name", "NetworkPortEventSetting"s},
                    {"MessageType", u64(1)},
                    {"SubscribedEventIDs", std::vector<uint64_t>{0}}}});
    features.push_back(
        {.id = "EventConfigDeviceConfigurationRequest",
         .create = createEventConfigFeature,
         .params = {{"Name", "DeviceConfigurationRequestEventSetting"s},
                    {"MessageType", u64(5)},
                    {"SubscribedEventIDs", std::vector<uint64_t>{1}}}});
    features.push_back(
        {.id = "ThresholdEvent",
         .create = createThresholdEventFeature,
         .params = {
             {"Name", "ThresholdEventSetting"s},
             // Only with a fabric: OriginOfCondition is under it
             {"FabricName", var<std::string>("{FabricName}")},
             {"OriginOfCondition",
              "/redfish/v1/Fabrics/{FabricName}/Switches/{deviceBase}"s},
             {"MessageId", "ResourceEvent.1.0.ResourceErrorsDetected"s},
             {"Severity", "Critical"s},
             {"LoggingNamespace", "NVSwitch {instance} Threshold"s},
             {"Resolution",
              "Follow Debug and RAS Guide for NVIDIA Data Center Products (NVOnline: 1109712) for further actions."s},
             {"MessageArgs",
              std::vector<std::string>{"{deviceBase} NVLink_{instance}",
                                       "No Error"}}}});

#ifdef ENABLE_DEBUG_TOKEN
    features.push_back(
        {.id = "DebugToken",
         .create = createDebugTokenFeature,
         .params = {{"ChassisName", "{device}"s},
                    {"DebugTokenType", std::vector<std::string>{"NIC"}}}});
#endif

    // IRoT chassis with its slots; one array per slot field, element i is
    // slot i + 1; no software links
    features.push_back(
        {.id = "RoT",
         .create = createRoTFeature,
         .params = {
             {"Name", "{platformPrefix}IRoT_{deviceBase}"s},
             {"SlotChassisName",
              std::vector<std::string>{"{deviceBase}", "{deviceBase}"}},
             {"SlotFirmwareType", std::vector<std::string>{"AP", "AP"}},
             {"SlotType", std::vector<std::string>{"Active", "InActive"}},
             {"SlotComponentClassification", std::vector<uint64_t>{10, 10}},
             {"SlotComponentIdentifier", std::vector<uint64_t>{49153, 49153}},
             {"SlotComponentIndex", std::vector<uint64_t>{0, 0}},
             {"SlotSoftwareAssociationsEnabled",
              std::vector<uint64_t>{0, 0}}}});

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
                     std::vector<std::string>{
                         "fabrics/{FabricName}/Switches/{deviceBase}"}},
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
        {.id = "IRoTDebugToken",
         .create = createDebugTokenFeature,
         .params = {{"ChassisName", "{platformPrefix}IRoT_{deviceBase}"s},
                    {"DebugTokenType", std::vector<std::string>{"Unified"}},
                    {"DebugTokenDeviceType", "NIC"s}}});
#endif

    // Firmware component type: no nsmd consumer found, placeholder
    features.push_back({.id = "FWComponentType",
                        .create = createFWComponentTypeFeature,
                        .params = {{"Name", "AP"s}, {"ComponentType", "AP"s}}});

    return features;
}

} // namespace nsm::features
