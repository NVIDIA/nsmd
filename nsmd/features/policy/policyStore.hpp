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

#include "features/discovery/emWatcher.hpp"
#include "features/feature.hpp"

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace nsm::features
{

/** @brief Cache of the platform policy (NSM_Policy records)
 *
 *  load() is called at the start of each readiness round. It reads the
 *  NSM_Policy records from the EM cache; it makes no D-Bus call. A record
 *  already loaded is kept as it is (one-way flow); a new record is added and
 *  applies to devices created from then on.
 */
class PolicyStore
{
  public:
    /** @brief Result of one load */
    struct Load
    {
        /** @brief NSM_Policy records in the cache */
        unsigned records = 0;
        /** @brief Records read for the first time */
        unsigned added = 0;
    };

    PolicyStore() = default;
    PolicyStore(const PolicyStore&) = delete;
    PolicyStore& operator=(const PolicyStore&) = delete;

    /** @brief Read the NSM_Policy records not loaded yet from the EM cache */
    Load load();

    /** @brief Overrides of the entries of this Kind that list the device, or
     *  list no devices, in entry index order
     */
    std::vector<Override> overridesFor(std::string_view kind,
                                       std::string_view name) const;

    /** @brief TemplateValues of the entries of this Kind that list the
     *  device, or list no devices; a later entry's value wins
     */
    std::map<std::string, dbus::Value>
        templateValuesFor(std::string_view kind, std::string_view name) const;

  private:
    struct Entry
    {
        bool allDevices = false;
        std::set<std::string, std::less<>> devices;
        std::vector<Override> overrides;
        std::map<std::string, dbus::Value> templateValues;
    };

    void loadRecord(const std::string& path, const CachedObject& object);

    /** @brief Records read already, by path */
    std::set<std::string, std::less<>> loaded;
    /** @brief Kind -> entries, in index order */
    std::map<std::string, std::vector<Entry>, std::less<>> byKind;
    /** @brief Kind -> path of the record that owns it */
    std::map<std::string, std::string> kindOwner;
};

} // namespace nsm::features
