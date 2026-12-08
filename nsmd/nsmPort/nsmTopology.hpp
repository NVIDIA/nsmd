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

#include "common/coroutine.hpp"
#include "utils.hpp"

#include <optional>
#include <string>
#include <vector>

/** @file EM topology data (Type "Topology" records), one record per fabric on
 *  inventory/system/topology/<fabric>:
 *  - a FabricZones expose: Zones<N> (Endpoints, Entities; Entities[i] is the
 *    entity of Endpoints[i]; optional Type, default ZoneType.Default;
 *    optional RoutingEnabled, default true); the zone is named N, its index
 *    in the Zones array
 *  - one link expose per owning device, named after the device without its
 *    platform prefix (e.g. GPU_0; a zone endpoint's entry has the endpoint
 *    name), of type NVLinkLinks or PCIeLinks: Links<N> (PeerDevice, Port,
 *    PeerPort; Port[i] connects to PeerPort[i] of PeerDevice)
 *  - optionally, on the record itself, FabricHost (Device: the device without
 *    its platform prefix that creates the fabric, e.g. ConnectX_1)
 *
 *  Read from the EM cache (features::EmWatcher, which watches the
 *  topologyRoot prefix); no D-Bus call. Devices are created after the cache
 *  is filled and EM has published Configuration.TopologyReadiness, which EM
 *  publishes after every record of the platform's probe chain; a record
 *  outside that chain may be missed. The lookups complete without
 *  suspending.
 */

namespace nsm
{

/** @brief One Links<N> element of a device's entry */
struct TopologyLink
{
    std::string peerDevice;             // relative to inventorySystemBasePath
    std::vector<std::string> ports;
    std::vector<std::string> peerPorts; // same size as ports
};

/** @brief A device's entry for one link interface */
struct TopologyEntry
{
    std::string fabric; // name of the record holding the entry
    std::vector<TopologyLink> links;
};

/** @brief One Zones<N> element of a fabric's FabricZones expose */
struct ZoneData
{
    std::string name; // N of Zones<N>
    std::string type;
    bool routingEnabled = true;
    std::vector<std::string> endpoints;
    std::vector<std::string> entities; // relative to inventorySystemBasePath,
                                       // same size as endpoints
};

class NsmTopology
{
  public:
    static constexpr auto topologyRoot =
        "/xyz/openbmc_project/inventory/system/topology";
    static constexpr auto configurationPrefix =
        "xyz.openbmc_project.Configuration.";
    static constexpr auto zonesInterface = "FabricZones";
    static constexpr auto nvlinkLinksInterface = "NVLinkLinks";
    static constexpr auto pcieLinksInterface = "PCIeLinks";
    static constexpr auto fabricHostInterface = "FabricHost";
    static constexpr auto defaultZoneType =
        "xyz.openbmc_project.Inventory.Item.Zone.ZoneType.Default";

    /** @brief The entry of deviceName (device name without the platform
     *  prefix, e.g. GPU_0) for linkInterface (e.g. NVLinkLinks), in any
     *  fabric; nullopt if the device has none
     */
    static requester::Coroutine findEntry(const std::string& deviceName,
                                          const std::string& linkInterface,
                                          std::optional<TopologyEntry>& entry);

    /** @brief The entry name (e.g. a zone endpoint) of fabric, of either
     *  link interface; nullopt if fabric has none
     */
    static requester::Coroutine readEntry(const std::string& fabric,
                                          const std::string& name,
                                          std::optional<TopologyEntry>& entry);

    /** @brief The zones of fabric; nullopt if no topology record has a
     *  FabricZones expose for it
     */
    static requester::Coroutine
        readZones(const std::string& fabric,
                  std::optional<std::vector<ZoneData>>& zones);

    /** @brief The fabrics (record names) whose FabricHost Device is
     *  deviceName (device name without the platform prefix); empty if none
     */
    static requester::Coroutine
        hostedFabrics(const std::string& deviceName,
                      std::vector<std::string>& fabrics);

    /** @brief Drop the EM cache (tests) */
    static void reset();
};

} // namespace nsm
