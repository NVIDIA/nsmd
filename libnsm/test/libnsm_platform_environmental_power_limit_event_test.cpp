// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

/**
 * Enforced Power Limit Changed event (NSM Type 3, event ID 0x03): a
 * Telemetry count (NvU16) followed by aggregate sample records
 * of the NSM Base Specification, each tag + validity/length (V = 1, B = 0,
 * Length = 2) + the enforced limit in milliwatts (NvU32), little-endian.
 */

#include "base.h"
#include "platform-environmental.h"

#include <array>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

namespace
{

std::vector<uint8_t>
encodeEvent(const std::vector<nsm_enforced_power_limit_record> &records,
	    bool ackr = false)
{
	std::vector<uint8_t> msg(
	    sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
	    NSM_ENFORCED_POWER_LIMIT_CHANGED_DATA_LEN(records.size()));
	auto rc = encode_nsm_enforced_power_limit_changed_event(
	    0, ackr, records.data(), static_cast<uint16_t>(records.size()),
	    reinterpret_cast<nsm_msg *>(msg.data()));
	EXPECT_EQ(rc, NSM_SW_SUCCESS);
	return msg;
}

nsm_event *eventOf(std::vector<uint8_t> &msg)
{
	return reinterpret_cast<nsm_event *>(
	    reinterpret_cast<nsm_msg *>(msg.data())->payload);
}

struct Decoded {
	int rc = -1;
	uint16_t state = 0xFFFF;
	uint16_t count = 0xFFFF;
	std::array<nsm_enforced_power_limit_record,
		   NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS>
	    records{};
};

Decoded decode(const std::vector<uint8_t> &msg, size_t msgLen,
	       size_t maxRecords = NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS)
{
	Decoded d;
	d.rc = decode_nsm_enforced_power_limit_changed_event(
	    reinterpret_cast<const nsm_msg *>(msg.data()), msgLen, &d.state,
	    d.records.data(), maxRecords, &d.count);
	return d;
}

Decoded decode(const std::vector<uint8_t> &msg)
{
	return decode(msg, msg.size());
}

} // namespace

TEST(EnforcedPowerLimitChangedEvent, EncodeOneRecordIsTheSpecLayout)
{
	auto msg = encodeEvent(
	    {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1800000}});
	auto *hdr = reinterpret_cast<nsm_msg *>(msg.data());
	EXPECT_EQ(1, hdr->hdr.request);
	EXPECT_EQ(1, hdr->hdr.datagram);
	EXPECT_EQ(NSM_TYPE_PLATFORM_ENVIRONMENTAL, hdr->hdr.nvidia_msg_type);

	auto *event = eventOf(msg);
	EXPECT_EQ(NSM_EVENT_VERSION, event->version);
	EXPECT_EQ(0, event->ackr);
	EXPECT_EQ(NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT, event->event_id);
	EXPECT_EQ(NSM_GENERAL_EVENT_CLASS, event->event_class);
	EXPECT_EQ(0, event->event_state);
	// One record: Data Size 8 = 2 count bytes + 6 record bytes
	ASSERT_EQ(8, event->data_size);

	// count 1; tag 0; V = 1 (bit 0), Length = 2 (bits 3-1), B = 0 (bit
	// 7) = 0x05; 1800000 mW = 0x001B7740 little-endian
	const std::array<uint8_t, 8> expected{0x01, 0x00, 0x00, 0x05,
					      0x40, 0x77, 0x1B, 0x00};
	EXPECT_EQ(0,
		  std::memcmp(expected.data(), event->data, expected.size()));
}

TEST(EnforcedPowerLimitChangedEvent, EncodeCarriesAckrAndEveryRecord)
{
	auto msg = encodeEvent(
	    {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1700000},
	     {NSM_ENFORCED_POWER_LIMIT_TAG_TOTAL_GPU_POWER, true, 2100000}},
	    true);
	auto *event = eventOf(msg);
	EXPECT_EQ(1, event->ackr);
	EXPECT_EQ(NSM_ENFORCED_POWER_LIMIT_CHANGED_DATA_LEN(2),
		  event->data_size);
}

TEST(EnforcedPowerLimitChangedEvent, EncodeRejectsBadArguments)
{
	std::vector<uint8_t> msg(sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
				 NSM_EVENT_DATA_MAX_LEN);
	auto *out = reinterpret_cast<nsm_msg *>(msg.data());
	EXPECT_EQ(NSM_SW_ERROR_NULL,
		  encode_nsm_enforced_power_limit_changed_event(
		      0, false, nullptr, 1, out));
	nsm_enforced_power_limit_record record{0, true, 1};
	EXPECT_EQ(NSM_SW_ERROR_NULL,
		  encode_nsm_enforced_power_limit_changed_event(
		      0, false, &record, 1, nullptr));

	std::vector<nsm_enforced_power_limit_record> tooMany(
	    NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS + 1, record);
	EXPECT_EQ(NSM_SW_ERROR_LENGTH,
		  encode_nsm_enforced_power_limit_changed_event(
		      0, false, tooMany.data(),
		      static_cast<uint16_t>(tooMany.size()), out));
}

TEST(EnforcedPowerLimitChangedEvent, MaxRecordsFitOneByteDataSize)
{
	std::vector<nsm_enforced_power_limit_record> records(
	    NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS,
	    {NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1000});
	auto msg = encodeEvent(records);
	EXPECT_EQ(254, eventOf(msg)->data_size);

	auto d = decode(msg);
	ASSERT_EQ(NSM_SW_SUCCESS, d.rc);
	EXPECT_EQ(NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS, d.count);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeOneRecord)
{
	auto msg = encodeEvent(
	    {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1800000}});
	auto d = decode(msg);
	ASSERT_EQ(NSM_SW_SUCCESS, d.rc);
	EXPECT_EQ(0, d.state);
	ASSERT_EQ(1, d.count);
	EXPECT_EQ(NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER,
		  d.records[0].tag);
	EXPECT_TRUE(d.records[0].valid);
	EXPECT_EQ(1800000u, d.records[0].limit_mw);
}

// The GPU may send more than one record
TEST(EnforcedPowerLimitChangedEvent, DecodeTwoRecordsInOrder)
{
	auto msg = encodeEvent(
	    {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1700000},
	     {NSM_ENFORCED_POWER_LIMIT_TAG_TOTAL_GPU_POWER, true, 2100000}});
	auto d = decode(msg);
	ASSERT_EQ(NSM_SW_SUCCESS, d.rc);
	ASSERT_EQ(2, d.count);
	EXPECT_EQ(NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER,
		  d.records[0].tag);
	EXPECT_EQ(1700000u, d.records[0].limit_mw);
	EXPECT_EQ(NSM_ENFORCED_POWER_LIMIT_TAG_TOTAL_GPU_POWER,
		  d.records[1].tag);
	EXPECT_EQ(2100000u, d.records[1].limit_mw);
}

// Unknown tags and V = 0 are structurally fine: returned for the caller
TEST(EnforcedPowerLimitChangedEvent, DecodeReturnsUnknownTagAndInvalidRecord)
{
	auto msg = encodeEvent({{0x07, true, 5}, {0x00, false, 0}});
	auto d = decode(msg);
	ASSERT_EQ(NSM_SW_SUCCESS, d.rc);
	ASSERT_EQ(2, d.count);
	EXPECT_EQ(0x07, d.records[0].tag);
	EXPECT_TRUE(d.records[0].valid);
	EXPECT_FALSE(d.records[1].valid);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeZeroRecords)
{
	auto msg = encodeEvent({});
	EXPECT_EQ(NSM_ENFORCED_POWER_LIMIT_COUNT_LEN, eventOf(msg)->data_size);
	auto d = decode(msg);
	EXPECT_EQ(NSM_SW_SUCCESS, d.rc);
	EXPECT_EQ(0, d.count);
}

// B = 1 (length in bytes) with Length = 4 is still four data bytes
TEST(EnforcedPowerLimitChangedEvent, DecodeAcceptsByteLengthEncoding)
{
	auto msg = encodeEvent(
	    {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1800000}});
	eventOf(msg)->data[3] = 0x89; // B = 1, Length = 4, V = 1
	auto d = decode(msg);
	ASSERT_EQ(NSM_SW_SUCCESS, d.rc);
	ASSERT_EQ(1, d.count);
	EXPECT_EQ(1800000u, d.records[0].limit_mw);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsNullArguments)
{
	auto msg = encodeEvent({{0, true, 1}});
	const auto *in = reinterpret_cast<const nsm_msg *>(msg.data());
	uint16_t state = 0;
	uint16_t count = 0;
	nsm_enforced_power_limit_record record{};
	EXPECT_EQ(NSM_SW_ERROR_NULL,
		  decode_nsm_enforced_power_limit_changed_event(
		      nullptr, msg.size(), &state, &record, 1, &count));
	EXPECT_EQ(NSM_SW_ERROR_NULL,
		  decode_nsm_enforced_power_limit_changed_event(
		      in, msg.size(), nullptr, &record, 1, &count));
	EXPECT_EQ(NSM_SW_ERROR_NULL,
		  decode_nsm_enforced_power_limit_changed_event(
		      in, msg.size(), &state, nullptr, 1, &count));
	EXPECT_EQ(NSM_SW_ERROR_NULL,
		  decode_nsm_enforced_power_limit_changed_event(
		      in, msg.size(), &state, &record, 1, nullptr));
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsAnotherEvent)
{
	std::vector<uint8_t> msg(sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN);
	ASSERT_EQ(NSM_SW_SUCCESS,
		  encode_nsm_reset_required_event(
		      0, false, reinterpret_cast<nsm_msg *>(msg.data())));
	auto d = decode(msg);
	EXPECT_EQ(NSM_SW_ERROR_DATA, d.rc);
	EXPECT_EQ(0, d.count);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsTruncatedMessage)
{
	auto msg = encodeEvent({{0, true, 1800000}});
	// Data Size says 8, the message carries 7 data bytes
	auto d = decode(msg, msg.size() - 1);
	EXPECT_EQ(NSM_SW_ERROR_LENGTH, d.rc);
	EXPECT_EQ(0, d.count);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsDataShorterThanTheCount)
{
	auto msg = encodeEvent({});
	auto *event = eventOf(msg);
	event->data_size = 1;
	EXPECT_EQ(NSM_SW_ERROR_DATA, decode(msg).rc);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsCountBeyondTheRecords)
{
	auto msg = encodeEvent({{0, true, 1800000}});
	eventOf(msg)->data[0] = 2; // count 2, one record present
	auto d = decode(msg);
	EXPECT_EQ(NSM_SW_ERROR_DATA, d.rc);
	EXPECT_EQ(0, d.count);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsTrailingBytes)
{
	auto msg = encodeEvent({{0, true, 1800000}});
	msg.push_back(0xAA);
	eventOf(msg)->data_size += 1;
	EXPECT_EQ(NSM_SW_ERROR_DATA, decode(msg).rc);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsRecordOfAnotherWidth)
{
	auto msg = encodeEvent({{0, true, 1800000}});
	// Length = 1: a two-byte record, and the event no longer adds up
	eventOf(msg)->data[3] = 0x03;
	EXPECT_EQ(NSM_SW_ERROR_DATA, decode(msg).rc);

	// Length = 3: an eight-byte record, longer than Data Size
	eventOf(msg)->data[3] = 0x07;
	EXPECT_EQ(NSM_SW_ERROR_DATA, decode(msg).rc);
}

TEST(EnforcedPowerLimitChangedEvent, DecodeRejectsMoreRecordsThanTheCaller)
{
	auto msg = encodeEvent({{0, true, 1}, {1, true, 2}});
	auto d = decode(msg, msg.size(), 1);
	EXPECT_EQ(NSM_SW_ERROR_LENGTH, d.rc);
	EXPECT_EQ(0, d.count);
}
