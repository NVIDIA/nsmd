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
#include "test/mockDBusHandler.hpp"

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
using ::testing::Return;

namespace
{

constexpr auto em = EmWatcher::entityManagerService;
constexpr auto root = "/xyz/openbmc_project/inventory/system/topology";
constexpr auto fabricPath =
    "/xyz/openbmc_project/inventory/system/topology/Fabric_0";
constexpr auto hostIface = "xyz.openbmc_project.Configuration.FabricHost";
constexpr auto otherIface = "xyz.openbmc_project.Configuration.Other";

} // namespace

class EmWatcherTest : public ::testing::Test, public utils::DBusTest
{
  protected:
    EmWatcher& watcher = EmWatcher::instance();
    std::vector<EmWatcher::Watch> savedRegistry = EmWatcher::registry();

    ~EmWatcherTest() override
    {
        watcher.reset();
        EmWatcher::registry() = savedRegistry;
        ::testing::Mock::VerifyAndClearExpectations(&mockDBus);
    }

    static void finished(const requester::Coroutine& co)
    {
        EXPECT_TRUE(co.done());
        EXPECT_FALSE(co.exception());
    }

    EmWatcher::Read get(const std::string& path, const std::string& iface)
    {
        EmWatcher::Read result = EmWatcher::Read::Failed;
        auto co = watcher.get(path, iface, result);
        finished(co);
        return result;
    }
};

TEST_F(EmWatcherTest, FillWatch_CachesEmInterfacesUnderPrefix)
{
    EXPECT_CALL(mockDBus, getSubtree(root, 0, IsEmpty()))
        .WillOnce(Return(GetSubTreeResponse{
            {fabricPath,
             {{em,
               {hostIface, "org.freedesktop.DBus.Properties", otherIface}},
              {"xyz.openbmc_project.Other", {"xyz.openbmc_project.Foo"}}}}}));
    utils::MockDbusAsync::propertyMap(fabricPath, hostIface)["Device"] =
        "HGX_NVSwitch_0"s;
    // otherIface has no data: its GetAll fails

    auto co = watcher.fillWatch({{root}, {}});
    finished(co);

    const auto* host = watcher.find(fabricPath, hostIface);
    ASSERT_TRUE(host);
    EXPECT_EQ(std::get<std::string>(host->at("Device")), "HGX_NVSwitch_0");
    EXPECT_FALSE(
        watcher.find(fabricPath, "org.freedesktop.DBus.Properties"));
    EXPECT_FALSE(watcher.find(fabricPath, otherIface));
    EXPECT_FALSE(watcher.find(fabricPath, "xyz.openbmc_project.Foo"));
}

TEST_F(EmWatcherTest, FillWatch_InterfaceFilter_OthersSkipped)
{
    EXPECT_CALL(mockDBus, getSubtree(EmWatcher::inventoryRoot, 0,
                                     ElementsAre(hostIface)))
        .WillOnce(Return(GetSubTreeResponse{
            {fabricPath, {{em, {hostIface, otherIface}}}}}));
    utils::MockDbusAsync::propertyMap(fabricPath, hostIface)["Device"] = "a"s;
    utils::MockDbusAsync::propertyMap(fabricPath, otherIface)["X"] = "b"s;

    auto co = watcher.fillWatch({{}, {hostIface}});
    finished(co);

    EXPECT_TRUE(watcher.find(fabricPath, hostIface));
    EXPECT_FALSE(watcher.find(fabricPath, otherIface));
}

TEST_F(EmWatcherTest, FillWatch_AlreadyCached_NotReplaced)
{
    watcher.insert(fabricPath, hostIface, {{"Device", "cached"s}});
    EXPECT_CALL(mockDBus, getSubtree(root, 0, IsEmpty()))
        .WillOnce(Return(
            GetSubTreeResponse{{fabricPath, {{em, {hostIface}}}}}));
    utils::MockDbusAsync::propertyMap(fabricPath, hostIface)["Device"] =
        "read"s;

    auto co = watcher.fillWatch({{root}, {}});
    finished(co);

    EXPECT_EQ(std::get<std::string>(
                  watcher.find(fabricPath, hostIface)->at("Device")),
              "cached");
}

TEST_F(EmWatcherTest, FillWatch_NothingPublished_NoData)
{
    EXPECT_CALL(mockDBus, getSubtree(root, 0, IsEmpty()))
        .WillOnce(::testing::Throw(std::runtime_error("ResourceNotFound")));

    auto co = watcher.fillWatch({{root}, {}});
    finished(co);
    EXPECT_TRUE(watcher.cache.empty());
}

TEST_F(EmWatcherTest, Insert_SecondTimeIgnored)
{
    EXPECT_TRUE(watcher.insert(fabricPath, hostIface, {{"Device", "a"s}}));
    EXPECT_FALSE(watcher.insert(fabricPath, hostIface, {{"Device", "b"s}}));
    EXPECT_EQ(std::get<std::string>(
                  watcher.find(fabricPath, hostIface)->at("Device")),
              "a");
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
    watcher.insert("/xyz/openbmc_project/inventory/system/board/X", hostIface,
                   {});
    watcher.insert(fabricPath, hostIface, {});
    ASSERT_EQ(calls.size(), 1u);
    EXPECT_EQ(calls[0], std::string(fabricPath) + " " + hostIface);

    subscription.reset();
    watcher.insert(fabricPath + "/Zones"s, hostIface, {});
    EXPECT_EQ(calls.size(), 1u);
}

TEST_F(EmWatcherTest, Added_OnlyCoveredInterfacesCached)
{
    EmWatcher::registry() = {{{root}, {}}};
    AddedInterfaces interfaces;
    interfaces[hostIface]["Device"] = "a"s;
    watcher.added(fabricPath, interfaces);
    watcher.added("/xyz/openbmc_project/inventory/system/board/X", interfaces);

    EXPECT_TRUE(watcher.find(fabricPath, hostIface));
    EXPECT_FALSE(watcher.object("/xyz/openbmc_project/inventory/system/board/X"));
}

TEST_F(EmWatcherTest, Get_Cached_Found)
{
    watcher.insert(fabricPath, hostIface, {});
    EXPECT_EQ(get(fabricPath, hostIface), EmWatcher::Read::Found);
}

TEST_F(EmWatcherTest, Get_NotPublished_Absent)
{
    utils::MockDbusAsync::serviceMap() = {{em, dbus::Interfaces{otherIface}}};
    EXPECT_EQ(get(fabricPath, hostIface), EmWatcher::Read::Absent);
    EXPECT_FALSE(watcher.find(fabricPath, hostIface));
}

TEST_F(EmWatcherTest, Get_Published_ReadAndCached)
{
    utils::MockDbusAsync::serviceMap() = {{em, dbus::Interfaces{hostIface}}};
    utils::MockDbusAsync::propertyMap(fabricPath, hostIface)["Device"] = "a"s;
    int added = 0;
    auto subscription = watcher.onAdded(
        {}, [&added](const std::string&, const std::string&) { ++added; });

    EXPECT_EQ(get(fabricPath, hostIface), EmWatcher::Read::Found);
    EXPECT_TRUE(watcher.find(fabricPath, hostIface));
    EXPECT_EQ(added, 1);
}

TEST_F(EmWatcherTest, Get_ReadFails_FailedNothingCached)
{
    utils::MockDbusAsync::serviceMap() = {{em, dbus::Interfaces{hostIface}}};
    EXPECT_EQ(get(fabricPath, hostIface), EmWatcher::Read::Failed);
    EXPECT_FALSE(watcher.find(fabricPath, hostIface));
}

TEST_F(EmWatcherTest, FinishFill_CallbacksOnce)
{
    int calls = 0;
    int cancelledCalls = 0;
    auto subscription = watcher.onFilled([&calls]() { ++calls; });
    auto cancelled =
        watcher.onFilled([&cancelledCalls]() { ++cancelledCalls; });
    cancelled.reset();

    EXPECT_FALSE(watcher.filled());
    watcher.finishFill();
    watcher.finishFill();
    EXPECT_TRUE(watcher.filled());
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(cancelledCalls, 0);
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
}

TEST_F(EmWatcherTest, ToPropertyMap_DropsFeatureOverrides)
{
    CachedProperties properties{{"Name", "a"s},
                                {"Power", FeatureOverrides{{"Enabled", true}}}};
    auto map = toPropertyMap(properties);
    ASSERT_EQ(map.size(), 1u);
    EXPECT_EQ(std::get<std::string>(map.at("Name")), "a");
}

TEST_F(EmWatcherTest, Reset_DropsCacheAndFilled)
{
    watcher.insert(fabricPath, hostIface, {});
    watcher.finishFill();
    watcher.reset();
    EXPECT_FALSE(watcher.object(fabricPath));
    EXPECT_FALSE(watcher.filled());
}
