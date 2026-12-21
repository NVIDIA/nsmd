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

#include "config.h"

#include "sharedMemCommon.hpp"
#ifdef NVIDIA_SHMEM
#include "nsmDevice.hpp"
#include "utils.hpp"

#include <tal.hpp>

#include <cmath>
#include <type_traits>
#include <variant>
namespace nsm_shmem_utils
{

// Static member definitions (required for static class members)
std::vector<tal::TelemetryData> SharedMemoryManager::telemetryData;
std::unordered_map<std::string, std::list<SharedMemoryManager::NstBinding>>
    SharedMemoryManager::nstBindings;

void SharedMemoryManager::bindNstRows(const std::string& objPath,
                                      const nsm::NsmDevice* device,
                                      std::span<const NstRow> rows,
                                      std::string_view identitySuffix)
{
    if (!device)
    {
        return;
    }
    // The binding does not keep the device alive and must not outlive it:
    // it holds a weak reference, and a binding whose device is gone is
    // dropped here, when the object path is bound again and no record is
    // queued.
    auto owner = device->weak_from_this();
    if (owner.expired())
    {
        return; // not owned by a shared pointer: nothing to refer to
    }
    // One binding per stream device behind the object: the device itself
    // (no suffix) or a part of it (suffix). A list: a binding owns the
    // identity text the records view, so it must not move.
    auto& bindings = nstBindings[objPath];
    // A queued record views the identity text of its binding until the
    // batch is handed over, so an expired binding stays while a record is
    // queued; its rows name no record meanwhile.
    if (telemetryData.empty())
    {
        bindings.remove_if(
            [](const NstBinding& binding) { return binding.device.expired(); });
    }
    auto found = bindings.begin();
    while (found != bindings.end() && (found->device.lock().get() != device ||
                                       found->identitySuffix != identitySuffix))
    {
        ++found;
    }
    if (found == bindings.end())
    {
        found = bindings.emplace(bindings.end());
        found->device = std::move(owner);
        found->identitySuffix = std::string(identitySuffix);
    }
    auto& binding = *found;
    for (const auto& row : rows)
    {
        bool known = false;
        for (const auto& have : binding.rows)
        {
            known = known || (have.interface == row.interface &&
                              have.property == row.property);
        }
        if (!known)
        {
            binding.rows.push_back(row);
        }
    }
}

void SharedMemoryManager::enableNstRows(const std::string& objPath,
                                        std::span<const NstRowEnable> rows)
{
    if (nstBindings.empty())
    {
        return;
    }
    const auto bound = nstBindings.find(objPath);
    if (bound == nstBindings.end())
    {
        return;
    }
    for (auto& binding : bound->second)
    {
        for (auto& row : binding.rows)
        {
            for (const auto& change : rows)
            {
                if (row.interface == change.interface &&
                    row.property == change.property)
                {
                    row.enabled = change.enabled;
                    break;
                }
            }
        }
    }
}

const NstRow* SharedMemoryManager::findNstRow(
    const std::string& objPath, std::string_view ifaceName,
    std::string_view propName,
    const nv::sensor_aggregation::DbusVariantType& propValue,
    std::string_view& identity, double& number)
{
    const auto bound = nstBindings.find(objPath);
    if (bound == nstBindings.end())
    {
        return nullptr;
    }
    for (auto& binding : bound->second)
    {
        const auto device = binding.device.lock();
        if (!device)
        {
            continue; // the device is gone; its rows name nothing
        }
        for (const auto& row : binding.rows)
        {
            if (row.interface != ifaceName || row.property != propName)
            {
                continue;
            }
            if (!row.enabled)
            {
                return nullptr; // the device does not report this value
            }
            number = std::visit([](const auto& held) -> double {
                using T = std::decay_t<decltype(held)>;
                if constexpr (std::is_arithmetic_v<T>)
                {
                    return static_cast<double>(held);
                }
                else
                {
                    return std::numeric_limits<double>::quiet_NaN();
                }
            }, propValue);
            if (!std::isnan(row.invalid) && number == row.invalid)
            {
                return nullptr;
            }
            // The identity of the device, or of a part of it: the device's
            // identity and the suffix, composed once the device has one and
            // kept for the life of the binding.
            identity = device->nstIdentity();
            if (!binding.identitySuffix.empty() && !identity.empty())
            {
                if (binding.identity.empty())
                {
                    binding.identity = std::string(identity) +
                                       binding.identitySuffix;
                }
                identity = binding.identity;
            }
            return &row;
        }
    }
    return nullptr;
}

void SharedMemoryManager::cacheTALData(
    const std::string& inventoryObjPath, const std::string& ifaceName,
    const std::string& propName, std::vector<uint8_t>& smbusData,
    nv::sensor_aggregation::DbusVariantType propValue,
    const std::string& associatedEntityPath, uint8_t rc,
    const tal::nst::Definition* definition, std::string_view identity,
    uint32_t periodMs)
{
    // NST: a record without a row takes the row bound to its object,
    // interface and property (bindNstRows), unless it holds the "no value"
    // marker of that row. The record is the one shared memory gets; no
    // record is made for the stream.
    if (definition == nullptr && !nstBindings.empty())
    {
        std::string_view boundIdentity;
        double number = 0;
        if (const NstRow* row = findNstRow(inventoryObjPath, ifaceName,
                                           propName, propValue, boundIdentity,
                                           number))
        {
            definition = row->definition;
            identity = boundIdentity;
        }
    }
    telemetryData.push_back(tal::TelemetryData{
        inventoryObjPath, ifaceName, propName, smbusData, rc, propValue,
        associatedEntityPath, 0, definition, identity, periodMs});
}

void SharedMemoryManager::updateAggregateTelemetryOnTAL()
{
    auto timestamp = utils::getCurrentSteadyClockTimestamp();
    for (auto& data : telemetryData)
    {
        data.timestamp = timestamp;
    }

    tal::TelemetryAggregator::updateAggregateTelemetry(telemetryData);

    telemetryData.clear();
}

void SharedMemoryManager::initTALNamespace()
{
    // nsmd registers NST telemetry and knobs itself only in a build with
    // NST on; without it the process does not take the streaming module.
#ifdef ENABLE_NST
    const auto streaming = tal::Streaming::On;
#else
    const auto streaming = tal::Streaming::Off;
#endif
    if (tal::TelemetryAggregator::namespaceInit(tal::ProcessType::Producer,
                                                "nsmd", streaming))
    {
        lg2::info("Initialized tal from nsmd.");
    }
    telemetryData.reserve(20);
}

size_t SharedMemoryManager::pendingTelemetryCount()
{
    return telemetryData.size();
}

} // namespace nsm_shmem_utils
#endif
