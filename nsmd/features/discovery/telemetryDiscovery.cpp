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

#include "telemetryDiscovery.hpp"

#include "libnsm/base.h"

#include "features/overrides/overrideDecode.hpp"
#include "features/paramTemplates.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/message/native_types.hpp>

#include <type_traits>
#include <utility>

namespace nsm::features
{

namespace
{

std::optional<std::string> getString(const dbus::PropertyMap& props,
                                     const std::string& key)
{
    auto it = props.find(key);
    if (it == props.end())
    {
        return std::nullopt;
    }
    if (const auto* value = std::get_if<std::string>(&it->second))
    {
        return *value;
    }
    return std::nullopt;
}

std::optional<uint64_t> getUnsigned(const dbus::PropertyMap& props,
                                    const std::string& key)
{
    auto it = props.find(key);
    if (it == props.end())
    {
        return std::nullopt;
    }
    return std::visit(
        []([[maybe_unused]] const auto& v) -> std::optional<uint64_t> {
        using V = std::decay_t<decltype(v)>;
        if constexpr (std::is_integral_v<V> && !std::is_same_v<V, bool>)
        {
            if (std::in_range<uint64_t>(v))
            {
                return static_cast<uint64_t>(v);
            }
        }
        return std::nullopt;
    }, it->second);
}

REGISTER_EM_WATCH({}, {telemetryInterface, telemetryOverridesInterface})

} // namespace

TelemetryDiscovery::Scan TelemetryDiscovery::newDevices()
{
    // The record list is collected before anything is reported, and the
    // Names are marked handled here, before any device creation starts
    Scan scan;
    auto& watcher = EmWatcher::instance();
    std::vector<std::string> records;
    auto [begin, end] = watcher.range(EmWatcher::inventoryRoot);
    for (auto it = begin; it != end; ++it)
    {
        if (it->second.interfaces.contains(telemetryInterface))
        {
            records.push_back(it->first);
        }
    }
    scan.total = static_cast<unsigned>(records.size());
    for (const auto& record : records)
    {
        DiscoveredDevice device;
        if (readDevice(record, device) != NSM_SW_SUCCESS)
        {
            ++scan.failed;
            continue;
        }
        if (!handled.insert(device.name).second)
        {
            ++scan.handled;
            continue;
        }
        scan.devices.push_back(std::move(device));
    }
    return scan;
}

uint8_t TelemetryDiscovery::readDevice(const std::string& telemetryPath,
                                       DiscoveredDevice& out)
{
    out.telemetryPath = telemetryPath;

    auto& watcher = EmWatcher::instance();
    const auto* cachedRecord = watcher.find(telemetryPath, telemetryInterface);
    if (!cachedRecord)
    {
        lg2::error("NSM_Telemetry {PATH}: record not in the EM cache", "PATH",
                   telemetryPath);
        return NSM_SW_ERROR_DATA;
    }
    dbus::PropertyMap record = toPropertyMap(*cachedRecord);

    // The record's Name is "$Name" in the configuration, so EM publishes the
    // entity's Name in it
    auto name = getString(record, "Name");
    auto kind = getString(record, "Kind");
    auto instance = getUnsigned(record, "InstanceNumber");
    if (!name || !kind || !instance)
    {
        lg2::error(
            "NSM_Telemetry {PATH}: record Name, Kind and InstanceNumber are required",
            "PATH", telemetryPath);
        return NSM_SW_ERROR_DATA;
    }
    if (name->empty() || *name == "NSM_Telemetry")
    {
        lg2::error(
            "NSM_Telemetry {PATH}: record Name '{NAME}' is not a device name; the configuration must set \"Name\": \"$Name\"",
            "PATH", telemetryPath, "NAME", *name);
        return NSM_SW_ERROR_DATA;
    }
    if (*instance > 0xff)
    {
        lg2::error("NSM_Telemetry {NAME}: InstanceNumber {INST} out of range",
                   "NAME", *name, "INST", *instance);
        return NSM_SW_ERROR_DATA;
    }
    out.name = *name;
    out.kind = *kind;
    out.instance = static_cast<uint8_t>(*instance);

    if (record.contains("EID"))
    {
        auto eid = getUnsigned(record, "EID");
        if (!eid || *eid > 0xff)
        {
            lg2::error("NSM_Telemetry {NAME}: invalid EID", "NAME", out.name);
            return NSM_SW_ERROR_DATA;
        }
        out.eid = static_cast<eid_t>(*eid);
    }
    if (auto parent = getString(record, "ParentChassis"))
    {
        out.parentChassis = *parent;
    }
    if (auto prefix = getString(record, "PlatformPrefix"))
    {
        out.platformPrefix = *prefix;
    }

    for (auto& [key, value] : record)
    {
        if (key == "Name" || key == "Type" || key == "Kind" ||
            key == "InstanceNumber" || key == "EID" || key == "ParentChassis")
        {
            continue;
        }
        if (isBuiltinVariable(key))
        {
            lg2::warning(
                "NSM_Telemetry {NAME}: {KEY} is a built-in variable, ignored",
                "NAME", out.name, "KEY", key);
            continue;
        }
        out.variables.emplace(key, std::move(value));
    }

    // From the cache only: EM publishes the overrides before the record and
    // the record before TopologyReadiness, so a missing interface is absent
    if (const auto* cached = watcher.find(telemetryPath,
                                          telemetryOverridesInterface))
    {
        FeaturesMap features;
        for (const auto& [feature, value] : *cached)
        {
            if (const auto* values = std::get_if<FeatureOverrides>(&value))
            {
                features.emplace(feature, *values);
                continue;
            }
            lg2::error(
                "NSM_Telemetry {NAME}: ParameterOverrides {FEATURE} is not a{sv}, ignored",
                "NAME", out.name, "FEATURE", feature);
        }
        out.telemetry = decodeFeatureOverrides(features, telemetryPath);
    }

    lg2::info(
        "NSM_Telemetry {PATH}: Name={NAME} Kind={KIND} variables={VARIABLES} overrides={COUNT}",
        "PATH", telemetryPath, "NAME", out.name, "KIND", out.kind, "VARIABLES",
        out.variables.size(), "COUNT", out.telemetry.size());
    return NSM_SW_SUCCESS;
}

} // namespace nsm::features
