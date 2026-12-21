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

#include "emWatcher.hpp"

#include "libnsm/base.h"

#include "emWatcherParse.hpp"

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <type_traits>

namespace nsm::features
{

namespace
{

// The readiness marker is read by EmWatcher itself
REGISTER_EM_WATCH({}, {topologyReadinessInterface})

// sd-bus reports its own method-call timeout as
// org.freedesktop.DBus.Error.NoReply ("Method call timed out") with errno
// ETIMEDOUT, so the errno decides, not the error name. A peer that left
// without replying also gives NoReply/ETIMEDOUT; it gets the same one retry.
bool isTimeout(const ManagedObjects& reply)
{
    return reply.error == ETIMEDOUT;
}

} // namespace

dbus::PropertyMap toPropertyMap(const CachedProperties& properties)
{
    dbus::PropertyMap out;
    for (const auto& [name, value] : properties)
    {
        std::visit([&out, &name](const auto& v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (!std::is_same_v<T, FeatureOverrides>)
            {
                out.emplace(name, dbus::Value(std::in_place_type<T>, v));
            }
        }, value);
    }
    return out;
}

EmWatcher& EmWatcher::instance()
{
    // Never destroyed: subscriptions held by other statics cancel at exit
    static auto* watcher = new EmWatcher();
    return *watcher;
}

std::vector<EmWatcher::Watch>& EmWatcher::registry()
{
    static std::vector<Watch> watches;
    return watches;
}

void EmWatcher::add(Watch watch)
{
    if (instance().started)
    {
        lg2::error("EM watch added after the watcher started; ignored");
        return;
    }
    registry().push_back(std::move(watch));
}

bool EmWatcher::coversPath(const Watch& watch, std::string_view path)
{
    if (watch.pathPrefixes.empty())
    {
        return true;
    }
    return std::ranges::any_of(watch.pathPrefixes,
                               [path](std::string_view prefix) {
        return path == prefix ||
               (path.starts_with(prefix) && path.size() > prefix.size() &&
                path[prefix.size()] == '/');
    });
}

bool EmWatcher::coversInterface(const Watch& watch, std::string_view iface)
{
    if (watch.interfaces.empty() && watch.interfacePrefixes.empty())
    {
        return true;
    }
    return std::ranges::find(watch.interfaces, iface) !=
               watch.interfaces.end() ||
           std::ranges::any_of(watch.interfacePrefixes,
                               [iface](std::string_view prefix) {
        return iface.starts_with(prefix);
    });
}

bool EmWatcher::covers(const Watch& watch, std::string_view path,
                       std::string_view iface)
{
    return coversPath(watch, path) && coversInterface(watch, iface);
}

bool EmWatcher::watched(std::string_view path, std::string_view iface)
{
    // The standard interfaces every object carries are never data
    if (iface.starts_with("org.freedesktop.DBus."))
    {
        return false;
    }
    return std::ranges::any_of(registry(), [&](const auto& watch) {
        return covers(watch, path, iface);
    });
}

void EmWatcher::start(sdbusplus::bus_t& bus, const common::Event& event)
{
    if (started)
    {
        return;
    }
    started = true;
    // Subscribed before the snapshot, so data published in between comes by
    // the signal; a duplicate is skipped. Only EM's signals: nsmd's own
    // ObjectManager emits InterfacesAdded on the same path for every object
    // it creates, and the bus would deliver those back to nsmd.
    addedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus,
        sdbusplus::bus::match::rules::interfacesAdded(inventoryRoot) +
            sdbusplus::bus::match::rules::sender(entityManagerService),
        [this](sdbusplus::message_t& msg) { interfacesAdded(msg); });
    loop = std::make_unique<sdeventplus::Event>(event);
    deferSnapshot = std::make_unique<sdeventplus::source::Defer>(
        *loop, [this](sdeventplus::source::EventBase&) {
        deferSnapshot.reset();
        requester::Coroutine::assign(snapshotHandle,
                                     [this]() { return takeSnapshot(); });
    });
}

std::unique_ptr<EmWatcher::Subscription>
    EmWatcher::onReadiness(ReadinessCallback callback)
{
    auto id = nextId++;
    readinessSubscribers.emplace(id, std::move(callback));
    return std::make_unique<Subscription>(
        [this, id]() { readinessSubscribers.erase(id); });
}

std::unique_ptr<EmWatcher::Subscription>
    EmWatcher::onAdded(Watch filter, AddedCallback callback)
{
    auto id = nextId++;
    addedSubscribers.emplace(
        id, Subscriber{std::move(filter), std::move(callback)});
    return std::make_unique<Subscription>(
        [this, id]() { addedSubscribers.erase(id); });
}

const CachedObject* EmWatcher::object(std::string_view path) const
{
    auto it = cache.find(path);
    return it == cache.end() ? nullptr : &it->second;
}

const CachedProperties* EmWatcher::find(std::string_view path,
                                        std::string_view iface) const
{
    const auto* cached = object(path);
    if (!cached)
    {
        return nullptr;
    }
    auto it = cached->interfaces.find(iface);
    return it == cached->interfaces.end() ? nullptr : &it->second;
}

std::pair<EmCache::const_iterator, EmCache::const_iterator>
    EmWatcher::range(const std::string& prefix) const
{
    const std::string under = prefix + "/";
    auto begin = cache.lower_bound(under);
    auto end = std::find_if(begin, cache.end(), [&under](const auto& entry) {
        return !entry.first.starts_with(under);
    });
    return {begin, end};
}

bool EmWatcher::insert(const std::string& path, const std::string& iface,
                       CachedProperties properties)
{
    auto& cached = cache[path];
    if (auto it = cached.interfaces.find(iface); it != cached.interfaces.end())
    {
        // Insert-only: the first value is kept. A repeat with the same value
        // is normal (a signal before the snapshot, an EM restart); a changed
        // value means nsmd runs on stale EM data until it restarts.
        if (it->second != properties)
        {
            lg2::warning(
                "EM {IFACE} on {PATH} changed; the first value is kept until nsmd restarts",
                "IFACE", iface, "PATH", path);
        }
        else
        {
            lg2::info("EM {IFACE} on {PATH} already cached; ignored", "IFACE",
                      iface, "PATH", path);
        }
        return false;
    }
    cached.interfaces.emplace(iface, std::move(properties));

    // Copied: a callback may subscribe or cancel
    std::vector<AddedCallback> callbacks;
    for (const auto& [id, subscriber] : addedSubscribers)
    {
        if (covers(subscriber.filter, path, iface))
        {
            callbacks.push_back(subscriber.callback);
        }
    }
    for (const auto& callback : callbacks)
    {
        callback(path, iface);
    }
    return true;
}

void EmWatcher::interfacesAdded(sdbusplus::message_t& msg)
{
    // Stored synchronously, before the next message is dispatched: when the
    // marker's signal is handled, every record EM sent before it is cached.
    std::string path;
    AddedInterfaces interfaces;
    try
    {
        sdbusplus::object_path objPath;
        msg.read(objPath);
        path = std::move(objPath.str);
        int rc = readInterfaces(msg, path, watched, interfaces);
        if (rc < 0)
        {
            lg2::error("EM InterfacesAdded on {PATH} not decoded: {ERROR}",
                       "PATH", path, "ERROR", std::strerror(-rc));
            return;
        }
    }
    catch (const std::exception& e)
    {
        lg2::error("EM InterfacesAdded on {PATH} not decoded: {ERROR}", "PATH",
                   path, "ERROR", e);
        return;
    }
    added(path, std::move(interfaces));
}

void EmWatcher::added(const std::string& path, AddedInterfaces interfaces)
{
    // Every arrival of the marker is an event, also when it is cached
    // already (an EM restart publishes it again)
    const bool marker = interfaces.contains(topologyReadinessInterface);
    for (auto& [iface, properties] : interfaces)
    {
        if (watched(path, iface))
        {
            insert(path, iface, std::move(properties));
        }
    }
    if (marker)
    {
        readinessEvent(path);
    }
}

void EmWatcher::readinessEvent(const std::string& path)
{
    readinessSeen = true;
    if (!snapshotEnded())
    {
        lg2::info(
            "EM readiness: TopologyReadiness on {PATH} held until the snapshot step ends",
            "PATH", path);
        heldReadiness.push_back(path);
        return;
    }
    // Copied: a callback may subscribe or cancel
    std::vector<ReadinessCallback> callbacks;
    for (const auto& [id, callback] : readinessSubscribers)
    {
        callbacks.push_back(callback);
    }
    for (const auto& callback : callbacks)
    {
        callback(path);
    }
}

unsigned EmWatcher::telemetryRecords() const
{
    return static_cast<unsigned>(
        std::ranges::count_if(cache, [](const auto& entry) {
        return entry.second.interfaces.contains(telemetryInterface);
    }));
}

requester::Coroutine EmWatcher::takeSnapshot()
{
    for (unsigned attempt = 1; attempt <= snapshotAttempts; ++attempt)
    {
        lg2::info(
            "EM snapshot: GetManagedObjects on {SERVICE} {PATH}, attempt {N} of {MAX}",
            "SERVICE", entityManagerService, "PATH", inventoryRoot, "N",
            attempt, "MAX", snapshotAttempts);
        const auto begin = std::chrono::steady_clock::now();
        ManagedObjects reply = co_await coGetManagedObjects(watched);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - begin)
                            .count();

        if (reply.error == 0)
        {
            unsigned cached = 0;
            std::vector<std::string> markers;
            for (auto& [path, interfaces] : reply.kept)
            {
                if (interfaces.contains(topologyReadinessInterface))
                {
                    markers.push_back(path);
                }
                for (auto& [iface, properties] : interfaces)
                {
                    if (insert(path, iface, std::move(properties)))
                    {
                        ++cached;
                    }
                }
            }
            lg2::info(
                "EM snapshot: {OBJECTS} objects read, {CACHED} watched interfaces cached, {MS} ms total, {PARSE_MS} ms parse (event loop blocked), attempt {N}",
                "OBJECTS", reply.objects, "CACHED", cached, "MS", ms,
                "PARSE_MS", reply.parseMs, "N", attempt);
            for (const auto& path : markers)
            {
                readinessEvent(path);
            }
            endSnapshot(Snapshot::Done);
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }

        if (isTimeout(reply) && attempt < snapshotAttempts)
        {
            lg2::warning(
                "EM snapshot: GetManagedObjects timed out after {MS} ms (attempt {N} of {MAX}); retrying once",
                "MS", ms, "N", attempt, "MAX", snapshotAttempts);
            continue;
        }
        if (isTimeout(reply))
        {
            lg2::error(
                "EM snapshot: GetManagedObjects timed out again after {MS} ms (attempt {N} of {MAX}); no more retries; records only from InterfacesAdded",
                "MS", ms, "N", attempt, "MAX", snapshotAttempts);
        }
        else
        {
            lg2::error(
                "EM snapshot: GetManagedObjects failed: {ERROR_NAME}: {ERROR_MESSAGE}; not retried; records only from InterfacesAdded",
                "ERROR_NAME", reply.errorName, "ERROR_MESSAGE",
                reply.errorMessage);
        }
        endSnapshot(Snapshot::Failed);
        // coverity[missing_return]
        co_return NSM_SW_ERROR;
    }
    // coverity[missing_return]
    co_return NSM_SW_ERROR;
}

void EmWatcher::endSnapshot(Snapshot state)
{
    if (snapshotEnded())
    {
        return;
    }
    snapshotState = state;
    if (!readinessSeen)
    {
        lg2::warning(
            "EM gate: waiting for TopologyReadiness; {RECORDS} NSM_Telemetry records cached so far",
            "RECORDS", telemetryRecords());
    }
    // Released in arrival order; the readers merge events that come together
    auto held = std::exchange(heldReadiness, {});
    for (const auto& path : held)
    {
        readinessEvent(path);
    }
}

void EmWatcher::reset()
{
    cache.clear();
    snapshotState = Snapshot::Pending;
    readinessSeen = false;
    heldReadiness.clear();
}

} // namespace nsm::features
