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

/** @brief Features of an NVLink management NIC (HGX-R FNM), in creation order
 *
 *  A ConnectX-9 device behind the baseboard SMA that exposes the NVLink
 *  management ports; the PCIe fabric of the other ConnectX kinds does not
 *  apply.
 */
inline FeatureList nvlinkMgmtNicFeatures()
{
    using namespace std::string_literals;

    FeatureList features;

    // NVLink management NIC chassis, on chassis/<device>
    features.push_back({.id = "NVLinkMgmtNicChassis",
                        .create = createNVLinkMgmtNicChassisFeature,
                        .params = {{"Name", "{device}"s}}});
    features.push_back(
        {.id = "NVLinkMgmtNicChassisAttributes",
         .create = createNVLinkMgmtNicChassisAttributesFeature,
         .params = {
             {"Name", "{device}"s},
             {"ChassisType",
              "xyz.openbmc_project.Inventory.Item.Chassis.ChassisType.Component"s},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s},
             {"LocationCode", optVar<std::string>("{LocationCode}")},
             {"LocationContext", optVar<std::string>("{LocationContext}")}}});
    // ContainedBy the chassis the NIC sits on; bridged_chassis /
    // bridging_chassis to the SMA bridging this device
    features.push_back(
        {.id = "ChassisAssociations",
         .create = createChassisAssociationsFeature,
         .params = {{"Name", "{device}"s},
                    {"ParentChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}},
                    {"BridgingChassisAssociationPath",
                     optVar<std::string>("{BridgeName}")}}});
    // Assembly with its attributes, on chassis/<device>/Assembly<N>
    features.push_back(
        {.id = "NVLinkMgmtNicChassisAssembly",
         .create = createNVLinkMgmtNicChassisAssemblyFeature,
         .params = {
             {"Name", "NVLinkManagementNIC Board Assembly"s},
             {"PhysicalContext",
              "xyz.openbmc_project.Inventory.Decorator.Area.PhysicalContextType.Board"s},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s}}});
    // Network adapter, on chassis/<device>/NetworkAdapters/<Name>; no mode
    // objects, the device has no device modes. The NVSwitch management ports
    // in the NIC's NVLink topology entry get associated_pcie_bridge back to it
    features.push_back(
        {.id = "NetworkAdapter",
         .create = createNetworkAdapterFeature,
         .params = {{"Name", var<std::string>("{NetworkAdapterName}")},
                    {"ParentChassisAssociationPaths",
                     std::vector<std::string>{"chassis/{device}"}},
                    {"TopologyLinkInterface", "NVLinkLinks"s}}});
    // NVLink management ports, on <adapter>/Ports/NVLinkManagement_<i>; links
    // to the NVSwitch management ports come from the NIC's NVLink topology
    // entry
    features.push_back(
        {.id = "NVLinkManagementPort",
         .create = createNVLinkFeature,
         .params = {
             {"Name", "NVLinkManagement"s},
             {"ParentObjPath",
              "/xyz/openbmc_project/inventory/system/chassis/{device}/NetworkAdapters/{NetworkAdapterName}"s},
             {"Priority", false},
             {"Count", u64(2)},
             {"TopologyLinkInterface", "NVLinkLinks"s},
             {"PeerDeviceAssociation",
              std::vector<std::string>{"associated_switch", "connected_port"}},
             {"PeerPortAssociation",
              std::vector<std::string>{"switch_port", "pcie_bridge_port"}}}});
    // PCIe upstream port, on <adapter>/Ports/PCIe_0: Item.Port, Health,
    // PortState (static), PortInfo/PortWidth (link speed and width polled),
    // PCIeECC (error counters polled); parent_device to the adapter. An empty
    // value leaves out only its interface or property (e.g. Health "" gives
    // no Health interface)
    features.push_back(
        {.id = "PCIePort",
         .create = createPCIePortFeature,
         .params = {
             {"Name", "PCIe_0"s},
             {"ParentObjPath",
              "/xyz/openbmc_project/inventory/system/chassis/{device}/NetworkAdapters/{NetworkAdapterName}"s},
             {"Health",
              "xyz.openbmc_project.State.Decorator.Health.HealthType.OK"s},
             {"PortType",
              "xyz.openbmc_project.Inventory.Decorator.PortInfo.PortType.UpstreamPort"s},
             {"PortProtocol",
              "xyz.openbmc_project.Inventory.Decorator.PortInfo.PortProtocol.PCIe"s},
             {"LinkState",
              "xyz.openbmc_project.Inventory.Decorator.PortState.LinkStates.Enabled"s},
             {"LinkStatus",
              "xyz.openbmc_project.Inventory.Decorator.PortState.LinkStatusType.LinkUp"s},
             {"ParentDeviceAssociationPaths",
              std::vector<std::string>{
                  "chassis/{device}/NetworkAdapters/{NetworkAdapterName}"}}}});
    // Driver software inventory, on software/<name>
    features.push_back(
        {.id = "NVLinkManagementSWInventory",
         .create = createNVLinkManagementSWInventoryFeature,
         .params = {
             {"Name", "{platformPrefix}Driver_{deviceBase}"s},
             {"Manufacturer", "NVIDIA"s},
             {"InventoryAssociationPaths",
              std::vector<std::string>{
                  "chassis/{device}/NetworkAdapters/{NetworkAdapterName}"}},
             {"SoftwareVersionAssociationsEnabled", true}}});
    // PCIe device objects, all on chassis/<device>/PCIeDevices/<deviceBase>
    features.push_back({.id = "ChassisPCIeDeviceUUID",
                        .create = createChassisPCIeDeviceUUIDFeature,
                        .params = {{"Name", "{deviceBase}"s}}});
    features.push_back(
        {.id = "ChassisPCIeDeviceAssociations",
         .create = createChassisPCIeDeviceAssociationsFeature,
         .params = {{"Name", "{deviceBase}"s},
                    {"ChassisAssociationPaths",
                     std::vector<std::string>{"chassis/{device}"}}}});
    features.push_back({.id = "ChassisPCIeDeviceAsset",
                        .create = createChassisPCIeDeviceAssetFeature,
                        .params = {{"Name", "{deviceBase}"s}}});
    features.push_back({.id = "ChassisPCIeDeviceHealth",
                        .create = createChassisPCIeDeviceHealthFeature,
                        .params = {{"Name", "{deviceBase}"s}}});
    // PCIe device
    features.push_back(
        {.id = "ChassisPCIeDeviceMultiPortPCIeDevice",
         .create = createChassisPCIeDeviceMultiPortPCIeDeviceFeature,
         .params = {{"Name", "{deviceBase}"s}}});

#ifdef ENABLE_DEBUG_TOKEN
    features.push_back(
        {.id = "DebugToken",
         .create = createDebugTokenFeature,
         .params = {{"ChassisName", "{device}"s},
                    {"DebugTokenType", std::vector<std::string>{"NIC"}}}});
#endif

    // IRoT chassis with its slots; one array per slot field, element i is
    // slot i + 1
    features.push_back(
        {.id = "RoT",
         .create = createRoTFeature,
         .params = {
             {"Name", "{platformPrefix}IRoT_{deviceBase}"s},
             {"SlotChassisName",
              std::vector<std::string>{"{device}", "{device}"}},
             {"SlotFirmwareType", std::vector<std::string>{"AP", "AP"}},
             {"SlotType", std::vector<std::string>{"Active", "InActive"}},
             {"SlotComponentClassification", std::vector<uint64_t>{10, 10}},
             {"SlotComponentIdentifier", std::vector<uint64_t>{1, 1}},
             {"SlotComponentIndex", std::vector<uint64_t>{0, 0}},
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
         .params = {
             {"Name", "{platformPrefix}IRoT_{deviceBase}"s},
             {"ParentChassisAssociationPaths",
              std::vector<std::string>{"chassis/{device}"}},
             {"RoTInventoryAssociationPaths",
              std::vector<std::string>{
                  "chassis/{device}/NetworkAdapters/{NetworkAdapterName}"}},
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
