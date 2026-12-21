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

#include "nsmTopology.hpp"

#include "features/discovery/emWatcher.hpp"

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <memory>
#include <utility>

namespace nsm
{

namespace
{

using features::CachedObject;
using features::CachedProperties;
using features::EmWatcher;

REGISTER_EM_WATCH({NsmTopology::topologyRoot}, {})

/** @brief Warns about topology objects EM adds after the first lookup */
std::unique_ptr<EmWatcher::Subscription>& lateSubscription()
{
    static std::unique_ptr<EmWatcher::Subscription> subscription;
    return subscription;
}

/** @brief Called by every lookup; lookups run after the gate opened */
void watchLateObjects()
{
    auto& subscription = lateSubscription();
    if (subscription)
    {
        return;
    }
    subscription = EmWatcher::instance().onAdded(
        {{NsmTopology::topologyRoot}, {}},
        [](const std::string& path, const std::string& iface) {
        lg2::warning(
            "EM topology {IFACE} on {PATH} added after the topology was read; not applied",
            "IFACE", iface, "PATH", path);
    });
}

template <typename T>
T property(const CachedProperties& properties, const char* key, T fallback)
{
    if (auto it = properties.find(key); it != properties.end())
    {
        if (const auto* value = std::get_if<T>(&it->second))
        {
            return *value;
        }
    }
    return fallback;
}

/** @brief The <prefix><N> interfaces (EM array elements) with their N, ordered
 *  by N; N is the element's index in the EM array */
std::vector<std::pair<unsigned long, const CachedProperties*>>
    elementInterfaces(const CachedObject& object, const std::string& prefix)
{
    std::vector<std::pair<unsigned long, const CachedProperties*>> elements;
    for (const auto& [interface, properties] : object.interfaces)
    {
        if (!interface.starts_with(prefix))
        {
            continue;
        }
        auto index = interface.substr(prefix.size());
        if (index.empty() || !std::ranges::all_of(index, [](unsigned char c) {
            return std::isdigit(c);
        }))
        {
            continue;
        }
        unsigned long value = 0;
        if (std::from_chars(index.data(), index.data() + index.size(), value)
                .ec != std::errc{})
        {
            continue;
        }
        elements.emplace_back(value, &properties);
    }
    std::ranges::sort(elements, {}, [](const auto& e) { return e.first; });
    return elements;
}

/** @brief Whether object has the expose interface (full name) or one of its
 *  <element><N> interfaces */
bool hasExpose(const CachedObject& object, const std::string& interface,
               const std::string& element)
{
    return object.interfaces.contains(interface) ||
           !elementInterfaces(object, interface + "." + element).empty();
}

/** @brief Whether objPath is topologyRoot/<record>/<expose> */
bool isExposePath(const std::filesystem::path& objPath)
{
    return objPath.parent_path().parent_path() == NsmTopology::topologyRoot;
}

/** @brief Whether objPath is topologyRoot/<record> */
bool isRecordPath(const std::filesystem::path& objPath)
{
    return objPath.parent_path() == NsmTopology::topologyRoot;
}

/** @brief The Links<N> of the interface (full name) of the entry on objPath
 */
TopologyEntry readLinks(const std::string& objPath, const CachedObject& object,
                        const std::string& interface)
{
    TopologyEntry entry{
        std::filesystem::path(objPath).parent_path().filename().string(), {}};
    for (const auto& [index, properties] :
         elementInterfaces(object, interface + ".Links"))
    {
        TopologyLink link{
            property<std::string>(*properties, "PeerDevice", ""),
            property<std::vector<std::string>>(*properties, "Port", {}),
            property<std::vector<std::string>>(*properties, "PeerPort", {})};
        if (link.peerDevice.empty() ||
            link.ports.size() != link.peerPorts.size())
        {
            lg2::error(
                "Topology link {INDEX} of {IFACE} on {PATH} needs PeerDevice and Port / PeerPort of the same size; ignored",
                "INDEX", index, "IFACE", interface, "PATH", objPath);
            continue;
        }
        entry.links.push_back(std::move(link));
    }
    return entry;
}

} // namespace

requester::Coroutine NsmTopology::findEntry(const std::string& deviceName,
                                            const std::string& linkInterface,
                                            std::optional<TopologyEntry>& entry)
{
    entry.reset();
    watchLateObjects();

    const auto interface = std::string(configurationPrefix) + linkInterface;
    auto [begin, end] = EmWatcher::instance().range(topologyRoot);
    for (auto it = begin; it != end; ++it)
    {
        const auto& [objPath, object] = *it;
        std::filesystem::path entryPath(objPath);
        if (entryPath.filename() != deviceName || !isExposePath(entryPath) ||
            !hasExpose(object, interface, "Links"))
        {
            continue;
        }
        if (entry)
        {
            lg2::error(
                "More than one {IFACE} topology entry for {DEV}: {PATH} ignored",
                "IFACE", linkInterface, "DEV", deviceName, "PATH", objPath);
            continue;
        }
        entry = readLinks(objPath, object, interface);
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

requester::Coroutine NsmTopology::readEntry(const std::string& fabric,
                                            const std::string& name,
                                            std::optional<TopologyEntry>& entry)
{
    entry.reset();
    watchLateObjects();

    const auto entryPath =
        (std::filesystem::path(topologyRoot) / fabric / name).string();
    const auto* object = EmWatcher::instance().object(entryPath);
    if (!object)
    {
        // coverity[missing_return]
        co_return NSM_SUCCESS;
    }
    const std::string prefix = configurationPrefix;
    for (const auto& interface :
         {prefix + nvlinkLinksInterface, prefix + pcieLinksInterface})
    {
        if (!hasExpose(*object, interface, "Links"))
        {
            continue;
        }
        if (entry)
        {
            lg2::error(
                "More than one link interface on topology entry {PATH}: {IFACE} ignored",
                "PATH", entryPath, "IFACE", interface);
            continue;
        }
        entry = readLinks(entryPath, *object, interface);
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

requester::Coroutine
    NsmTopology::readZones(const std::string& fabric,
                           std::optional<std::vector<ZoneData>>& zones)
{
    zones.reset();
    watchLateObjects();

    const auto interface = std::string(configurationPrefix) + zonesInterface;
    auto [begin, end] = EmWatcher::instance().range(topologyRoot);
    for (auto it = begin; it != end; ++it)
    {
        const auto& [objPath, object] = *it;
        std::filesystem::path zonesPath(objPath);
        if (zonesPath.parent_path().filename() != fabric ||
            !isExposePath(zonesPath) || !hasExpose(object, interface, "Zones"))
        {
            continue;
        }
        if (!zones)
        {
            zones.emplace();
        }
        for (const auto& [index, properties] :
             elementInterfaces(object, interface + ".Zones"))
        {
            ZoneData zone{std::to_string(index),
                          property<std::string>(*properties, "Type",
                                                NsmTopology::defaultZoneType),
                          property<bool>(*properties, "RoutingEnabled", true),
                          property<std::vector<std::string>>(*properties,
                                                             "Endpoints", {}),
                          property<std::vector<std::string>>(*properties,
                                                             "Entities", {})};
            if (zone.endpoints.size() != zone.entities.size())
            {
                lg2::error(
                    "Zone {INDEX} of {PATH} needs Endpoints / Entities of the same size; ignored",
                    "INDEX", index, "PATH", objPath);
                continue;
            }
            zones->push_back(std::move(zone));
        }
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

requester::Coroutine
    NsmTopology::hostedFabrics(const std::string& deviceName,
                               std::vector<std::string>& fabrics)
{
    fabrics.clear();
    watchLateObjects();

    const auto interface = std::string(configurationPrefix) +
                           fabricHostInterface;
    auto [begin, end] = EmWatcher::instance().range(topologyRoot);
    for (auto it = begin; it != end; ++it)
    {
        const auto& [objPath, object] = *it;
        std::filesystem::path recordPath(objPath);
        auto host = object.interfaces.find(interface);
        if (!isRecordPath(recordPath) || host == object.interfaces.end())
        {
            continue;
        }
        auto device = property<std::string>(host->second, "Device", "");
        if (device.empty())
        {
            lg2::error("FabricHost of {PATH} has no Device; ignored", "PATH",
                       objPath);
            continue;
        }
        if (device == deviceName)
        {
            fabrics.push_back(recordPath.filename().string());
        }
    }
    // coverity[missing_return]
    co_return NSM_SUCCESS;
}

void NsmTopology::reset()
{
    lateSubscription().reset();
    EmWatcher::instance().reset();
}

} // namespace nsm
