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

// Mockup responder, Get Module Inventory Information (0x18): the command is
// advertised and answered only by a PCIeBridge mock that implements it, every
// answer mode decodes (or is rejected) the way the README says, the per-port
// request counter and the mode knobs behave, and delayed replies are
// scheduled and cleaned up.

#include "base.h"
#include "network-ports.h"
#include "platform-environmental.h"

#include "common/event.hpp"
#include "utils.hpp"

#include <cstring>
#include <optional>
#include <string>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using ::testing::Test;

#define private public
#define protected public
#include "mockupResponder.hpp"
#undef protected
#undef private

namespace
{

struct Decoded
{
    int rc = -1;
    uint8_t cc = 0xFF;
    uint16_t reasonCode = 0xFFFF;
    nsm_module_inventory inventory{};
};

Decoded decodeAnswer(const std::optional<Response>& response)
{
    Decoded decoded;
    EXPECT_TRUE(response.has_value());
    if (!response)
    {
        return decoded;
    }
    decoded.rc = decode_get_module_inventory_information_resp(
        reinterpret_cast<const nsm_msg*>(response->data()), response->size(),
        &decoded.cc, &decoded.reasonCode, &decoded.inventory);
    return decoded;
}

std::string text(const uint8_t* data, size_t len)
{
    char buffer[64];
    nsm_module_inventory_text(data, len, true, buffer, sizeof(buffer));
    return buffer;
}

} // namespace

class MockupResponderModuleInventoryTest : public Test
{
  protected:
    MockupResponderModuleInventoryTest()
    {
        init(61, NSM_DEV_ID_PCIE_BRIDGE, 3);
    }

    uint8_t instanceId = 0;
    common::Event event;
    boost::asio::io_context io;
    std::shared_ptr<sdbusplus::asio::connection> systemBus;
    std::shared_ptr<sdbusplus::asio::object_server> objServer;
    std::shared_ptr<MockupResponder::MockupResponder> mockupResponder;

    void init(eid_t eid, uint8_t deviceType, uint8_t instId)
    {
        // One responder at a time: its socket is registered with the reactor.
        mockupResponder.reset();
        objServer.reset();
        systemBus.reset();
        instanceId = instId;
        systemBus = std::make_shared<sdbusplus::asio::connection>(io);
        objServer = std::make_shared<sdbusplus::asio::object_server>(systemBus);
        mockupResponder = std::make_shared<MockupResponder::MockupResponder>(
            true, event, *objServer, eid, deviceType, instId);
    }

    Request moduleInventoryRequest(uint16_t port)
    {
        Request request(sizeof(nsm_msg_hdr) +
                        sizeof(nsm_get_module_inventory_information_req));
        auto msg = reinterpret_cast<nsm_msg*>(request.data());
        EXPECT_EQ(
            encode_get_module_inventory_information_req(instanceId, port, msg),
            NSM_SW_SUCCESS);
        return request;
    }

    std::optional<Response> answer(uint16_t port)
    {
        std::optional<Request> longRunning;
        return mockupResponder->processRxMsg(moduleInventoryRequest(port),
                                             longRunning);
    }

    Decoded decodedAnswer(uint16_t port)
    {
        return decodeAnswer(answer(port));
    }

    bool type1Advertises(uint8_t command)
    {
        Request request(sizeof(nsm_msg_hdr) + sizeof(nsm_common_req) + 1);
        auto msg = reinterpret_cast<nsm_msg*>(request.data());
        EXPECT_EQ(encode_get_supported_command_codes_req(
                      instanceId, NSM_TYPE_NETWORK_PORT, msg),
                  NSM_SW_SUCCESS);
        std::optional<Request> longRunning;
        auto response = mockupResponder->processRxMsg(request, longRunning);
        EXPECT_TRUE(response.has_value());
        if (!response)
        {
            return false;
        }
        uint8_t cc = 0xFF;
        uint16_t reasonCode = 0;
        bitfield8_t codes[SUPPORTED_COMMAND_CODE_DATA_SIZE]{};
        EXPECT_EQ(decode_get_supported_command_codes_resp(
                      reinterpret_cast<const nsm_msg*>(response->data()),
                      response->size(), &cc, &reasonCode, codes),
                  NSM_SW_SUCCESS);
        EXPECT_EQ(cc, NSM_SUCCESS);
        return (codes[command / 8].byte & (1 << (command % 8))) != 0;
    }
};

TEST_F(MockupResponderModuleInventoryTest, AdvertisedOnlyWhileImplemented)
{
    EXPECT_TRUE(type1Advertises(NSM_GET_MODULE_INVENTORY_INFORMATION));
    auto decoded = decodedAnswer(1);
    EXPECT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.cc, NSM_SUCCESS);

    // Hidden from the command list and refused like an unimplemented command.
    mockupResponder->setModuleInventoryAdvertised(false);
    EXPECT_FALSE(type1Advertises(NSM_GET_MODULE_INVENTORY_INFORMATION));
    decoded = decodedAnswer(1);
    EXPECT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.cc, NSM_ERR_UNSUPPORTED_COMMAND_CODE);

    mockupResponder->setModuleInventoryAdvertised(true);
    EXPECT_TRUE(type1Advertises(NSM_GET_MODULE_INVENTORY_INFORMATION));
}

TEST_F(MockupResponderModuleInventoryTest, OtherDeviceTypesDoNotImplementIt)
{
    init(30, NSM_DEV_ID_GPU, 1);
    auto decoded = decodedAnswer(1);
    EXPECT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.cc, NSM_ERR_UNSUPPORTED_COMMAND_CODE);
}

TEST_F(MockupResponderModuleInventoryTest, NormalModeDecodesPerPort)
{
    auto decoded = decodedAnswer(3);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.cc, NSM_SUCCESS);
    EXPECT_EQ(decoded.inventory.num_records, 8);
    EXPECT_EQ(decoded.inventory.fields_present, 0xFF);
    EXPECT_EQ(text(decoded.inventory.serial_number, 16), "MT2325FT01003");
    EXPECT_EQ(text(decoded.inventory.vendor_name, 16), "NVIDIA");
    EXPECT_EQ(text(decoded.inventory.part_number, 16), "MMS4X00-NS400");
    EXPECT_EQ(decoded.inventory.cable_identifier, NSM_CABLE_IDENTIFIER_OSFP);
    EXPECT_EQ(text(decoded.inventory.date_code, 8), "230615AB");
    EXPECT_EQ(decoded.inventory.fw_version, 0x16010408u);
    EXPECT_EQ(text(decoded.inventory.hw_revision, 4), "A1");
    EXPECT_EQ(decoded.inventory.cable_type, NSM_CABLE_TYPE_OPTICAL_MODULE);

    // Even ports carry a QSFP-DD.
    decoded = decodedAnswer(4);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_identifier, NSM_CABLE_IDENTIFIER_QSFP_DD);
    EXPECT_EQ(text(decoded.inventory.serial_number, 16), "MT2325FT01004");
}

TEST_F(MockupResponderModuleInventoryTest, IdentifierModeIncludingOutOfRange)
{
    mockupResponder->setModuleInventoryMode(2, "identifier:200");
    auto decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_identifier, 200);

    mockupResponder->setModuleInventoryMode(2, "identifier:0");
    decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_identifier, NSM_CABLE_IDENTIFIER_QSFP28);

    // Values beyond a byte are clamped; garbage keeps the port's default.
    mockupResponder->setModuleInventoryMode(2, "identifier:99999");
    decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_identifier, 0xFF);
    mockupResponder->setModuleInventoryMode(2, "identifier:abc");
    decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_identifier, NSM_CABLE_IDENTIFIER_QSFP_DD);
}

TEST_F(MockupResponderModuleInventoryTest, CableTypeModes)
{
    // Passive copper cable: media class 3 with a cable part number.
    mockupResponder->setModuleInventoryMode(2, "copper");
    auto decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.fields_present, 0xFF);
    EXPECT_EQ(decoded.inventory.cable_type, NSM_CABLE_TYPE_PASSIVE_COPPER);
    EXPECT_EQ(text(decoded.inventory.part_number, 16), "MCP4Y10-N00A");
    EXPECT_EQ(decoded.inventory.cable_identifier, NSM_CABLE_IDENTIFIER_QSFP_DD);

    // Any value, including unplugged and reserved ones; garbage keeps the
    // optical module default.
    mockupResponder->setModuleInventoryMode(2, "cabletype:4");
    decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_type, NSM_CABLE_TYPE_UNPLUGGED);
    mockupResponder->setModuleInventoryMode(2, "cabletype:9");
    decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_type, 9);
    mockupResponder->setModuleInventoryMode(2, "cabletype:abc");
    decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.cable_type, NSM_CABLE_TYPE_OPTICAL_MODULE);

    // Firmware released before the cable type record was added.
    mockupResponder->setModuleInventoryMode(2, "nocabletype");
    decoded = decodedAnswer(2);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.num_records, 7);
    EXPECT_EQ(decoded.inventory.fields_present, 0x7F);
    EXPECT_FALSE(
        decoded.inventory.fields_present &
        NSM_MODULE_INVENTORY_FIELD(NSM_MODULE_INVENTORY_TAG_CABLE_TYPE));
}

TEST_F(MockupResponderModuleInventoryTest, EmptyModeAnswersNoRecords)
{
    mockupResponder->setModuleInventoryMode(1, "empty");
    auto decoded = decodedAnswer(1);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.cc, NSM_SUCCESS);
    EXPECT_EQ(decoded.inventory.num_records, 0);
    EXPECT_EQ(decoded.inventory.fields_present, 0);
}

TEST_F(MockupResponderModuleInventoryTest, CompletionCodeModes)
{
    const std::pair<const char*, uint8_t> modes[] = {
        {"cc80", NSM_ERR_INVALID_STATE_FOR_COMMAND},
        {"cc02", NSM_ERR_INVALID_DATA},
        {"cc03", NSM_ERR_INVALID_DATA_LENGTH},
        {"cc04", NSM_ERR_NOT_READY},
        {"cc05", NSM_ERR_UNSUPPORTED_COMMAND_CODE},
        {"cc7e", NSM_BUSY},
        {"cc7f", NSM_ERR_BUS_ACCESS},
    };
    for (const auto& [mode, cc] : modes)
    {
        mockupResponder->setModuleInventoryMode(1, mode);
        auto decoded = decodedAnswer(1);
        EXPECT_EQ(decoded.rc, NSM_SW_SUCCESS) << mode;
        EXPECT_EQ(decoded.cc, cc) << mode;
        EXPECT_EQ(decoded.inventory.fields_present, 0) << mode;
    }
}

TEST_F(MockupResponderModuleInventoryTest,
       MalformedModesAreRejectedByTheDecoder)
{
    const std::pair<const char*, int> modes[] = {
        {"legacytags", NSM_SW_ERROR_DATA}, {"duplicate", NSM_SW_ERROR_DATA},
        {"noserial", NSM_SW_ERROR_DATA},   {"truncated", NSM_SW_ERROR_LENGTH},
        {"overrun", NSM_SW_ERROR_LENGTH},  {"oversized", NSM_SW_ERROR_LENGTH},
        {"toomany", NSM_SW_ERROR_LENGTH},
    };
    for (const auto& [mode, rc] : modes)
    {
        mockupResponder->setModuleInventoryMode(1, mode);
        auto decoded = decodedAnswer(1);
        EXPECT_EQ(decoded.rc, rc) << mode;
        EXPECT_EQ(decoded.inventory.fields_present, 0) << mode;
    }
}

TEST_F(MockupResponderModuleInventoryTest, UnknownTagValidZeroAndDirtyModes)
{
    mockupResponder->setModuleInventoryMode(1, "unknown");
    auto decoded = decodedAnswer(1);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.num_records, 9);
    EXPECT_EQ(decoded.inventory.fields_present, 0xFF);

    mockupResponder->setModuleInventoryMode(1, "valid0");
    decoded = decodedAnswer(1);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_FALSE(
        decoded.inventory.fields_present &
        NSM_MODULE_INVENTORY_FIELD(NSM_MODULE_INVENTORY_TAG_HW_REVISION));
    EXPECT_TRUE(
        decoded.inventory.fields_present &
        NSM_MODULE_INVENTORY_FIELD(NSM_MODULE_INVENTORY_TAG_SERIAL_NUMBER));

    mockupResponder->setModuleInventoryMode(1, "dirty");
    decoded = decodedAnswer(1);
    ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(text(decoded.inventory.vendor_name, 16), "NVI?DI?A");
}

TEST_F(MockupResponderModuleInventoryTest, ModeKnobsAndRequestCounter)
{
    // Unknown modes fall back to normal.
    mockupResponder->setModuleInventoryMode(1, "bogus");
    EXPECT_EQ(mockupResponder->moduleInventoryMode(1), "normal");

    // Port 0 sets the default and clears per-port overrides.
    mockupResponder->setModuleInventoryMode(2, "empty");
    mockupResponder->setModuleInventoryMode(0, "cc04");
    EXPECT_EQ(mockupResponder->moduleInventoryMode(2), "cc04");
    EXPECT_EQ(mockupResponder->moduleInventoryMode(7), "cc04");
    mockupResponder->setModuleInventoryMode(2, "empty");
    EXPECT_EQ(mockupResponder->moduleInventoryMode(2), "empty");
    EXPECT_EQ(mockupResponder->moduleInventoryMode(7), "cc04");

    EXPECT_EQ(mockupResponder->getModuleInventoryRequestCount(2), 0u);
    answer(2);
    answer(2);
    answer(7);
    EXPECT_EQ(mockupResponder->getModuleInventoryRequestCount(2), 2u);
    EXPECT_EQ(mockupResponder->getModuleInventoryRequestCount(7), 1u);
    mockupResponder->resetModuleInventoryRequestCounts();
    EXPECT_EQ(mockupResponder->getModuleInventoryRequestCount(2), 0u);
}

TEST_F(MockupResponderModuleInventoryTest, SilentModeDoesNotReply)
{
    mockupResponder->setModuleInventoryMode(1, "silent");
    EXPECT_FALSE(answer(1).has_value());
    EXPECT_EQ(mockupResponder->getModuleInventoryRequestCount(1), 1u);
}

TEST_F(MockupResponderModuleInventoryTest, MalformedRequestIsNotAnswered)
{
    auto request = moduleInventoryRequest(1);
    auto req = reinterpret_cast<nsm_get_module_inventory_information_req*>(
        reinterpret_cast<nsm_msg*>(request.data())->payload);
    req->hdr.data_size = 3;
    std::optional<Request> longRunning;
    EXPECT_FALSE(
        mockupResponder->processRxMsg(request, longRunning).has_value());
    EXPECT_EQ(mockupResponder->getModuleInventoryRequestCount(1), 0u);
}

TEST_F(MockupResponderModuleInventoryTest, DelayedModeSchedulesAndCleansUp)
{
    mockupResponder->setModuleInventoryMode(1, "delayed");
    mockupResponder->setModuleInventoryDelay(60);
    EXPECT_FALSE(answer(1).has_value());
    ASSERT_EQ(mockupResponder->delayedResponses.size(), 1u);
    auto* pending = mockupResponder->delayedResponses.front().get();
    EXPECT_NE(pending->source, nullptr);
    EXPECT_EQ(pending->self, mockupResponder.get());
    // No socket callback ran, so no request address was captured.
    EXPECT_TRUE(pending->addr.empty());
    // The scheduled reply is the normal answer for the port.
    auto decoded = decodeAnswer(pending->response);
    EXPECT_EQ(decoded.rc, NSM_SW_SUCCESS);
    EXPECT_EQ(decoded.inventory.fields_present, 0xFF);

    // The timer callback sends (here: cannot, no address) and drops the entry.
    mockupResponder->sendDelayedResponse(pending);
    EXPECT_TRUE(mockupResponder->delayedResponses.empty());

    // A pending entry at destruction is released by the destructor.
    EXPECT_FALSE(answer(1).has_value());
    ASSERT_EQ(mockupResponder->delayedResponses.size(), 1u);
    mockupResponder.reset();
}
