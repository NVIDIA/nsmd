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

#include "libnsm/base.h"

#include "features/overrides/overrideDecode.hpp"
#include "mockEmWatcherDbus.hpp"
#include "test/mockDBusHandler.hpp"

#include <cerrno>
#include <string>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#define private public
#include "features/discovery/emWatcher.hpp"
#undef private

using namespace nsm;
using namespace nsm::features;
using namespace std::string_literals;
using ::testing::ElementsAre;
using ::testing::IsEmpty;

namespace
{

constexpr auto root = "/xyz/openbmc_project/inventory/system/topology";
constexpr auto fabricPath =
    "/xyz/openbmc_project/inventory/system/topology/Fabric_0";
constexpr auto boardPath = "/xyz/openbmc_project/inventory/system/board/X";
constexpr auto platformPath =
    "/xyz/openbmc_project/inventory/system/platform/P";
constexpr auto hostIface = "xyz.openbmc_project.Configuration.FabricHost";
constexpr auto otherIface = "xyz.openbmc_project.Configuration.Other";
// What sd-bus reports when a method call times out
constexpr auto timeoutName = "org.freedesktop.DBus.Error.NoReply";
constexpr auto timeoutMessage = "Method call timed out";

} // namespace

class EmWatcherTest : public ::testing::Test, public utils::DBusTest
{
  protected:
    EmWatcher& watcher = EmWatcher::instance();
    std::vector<EmWatcher::Watch> savedRegistry = EmWatcher::registry();
    std::vector<std::string> readiness;
    std::unique_ptr<EmWatcher::Subscription> readinessSubscription =
        watcher.onReadiness(
            [this](const std::string& path) { readiness.push_back(path); });

    EmWatcherTest()
    {
        watcher.reset();
        test::managedObjectsErrors().clear();
        test::managedObjectsCalls() = 0;
        // Topology objects and the readiness marker
        EmWatcher::registry() = {{{root}, {}},
                                 {{}, {topologyReadinessInterface}}};
    }

    ~EmWatcherTest() override
    {
        readinessSubscription.reset();
        watcher.reset();
        test::managedObjectsErrors().clear();
        EmWatcher::registry() = savedRegistry;
    }

    static void finished(const requester::Coroutine& co)
    {
        EXPECT_TRUE(co.done());
        EXPECT_FALSE(co.exception());
    }

    void snapshot()
    {
        auto co = watcher.takeSnapshot();
        finished(co);
    }

    static AddedInterfaces marker()
    {
        AddedInterfaces interfaces;
        interfaces[topologyReadinessInterface];
        return interfaces;
    }
};

TEST_F(EmWatcherTest, Snapshot_CachesWatchedInterfacesOnly)
{
    utils::MockDbusAsync::propertyMap(fabricPath,
                                      hostIface)["Device"] = "HGX_NVSwitch_0"s;
    utils::MockDbusAsync::propertyMap(fabricPath,
                                      "org.freedesktop.DBus.Properties");
    utils::MockDbusAsync::propertyMap(boardPath, otherIface)["X"] = "b"s;

    snapshot();

    EXPECT_EQ(watcher.snapshot(), EmWatcher::Snapshot::Done);
    EXPECT_EQ(test::managedObjectsCalls(), 1u);
    const auto* host = watcher.find(fabricPath, hostIface);
    ASSERT_TRUE(host);
    EXPECT_EQ(std::get<std::string>(host->at("Device")), "HGX_NVSwitch_0");
    EXPECT_FALSE(watcher.find(fabricPath, "org.freedesktop.DBus.Properties"));
    EXPECT_FALSE(watcher.object(boardPath));
}

TEST_F(EmWatcherTest, Snapshot_InterfacePrefix_Kept)
{
    EmWatcher::registry() = {{{}, {otherIface}, {"x.Entry"}}};
    utils::MockDbusAsync::propertyMap(boardPath, "x.Entry0")["A"] = "a"s;
    utils::MockDbusAsync::propertyMap(boardPath, "x.Entry1")["A"] = "b"s;
    utils::MockDbusAsync::propertyMap(boardPath, "x.Other")["A"] = "c"s;

    snapshot();

    EXPECT_TRUE(watcher.find(boardPath, "x.Entry0"));
    EXPECT_TRUE(watcher.find(boardPath, "x.Entry1"));
    EXPECT_FALSE(watcher.find(boardPath, "x.Other"));
}

TEST_F(EmWatcherTest, Snapshot_AlreadyCached_NotReplaced)
{
    watcher.insert(fabricPath, hostIface, {{"Device", "cached"s}});
    utils::MockDbusAsync::propertyMap(fabricPath,
                                      hostIface)["Device"] = "read"s;

    snapshot();

    EXPECT_EQ(std::get<std::string>(
                  watcher.find(fabricPath, hostIface)->at("Device")),
              "cached");
}

TEST_F(EmWatcherTest, Snapshot_TimeoutOnce_RetriedAndDone)
{
    test::managedObjectsErrors().push_back(
        {ETIMEDOUT, timeoutName, timeoutMessage});
    utils::MockDbusAsync::propertyMap(fabricPath, hostIface)["Device"] = "a"s;

    snapshot();

    EXPECT_EQ(test::managedObjectsCalls(), 2u);
    EXPECT_EQ(watcher.snapshot(), EmWatcher::Snapshot::Done);
    EXPECT_TRUE(watcher.find(fabricPath, hostIface));
}

TEST_F(EmWatcherTest, Snapshot_TimeoutTwice_Failed)
{
    test::managedObjectsErrors().push_back(
        {ETIMEDOUT, timeoutName, timeoutMessage});
    test::managedObjectsErrors().push_back(
        {ETIMEDOUT, timeoutName, timeoutMessage});

    snapshot();

    EXPECT_EQ(test::managedObjectsCalls(), 2u);
    EXPECT_EQ(watcher.snapshot(), EmWatcher::Snapshot::Failed);
}

TEST_F(EmWatcherTest, Snapshot_OtherError_NotRetried)
{
    test::managedObjectsErrors().push_back(
        {EHOSTUNREACH, "org.freedesktop.DBus.Error.ServiceUnknown", "gone"});

    snapshot();

    EXPECT_EQ(test::managedObjectsCalls(), 1u);
    EXPECT_EQ(watcher.snapshot(), EmWatcher::Snapshot::Failed);
}

TEST_F(EmWatcherTest, Snapshot_PeerGone_RetriedOnce)
{
    // A peer that left without replying is also NoReply/ETIMEDOUT: one retry
    test::managedObjectsErrors().push_back(
        {ETIMEDOUT, timeoutName, "Remote peer disconnected"});
    utils::MockDbusAsync::propertyMap(fabricPath, hostIface)["Device"] = "a"s;

    snapshot();

    EXPECT_EQ(test::managedObjectsCalls(), 2u);
    EXPECT_EQ(watcher.snapshot(), EmWatcher::Snapshot::Done);
    EXPECT_TRUE(watcher.find(fabricPath, hostIface));
}

TEST_F(EmWatcherTest, Snapshot_TimeoutNameWithOtherErrno_NotRetried)
{
    // The errno decides: a NoReply name without ETIMEDOUT is another error
    test::managedObjectsErrors().push_back({EIO, timeoutName, "io"});

    snapshot();

    EXPECT_EQ(test::managedObjectsCalls(), 1u);
    EXPECT_EQ(watcher.snapshot(), EmWatcher::Snapshot::Failed);
}

TEST_F(EmWatcherTest, Readiness_InSnapshot_OneEvent)
{
    utils::MockDbusAsync::propertyMap(platformPath, topologyReadinessInterface);

    snapshot();

    EXPECT_THAT(readiness, ElementsAre(platformPath));
}

TEST_F(EmWatcherTest, Readiness_BeforeSnapshotEnds_HeldThenReleased)
{
    watcher.added(platformPath, marker());
    EXPECT_THAT(readiness, IsEmpty());

    snapshot();

    EXPECT_THAT(readiness, ElementsAre(platformPath));
}

TEST_F(EmWatcherTest, Readiness_HeldAndInSnapshot_BothReleased)
{
    watcher.added(platformPath, marker());
    utils::MockDbusAsync::propertyMap(platformPath, topologyReadinessInterface);

    snapshot();

    // The coordinator merges them into one round
    EXPECT_THAT(readiness, ElementsAre(platformPath, platformPath));
}

TEST_F(EmWatcherTest, Readiness_AfterFailedSnapshot_Released)
{
    test::managedObjectsErrors().push_back(
        {EHOSTUNREACH, "org.freedesktop.DBus.Error.ServiceUnknown", "gone"});
    watcher.added(platformPath, marker());

    snapshot();

    EXPECT_THAT(readiness, ElementsAre(platformPath));
}

TEST_F(EmWatcherTest, Readiness_RepeatedMarker_EventEachTime)
{
    snapshot();
    watcher.added(platformPath, marker());
    watcher.added(platformPath, marker());

    // Cached once, but every arrival is an event (EM restart)
    EXPECT_THAT(readiness, ElementsAre(platformPath, platformPath));
    EXPECT_TRUE(watcher.find(platformPath, topologyReadinessInterface));
}

TEST_F(EmWatcherTest, Readiness_RecordsBeforeMarkerAreCached)
{
    snapshot();
    std::vector<bool> cachedAtEvent;
    auto subscription = watcher.onReadiness([&](const std::string&) {
        cachedAtEvent.push_back(watcher.find(fabricPath, hostIface) != nullptr);
    });
    AddedInterfaces record;
    record[hostIface]["Device"] = "a"s;
    watcher.added(fabricPath, record);
    watcher.added(platformPath, marker());

    EXPECT_THAT(cachedAtEvent, ElementsAre(true));
}

TEST_F(EmWatcherTest, Readiness_Cancelled_NotCalled)
{
    readinessSubscription.reset();
    snapshot();
    watcher.added(platformPath, marker());
    EXPECT_THAT(readiness, IsEmpty());
}

TEST_F(EmWatcherTest, Insert_SecondTimeIgnored)
{
    EXPECT_TRUE(watcher.insert(fabricPath, hostIface, {{"Device", "a"s}}));
    EXPECT_FALSE(watcher.insert(fabricPath, hostIface, {{"Device", "b"s}}));
    EXPECT_EQ(std::get<std::string>(
                  watcher.find(fabricPath, hostIface)->at("Device")),
              "a");
}

TEST_F(EmWatcherTest, Insert_SameOrChangedValue_FirstKept)
{
    EXPECT_TRUE(watcher.insert(fabricPath, hostIface, {{"Device", "a"s}}));

    // Same value again (signal before the snapshot, EM restart)
    EXPECT_FALSE(watcher.insert(fabricPath, hostIface, {{"Device", "a"s}}));
    // Changed value (EM republished different data): logged, not applied
    EXPECT_FALSE(watcher.insert(fabricPath, hostIface,
                                {{"Device", "b"s}, {"Extra", "x"s}}));

    const auto* kept = watcher.find(fabricPath, hostIface);
    ASSERT_NE(kept, nullptr);
    EXPECT_EQ(kept->size(), 1u);
    EXPECT_EQ(std::get<std::string>(kept->at("Device")), "a");
}

TEST_F(EmWatcherTest, OnAdded_FilteredAndCancelled)
{
    std::vector<std::string> calls;
    auto subscription = watcher.onAdded(
        {{root}, {hostIface}},
        [&calls](const std::string& path, const std::string& iface) {
        calls.push_back(path + " " + iface);
    });

    watcher.insert(fabricPath, hostIface, {});
    watcher.insert(fabricPath, otherIface, {});
    watcher.insert(boardPath, hostIface, {});
    watcher.insert(fabricPath, hostIface, {});
    ASSERT_EQ(calls.size(), 1u);
    EXPECT_EQ(calls[0], std::string(fabricPath) + " " + hostIface);

    subscription.reset();
    watcher.insert(fabricPath + "/Zones"s, hostIface, {});
    EXPECT_EQ(calls.size(), 1u);
}

TEST_F(EmWatcherTest, Added_OnlyCoveredInterfacesCached)
{
    AddedInterfaces interfaces;
    interfaces[hostIface]["Device"] = "a"s;
    watcher.added(fabricPath, interfaces);
    watcher.added(boardPath, interfaces);

    EXPECT_TRUE(watcher.find(fabricPath, hostIface));
    EXPECT_FALSE(watcher.object(boardPath));
}

TEST_F(EmWatcherTest, Range_OnlyUnderPrefix)
{
    watcher.insert(root, hostIface, {});
    watcher.insert(fabricPath, hostIface, {});
    watcher.insert(fabricPath + "/Zones"s, hostIface, {});
    watcher.insert(root + "X"s, hostIface, {});

    std::vector<std::string> paths;
    auto [begin, end] = watcher.range(root);
    for (auto it = begin; it != end; ++it)
    {
        paths.push_back(it->first);
    }
    EXPECT_THAT(paths, ElementsAre(fabricPath, fabricPath + "/Zones"s));
}

TEST_F(EmWatcherTest, Covers_PrefixAndInterface)
{
    EmWatcher::Watch watch{{root}, {hostIface}};
    EXPECT_TRUE(EmWatcher::covers(watch, root, hostIface));
    EXPECT_TRUE(EmWatcher::covers(watch, fabricPath, hostIface));
    EXPECT_FALSE(EmWatcher::covers(watch, root + "X"s, hostIface));
    EXPECT_FALSE(EmWatcher::covers(watch, fabricPath, otherIface));
    EXPECT_TRUE(EmWatcher::covers({}, fabricPath, otherIface));

    EmWatcher::Watch prefixed{{}, {}, {"x.Entry"}};
    EXPECT_TRUE(EmWatcher::covers(prefixed, boardPath, "x.Entry3"));
    EXPECT_FALSE(EmWatcher::covers(prefixed, boardPath, otherIface));
}

TEST_F(EmWatcherTest, Watched_SkipsStandardInterfaces)
{
    EXPECT_TRUE(EmWatcher::watched(fabricPath, hostIface));
    EXPECT_FALSE(
        EmWatcher::watched(fabricPath, "org.freedesktop.DBus.Introspectable"));
    EXPECT_FALSE(EmWatcher::watched(boardPath, otherIface));
}

TEST_F(EmWatcherTest, ToPropertyMap_DropsFeatureOverrides)
{
    CachedProperties properties{{"Name", "a"s},
                                {"Power", FeatureOverrides{{"Enabled", true}}}};
    auto map = toPropertyMap(properties);
    ASSERT_EQ(map.size(), 1u);
    EXPECT_EQ(std::get<std::string>(map.at("Name")), "a");
}

TEST_F(EmWatcherTest, Reset_DropsCacheSnapshotAndHeldEvents)
{
    watcher.insert(fabricPath, hostIface, {});
    watcher.added(platformPath, marker());
    watcher.reset();
    EXPECT_FALSE(watcher.object(fabricPath));
    EXPECT_EQ(watcher.snapshot(), EmWatcher::Snapshot::Pending);

    snapshot();
    EXPECT_THAT(readiness, IsEmpty());
}
