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

#include "libnsm/network-ports.h"

#include "nsmSensor.hpp"

#include <sdbusplus/timer.hpp>
#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/Asset/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/Revision/server.hpp>
#include <xyz/openbmc_project/Inventory/Item/Transceiver/server.hpp>
#include <xyz/openbmc_project/Inventory/Item/server.hpp>
#include <xyz/openbmc_project/State/Decorator/Availability/server.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nsm
{

// Interfaces of the transceiver object of every port in scope.
using ModuleInventoryBaseIntf = sdbusplus::server::object_t<
    sdbusplus::server::xyz::openbmc_project::inventory::Item,
    sdbusplus::server::xyz::openbmc_project::state::decorator::Availability,
    sdbusplus::server::xyz::openbmc_project::association::Definitions>;
// Identity interfaces, added once the device advertises 0x18, never
// removed.
using ModuleInventoryIdentityIntf = sdbusplus::server::object_t<
    sdbusplus::server::xyz::openbmc_project::inventory::item::Transceiver,
    sdbusplus::server::xyz::openbmc_project::inventory::decorator::Asset,
    sdbusplus::server::xyz::openbmc_project::inventory::decorator::Revision>;

using TransceiverFormFactor = sdbusplus::server::xyz::openbmc_project::
    inventory::item::Transceiver::FormFactor;
using TransceiverManagementInterfaceType = sdbusplus::server::xyz::
    openbmc_project::inventory::item::Transceiver::ManagementInterfaceType;
using TransceiverMediaType = sdbusplus::server::xyz::openbmc_project::
    inventory::item::Transceiver::MediaType;

/** @class NsmOpticalModuleInventory
 *
 *  Round-robin sensor that reads Get Module Inventory Information (0x18)
 *  for one port and fills the transceiver object <port>/Transceiver.
 *  Support is decided at read time. The answer to a request is used only
 *  if no lifecycle event (presence indication, device offline or online)
 *  happened since the request was issued.
 */
class NsmOpticalModuleInventory : public NsmSensor
{
  public:
    enum class Presence
    {
        Unknown,
        Present,
        Absent,
    };

    // Last answer of the device that leaves nothing to read: the port
    // number (NSM_ERR_INVALID_DATA) or the command refused.
    enum class Refusal
    {
        None,
        Port,
        Command,
    };

    // A port on the slow cadence is read on every n-th due visit.
    static constexpr size_t slowReadInterval = 16;
    // Failed reads in a row after which Available goes false.
    static constexpr size_t failedReadLimit = 3;
    // Presence transitions within this window give one refresh.
    static constexpr std::chrono::milliseconds refreshDebounce{1000};
    // Re-read delays after a Present transition without an identity.
    static constexpr std::array<std::chrono::seconds, 4> retryLadder{
        std::chrono::seconds(2), std::chrono::seconds(5),
        std::chrono::seconds(10), std::chrono::seconds(20)};

    NsmOpticalModuleInventory(sdbusplus::bus_t& bus,
                              const std::string& portName,
                              const std::string& type,
                              const std::string& portObjPath,
                              uint16_t portNumber);
    NsmOpticalModuleInventory() = delete;
    ~NsmOpticalModuleInventory() override;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;
    bool needsUpdate(const uint64_t& currentTimestampInUsec) const override;
    void onDeviceOnline() override;
    void handleOfflineState() override;

    /** @brief Read this port at the next pass, also on the slow cadence. */
    void requestRefresh();

    /** @brief Presence indication for this port: Present forces a read,
     *  Not Present clears the identity. */
    void onPresenceChanged(bool present);

    /** @brief No valid presence reading for this port: the identity stays
     *  and the port is read at every round-robin visit. */
    void onPresenceUnknown();

    const std::string& getPortObjPath() const
    {
        return portObjPath;
    }
    const std::string& getObjPath() const
    {
        return objPath;
    }
    uint16_t getPortNumber() const
    {
        return portNumber;
    }
    Presence getPresence() const
    {
        return presence;
    }
    size_t getGeneration() const
    {
        return generation;
    }
    /** @brief true while 0x18 is not advertised or the device refuses it. */
    bool isUnsupported() const
    {
        return notAdvertised || refusal == Refusal::Command;
    }
    Refusal getRefusal() const
    {
        return refusal;
    }
    /** @brief true while only every slowReadInterval-th due visit reads. */
    bool isOnSlowCadence() const;
    bool isRefreshRequested() const
    {
        return refreshRequested;
    }
    /** @brief true once the identity interfaces are on the bus. */
    bool hasIdentityInterfaces() const
    {
        return identityIntf != nullptr;
    }

    /** @brief Record text for D-Bus: padding removed, non-printable bytes
     *  replaced by '?'. */
    static std::string sanitizeField(const uint8_t* data, size_t len,
                                     bool stripLeading = true);
    static TransceiverFormFactor toFormFactor(uint8_t cableIdentifier);
    static TransceiverManagementInterfaceType
        toManagementInterface(uint8_t cableIdentifier);
    static TransceiverMediaType toMediaType(uint8_t cableType);

    std::string portName;

  private:
    uint8_t handleCompletionCode(uint8_t cc, uint16_t reasonCode);
    // Idempotent; true when this call created the interfaces.
    bool publishIdentityInterfaces();
    void commitIdentity(const nsm_module_inventory& inventory);
    // Published identity interfaces stay on the bus.
    void clearIdentity();
    void setAvailable(bool available);
    // A decodable answer: ends a run of failed reads.
    void onReadAnswered(Refusal answer);
    // No response, a rejected response or a retryable completion code.
    void onReadFailed();
    void stepRetryLadder();
    void stopRetryLadder();
    void onRetryLadderTimer();
    void onDebounceTimer();
    void logInvalidResponse(uint8_t rc, uint16_t numRecords);

    std::string portObjPath;
    std::string objPath;
    uint16_t portNumber;

    sdbusplus::bus_t& bus;
    std::unique_ptr<ModuleInventoryBaseIntf> baseIntf;
    // Null until the device is known to advertise 0x18.
    std::unique_ptr<ModuleInventoryIdentityIntf> identityIntf;

    // StateChangeLogger names.
    std::string completionCodeLogger;
    std::string decodeLogger;
    std::string failedReadLogger;

    Presence presence = Presence::Unknown;
    // Bumped by every presence indication and device offline or online.
    size_t generation = 0;
    // Generation of the last request; its answer is dropped on a mismatch.
    size_t requestGeneration = 0;
    // Tells update() that handleResponseMsg() ran for its request.
    bool responseHandled = false;
    bool refreshRequested = false;
    // The command matrix does not advertise 0x18.
    bool notAdvertised = false;
    Refusal refusal = Refusal::None;
    size_t failedReads = 0;
    // Due visits since the port entered the slow cadence.
    size_t slowVisits = 0;
    // Set by onDeviceOnline(): the next visit probes support and reads.
    bool reprobeRequested = false;
    bool identityCommitted = false;

    bool retryLadderArmed = false;
    size_t retryLadderStep = 0;
    std::unique_ptr<sdbusplus::Timer> retryLadderTimer;
    std::unique_ptr<sdbusplus::Timer> debounceTimer;
    bool refreshPendingAfterDebounce = false;
};

} // namespace nsm
