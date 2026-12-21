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

#include <limits>
#include <list>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nsm
{
class NsmDevice;
} // namespace nsm

namespace nsm_shmem_utils
{

/**
 * One NST catalog row of an object whose records carry no row of their own:
 * the value is named by the D-Bus interface and property its record is keyed
 * on. `invalid` is the value the producer publishes for "no value" (NaN:
 * none); a record that holds it carries no row. The record itself is the
 * one shared memory gets: no record is made for the stream.
 */
struct NstRow
{
    std::string_view interface;
    std::string_view property;
    const tal::nst::Definition* definition;
    double invalid = std::numeric_limits<double>::quiet_NaN();
    // Runtime state of a bound row (enableNstRows): false while the device
    // does not report the value, then its records carry no row.
    bool enabled = true;
};

/** One bound row to switch on or off, see enableNstRows. */
struct NstRowEnable
{
    std::string_view interface;
    std::string_view property;
    bool enabled;
};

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

    /**
     * @brief Name the NST catalog rows of the records of one object
     *
     * From this call on, a record cached for objPath without a definition
     * takes the definition of the row with its interface and property, and
     * the identity of the device (NsmDevice::nstIdentity(), per record).
     * Rows add up over calls for the same object. Called where the object
     * is created, after its value objects are constructed, so the values
     * they publish at construction carry no row.
     *
     * A part of a device that is a device of its own in the stream (a
     * port) passes identitySuffix: its records carry the identity of the
     * device followed by the suffix ("GPU_0" and "_NVLink_7"), empty while
     * the device has no identity. One object can carry rows of the device
     * and of its parts.
     *
     * @param objPath object path the records are cached under
     * @param device device the values belong to, owned by a shared
     *        pointer; the binding refers to it weakly, and once the device
     *        is gone its rows name no record
     * @param rows the rows; the views point to static storage
     * @param identitySuffix appended to the identity of the device; empty:
     *        the values belong to the device itself
     */
    static void bindNstRows(const std::string& objPath,
                            const nsm::NsmDevice* device,
                            std::span<const NstRow> rows,
                            std::string_view identitySuffix = {});

    /**
     * @brief Switch bound NST rows of one object on or off
     *
     * For values a device may or may not report (a supported mask in the
     * response): a row that is off is not attached, so the value nsmd
     * publishes for a value the device does not report is not streamed.
     * D-Bus and shared memory are not affected. A row is on until it is
     * switched off; a row that is not bound is ignored.
     *
     * @param objPath object path the rows are bound to
     * @param rows interface, property and the new state of each row
     */
    static void enableNstRows(const std::string& objPath,
                              std::span<const NstRowEnable> rows);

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

    struct NstBinding
    {
        std::weak_ptr<const nsm::NsmDevice> device;
        // "" for the device itself, else the suffix of a part of it
        std::string identitySuffix;
        // identity of the part (device identity and suffix), composed at
        // the first record after the device has an identity; never changed
        // afterwards, records view it
        std::string identity;
        std::vector<NstRow> rows;
    };
    // NST rows by object path (bindNstRows), one binding per stream device
    // behind the object; empty without NST
    static std::unordered_map<std::string, std::list<NstBinding>> nstBindings;

    /** The bound row of a record, if any, with the identity of its device
     *  and the value as a number (NaN: not a number); nullptr when the
     *  record has no bound row or holds the "no value" marker of its row. */
    static const NstRow*
        findNstRow(const std::string& objPath, std::string_view ifaceName,
                   std::string_view propName,
                   const nv::sensor_aggregation::DbusVariantType& propValue,
                   std::string_view& identity, double& number);
};
} // namespace nsm_shmem_utils
#endif // NVIDIA_SHMEM
