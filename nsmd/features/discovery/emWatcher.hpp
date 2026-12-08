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
#include "common/event.hpp"
#include "features/overrides/overrideDecode.hpp"

#include <sdbusplus/bus.hpp>
#include <sdbusplus/bus/match.hpp>
#include <sdeventplus/source/event.hpp>

#include <coroutine>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nsm::features
{

/** @brief Properties of one EM interface as EM published them (a{sv}
 *  included) */
using CachedProperties = std::map<std::string, AddedValue>;

/** @brief One EM object: its cached interfaces */
struct CachedObject
{
    std::map<std::string, CachedProperties, std::less<>> interfaces;
};

using EmCache = std::map<std::string, CachedObject, std::less<>>;

/** @brief Properties without the a{sv} values */
dbus::PropertyMap toPropertyMap(const CachedProperties& properties);

/** @struct coGetAllCached
 *
 *  GetAll of one EM interface, values kept as published (a{sv} included).
 *  success is false when the read failed; the error is logged.
 */
struct coGetAllCached : CachedProperties
{
    const std::string service;
    const std::string objectPath;
    const std::string interface;
    bool success = false;

    bool await_ready() noexcept;
    bool await_suspend(std::coroutine_handle<> handle) noexcept;

    CachedProperties await_resume() const noexcept
    {
        return static_cast<CachedProperties>(*this);
    }

    coGetAllCached(const std::string& service, const std::string& objectPath,
                   const std::string& interface);
};

/** @brief Cache of the EM data nsmd reads
 *
 *  Modules register what they need (REGISTER_EM_WATCH). The cache is filled
 *  from InterfacesAdded on EM's ObjectManager and, at every start, by one
 *  sequential read of what is already on D-Bus. It is insert-only per
 *  (path, interface): nothing is replaced or removed, so references into it
 *  stay valid. No InterfacesRemoved is handled.
 */
class EmWatcher
{
  public:
    /** @brief What a module needs: interfaces under path prefixes */
    struct Watch
    {
        /** @brief Empty: anywhere under the inventory */
        std::vector<std::string_view> pathPrefixes;
        /** @brief Empty: every interface under the prefixes */
        std::vector<std::string_view> interfaces;
    };

    /** @brief Cancels a callback when destroyed */
    class Subscription
    {
      public:
        explicit Subscription(std::function<void()> cancel) :
            cancel(std::move(cancel))
        {}
        ~Subscription()
        {
            if (cancel)
            {
                cancel();
            }
        }
        Subscription(const Subscription&) = delete;
        Subscription& operator=(const Subscription&) = delete;

      private:
        std::function<void()> cancel;
    };

    using AddedCallback =
        std::function<void(const std::string& path, const std::string& iface)>;

    enum class Read
    {
        Found,
        Absent,
        Failed
    };

    static constexpr auto inventoryRoot = "/xyz/openbmc_project/inventory";
    static constexpr auto entityManagerService =
        "xyz.openbmc_project.EntityManager";
    /** @brief A longer fill is logged as a warning */
    static constexpr unsigned fillBudgetMs = 5000;

    static EmWatcher& instance();

    /** @brief Register a watch; before start() (REGISTER_EM_WATCH) */
    static void add(Watch watch);

    /** @brief Subscribe to InterfacesAdded, then fill on the event loop.
     *  Only the first call has an effect.
     */
    void start(sdbusplus::bus_t& bus, const common::Event& event);

    /** @brief The startup fill finished and onFilled callbacks ran */
    bool filled() const
    {
        return isFilled;
    }

    /** @brief Called once, from the event loop, when the fill finished */
    [[nodiscard]] std::unique_ptr<Subscription>
        onFilled(std::function<void()> callback);

    /** @brief Called after each new insert covered by filter (signal, fill
     *  or get())
     */
    [[nodiscard]] std::unique_ptr<Subscription> onAdded(Watch filter,
                                                        AddedCallback callback);

    /** @brief The cached object at path; nullptr if none */
    const CachedObject* object(std::string_view path) const;

    /** @brief The cached interface; nullptr if not cached */
    const CachedProperties* find(std::string_view path,
                                 std::string_view iface) const;

    /** @brief The cached objects under prefix (prefix + "/...") */
    std::pair<EmCache::const_iterator, EmCache::const_iterator>
        range(const std::string& prefix) const;

    /** @brief The interface from the cache, or read from EM and cached
     *
     *  Absent when EM does not publish it on path. Failed when the read
     *  failed; nothing is cached then.
     */
    requester::Coroutine get(std::string path, std::string iface,
                             Read& result);

    /** @brief Insert one interface; false if it was already cached */
    bool insert(const std::string& path, const std::string& iface,
                CachedProperties properties);

    /** @brief Read one watch's data from D-Bus (the startup fill) */
    requester::Coroutine fillWatch(const Watch& watch);

    /** @brief Drop the cache and the filled state (tests) */
    void reset();

  private:
    EmWatcher() = default;

    struct Subscriber
    {
        Watch filter;
        AddedCallback callback;
    };

    static std::vector<Watch>& registry();
    static bool covers(const Watch& watch, std::string_view path,
                       std::string_view iface);
    static bool coversPath(const Watch& watch, std::string_view path);

    void interfacesAdded(sdbusplus::message_t& msg);
    void added(const std::string& path, AddedInterfaces interfaces);
    requester::Coroutine fill();
    void finishFill();

    bool started = false;
    bool isFilled = false;
    unsigned reads = 0;
    std::unique_ptr<sdbusplus::bus::match_t> addedMatch;
    std::unique_ptr<sdeventplus::Event> loop;
    std::unique_ptr<sdeventplus::source::Defer> deferFill;
    std::unique_ptr<sdeventplus::source::Defer> deferFilled;
    std::coroutine_handle<> fillHandle;

    EmCache cache;
    unsigned nextId = 0;
    std::map<unsigned, Subscriber> addedSubscribers;
    std::map<unsigned, std::function<void()>> filledSubscribers;
};

#define EM_WATCH_CONCAT_INNER(a, b) a##b
#define EM_WATCH_CONCAT(a, b) EM_WATCH_CONCAT_INNER(a, b)

/** @brief Register what a module reads from EM, before main:
 *  REGISTER_EM_WATCH({path prefixes}, {interfaces})
 */
#define REGISTER_EM_WATCH(...)                                                 \
    static void __attribute__((constructor))                                   \
        EM_WATCH_CONCAT(_em_watch_, __COUNTER__)()                             \
    {                                                                          \
        nsm::features::EmWatcher::add(                                         \
            nsm::features::EmWatcher::Watch{__VA_ARGS__});                     \
    }

} // namespace nsm::features
