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

// nsmtool telemetry GetModuleInventoryInformation: request encoding (one-based
// port), and parseResponseMsg() for a success response, an empty record set,
// a non-success completion code and malformed responses (raw record dump).
// The .cpp is included directly so the anonymous-namespace `commands` vector
// and the command class are in this translation unit, like the other parse
// tests.

#include "network-ports.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "../nsm_telemetry_cmd.cpp"

#include <gtest/gtest.h>

namespace nsmtool::telemetry
{

namespace
{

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

std::vector<uint8_t> encodeResponse(const std::vector<Record>& records,
                                    int claimed = -1)
{
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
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

std::vector<uint8_t> nonSuccessResponse(uint8_t cc, uint16_t reasonCode)
{
    // A reason-code response is exactly command, cc and reason code.
    std::vector<uint8_t> response(
        sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp), 0);
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    EXPECT_EQ(
        encode_get_module_inventory_information_resp(0, cc, reasonCode, 0, msg),
        NSM_SW_SUCCESS);
    return response;
}

// Registers the telemetry commands on app and returns ours.
GetModuleInventoryInformation* findCommand(CLI::App& app)
{
    commands.clear();
    registerCommand(app);
    for (auto& command : commands)
    {
        if (auto* found =
                dynamic_cast<GetModuleInventoryInformation*>(command.get()))
        {
            return found;
        }
    }
    return nullptr;
}

void parseArgs(CLI::App& app, std::vector<std::string> extraArgs)
{
    auto* leaf = app.get_subcommand("telemetry")
                     ->get_subcommand("GetModuleInventoryInformation");
    ASSERT_NE(leaf, nullptr);
    std::vector<std::string> args = {"-m", "1"};
    args.insert(args.end(), extraArgs.begin(), extraArgs.end());
    std::reverse(args.begin(), args.end());
    // The option values are assigned before the leaf's callback runs exec(),
    // which fails without an MCTP socket; the other parse tests ignore that
    // the same way.
    try
    {
        leaf->parse(args);
    }
    catch (...)
    {}
}

std::string parsedOutput(GetModuleInventoryInformation& command,
                         std::vector<uint8_t> response)
{
    testing::internal::CaptureStdout();
    command.parseResponseMsg(reinterpret_cast<nsm_msg*>(response.data()),
                             response.size());
    return testing::internal::GetCapturedStdout();
}

} // namespace

TEST(NsmTelemetryCmdModuleInventory, RequestEncodesTheOneBasedPort)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "2"});

    auto [rc, request] = command->createRequestMsg();
    EXPECT_EQ(rc, NSM_SW_SUCCESS);
    ASSERT_EQ(request.size(),
              sizeof(nsm_msg_hdr) +
                  sizeof(nsm_get_module_inventory_information_req));
    uint16_t port = 0;
    EXPECT_EQ(decode_get_module_inventory_information_req(
                  reinterpret_cast<const nsm_msg*>(request.data()),
                  request.size(), &port),
              NSM_SW_SUCCESS);
    EXPECT_EQ(port, 2);
}

TEST(NsmTelemetryCmdModuleInventory, RequestRejectsPortZero)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "0"});
    auto [rc, request] = command->createRequestMsg();
    EXPECT_EQ(rc, NSM_SW_ERROR_DATA);
    EXPECT_TRUE(request.empty());
}

TEST(NsmTelemetryCmdModuleInventory, SuccessPrintsEveryRecord)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "3"});

    auto out = parsedOutput(*command, encodeResponse(normalRecords()));
    EXPECT_NE(out.find("\"Port Number\": 3"), std::string::npos) << out;
    EXPECT_NE(out.find("\"Completion Code\": 0"), std::string::npos);
    EXPECT_NE(out.find("\"Record Count\": 8"), std::string::npos);
    EXPECT_NE(out.find("\"Serial Number\": \"MT2325FT01001\""),
              std::string::npos);
    EXPECT_NE(out.find("\"Vendor Name\": \"NVIDIA\""), std::string::npos);
    EXPECT_NE(out.find("\"Part Number\": \"MMS4X00-NS400\""),
              std::string::npos);
    EXPECT_NE(out.find("\"Cable Identifier\": 8"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Identifier Name\": \"OSFP\""),
              std::string::npos);
    EXPECT_NE(out.find("\"Date Code\": \"230615AB\""), std::string::npos);
    EXPECT_NE(out.find("\"FW Version\": \"0x16010408\""), std::string::npos);
    EXPECT_NE(
        out.find("\"FW Version (major.minor.subminor)\": \"022.001.1032\""),
        std::string::npos);
    EXPECT_NE(out.find("\"HW Revision\": \"A1\""), std::string::npos);
    EXPECT_NE(out.find("\"Cable Type\": 2"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Type Name\": \"OpticalModule\""),
              std::string::npos);
    EXPECT_EQ(out.find("Raw Records"), std::string::npos);
}

TEST(NsmTelemetryCmdModuleInventory, OutOfRangeIdentifierAndValidZero)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "1"});

    auto records = normalRecords(200); // in tag order
    records[NSM_MODULE_INVENTORY_TAG_HW_REVISION].valid = false;
    auto out = parsedOutput(*command, encodeResponse(records));
    EXPECT_NE(out.find("\"Cable Identifier\": 200"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Identifier Name\": \"Unknown\""),
              std::string::npos);
    EXPECT_NE(out.find("\"HW Revision\": null"), std::string::npos) << out;
}

TEST(NsmTelemetryCmdModuleInventory, EmptyRecordSetPrintsNulls)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "1"});

    auto out = parsedOutput(*command, encodeResponse({}));
    EXPECT_NE(out.find("\"Record Count\": 0"), std::string::npos) << out;
    EXPECT_NE(out.find("\"Serial Number\": null"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Identifier\": null"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Identifier Name\": null"), std::string::npos);
    EXPECT_NE(out.find("\"FW Version\": null"), std::string::npos);
    EXPECT_NE(out.find("\"HW Revision\": null"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Type\": null"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Type Name\": null"), std::string::npos);
}

TEST(NsmTelemetryCmdModuleInventory, CableTypePrintedByName)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "1"});

    auto out = parsedOutput(
        *command, encodeResponse(normalRecords(NSM_CABLE_IDENTIFIER_QSFP_DD,
                                               NSM_CABLE_TYPE_PASSIVE_COPPER)));
    EXPECT_NE(out.find("\"Cable Type\": 3"), std::string::npos) << out;
    EXPECT_NE(out.find("\"Cable Type Name\": \"PassiveCopper\""),
              std::string::npos);

    out = parsedOutput(*command,
                       encodeResponse(normalRecords(NSM_CABLE_IDENTIFIER_OSFP,
                                                    NSM_CABLE_TYPE_UNPLUGGED)));
    EXPECT_NE(out.find("\"Cable Type Name\": \"Unplugged\""),
              std::string::npos);

    // Reserved values are shown as such; a missing record prints null.
    out = parsedOutput(*command,
                       encodeResponse(normalRecords(NSM_CABLE_IDENTIFIER_OSFP,
                                                    NSM_CABLE_TYPE_MAX + 1)));
    EXPECT_NE(out.find("\"Cable Type\": 9"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Type Name\": \"Reserved\""), std::string::npos);

    auto records = normalRecords();
    records.pop_back();
    out = parsedOutput(*command, encodeResponse(records));
    EXPECT_NE(out.find("\"Record Count\": 7"), std::string::npos) << out;
    EXPECT_NE(out.find("\"Cable Type\": null"), std::string::npos);
    EXPECT_NE(out.find("\"Cable Type Name\": null"), std::string::npos);
}

TEST(NsmTelemetryCmdModuleInventory, NonSuccessPrintsTheReasonCode)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "1"});

    auto out = parsedOutput(*command,
                            nonSuccessResponse(NSM_ERR_INVALID_DATA, 0x0042));
    EXPECT_NE(out.find("\"Completion Code\": 2"), std::string::npos) << out;
    EXPECT_NE(out.find("\"Reason Code\": 66"), std::string::npos);
    EXPECT_EQ(out.find("Record Count"), std::string::npos);
    EXPECT_EQ(out.find("Serial Number"), std::string::npos);
}

TEST(NsmTelemetryCmdModuleInventory, TruncatedResponseDumpsRawRecords)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "1"});

    auto records = normalRecords();
    records.resize(3);
    auto out = parsedOutput(*command, encodeResponse(records, /*claimed=*/9));
    EXPECT_NE(out.find("\"Raw Records\""), std::string::npos) << out;
    EXPECT_NE(out.find("\"Record Count\": 9"), std::string::npos);
    EXPECT_NE(out.find("\"Name\": \"Serial Number\""), std::string::npos);
    EXPECT_NE(out.find("\"ExpectedDataLength\": 16"), std::string::npos);
    EXPECT_NE(out.find("\"Error\""), std::string::npos);
    EXPECT_EQ(out.find("\"Serial Number\": \"MT2325FT01001\""),
              std::string::npos);
}

TEST(NsmTelemetryCmdModuleInventory, OtherTagKeyingDumpsRawRecords)
{
    CLI::App app;
    auto* command = findCommand(app);
    ASSERT_NE(command, nullptr);
    parseArgs(app, {"-p", "1"});

    // Tag 0x03 carries 16 bytes where the specified record set has a 1-byte
    // cable identifier: the strict decoder rejects the response and the raw
    // records show why.
    auto out = parsedOutput(*command,
                            encodeResponse({
                                {0x01, true, padded("MT2325FT01001", 16)},
                                {0x02, true, padded("NVIDIA", 16)},
                                {0x03, true, padded("MMS4X00-NS400", 16)},
                                {0x04, true, {NSM_CABLE_IDENTIFIER_OSFP}},
                                {0x0B, true, padded("A1", 4)},
                            }));
    EXPECT_NE(out.find("\"Raw Records\""), std::string::npos) << out;
    EXPECT_NE(out.find("\"Tag\": 3"), std::string::npos);
    EXPECT_NE(out.find("\"Name\": \"Cable Identifier\""), std::string::npos);
    EXPECT_NE(out.find("\"ExpectedDataLength\": 1"), std::string::npos);
    EXPECT_NE(out.find("\"DataLength\": 16"), std::string::npos);
    EXPECT_NE(out.find("\"Tag\": 11"), std::string::npos);
    EXPECT_EQ(out.find("\"Error\""), std::string::npos);
}

} // namespace nsmtool::telemetry
