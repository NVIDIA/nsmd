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

#include "dBusAsyncUtils.hpp"

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <chrono>
#include <type_traits>

namespace nsm::features
{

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
        return path == prefix || (path.starts_with(prefix) &&
                                  path.size() > prefix.size() &&
                                  path[prefix.size()] == '/');
    });
}

bool EmWatcher::covers(const Watch& watch, std::string_view path,
                       std::string_view iface)
{
    return coversPath(watch, path) &&
           (watch.interfaces.empty() ||
            std::ranges::find(watch.interfaces, iface) !=
                watch.interfaces.end());
}

void EmWatcher::start(sdbusplus::bus_t& bus, const common::Event& event)
{
    if (started)
    {
        return;
    }
    started = true;
    // Subscribed before the fill reads, so data published in between comes
    // by the signal; a duplicate is skipped.
    addedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus, sdbusplus::bus::match::rules::interfacesAdded(inventoryRoot),
        [this](sdbusplus::message_t& msg) { interfacesAdded(msg); });
    loop = std::make_unique<sdeventplus::Event>(event);
    deferFill = std::make_unique<sdeventplus::source::Defer>(
        *loop, [this](sdeventplus::source::EventBase&) {
        requester::Coroutine::assign(fillHandle, [this]() { return fill(); });
    });
}

std::unique_ptr<EmWatcher::Subscription>
    EmWatcher::onFilled(std::function<void()> callback)
{
    auto id = nextId++;
    filledSubscribers.emplace(id, std::move(callback));
    return std::make_unique<Subscription>(
        [this, id]() { filledSubscribers.erase(id); });
}

std::unique_ptr<EmWatcher::Subscription>
    EmWatcher::onAdded(Watch filter, AddedCallback callback)
{
    auto id = nextId++;
    addedSubscribers.emplace(id,
                             Subscriber{std::move(filter), std::move(callback)});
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
    if (!cached.interfaces.try_emplace(iface, std::move(properties)).second)
    {
        lg2::info("EM {IFACE} on {PATH} already cached; ignored", "IFACE",
                  iface, "PATH", path);
        return false;
    }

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
    sdbusplus::object_path objPath;
    try
    {
        msg.read(objPath);
    }
    catch (const std::exception& e)
    {
        lg2::error("EM InterfacesAdded not decoded: {ERROR}", "ERROR", e);
        return;
    }
    if (std::ranges::none_of(registry(), [&objPath](const auto& watch) {
        return coversPath(watch, objPath.str);
    }))
    {
        return;
    }
    AddedInterfaces interfaces;
    try
    {
        msg.read(interfaces);
    }
    catch (const std::exception& e)
    {
        lg2::error("EM InterfacesAdded on {PATH} not decoded: {ERROR}", "PATH",
                   objPath.str, "ERROR", e);
        return;
    }
    added(objPath.str, std::move(interfaces));
}

void EmWatcher::added(const std::string& path, AddedInterfaces interfaces)
{
    for (auto& [iface, properties] : interfaces)
    {
        if (std::ranges::any_of(registry(), [&](const auto& watch) {
            return covers(watch, path, iface);
        }))
        {
            insert(path, iface, std::move(properties));
        }
    }
}

requester::Coroutine EmWatcher::get(std::string path, std::string iface,
                                    Read& result)
{
    if (find(path, iface))
    {
        result = Read::Found;
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }
    MapperServiceMap services =
        co_await utils::coGetServiceMap(path, dbus::Interfaces{});
    std::string owner;
    for (const auto& [name, interfaces] : services)
    {
        if (std::ranges::find(interfaces, iface) != interfaces.end())
        {
            owner = name;
            break;
        }
    }
    if (owner.empty())
    {
        result = Read::Absent;
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }
    // The fill or a signal may have cached it meanwhile
    if (find(path, iface))
    {
        result = Read::Found;
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }
    coGetAllCached reader(owner, path, iface);
    CachedProperties properties = co_await reader;
    if (!reader.success)
    {
        result = Read::Failed;
        // coverity[missing_return]
        co_return NSM_SW_ERROR;
    }
    insert(path, iface, std::move(properties));
    result = Read::Found;
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

requester::Coroutine EmWatcher::fillWatch(const Watch& watch)
{
    dbus::Interfaces interfaces(watch.interfaces.begin(),
                                watch.interfaces.end());
    std::vector<std::string> roots(watch.pathPrefixes.begin(),
                                   watch.pathPrefixes.end());
    if (roots.empty())
    {
        roots.emplace_back(inventoryRoot);
    }
    for (const auto& root : roots)
    {
        utils::coGetSubTree awaiter(root, 0, interfaces);
        GetSubTreeResponse subtree = co_await awaiter;
        // The mapper reports no matching object as an error
        if (!awaiter.success)
        {
            lg2::info("EM watch {PATH}: nothing published", "PATH", root);
            continue;
        }
        for (const auto& [path, owners] : subtree)
        {
            for (const auto& [owner, ownerInterfaces] : owners)
            {
                if (owner != entityManagerService)
                {
                    continue;
                }
                for (const auto& iface : ownerInterfaces)
                {
                    if (iface.starts_with("org.freedesktop.DBus.") ||
                        !covers(watch, path, iface) || find(path, iface))
                    {
                        continue;
                    }
                    coGetAllCached reader(owner, path, iface);
                    CachedProperties properties = co_await reader;
                    ++reads;
                    if (!reader.success)
                    {
                        lg2::error(
                            "EM watch: GetAll {IFACE} on {PATH} failed; skipped",
                            "IFACE", iface, "PATH", path);
                        continue;
                    }
                    insert(path, iface, std::move(properties));
                }
            }
        }
    }
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

requester::Coroutine EmWatcher::fill()
{
    const auto begin = std::chrono::steady_clock::now();
    reads = 0;
    for (const auto& watch : registry())
    {
        auto filling = fillWatch(watch);
        co_await filling;
        if (filling.exception())
        {
            lg2::error("EM watch fill threw; data incomplete");
        }
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - begin)
                        .count();
    if (ms > fillBudgetMs)
    {
        lg2::warning(
            "EM watcher filled: {READS} reads in {MS} ms, over the {BUDGET} ms budget",
            "READS", reads, "MS", ms, "BUDGET", fillBudgetMs);
    }
    else
    {
        lg2::info("EM watcher filled: {READS} reads in {MS} ms", "READS",
                  reads, "MS", ms);
    }
    // Deferred: the callbacks start device creation, not inside the fill
    if (loop)
    {
        deferFilled = std::make_unique<sdeventplus::source::Defer>(
            *loop, [this](sdeventplus::source::EventBase&) { finishFill(); });
    }
    else
    {
        finishFill();
    }
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

void EmWatcher::finishFill()
{
    if (isFilled)
    {
        return;
    }
    isFilled = true;
    std::vector<std::function<void()>> callbacks;
    for (const auto& [id, callback] : filledSubscribers)
    {
        callbacks.push_back(callback);
    }
    for (const auto& callback : callbacks)
    {
        callback();
    }
}

void EmWatcher::reset()
{
    cache.clear();
    isFilled = false;
}

} // namespace nsm::features
