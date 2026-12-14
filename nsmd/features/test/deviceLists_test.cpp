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

#include "features/devices/baseboard.hpp"
#include "features/devices/baseboard_sma.hpp"
#include "features/devices/bluefield.hpp"
#include "features/devices/bluefield_sma.hpp"
#include "features/devices/bmc_erot.hpp"
#include "features/devices/bmc_hpm_sma.hpp"
#include "features/devices/bmc_irot.hpp"
#include "features/devices/cpu.hpp"
#include "features/devices/cx_io.hpp"
#include "features/devices/cx_nic.hpp"
#include "features/devices/cx_sma.hpp"
#include "features/devices/gpu.hpp"
#include "features/devices/gpu_sma.hpp"
#include "features/devices/gpu_sxm.hpp"
#include "features/devices/hmc_erot.hpp"
#include "features/devices/hmc_hpm_sma.hpp"
#include "features/devices/nvlink_mgmt_nic.hpp"
#include "features/devices/nvswitch.hpp"
#include "features/devices/nvswitch_sma.hpp"
#include "features/devices/storage_backplane_sma.hpp"
#include "features/devices/sxm_sma.hpp"
#include "features/overrides/overrideApply.hpp"
#include "features/paramTemplates.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include <gtest/gtest.h>

using namespace nsm::features;
using namespace std::string_literals;

namespace
{

struct NamedList
{
    const char* name;
    FeatureList (*build)();
    bool mayBeEmpty;
};

// mayBeEmpty: lists that are placeholders today (no features yet)
const std::vector<NamedList>& allLists()
{
    static const std::vector<NamedList> lists = {
        {"gpu", gpuFeatures, false},
        {"cpu", cpuFeatures, false},
        {"nvswitch", nvswitchFeatures, false},
        {"baseboard", baseboardFeatures, true},
        {"erot", erotFeatures, true},
        {"bmc_irot", irotFeatures, false},
        {"cx", cxFeatures, true},
        {"bluefield_nic", bluefieldFeatures, false},
        {"cx9_nic", cxNicFeatures, false},
        {"nvlink_mgmt_nic", nvlinkMgmtNicFeatures, false},
        {"cx9_io", cxIoFeatures, false},
        {"bluefield_sma", bluefieldSmaFeatures, false},
        {"cx_sma", cxSmaFeatures, false},
        {"gpu_sxm", gpuSxmFeatures, false},
        {"gpu_sma", gpuSmaFeatures, false},
        {"sxm_sma", sxmSmaFeatures, false},
        {"nvswitch_sma", nvswitchSmaFeatures, false},
        {"hmc_hpm_sma", hmcHpmSmaFeatures, false},
        {"bmc_hpm_sma", bmcHpmSmaFeatures, false},
        {"baseboard_sma", baseboardSmaFeatures, false},
        {"storage_backplane_sma", storageBackplaneSmaFeatures, false},
        {"hmc_erot", hmcErotFeatures, false},
        {"bmc_erot", bmcErotFeatures, false},
    };
    return lists;
}

/** @brief Names of the "{...}" tokens in a text */
void collectTokens(const std::string& text, std::set<std::string>& names)
{
    size_t pos = 0;
    while ((pos = text.find('{', pos)) != std::string::npos)
    {
        auto close = text.find('}', pos + 1);
        if (close == std::string::npos)
        {
            return;
        }
        names.insert(text.substr(pos + 1, close - pos - 1));
        pos = close + 1;
    }
}

/** @brief A device whose variables cover every token of the feature, so
 *  resolving can fail only because of a malformed template or binding
 */
DeviceContext deviceFor(const Feature& feature)
{
    DeviceContext dev;
    dev.name = "HGX_DEV_0";
    dev.kind = "test";
    dev.instance = 1;
    dev.platformPrefix = "HGX_";
    dev.parentChassis = "board/HGX_Parent_0";

    for (const auto& [key, param] : feature.params)
    {
        if (!param.var.empty() && param.var.size() > 2)
        {
            auto name = param.var.substr(1, param.var.size() - 2);
            if (!isBuiltinVariable(name))
            {
                // The declared type is the type the creator needs
                dev.variables[name] = param.value;
            }
        }
    }
    std::set<std::string> names;
    for (const auto& [key, param] : feature.params)
    {
        if (!param.var.empty())
        {
            continue;
        }
        if (const auto* text = std::get_if<std::string>(&param.value))
        {
            collectTokens(*text, names);
        }
        else if (const auto* texts =
                     std::get_if<std::vector<std::string>>(&param.value))
        {
            for (const auto& t : *texts)
            {
                collectTokens(t, names);
            }
        }
    }
    for (const auto& name : names)
    {
        if (!isBuiltinVariable(name) && !dev.variables.contains(name))
        {
            dev.variables[name] = "x"s;
        }
    }
    return dev;
}

} // namespace

TEST(DeviceListsTest, EveryListBuilds_AndIsNotEmptyUnlessPlaceholder)
{
    for (const auto& l : allLists())
    {
        SCOPED_TRACE(l.name);
        auto list = l.build();
        if (!l.mayBeEmpty)
        {
            EXPECT_FALSE(list.empty());
        }
    }
}

TEST(DeviceListsTest, FeatureIdsAreUniqueAndNonEmptyWithinEachList)
{
    for (const auto& l : allLists())
    {
        SCOPED_TRACE(l.name);
        std::set<std::string> ids;
        for (const auto& f : l.build())
        {
            EXPECT_FALSE(f.id.empty());
            EXPECT_TRUE(ids.insert(std::string(f.id)).second)
                << "duplicate feature id " << f.id;
        }
    }
}

TEST(DeviceListsTest, EveryFeatureHasACreator)
{
    for (const auto& l : allLists())
    {
        SCOPED_TRACE(l.name);
        for (const auto& f : l.build())
        {
            EXPECT_NE(f.create, nullptr) << "feature " << f.id;
        }
    }
}

TEST(DeviceListsTest, EveryFeatureParamsResolve_WithoutDroppedOptionals)
{
    for (const auto& l : allLists())
    {
        for (const auto& f : l.build())
        {
            SCOPED_TRACE(std::string(l.name) + "/" + std::string(f.id));
            auto dev = deviceFor(f);
            std::string error;
            std::vector<std::string> dropped;
            auto resolved = resolveParams(dev, f.params, error, dropped);
            EXPECT_TRUE(resolved.has_value()) << error;
            EXPECT_TRUE(dropped.empty());
            if (resolved)
            {
                EXPECT_EQ(resolved->size(), f.params.size());
            }
        }
    }
}

TEST(DeviceListsTest, EveryNonEmptyListEnablesAtLeastOneFeature)
{
    // A feature may be off by default (enabled per platform by an override)
    // but a list that creates nothing is a mistake
    for (const auto& l : allLists())
    {
        SCOPED_TRACE(l.name);
        auto list = l.build();
        if (list.empty())
        {
            continue;
        }
        EXPECT_TRUE(std::any_of(list.begin(), list.end(),
                                [](const Feature& f) { return f.enabled; }));
    }
}

TEST(DeviceListsTest, DeclaredOptionalKeys_DoNotCollideWithParams)
{
    for (const auto& l : allLists())
    {
        SCOPED_TRACE(l.name);
        for (const auto& f : l.build())
        {
            for (const auto& [key, value] : f.optional)
            {
                EXPECT_FALSE(f.params.contains(key))
                    << "feature " << f.id << " key " << key;
            }
        }
    }
}

TEST(DeviceListsTest, ListsAreBuiltFreshEveryTime)
{
    // Coordinator copies the defaults per device; two builds must not share
    // state
    auto a = gpuFeatures();
    auto b = gpuFeatures();
    ASSERT_EQ(a.size(), b.size());
    ASSERT_FALSE(a.empty());
    a[0].enabled = false;
    EXPECT_TRUE(b[0].enabled);
}

TEST(DeviceListsTest, Gpu_GPUSWInventory_AcceptsProcessorPathOverrides)
{
    auto features = gpuFeatures();
    auto it = std::ranges::find_if(
        features, [](const Feature& f) { return f.id == "GPUSWInventory"; });
    ASSERT_NE(it, features.end());

    // Declared but unset: the creator falls back to its built-in defaults
    EXPECT_FALSE(it->params.contains("DeviceNameToken"));
    EXPECT_FALSE(it->params.contains("ProcessorBasePath"));

    std::string error;
    EXPECT_TRUE(applyOverride(*it, "DeviceNameToken",
                              dbus::Value{"Accelerator_"s}, error))
        << error;
    EXPECT_TRUE(applyOverride(
        *it, "ProcessorBasePath",
        dbus::Value{"/xyz/openbmc_project/inventory/system/accelerator/"s},
        error))
        << error;
    EXPECT_EQ(std::get<std::string>(it->params.at("DeviceNameToken").value),
              "Accelerator_");
    EXPECT_FALSE(
        applyOverride(*it, "DeviceNameToken", dbus::Value{uint64_t{1}}, error));
}

TEST(DeviceListsTest, IRoT_SkuSlotParams_HaveOneEntryPerSlot)
{
    auto features = irotFeatures();
    const Feature* slots = nullptr;
    for (const auto& feature : features)
    {
        if (feature.params.contains("SlotSkuInventoryPath"))
        {
            slots = &feature;
        }
    }
    ASSERT_NE(slots, nullptr);

    auto sizeOf = [&](const char* key) {
        const auto& value = slots->params.at(key).value;
        if (const auto* u = std::get_if<std::vector<uint64_t>>(&value))
        {
            return u->size();
        }
        return std::get<std::vector<std::string>>(value).size();
    };
    const auto slotCount = sizeOf("SlotSkuInventoryPath");
    EXPECT_EQ(sizeOf("SlotReportSkuWithNsm"), slotCount);
    EXPECT_EQ(sizeOf("SlotUpdateSkuEnabled"), slotCount);
    EXPECT_EQ(sizeOf("SlotIsRoT"), slotCount);
}

TEST(DeviceListsTest, ErotLists_DoNotDeclareDuplicateParamsAcrossFeatures)
{
    for (const auto& build : {bmcErotFeatures, hmcErotFeatures})
    {
        for (const auto& feature : build())
        {
            for (const auto& [key, param] : feature.params)
            {
                EXPECT_FALSE(feature.optional.contains(key))
                    << feature.id << "." << key;
            }
        }
    }
}

// NVSwitch chassis ContainedBy comes from the EM ParentChassis, on by default
TEST(DeviceListsTest, NVSwitch_ChassisAssociationsFromParentChassis)
{
    const auto features = nvswitchFeatures();
    auto it = std::find_if(
        features.begin(), features.end(),
        [](const Feature& f) { return f.id == "ChassisAssociations"; });
    ASSERT_TRUE(it != features.end());
    EXPECT_TRUE(it->enabled);
    EXPECT_EQ(std::get<std::string>(it->params.at("Name").value), "{device}");
    EXPECT_EQ(std::get<std::vector<std::string>>(
                  it->params.at("ParentChassisAssociationPaths").value),
              std::vector<std::string>{"{parentChassis}"});
}

// NVSwitch threshold events point at the switch under its fabric, so without
// a FabricName the feature is not created
TEST(DeviceListsTest, NVSwitch_ThresholdEventRequiresFabricName)
{
    const auto features = nvswitchFeatures();
    auto it =
        std::find_if(features.begin(), features.end(),
                     [](const Feature& f) { return f.id == "ThresholdEvent"; });
    ASSERT_TRUE(it != features.end());

    DeviceContext dev;
    dev.name = "HGX_NVSwitch_0";
    dev.platformPrefix = "HGX_";
    std::string error;
    std::vector<std::string> dropped;
    EXPECT_FALSE(resolveParams(dev, it->params, error, dropped).has_value());
    EXPECT_NE(error.find("{FabricName}"), std::string::npos) << error;

    dev.variables["FabricName"] = "HGX_NVLinkFabric_0"s;
    error.clear();
    auto resolved = resolveParams(dev, it->params, error, dropped);
    ASSERT_TRUE(resolved.has_value()) << error;
    EXPECT_EQ(std::get<std::string>(resolved->at("OriginOfCondition"))
                  .rfind("/redfish/v1/Fabrics/HGX_NVLinkFabric_0/Switches/", 0),
              0u);
}

// NVSwitch SMA leak detection is off by default; a platform enables it
TEST(DeviceListsTest, NVSwitchSma_LeakDetectionDisabledByDefault)
{
    const auto features = nvswitchSmaFeatures();
    auto it =
        std::find_if(features.begin(), features.end(),
                     [](const Feature& f) { return f.id == "LeakDetection"; });
    ASSERT_TRUE(it != features.end());
    EXPECT_FALSE(it->enabled);
    EXPECT_EQ(std::get<std::string>(it->params.at("ChassisName").value),
              "Chassis_0");
    EXPECT_EQ(
        std::get<std::vector<uint64_t>>(it->params.at("SensorIdMap").value),
        std::vector<uint64_t>{4});
}

TEST(DeviceListsTest, IssuIsDeclaredAndOffByDefaultForCpuAndGpu)
{
    // ISSU is enabled per platform by an override: the RoT feature declares
    // ISSUEnabled, off
    for (auto build : {cpuFeatures, gpuFeatures})
    {
        const auto list = build();
        const auto rot =
            std::find_if(list.begin(), list.end(),
                         [](const Feature& f) { return f.id == "RoT"; });
        ASSERT_NE(rot, list.end());
        ASSERT_TRUE(rot->params.contains("ISSUEnabled"));
        EXPECT_FALSE(std::get<bool>(rot->params.at("ISSUEnabled").value));
    }
}
