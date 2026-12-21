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

#include "policyStore.hpp"

#include "libnsm/base.h"

#include "features/overrides/overrideDecode.hpp"
#include "features/paramTemplates.hpp"

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>
#include <optional>
#include <string_view>
#include <utility>

namespace nsm::features
{

namespace
{

void strictFail()
{
#ifdef NSM_STRICT_OVERRIDES
    std::abort();
#endif
}

/** @brief Index N of a Policy<N> interface, or nullopt for any other name */
std::optional<unsigned> entryIndex(std::string_view interface)
{
    std::string_view prefix = policyEntryPrefix;
    if (!interface.starts_with(prefix) || interface.size() == prefix.size())
    {
        return std::nullopt;
    }
    auto digits = interface.substr(prefix.size());
    unsigned index = 0;
    auto [end, ec] = std::from_chars(digits.data(),
                                     digits.data() + digits.size(), index);
    if (ec != std::errc{} || end != digits.data() + digits.size())
    {
        return std::nullopt;
    }
    return index;
}

REGISTER_EM_WATCH({}, {policyInterface}, {policyEntryPrefix})

} // namespace

PolicyStore::Load PolicyStore::load()
{
    Load result;
    auto& watcher = EmWatcher::instance();
    // Records load in path order within a round. A Kind defined twice is a
    // config error: the first record loaded wins and the other is logged.
    // Across rounds the earlier round wins, whatever the paths.
    auto [begin, end] = watcher.range(EmWatcher::inventoryRoot);
    for (auto it = begin; it != end; ++it)
    {
        if (!it->second.interfaces.contains(policyInterface))
        {
            continue;
        }
        ++result.records;
        if (!loaded.insert(it->first).second)
        {
            continue;
        }
        ++result.added;
        loadRecord(it->first, it->second);
    }
    return result;
}

std::vector<Override> PolicyStore::overridesFor(std::string_view kind,
                                                std::string_view name) const
{
    std::vector<Override> out;
    auto it = byKind.find(kind);
    if (it == byKind.end())
    {
        return out;
    }
    for (const auto& entry : it->second)
    {
        if (entry.allDevices || entry.devices.contains(name))
        {
            out.insert(out.end(), entry.overrides.begin(),
                       entry.overrides.end());
        }
    }
    return out;
}

std::map<std::string, dbus::Value>
    PolicyStore::templateValuesFor(std::string_view kind,
                                   std::string_view name) const
{
    std::map<std::string, dbus::Value> out;
    auto it = byKind.find(kind);
    if (it == byKind.end())
    {
        return out;
    }
    for (const auto& entry : it->second)
    {
        if (entry.allDevices || entry.devices.contains(name))
        {
            for (const auto& [key, value] : entry.templateValues)
            {
                out.insert_or_assign(key, value);
            }
        }
    }
    return out;
}

void PolicyStore::loadRecord(const std::string& path,
                             const CachedObject& object)
{
    const auto baseIt = object.interfaces.find(policyInterface);
    dbus::PropertyMap base = toPropertyMap(baseIt->second);
    auto kindIt = base.find("Kind");
    const auto* kind = kindIt == base.end()
                           ? nullptr
                           : std::get_if<std::string>(&kindIt->second);
    if (!kind || kind->empty())
    {
        lg2::error("NSM_Policy {PATH}: Kind is required, record ignored",
                   "PATH", path);
        strictFail();
        return;
    }
    if (auto [owner, inserted] = kindOwner.try_emplace(*kind, path); !inserted)
    {
        lg2::error(
            "NSM_Policy {PATH}: Kind {KIND} already defined by {OWNER}, record ignored",
            "PATH", path, "KIND", *kind, "OWNER", owner->second);
        strictFail();
        return;
    }

    // EM announces the Policy<N> interfaces before the NSM_Policy interface,
    // and every record before TopologyReadiness, so all of them are cached.
    std::map<unsigned, std::pair<std::string, const CachedProperties*>>
        entryInterfaces;
    for (const auto& [interface, properties] : object.interfaces)
    {
        if (auto index = entryIndex(interface))
        {
            entryInterfaces.emplace(*index, std::pair{interface, &properties});
        }
    }

    auto& entries = byKind[*kind];
    for (const auto& [index, element] : entryInterfaces)
    {
        const auto& props = *element.second;
        const std::string source = std::format("{}:Policy{}", path, index);

        // EM does not publish an empty array, so "Devices": [] arrives as a
        // missing property; both apply the entry to every device of the Kind.
        Entry entry;
        auto devicesIt = props.find("Devices");
        if (devicesIt == props.end())
        {
            entry.allDevices = true;
        }
        else if (const auto* devices =
                     std::get_if<std::vector<std::string>>(&devicesIt->second))
        {
            entry.allDevices = devices->empty();
            entry.devices.insert(devices->begin(), devices->end());
        }
        else
        {
            lg2::error("{SOURCE}: Devices must be as, ignored", "SOURCE",
                       source);
            strictFail();
            continue;
        }
        for (const auto& [key, value] : props)
        {
            if (key == "Devices")
            {
                continue;
            }
            const auto* values = std::get_if<FeatureOverrides>(&value);
            if (!values)
            {
                lg2::error("{SOURCE}: {FEATURE} must be a{sv}, ignored",
                           "SOURCE", source, "FEATURE", key);
                strictFail();
                continue;
            }
            if (key == templateValuesKey)
            {
                for (const auto& [name, templateValue] : *values)
                {
                    if (isBuiltinVariable(name))
                    {
                        lg2::warning(
                            "{SOURCE}: TemplateValues {KEY} is a built-in variable, ignored",
                            "SOURCE", source, "KEY", name);
                        continue;
                    }
                    entry.templateValues.insert_or_assign(name, templateValue);
                }
                continue;
            }
            decodeFeatureOverrides(key, *values, source, entry.overrides);
        }
        lg2::debug(
            "{SOURCE}: {DEVICES} devices, {COUNT} overrides, {VALUES} template values",
            "SOURCE", source, "DEVICES", entry.devices.size(), "COUNT",
            entry.overrides.size(), "VALUES", entry.templateValues.size());
        entries.push_back(std::move(entry));
    }
    lg2::info("NSM_Policy {PATH}: Kind={KIND} entries={COUNT}", "PATH", path,
              "KIND", *kind, "COUNT", entryInterfaces.size());
}

} // namespace nsm::features
