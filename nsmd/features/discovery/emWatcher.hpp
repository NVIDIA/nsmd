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
#include <cstdint>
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

/** @brief Keeps an interface of the GetManagedObjects reply when true */
using InterfaceFilter =
    std::function<bool(std::string_view path, std::string_view iface)>;

/** @brief Result of one GetManagedObjects call on EM */
struct ManagedObjects
{
    /** @brief 0 on success, otherwise the errno of the D-Bus error (ETIMEDOUT
     *  for a timeout) */
    int error = 0;
    std::string errorName;
    std::string errorMessage;
    /** @brief Objects in the reply, kept or not */
    unsigned objects = 0;
    /** @brief Time spent parsing the reply, in ms. The parse runs on the
     *  event loop and blocks it for this long. */
    int64_t parseMs = 0;
    /** @brief The interfaces the filter kept, path -> interface -> values */
    std::map<std::string, AddedInterfaces> kept;
};

/** @struct coGetManagedObjects
 *
 *  One GetManagedObjects call on EM's ObjectManager. The reply is parsed in
 *  the reply callback, before the coroutine resumes: interfaces the filter
 *  rejects are skipped without decoding their values.
 *  The D-Bus side is in emWatcherDbus.cpp; the tests link a mock instead.
 */
struct coGetManagedObjects
{
    InterfaceFilter filter;
    ManagedObjects result;

    bool await_ready() noexcept;
    bool await_suspend(std::coroutine_handle<> handle) noexcept;

    ManagedObjects await_resume() noexcept
    {
        return std::move(result);
    }

#ifdef COVERAGE_DISABLE_COROUTINES
    // Coverage builds drop co_await: the awaiter converts to its result,
    // which the constructor has filled (the test mock does)
    operator ManagedObjects() noexcept
    {
        return std::move(result);
    }
#endif // COVERAGE_DISABLE_COROUTINES

    explicit coGetManagedObjects(InterfaceFilter filter);
};

/** @brief The only nsmd client of entity-manager
 *
 *  Modules register what they need (REGISTER_EM_WATCH). The cache is filled
 *  from EM's InterfacesAdded (sender EM only) and from one GetManagedObjects
 *  snapshot at start. It is insert-only per (path, interface): nothing is
 *  replaced or removed, so references into it stay valid. No
 *  InterfacesRemoved is handled.
 *
 *  Every TopologyReadiness arrival is a readiness event, also when the marker
 *  is already cached (EM restart). Events are held until the snapshot step
 *  has ended, then passed to the onReadiness callbacks in arrival order.
 *
 *  Everything runs on the main event loop thread; no locks.
 */
class EmWatcher
{
  public:
    /** @brief What a module needs: interfaces under path prefixes */
    struct Watch
    {
        Watch(std::vector<std::string_view> pathPrefixes = {},
              std::vector<std::string_view> interfaces = {},
              std::vector<std::string_view> interfacePrefixes = {}) :
            pathPrefixes(std::move(pathPrefixes)),
            interfaces(std::move(interfaces)),
            interfacePrefixes(std::move(interfacePrefixes))
        {}

        /** @brief Empty: anywhere under the inventory */
        std::vector<std::string_view> pathPrefixes;
        /** @brief Exact interface names; with interfacePrefixes also empty:
         *  every interface under the path prefixes */
        std::vector<std::string_view> interfaces;
        /** @brief Interface name prefixes, e.g. EM array elements <name><N> */
        std::vector<std::string_view> interfacePrefixes;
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
    using ReadinessCallback = std::function<void(const std::string& path)>;

    /** @brief State of the startup snapshot step */
    enum class Snapshot
    {
        Pending,
        Done,
        Failed
    };

    static constexpr auto inventoryRoot = "/xyz/openbmc_project/inventory";
    static constexpr auto entityManagerService =
        "xyz.openbmc_project.EntityManager";
    /** @brief Attempts of the snapshot call; the second only after a
     *  timeout */
    static constexpr unsigned snapshotAttempts = 2;

    static EmWatcher& instance();

    /** @brief Register a watch; before start() (REGISTER_EM_WATCH) */
    static void add(Watch watch);

    /** @brief Subscribe to EM's InterfacesAdded, then take the snapshot on the
     *  event loop. Only the first call has an effect.
     */
    void start(sdbusplus::bus_t& bus, const common::Event& event);

    /** @brief State of the snapshot step */
    Snapshot snapshot() const
    {
        return snapshotState;
    }

    /** @brief The snapshot step has ended (done or failed) */
    bool snapshotEnded() const
    {
        return snapshotState != Snapshot::Pending;
    }

    /** @brief Called for each readiness event, once the snapshot step has
     *  ended, with the path of the TopologyReadiness object
     */
    [[nodiscard]] std::unique_ptr<Subscription>
        onReadiness(ReadinessCallback callback);

    /** @brief Called after each new insert covered by filter */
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

    /** @brief Insert one interface; false if it was already cached */
    bool insert(const std::string& path, const std::string& iface,
                CachedProperties properties);

    /** @brief Whether a registered watch covers the interface */
    static bool watched(std::string_view path, std::string_view iface);

    /** @brief Drop the cache, the snapshot state and held events (tests) */
    void reset();

    /** @brief The snapshot step: one GetManagedObjects, retried once after a
     *  timeout. start() runs it on the event loop; tests call it directly.
     */
    requester::Coroutine takeSnapshot();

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
    static bool coversInterface(const Watch& watch, std::string_view iface);

    void interfacesAdded(sdbusplus::message_t& msg);
    void added(const std::string& path, AddedInterfaces interfaces);
    void endSnapshot(Snapshot state);
    void readinessEvent(const std::string& path);
    unsigned telemetryRecords() const;

    bool started = false;
    Snapshot snapshotState = Snapshot::Pending;
    bool readinessSeen = false;
    std::vector<std::string> heldReadiness;
    std::unique_ptr<sdbusplus::bus::match_t> addedMatch;
    std::unique_ptr<sdeventplus::Event> loop;
    std::unique_ptr<sdeventplus::source::Defer> deferSnapshot;
    std::coroutine_handle<> snapshotHandle;

    EmCache cache;
    unsigned nextId = 0;
    std::map<unsigned, Subscriber> addedSubscribers;
    std::map<unsigned, ReadinessCallback> readinessSubscribers;
};

#define EM_WATCH_CONCAT_INNER(a, b) a##b
#define EM_WATCH_CONCAT(a, b) EM_WATCH_CONCAT_INNER(a, b)

/** @brief Register what a module reads from EM, before main:
 *  REGISTER_EM_WATCH({path prefixes}, {interfaces}[, {interface prefixes}])
 */
#define REGISTER_EM_WATCH(...)                                                 \
    static void __attribute__((constructor)) EM_WATCH_CONCAT(_em_watch_,       \
                                                             __COUNTER__)()    \
    {                                                                          \
        nsm::features::EmWatcher::add(                                         \
            nsm::features::EmWatcher::Watch{__VA_ARGS__});                     \
    }

} // namespace nsm::features
