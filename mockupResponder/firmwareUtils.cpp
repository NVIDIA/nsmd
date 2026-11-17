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

#include "firmware-utils.h"

#include "utils.hpp"

#include <endian.h>

#include <mockupResponder.hpp>
#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <utility>

namespace MockupResponder
{

class FirmwareStateMachine
{
  public:
    // global states to maintain the values for testing
    static const uint64_t fixedNonce = 123456789;
    uint8_t configState = 0;
    struct nsm_firmware_security_version_number_resp sec_respEc{3, 4, 0, 0};
    struct nsm_firmware_security_version_number_resp sec_respAp{3, 4, 1, 0};

    uint16_t apActiveComponentKeyIndex = 6;
    uint16_t apPendingComponentKeyIndex = 6;
    std::vector<uint8_t> apActiveComponentKeyPerm{0xFE, 0xFF, 0xFF, 0xFF,
                                                  0xFF, 0xFF, 0xFF, 0xFF};
    std::vector<uint8_t> apPendingComponentKeyPerm{0xFE, 0xFF, 0xFF, 0xFF,
                                                   0xFF, 0xFF, 0xFF, 0xFF};
    std::vector<uint8_t> apEfuseKeyPerm{0x00, 0x00, 0x00, 0x00,
                                        0x00, 0x00, 0x00, 0x00};
    std::vector<uint8_t> apPendingEfuseKeyPerm{0x00, 0x00, 0x00, 0x00,
                                               0x00, 0x00, 0x00, 0x00};

    uint16_t ecActiveComponentKeyIndex = 2;
    uint16_t ecPendingComponentKeyIndex = 2;
    std::vector<uint8_t> ecActiveComponentKeyPerm{0x00};
    std::vector<uint8_t> ecPendingComponentKeyPerm{0x00};
    std::vector<uint8_t> ecEfuseKeyPerm{0x00};
    std::vector<uint8_t> ecPendingEfuseKeyPerm{0x00};

    // AP SKU ID state
    uint32_t apSkuId = 0x12345678;

    // RoT policy states
    uint8_t backgroundCopyPolicy = 1;
    uint8_t inbandUpdatePolicy = 1;

    // Global Failover Policy state
    uint8_t globalFailoverPolicy =
        NSM_ROT_GLOBAL_FAILOVER_POLICY_AUTOMATIC_FAILOVER;
};

static std::unique_ptr<FirmwareStateMachine> fwStateMachine = nullptr;

std::optional<std::vector<uint8_t>>
    MockupResponder::getRotInformation(const nsm_msg* requestMsg,
                                       size_t requestLen)
{
    if (fwStateMachine == nullptr)
    {
        fwStateMachine = std::make_unique<FirmwareStateMachine>();
    }

    struct nsm_firmware_erot_state_info_req fq_req;
    auto rc = decode_nsm_query_get_erot_state_parameters_req(
        requestMsg, requestLen, &fq_req);

    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error(
            "decode_nsm_query_get_erot_state_parameters_req failed: rc={RC}",
            "RC", rc);
        return std::nullopt;
    }

    /* Exact message size will be counted in the encode function,
        just, make sure this buffer is big enough to cover
        the above number of slots */
    uint16_t msg_size = sizeof(struct nsm_msg_hdr) +
                        sizeof(nsm_firmware_erot_state_info_hdr_resp) +
                        sizeof(nsm_firmware_slot_info) * 2;
    std::vector<uint8_t> response(msg_size, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    // Example response with firmware state
    struct nsm_firmware_erot_state_info_resp fq_resp = {};

    if ((fq_req.component_classification == 0x000A) &&
        (fq_req.component_identifier == 0xff00))
    {
        const char* firmware_version1 = "01.03.0210.0003";
        const char* firmware_version2 = "01.03.0210.0004";

        /* Emulate a real answer form EROT device */
        fq_resp.fq_resp_hdr.active_slot = 0x0;
        fq_resp.fq_resp_hdr.firmware_slot_count = 2;
        fq_resp.fq_resp_hdr.background_copy_policy =
            fwStateMachine->backgroundCopyPolicy;
        fq_resp.fq_resp_hdr.active_keyset = 1;
        fq_resp.fq_resp_hdr.inband_update_policy =
            fwStateMachine->inbandUpdatePolicy;
        fq_resp.fq_resp_hdr.minimum_security_version = 1;
        fq_resp.fq_resp_hdr.boot_status_code = 1;
        fq_resp.fq_resp_hdr.ap_sku_id = 0;
        fq_resp.fq_resp_hdr.inband_update_policy_current = 0;
        fq_resp.fq_resp_hdr.background_copy_policy_current = 0;
        fq_resp.fq_resp_hdr.global_failover_policy =
            fwStateMachine->globalFailoverPolicy;

        fq_resp.slot_info = (struct nsm_firmware_slot_info*)malloc(
            fq_resp.fq_resp_hdr.firmware_slot_count *
            sizeof(struct nsm_firmware_slot_info));
        memset((char*)(fq_resp.slot_info), 0,
               fq_resp.fq_resp_hdr.firmware_slot_count *
                   sizeof(struct nsm_firmware_slot_info));

        fq_resp.slot_info[0].slot_id = 0;
        strcpy((char*)(&(fq_resp.slot_info[0].firmware_version_string[0])),
               firmware_version1);
        fq_resp.slot_info[0].build_type = 0;
        fq_resp.slot_info[0].version_comparison_stamp = 1;
        fq_resp.slot_info[0].signing_type = 1;
        fq_resp.slot_info[0].write_protect_state = 0;
        fq_resp.slot_info[0].firmware_state = 1;
        fq_resp.slot_info[0].security_version_number = 1;
        fq_resp.slot_info[0].signing_key_index = 1;
        fq_resp.slot_info[1].slot_id = 1;
        strcpy((char*)(&(fq_resp.slot_info[1].firmware_version_string[0])),
               firmware_version2);
        fq_resp.slot_info[1].build_type = 1;
        fq_resp.slot_info[1].version_comparison_stamp = 1;
        fq_resp.slot_info[1].signing_type = 1;
        fq_resp.slot_info[1].write_protect_state = 1;
        fq_resp.slot_info[1].firmware_state = 1;
        fq_resp.slot_info[1].security_version_number = 1;
        fq_resp.slot_info[1].signing_key_index = 1;
        applyFirmwareSlots(fq_resp);
        rc = encode_nsm_query_get_erot_state_parameters_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code, &fq_resp,
            responseMsg);
    }
    else if ((fq_req.component_classification == 0x000A) &&
             (fq_req.component_identifier == 0x0010))
    {
        const char* firmware_version1 = "24.07-1-rc26";
        const char* firmware_version2 = "24.07-1-rc27";

        /* Emulate a real answer form EROT device */
        fq_resp.fq_resp_hdr.active_slot = 0x1;
        fq_resp.fq_resp_hdr.firmware_slot_count = 2;
        fq_resp.fq_resp_hdr.background_copy_policy =
            fwStateMachine->backgroundCopyPolicy;
        fq_resp.fq_resp_hdr.active_keyset = 1;
        fq_resp.fq_resp_hdr.inband_update_policy =
            fwStateMachine->inbandUpdatePolicy;
        fq_resp.fq_resp_hdr.minimum_security_version = 1;
        fq_resp.fq_resp_hdr.boot_status_code = 1;
        fq_resp.fq_resp_hdr.ap_sku_id = 0x12345678;
        fq_resp.fq_resp_hdr.inband_update_policy_current = 0;
        fq_resp.fq_resp_hdr.background_copy_policy_current = 0;
        fq_resp.fq_resp_hdr.global_failover_policy =
            fwStateMachine->globalFailoverPolicy;

        fq_resp.slot_info = (struct nsm_firmware_slot_info*)malloc(
            fq_resp.fq_resp_hdr.firmware_slot_count *
            sizeof(struct nsm_firmware_slot_info));
        memset((char*)(fq_resp.slot_info), 0,
               fq_resp.fq_resp_hdr.firmware_slot_count *
                   sizeof(struct nsm_firmware_slot_info));

        fq_resp.slot_info[0].slot_id = 0;
        strcpy((char*)(&(fq_resp.slot_info[0].firmware_version_string[0])),
               firmware_version1);
        fq_resp.slot_info[0].build_type = 0;
        fq_resp.slot_info[0].version_comparison_stamp = 1;
        fq_resp.slot_info[0].signing_type = 1;
        fq_resp.slot_info[0].write_protect_state = 0;
        fq_resp.slot_info[0].firmware_state = 1;
        fq_resp.slot_info[0].security_version_number = 1;
        fq_resp.slot_info[0].signing_key_index = 1;
        fq_resp.slot_info[1].slot_id = 1;
        strcpy((char*)(&(fq_resp.slot_info[1].firmware_version_string[0])),
               firmware_version2);
        fq_resp.slot_info[1].build_type = 1;
        fq_resp.slot_info[1].version_comparison_stamp = 1;
        fq_resp.slot_info[1].signing_type = 1;
        fq_resp.slot_info[1].write_protect_state = 1;
        fq_resp.slot_info[1].firmware_state = 1;
        fq_resp.slot_info[1].security_version_number = 1;
        fq_resp.slot_info[1].signing_key_index = 1;

        applyFirmwareSlots(fq_resp);
        rc = encode_nsm_query_get_erot_state_parameters_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code, &fq_resp,
            responseMsg);
    }
    else if ((fq_req.component_classification == 0x000A) &&
             (fq_req.component_identifier == 0x0050))
    {
        const char* firmware_version1 = "322e3044";
        const char* firmware_version2 = "322e3045";

        /* Emulate a real answer form EROT device */
        fq_resp.fq_resp_hdr.active_slot = 0x0;
        fq_resp.fq_resp_hdr.firmware_slot_count = 2;
        fq_resp.fq_resp_hdr.background_copy_policy =
            fwStateMachine->backgroundCopyPolicy;
        fq_resp.fq_resp_hdr.active_keyset = 1;
        fq_resp.fq_resp_hdr.inband_update_policy =
            fwStateMachine->inbandUpdatePolicy;
        fq_resp.fq_resp_hdr.minimum_security_version = 1;
        fq_resp.fq_resp_hdr.ap_sku_id = 0;
        fq_resp.fq_resp_hdr.boot_status_code = 1;
        fq_resp.fq_resp_hdr.inband_update_policy_current = 0;
        fq_resp.fq_resp_hdr.background_copy_policy_current = 0;
        fq_resp.fq_resp_hdr.global_failover_policy =
            fwStateMachine->globalFailoverPolicy;

        fq_resp.slot_info = (struct nsm_firmware_slot_info*)malloc(
            fq_resp.fq_resp_hdr.firmware_slot_count *
            sizeof(struct nsm_firmware_slot_info));
        memset((char*)(fq_resp.slot_info), 0,
               fq_resp.fq_resp_hdr.firmware_slot_count *
                   sizeof(struct nsm_firmware_slot_info));

        fq_resp.slot_info[0].slot_id = 0;
        strcpy((char*)(&(fq_resp.slot_info[0].firmware_version_string[0])),
               firmware_version1);
        fq_resp.slot_info[0].build_type = 0;
        fq_resp.slot_info[0].version_comparison_stamp = 1;
        fq_resp.slot_info[0].signing_type = 1;
        fq_resp.slot_info[0].write_protect_state = 0;
        fq_resp.slot_info[0].firmware_state = 1;
        fq_resp.slot_info[0].security_version_number = 1;
        fq_resp.slot_info[0].signing_key_index = 1;
        fq_resp.slot_info[1].slot_id = 1;
        strcpy((char*)(&(fq_resp.slot_info[1].firmware_version_string[0])),
               firmware_version2);
        fq_resp.slot_info[1].build_type = 1;
        fq_resp.slot_info[1].version_comparison_stamp = 1;
        fq_resp.slot_info[1].signing_type = 1;
        fq_resp.slot_info[1].write_protect_state = 1;
        fq_resp.slot_info[1].firmware_state = 1;
        fq_resp.slot_info[1].security_version_number = 1;
        fq_resp.slot_info[1].signing_key_index = 1;

        applyFirmwareSlots(fq_resp);
        rc = encode_nsm_query_get_erot_state_parameters_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code, &fq_resp,
            responseMsg);
    }
    else
    {
        const char* firmware_version1 = "Version ABCDE";
        const char* firmware_version2 = "Version 12345";

        /* Emulate an answer with all possible fields,
            but random content */
        fq_resp.fq_resp_hdr.background_copy_policy =
            fwStateMachine->backgroundCopyPolicy;
        fq_resp.fq_resp_hdr.active_slot = 0x1;
        fq_resp.fq_resp_hdr.active_keyset = 0x32;
        fq_resp.fq_resp_hdr.minimum_security_version = 0x3334;
        fq_resp.fq_resp_hdr.inband_update_policy =
            fwStateMachine->inbandUpdatePolicy;
        fq_resp.fq_resp_hdr.firmware_slot_count = 2;
        fq_resp.fq_resp_hdr.boot_status_code = 0x0102030405060708;
        fq_resp.fq_resp_hdr.ap_sku_id = 0xABCDEF00;
        fq_resp.fq_resp_hdr.inband_update_policy_current = 0x36;
        fq_resp.fq_resp_hdr.background_copy_policy_current = 0x37;
        fq_resp.fq_resp_hdr.global_failover_policy =
            fwStateMachine->globalFailoverPolicy;

        fq_resp.slot_info = (struct nsm_firmware_slot_info*)malloc(
            fq_resp.fq_resp_hdr.firmware_slot_count *
            sizeof(struct nsm_firmware_slot_info));
        memset((char*)(fq_resp.slot_info), 0,
               fq_resp.fq_resp_hdr.firmware_slot_count *
                   sizeof(struct nsm_firmware_slot_info));

        fq_resp.slot_info[0].slot_id = 0x40;
        strcpy((char*)(&(fq_resp.slot_info[0].firmware_version_string[0])),
               firmware_version1);
        fq_resp.slot_info[0].version_comparison_stamp = 0x09ABCDEF;
        fq_resp.slot_info[0].build_type = 0x1;
        fq_resp.slot_info[0].signing_type = 0x42;
        fq_resp.slot_info[0].write_protect_state = 0x43;
        fq_resp.slot_info[0].firmware_state = 0x44;
        fq_resp.slot_info[0].security_version_number = 0x4546;
        fq_resp.slot_info[0].signing_key_index = 0x4748;

        fq_resp.slot_info[1].slot_id = 0x50;
        strcpy((char*)(&(fq_resp.slot_info[1].firmware_version_string[0])),
               firmware_version2);
        fq_resp.slot_info[1].version_comparison_stamp = 0x23456789;
        fq_resp.slot_info[1].build_type = 0x1;
        fq_resp.slot_info[1].signing_type = 0x52;
        fq_resp.slot_info[1].write_protect_state = 0x53;
        fq_resp.slot_info[1].firmware_state = 0x54;
        fq_resp.slot_info[1].security_version_number = 0x5556;
        fq_resp.slot_info[1].signing_key_index = 0x5758;
        applyFirmwareSlots(fq_resp);
        rc = encode_nsm_query_get_erot_state_parameters_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code, &fq_resp,
            responseMsg);
    }

    free(fq_resp.slot_info);

    assert(rc == NSM_SW_SUCCESS);
    if (rc)
    {
        lg2::error("encode_nsm_query_token_parameters_resp failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }

    return response;
}

namespace
{

/** @brief Fill one subcomponent group of the simulated ISSU inventory with a
 *  deterministic digest (byte i = seed + i). */
static void fillIssuSubcomponentGroup(struct nsm_issu_subcomponent_group& group,
                                      uint16_t identifier, uint8_t index,
                                      uint8_t capability, uint8_t version,
                                      uint16_t digestSize, bool exactLength,
                                      uint8_t seed)
{
    group = {};
    group.identifier = identifier;
    group.identifier_index = index;
    group.issu_capability = capability;
    group.issu_compatibility_version = version;
    group.digest_size = digestSize;
    group.digest_exact_length = exactLength;
    for (uint16_t i = 0; i < digestSize; i++)
    {
        group.digest[i] = static_cast<uint8_t>(seed + i);
    }
}

} // namespace

void MockupResponder::setFirmwareSlot(uint8_t position, uint8_t slotId,
                                      uint8_t firmwareState)
{
    firmwareSlots[position] = {slotId, firmwareState};
    lg2::info(
        "MockupResponder: firmware slot at position {POSITION} reports slot ID {SLOT}, state {STATE}",
        "POSITION", position, "SLOT", slotId, "STATE", firmwareState);
}

void MockupResponder::clearFirmwareSlots()
{
    firmwareSlots.clear();
    lg2::info("MockupResponder: built-in firmware slots");
}

void MockupResponder::applyFirmwareSlots(
    struct nsm_firmware_erot_state_info_resp& resp) const
{
    for (const auto& [position, slot] : firmwareSlots)
    {
        if (resp.slot_info != nullptr &&
            position < resp.fq_resp_hdr.firmware_slot_count)
        {
            resp.slot_info[position].slot_id = slot.first;
            resp.slot_info[position].firmware_state = slot.second;
        }
    }
}

void MockupResponder::resetIssuSubcomponentInventory()
{
    // Three subcomponents on two pages, so that the paginated path of nsmd
    // is exercised: a 48-byte digest encoded B = 0 / Length = 6 (16 bytes
    // of zero padding), one encoded B = 1 / Length = 48, and on page 2 the
    // identifier of the first group again with another index.
    issuSubcomponents.assign(3, {});
    fillIssuSubcomponentGroup(issuSubcomponents[0], 0xC001, 0, NSM_ISSU_CAPABLE,
                              1, 48, false, 0x10);
    fillIssuSubcomponentGroup(issuSubcomponents[1], 0xC002, 0,
                              NSM_ISSU_NOT_CAPABLE, 1, 48, true, 0x40);
    fillIssuSubcomponentGroup(issuSubcomponents[2], 0xC001, 1, NSM_ISSU_CAPABLE,
                              2, 32, false, 0x80);
    issuSubcomponentPageStarts = {0, 2};
}

void MockupResponder::buildIssuSubcomponentPage(
    size_t pageIndex, const std::vector<size_t>& pageStarts,
    struct nsm_issu_subcomponent_info_page& page) const
{
    page = {};
    const size_t first = pageStarts[pageIndex];
    const bool lastPage = pageIndex + 1 == pageStarts.size();
    const size_t end = lastPage ? issuSubcomponents.size()
                                : pageStarts[pageIndex + 1];
    if (pageIndex == 0)
    {
        page.has_count = true;
        page.subcomponent_count =
            static_cast<uint8_t>(issuSubcomponents.size());
    }
    page.group_count = static_cast<uint8_t>(end - first);
    std::copy(issuSubcomponents.begin() + first,
              issuSubcomponents.begin() + end, page.groups);
    // Page n is requested with token n; 0 marks the final page
    page.sequence_token = lastPage ? 0 : static_cast<uint32_t>(pageIndex + 1);
}

bool MockupResponder::setIssuSubcomponentInventory(
    const std::vector<IssuSubcomponentEntry>& entries, uint8_t groupsPerPage)
{
    if (entries.size() > UINT8_MAX)
    {
        lg2::error("MockupResponder: {N} ISSU subcomponents, at most 255", "N",
                   entries.size());
        return false;
    }
    std::vector<struct nsm_issu_subcomponent_group> groups(entries.size());
    for (size_t i = 0; i < entries.size(); i++)
    {
        const auto& [identifier, index, capability, version, digestSize,
                     exactLength] = entries[i];
        if (digestSize > NSM_ISSU_SUBCOMPONENT_DIGEST_MAX_SIZE)
        {
            lg2::error(
                "MockupResponder: ISSU subcomponent {N} has a {SIZE} byte digest, at most 64",
                "N", i, "SIZE", digestSize);
            return false;
        }
        fillIssuSubcomponentGroup(groups[i], identifier, index, capability,
                                  version, digestSize, exactLength,
                                  static_cast<uint8_t>(0x10 + 3 * i));
    }

    // Lay the groups out on pages: each page takes groupsPerPage groups, or
    // as many as its 1 KB of aggregate data holds
    const auto previous = std::exchange(issuSubcomponents, std::move(groups));
    const size_t limit =
        groupsPerPage == 0
            ? size_t{NSM_ISSU_SUBCOMPONENT_MAX_GROUPS_PER_PAGE}
            : std::min<size_t>(groupsPerPage,
                               NSM_ISSU_SUBCOMPONENT_MAX_GROUPS_PER_PAGE);
    std::vector<uint8_t> buffer(
        sizeof(nsm_msg_hdr) + NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE, 0);
    std::vector<size_t> pageStarts{0};
    size_t next = 0;
    while (next < issuSubcomponents.size())
    {
        size_t count = std::min(limit, issuSubcomponents.size() - next);
        for (; count > 0; count--)
        {
            // Trial encoding of the page with one more page behind it
            std::vector<size_t> trial(pageStarts);
            trial.push_back(next + count);
            struct nsm_issu_subcomponent_info_page page;
            buildIssuSubcomponentPage(pageStarts.size() - 1, trial, page);
            size_t msgLen = buffer.size();
            if (encode_nsm_query_issu_subcomponent_info_resp(
                    0, NSM_SUCCESS, ERR_NULL, &page,
                    reinterpret_cast<nsm_msg*>(buffer.data()),
                    &msgLen) == NSM_SW_SUCCESS)
            {
                break;
            }
        }
        if (count == 0)
        {
            lg2::error(
                "MockupResponder: ISSU subcomponent {N} does not fit a page",
                "N", next);
            issuSubcomponents = previous;
            return false;
        }
        next += count;
        if (next < issuSubcomponents.size())
        {
            pageStarts.push_back(next);
        }
    }
    issuSubcomponentPageStarts = std::move(pageStarts);
    lg2::info(
        "MockupResponder: ISSU subcomponent inventory of {N} groups on {PAGES} pages",
        "N", issuSubcomponents.size(), "PAGES",
        issuSubcomponentPageStarts.size());
    return true;
}

bool MockupResponder::setIssuSubcomponentFault(uint8_t fault)
{
    if (fault > static_cast<uint8_t>(IssuSubcomponentFault::Unsupported))
    {
        return false;
    }
    issuSubcomponentFault = static_cast<IssuSubcomponentFault>(fault);
    lg2::info("MockupResponder: ISSU subcomponent fault {FAULT}", "FAULT",
              fault);
    return true;
}

/** @brief Query ISSU Subcomponent Information v1 (NSM Type 6, command 0xA).
 *
 *  Answers with the simulated inventory for any parent with classification
 *  0x000A: page n of it for sequence token n, the count record on page 1
 *  and the zero token on the last page. Any other classification or token
 *  is an unsupported argument. The inventory is the built-in one of
 *  resetIssuSubcomponentInventory() until setIssuSubcomponentInventory()
 *  replaces it; setIssuSubcomponentFault() spoils the answer.
 */
std::optional<std::vector<uint8_t>>
    MockupResponder::queryIssuSubcomponentInfo(const nsm_msg* requestMsg,
                                               size_t requestLen)
{
    if (issuSubcomponentFault == IssuSubcomponentFault::Unsupported)
    {
        return unsupportedCommandHandler(requestMsg, requestLen);
    }
    if (issuSubcomponentFault == IssuSubcomponentFault::NoResponse)
    {
        return std::nullopt;
    }

    struct nsm_firmware_issu_subcomponent_info_req fq_req = {};
    auto rc = decode_nsm_query_issu_subcomponent_info_req(requestMsg,
                                                          requestLen, &fq_req);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error(
            "decode_nsm_query_issu_subcomponent_info_req failed: rc={RC}", "RC",
            rc);
        return std::nullopt;
    }

    static constexpr uint16_t issuParentClassification = 0x000A;

    if (issuSubcomponentPageStarts.empty())
    {
        resetIssuSubcomponentInventory();
    }
    const size_t pages = issuSubcomponentPageStarts.size();
    const bool lastOfSeveral = pages > 1 && fq_req.sequence_token == pages - 1;

    uint8_t cc = NSM_SUCCESS;
    uint16_t reason_code = ERR_NULL;
    struct nsm_issu_subcomponent_info_page page = {};

    if (fq_req.component_classification != issuParentClassification)
    {
        // Invalid parent tuple: unsupported argument
        cc = NSM_ERR_INVALID_DATA;
    }
    else if (fq_req.sequence_token >= pages)
    {
        // Unknown sequence token: the requester must restart at token 0
        cc = NSM_ERR_INVALID_DATA;
    }
    else if (lastOfSeveral &&
             issuSubcomponentFault == IssuSubcomponentFault::MissingLastPage)
    {
        cc = NSM_ERR_INVALID_DATA;
    }
    else
    {
        buildIssuSubcomponentPage(fq_req.sequence_token,
                                  issuSubcomponentPageStarts, page);
        if (page.has_count &&
            issuSubcomponentFault == IssuSubcomponentFault::WrongCount)
        {
            page.subcomponent_count++;
        }
        if (lastOfSeveral &&
            issuSubcomponentFault == IssuSubcomponentFault::RepeatedToken)
        {
            page.sequence_token = fq_req.sequence_token;
        }
    }

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    size_t msgLen = response.size();
    rc = encode_nsm_query_issu_subcomponent_info_resp(
        requestMsg->hdr.instance_id, cc, reason_code, &page, responseMsg,
        &msgLen);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error(
            "encode_nsm_query_issu_subcomponent_info_resp failed: rc={RC}",
            "RC", rc);
        return std::nullopt;
    }
    response.resize(msgLen);
    return response;
}

std::optional<std::vector<uint8_t>>
    MockupResponder::irreversibleConfig(const nsm_msg* requestMsg,
                                        size_t requestLen)
{
    if (fwStateMachine == nullptr)
    {
        fwStateMachine = std::make_unique<FirmwareStateMachine>();
    }
    struct nsm_firmware_irreversible_config_req cfg_req;
    auto rc = decode_nsm_firmware_irreversible_config_req(requestMsg,
                                                          requestLen, &cfg_req);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error(
            "decode_nsm_firmware_irreversible_config_req failed: rc={RC}", "RC",
            rc);
        return std::nullopt;
    }

    // Sample Update Irreversible Config Response
    uint16_t msg_size = sizeof(struct nsm_msg_hdr) + 250;
    std::vector<uint8_t> response(msg_size, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;
    switch (cfg_req.request_type)
    {
        case QUERY_IRREVERSIBLE_CFG:
        {
            struct nsm_firmware_irreversible_config_request_0_resp cfg_0_resp{};
            cfg_0_resp.irreversible_config_state = fwStateMachine->configState;
            rc = encode_nsm_firmware_irreversible_config_request_0_resp(
                requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code,
                &cfg_0_resp, responseMsg);
            assert(rc == NSM_SW_SUCCESS);
            if (rc)
            {
                lg2::error(
                    "nsm_firmware_irreversible_config_request_resp failed: rc={RC}",
                    "RC", rc);
                return std::nullopt;
            }
            return response;
            break;
        }
        case DISABLE_IRREVERSIBLE_CFG:
        {
            fwStateMachine->configState = 0;
            rc = encode_nsm_firmware_irreversible_config_request_1_resp(
                requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code,
                responseMsg);
            break;
        }
        case ENABLE_IRREVERSIBLE_CFG:
        {
            fwStateMachine->configState = 1;
            struct nsm_firmware_irreversible_config_request_2_resp cfg_2_resp{};
            cfg_2_resp.nonce = fwStateMachine->fixedNonce;
            rc = encode_nsm_firmware_irreversible_config_request_2_resp(
                requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code,
                &cfg_2_resp, responseMsg);
            break;
        }
        default:
            lg2::error("Unknown request type {REQ_TYPE}", "REQ_TYPE",
                       cfg_req.request_type);
            break;
    }
    assert(rc == NSM_SW_SUCCESS);
    if (rc)
    {
        lg2::error(
            "nsm_firmware_irreversible_config_request_resp failed: rc={RC}",
            "RC", rc);
        return std::nullopt;
    }
    return response;
}

std::optional<std::vector<uint8_t>>
    MockupResponder::imageCopyControl(const nsm_msg* requestMsg,
                                      size_t requestLen)
{
    // Decode the request
    if (requestLen < sizeof(nsm_msg_hdr) + sizeof(nsm_common_req) +
                         sizeof(nsm_firmware_image_copy_control_req))
    {
        lg2::error(
            "imageCopyControl: Invalid request length={LEN}, expected at least {MIN}",
            "LEN", requestLen, "MIN",
            sizeof(nsm_msg_hdr) + sizeof(nsm_common_req) +
                sizeof(nsm_firmware_image_copy_control_req));
        return std::nullopt;
    }

    auto* reqCmd =
        reinterpret_cast<const nsm_firmware_image_copy_control_req_command*>(
            requestMsg->payload);
    uint8_t requestType = reqCmd->image_copy_control_req.request_type;
    uint8_t componentCount = reqCmd->image_copy_control_req.component_count;

    if (verbose)
    {
        lg2::info(
            "imageCopyControl: requestType={TYPE}, componentCount={COUNT}",
            "TYPE", requestType, "COUNT", componentCount);
    }

    // Prepare response
    uint8_t cc = NSM_SUCCESS;

    switch (requestType)
    {
        case NSM_IMAGE_COPY_QUERY_PROGRESS:
        {
            // Query Image Copy Progress - return progress value
            uint16_t msg_size =
                sizeof(nsm_msg_hdr) +
                sizeof(
                    nsm_firmware_image_copy_control_query_progress_resp_command);
            std::vector<uint8_t> response(msg_size, 0);
            auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());

            // Build response manually since there's no encode function
            struct nsm_header_info header = {};
            header.nsm_msg_type = NSM_RESPONSE;
            header.instance_id = requestMsg->hdr.instance_id;
            header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

            auto rc = pack_nsm_header(&header, &responseMsg->hdr);
            if (rc != NSM_SUCCESS)
            {
                lg2::error("pack_nsm_header failed: rc={RC}", "RC", rc);
                return std::nullopt;
            }

            auto* respPayload = reinterpret_cast<
                nsm_firmware_image_copy_control_query_progress_resp_command*>(
                responseMsg->payload);
            respPayload->hdr.command = NSM_FW_IMAGE_COPY_CONTROL;
            respPayload->hdr.completion_code = cc;
            respPayload->hdr.reserved = 0;
            respPayload->hdr.data_size = htole16(
                sizeof(nsm_firmware_image_copy_control_query_progress_resp));

            // Mock status and progress values - return complete with 100%
            respPayload->image_copy_control_query.image_copy_status =
                NSM_IMAGE_COPY_COMPLETE;
            respPayload->image_copy_control_query.image_copy_progress = 100;

            return response;
        }
        case NSM_IMAGE_COPY_INITIATE_IMAGE_COPY:
        {
            // Initiate Image Copy - just return success
            uint16_t msg_size =
                sizeof(nsm_msg_hdr) +
                sizeof(
                    nsm_firmware_image_copy_control_initiate_copy_resp_command);
            std::vector<uint8_t> response(msg_size, 0);
            auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());

            struct nsm_header_info header = {};
            header.nsm_msg_type = NSM_RESPONSE;
            header.instance_id = requestMsg->hdr.instance_id;
            header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

            auto rc = pack_nsm_header(&header, &responseMsg->hdr);
            if (rc != NSM_SUCCESS)
            {
                lg2::error("pack_nsm_header failed: rc={RC}", "RC", rc);
                return std::nullopt;
            }

            auto* respPayload = reinterpret_cast<
                nsm_firmware_image_copy_control_initiate_copy_resp_command*>(
                responseMsg->payload);
            respPayload->hdr.command = NSM_FW_IMAGE_COPY_CONTROL;
            respPayload->hdr.completion_code = cc;
            respPayload->hdr.reserved = 0;
            respPayload->hdr.data_size = 0;

            return response;
        }
        default:
        {
            lg2::error("imageCopyControl: Unsupported request type {TYPE}",
                       "TYPE", requestType);
            return std::nullopt;
        }
    }
}

std::optional<std::vector<uint8_t>>
    MockupResponder::codeAuthKeyPermQueryHandler(const nsm_msg* requestMsg,
                                                 size_t requestLen)
{
    if (fwStateMachine == nullptr)
    {
        fwStateMachine = std::make_unique<FirmwareStateMachine>();
    }
    uint16_t componentClassification;
    uint16_t componentIdentifier;
    uint8_t componentClassificationIndex;
    auto rc = decode_nsm_code_auth_key_perm_query_req(
        requestMsg, requestLen, &componentClassification, &componentIdentifier,
        &componentClassificationIndex);
    assert(rc == NSM_SW_SUCCESS);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error("decode_nsm_code_auth_key_perm_query_req failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }
    if (componentClassification != 0x000A)
    {
        lg2::error("Invalid component classification value");
        return std::nullopt;
    }
    if (componentClassificationIndex != 0)
    {
        lg2::error("Invalid component classification index value");
        return std::nullopt;
    }
    if (componentIdentifier != 0x0010 && componentIdentifier != 0xFF00)
    {
        lg2::error("Invalid component identifier value");
        return std::nullopt;
    }
    bool isAp = componentIdentifier == 0x0010;
    uint8_t bitmapLength =
        isAp ? fwStateMachine->apActiveComponentKeyPerm.size()
             : fwStateMachine->ecActiveComponentKeyPerm.size();
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_code_auth_key_perm_query_resp) +
            bitmapLength * 4u,
        0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reasonCode = ERR_NULL;
    if (isAp)
    {
        rc = encode_nsm_code_auth_key_perm_query_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reasonCode,
            fwStateMachine->apActiveComponentKeyIndex,
            fwStateMachine->apPendingComponentKeyIndex, bitmapLength,
            fwStateMachine->apActiveComponentKeyPerm.data(),
            fwStateMachine->apPendingComponentKeyPerm.data(),
            fwStateMachine->apEfuseKeyPerm.data(),
            fwStateMachine->apPendingEfuseKeyPerm.data(), responseMsg);
    }
    else
    {
        rc = encode_nsm_code_auth_key_perm_query_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reasonCode,
            fwStateMachine->ecActiveComponentKeyIndex,
            fwStateMachine->ecPendingComponentKeyIndex, bitmapLength,
            fwStateMachine->ecActiveComponentKeyPerm.data(),
            fwStateMachine->ecPendingComponentKeyPerm.data(),
            fwStateMachine->ecEfuseKeyPerm.data(),
            fwStateMachine->ecPendingEfuseKeyPerm.data(), responseMsg);
    }
    assert(rc == NSM_SW_SUCCESS);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error("encode_nsm_code_auth_key_perm_query_resp failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }
    return response;
}

std::optional<std::vector<uint8_t>>
    MockupResponder::codeAuthKeyPermUpdateHandler(const nsm_msg* requestMsg,
                                                  size_t requestLen)
{
    if (fwStateMachine == nullptr)
    {
        fwStateMachine = std::make_unique<FirmwareStateMachine>();
    }
    nsm_code_auth_key_perm_request_type requestType;
    uint16_t componentClassification;
    uint16_t componentIdentifier;
    uint8_t componentClassificationIndex;
    uint64_t nonce;
    uint8_t bitmapLength;

    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_code_auth_key_perm_update_resp), 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reasonCode = ERR_NULL;
    uint32_t updateMethod = 0;

    auto encodeResp = [&](uint8_t cc) -> std::optional<std::vector<uint8_t>> {
        int rc = encode_nsm_code_auth_key_perm_update_resp(
            requestMsg->hdr.instance_id, cc, reasonCode, updateMethod,
            responseMsg);
        assert(rc == NSM_SW_SUCCESS);
        if (rc != NSM_SW_SUCCESS)
        {
            lg2::error(
                "encode_nsm_code_auth_key_perm_update_resp failed: rc={RC}",
                "RC", rc);
            return std::nullopt;
        }
        return response;
    };

    auto rc = decode_nsm_code_auth_key_perm_update_req(
        requestMsg, requestLen, &requestType, &componentClassification,
        &componentIdentifier, &componentClassificationIndex, &nonce,
        &bitmapLength, nullptr);
    assert(rc == NSM_SW_SUCCESS);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error("decode_nsm_code_auth_key_perm_update_req failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }
    if (requestType !=
            NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_MOST_RESTRICTIVE_VALUE &&
        requestType != NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_SPECIFIED_VALUE)
    {
        lg2::error("Invalid request type");
        return encodeResp(NSM_ERR_INVALID_DATA);
    }
    if (requestType ==
            NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_MOST_RESTRICTIVE_VALUE &&
        bitmapLength != 0)
    {
        lg2::error("Invalid request type and bitmap length");
        return encodeResp(NSM_ERR_INVALID_DATA);
    }
    if (componentClassification != 0x000A)
    {
        lg2::error("Invalid component classification value");
        return encodeResp(NSM_ERR_INVALID_DATA);
    }
    if (componentClassificationIndex != 0)
    {
        lg2::error("Invalid component classification index value");
        return encodeResp(NSM_ERR_INVALID_DATA);
    }
    if (componentIdentifier != 0x0010 && componentIdentifier != 0xFF00)
    {
        lg2::error("Invalid component identifier value");
        return encodeResp(NSM_ERR_INVALID_DATA);
    }
    if (fwStateMachine->configState == 0)
    {
        return encodeResp(0x87); // irreversible config disabled
    }
    else if (nonce != fwStateMachine->fixedNonce)
    {
        return encodeResp(0x88); // nonce mismatch
    }
    bool isAp = componentIdentifier == 0x0010;
    std::vector<uint8_t> bitmap(bitmapLength);
    rc = decode_nsm_code_auth_key_perm_update_req(
        requestMsg, requestLen, &requestType, &componentClassification,
        &componentIdentifier, &componentClassificationIndex, &nonce,
        &bitmapLength, bitmap.data());
    assert(rc == NSM_SW_SUCCESS);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error("decode_nsm_code_auth_key_perm_update_req failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }
    if (isAp)
    {
        if (requestType ==
            NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_MOST_RESTRICTIVE_VALUE)
        {
            std::vector<uint8_t> indices;
            for (auto i = 0; i < fwStateMachine->apActiveComponentKeyIndex; ++i)
            {
                indices.emplace_back(i);
            }
            try
            {
                bitmap = utils::indicesToBitmap(indices);
            }
            catch (const std::exception&)
            {
                return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
            }
        }
        if (bitmapLength > fwStateMachine->apPendingEfuseKeyPerm.size())
        {
            return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
        }
        for (size_t i = 0; i < bitmap.size(); ++i)
        {
            fwStateMachine->apPendingEfuseKeyPerm[i] |= bitmap[i];
        }
        updateMethod = NSM_EFUSE_UPDATE_METHOD_DC_POWER_CYCLE;
    }
    else
    {
        if (requestType ==
            NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_MOST_RESTRICTIVE_VALUE)
        {
            std::vector<uint8_t> indices;
            for (auto i = 0; i < fwStateMachine->ecActiveComponentKeyIndex; ++i)
            {
                indices.emplace_back(i);
            }
            try
            {
                bitmap = utils::indicesToBitmap(indices);
            }
            catch (const std::exception&)
            {
                return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
            }
        }
        if (bitmapLength > fwStateMachine->ecEfuseKeyPerm.size())
        {
            return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
        }
        for (size_t i = 0; i < bitmap.size(); ++i)
        {
            fwStateMachine->ecEfuseKeyPerm[i] |= bitmap[i];
            fwStateMachine->ecPendingEfuseKeyPerm[i] |= bitmap[i];
        }
        updateMethod = NSM_EFUSE_UPDATE_METHOD_AUTO;
    }

    return encodeResp(NSM_SUCCESS);
}

std::optional<std::vector<uint8_t>>
    MockupResponder::queryFirmwareSecurityVersion(const nsm_msg* requestMsg,
                                                  size_t requestLen)
{
    if (fwStateMachine == nullptr)
    {
        fwStateMachine = std::make_unique<FirmwareStateMachine>();
    }
    struct nsm_firmware_security_version_number_req sec_req;
    auto rc = decode_nsm_query_firmware_security_version_number_req(
        requestMsg, requestLen, &sec_req);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error(
            "decode_nsm_query_firmware_security_version_number_req failed: rc={RC}",
            "RC", rc);
        return std::nullopt;
    }
    uint16_t msg_size =
        sizeof(struct nsm_msg_hdr) +
        sizeof(nsm_firmware_security_version_number_resp_command);
    std::vector<uint8_t> response(msg_size, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;

    if (sec_req.component_identifier == 0xFF00) // EC FW
    {
        rc = encode_nsm_query_firmware_security_version_number_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code,
            &fwStateMachine->sec_respEc, responseMsg);
    }
    else
    {
        rc = encode_nsm_query_firmware_security_version_number_resp(
            requestMsg->hdr.instance_id, NSM_SUCCESS, reason_code,
            &fwStateMachine->sec_respAp, responseMsg);
    }

    assert(rc == NSM_SW_SUCCESS);
    if (rc)
    {
        lg2::error("nsm_firmware_security_version_number_resp failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }
    return response;
}

std::optional<std::vector<uint8_t>>
    MockupResponder::updateMinSecurityVersion(const nsm_msg* requestMsg,
                                              size_t requestLen)
{
    if (fwStateMachine == nullptr)
    {
        fwStateMachine = std::make_unique<FirmwareStateMachine>();
    }
    struct nsm_firmware_update_min_sec_ver_req sec_req;
    auto rc = decode_nsm_firmware_update_sec_ver_req(requestMsg, requestLen,
                                                     &sec_req);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error("decode_nsm_firmware_update_sec_ver_req failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }
    // Sample Update Min Security Version Response
    struct nsm_firmware_update_min_sec_ver_resp sec_resp{};
    uint16_t msg_size = sizeof(struct nsm_msg_hdr) +
                        sizeof(nsm_firmware_update_min_sec_ver_req_command);
    std::vector<uint8_t> response(msg_size, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reason_code = ERR_NULL;
    if (sec_req.request_type == REQUEST_TYPE_SPECIFIED_VALUE &&
        sec_req.req_min_security_version == 0)
    {
        // invalid data
        rc = encode_nsm_firmware_update_sec_ver_resp(
            requestMsg->hdr.instance_id, NSM_ERR_INVALID_DATA, reason_code,
            &sec_resp, responseMsg);
        return response;
    }
    if (sec_req.nonce != fwStateMachine->fixedNonce)
    {
        uint8_t cc = 0x88; // nonce mismatch
        rc = encode_nsm_firmware_update_sec_ver_resp(
            requestMsg->hdr.instance_id, cc, reason_code, &sec_resp,
            responseMsg);
        return response;
    }
    if (fwStateMachine->configState == 0)
    {
        uint8_t cc = 0x87; // irreversible config disabled
        rc = encode_nsm_firmware_update_sec_ver_resp(
            requestMsg->hdr.instance_id, cc, reason_code, &sec_resp,
            responseMsg);
        return response;
    }

    if (sec_req.request_type == REQUEST_TYPE_MOST_RESTRICTIVE_VALUE)
    {
        if (sec_req.component_identifier == 0xFF00)
        {
            fwStateMachine->sec_respEc.minimum_security_version =
                fwStateMachine->sec_respEc.active_component_security_version;
            sec_resp.update_methods = 0x1; // Automatic
        }
        else
        {
            fwStateMachine->sec_respAp.pending_minimum_security_version =
                fwStateMachine->sec_respAp.active_component_security_version;
            sec_resp.update_methods = 0x30; // DC Power cycle & AC Power cycle
        }
    }
    else
    {
        if (sec_req.component_identifier == 0xFF00)
        {
            if (sec_req.req_min_security_version >=
                    fwStateMachine->sec_respEc.minimum_security_version &&
                sec_req.req_min_security_version <=
                    fwStateMachine->sec_respEc
                        .active_component_security_version)
            {
                fwStateMachine->sec_respEc.minimum_security_version =
                    sec_req.req_min_security_version;
                sec_resp.update_methods = 0x1; // Automatic
            }
            else
            {
                // invalid data
                rc = encode_nsm_firmware_update_sec_ver_resp(
                    requestMsg->hdr.instance_id, NSM_ERR_INVALID_DATA,
                    reason_code, &sec_resp, responseMsg);
                return response;
            }
        }
        else
        {
            if (sec_req.req_min_security_version > 0 &&
                sec_req.req_min_security_version <=
                    fwStateMachine->sec_respAp
                        .active_component_security_version)
            {
                fwStateMachine->sec_respAp.pending_minimum_security_version =
                    sec_req.req_min_security_version;
                sec_resp.update_methods =
                    0x30; // DC Power cycle & AC Power cycle
            }
            else
            {
                // invalid data
                rc = encode_nsm_firmware_update_sec_ver_resp(
                    requestMsg->hdr.instance_id, NSM_ERR_INVALID_DATA,
                    reason_code, &sec_resp, responseMsg);
                return response;
            }
        }
    }
    rc = encode_nsm_firmware_update_sec_ver_resp(requestMsg->hdr.instance_id,
                                                 NSM_SUCCESS, reason_code,
                                                 &sec_resp, responseMsg);

    assert(rc == NSM_SW_SUCCESS);
    if (rc)
    {
        lg2::error("encode_nsm_firmware_update_sec_ver_resp failed: rc={RC}",
                   "RC", rc);
        return std::nullopt;
    }
    return response;
}

std::optional<std::vector<uint8_t>>
    MockupResponder::setRotProperty(const nsm_msg* requestMsg,
                                    size_t requestLen)
{
    if (fwStateMachine == nullptr)
    {
        fwStateMachine = std::make_unique<FirmwareStateMachine>();
    }

    uint16_t msg_size = sizeof(struct nsm_msg_hdr) +
                        sizeof(nsm_firmware_set_rot_property_resp_command);
    std::vector<uint8_t> response(msg_size, 0);
    auto responseMsg = reinterpret_cast<nsm_msg*>(response.data());
    uint16_t reasonCode = ERR_NULL;

    auto encodeResp = [&](uint8_t cc) -> std::optional<std::vector<uint8_t>> {
        int rc = encode_common_resp(requestMsg->hdr.instance_id, cc, reasonCode,
                                    NSM_TYPE_FIRMWARE, NSM_FW_SET_ROT_PROPERTY,
                                    responseMsg);
        assert(rc == NSM_SW_SUCCESS);
        if (rc != NSM_SW_SUCCESS)
        {
            lg2::error("encode_common_resp failed: rc={RC}", "RC", rc);
            return std::nullopt;
        }
        return response;
    };

    if (requestLen < sizeof(struct nsm_msg_hdr) +
                         sizeof(nsm_firmware_set_rot_property_req_command))
    {
        lg2::error("Invalid request length: {LEN}", "LEN", requestLen);
        return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
    }

    auto reqCommand =
        reinterpret_cast<const nsm_firmware_set_rot_property_req_command*>(
            requestMsg->payload);
    auto& req = reqCommand->rot_property_req;

    // Validate property type (should be 0, 1, 2 or 3)
    if (req.property > 3)
    {
        lg2::error("Invalid property type: {PROP}", "PROP", req.property);
        return encodeResp(NSM_ERR_INVALID_DATA);
    }

    // Process based on property type
    if (req.property == NSM_ROT_PROPERTY_REDUNDANCY_POLICY)
    {
        // Property 0: Redundancy Policy (Background Copy Policy)
        if (req.argument_length != 2)
        {
            lg2::error("Invalid argument length for property 0: {LEN}", "LEN",
                       req.argument_length);
            return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
        }

        uint8_t redundancyPolicy = req.argument_data[0];
        uint8_t lifespan = req.argument_data[1];

        if (redundancyPolicy > 1)
        {
            lg2::error("Invalid redundancy policy: {POLICY}", "POLICY",
                       redundancyPolicy);
            return encodeResp(NSM_ERR_INVALID_DATA);
        }

        if (lifespan > 1)
        {
            lg2::error("Invalid lifespan: {LIFESPAN}", "LIFESPAN", lifespan);
            return encodeResp(NSM_ERR_INVALID_DATA);
        }

        fwStateMachine->backgroundCopyPolicy = redundancyPolicy;
        lg2::info(
            "Setting redundancy policy: policy={POLICY}, lifespan={LIFESPAN}",
            "POLICY", redundancyPolicy, "LIFESPAN", lifespan);
    }
    else if (req.property == NSM_ROT_PROPERTY_INBAND_UPDATE_POLICY)
    {
        // Property 1: In-band Update Policy
        if (req.argument_length != 2)
        {
            lg2::error("Invalid argument length for property 1: {LEN}", "LEN",
                       req.argument_length);
            return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
        }

        uint8_t updatePolicy = req.argument_data[0];
        uint8_t lifespan = req.argument_data[1];

        if (updatePolicy > 1)
        {
            lg2::error("Invalid update policy: {POLICY}", "POLICY",
                       updatePolicy);
            return encodeResp(NSM_ERR_INVALID_DATA);
        }

        if (lifespan > 1)
        {
            lg2::error("Invalid lifespan: {LIFESPAN}", "LIFESPAN", lifespan);
            return encodeResp(NSM_ERR_INVALID_DATA);
        }

        fwStateMachine->inbandUpdatePolicy = updatePolicy;
        lg2::info("Setting update policy: policy={POLICY}, lifespan={LIFESPAN}",
                  "POLICY", updatePolicy, "LIFESPAN", lifespan);
    }
    else if (req.property == NSM_ROT_PROPERTY_AP_SKU_ID)
    {
        // Property 2: AP SKU ID requires 5 bytes: 4 for SKU ID + 1 for lifespan
        if (req.argument_length != 5)
        {
            lg2::error("Invalid argument length for property 2: {LEN}", "LEN",
                       req.argument_length);
            return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
        }

        uint32_t apSkuId;
        memcpy(&apSkuId, &req.argument_data[0], sizeof(uint32_t));
        // Convert from big-endian to host byte order
        apSkuId = le32toh(apSkuId);
        uint8_t lifespan = req.argument_data[4];

        if (lifespan > 1)
        {
            lg2::error("Invalid lifespan: {LIFESPAN}", "LIFESPAN", lifespan);
            return encodeResp(NSM_ERR_INVALID_DATA);
        }

        lg2::info(
            "Setting AP SKU ID: skuId={SKUID} (0x{SKUID:x}), lifespan={LIFESPAN}",
            "SKUID", apSkuId, "LIFESPAN", lifespan);
    }
    else if (req.property == NSM_ROT_PROPERTY_GLOBAL_FAILOVER_POLICY)
    {
        // Property 3: Global Failover Policy (no lifespan)
        if (req.argument_length != 1)
        {
            lg2::error("Invalid argument length for property 3: {LEN}", "LEN",
                       req.argument_length);
            return encodeResp(NSM_ERR_INVALID_DATA_LENGTH);
        }

        uint8_t globalFailoverPolicy = req.argument_data[0];

        if (globalFailoverPolicy !=
                NSM_ROT_GLOBAL_FAILOVER_POLICY_NO_FAILOVER &&
            globalFailoverPolicy !=
                NSM_ROT_GLOBAL_FAILOVER_POLICY_AUTOMATIC_FAILOVER)
        {
            lg2::error("Invalid global failover policy: {POLICY}", "POLICY",
                       globalFailoverPolicy);
            return encodeResp(NSM_ERR_INVALID_DATA);
        }

        lg2::info("Setting Global Failover Policy: policy={POLICY}", "POLICY",
                  globalFailoverPolicy);
        fwStateMachine->globalFailoverPolicy = globalFailoverPolicy;
    }
    return encodeResp(NSM_SUCCESS);
}

} // namespace MockupResponder
