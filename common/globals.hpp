/*
 * SPDX-FileCopyrightText: Copyright (c) 2023-2024 NVIDIA CORPORATION &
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

#include <cstdint>
#include <filesystem>
#include <vector>

using std::filesystem::path;

const path inventorySystemBasePath = "/xyz/openbmc_project/inventory/system";
const path chassisInventoryBasePath =
    "/xyz/openbmc_project/inventory/system/chassis";
const path processorsInventoryBasePath =
    "/xyz/openbmc_project/inventory/system/processors/";
const path acceleratorInventoryBasePath =
    "/xyz/openbmc_project/inventory/system/accelerator";
const path dimmInventoryBasePath = "/xyz/openbmc_project/inventory/system/dimm";
const path boardInventoryBasePath =
    "/xyz/openbmc_project/inventory/system/board";
const path totalGpuPowerSensorPath =
    "/xyz/openbmc_project/sensors/power/HGX_Chassis_0_TotalGPU_Power_0";
const path sensorsBasePath = "/xyz/openbmc_project/sensors";
const path powerSuppliesInventoryBasePath =
    "/xyz/openbmc_project/inventory/system/PowerSubsystem/PowerSupplies";
const path controlBasePath = "/xyz/openbmc_project/control";
const path totalGpuPowerControlPath = controlBasePath / "TotalGPU_Power_0";
const path fabricsInventoryBasePath =
    "/xyz/openbmc_project/inventory/system/fabrics";
const path networkAdaptersSubPath = "NetworkAdapters";
const path fabricSwitchesSubPath = "Switches";
const path firmwareInventoryBasePath = "/xyz/openbmc_project/software";
const path sotwareInventoryBasePath = "/xyz/openbmc_project/inventory_software";
const path redfishChassisBasePath = "/redfish/v1/Chassis";
const path debugTokenObjectBasePath = "/xyz/openbmc_project/debug_token";
const path progressCountersObjectBasePath =
    "/xyz/openbmc_project/progress_counters";

const std::string nullDate = "0000-00-00T00:00:00Z";

constexpr const int64_t SD_EVENT_SOURCE_MAX_PRIORITY =
    std::numeric_limits<int64_t>().min();

constexpr const int64_t SD_EVENT_SOURCE_NORMAL_PRIORITY = 0;
