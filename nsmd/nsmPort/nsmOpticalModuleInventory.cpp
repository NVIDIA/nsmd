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

#include "nsmOpticalModuleInventory.hpp"

#include "nsmDevice.hpp"
#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>

#include <string_view>

namespace nsm
{

namespace
{

// Cable identifier (tag 0x03) -> FormFactor, in identifier order 0..14.
constexpr std::array<TransceiverFormFactor, NSM_CABLE_IDENTIFIER_MAX + 1>
    formFactors = {
        TransceiverFormFactor::QSFP28,
        TransceiverFormFactor::QSFPPlus,
        TransceiverFormFactor::SFP28OrSFPPlus,
        TransceiverFormFactor::QSA,
        TransceiverFormFactor::Backplane,
        TransceiverFormFactor::SFPDD,
        TransceiverFormFactor::QSFPDD,
        TransceiverFormFactor::QSFPCMIS,
        TransceiverFormFactor::OSFP,
        TransceiverFormFactor::ChipToChip,
        TransceiverFormFactor::DSFP,
        TransceiverFormFactor::QSFPSplitCable,
        TransceiverFormFactor::CoPackagedOptics,
        TransceiverFormFactor::OpticalEngine,
        TransceiverFormFactor::ExternalLaserSource,
};

// Cable identifier (tag 0x03) -> management interface of the module;
// identifiers that name no module memory map stay Unknown.
constexpr TransceiverManagementInterfaceType
    managementInterfaceOf(uint8_t cableIdentifier)
{
    switch (cableIdentifier)
    {
        case NSM_CABLE_IDENTIFIER_SFP_DD:
        case NSM_CABLE_IDENTIFIER_QSFP_DD:
        case NSM_CABLE_IDENTIFIER_QSFP_CMIS:
        case NSM_CABLE_IDENTIFIER_OSFP:
        case NSM_CABLE_IDENTIFIER_DSFP:
            return TransceiverManagementInterfaceType::CMIS;
        case NSM_CABLE_IDENTIFIER_QSFP28:
        case NSM_CABLE_IDENTIFIER_QSFP_PLUS:
        case NSM_CABLE_IDENTIFIER_SFP28_OR_SFP_PLUS:
        case NSM_CABLE_IDENTIFIER_QSA:
        case NSM_CABLE_IDENTIFIER_QSFP_SPLIT_CABLE:
            return TransceiverManagementInterfaceType::SFF;
        default:
            return TransceiverManagementInterfaceType::Unknown;
    }
}

// Cable type (tag 0x07) -> MediaType, in cable type order 0..8.
constexpr std::array<TransceiverMediaType, NSM_CABLE_TYPE_MAX + 1> mediaTypes =
    {
        TransceiverMediaType::Unknown,             // 0 unidentified
        TransceiverMediaType::ActiveCable,         // 1
        TransceiverMediaType::Optical,             // 2 optical module
        TransceiverMediaType::PassiveCopper,       // 3
        TransceiverMediaType::Unknown,             // 4 unplugged
        TransceiverMediaType::TwistedPair,         // 5
        TransceiverMediaType::CoPackagedOptics,    // 6 CPO
        TransceiverMediaType::OpticalEngine,       // 7 OE
        TransceiverMediaType::ExternalLaserSource, // 8 ELS
};

constexpr bool hasField(const nsm_module_inventory& inventory, uint8_t tag)
{
    return (inventory.fields_present & NSM_MODULE_INVENTORY_FIELD(tag)) != 0;
}

} // namespace

NsmOpticalModuleInventory::NsmOpticalModuleInventory(
    sdbusplus::bus_t& bus, const std::string& portName, const std::string& type,
    const std::string& portObjPath, uint16_t portNumber) :
    NsmSensor(portName, type), portName(portName), portObjPath(portObjPath),
    objPath(portObjPath + "/Transceiver"), portNumber(portNumber), bus(bus),
    baseIntf(std::make_unique<ModuleInventoryBaseIntf>(
        bus, objPath.c_str(), ModuleInventoryBaseIntf::action::defer_emit)),
    completionCodeLogger("NsmOpticalModuleInventory:" + objPath +
                         ":completion code"),
    decodeLogger("NsmOpticalModuleInventory:" + objPath + ":decode"),
    failedReadLogger("NsmOpticalModuleInventory:" + objPath + ":read"),
    retryLadderTimer(
        std::make_unique<sdbusplus::Timer>([this]() { onRetryLadderTimer(); })),
    debounceTimer(
        std::make_unique<sdbusplus::Timer>([this]() { onDebounceTimer(); }))
{
    // One InterfacesAdded with the initial values.
    baseIntf->prettyName("Transceiver " + portName, /*skipSignal=*/true);
    baseIntf->present(false, /*skipSignal=*/true);
    baseIntf->available(false, /*skipSignal=*/true);
    // <port>/hosting resolves to this object, <this>/hosted_by to the port.
    baseIntf->associations({{"hosted_by", "hosting", portObjPath}},
                           /*skipSignal=*/true);
    baseIntf->emit_object_added();

    LG2_DEBUG("NsmOpticalModuleInventory: created {OBJPATH} for port {PORT}",
              "OBJPATH", objPath, "PORT", portNumber);
}

NsmOpticalModuleInventory::~NsmOpticalModuleInventory()
{
    stopRetryLadder();
    if (debounceTimer->isRunning())
    {
        debounceTimer->stop();
    }
}

std::optional<std::vector<uint8_t>>
    NsmOpticalModuleInventory::genRequestMsg(eid_t eid, uint8_t instanceId)
{
    std::vector<uint8_t> request(
        sizeof(nsm_msg_hdr) + sizeof(nsm_get_module_inventory_information_req));
    auto requestPtr = reinterpret_cast<struct nsm_msg*>(request.data());
    auto rc = encode_get_module_inventory_information_req(
        instanceId, portNumber, requestPtr);
    if (rc != NSM_SW_SUCCESS)
    {
        LG2_DEBUG(
            "NsmOpticalModuleInventory: encode_get_module_inventory_information_req failed for {PATH}: eid={EID} rc={RC}",
            "PATH", objPath, "EID", eid, "RC", rc);
        return std::nullopt;
    }

    return request;
}

bool NsmOpticalModuleInventory::needsUpdate(
    const uint64_t& currentTimestampInUsec) const
{
    // update() counts the visits of a port on the slow cadence.
    return refreshRequested || NsmSensor::needsUpdate(currentTimestampInUsec);
}

bool NsmOpticalModuleInventory::isOnSlowCadence() const
{
    // An empty cage is held back only once the identity interfaces exist.
    return notAdvertised || refusal != Refusal::None ||
           failedReads >= failedReadLimit ||
           (presence == Presence::Absent && identityIntf != nullptr);
}

requester::Coroutine
    NsmOpticalModuleInventory::update(std::shared_ptr<NsmDevice> nsmDevice)
{
    const bool forced = refreshRequested;
    refreshRequested = false;

    if (!nsmDevice->isOnline())
    {
        // onDeviceOnline() forces the refresh after recovery.
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }

    if (!nsmDevice->allCommandCodesAreRetrieved())
    {
        // No command matrix yet: stay due instead of judging support.
        refreshRequested = true;
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }

    // Slow cadence: only every slowReadInterval-th due visit reads.
    bool slowVisit = false;
    if (isOnSlowCadence() && !forced && !reprobeRequested)
    {
        if ((++slowVisits % slowReadInterval) != 0)
        {
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }
        slowVisit = true;
    }
    reprobeRequested = false;

    // Capability gate evaluated at read time, never at object creation.
    if (!nsmDevice->isCommandSupported(NSM_TYPE_NETWORK_PORT,
                                       NSM_GET_MODULE_INVENTORY_INFORMATION))
    {
        if (!notAdvertised)
        {
            notAdvertised = true;
            refusal = Refusal::None;
            slowVisits = 0;
            LG2_INFO(
                "NsmOpticalModuleInventory: device {EID} does not advertise Get Module Inventory Information (0x18); {PATH} is unsupported, the command matrix is checked again every {INTERVAL}th round-robin visit",
                "EID", nsmDevice->getEid(), "PATH", objPath, "INTERVAL",
                slowReadInterval);
            clearIdentity();
        }
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }
    const bool resumed = notAdvertised;
    notAdvertised = false;
    // 0x18 is advertised: the identity interfaces join the object, once.
    const bool published = publishIdentityInterfaces();
    if (published || resumed)
    {
        LG2_INFO(
            "NsmOpticalModuleInventory: device {EID} advertises Get Module Inventory Information (0x18); {WHAT} for {PATH}",
            "EID", nsmDevice->getEid(), "WHAT",
            published ? "identity interfaces published, identity reads start"
                      : "identity reads resume",
            "PATH", objPath);
    }
    if (presence == Presence::Absent && !forced && !slowVisit)
    {
        // pldmd reports the cage empty: the read waits for the slow cadence.
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }

    // A lifecycle event while the request is on the wire bumps the
    // generation; then neither its answer nor its failure is used.
    requestGeneration = generation;
    responseHandled = false;
    auto rc = co_await NsmSensor::update(nsmDevice);
    if (rc != NSM_SW_SUCCESS && !responseHandled &&
        requestGeneration == generation)
    {
        // No response (transport failure or timeout).
        onReadFailed();
    }
    // coverity[missing_return]
    co_return rc;
}

uint8_t NsmOpticalModuleInventory::handleResponseMsg(
    const struct nsm_msg* responseMsg, size_t responseLen)
{
    responseHandled = true;
    if (requestGeneration != generation)
    {
        // Answer to a request issued before the last lifecycle event.
        LG2_DEBUG(
            "NsmOpticalModuleInventory: late response for {PATH} discarded: a presence indication or a device offline or online transition followed the request (generation {REQ} != {CUR})",
            "PATH", objPath, "REQ", requestGeneration, "CUR", generation);
        return NSM_SW_SUCCESS;
    }

    uint8_t cc = NSM_SUCCESS;
    uint16_t reasonCode = ERR_NULL;
    nsm_module_inventory inventory{};

    auto rc = decode_get_module_inventory_information_resp(
        responseMsg, responseLen, &cc, &reasonCode, &inventory);
    if (rc != NSM_SW_SUCCESS)
    {
        // Structurally invalid: rejected, the published values stay.
        logInvalidResponse(rc, inventory.num_records);
        onReadFailed();
        return rc;
    }
    // A decodable response ends a rejection episode (cleared-codes line).
    shouldLog(decodeLogger, static_cast<nsm_sw_codes>(NSM_SW_SUCCESS));
    if (cc != NSM_SUCCESS)
    {
        return handleCompletionCode(cc, reasonCode);
    }
    // Success ends a completion-code episode.
    shouldLog(completionCodeLogger, static_cast<uint16_t>(ERR_NULL),
              static_cast<uint8_t>(NSM_SUCCESS), NSM_SW_SUCCESS);
    onReadAnswered(Refusal::None);

    if (inventory.num_records == 0)
    {
        // Empty cage, or a module that is not readable yet.
        if (identityCommitted)
        {
            LG2_DEBUG(
                "NsmOpticalModuleInventory: empty record set for {PATH}; identity cleared",
                "PATH", objPath);
        }
        clearIdentity();
        stepRetryLadder();
        return NSM_SW_SUCCESS;
    }

    commitIdentity(inventory);
    return NSM_SW_SUCCESS;
}

uint8_t NsmOpticalModuleInventory::handleCompletionCode(uint8_t cc,
                                                        uint16_t reasonCode)
{
    // A code is logged when it first appears or changes.
    const bool log = shouldLog(completionCodeLogger, reasonCode, cc,
                               NSM_SW_SUCCESS);
    switch (cc)
    {
        case NSM_ERR_INVALID_STATE_FOR_COMMAND:
            // Firmware released before the record set was finalized answers
            // this for an empty cage.
            if (log)
            {
                LG2_INFO(
                    "NsmOpticalModuleInventory: {PATH} answered NSM_ERR_INVALID_STATE_FOR_COMMAND (cc {CC}); treated as an empty cage, identity cleared",
                    "PATH", objPath, "CC", cc);
            }
            onReadAnswered(Refusal::None);
            clearIdentity();
            stepRetryLadder();
            return NSM_SW_SUCCESS;
        case NSM_ERR_INVALID_DATA:
            // The device rejects this port number: slow cadence.
            onReadAnswered(Refusal::Port);
            stopRetryLadder();
            clearIdentity();
            if (log)
            {
                LG2_INFO(
                    "NsmOpticalModuleInventory: device rejects port {PORT} with NSM_ERR_INVALID_DATA (cc {CC}, reason code {REASON}); identity of {PATH} not available, the port is asked again every {INTERVAL}th round-robin visit",
                    "PORT", portNumber, "CC", cc, "REASON", reasonCode, "PATH",
                    objPath, "INTERVAL", slowReadInterval);
            }
            return NSM_SW_ERROR_COMMAND_FAIL;
        case NSM_ERR_INVALID_DATA_LENGTH:
            // Keep the last identity and retry.
            if (log)
            {
                LG2_WARNING(
                    "NsmOpticalModuleInventory: {PATH} answered NSM_ERR_INVALID_DATA_LENGTH (cc {CC}, reason code {REASON}); keeping the last identity",
                    "PATH", objPath, "CC", cc, "REASON", reasonCode);
            }
            onReadFailed();
            return NSM_SW_ERROR_COMMAND_FAIL;
        case NSM_ERR_UNSUPPORTED_COMMAND_CODE:
            // Advertised in the matrix but refused by the device.
            onReadAnswered(Refusal::Command);
            stopRetryLadder();
            clearIdentity();
            if (log)
            {
                LG2_INFO(
                    "NsmOpticalModuleInventory: device answers NSM_ERR_UNSUPPORTED_COMMAND_CODE (cc {CC}) for Get Module Inventory Information (0x18); identity of {PATH} not available, the command is tried again every {INTERVAL}th round-robin visit",
                    "CC", cc, "PATH", objPath, "INTERVAL", slowReadInterval);
            }
            return NSM_SW_ERROR_COMMAND_FAIL;
        case NSM_ERR_BUS_ACCESS:
            // An empty cage unless pldmd reports the module Present; then a
            // failed read, handled with the codes below.
            if (presence != Presence::Present)
            {
                if (log)
                {
                    LG2_INFO(
                        "NsmOpticalModuleInventory: {PATH} answered NSM_ERR_BUS_ACCESS (cc {CC}, reason code {REASON}); treated as an empty cage because no module is reported present, identity cleared",
                        "PATH", objPath, "CC", cc, "REASON", reasonCode);
                }
                onReadAnswered(Refusal::None);
                clearIdentity();
                stepRetryLadder();
                return NSM_SW_SUCCESS;
            }
            [[fallthrough]];
        case NSM_ERR_NOT_READY:
        case NSM_BUSY:
        default:
            // Keep the last identity and retry (ladder or next cycle).
            if (log)
            {
                LG2_DEBUG(
                    "NsmOpticalModuleInventory: Get Module Inventory Information for {PATH} answered cc {CC} (reason code {REASON}); keeping the last identity",
                    "PATH", objPath, "CC", cc, "REASON", reasonCode);
            }
            onReadFailed();
            return NSM_SW_ERROR_COMMAND_FAIL;
    }
}

void NsmOpticalModuleInventory::onReadAnswered(Refusal answer)
{
    failedReads = 0;
    // Ends a run of failed reads (cleared-codes line).
    shouldLog(failedReadLogger, false);
    if (answer != Refusal::None && answer != refusal)
    {
        slowVisits = 0;
    }
    refusal = answer;
}

void NsmOpticalModuleInventory::onReadFailed()
{
    if (failedReads < failedReadLimit && ++failedReads == failedReadLimit)
    {
        // The values stay; Available says they are not refreshed.
        slowVisits = 0;
        setAvailable(false);
        if (shouldLog(failedReadLogger, true))
        {
            LG2_WARNING(
                "NsmOpticalModuleInventory: {COUNT} reads of {PATH} failed in a row; the published values are kept with Available false and the port is read every {INTERVAL}th round-robin visit until it answers",
                "COUNT", failedReadLimit, "PATH", objPath, "INTERVAL",
                slowReadInterval);
        }
    }
    stepRetryLadder();
}

bool NsmOpticalModuleInventory::publishIdentityInterfaces()
{
    if (identityIntf)
    {
        return false;
    }
    // Not-available values first, then one InterfacesAdded.
    identityIntf = std::make_unique<ModuleInventoryIdentityIntf>(
        bus, objPath.c_str(), ModuleInventoryIdentityIntf::action::defer_emit);
    identityIntf->serialNumber(std::string{}, /*skipSignal=*/true);
    identityIntf->manufacturer(std::string{}, /*skipSignal=*/true);
    identityIntf->partNumber(std::string{}, /*skipSignal=*/true);
    identityIntf->version(std::string{}, /*skipSignal=*/true);
    identityIntf->dateCode(std::string{}, /*skipSignal=*/true);
    identityIntf->formFactor(TransceiverFormFactor::Unknown,
                             /*skipSignal=*/true);
    identityIntf->managementInterface(
        TransceiverManagementInterfaceType::Unknown,
        /*skipSignal=*/true);
    identityIntf->mediaType(TransceiverMediaType::Unknown, /*skipSignal=*/true);
    identityIntf->emit_object_added();
    return true;
}

void NsmOpticalModuleInventory::commitIdentity(
    const nsm_module_inventory& inventory)
{
    publishIdentityInterfaces();

    // Every field is written from the decoded struct, so a field without a
    // record is cleared.
    identityIntf->serialNumber(
        hasField(inventory, NSM_MODULE_INVENTORY_TAG_SERIAL_NUMBER)
            ? sanitizeField(inventory.serial_number,
                            sizeof(inventory.serial_number))
            : std::string{});
    identityIntf->manufacturer(
        hasField(inventory, NSM_MODULE_INVENTORY_TAG_VENDOR_NAME)
            ? sanitizeField(inventory.vendor_name,
                            sizeof(inventory.vendor_name))
            : std::string{});
    identityIntf->partNumber(
        hasField(inventory, NSM_MODULE_INVENTORY_TAG_PART_NUMBER)
            ? sanitizeField(inventory.part_number,
                            sizeof(inventory.part_number))
            : std::string{});
    identityIntf->version(
        hasField(inventory, NSM_MODULE_INVENTORY_TAG_HW_REVISION)
            ? sanitizeField(inventory.hw_revision,
                            sizeof(inventory.hw_revision))
            : std::string{});
    // Date code: as read, trailing padding removed, not re-formatted.
    identityIntf->dateCode(
        hasField(inventory, NSM_MODULE_INVENTORY_TAG_DATE_CODE)
            ? sanitizeField(inventory.date_code, sizeof(inventory.date_code),
                            /*stripLeading=*/false)
            : std::string{});

    const uint8_t cableIdentifier =
        hasField(inventory, NSM_MODULE_INVENTORY_TAG_CABLE_IDENTIFIER)
            ? inventory.cable_identifier
            : NSM_CABLE_IDENTIFIER_UNAVAILABLE;
    identityIntf->formFactor(toFormFactor(cableIdentifier));
    identityIntf->managementInterface(toManagementInterface(cableIdentifier));
    // A response without the cable type record reads Unknown.
    identityIntf->mediaType(
        hasField(inventory, NSM_MODULE_INVENTORY_TAG_CABLE_TYPE)
            ? toMediaType(inventory.cable_type)
            : TransceiverMediaType::Unknown);
    // Tag 0x05 (module firmware version) is not published here.

    baseIntf->present(true);
    setAvailable(true);
    identityCommitted = true;
    stopRetryLadder();
    if (presence == Presence::Absent)
    {
        // The module answers in a cage pldmd reports empty: stale reading.
        presence = Presence::Unknown;
    }

    LG2_DEBUG(
        "NsmOpticalModuleInventory: identity committed for {PATH}: serial number {SERIAL}, cable identifier {ID}",
        "PATH", objPath, "SERIAL", identityIntf->serialNumber(), "ID",
        cableIdentifier);
}

void NsmOpticalModuleInventory::clearIdentity()
{
    if (identityIntf)
    {
        identityIntf->serialNumber(std::string{});
        identityIntf->manufacturer(std::string{});
        identityIntf->partNumber(std::string{});
        identityIntf->version(std::string{});
        identityIntf->dateCode(std::string{});
        identityIntf->formFactor(TransceiverFormFactor::Unknown);
        identityIntf->managementInterface(
            TransceiverManagementInterfaceType::Unknown);
        identityIntf->mediaType(TransceiverMediaType::Unknown);
    }
    baseIntf->present(false);
    setAvailable(false);
    identityCommitted = false;
}

void NsmOpticalModuleInventory::setAvailable(bool available)
{
    baseIntf->available(available);
}

void NsmOpticalModuleInventory::requestRefresh()
{
    refreshRequested = true;
}

void NsmOpticalModuleInventory::onPresenceChanged(bool present)
{
    if (present)
    {
        presence = Presence::Present;
        // An identity held from before is not available until the read
        // forced here commits.
        ++generation;
        setAvailable(false);
        // A freshly inserted module may answer with no records for a while.
        retryLadderArmed = true;
        retryLadderStep = 0;
        if (retryLadderTimer->isRunning())
        {
            retryLadderTimer->stop();
        }
        if (debounceTimer->isRunning())
        {
            // Coalesce into one trailing refresh (cable flap storm).
            refreshPendingAfterDebounce = true;
            return;
        }
        requestRefresh();
        debounceTimer->start(
            std::chrono::duration_cast<std::chrono::microseconds>(
                refreshDebounce));
        return;
    }

    presence = Presence::Absent;
    ++generation;
    // The slow cadence starts over.
    slowVisits = 0;
    stopRetryLadder();
    refreshPendingAfterDebounce = false;
    refreshRequested = false;
    clearIdentity();
    LG2_DEBUG(
        "NsmOpticalModuleInventory: Not Present for {PATH}; identity cleared, generation {GEN}",
        "PATH", objPath, "GEN", generation);
}

void NsmOpticalModuleInventory::onPresenceUnknown()
{
    if (presence == Presence::Unknown)
    {
        return;
    }
    presence = Presence::Unknown;
    LG2_DEBUG(
        "NsmOpticalModuleInventory: no valid presence reading for {PATH}; the round-robin refresh takes over",
        "PATH", objPath);
}

void NsmOpticalModuleInventory::onDebounceTimer()
{
    if (refreshPendingAfterDebounce)
    {
        refreshPendingAfterDebounce = false;
        requestRefresh();
    }
}

void NsmOpticalModuleInventory::stepRetryLadder()
{
    if (!retryLadderArmed)
    {
        return;
    }
    if (retryLadderStep >= retryLadder.size())
    {
        // Ladder exhausted: the round-robin visits take over.
        retryLadderArmed = false;
        LG2_DEBUG(
            "NsmOpticalModuleInventory: retry ladder exhausted for {PATH}; the round-robin visits take over",
            "PATH", objPath);
        return;
    }
    const auto delay = retryLadder[retryLadderStep++];
    if (retryLadderTimer->isRunning())
    {
        retryLadderTimer->stop();
    }
    retryLadderTimer->start(
        std::chrono::duration_cast<std::chrono::microseconds>(delay));
}

void NsmOpticalModuleInventory::stopRetryLadder()
{
    retryLadderArmed = false;
    retryLadderStep = 0;
    if (retryLadderTimer && retryLadderTimer->isRunning())
    {
        retryLadderTimer->stop();
    }
}

void NsmOpticalModuleInventory::onRetryLadderTimer()
{
    if (retryLadderArmed)
    {
        requestRefresh();
    }
}

void NsmOpticalModuleInventory::onDeviceOnline()
{
    // Also runs on re-discovery, where a read can still be on the wire: a
    // request issued before this point is not used.
    ++generation;
    // The command matrix may have changed: probe support and read again.
    reprobeRequested = true;
    failedReads = 0;
    requestRefresh();
}

void NsmOpticalModuleInventory::handleOfflineState()
{
    // The identity is retained; Available false says it is not re-read.
    // A request pending now is not counted as a failed read.
    ++generation;
    stopRetryLadder();
    setAvailable(false);
}

void NsmOpticalModuleInventory::logInvalidResponse(uint8_t rc,
                                                   uint16_t numRecords)
{
    // Logged when rejections start or change reason.
    if (!shouldLog(decodeLogger, static_cast<nsm_sw_codes>(rc)))
    {
        return;
    }
    const std::string_view reason =
        rc == NSM_SW_ERROR_DATA
            ? "known tag with an unexpected length, repeated tag or missing serial number record"
            : "truncated, oversized or overrunning record set";
    LG2_WARNING(
        "NsmOpticalModuleInventory: rejected a Get Module Inventory Information response for {PATH}: {REASON} (rc={RC}, num_records={COUNT}); the published values are kept",
        "PATH", objPath, "REASON", reason, "RC", rc, "COUNT", numRecords);
}

std::string NsmOpticalModuleInventory::sanitizeField(const uint8_t* data,
                                                     size_t len,
                                                     bool stripLeading)
{
    std::string text(len + 1, '\0');
    const size_t written = nsm_module_inventory_text(data, len, stripLeading,
                                                     text.data(), text.size());
    text.resize(written);
    return text;
}

TransceiverFormFactor
    NsmOpticalModuleInventory::toFormFactor(uint8_t cableIdentifier)
{
    if (cableIdentifier > NSM_CABLE_IDENTIFIER_MAX)
    {
        return TransceiverFormFactor::Unknown;
    }
    return formFactors[cableIdentifier];
}

TransceiverManagementInterfaceType
    NsmOpticalModuleInventory::toManagementInterface(uint8_t cableIdentifier)
{
    return managementInterfaceOf(cableIdentifier);
}

TransceiverMediaType NsmOpticalModuleInventory::toMediaType(uint8_t cableType)
{
    if (cableType > NSM_CABLE_TYPE_MAX)
    {
        return TransceiverMediaType::Unknown;
    }
    return mediaTypes[cableType];
}

} // namespace nsm
