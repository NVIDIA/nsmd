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
#ifdef NVIDIA_SHMEM
#include <tal.hpp>

#include <string_view>

namespace nsm_shmem_utils
{

class SharedMemoryManager
{
  public:
    // Delete all constructors - this is a pure static class
    SharedMemoryManager() = delete;
    SharedMemoryManager(const SharedMemoryManager&) = delete;
    SharedMemoryManager& operator=(const SharedMemoryManager&) = delete;
    ~SharedMemoryManager() = delete;

    /**
     * @brief Update shared memory on success
     *
     * @param inventoryObjPath Dbus path
     * @param ifaceName interface name
     * @param propName Dbus property name
     * @param smbusData smbus data for the property
     * @param propValue dbus property value
     * @param associatedEntityPath associated entity path
     * @param definition NST catalog constant of this value (producer
     *        contract v3); nullptr: not an NST value
     * @param identity identity of the device the value belongs to (its
     *        position text, NsmDevice::nstIdentity(), e.g. "GPU_0"), a view
     *        into a buffer the caller owns that outlives the next
     *        updateAggregateTelemetryOnTAL(); empty: the device is not
     *        discovered yet
     * @param periodMs how often nsmd updates this value, in milliseconds
     *        (nsm::nst::periodMs()); 0: not stated. Reported by the NST
     *        module in the device read-out, never sent on the wire
     */
    static void cacheTALData(
        const std::string& inventoryObjPath, const std::string& ifaceName,
        const std::string& propName, std::vector<uint8_t>& smbusData,
        nv::sensor_aggregation::DbusVariantType propValue,
        const std::string& associatedEntityPath = "", uint8_t rc = 0,
        const tal::nst::Definition* definition = nullptr,
        std::string_view identity = {}, uint32_t periodMs = 0);

    /*
     * @brief update telemtry on shmem/smbus
     */
    static void updateAggregateTelemetryOnTAL();

    /*
      @brief  initialize tal api
    */
    static void initTALNamespace();

    /**
     * @brief Number of cached entries waiting to be pushed to TAL
     */
    static size_t pendingTelemetryCount();

  private:
    // Static member variables (previously global)
    static std::vector<tal::TelemetryData> telemetryData;
};
} // namespace nsm_shmem_utils
#endif // NVIDIA_SHMEM
