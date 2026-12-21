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

#include "features/discovery/emWatcher.hpp"
#include "features/feature.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace nsm::features
{

/** @brief A device described by an NSM_Telemetry record */
struct DiscoveredDevice
{
    /** @brief EM object path of the NSM_Telemetry record */
    std::string telemetryPath;
    /** @brief Device name: the record's Name ("$Name" in the configuration,
     *  so EM fills in the entity's Name) */
    std::string name;
    /** @brief Identity, from the record's Kind, InstanceNumber and EID */
    std::string kind;
    uint8_t instance = 0;
    std::optional<eid_t> eid;
    /** @brief The record's "ParentChassis" as EM gives it; empty if absent */
    std::string parentChassis;
    /** @brief The record's "PlatformPrefix"; empty if absent */
    std::string platformPrefix;
    /** @brief Device variables: NSM_Telemetry record properties as EM
     *  published them, except Name, Type, the identity keys and the built-in
     *  variable names */
    std::map<std::string, dbus::Value> variables;
    /** @brief Decoded NSM_Telemetry.ParameterOverrides; empty if absent */
    std::vector<Override> telemetry;
};

/** @brief Finds the devices of a readiness round
 *
 *  Reads the NSM_Telemetry records from the EM cache; it makes no D-Bus
 *  call. Each device is reported once for the life of nsmd: its Name is
 *  marked handled when it is reported, before its creation starts. The
 *  static UUID is not the key: several devices can share one endpoint.
 */
class TelemetryDiscovery
{
  public:
    /** @brief Result of one scan of the cache */
    struct Scan
    {
        /** @brief Records not handled before, in path order */
        std::vector<DiscoveredDevice> devices;
        /** @brief NSM_Telemetry records in the cache */
        unsigned total = 0;
        /** @brief Records whose device was handled in an earlier scan */
        unsigned handled = 0;
        /** @brief Records that could not be read (logged) */
        unsigned failed = 0;
    };

    TelemetryDiscovery() = default;
    TelemetryDiscovery(const TelemetryDiscovery&) = delete;
    TelemetryDiscovery& operator=(const TelemetryDiscovery&) = delete;

    /** @brief The devices not handled yet; marks their Names handled */
    Scan newDevices();

    /** @brief Read one record from the EM cache
     *
     *  @return NSM_SW_SUCCESS, or NSM_SW_ERROR_DATA when the record is not
     *          cached or is invalid (logged)
     */
    static uint8_t readDevice(const std::string& telemetryPath,
                              DiscoveredDevice& out);

    /** @brief Whether a device Name was handled */
    bool isHandled(std::string_view name) const
    {
        return handled.contains(name);
    }

  private:
    std::set<std::string, std::less<>> handled;
};

} // namespace nsm::features
