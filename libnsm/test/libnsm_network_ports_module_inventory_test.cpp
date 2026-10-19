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

/**
 * Coverage for the Get Module Inventory Information codec (NSM Type 1
 * command 0x18) in network-ports.c:
 *
 *  - encode/decode_get_module_inventory_information_req: 2-byte payload,
 *    4-byte payload with the reserved u16, other sizes rejected, null and
 *    short messages
 *  - encode_get_module_inventory_information_resp (success header and
 *    reason-code response) and encode_module_inventory_record
 *  - decode_get_module_inventory_information_resp: full record set in any
 *    order, byte-length encoded records, empty record set, every completion
 *    code, unknown tag skipped, Valid = 0, truncated record set, record
 *    header cut short, overrunning, oversized and too many records, wrong
 *    record size (another tag keying), duplicate tag, missing serial
 *    number, null arguments, cable type record (every value, missing,
 *    Valid = 0, other size)
 *  - nsm_module_inventory_tag_info[], nsm_module_inventory_find_tag()
 *  - nsm_module_inventory_text()
 */

#include "base.h"
#include "network-ports.h"
#include "platform-environmental.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <vector>

namespace
{

struct Record {
	uint8_t tag;
	bool valid;
	std::vector<uint8_t> data;
};

std::vector<uint8_t> padded(const char *text, size_t width)
{
	std::vector<uint8_t> field(width, ' ');
	const size_t len = std::min(std::strlen(text), width);
	std::memcpy(field.data(), text, len);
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

// Success response: aggregate header plus the records. claimed overrides
// num_records to claim more records than are present.
std::vector<uint8_t> encodeResponse(const std::vector<Record> &records,
				    int claimed = -1)
{
	std::vector<uint8_t> response(
	    sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
	for (const auto &record : records) {
		std::array<uint8_t, 256> buffer{};
		auto sample = reinterpret_cast<nsm_aggregate_resp_sample *>(
		    buffer.data());
		size_t len = 0;
		EXPECT_EQ(encode_module_inventory_record(
			      record.tag, record.valid, record.data.data(),
			      record.data.size(), sample, &len),
			  NSM_SW_SUCCESS);
		response.insert(response.end(), buffer.begin(),
				buffer.begin() + static_cast<long>(len));
	}
	const uint16_t numRecords = claimed >= 0
					? static_cast<uint16_t>(claimed)
					: static_cast<uint16_t>(records.size());
	auto msg = reinterpret_cast<nsm_msg *>(response.data());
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
	auto msg = reinterpret_cast<nsm_msg *>(response.data());
	EXPECT_EQ(encode_get_module_inventory_information_resp(
		      0, cc, reasonCode, 0, msg),
		  NSM_SW_SUCCESS);
	return response;
}

int decode(const std::vector<uint8_t> &response, uint8_t &cc,
	   uint16_t &reasonCode, nsm_module_inventory &inventory)
{
	return decode_get_module_inventory_information_resp(
	    reinterpret_cast<const nsm_msg *>(response.data()), response.size(),
	    &cc, &reasonCode, &inventory);
}

std::string text(const uint8_t *data, size_t len, bool stripLeading = true)
{
	char buffer[64];
	nsm_module_inventory_text(data, len, stripLeading, buffer,
				  sizeof(buffer));
	return buffer;
}

bool has(const nsm_module_inventory &inventory, uint8_t tag)
{
	return (inventory.fields_present & NSM_MODULE_INVENTORY_FIELD(tag)) !=
	       0;
}

} // namespace

// ===========================================================================
// Request codec
// ===========================================================================

TEST(ModuleInventoryCodec, EncodeRequest_TwoBytePayloadRoundTrip)
{
	std::vector<uint8_t> request(
	    sizeof(nsm_msg_hdr) +
	    sizeof(nsm_get_module_inventory_information_req));
	auto msg = reinterpret_cast<nsm_msg *>(request.data());
	ASSERT_EQ(encode_get_module_inventory_information_req(5, 0x0102, msg),
		  NSM_SW_SUCCESS);

	nsm_header_info header{};
	ASSERT_EQ(unpack_nsm_header(&msg->hdr, &header), NSM_SW_SUCCESS);
	EXPECT_EQ(header.nsm_msg_type, NSM_REQUEST);
	EXPECT_EQ(header.instance_id, 5);
	EXPECT_EQ(header.nvidia_msg_type, NSM_TYPE_NETWORK_PORT);

	auto req =
	    reinterpret_cast<const nsm_get_module_inventory_information_req *>(
		msg->payload);
	EXPECT_EQ(req->hdr.command, NSM_GET_MODULE_INVENTORY_INFORMATION);
	EXPECT_EQ(req->hdr.data_size,
		  NSM_GET_MODULE_INVENTORY_INFORMATION_REQ_DATA_SIZE);
	// Little-endian on the wire.
	EXPECT_EQ(msg->payload[sizeof(nsm_common_req)], 0x02);
	EXPECT_EQ(msg->payload[sizeof(nsm_common_req) + 1], 0x01);

	uint16_t port = 0;
	EXPECT_EQ(decode_get_module_inventory_information_req(
		      msg, request.size(), &port),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(port, 0x0102);
}

TEST(ModuleInventoryCodec, EncodeRequest_NullMessage)
{
	EXPECT_EQ(encode_get_module_inventory_information_req(0, 1, nullptr),
		  NSM_SW_ERROR_NULL);
}

TEST(ModuleInventoryCodec, DecodeRequest_FourBytePayloadWithReservedWord)
{
	// Firmware and tools released before the record set was finalized send
	// port_number followed by a reserved u16.
	std::vector<uint8_t> request(
	    sizeof(nsm_msg_hdr) + sizeof(nsm_common_req) + 4, 0);
	auto msg = reinterpret_cast<nsm_msg *>(request.data());
	ASSERT_EQ(encode_get_module_inventory_information_req(0, 7, msg),
		  NSM_SW_SUCCESS);
	auto req = reinterpret_cast<nsm_get_module_inventory_information_req *>(
	    msg->payload);
	req->hdr.data_size =
	    NSM_GET_MODULE_INVENTORY_INFORMATION_REQ_WITH_RESERVED_DATA_SIZE;

	uint16_t port = 0;
	EXPECT_EQ(decode_get_module_inventory_information_req(
		      msg, request.size(), &port),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(port, 7);

	// The 4-byte payload must really be there.
	EXPECT_EQ(decode_get_module_inventory_information_req(
		      msg, request.size() - 2, &port),
		  NSM_SW_ERROR_LENGTH);
}

TEST(ModuleInventoryCodec, DecodeRequest_OtherDataSizeRejected)
{
	std::vector<uint8_t> request(
	    sizeof(nsm_msg_hdr) + sizeof(nsm_common_req) + 4, 0);
	auto msg = reinterpret_cast<nsm_msg *>(request.data());
	ASSERT_EQ(encode_get_module_inventory_information_req(0, 7, msg),
		  NSM_SW_SUCCESS);
	auto req = reinterpret_cast<nsm_get_module_inventory_information_req *>(
	    msg->payload);
	req->hdr.data_size = 3;

	uint16_t port = 0;
	EXPECT_EQ(decode_get_module_inventory_information_req(
		      msg, request.size(), &port),
		  NSM_SW_ERROR_DATA);
}

TEST(ModuleInventoryCodec, DecodeRequest_ShortMessageAndNullArguments)
{
	std::vector<uint8_t> request(
	    sizeof(nsm_msg_hdr) +
	    sizeof(nsm_get_module_inventory_information_req));
	auto msg = reinterpret_cast<nsm_msg *>(request.data());
	ASSERT_EQ(encode_get_module_inventory_information_req(0, 1, msg),
		  NSM_SW_SUCCESS);

	uint16_t port = 0;
	EXPECT_EQ(decode_get_module_inventory_information_req(
		      msg, sizeof(nsm_msg_hdr) + 1, &port),
		  NSM_SW_ERROR_LENGTH);
	EXPECT_EQ(decode_get_module_inventory_information_req(
		      nullptr, request.size(), &port),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_get_module_inventory_information_req(
		      msg, request.size(), nullptr),
		  NSM_SW_ERROR_NULL);
}

// ===========================================================================
// Response encoders
// ===========================================================================

TEST(ModuleInventoryCodec, EncodeResponse_SuccessHeader)
{
	auto response = encodeResponse({});
	auto msg = reinterpret_cast<const nsm_msg *>(response.data());
	nsm_header_info header{};
	ASSERT_EQ(unpack_nsm_header(&msg->hdr, &header), NSM_SW_SUCCESS);
	EXPECT_EQ(header.nsm_msg_type, NSM_RESPONSE);
	EXPECT_EQ(header.nvidia_msg_type, NSM_TYPE_NETWORK_PORT);

	auto aggregate =
	    reinterpret_cast<const nsm_aggregate_resp *>(msg->payload);
	EXPECT_EQ(aggregate->command, NSM_GET_MODULE_INVENTORY_INFORMATION);
	EXPECT_EQ(aggregate->completion_code, NSM_SUCCESS);
	EXPECT_EQ(le16toh(aggregate->telemetry_count), 0);
}

TEST(ModuleInventoryCodec, EncodeResponse_NullMessage)
{
	EXPECT_EQ(encode_get_module_inventory_information_resp(
		      0, NSM_SUCCESS, ERR_NULL, 0, nullptr),
		  NSM_SW_ERROR_NULL);
}

TEST(ModuleInventoryCodec, EncodeRecord_RoundTripThroughSampleDecoder)
{
	std::array<uint8_t, 64> buffer{};
	auto sample =
	    reinterpret_cast<nsm_aggregate_resp_sample *>(buffer.data());
	size_t len = 0;
	const uint8_t identifier = NSM_CABLE_IDENTIFIER_QSFP_DD;
	ASSERT_EQ(encode_module_inventory_record(
		      NSM_MODULE_INVENTORY_TAG_CABLE_IDENTIFIER, true,
		      &identifier, sizeof(identifier), sample, &len),
		  NSM_SW_SUCCESS);

	size_t consumed = 0;
	uint8_t tag = 0;
	bool valid = false;
	const uint8_t *data = nullptr;
	size_t dataLen = 0;
	ASSERT_EQ(decode_aggregate_resp_sample(sample, len, &consumed, &tag,
					       &valid, &data, &dataLen),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(consumed, len);
	EXPECT_EQ(tag, NSM_MODULE_INVENTORY_TAG_CABLE_IDENTIFIER);
	EXPECT_TRUE(valid);
	ASSERT_EQ(dataLen, 1u);
	EXPECT_EQ(data[0], identifier);
}

// ===========================================================================
// Response decoder
// ===========================================================================

TEST(ModuleInventoryCodec, DecodeResponse_FullRecordSet)
{
	auto response = encodeResponse(normalRecords());
	uint8_t cc = 0xFF;
	uint16_t reasonCode = 0xFFFF;
	nsm_module_inventory inventory{};
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(cc, NSM_SUCCESS);
	EXPECT_EQ(inventory.num_records, 8);
	for (uint8_t tag = 0; tag < NSM_MODULE_INVENTORY_TAG_COUNT; ++tag) {
		EXPECT_TRUE(has(inventory, tag)) << "tag " << int(tag);
	}
	// Raw bytes are kept as received, padding included.
	EXPECT_EQ(
	    std::string(reinterpret_cast<const char *>(inventory.serial_number),
			13),
	    "MT2325FT01001");
	EXPECT_EQ(inventory.serial_number[13], ' ');
	EXPECT_EQ(text(inventory.vendor_name, sizeof(inventory.vendor_name)),
		  "NVIDIA");
	EXPECT_EQ(text(inventory.part_number, sizeof(inventory.part_number)),
		  "MMS4X00-NS400");
	EXPECT_EQ(inventory.cable_identifier, NSM_CABLE_IDENTIFIER_OSFP);
	EXPECT_EQ(text(inventory.date_code, sizeof(inventory.date_code), false),
		  "230615AB");
	EXPECT_EQ(inventory.fw_version, 0x16010408u);
	EXPECT_EQ(text(inventory.hw_revision, sizeof(inventory.hw_revision)),
		  "A1");
	EXPECT_EQ(inventory.cable_type, NSM_CABLE_TYPE_OPTICAL_MODULE);
}

TEST(ModuleInventoryCodec, DecodeResponse_ByteLengthEncodedRecords)
{
	// Metadata bit 7 set: bits 3:1 hold the data length in bytes (at most
	// 7), so only the 1-byte and 4-byte records can use this format.
	auto records = normalRecords();
	std::erase_if(records, [](const Record &record) {
		return record.data.size() == 1 || record.data.size() == 4;
	});
	ASSERT_EQ(records.size(), 4u);
	auto response =
	    encodeResponse(records, static_cast<int>(records.size()) + 4);
	const auto append = [&response](uint8_t tag,
					const std::vector<uint8_t> &data) {
		response.push_back(tag);
		response.push_back(
		    static_cast<uint8_t>(0x80 | (data.size() << 1) | 1));
		response.insert(response.end(), data.begin(), data.end());
	};
	append(NSM_MODULE_INVENTORY_TAG_CABLE_IDENTIFIER,
	       {NSM_CABLE_IDENTIFIER_QSFP_DD});
	append(NSM_MODULE_INVENTORY_TAG_FW_VERSION, u32le(0x16010408));
	append(NSM_MODULE_INVENTORY_TAG_HW_REVISION, padded("B2", 4));
	append(NSM_MODULE_INVENTORY_TAG_CABLE_TYPE,
	       {NSM_CABLE_TYPE_PASSIVE_COPPER});

	uint8_t cc = 0xFF;
	uint16_t reasonCode = 0xFFFF;
	nsm_module_inventory inventory{};
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(inventory.num_records, 8);
	for (uint8_t tag = 0; tag < NSM_MODULE_INVENTORY_TAG_COUNT; ++tag) {
		EXPECT_TRUE(has(inventory, tag)) << "tag " << int(tag);
	}
	EXPECT_EQ(inventory.cable_identifier, NSM_CABLE_IDENTIFIER_QSFP_DD);
	EXPECT_EQ(inventory.fw_version, 0x16010408u);
	EXPECT_EQ(text(inventory.hw_revision, sizeof(inventory.hw_revision)),
		  "B2");
	EXPECT_EQ(inventory.cable_type, NSM_CABLE_TYPE_PASSIVE_COPPER);

	// The length rule holds in this format as well: a 1-byte tag sent
	// with 2 bytes is another keying of the record set.
	response =
	    encodeResponse(records, static_cast<int>(records.size()) + 1);
	append(NSM_MODULE_INVENTORY_TAG_CABLE_TYPE, {0x02, 0x00});
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(inventory.fields_present, 0);
}

TEST(ModuleInventoryCodec, DecodeResponse_RecordsInAnyOrder)
{
	auto records = normalRecords(NSM_CABLE_IDENTIFIER_QSFP28);
	std::reverse(records.begin(), records.end());
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(inventory.fields_present, 0xFF);
	EXPECT_EQ(inventory.cable_identifier, NSM_CABLE_IDENTIFIER_QSFP28);
	EXPECT_EQ(inventory.fw_version, 0x16010408u);
}

TEST(ModuleInventoryCodec, DecodeResponse_EmptyRecordSet)
{
	auto response = encodeResponse({});
	uint8_t cc = 0xFF;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(cc, NSM_SUCCESS);
	EXPECT_EQ(inventory.num_records, 0);
	EXPECT_EQ(inventory.fields_present, 0);
	EXPECT_EQ(inventory.cable_identifier, NSM_CABLE_IDENTIFIER_UNAVAILABLE);
	EXPECT_EQ(inventory.fw_version, 0u);
	EXPECT_EQ(inventory.cable_type, NSM_CABLE_TYPE_UNIDENTIFIED);
}

TEST(ModuleInventoryCodec, DecodeResponse_EveryCompletionCode)
{
	const uint8_t codes[] = {NSM_ERR_INVALID_STATE_FOR_COMMAND,
				 NSM_ERR_INVALID_DATA,
				 NSM_ERR_INVALID_DATA_LENGTH,
				 NSM_ERR_NOT_READY,
				 NSM_ERR_UNSUPPORTED_COMMAND_CODE,
				 NSM_BUSY,
				 NSM_ERR_BUS_ACCESS};
	for (uint8_t code : codes) {
		auto response = nonSuccessResponse(code, 0x0042);
		uint8_t cc = 0;
		uint16_t reasonCode = 0;
		nsm_module_inventory inventory{};
		EXPECT_EQ(decode(response, cc, reasonCode, inventory),
			  NSM_SW_SUCCESS)
		    << "cc " << int(code);
		EXPECT_EQ(cc, code);
		EXPECT_EQ(reasonCode, 0x0042);
		EXPECT_EQ(inventory.fields_present, 0);
		EXPECT_EQ(inventory.num_records, 0);
		EXPECT_EQ(inventory.cable_identifier,
			  NSM_CABLE_IDENTIFIER_UNAVAILABLE);
	}
}

TEST(ModuleInventoryCodec, DecodeResponse_UnknownTagSkipped)
{
	auto records = normalRecords();
	records.push_back({0x20, true, {0xDE, 0xAD, 0xBE, 0xEF}});
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(inventory.num_records, 9);
	EXPECT_EQ(inventory.fields_present, 0xFF);
}

TEST(ModuleInventoryCodec, DecodeResponse_UnknownTagsOnlyLackSerialNumber)
{
	auto response = encodeResponse({{0x20, true, {1, 2, 3, 4}}});
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_DATA);
}

TEST(ModuleInventoryCodec, DecodeResponse_ValidZeroCountsAsMissingRecord)
{
	auto records = normalRecords(); // in tag order
	records[NSM_MODULE_INVENTORY_TAG_HW_REVISION].valid = false;
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_FALSE(has(inventory, NSM_MODULE_INVENTORY_TAG_HW_REVISION));
	EXPECT_TRUE(has(inventory, NSM_MODULE_INVENTORY_TAG_SERIAL_NUMBER));
	for (uint8_t byte : inventory.hw_revision) {
		EXPECT_EQ(byte, 0);
	}
}

TEST(ModuleInventoryCodec, DecodeResponse_TruncatedRecordSet)
{
	auto records = normalRecords();
	records.resize(3);
	auto response = encodeResponse(records, /*claimed=*/9);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_LENGTH);
	// Nothing of a rejected response is usable; num_records is kept for
	// diagnostics.
	EXPECT_EQ(inventory.fields_present, 0);
	EXPECT_EQ(inventory.num_records, 9);
	EXPECT_EQ(inventory.cable_identifier, NSM_CABLE_IDENTIFIER_UNAVAILABLE);
}

TEST(ModuleInventoryCodec, DecodeResponse_RecordHeaderCutShort)
{
	// One or two bytes are left for a claimed record: its tag, or its tag
	// and metadata, and no data byte.
	const std::array<uint8_t, 2> header = {
	    NSM_MODULE_INVENTORY_TAG_VENDOR_NAME, (4 << 1) | 1};
	for (size_t complete : {0u, 1u}) {
		for (size_t trailing : {1u, 2u}) {
			auto records = normalRecords();
			records.resize(complete);
			auto response = encodeResponse(
			    records, static_cast<int>(complete) + 1);
			response.insert(response.end(), header.begin(),
					header.begin() +
					    static_cast<long>(trailing));
			uint8_t cc = 0;
			uint16_t reasonCode = 0;
			nsm_module_inventory inventory{};
			EXPECT_EQ(decode(response, cc, reasonCode, inventory),
				  NSM_SW_ERROR_LENGTH)
			    << complete << " complete records, " << trailing
			    << " trailing bytes";
			EXPECT_EQ(inventory.fields_present, 0);
			EXPECT_EQ(inventory.num_records, complete + 1);
		}
	}
}

TEST(ModuleInventoryCodec, DecodeResponse_OverrunningRecord)
{
	auto records = normalRecords();
	records.resize(1); // the serial number record declares 16 data bytes
	auto response = encodeResponse(records);
	response.resize(response.size() - 12); // only 4 of them are sent
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_LENGTH);
	EXPECT_EQ(inventory.fields_present, 0);
}

TEST(ModuleInventoryCodec, DecodeResponse_OversizedRecord)
{
	// num_records counts the normal set plus the record appended below.
	auto records = normalRecords();
	auto response =
	    encodeResponse(records, static_cast<int>(records.size()) + 1);
	// A 128-byte record (metadata length code 7) exceeds the 64-byte limit.
	response.push_back(0x30);
	response.push_back(static_cast<uint8_t>((7 << 1) | 1));
	response.insert(response.end(), 128, 0xAB);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_LENGTH);
	EXPECT_EQ(inventory.fields_present, 0);
}

TEST(ModuleInventoryCodec, DecodeResponse_TooManyRecords)
{
	auto records = normalRecords();
	for (size_t i = 0;
	     records.size() < NSM_MODULE_INVENTORY_MAX_RECORDS + 8; ++i) {
		records.push_back({static_cast<uint8_t>(0x40 + i),
				   true,
				   {static_cast<uint8_t>(i)}});
	}
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_LENGTH);
	EXPECT_EQ(inventory.num_records, NSM_MODULE_INVENTORY_MAX_RECORDS + 8);
	EXPECT_EQ(inventory.fields_present, 0);
}

TEST(ModuleInventoryCodec, DecodeResponse_ExactlyMaxRecordsAccepted)
{
	auto records = normalRecords();
	for (size_t i = 0; records.size() < NSM_MODULE_INVENTORY_MAX_RECORDS;
	     ++i) {
		records.push_back({static_cast<uint8_t>(0x40 + i),
				   true,
				   {static_cast<uint8_t>(i)}});
	}
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(inventory.fields_present, 0xFF);
}

TEST(ModuleInventoryCodec, DecodeResponse_OtherTagKeyingRejectedBySize)
{
	// Tag keying of firmware released before the record set was finalized:
	// 0x03 carries 16 bytes where the table expects 1, so the whole
	// response is unreadable rather than wrong.
	auto response = encodeResponse({
	    {0x01, true, padded("MT2325FT01001", 16)},
	    {0x02, true, padded("NVIDIA", 16)},
	    {0x03, true, padded("MMS4X00-NS400", 16)},
	    {0x04, true, {NSM_CABLE_IDENTIFIER_OSFP}},
	    {0x08, true, padded("230615AB", 8)},
	    {0x09, true, u32le(0x16010408)},
	    {0x0B, true, padded("A1", 4)},
	});
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(inventory.fields_present, 0);

	// A single known tag at the wrong size is enough.
	auto records = normalRecords();
	records[0].data.resize(8);
	response = encodeResponse(records);
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_DATA);
}

TEST(ModuleInventoryCodec, DecodeResponse_DuplicateTagRejected)
{
	auto records = normalRecords();
	records.push_back(records.front());
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(inventory.fields_present, 0);
}

TEST(ModuleInventoryCodec, DecodeResponse_MissingSerialNumberRejected)
{
	auto records = normalRecords();
	records.erase(records.begin());
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(inventory.fields_present, 0);
}

TEST(ModuleInventoryCodec, DecodeResponse_NullArgumentsAndShortMessage)
{
	auto response = encodeResponse(normalRecords());
	auto msg = reinterpret_cast<const nsm_msg *>(response.data());
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode_get_module_inventory_information_resp(
		      nullptr, response.size(), &cc, &reasonCode, &inventory),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_get_module_inventory_information_resp(
		      msg, response.size(), nullptr, &reasonCode, &inventory),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_get_module_inventory_information_resp(
		      msg, response.size(), &cc, nullptr, &inventory),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_get_module_inventory_information_resp(
		      msg, response.size(), &cc, &reasonCode, nullptr),
		  NSM_SW_ERROR_NULL);
	EXPECT_NE(decode_get_module_inventory_information_resp(
		      msg, sizeof(nsm_msg_hdr), &cc, &reasonCode, &inventory),
		  NSM_SW_SUCCESS);
}

TEST(ModuleInventoryCodec, DecodeResponse_CableTypeEveryValue)
{
	// Every media class and the reserved values decode as sent; what a
	// reserved value means is the consumer's decision.
	const uint8_t values[] = {NSM_CABLE_TYPE_UNIDENTIFIED,
				  NSM_CABLE_TYPE_ACTIVE_CABLE,
				  NSM_CABLE_TYPE_OPTICAL_MODULE,
				  NSM_CABLE_TYPE_PASSIVE_COPPER,
				  NSM_CABLE_TYPE_UNPLUGGED,
				  NSM_CABLE_TYPE_TWISTED_PAIR,
				  NSM_CABLE_TYPE_CPO,
				  NSM_CABLE_TYPE_OE,
				  NSM_CABLE_TYPE_ELS,
				  NSM_CABLE_TYPE_MAX + 1,
				  0xFF};
	for (uint8_t value : values) {
		auto response = encodeResponse(
		    normalRecords(NSM_CABLE_IDENTIFIER_OSFP, value));
		uint8_t cc = 0;
		uint16_t reasonCode = 0;
		nsm_module_inventory inventory{};
		ASSERT_EQ(decode(response, cc, reasonCode, inventory),
			  NSM_SW_SUCCESS)
		    << "cable type " << int(value);
		EXPECT_TRUE(
		    has(inventory, NSM_MODULE_INVENTORY_TAG_CABLE_TYPE));
		EXPECT_EQ(inventory.cable_type, value);
	}
	EXPECT_EQ(NSM_CABLE_TYPE_MAX, 8);
}

TEST(ModuleInventoryCodec, DecodeResponse_MissingCableTypeRecord)
{
	// Firmware released before the cable type record was added: the other
	// seven records decode and the cable type bit stays clear.
	auto records = normalRecords();
	records.pop_back();
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(inventory.num_records, 7);
	EXPECT_EQ(inventory.fields_present, 0x7F);
	EXPECT_FALSE(has(inventory, NSM_MODULE_INVENTORY_TAG_CABLE_TYPE));
	EXPECT_EQ(inventory.cable_type, NSM_CABLE_TYPE_UNIDENTIFIED);

	// Valid = 0 on the record counts as missing as well.
	records = normalRecords();
	records.back().valid = false;
	response = encodeResponse(records);
	ASSERT_EQ(decode(response, cc, reasonCode, inventory), NSM_SW_SUCCESS);
	EXPECT_EQ(inventory.num_records, 8);
	EXPECT_FALSE(has(inventory, NSM_MODULE_INVENTORY_TAG_CABLE_TYPE));
	EXPECT_EQ(inventory.cable_type, NSM_CABLE_TYPE_UNIDENTIFIED);
}

TEST(ModuleInventoryCodec, DecodeResponse_CableTypeAtOtherSizeRejected)
{
	// The per-tag length check covers the cable type record too.
	auto records = normalRecords();
	records.back().data = {NSM_CABLE_TYPE_OPTICAL_MODULE, 0};
	auto response = encodeResponse(records);
	uint8_t cc = 0;
	uint16_t reasonCode = 0;
	nsm_module_inventory inventory{};
	EXPECT_EQ(decode(response, cc, reasonCode, inventory),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(inventory.fields_present, 0);
}

// ===========================================================================
// Record table and text helper
// ===========================================================================

TEST(ModuleInventoryCodec, TagTable_ContiguousAndSizedFromTheEnum)
{
	EXPECT_EQ(NSM_MODULE_INVENTORY_TAG_COUNT, 8);
	const size_t expectedLengths[] = {
	    NSM_MODULE_INVENTORY_SERIAL_NUMBER_SIZE,
	    NSM_MODULE_INVENTORY_VENDOR_NAME_SIZE,
	    NSM_MODULE_INVENTORY_PART_NUMBER_SIZE,
	    NSM_MODULE_INVENTORY_CABLE_IDENTIFIER_SIZE,
	    NSM_MODULE_INVENTORY_DATE_CODE_SIZE,
	    NSM_MODULE_INVENTORY_FW_VERSION_SIZE,
	    NSM_MODULE_INVENTORY_HW_REVISION_SIZE,
	    NSM_MODULE_INVENTORY_CABLE_TYPE_SIZE};
	for (size_t i = 0; i < NSM_MODULE_INVENTORY_TAG_COUNT; ++i) {
		EXPECT_EQ(nsm_module_inventory_tag_info[i].tag, i);
		EXPECT_EQ(nsm_module_inventory_tag_info[i].length,
			  expectedLengths[i]);
		EXPECT_NE(nsm_module_inventory_tag_info[i].name, nullptr);
		auto desc =
		    nsm_module_inventory_find_tag(static_cast<uint8_t>(i));
		ASSERT_NE(desc, nullptr);
		EXPECT_EQ(desc, &nsm_module_inventory_tag_info[i]);
	}
	EXPECT_EQ(nsm_module_inventory_find_tag(NSM_MODULE_INVENTORY_TAG_COUNT),
		  nullptr);
	EXPECT_EQ(nsm_module_inventory_find_tag(0xFF), nullptr);
}

TEST(ModuleInventoryCodec, Text_StripsPaddingAndReplacesNonPrintable)
{
	const uint8_t dirty[16] = {'N', 'V', 'I', 0x01, 'D', 'I', 0xFF, 'A',
				   ' ', ' ', ' ', 0,	0,   0,	  0,	0};
	EXPECT_EQ(text(dirty, sizeof(dirty)), "NVI?DI?A");

	const uint8_t leading[6] = {' ', 0, 'A', 'B', ' ', 0};
	EXPECT_EQ(text(leading, sizeof(leading), true), "AB");
	EXPECT_EQ(text(leading, sizeof(leading), false), " ?AB");

	const uint8_t padding[4] = {' ', 0, ' ', 0};
	EXPECT_EQ(text(padding, sizeof(padding)), "");
	EXPECT_EQ(text(dirty, 0), "");
}

TEST(ModuleInventoryCodec, Text_RespectsTheOutputBuffer)
{
	const uint8_t data[16] = {'N', 'V', 'I', 'D', 'I', 'A', ' ', ' ',
				  ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
	char small[4];
	EXPECT_EQ(nsm_module_inventory_text(data, sizeof(data), true, small,
					    sizeof(small)),
		  3u);
	EXPECT_STREQ(small, "NVI");

	char one[1] = {'x'};
	EXPECT_EQ(nsm_module_inventory_text(data, sizeof(data), true, one,
					    sizeof(one)),
		  0u);
	EXPECT_EQ(one[0], '\0');

	char none[8] = {'x'};
	EXPECT_EQ(
	    nsm_module_inventory_text(nullptr, 16, true, none, sizeof(none)),
	    0u);
	EXPECT_EQ(none[0], '\0');
	EXPECT_EQ(
	    nsm_module_inventory_text(data, sizeof(data), true, nullptr, 0),
	    0u);
	EXPECT_EQ(nsm_module_inventory_text(data, sizeof(data), true, none, 0),
		  0u);
}
