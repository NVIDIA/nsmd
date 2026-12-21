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
#include "base.h"
#include "pci-links.h"
#include "platform-environmental.h"

#include "requester/mctp_endpoint_discovery.hpp"
#ifdef NVIDIA_SHMEM
#include "nsmCommon/sharedMemCommon.hpp"
#endif
#include "nsmInterface.hpp"
#include "nsmLongRunningSensor.hpp"
#include "nsmSensor.hpp"
#include "sensorManager.hpp"

#include <xyz/openbmc_project/Inventory/Item/Cpu/OperatingConfig/server.hpp>
#include <xyz/openbmc_project/Inventory/Item/Dimm/MemoryMetrics/server.hpp>
namespace nsm
{

using namespace sdbusplus::xyz::openbmc_project;
using namespace sdbusplus::server;

class NsmMemoryCapacity : public NsmSensor
{
  public:
    NsmMemoryCapacity(const std::string& name, const std::string& type);
    NsmMemoryCapacity() = default;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;

  private:
    virtual void
        updateReading(std::optional<uint32_t> maximumMemoryCapacity) = 0;
};

class NsmTotalMemory : public NsmMemoryCapacity
{
  public:
    NsmTotalMemory(const std::string& name, const std::string& type);
    NsmTotalMemory() = default;
    const std::optional<uint32_t> getReading();

  private:
    void updateReading(std::optional<uint32_t> maximumMemoryCapacity) override;
    std::optional<uint32_t> totalMemoryCapacity = std::nullopt;
};

using DimmMemoryMetricsIntf =
    sdbusplus::server::object_t<sdbusplus::xyz::openbmc_project::Inventory::
                                    Item::Dimm::server::MemoryMetrics>;

class NsmMemoryCapacityUtil :
    public NsmLongRunningSensor,
    public NsmInterfaceContainer<DimmMemoryMetricsIntf>
{
  public:
    NsmMemoryCapacityUtil(
        const NsmInterfaceProvider<DimmMemoryMetricsIntf>& provider,
        std::shared_ptr<NsmTotalMemory> totalMemory, bool isLongRunning,
        std::shared_ptr<NsmDevice> device, bool nstRow = true);
    NsmMemoryCapacityUtil() = default;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;
    bool equals(const NsmSensor& other) const override;

  private:
    std::shared_ptr<NsmTotalMemory> totalMemory;
    // NST: the device the value belongs to, and whether the device has
    // reported a utilization yet (the initial value is not a reading).
    // The row is carried by the objects of a sensor created with nstRow;
    // a copy of the value on another object (nstRow false) carries none,
    // also after the two sensors are merged: one catalog row has one
    // source.
    [[maybe_unused]] NsmDevice* nstDevice{nullptr};
    [[maybe_unused]] bool nstReading{false};
    void updateReading(const struct nsm_memory_capacity_utilization& data);
    void updateMetricOnSharedMemory();
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice);
};

using CpuOperatingConfigIntf =
    object_t<Inventory::Item::Cpu::server::OperatingConfig>;
class NsmMinGraphicsClockLimit : public NsmObject
{
  public:
    NsmMinGraphicsClockLimit(
        std::string& name, std::string& type,
        std::shared_ptr<CpuOperatingConfigIntf> cpuConfigIntf,
        std::string& inventoryObjPath);
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;

    void updateMetricOnSharedMemory() override;

  private:
    std::shared_ptr<CpuOperatingConfigIntf> cpuOperatingConfigIntf = nullptr;
    std::string inventoryObjPath;
};

class NsmMaxGraphicsClockLimit : public NsmObject
{
  public:
    NsmMaxGraphicsClockLimit(
        std::string& name, std::string& type,
        std::shared_ptr<CpuOperatingConfigIntf> cpuConfigIntf,
        std::string& inventoryObjPath);
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;

    void updateMetricOnSharedMemory() override;

  private:
    std::shared_ptr<CpuOperatingConfigIntf> cpuOperatingConfigIntf = nullptr;
    std::string inventoryObjPath;
};

class SensorManager;
/**
 * @brief Gets the device UUID from a device at the specified EID
 *
 * This function queries the device for its UUID using the device manager and
 * sensor manager. It first checks if the device has a cached UUID, and if not,
 * retrieves it from the device.
 *
 * @param manager Reference to the SensorManager instance
 * @param eid The endpoint ID of the device to query
 * @param mctpDiscovery Reference to the MctpDiscovery instance
 * @param[out] uuid The UUID string to be populated. Empty string on error.
 * @return Coroutine that resolves to NSM_SW_SUCCESS on success, error code
 * otherwise
 */
requester::Coroutine getDeviceUUID(std::shared_ptr<NsmDevice> nsmDevice,
                                   mctp::MctpDiscovery& mctpDiscovery,
                                   std::string& uuid);

} // namespace nsm
