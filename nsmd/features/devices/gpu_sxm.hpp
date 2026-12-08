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

#include "features/creators.hpp"
#include "features/feature.hpp"

#include <string>

namespace nsm::features
{

/** @brief Features of a GPU SXM module chassis, the container of the GPU,
 *  served through the GPU endpoint; in creation order
 */
inline FeatureList gpuSxmFeatures()
{
    using namespace std::string_literals;

    FeatureList features;

    // Chassis: Common.UUID and MCTP.UUID
    features.push_back({.id = "Chassis",
                        .create = createChassisFeature,
                        .params = {{"Name", "{device}"s}}});
    // ContainedBy; Contains for the GPU and its SXM SMA comes from their
    // own ParentChassisAssociationPaths
    features.push_back(
        {.id = "ChassisAssociations",
         .create = createChassisAssociationsFeature,
         .params = {{"Name", "{device}"s},
                    {"ParentChassisAssociationPaths",
                     std::vector<std::string>{"{parentChassis}"}}}});

    // Chassis attributes; SKU and Health are always created
    features.push_back(
        {.id = "ChassisAttributes",
         .create = createChassisAttributesFeature,
         .params = {
             {"Name", "{device}"s},
             {"AssetInformationAvailable", true},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Slot"s},
             {"LocationCode", optVar<std::string>("{LocationCode}")},
             {"ChassisType",
              "xyz.openbmc_project.Inventory.Item.Chassis.ChassisType.Module"s}}});

    // Assemblies, numbered Assembly0, Assembly1, ... over the
    // enabled ones in this order
    features.push_back(
        {.id = "ChassisAssemblyBoard",
         .create = createChassisAssemblyFeature,
         .params = {
             {"AssemblyType", "Board"s},
             {"Name", "GPU Board Assembly"s},
             {"PhysicalContext",
              "xyz.openbmc_project.Inventory.Decorator.Area.PhysicalContextType.GPU"s},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s}}});
    features.push_back(
        {.id = "ChassisAssemblyFRU",
         .create = createChassisAssemblyFeature,
         .params = {
             {"AssemblyType", "FRU"s},
             {"Name", "GPU FRU Assembly"s},
             {"PhysicalContext",
              "xyz.openbmc_project.Inventory.Decorator.Area.PhysicalContextType.GPU"s},
             {"LocationType",
              "xyz.openbmc_project.Inventory.Decorator.Location.LocationTypes.Embedded"s}}});

    return features;
}

} // namespace nsm::features
