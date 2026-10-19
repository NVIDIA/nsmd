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

// Unit tests for NsmOpticalModuleInventory, the module inventory sensor that
// reads NSM Type 1 Get Module Inventory Information (0x18) and fills the
// transceiver object <port>/Transceiver:
//   - construction: base interfaces only, identity interfaces absent
//   - handleResponseMsg(): commit, missing records cleared, identifier and
//     cable type mapping, empty record set, every completion-code path,
//     structurally invalid responses, late responses (generation counter)
//   - NSM_ERR_BUS_ACCESS: an empty cage while no module is reported
//     present, a failed read while pldmd reports the module Present
//   - failed reads: counted in a row, Available false at the limit with the
//     values kept, reset by an answer
//   - presence: Not Present clears and bumps the generation, Present drops
//     Available until the read commits, requests a debounced refresh and
//     arms the retry ladder
//   - lifecycle events (Present, Not Present, device offline, device
//     online or discovered again): each bumps the generation and the
//     response to a request issued before the event is discarded; presence
//     unknown is not such an event
//   - needsUpdate() and the slow cadence predicate
//   - update() through a mocked device: offline, matrix not retrieved,
//     unsupported with re-probe, lazy identity-interface publication,
//     probe-only visit for an empty cage, the slow cadence for a cage
//     reported empty, failed reads, a refused port and a refused command,
//     and a lifecycle event while the request is on the wire, the device
//     being discovered again included (response discarded, failure not
//     counted)
//   - a port the device does not have: one info line for the port and none
//     at warning or error level (the lines lg2 hands to the journal are
//     read through sd_journal_sendv())
//   - the Port feature: one sensor per port when the feature list sets
//     OpticalModuleInventorySupported, none otherwise; which device lists
//     set it

#include "network-ports.h"

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

#include <sys/uio.h>
#include <syslog.h>
#include <systemd/sd-journal.h>

#include <algorithm>
#include <charconv>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace ::testing;

#define private public
#define protected public

#include "nsmModulePresenceWatcher.hpp"
#include "nsmOpticalModuleInventory.hpp"

#undef protected
#undef private

#include "features/creators.hpp"
#include "features/devices/baseboard.hpp"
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
#include "features/devices/nvswitch.hpp"
#include "features/feature.hpp"

using namespace nsm;

namespace
{

using Presence = NsmOpticalModuleInventory::Presence;
using Refusal = NsmOpticalModuleInventory::Refusal;

constexpr auto portPathBase =
    "/xyz/openbmc_project/inventory/system/chassis/CX_0/NetworkAdapters/NIC_0/Ports/Port_";
constexpr uint64_t farFuture = 1ULL << 60;

struct Record
{
    uint8_t tag;
    bool valid;
    std::vector<uint8_t> data;
};

std::vector<uint8_t> padded(std::string_view text, size_t width)
{
    std::vector<uint8_t> field(width, ' ');
    std::memcpy(field.data(), text.data(), std::min(text.size(), width));
    return field;
}

std::vector<uint8_t> u32le(uint32_t value)
{
    std::vector<uint8_t> field(sizeof(value));
    const uint32_t le = htole32(value);
    std::memcpy(field.data(), &le, sizeof(le));
    return field;
}

std::vector<Record>
    normalRecords(uint8_t identifier = NSM_CABLE_IDENTIFIER_OSFP,
                  uint8_t cableType = NSM_CABLE_TYPE_OPTICAL_MODULE)
{
    return {
        {NSM_MODULE_INVENTORY_TAG_SERIAL_NUMBER, true,
         padded("MT2325FT01001", 16)},
        {NSM_MODULE_INVENTORY_TAG_VENDOR_NAME, true, padded("NVIDIA", 16)},
        {NSM_MODULE_INVENTORY_TAG_PART_NUMBER, true,
         padded("MMS4X00-NS400", 16)},
        {NSM_MODULE_INVENTORY_TAG_CABLE_IDENTIFIER, true, {identifier}},
        {NSM_MODULE_INVENTORY_TAG_DATE_CODE, true, padded("230615AB", 8)},
        {NSM_MODULE_INVENTORY_TAG_FW_VERSION, true, u32le(0x16010408)},
        {NSM_MODULE_INVENTORY_TAG_HW_REVISION, true, padded("A1", 4)},
        {NSM_MODULE_INVENTORY_TAG_CABLE_TYPE, true, {cableType}},
    };
}

// Another module in the same cage: what a read after a swap answers.
constexpr auto swappedSerialNumber = "MT2409FT02002";

std::vector<Record> swappedRecords()
{
    auto records = normalRecords();
    records.front().data = padded(swappedSerialNumber, 16);
    return records;
}

// Success response; claimed overrides num_records (truncated record set).
Response encodeResponse(const std::vector<Record>& records, int claimed = -1)
{
    Response response(sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    for (const auto& record : records)
    {
        std::array<uint8_t, 256> buffer{};
        auto sample =
            reinterpret_cast<nsm_aggregate_resp_sample*>(buffer.data());
        size_t len = 0;
        EXPECT_EQ(encode_module_inventory_record(
                      record.tag, record.valid, record.data.data(),
                      record.data.size(), sample, &len),
                  NSM_SW_SUCCESS);
        response.insert(response.end(), buffer.begin(),
                        std::next(buffer.begin(), static_cast<long>(len)));
    }
    const uint16_t numRecords = claimed >= 0
                                    ? static_cast<uint16_t>(claimed)
                                    : static_cast<uint16_t>(records.size());
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    EXPECT_EQ(encode_get_module_inventory_information_resp(
                  0, NSM_SUCCESS, ERR_NULL, numRecords, msg),
              NSM_SW_SUCCESS);
    return response;
}

Response nonSuccessResponse(uint8_t cc, uint16_t reasonCode = 0)
{
    // A reason-code response is exactly command, cc and reason code.
    Response response(sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp),
                      0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    EXPECT_EQ(
        encode_get_module_inventory_information_resp(0, cc, reasonCode, 0, msg),
        NSM_SW_SUCCESS);
    return response;
}

// Every sensor gets its own object path on the shared default bus.
std::string uniquePortPath()
{
    static size_t counter = 0;
    return portPathBase + std::to_string(++counter);
}

// One line as lg2 hands it to the journal.
struct JournalLine
{
    int priority = -1;
    std::string message;
};

// Where sd_journal_sendv() below stores the lines; null outside a capture.
std::vector<JournalLine>* capturedJournal = nullptr;

// The journal lines logged during the lifetime of the object.
struct JournalCapture
{
    JournalCapture()
    {
        capturedJournal = &lines;
    }
    ~JournalCapture()
    {
        capturedJournal = nullptr;
    }
    JournalCapture(const JournalCapture&) = delete;
    JournalCapture& operator=(const JournalCapture&) = delete;

    std::vector<JournalLine> lines;
};

} // namespace

// lg2 hands every line to sd_journal_sendv() as PRIORITY=, MESSAGE= and
// further fields. This definition takes the place of the libsystemd one in
// this test program, which has no journal to write to, so that a test can
// read the priority and the text of the lines. sd-journal.h also defines a
// macro of that name, which adds the code location; lg2 calls the function.
#undef sd_journal_sendv
int sd_journal_sendv(const struct iovec* iov, int n)
{
    if (capturedJournal == nullptr)
    {
        return 0;
    }
    constexpr std::string_view priorityKey = "PRIORITY=";
    constexpr std::string_view messageKey = "MESSAGE=";
    JournalLine line;
    for (int i = 0; i < n; ++i)
    {
        const std::string_view field(static_cast<const char*>(iov[i].iov_base),
                                     iov[i].iov_len);
        if (field.starts_with(priorityKey))
        {
            const auto value = field.substr(priorityKey.size());
            std::from_chars(value.data(), value.data() + value.size(),
                            line.priority);
        }
        else if (field.starts_with(messageKey))
        {
            line.message = field.substr(messageKey.size());
        }
    }
    capturedJournal->push_back(std::move(line));
    return 0;
}

class NsmOpticalModuleInventoryTest : public Test
{
  protected:
    NsmOpticalModuleInventoryTest() :
        portPath(uniquePortPath()), bus(sdbusplus::bus::new_default()),
        sensor(bus, "Port_1", "NSM_NVLinkWithNetworkPort", portPath, 1)
    {}

    // update() records the generation when it issues the request.
    void issueRequest()
    {
        sensor.requestGeneration = sensor.getGeneration();
    }

    // The response to the request issued last, whatever happened since.
    uint8_t deliver(const Response& response)
    {
        return sensor.handleResponseMsg(
            reinterpret_cast<const nsm_msg*>(response.data()), response.size());
    }

    // A read with nothing between the request and its response.
    uint8_t handle(const Response& response)
    {
        issueRequest();
        return deliver(response);
    }

    void commitNormal()
    {
        EXPECT_EQ(handle(encodeResponse(normalRecords())), NSM_SW_SUCCESS);
        EXPECT_TRUE(sensor.baseIntf->available());
    }

    void expectNormalIdentity()
    {
        ASSERT_TRUE(sensor.hasIdentityInterfaces());
        EXPECT_EQ(sensor.identityIntf->serialNumber(), "MT2325FT01001");
        EXPECT_EQ(sensor.identityIntf->manufacturer(), "NVIDIA");
        EXPECT_EQ(sensor.identityIntf->partNumber(), "MMS4X00-NS400");
        EXPECT_EQ(sensor.identityIntf->dateCode(), "230615AB");
        EXPECT_EQ(sensor.identityIntf->version(), "A1");
        EXPECT_EQ(sensor.identityIntf->formFactor(),
                  TransceiverFormFactor::OSFP);
        EXPECT_EQ(sensor.identityIntf->managementInterface(),
                  TransceiverManagementInterfaceType::CMIS);
        EXPECT_EQ(sensor.identityIntf->mediaType(),
                  TransceiverMediaType::Optical);
    }

    // The "not available" state: interfaces published, defined values,
    // Present false, Available false.
    void expectNotAvailable()
    {
        ASSERT_TRUE(sensor.hasIdentityInterfaces());
        EXPECT_EQ(sensor.identityIntf->serialNumber(), "");
        EXPECT_EQ(sensor.identityIntf->manufacturer(), "");
        EXPECT_EQ(sensor.identityIntf->partNumber(), "");
        EXPECT_EQ(sensor.identityIntf->dateCode(), "");
        EXPECT_EQ(sensor.identityIntf->version(), "");
        EXPECT_EQ(sensor.identityIntf->formFactor(),
                  TransceiverFormFactor::Unknown);
        EXPECT_EQ(sensor.identityIntf->managementInterface(),
                  TransceiverManagementInterfaceType::Unknown);
        EXPECT_EQ(sensor.identityIntf->mediaType(),
                  TransceiverMediaType::Unknown);
        EXPECT_FALSE(sensor.baseIntf->present());
        EXPECT_FALSE(sensor.baseIntf->available());
        EXPECT_FALSE(sensor.identityCommitted);
    }

    std::string portPath;
    sdbusplus::bus_t bus;
    NsmOpticalModuleInventory sensor;
};

// ===========================================================================
// Construction and request
// ===========================================================================

TEST_F(NsmOpticalModuleInventoryTest, ConstructorPublishesBaseInterfacesOnly)
{
    EXPECT_EQ(sensor.getObjPath(), portPath + "/Transceiver");
    EXPECT_EQ(sensor.getPortObjPath(), portPath);
    EXPECT_EQ(sensor.getPortNumber(), 1);
    EXPECT_FALSE(sensor.hasIdentityInterfaces());

    EXPECT_EQ(sensor.baseIntf->prettyName(), "Transceiver Port_1");
    EXPECT_FALSE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());
    auto associations = sensor.baseIntf->associations();
    ASSERT_EQ(associations.size(), 1u);
    EXPECT_EQ(std::get<0>(associations[0]), "hosted_by");
    EXPECT_EQ(std::get<1>(associations[0]), "hosting");
    EXPECT_EQ(std::get<2>(associations[0]), portPath);

    EXPECT_EQ(sensor.getPresence(),
              NsmOpticalModuleInventory::Presence::Unknown);
    EXPECT_EQ(sensor.getGeneration(), 0u);
    EXPECT_FALSE(sensor.isUnsupported());
    EXPECT_EQ(sensor.getRefusal(), Refusal::None);
    EXPECT_FALSE(sensor.isOnSlowCadence());
    EXPECT_FALSE(sensor.isRefreshRequested());
}

TEST_F(NsmOpticalModuleInventoryTest, GenRequestMsgEncodesThePortNumber)
{
    auto request = sensor.genRequestMsg(/*eid=*/10, /*instanceId=*/1);
    ASSERT_TRUE(request.has_value());
    ASSERT_EQ(request->size(),
              sizeof(nsm_msg_hdr) +
                  sizeof(nsm_get_module_inventory_information_req));
    uint16_t port = 0;
    EXPECT_EQ(decode_get_module_inventory_information_req(
                  reinterpret_cast<const nsm_msg*>(request->data()),
                  request->size(), &port),
              NSM_SW_SUCCESS);
    EXPECT_EQ(port, 1);

    EXPECT_FALSE(
        sensor.genRequestMsg(/*eid=*/10, /*instanceId=*/NSM_INSTANCE_MAX + 1)
            .has_value());
}

// ===========================================================================
// handleResponseMsg: commit and clear
// ===========================================================================

TEST_F(NsmOpticalModuleInventoryTest,
       ValidResponseCommitsIdentityAndPublishesInterfaces)
{
    EXPECT_FALSE(sensor.hasIdentityInterfaces());
    EXPECT_EQ(handle(encodeResponse(normalRecords())), NSM_SW_SUCCESS);
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_TRUE(sensor.baseIntf->available());
    EXPECT_TRUE(sensor.identityCommitted);
}

TEST_F(NsmOpticalModuleInventoryTest, CommitClearsFieldsWithoutARecord)
{
    commitNormal();
    // Part number, cable identifier and cable type records missing in the
    // next response (the last one as with firmware released before the
    // cable type record was added).
    auto records = normalRecords();
    records.pop_back();                 // cable type
    records.erase(records.begin() + 3); // cable identifier
    records.erase(records.begin() + 2); // part number
    EXPECT_EQ(handle(encodeResponse(records)), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_EQ(sensor.identityIntf->partNumber(), "");
    EXPECT_EQ(sensor.identityIntf->formFactor(),
              TransceiverFormFactor::Unknown);
    EXPECT_EQ(sensor.identityIntf->managementInterface(),
              TransceiverManagementInterfaceType::Unknown);
    EXPECT_EQ(sensor.identityIntf->mediaType(), TransceiverMediaType::Unknown);
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_TRUE(sensor.baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryTest, CommitMapsTheCableIdentifier)
{
    EXPECT_EQ(
        handle(encodeResponse(normalRecords(NSM_CABLE_IDENTIFIER_QSFP28))),
        NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.identityIntf->formFactor(), TransceiverFormFactor::QSFP28);
    EXPECT_EQ(sensor.identityIntf->managementInterface(),
              TransceiverManagementInterfaceType::SFF);

    // Out of range: both enums Unknown (the raw value is nsmtool's only).
    EXPECT_EQ(handle(encodeResponse(normalRecords(200))), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.identityIntf->formFactor(),
              TransceiverFormFactor::Unknown);
    EXPECT_EQ(sensor.identityIntf->managementInterface(),
              TransceiverManagementInterfaceType::Unknown);
}

TEST_F(NsmOpticalModuleInventoryTest, CommitMapsTheCableType)
{
    using MT = TransceiverMediaType;
    // 4 (unplugged) is a presence indication, carried by Present and
    // Available; 0 and reserved values read Unknown like a missing record.
    const std::pair<uint8_t, MT> expected[] = {
        {NSM_CABLE_TYPE_UNIDENTIFIED, MT::Unknown},
        {NSM_CABLE_TYPE_ACTIVE_CABLE, MT::ActiveCable},
        {NSM_CABLE_TYPE_OPTICAL_MODULE, MT::Optical},
        {NSM_CABLE_TYPE_PASSIVE_COPPER, MT::PassiveCopper},
        {NSM_CABLE_TYPE_UNPLUGGED, MT::Unknown},
        {NSM_CABLE_TYPE_TWISTED_PAIR, MT::TwistedPair},
        {NSM_CABLE_TYPE_CPO, MT::CoPackagedOptics},
        {NSM_CABLE_TYPE_OE, MT::OpticalEngine},
        {NSM_CABLE_TYPE_ELS, MT::ExternalLaserSource},
        {NSM_CABLE_TYPE_MAX + 1, MT::Unknown},
        {0xFF, MT::Unknown},
    };
    for (const auto& [cableType, mediaType] : expected)
    {
        EXPECT_EQ(handle(encodeResponse(
                      normalRecords(NSM_CABLE_IDENTIFIER_OSFP, cableType))),
                  NSM_SW_SUCCESS);
        EXPECT_EQ(sensor.identityIntf->mediaType(), mediaType)
            << "cable type " << int(cableType);
        EXPECT_TRUE(sensor.baseIntf->present());
        EXPECT_TRUE(sensor.baseIntf->available());
    }

    // Cleared with the rest of the identity.
    EXPECT_EQ(handle(encodeResponse({})), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.identityIntf->mediaType(), MT::Unknown);
}

TEST_F(NsmOpticalModuleInventoryTest,
       EmptyRecordSetClearsIdentityKeepsInterfaces)
{
    commitNormal();
    EXPECT_EQ(handle(encodeResponse({})), NSM_SW_SUCCESS);
    expectNotAvailable();
}

// ===========================================================================
// handleCompletionCode: every path
// ===========================================================================

TEST_F(NsmOpticalModuleInventoryTest,
       InvalidStateForCommandIsTreatedAsAnEmptyCage)
{
    commitNormal();
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_INVALID_STATE_FOR_COMMAND)),
              NSM_SW_SUCCESS);
    expectNotAvailable();
    EXPECT_EQ(sensor.getRefusal(), Refusal::None);
    EXPECT_FALSE(sensor.isUnsupported());
    EXPECT_FALSE(sensor.isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryTest,
       BusAccessWithPresenceUnknownIsTreatedAsAnEmptyCage)
{
    // update() publishes the identity interfaces before the first read.
    sensor.publishIdentityInterfaces();
    ASSERT_EQ(sensor.getPresence(), Presence::Unknown);

    // More answers than the failed-read limit: none of them is a failed
    // read, so the port stays at the round-robin rate.
    for (size_t read = 0; read <= NsmOpticalModuleInventory::failedReadLimit;
         ++read)
    {
        EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)),
                  NSM_SW_SUCCESS)
            << "read " << read;
        expectNotAvailable();
        EXPECT_EQ(sensor.failedReads, 0u);
        EXPECT_EQ(sensor.getRefusal(), Refusal::None);
        EXPECT_FALSE(sensor.isUnsupported());
        EXPECT_FALSE(sensor.isOnSlowCadence());
    }
}

TEST_F(NsmOpticalModuleInventoryTest,
       BusAccessWithPresenceUnknownClearsTheIdentityHeld)
{
    // A module read on a port without a presence reading and then pulled:
    // only the answer for the empty cage says so.
    commitNormal();
    ASSERT_EQ(sensor.getPresence(), Presence::Unknown);
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)), NSM_SW_SUCCESS);
    expectNotAvailable();
    EXPECT_EQ(sensor.failedReads, 0u);
    EXPECT_FALSE(sensor.isOnSlowCadence());

    // The same once the Present reading of the port is lost.
    sensor.onPresenceChanged(true);
    commitNormal();
    sensor.onPresenceUnknown();
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)), NSM_SW_SUCCESS);
    expectNotAvailable();
    EXPECT_EQ(sensor.failedReads, 0u);
}

TEST_F(NsmOpticalModuleInventoryTest,
       BusAccessAfterNotPresentIsTreatedAsAnEmptyCage)
{
    commitNormal();
    sensor.onPresenceChanged(false);
    expectNotAvailable();
    ASSERT_TRUE(sensor.isOnSlowCadence());

    // The reads of the slow cadence are answered: the port stays cleared
    // and is held back by the skip rule alone, however many of them follow.
    sensor.slowVisits = 5;
    for (size_t read = 0; read <= NsmOpticalModuleInventory::failedReadLimit;
         ++read)
    {
        EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)),
                  NSM_SW_SUCCESS)
            << "read " << read;
        expectNotAvailable();
        EXPECT_EQ(sensor.failedReads, 0u);
        EXPECT_EQ(sensor.getRefusal(), Refusal::None);
        EXPECT_EQ(sensor.getPresence(), Presence::Absent);
        EXPECT_TRUE(sensor.isOnSlowCadence());
        // The cadence keeps running.
        EXPECT_EQ(sensor.slowVisits, 5u);
    }

    // Without the Not Present reading the port is back at the round-robin
    // rate.
    sensor.onPresenceUnknown();
    EXPECT_FALSE(sensor.isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryTest,
       BusAccessWhileReportedPresentIsAFailedRead)
{
    EXPECT_EQ(NsmOpticalModuleInventory::failedReadLimit, 3u);
    // pldmd reports the module Present and its identity was read.
    sensor.onPresenceChanged(true);
    commitNormal();
    ASSERT_EQ(sensor.getPresence(), Presence::Present);

    // A bus error on the populated port: the identity stays ...
    for (size_t read = 1; read < NsmOpticalModuleInventory::failedReadLimit;
         ++read)
    {
        EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)),
                  NSM_SW_ERROR_COMMAND_FAIL)
            << "read " << read;
        expectNormalIdentity();
        EXPECT_TRUE(sensor.baseIntf->present());
        EXPECT_TRUE(sensor.baseIntf->available());
        EXPECT_EQ(sensor.failedReads, read);
        EXPECT_FALSE(sensor.isOnSlowCadence());
    }
    // ... and the third one in a row marks it as not refreshed.
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)),
              NSM_SW_ERROR_COMMAND_FAIL);
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());
    EXPECT_EQ(sensor.failedReads, 3u);
    EXPECT_TRUE(sensor.isOnSlowCadence());

    // The module is pulled: Not Present clears, and the same answer is the
    // empty cage again.
    sensor.onPresenceChanged(false);
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)), NSM_SW_SUCCESS);
    expectNotAvailable();
    EXPECT_EQ(sensor.failedReads, 0u);
}

TEST_F(NsmOpticalModuleInventoryTest,
       BusAccessWhileReportedPresentStepsTheLadderUntilTheReadCommits)
{
    // An identity held from before; the Present indication arms the ladder.
    commitNormal();
    sensor.onPresenceChanged(true);
    ASSERT_TRUE(sensor.retryLadderArmed);

    for (size_t step = 1; step <= 2; ++step)
    {
        EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_BUS_ACCESS)),
                  NSM_SW_ERROR_COMMAND_FAIL)
            << "step " << step;
        // A failed read: the identity held is not cleared.
        expectNormalIdentity();
        EXPECT_TRUE(sensor.baseIntf->present());
        EXPECT_FALSE(sensor.baseIntf->available());
        EXPECT_EQ(sensor.failedReads, step);
        EXPECT_TRUE(sensor.retryLadderArmed);
        EXPECT_EQ(sensor.retryLadderStep, step);
        EXPECT_TRUE(sensor.retryLadderTimer->isRunning());
    }

    // The module answers: the read commits and ends the ladder.
    EXPECT_EQ(handle(encodeResponse(swappedRecords())), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.identityIntf->serialNumber(), swappedSerialNumber);
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_TRUE(sensor.baseIntf->available());
    EXPECT_EQ(sensor.failedReads, 0u);
    EXPECT_FALSE(sensor.retryLadderArmed);
    EXPECT_EQ(sensor.retryLadderStep, 0u);
    EXPECT_FALSE(sensor.retryLadderTimer->isRunning());
}

TEST_F(NsmOpticalModuleInventoryTest, InvalidDataMovesThePortToTheSlowCadence)
{
    commitNormal();
    sensor.onPresenceChanged(true);
    sensor.slowVisits = 5;
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_INVALID_DATA, 0x11)),
              NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(sensor.getRefusal(), Refusal::Port);
    EXPECT_FALSE(sensor.isUnsupported());
    EXPECT_TRUE(sensor.isOnSlowCadence());
    // The slow cadence starts with the refusal.
    EXPECT_EQ(sensor.slowVisits, 0u);
    EXPECT_FALSE(sensor.retryLadderArmed);
    expectNotAvailable();

    // The same answer again keeps the cadence running.
    sensor.slowVisits = 5;
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_INVALID_DATA, 0x11)),
              NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(sensor.slowVisits, 5u);

    // A failed read says nothing about the port: the refusal stays.
    EXPECT_EQ(handle(nonSuccessResponse(NSM_BUSY)), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(sensor.getRefusal(), Refusal::Port);

    // Any other answer ends it.
    EXPECT_EQ(handle(encodeResponse({})), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.getRefusal(), Refusal::None);
    EXPECT_FALSE(sensor.isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryTest, InvalidDataLengthKeepsTheIdentity)
{
    commitNormal();
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_INVALID_DATA_LENGTH, 0x22)),
              NSM_SW_ERROR_COMMAND_FAIL);
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_TRUE(sensor.baseIntf->available());
    EXPECT_EQ(sensor.getRefusal(), Refusal::None);
    EXPECT_EQ(sensor.failedReads, 1u);
}

TEST_F(NsmOpticalModuleInventoryTest, RetryableCodesKeepIdentityAndAvailable)
{
    const uint8_t retryable[] = {NSM_ERR_NOT_READY, NSM_BUSY, 0x55};
    for (uint8_t cc : retryable)
    {
        commitNormal();
        EXPECT_EQ(handle(nonSuccessResponse(cc, 0x33)),
                  NSM_SW_ERROR_COMMAND_FAIL)
            << "cc " << int(cc);
        expectNormalIdentity();
        EXPECT_TRUE(sensor.baseIntf->present());
        EXPECT_TRUE(sensor.baseIntf->available());
        EXPECT_EQ(sensor.failedReads, 1u);
    }

    // Available stays false as well once the identity was cleared.
    EXPECT_EQ(handle(encodeResponse({})), NSM_SW_SUCCESS);
    EXPECT_EQ(handle(nonSuccessResponse(NSM_BUSY)), NSM_SW_ERROR_COMMAND_FAIL);
    expectNotAvailable();
}

TEST_F(NsmOpticalModuleInventoryTest,
       UnsupportedCommandCodeMovesThePortToTheSlowCadence)
{
    commitNormal();
    sensor.onPresenceChanged(true);
    sensor.slowVisits = 5;
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_UNSUPPORTED_COMMAND_CODE)),
              NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_TRUE(sensor.isUnsupported());
    EXPECT_EQ(sensor.getRefusal(), Refusal::Command);
    EXPECT_TRUE(sensor.isOnSlowCadence());
    EXPECT_EQ(sensor.slowVisits, 0u);
    expectNotAvailable();
    EXPECT_FALSE(sensor.retryLadderArmed);

    // Repeated answers do not change the state.
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_UNSUPPORTED_COMMAND_CODE)),
              NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_TRUE(sensor.isUnsupported());

    // The device rejecting the port instead replaces the refusal.
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_INVALID_DATA)),
              NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(sensor.getRefusal(), Refusal::Port);
    EXPECT_FALSE(sensor.isUnsupported());

    // An identity ends it.
    commitNormal();
    EXPECT_EQ(sensor.getRefusal(), Refusal::None);
    EXPECT_FALSE(sensor.isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryTest, InvalidResponseLeavesTheIdentityUnchanged)
{
    commitNormal();
    auto records = normalRecords();
    records.resize(3);
    EXPECT_EQ(handle(encodeResponse(records, /*claimed=*/9)),
              NSM_SW_ERROR_LENGTH);
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->available());

    records = normalRecords();
    records.push_back(records.front()); // duplicate tag
    EXPECT_EQ(handle(encodeResponse(records)), NSM_SW_ERROR_DATA);
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->available());
    EXPECT_EQ(sensor.failedReads, 2u);
}

// ===========================================================================
// Failed reads
// ===========================================================================

TEST_F(NsmOpticalModuleInventoryTest,
       FailedReadsInARowDropAvailableAndKeepTheValues)
{
    EXPECT_EQ(NsmOpticalModuleInventory::failedReadLimit, 3u);
    commitNormal();
    sensor.slowVisits = 5;

    // A rejected response, a retryable code and a request without a
    // response count alike.
    auto records = normalRecords();
    records.push_back(records.front());
    EXPECT_EQ(handle(encodeResponse(records)), NSM_SW_ERROR_DATA);
    EXPECT_EQ(handle(nonSuccessResponse(NSM_ERR_NOT_READY)),
              NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_TRUE(sensor.baseIntf->available());
    EXPECT_FALSE(sensor.isOnSlowCadence());

    sensor.onReadFailed();
    EXPECT_EQ(sensor.failedReads, 3u);
    // The last identity read stays published, marked as not refreshed.
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());
    EXPECT_TRUE(sensor.isOnSlowCadence());
    EXPECT_EQ(sensor.slowVisits, 0u);

    // Further failures neither count on nor restart the cadence.
    sensor.slowVisits = 7;
    sensor.onReadFailed();
    EXPECT_EQ(sensor.failedReads, 3u);
    EXPECT_EQ(sensor.slowVisits, 7u);

    // An answered read ends the run.
    commitNormal();
    EXPECT_EQ(sensor.failedReads, 0u);
    EXPECT_FALSE(sensor.isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryTest, AnyAnswerResetsTheFailedReadCount)
{
    const Response answers[] = {
        encodeResponse(normalRecords()), encodeResponse({}),
        nonSuccessResponse(NSM_ERR_INVALID_STATE_FOR_COMMAND),
        // An answer while no module is reported present.
        nonSuccessResponse(NSM_ERR_BUS_ACCESS),
        nonSuccessResponse(NSM_ERR_INVALID_DATA),
        nonSuccessResponse(NSM_ERR_UNSUPPORTED_COMMAND_CODE)};
    for (const auto& answer : answers)
    {
        sensor.onReadFailed();
        sensor.onReadFailed();
        EXPECT_EQ(sensor.failedReads, 2u);
        handle(answer);
        EXPECT_EQ(sensor.failedReads, 0u);
    }

    // Two failures, an answer, two failures: never three in a row.
    commitNormal();
    sensor.onReadFailed();
    sensor.onReadFailed();
    commitNormal();
    sensor.onReadFailed();
    sensor.onReadFailed();
    EXPECT_TRUE(sensor.baseIntf->available());

    // onDeviceOnline() counts anew as well.
    sensor.onDeviceOnline();
    EXPECT_EQ(sensor.failedReads, 0u);
}

// ===========================================================================
// Presence, generation counter, debounce, retry ladder
// ===========================================================================

TEST_F(NsmOpticalModuleInventoryTest,
       NotPresentClearsIdentityAndBumpsGeneration)
{
    commitNormal();
    sensor.requestRefresh();
    sensor.onPresenceChanged(false);
    EXPECT_EQ(sensor.getPresence(),
              NsmOpticalModuleInventory::Presence::Absent);
    EXPECT_EQ(sensor.getGeneration(), 1u);
    EXPECT_FALSE(sensor.isRefreshRequested());
    EXPECT_FALSE(sensor.retryLadderArmed);
    expectNotAvailable();

    sensor.onPresenceChanged(false);
    EXPECT_EQ(sensor.getGeneration(), 2u);
}

TEST_F(NsmOpticalModuleInventoryTest, PresentRequestsADebouncedRefresh)
{
    sensor.onPresenceChanged(true);
    EXPECT_EQ(sensor.getPresence(),
              NsmOpticalModuleInventory::Presence::Present);
    EXPECT_TRUE(sensor.isRefreshRequested());
    EXPECT_TRUE(sensor.retryLadderArmed);
    EXPECT_TRUE(sensor.debounceTimer->isRunning());

    // The device task consumed the refresh; a second Present inside the 1 s
    // window coalesces into one trailing refresh.
    sensor.refreshRequested = false;
    sensor.onPresenceChanged(true);
    EXPECT_FALSE(sensor.isRefreshRequested());
    EXPECT_TRUE(sensor.refreshPendingAfterDebounce);
    sensor.onDebounceTimer();
    EXPECT_TRUE(sensor.isRefreshRequested());
    EXPECT_FALSE(sensor.refreshPendingAfterDebounce);

    // Not Present inside the window cancels the pending refresh.
    sensor.refreshRequested = false;
    sensor.onPresenceChanged(true);
    sensor.onPresenceChanged(false);
    EXPECT_FALSE(sensor.refreshPendingAfterDebounce);
    sensor.onDebounceTimer();
    EXPECT_FALSE(sensor.isRefreshRequested());
    EXPECT_EQ(NsmOpticalModuleInventory::refreshDebounce,
              std::chrono::milliseconds(1000));
}

TEST_F(NsmOpticalModuleInventoryTest,
       PresentIndicationDropsAvailableUntilTheReadCommits)
{
    commitNormal();
    // Presence was unknown; the identity held may be of another module.
    sensor.onPresenceChanged(true);
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());

    // A failed read does not bring it back ...
    EXPECT_EQ(handle(nonSuccessResponse(NSM_BUSY)), NSM_SW_ERROR_COMMAND_FAIL);
    expectNormalIdentity();
    EXPECT_FALSE(sensor.baseIntf->available());

    // ... the committed read does.
    commitNormal();
    EXPECT_TRUE(sensor.baseIntf->available());

    // Every further indication does the same, also inside the debounce
    // window.
    sensor.onPresenceChanged(true);
    EXPECT_FALSE(sensor.baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryTest, LateResponseIsDiscardedByTheGeneration)
{
    // update() captured the generation when it issued the request ...
    issueRequest();
    // ... then Not Present arrived while the request was on the wire.
    sensor.onPresenceChanged(false);
    EXPECT_EQ(deliver(encodeResponse(normalRecords())), NSM_SW_SUCCESS);
    EXPECT_FALSE(sensor.hasIdentityInterfaces());
    EXPECT_FALSE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());

    // The next request runs under the current generation and commits.
    EXPECT_EQ(handle(encodeResponse(normalRecords())), NSM_SW_SUCCESS);
    expectNormalIdentity();
}

TEST_F(NsmOpticalModuleInventoryTest,
       ResponseAfterDeviceOfflineIsDiscardedByTheGeneration)
{
    commitNormal();
    // update() captured the generation when it issued the request ...
    issueRequest();
    // ... then the device went offline while the request was on the wire.
    sensor.handleOfflineState();
    EXPECT_FALSE(sensor.baseIntf->available());

    // The response of another module arrives afterwards: discarded, the
    // identity read before stays published and stays unavailable.
    EXPECT_EQ(deliver(encodeResponse(swappedRecords())), NSM_SW_SUCCESS);
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());
    EXPECT_EQ(sensor.failedReads, 0u);

    // A request issued after the transition commits.
    EXPECT_EQ(handle(encodeResponse(swappedRecords())), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor.identityIntf->serialNumber(), swappedSerialNumber);
    EXPECT_TRUE(sensor.baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryTest,
       EveryLifecycleEventBumpsTheGenerationPresenceUnknownDoesNot)
{
    EXPECT_EQ(sensor.getGeneration(), 0u);
    sensor.onPresenceChanged(true);
    EXPECT_EQ(sensor.getGeneration(), 1u);
    // Also a Present indication inside the debounce window.
    ASSERT_TRUE(sensor.debounceTimer->isRunning());
    sensor.onPresenceChanged(true);
    EXPECT_EQ(sensor.getGeneration(), 2u);
    sensor.onPresenceChanged(false);
    EXPECT_EQ(sensor.getGeneration(), 3u);
    sensor.handleOfflineState();
    EXPECT_EQ(sensor.getGeneration(), 4u);
    sensor.onDeviceOnline();
    EXPECT_EQ(sensor.getGeneration(), 5u);

    // Presence unknown says nothing about the identity.
    ASSERT_EQ(sensor.getPresence(), Presence::Absent);
    sensor.onPresenceUnknown();
    EXPECT_EQ(sensor.getPresence(), Presence::Unknown);
    EXPECT_EQ(sensor.getGeneration(), 5u);
}

TEST_F(NsmOpticalModuleInventoryTest,
       NeedsUpdateFollowsTheRoundRobinAndForcedRefreshes)
{
    EXPECT_TRUE(sensor.needsUpdate(farFuture));
    EXPECT_FALSE(sensor.needsUpdate(0));
    sensor.requestRefresh();
    EXPECT_TRUE(sensor.needsUpdate(0));
    sensor.refreshRequested = false;

    // A port on the slow cadence is due like any other one: update()
    // counts its visits.
    sensor.publishIdentityInterfaces();
    sensor.onPresenceChanged(false);
    EXPECT_TRUE(sensor.isOnSlowCadence());
    EXPECT_TRUE(sensor.needsUpdate(farFuture));
    EXPECT_FALSE(sensor.needsUpdate(0));
}

TEST_F(NsmOpticalModuleInventoryTest, SlowCadenceCoversEveryHeldBackState)
{
    EXPECT_EQ(NsmOpticalModuleInventory::slowReadInterval, 16u);
    EXPECT_FALSE(sensor.isOnSlowCadence());

    // A cage reported empty before support is decided still needs the
    // capability probe ...
    sensor.slowVisits = 5;
    sensor.onPresenceChanged(false);
    EXPECT_FALSE(sensor.isOnSlowCadence());
    // ... and is held back once the identity interfaces exist. The cadence
    // starts with the indication.
    EXPECT_EQ(sensor.slowVisits, 0u);
    sensor.publishIdentityInterfaces();
    EXPECT_TRUE(sensor.isOnSlowCadence());
    // Until the presence reading is no longer valid, or says Present.
    sensor.onPresenceUnknown();
    EXPECT_FALSE(sensor.isOnSlowCadence());
    sensor.onPresenceChanged(false);
    EXPECT_TRUE(sensor.isOnSlowCadence());
    sensor.onPresenceChanged(true);
    EXPECT_FALSE(sensor.isOnSlowCadence());

    sensor.notAdvertised = true;
    EXPECT_TRUE(sensor.isOnSlowCadence());
    EXPECT_TRUE(sensor.isUnsupported());
    sensor.notAdvertised = false;

    sensor.refusal = Refusal::Port;
    EXPECT_TRUE(sensor.isOnSlowCadence());
    sensor.refusal = Refusal::Command;
    EXPECT_TRUE(sensor.isOnSlowCadence());
    sensor.refusal = Refusal::None;

    sensor.failedReads = NsmOpticalModuleInventory::failedReadLimit - 1;
    EXPECT_FALSE(sensor.isOnSlowCadence());
    sensor.failedReads = NsmOpticalModuleInventory::failedReadLimit;
    EXPECT_TRUE(sensor.isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryTest, RetryLadderStepsFourTimesThenExhausts)
{
    EXPECT_EQ(NsmOpticalModuleInventory::retryLadder.size(), 4u);
    EXPECT_EQ(NsmOpticalModuleInventory::retryLadder[0],
              std::chrono::seconds(2));
    EXPECT_EQ(NsmOpticalModuleInventory::retryLadder[3],
              std::chrono::seconds(20));

    // Not armed: answers without records do not start timers.
    sensor.stepRetryLadder();
    EXPECT_FALSE(sensor.retryLadderTimer->isRunning());

    sensor.onPresenceChanged(true);
    for (size_t step = 1; step <= 4; ++step)
    {
        EXPECT_EQ(handle(encodeResponse({})), NSM_SW_SUCCESS);
        EXPECT_EQ(sensor.retryLadderStep, step);
        EXPECT_TRUE(sensor.retryLadderArmed);
        EXPECT_TRUE(sensor.retryLadderTimer->isRunning());
    }
    EXPECT_EQ(handle(encodeResponse({})), NSM_SW_SUCCESS);
    EXPECT_FALSE(sensor.retryLadderArmed);

    // The timer callback requests the refresh only while armed.
    sensor.refreshRequested = false;
    sensor.onRetryLadderTimer();
    EXPECT_FALSE(sensor.isRefreshRequested());
    sensor.onPresenceChanged(true);
    sensor.refreshRequested = false;
    sensor.onRetryLadderTimer();
    EXPECT_TRUE(sensor.isRefreshRequested());

    // A committed identity disarms the ladder.
    commitNormal();
    EXPECT_FALSE(sensor.retryLadderArmed);
    EXPECT_EQ(sensor.retryLadderStep, 0u);
    EXPECT_FALSE(sensor.retryLadderTimer->isRunning());
}

TEST_F(NsmOpticalModuleInventoryTest, OfflineRetainsIdentityAndStopsTheLadder)
{
    commitNormal();
    sensor.onPresenceChanged(true);
    sensor.handleOfflineState();
    expectNormalIdentity();
    EXPECT_TRUE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());
    EXPECT_FALSE(sensor.retryLadderArmed);

    sensor.refreshRequested = false;
    sensor.onDeviceOnline();
    EXPECT_TRUE(sensor.reprobeRequested);
    EXPECT_TRUE(sensor.isRefreshRequested());
}

// ===========================================================================
// Static helpers
// ===========================================================================

TEST_F(NsmOpticalModuleInventoryTest, SanitizeFieldTrimsAndReplacesNonPrintable)
{
    const uint8_t dirty[16] = {'N', 'V', 'I', 0x01, 'D', 'I', 0xFF, 'A',
                               ' ', ' ', ' ', 0,    0,   0,   0,    0};
    EXPECT_EQ(NsmOpticalModuleInventory::sanitizeField(dirty, sizeof(dirty)),
              "NVI?DI?A");
    const uint8_t leading[6] = {' ', 0, 'A', 'B', ' ', 0};
    EXPECT_EQ(
        NsmOpticalModuleInventory::sanitizeField(leading, sizeof(leading)),
        "AB");
    EXPECT_EQ(NsmOpticalModuleInventory::sanitizeField(leading, sizeof(leading),
                                                       /*stripLeading=*/false),
              " ?AB");
    EXPECT_EQ(NsmOpticalModuleInventory::sanitizeField(dirty, 0), "");
}

TEST_F(NsmOpticalModuleInventoryTest, IdentifierTablesCoverEveryValue)
{
    using FF = TransceiverFormFactor;
    using MI = TransceiverManagementInterfaceType;
    const FF expected[] = {FF::QSFP28,
                           FF::QSFPPlus,
                           FF::SFP28OrSFPPlus,
                           FF::QSA,
                           FF::Backplane,
                           FF::SFPDD,
                           FF::QSFPDD,
                           FF::QSFPCMIS,
                           FF::OSFP,
                           FF::ChipToChip,
                           FF::DSFP,
                           FF::QSFPSplitCable,
                           FF::CoPackagedOptics,
                           FF::OpticalEngine,
                           FF::ExternalLaserSource};
    // CMIS and SFF where the identifier names a module memory map; the
    // backplane, chip-to-chip and co-packaged identifiers do not.
    const MI interfaces[] = {MI::SFF,     MI::SFF,     MI::SFF,    MI::SFF,
                             MI::Unknown, MI::CMIS,    MI::CMIS,   MI::CMIS,
                             MI::CMIS,    MI::Unknown, MI::CMIS,   MI::SFF,
                             MI::Unknown, MI::Unknown, MI::Unknown};
    for (uint8_t id = 0; id <= NSM_CABLE_IDENTIFIER_MAX; ++id)
    {
        EXPECT_EQ(NsmOpticalModuleInventory::toFormFactor(id), expected[id])
            << "identifier " << int(id);
        EXPECT_EQ(NsmOpticalModuleInventory::toManagementInterface(id),
                  interfaces[id])
            << "identifier " << int(id);
    }
    EXPECT_EQ(
        NsmOpticalModuleInventory::toFormFactor(NSM_CABLE_IDENTIFIER_MAX + 1),
        FF::Unknown);
    EXPECT_EQ(NsmOpticalModuleInventory::toFormFactor(
                  NSM_CABLE_IDENTIFIER_UNAVAILABLE),
              FF::Unknown);
    EXPECT_EQ(NsmOpticalModuleInventory::toManagementInterface(
                  NSM_CABLE_IDENTIFIER_UNAVAILABLE),
              MI::Unknown);
}

TEST_F(NsmOpticalModuleInventoryTest, MediaTypeTableCoversEveryValue)
{
    using MT = TransceiverMediaType;
    const MT expected[] = {
        MT::Unknown,          MT::ActiveCable,   MT::Optical,
        MT::PassiveCopper,    MT::Unknown,       MT::TwistedPair,
        MT::CoPackagedOptics, MT::OpticalEngine, MT::ExternalLaserSource};
    for (uint8_t cableType = 0; cableType <= NSM_CABLE_TYPE_MAX; ++cableType)
    {
        EXPECT_EQ(NsmOpticalModuleInventory::toMediaType(cableType),
                  expected[cableType])
            << "cable type " << int(cableType);
    }
    EXPECT_EQ(NsmOpticalModuleInventory::toMediaType(NSM_CABLE_TYPE_MAX + 1),
              MT::Unknown);
    EXPECT_EQ(NsmOpticalModuleInventory::toMediaType(0xFF), MT::Unknown);
}

// ===========================================================================
// update() through a mocked device
// ===========================================================================

struct NsmOpticalModuleInventoryUpdateTest :
    public Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    const uuid_t bridgeUuid = "STATIC:2:0:NSM_DEVICE_INSTANCE_NUMBER:70";

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> bridge;
    std::string portPath = uniquePortPath();

    NsmOpticalModuleInventoryUpdateTest() : SensorManagerTest(devices)
    {
        bridge = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(bridgeUuid));
        EXPECT_NE(bridge, nullptr);
    }

    ~NsmOpticalModuleInventoryUpdateTest()
    {
        cleanupDeviceSensors(devices);
    }

    void advertise(bool advertised)
    {
        ASSERT_GT(bridge->messageTypesToCommandCodeMatrix.size(),
                  static_cast<size_t>(NSM_TYPE_NETWORK_PORT));
        bridge->messageTypesToCommandCodeMatrix
            [NSM_TYPE_NETWORK_PORT][NSM_GET_MODULE_INVENTORY_INFORMATION] =
            advertised;
    }

    std::unique_ptr<NsmOpticalModuleInventory> makeSensor()
    {
        return std::make_unique<NsmOpticalModuleInventory>(
            utils::DBusHandler::getBus(), "Port_1", "NSM_NVLinkWithNetworkPort",
            portPath, 1);
    }

    uint8_t run(NsmOpticalModuleInventory& sensor)
    {
        return sensor.update(bridge).data();
    }

    // The visits of a port on the slow cadence that issue no request: all
    // but the last one of an interval.
    void runIdleVisits(NsmOpticalModuleInventory& sensor)
    {
        EXPECT_CALL(*bridge, sensorIO).Times(0);
        for (size_t visit = 1;
             visit < NsmOpticalModuleInventory::slowReadInterval; ++visit)
        {
            EXPECT_EQ(run(sensor), NSM_SW_SUCCESS) << "visit " << visit;
        }
        Mock::VerifyAndClearExpectations(bridge.get());
    }

    // A transport failure: no response, non-success rc.
    static auto failingIO()
    {
        return [](eid_t, Request&, std::shared_ptr<const nsm_msg>&, size_t&,
                  bool) -> requester::Coroutine {
            // coverity[missing_return]
            co_return NSM_SW_ERROR_COMMAND_FAIL;
        };
    }

    // A response that event() overtakes on the wire: event(), if any, runs
    // after the request went out and before the response is handled.
    static auto overtakenIO(const Response& response,
                            std::function<void()> event)
    {
        return [response, event](
                   eid_t, Request&, std::shared_ptr<const nsm_msg>& responseMsg,
                   size_t& responseLen, bool) -> requester::Coroutine {
            responseLen = response.size();
            auto copy = static_cast<uint8_t*>(malloc(responseLen));
            memcpy(copy, response.data(), responseLen);
            responseMsg = std::shared_ptr<const nsm_msg>(
                reinterpret_cast<const nsm_msg*>(copy),
                [](const nsm_msg* ptr) { free(const_cast<nsm_msg*>(ptr)); });
            if (event)
            {
                event();
            }
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        };
    }

    // The same for a request that gets no response.
    static auto overtakenFailingIO(std::function<void()> event)
    {
        return [event](eid_t, Request&, std::shared_ptr<const nsm_msg>&,
                       size_t&, bool) -> requester::Coroutine {
            if (event)
            {
                event();
            }
            // coverity[missing_return]
            co_return NSM_SW_ERROR_COMMAND_FAIL;
        };
    }

    // A visit that issues one request and gets the given records back;
    // event(), if any, runs while the request is on the wire.
    void runRead(NsmOpticalModuleInventory& sensor,
                 const std::vector<Record>& records,
                 std::function<void()> event = {})
    {
        EXPECT_CALL(*bridge, sensorIO)
            .WillOnce(overtakenIO(encodeResponse(records), std::move(event)));
        EXPECT_EQ(run(sensor), NSM_SW_SUCCESS);
        Mock::VerifyAndClearExpectations(bridge.get());
    }

    // A visit that issues one request and gets no response; event(), if
    // any, runs while the request is on the wire.
    void runFailingRead(NsmOpticalModuleInventory& sensor,
                        std::function<void()> event = {})
    {
        EXPECT_CALL(*bridge, sensorIO)
            .WillOnce(overtakenFailingIO(std::move(event)));
        EXPECT_EQ(run(sensor), NSM_SW_ERROR_COMMAND_FAIL);
        Mock::VerifyAndClearExpectations(bridge.get());
    }

    // NsmDevice::setOffline() marks the device inactive and calls
    // handleOfflineState() on its sensors.
    void deviceGoesOffline(NsmOpticalModuleInventory& sensor)
    {
        bridge->isDeviceActive = false;
        sensor.handleOfflineState();
    }

    // NsmDevice::setOnline() calls onDeviceOnline() on every sensor and
    // marks the device active. It runs after an offline transition and
    // also when the device is discovered again, where handleOfflineState()
    // has not run.
    void deviceComesOnline(NsmOpticalModuleInventory& sensor)
    {
        sensor.onDeviceOnline();
        bridge->isDeviceActive = true;
    }
};

TEST_F(NsmOpticalModuleInventoryUpdateTest, OfflineDeviceIssuesNoRequest)
{
    auto sensor = makeSensor();
    advertise(true);
    bridge->isDeviceActive = false;
    EXPECT_CALL(*bridge, sensorIO).Times(0);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_FALSE(sensor->hasIdentityInterfaces());
    EXPECT_FALSE(sensor->isUnsupported());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest, MatrixNotRetrievedStaysDue)
{
    auto sensor = makeSensor();
    advertise(true);
    bridge->areMessageTypesRetrieved = false;
    EXPECT_CALL(*bridge, sensorIO).Times(0);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_TRUE(sensor->isRefreshRequested());
    EXPECT_FALSE(sensor->hasIdentityInterfaces());
    EXPECT_FALSE(sensor->isUnsupported());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       NotAdvertisedIsUnsupportedAndReprobedOnForcedRefresh)
{
    auto sensor = makeSensor();
    advertise(false);
    EXPECT_CALL(*bridge, sensorIO).Times(0);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_TRUE(sensor->isUnsupported());
    EXPECT_FALSE(sensor->hasIdentityInterfaces());
    EXPECT_FALSE(sensor->baseIntf->available());

    // Visits in between neither probe nor read.
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_TRUE(sensor->isUnsupported());
    Mock::VerifyAndClearExpectations(bridge.get());

    // A forced refresh re-probes: the device advertises 0x18 now.
    advertise(true);
    sensor->requestRefresh();
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_FALSE(sensor->isUnsupported());
    ASSERT_TRUE(sensor->hasIdentityInterfaces());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       NotAdvertisedIsReprobedEverySixteenthVisit)
{
    auto sensor = makeSensor();
    advertise(false);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_TRUE(sensor->isUnsupported());

    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    for (size_t visit = 1; visit < NsmOpticalModuleInventory::slowReadInterval;
         ++visit)
    {
        EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
        EXPECT_TRUE(sensor->isUnsupported()) << "visit " << visit;
    }
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_FALSE(sensor->isUnsupported());
    EXPECT_TRUE(sensor->hasIdentityInterfaces());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       AdvertisedPublishesIdentityInterfacesAndReads)
{
    auto sensor = makeSensor();
    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    ASSERT_TRUE(sensor->hasIdentityInterfaces());
    EXPECT_EQ(sensor->identityIntf->manufacturer(), "NVIDIA");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest, EmptyCageGetsTheProbeOnly)
{
    auto sensor = makeSensor();
    advertise(true);
    sensor->onPresenceChanged(false);
    EXPECT_CALL(*bridge, sensorIO).Times(0);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    // Support decided and visible, no device traffic for the empty cage.
    ASSERT_TRUE(sensor->hasIdentityInterfaces());
    EXPECT_EQ(sensor->identityIntf->formFactor(),
              TransceiverFormFactor::Unknown);
    EXPECT_EQ(sensor->identityIntf->mediaType(), TransceiverMediaType::Unknown);
    EXPECT_FALSE(sensor->baseIntf->available());
    EXPECT_TRUE(sensor->isOnSlowCadence());
    Mock::VerifyAndClearExpectations(bridge.get());

    // A forced refresh reads even while pldmd reports the cage empty.
    sensor->requestRefresh();
    EXPECT_CALL(*bridge, sensorIO).WillOnce(mockSensorIO(encodeResponse({})));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       CageReportedEmptyIsStillReadEverySixteenthVisit)
{
    auto sensor = makeSensor();
    advertise(true);
    sensor->onPresenceChanged(false);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS); // capability probe
    ASSERT_TRUE(sensor->isOnSlowCadence());

    // The skip rule is bounded: the last visit of every interval reads.
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO).WillOnce(mockSensorIO(encodeResponse({})));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
    EXPECT_FALSE(sensor->baseIntf->present());

    // A module the Present indication never arrived for is found by the
    // next such read; the stale Not Present no longer holds the port back.
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_TRUE(sensor->baseIntf->available());
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_FALSE(sensor->isOnSlowCadence());

    // Back at the round-robin rate.
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       BusAccessForACageReportedEmptyIsReadEverySixteenthVisit)
{
    auto sensor = makeSensor();
    advertise(true);
    sensor->onPresenceChanged(false);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS); // capability probe
    ASSERT_TRUE(sensor->isOnSlowCadence());

    // The last visit of every interval reads and is answered: more such
    // reads than the failed-read limit leave no failed read behind.
    for (size_t read = 0; read <= NsmOpticalModuleInventory::failedReadLimit;
         ++read)
    {
        runIdleVisits(*sensor);
        EXPECT_CALL(*bridge, sensorIO)
            .WillOnce(mockSensorIO(nonSuccessResponse(NSM_ERR_BUS_ACCESS)));
        EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS) << "read " << read;
        Mock::VerifyAndClearExpectations(bridge.get());
        EXPECT_EQ(sensor->failedReads, 0u);
        EXPECT_EQ(sensor->getPresence(), Presence::Absent);
        EXPECT_EQ(sensor->identityIntf->serialNumber(), "");
        EXPECT_FALSE(sensor->baseIntf->present());
        EXPECT_FALSE(sensor->baseIntf->available());
        EXPECT_TRUE(sensor->isOnSlowCadence());
    }

    // A module the Present indication never arrived for is found by the
    // next such read.
    runIdleVisits(*sensor);
    runRead(*sensor, normalRecords());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_TRUE(sensor->baseIntf->available());
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_FALSE(sensor->isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest, NotPresentRestartsTheSlowCadence)
{
    auto sensor = makeSensor();
    advertise(true);
    sensor->onPresenceChanged(false);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS); // capability probe
    runIdleVisits(*sensor);

    // A new Not Present indication one visit before the read: the device
    // may still hold the identity of the removed module, so the read is a
    // whole interval away again.
    sensor->onPresenceChanged(false);
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO).WillOnce(mockSensorIO(encodeResponse({})));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest, LateResponseIsDiscarded)
{
    auto sensor = makeSensor();
    advertise(true);
    NsmOpticalModuleInventory* raw = sensor.get();
    // Not Present arrives while the request is on the wire.
    runRead(*sensor, normalRecords(),
            [raw]() { raw->onPresenceChanged(false); });
    EXPECT_EQ(sensor->getGeneration(), 1u);
    ASSERT_TRUE(sensor->hasIdentityInterfaces());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "");
    EXPECT_FALSE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       ResponseAfterDeviceOfflineIsDiscarded)
{
    auto sensor = makeSensor();
    advertise(true);
    runRead(*sensor, normalRecords());
    ASSERT_TRUE(sensor->baseIntf->available());

    // The device goes offline while the next request is on the wire and
    // the response is delivered afterwards.
    NsmOpticalModuleInventory* raw = sensor.get();
    runRead(*sensor, swappedRecords(),
            [this, raw]() { deviceGoesOffline(*raw); });
    EXPECT_EQ(sensor->getGeneration(), 1u);
    // Discarded: the identity read before stays published, unavailable.
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());
    EXPECT_EQ(sensor->failedReads, 0u);

    // It stays that way while the device is offline: no request goes out.
    EXPECT_CALL(*bridge, sensorIO).Times(0);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_FALSE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       ResponseFromBeforeAnOfflineOnlineCycleIsDiscarded)
{
    auto sensor = makeSensor();
    advertise(true);
    runRead(*sensor, normalRecords());

    // The device goes offline and comes back while a request is on the
    // wire; the response to that request arrives afterwards.
    NsmOpticalModuleInventory* raw = sensor.get();
    runRead(*sensor, normalRecords(), [this, raw]() {
        deviceGoesOffline(*raw);
        deviceComesOnline(*raw);
    });
    EXPECT_EQ(sensor->getGeneration(), 2u);
    // It belongs to the previous device lifecycle: Available stays false.
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());

    // The read forced by onDeviceOnline() commits and reports the module
    // swapped during the outage.
    EXPECT_TRUE(sensor->isRefreshRequested());
    runRead(*sensor, swappedRecords());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), swappedSerialNumber);
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       RediscoveryDiscardsTheResponseOnTheWire)
{
    auto sensor = makeSensor();
    advertise(true);
    runRead(*sensor, normalRecords());
    ASSERT_TRUE(sensor->baseIntf->available());

    // The device is discovered again: no handleOfflineState(), only
    // onDeviceOnline(), with a request on the wire.
    NsmOpticalModuleInventory* raw = sensor.get();
    runRead(*sensor, swappedRecords(), [this, raw]() {
        deviceComesOnline(*raw);
        // The identity published stays as it is, and available.
        EXPECT_EQ(raw->identityIntf->serialNumber(), "MT2325FT01001");
        EXPECT_TRUE(raw->baseIntf->available());
    });
    EXPECT_EQ(sensor->getGeneration(), 1u);
    // The response to the request from before that discovery is
    // discarded ...
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_TRUE(sensor->baseIntf->available());

    // ... and the read forced by onDeviceOnline() commits.
    EXPECT_TRUE(sensor->isRefreshRequested());
    runRead(*sensor, swappedRecords());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), swappedSerialNumber);
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       ResponseFromBeforeAPresentIndicationDoesNotRestoreAvailable)
{
    auto sensor = makeSensor();
    advertise(true);
    runRead(*sensor, normalRecords());
    ASSERT_TRUE(sensor->baseIntf->available());

    // Present is indicated while a round-robin read is on the wire: its
    // response may describe the module that was there before.
    NsmOpticalModuleInventory* raw = sensor.get();
    runRead(*sensor, normalRecords(),
            [raw]() { raw->onPresenceChanged(true); });
    EXPECT_EQ(sensor->getGeneration(), 1u);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_FALSE(sensor->baseIntf->available());
    // The discarded response neither disarms nor steps the ladder ...
    EXPECT_TRUE(sensor->retryLadderArmed);
    EXPECT_EQ(sensor->retryLadderStep, 0u);

    // ... and the read forced by the indication restores Available.
    EXPECT_TRUE(sensor->isRefreshRequested());
    runRead(*sensor, swappedRecords());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), swappedSerialNumber);
    EXPECT_TRUE(sensor->baseIntf->available());
    EXPECT_FALSE(sensor->retryLadderArmed);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       FailureOfARequestOvertakenByALifecycleEventIsNotCounted)
{
    auto sensor = makeSensor();
    advertise(true);
    NsmOpticalModuleInventory* raw = sensor.get();

    // No response and nothing in between: a failed read.
    runFailingRead(*sensor);
    EXPECT_EQ(sensor->failedReads, 1u);

    // The device goes offline while the request is on the wire: the
    // failure says nothing about the lifecycle that follows.
    runFailingRead(*sensor, [this, raw]() { deviceGoesOffline(*raw); });
    EXPECT_EQ(sensor->failedReads, 1u);

    // Back online, failed reads are counted anew ...
    deviceComesOnline(*sensor);
    EXPECT_EQ(sensor->failedReads, 0u);
    runFailingRead(*sensor);
    EXPECT_EQ(sensor->failedReads, 1u);

    // ... and a request from before an offline-online cycle does not
    // count against the new device lifecycle.
    runFailingRead(*sensor, [this, raw]() {
        deviceGoesOffline(*raw);
        deviceComesOnline(*raw);
    });
    EXPECT_EQ(sensor->failedReads, 0u);

    // Nor does one from before the device is discovered again without
    // having gone offline.
    runFailingRead(*sensor);
    EXPECT_EQ(sensor->failedReads, 1u);
    runFailingRead(*sensor, [this, raw]() { deviceComesOnline(*raw); });
    EXPECT_EQ(sensor->failedReads, 0u);

    // A Present indication: the failure of the request it overtook is
    // neither counted nor a step of the ladder it armed ...
    runFailingRead(*sensor, [raw]() { raw->onPresenceChanged(true); });
    EXPECT_EQ(sensor->failedReads, 0u);
    EXPECT_TRUE(sensor->retryLadderArmed);
    EXPECT_EQ(sensor->retryLadderStep, 0u);
    // ... while the failure of the read the indication forced is both.
    runFailingRead(*sensor);
    EXPECT_EQ(sensor->failedReads, 1u);
    EXPECT_EQ(sensor->retryLadderStep, 1u);

    // A Not Present indication.
    runFailingRead(*sensor, [raw]() { raw->onPresenceChanged(false); });
    EXPECT_EQ(sensor->failedReads, 1u);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       PresenceUnknownDoesNotDiscardTheResponseOnTheWire)
{
    auto sensor = makeSensor();
    advertise(true);
    sensor->onPresenceChanged(true);
    runRead(*sensor, normalRecords());
    ASSERT_TRUE(sensor->baseIntf->available());
    const auto generation = sensor->getGeneration();

    // The presence reading is lost while a request is on the wire. That is
    // not a lifecycle event of the identity: Available stays ...
    NsmOpticalModuleInventory* raw = sensor.get();
    runRead(*sensor, swappedRecords(), [raw]() {
        raw->onPresenceUnknown();
        EXPECT_TRUE(raw->baseIntf->available());
    });
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_EQ(sensor->getGeneration(), generation);
    // ... and the answer, a valid reading of the port, is committed.
    EXPECT_EQ(sensor->identityIntf->serialNumber(), swappedSerialNumber);
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       TransportFailureKeepsIdentityAndStepsTheLadder)
{
    auto sensor = makeSensor();
    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())))
        .WillOnce(failingIO());
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_TRUE(sensor->baseIntf->available());

    sensor->onPresenceChanged(true);
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    // The identity read before the indication stays, not available.
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());
    EXPECT_EQ(sensor->failedReads, 1u);
    EXPECT_TRUE(sensor->retryLadderArmed);
    EXPECT_EQ(sensor->retryLadderStep, 1u);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       UnansweredPortIsReadOnTheSlowCadenceUntilItAnswers)
{
    auto sensor = makeSensor();
    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    Mock::VerifyAndClearExpectations(bridge.get());

    // Presence unknown: the round-robin reads, and the device stops
    // answering.
    EXPECT_CALL(*bridge, sensorIO)
        .Times(NsmOpticalModuleInventory::failedReadLimit)
        .WillRepeatedly(failingIO());
    for (size_t read = 1; read < NsmOpticalModuleInventory::failedReadLimit;
         ++read)
    {
        EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
        EXPECT_TRUE(sensor->baseIntf->available()) << "read " << read;
        EXPECT_FALSE(sensor->isOnSlowCadence());
    }
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    // The identity stays, marked as not refreshed.
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());
    EXPECT_TRUE(sensor->isOnSlowCadence());

    // The visits in between do not ask the device ...
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO).WillOnce(failingIO());
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_TRUE(sensor->isOnSlowCadence());

    // ... a forced refresh reads at once and leaves the cadence as it is
    // when that read fails too ...
    sensor->requestRefresh();
    EXPECT_CALL(*bridge, sensorIO).WillOnce(failingIO());
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_TRUE(sensor->isOnSlowCadence());

    // ... and the first answer ends it.
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .Times(2)
        .WillRepeatedly(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_TRUE(sensor->baseIntf->available());
    EXPECT_FALSE(sensor->isOnSlowCadence());
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       BusAccessWithPresenceUnknownIsReadAtEveryVisit)
{
    auto sensor = makeSensor();
    advertise(true);
    ASSERT_EQ(sensor->getPresence(), Presence::Unknown);

    // No presence reading and an empty cage: every round-robin visit reads
    // and is answered, well past the failed-read limit.
    EXPECT_CALL(*bridge, sensorIO)
        .Times(NsmOpticalModuleInventory::slowReadInterval)
        .WillRepeatedly(mockSensorIO(nonSuccessResponse(NSM_ERR_BUS_ACCESS)));
    for (size_t visit = 1; visit <= NsmOpticalModuleInventory::slowReadInterval;
         ++visit)
    {
        EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS) << "visit " << visit;
        EXPECT_EQ(sensor->failedReads, 0u);
        EXPECT_FALSE(sensor->isOnSlowCadence());
    }
    Mock::VerifyAndClearExpectations(bridge.get());
    // Not available: the identity interfaces carry the empty values.
    ASSERT_TRUE(sensor->hasIdentityInterfaces());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "");
    EXPECT_EQ(sensor->identityIntf->formFactor(),
              TransceiverFormFactor::Unknown);
    EXPECT_FALSE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());

    // A module plugged later is found by the next visit ...
    runRead(*sensor, normalRecords());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_TRUE(sensor->baseIntf->available());

    // ... and one pulled again is cleared by the visit after that.
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(nonSuccessResponse(NSM_ERR_BUS_ACCESS)));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "");
    EXPECT_FALSE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());
    EXPECT_EQ(sensor->failedReads, 0u);
    EXPECT_FALSE(sensor->isOnSlowCadence());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       BusAccessForAPortReportedPresentIsAFailedRead)
{
    auto sensor = makeSensor();
    advertise(true);
    sensor->onPresenceChanged(true);
    runRead(*sensor, normalRecords());
    ASSERT_TRUE(sensor->baseIntf->available());
    ASSERT_EQ(sensor->getPresence(), Presence::Present);

    // The device stops reading the module of the populated port.
    EXPECT_CALL(*bridge, sensorIO)
        .Times(NsmOpticalModuleInventory::failedReadLimit)
        .WillRepeatedly(mockSensorIO(nonSuccessResponse(NSM_ERR_BUS_ACCESS)));
    for (size_t read = 1; read < NsmOpticalModuleInventory::failedReadLimit;
         ++read)
    {
        EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
        EXPECT_TRUE(sensor->baseIntf->available()) << "read " << read;
        EXPECT_FALSE(sensor->isOnSlowCadence());
    }
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    // The identity stays, marked as not refreshed.
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());
    EXPECT_TRUE(sensor->isOnSlowCadence());

    // The slow cadence asks again, with the same result ...
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(nonSuccessResponse(NSM_ERR_BUS_ACCESS)));
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());

    // ... until the module is pulled: Not Present clears, and the next
    // read of the slow cadence gets the answer of an empty cage.
    sensor->onPresenceChanged(false);
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(nonSuccessResponse(NSM_ERR_BUS_ACCESS)));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_EQ(sensor->failedReads, 0u);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "");
    EXPECT_FALSE(sensor->baseIntf->present());
    EXPECT_FALSE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       DeviceOnlineReadsAnUnansweredPortAtOnce)
{
    auto sensor = makeSensor();
    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .Times(NsmOpticalModuleInventory::failedReadLimit)
        .WillRepeatedly(failingIO());
    for (size_t read = 0; read < NsmOpticalModuleInventory::failedReadLimit;
         ++read)
    {
        EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    }
    Mock::VerifyAndClearExpectations(bridge.get());
    ASSERT_TRUE(sensor->isOnSlowCadence());

    sensor->onDeviceOnline();
    EXPECT_FALSE(sensor->isOnSlowCadence());
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       CommandRefusedByTheDeviceIsTriedAgainOnTheSlowCadence)
{
    auto sensor = makeSensor();
    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(
            mockSensorIO(nonSuccessResponse(NSM_ERR_UNSUPPORTED_COMMAND_CODE)));
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_TRUE(sensor->isUnsupported());
    EXPECT_EQ(sensor->getRefusal(), Refusal::Command);
    ASSERT_TRUE(sensor->hasIdentityInterfaces());
    EXPECT_FALSE(sensor->baseIntf->available());

    // One answer does not stop the reads for good: the last visit of the
    // interval asks again, and the same answer keeps the port held back.
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(
            mockSensorIO(nonSuccessResponse(NSM_ERR_UNSUPPORTED_COMMAND_CODE)));
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_TRUE(sensor->isUnsupported());

    // The device answers the command now.
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_FALSE(sensor->isUnsupported());
    EXPECT_EQ(sensor->getRefusal(), Refusal::None);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       PortRejectedByTheDeviceIsAskedAgainOnTheSlowCadence)
{
    auto sensor = makeSensor();
    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(nonSuccessResponse(NSM_ERR_INVALID_DATA)));
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_EQ(sensor->getRefusal(), Refusal::Port);
    EXPECT_FALSE(sensor->baseIntf->available());

    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(nonSuccessResponse(NSM_ERR_INVALID_DATA)));
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    Mock::VerifyAndClearExpectations(bridge.get());
    EXPECT_EQ(sensor->getRefusal(), Refusal::Port);

    // The device accepts the port now.
    runIdleVisits(*sensor);
    EXPECT_CALL(*bridge, sensorIO)
        .WillOnce(mockSensorIO(encodeResponse(normalRecords())));
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);
    EXPECT_EQ(sensor->getRefusal(), Refusal::None);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->available());
}

// A device configured with one port answers the request for the second port
// of the board configuration with completion code 2 (NSM_ERR_INVALID_DATA)
// and reason code 0, at every read. That is a steady fact of the device, not
// a fault: one info line for the port, nothing at warning or error level.
TEST_F(NsmOpticalModuleInventoryUpdateTest,
       PortTheDeviceDoesNotHaveIsLoggedOnceAtInfoLevel)
{
    const auto noSuchPort = nonSuccessResponse(NSM_ERR_INVALID_DATA, 0);
    NsmOpticalModuleInventory sensor(utils::DBusHandler::getBus(), "Port_2",
                                     "NSM_NVLinkWithNetworkPort", portPath, 2);
    advertise(true);

    JournalCapture journal;
    // The first read and the next two the slow cadence lets through.
    for (size_t read = 1; read <= 3; ++read)
    {
        if (read > 1)
        {
            runIdleVisits(sensor);
        }
        EXPECT_CALL(*bridge, sensorIO).WillOnce(mockSensorIO(noSuchPort));
        EXPECT_EQ(run(sensor), NSM_SW_ERROR_COMMAND_FAIL) << "read " << read;
        Mock::VerifyAndClearExpectations(bridge.get());
    }

    // The published state of a refused port, with no failed read counted.
    EXPECT_EQ(sensor.getRefusal(), Refusal::Port);
    EXPECT_TRUE(sensor.isOnSlowCadence());
    EXPECT_EQ(sensor.failedReads, 0u);
    ASSERT_TRUE(sensor.hasIdentityInterfaces());
    EXPECT_EQ(sensor.identityIntf->serialNumber(), "");
    EXPECT_FALSE(sensor.baseIntf->present());
    EXPECT_FALSE(sensor.baseIntf->available());

    size_t refusedLines = 0;
    for (const auto& line : journal.lines)
    {
        // Nothing at warning or error level, whatever the line says.
        EXPECT_GT(line.priority, LOG_WARNING) << line.message;
        if (line.message.find(
                "device rejects port 2 with NSM_ERR_INVALID_DATA (cc 2, reason code 0)") !=
            std::string::npos)
        {
            ++refusedLines;
            EXPECT_EQ(line.priority, LOG_INFO) << line.message;
            EXPECT_NE(line.message.find(sensor.getObjPath()), std::string::npos)
                << line.message;
        }
    }
    EXPECT_EQ(refusedLines, 1u);
}

TEST_F(NsmOpticalModuleInventoryUpdateTest,
       RefusedPortIsAskedAtOnceOnAForcedRefreshAndDeviceOnline)
{
    auto sensor = makeSensor();
    advertise(true);
    EXPECT_CALL(*bridge, sensorIO)
        .Times(3)
        .WillRepeatedly(mockSensorIO(nonSuccessResponse(NSM_ERR_INVALID_DATA)));
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);

    // A Present indication asks once more; the answer stops the ladder.
    sensor->onPresenceChanged(true);
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_FALSE(sensor->retryLadderArmed);
    EXPECT_EQ(run(*sensor), NSM_SW_SUCCESS);

    sensor->onDeviceOnline();
    EXPECT_EQ(run(*sensor), NSM_SW_ERROR_COMMAND_FAIL);
    EXPECT_EQ(sensor->getRefusal(), Refusal::Port);
}

// ===========================================================================
// Port feature: OpticalModuleInventorySupported and the device lists
// ===========================================================================

struct NsmOpticalModuleInventoryFeatureTest :
    public NsmOpticalModuleInventoryUpdateTest
{
    static std::string adapterPath(const std::string& chassis)
    {
        return "/xyz/openbmc_project/inventory/system/chassis/" + chassis +
               "/NetworkAdapters/NIC_0";
    }

    size_t inventorySensors() const
    {
        return static_cast<size_t>(std::ranges::count_if(
            bridge->roundRobinSensors, [](const auto& sensor) {
            return std::dynamic_pointer_cast<NsmOpticalModuleInventory>(
                       sensor) != nullptr;
        }));
    }

    /** @brief Run the Port feature for two ports of chassis; the param is
     *  passed only when a value is given. */
    void createPorts(const std::string& chassis,
                     std::optional<bool> moduleInventory)
    {
        features::DeviceContext dev;
        dev.name = chassis;
        dev.kind = "cx9_io";
        dev.deviceType = NSM_DEV_ID_PCIE_BRIDGE;
        dev.device = bridge;
        dbus::PropertyMap params{{"Name", std::string("Port")},
                                 {"ParentObjPath", adapterPath(chassis)},
                                 {"Priority", false},
                                 {"Count", uint64_t{2}}};
        if (moduleInventory)
        {
            params.emplace("OpticalModuleInventorySupported", *moduleInventory);
        }
        auto task = features::createNVLinkFeature(mockManager, dev, params);
        // The feature yields between ports.
        auto loop = sdeventplus::Event::get_default();
        for (int i = 0; i < 1000 && !task.done(); ++i)
        {
            sd_event_run(loop.get(), 0);
        }
        ASSERT_TRUE(task.done());
        EXPECT_EQ(task.data(), NSM_SUCCESS);
    }
};

TEST_F(NsmOpticalModuleInventoryFeatureTest, PortFeatureCreatesASensorPerPort)
{
    createPorts("CX_Inventory_On", true);
    EXPECT_EQ(inventorySensors(), 2u);

    const auto& watcher = NsmModulePresenceWatcher::getInstance();
    const auto ports = adapterPath("CX_Inventory_On") + "/Ports/";
    EXPECT_TRUE(watcher.sensorsByPort.contains(ports + "Port_0"));
    EXPECT_TRUE(watcher.sensorsByPort.contains(ports + "Port_1"));
}

TEST_F(NsmOpticalModuleInventoryFeatureTest,
       PortFeatureCreatesNoSensorUnlessEnabled)
{
    createPorts("CX_Inventory_Unset", std::nullopt);
    EXPECT_EQ(inventorySensors(), 0u);

    createPorts("CX_Inventory_Off", false);
    EXPECT_EQ(inventorySensors(), 0u);
}

TEST(NsmOpticalModuleInventoryListsTest, OnlyTheCxIoListEnablesTheInventory)
{
    const auto portParam =
        [](const features::FeatureList& list) -> std::optional<bool> {
        const auto port = std::ranges::find(list, "Port",
                                            &features::Feature::id);
        if (port == list.end())
        {
            return std::nullopt;
        }
        const auto param = port->params.find("OpticalModuleInventorySupported");
        if (param == port->params.end())
        {
            return std::nullopt;
        }
        return std::get<bool>(param->second.value);
    };

    // Every device feature list.
    const std::pair<const char*, features::FeatureList (*)()> lists[] = {
        {"gpu", features::gpuFeatures},
        {"cpu", features::cpuFeatures},
        {"nvswitch", features::nvswitchFeatures},
        {"baseboard", features::baseboardFeatures},
        {"erot", features::erotFeatures},
        {"bmc_irot", features::irotFeatures},
        {"cx", features::cxFeatures},
        {"bluefield_nic", features::bluefieldFeatures},
        {"cx9_nic", features::cxNicFeatures},
        {"cx9_io", features::cxIoFeatures},
        {"bluefield_sma", features::bluefieldSmaFeatures},
        {"cx_sma", features::cxSmaFeatures},
        {"gpu_sxm", features::gpuSxmFeatures},
        {"gpu_sma", features::gpuSmaFeatures},
        {"hmc_hpm_sma", features::hmcHpmSmaFeatures},
        {"bmc_hpm_sma", features::bmcHpmSmaFeatures},
        {"hmc_erot", features::hmcErotFeatures},
        {"bmc_erot", features::bmcErotFeatures},
    };
    for (const auto& [name, build] : lists)
    {
        const auto expected = std::string_view(name) == "cx9_io"
                                  ? std::optional<bool>(true)
                                  : std::nullopt;
        EXPECT_EQ(portParam(build()), expected) << name;
    }
}
