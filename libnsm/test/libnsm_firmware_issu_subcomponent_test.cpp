// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

#include "base.h"
#include "firmware-utils.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

// Codec tests for NSM Type 6 command 0xA, Query ISSU Subcomponent
// Information v1: the request round trip, one page of the paginated
// aggregate response with both digest encodings, and the inputs the
// encoder and the decoder must refuse.

namespace
{

constexpr size_t pageHeaderSize =
    sizeof(nsm_msg_hdr) + sizeof(nsm_common_telemetry_resp);
constexpr size_t recordHeaderSize = 2;
constexpr size_t tokenRecordSize = recordHeaderSize + sizeof(uint32_t);
constexpr uint8_t validBit = 0x01;

// index, digestSize: counts (size_t); narrowed to the wire field widths
// at the assignment
static void fillGroup(nsm_issu_subcomponent_group &group, uint16_t identifier,
		      size_t index, uint8_t capability, uint8_t version,
		      size_t digestSize, bool exactLength, uint8_t seed)
{
	group = {};
	group.identifier = identifier;
	group.identifier_index = static_cast<uint8_t>(index);
	group.issu_capability = capability;
	group.issu_compatibility_version = version;
	group.digest_size = static_cast<uint16_t>(digestSize);
	group.digest_exact_length = exactLength;
	for (size_t i = 0; i < digestSize; ++i) {
		group.digest[i] = static_cast<uint8_t>(seed + i);
	}
}

// Page 1 of the simulated inventory: count 3, one padded (B = 0) and one
// exact (B = 1) 48-byte digest, continuation token 1.
static nsm_issu_subcomponent_info_page firstPage()
{
	nsm_issu_subcomponent_info_page page = {};
	page.has_count = true;
	page.subcomponent_count = 3;
	page.group_count = 2;
	fillGroup(page.groups[0], 0xC001, 0, NSM_ISSU_CAPABLE, 1, 48, false,
		  0x10);
	fillGroup(page.groups[1], 0xC002, 0, NSM_ISSU_NOT_CAPABLE, 1, 48, true,
		  0x40);
	page.sequence_token = 1;
	return page;
}

static std::vector<uint8_t>
encodePage(const nsm_issu_subcomponent_info_page &page)
{
	std::vector<uint8_t> buffer(NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE, 0);
	size_t length = buffer.size();
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
		  NSM_SW_SUCCESS);
	buffer.resize(length);
	return buffer;
}

// initialPage: the page answers sequence token 0
static int decodePage(const std::vector<uint8_t> &buffer, uint8_t &cc,
		      nsm_issu_subcomponent_info_page &page,
		      bool initialPage = true)
{
	uint16_t reasonCode = ERR_NULL;
	return decode_nsm_query_issu_subcomponent_info_resp(
	    reinterpret_cast<const nsm_msg *>(buffer.data()), buffer.size(),
	    initialPage, &cc, &reasonCode, &page);
}

// The page with the Sequence Token record replaced by one of the given
// encoding
static std::vector<uint8_t>
replaceTokenRecord(const std::vector<uint8_t> &original, bool exactLength,
		   const std::vector<uint8_t> &value)
{
	std::vector<uint8_t> buffer(original.begin(),
				    original.end() - tokenRecordSize);
	const size_t offset = buffer.size();
	buffer.resize(offset + 64);
	uint8_t *ptr = buffer.data() + offset;
	uint16_t remaining = 64;
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(
		      &ptr, &remaining, NSM_PAGINATED_AGGREGATE_SEQUENCE_TOKEN,
		      exactLength, value.data(),
		      static_cast<uint16_t>(value.size())),
		  NSM_SW_SUCCESS);
	buffer.resize(static_cast<size_t>(ptr - buffer.data()));
	return buffer;
}

static void setTelemetryCount(std::vector<uint8_t> &buffer, size_t count)
{
	const size_t offset =
	    sizeof(nsm_msg_hdr) +
	    offsetof(nsm_common_telemetry_resp, telemetry_count);
	const uint16_t wireCount = htole16(static_cast<uint16_t>(count));
	std::memcpy(buffer.data() + offset, &wireCount, sizeof(wireCount));
}

} // namespace

TEST(QueryIssuSubcomponentInfo, RequestRoundTrip)
{
	std::array<uint8_t,
		   sizeof(nsm_msg_hdr) +
		       sizeof(nsm_firmware_query_issu_subcomponent_info_req)>
	    buffer{};
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());

	nsm_firmware_issu_subcomponent_info_req request = {};
	request.sequence_token = 0x11223344;
	request.component_classification = 0x000A;
	request.component_identifier = 0xC000;
	request.component_classification_index = 2;

	ASSERT_EQ(encode_nsm_query_issu_subcomponent_info_req(0, &request, msg),
		  NSM_SW_SUCCESS);

	const auto *wire = reinterpret_cast<
	    const nsm_firmware_query_issu_subcomponent_info_req *>(
	    msg->payload);
	EXPECT_EQ(wire->hdr.command,
		  NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION);
	EXPECT_EQ(wire->hdr.data_size,
		  sizeof(nsm_firmware_issu_subcomponent_info_req));
	// Little-endian on the wire: the token's low byte comes first
	EXPECT_EQ(msg->payload[sizeof(nsm_common_req)], 0x44);
	EXPECT_EQ(msg->payload[sizeof(nsm_common_req) + 4], 0x0A);

	nsm_firmware_issu_subcomponent_info_req decoded = {};
	ASSERT_EQ(decode_nsm_query_issu_subcomponent_info_req(
		      msg, buffer.size(), &decoded),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(decoded.sequence_token, request.sequence_token);
	EXPECT_EQ(decoded.component_classification,
		  request.component_classification);
	EXPECT_EQ(decoded.component_identifier, request.component_identifier);
	EXPECT_EQ(decoded.component_classification_index,
		  request.component_classification_index);
}

TEST(QueryIssuSubcomponentInfo, PageRoundTripPaddedAndExactDigests)
{
	const auto page = firstPage();
	const auto buffer = encodePage(page);

	// Count (1) + 2 groups x 6 + token (1)
	const auto *resp = reinterpret_cast<const nsm_common_telemetry_resp *>(
	    buffer.data() + sizeof(nsm_msg_hdr));
	EXPECT_EQ(resp->command, NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION);
	EXPECT_EQ(resp->completion_code, NSM_SUCCESS);
	EXPECT_EQ(le16toh(resp->telemetry_count), 14);
	// Padded digest costs 64 data bytes, the exact one 48
	EXPECT_EQ(buffer.size(), pageHeaderSize + 3 + 2 * (4 + 3 + 3 + 3 + 4) +
				     (2 + 64) + (2 + 48) + tokenRecordSize);

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	ASSERT_EQ(decodePage(buffer, cc, decoded), NSM_SW_SUCCESS);
	EXPECT_EQ(cc, NSM_SUCCESS);
	EXPECT_TRUE(decoded.has_count);
	EXPECT_EQ(decoded.subcomponent_count, 3);
	ASSERT_EQ(decoded.group_count, 2);
	EXPECT_EQ(decoded.sequence_token, 1u);

	const auto &padded = decoded.groups[0];
	EXPECT_EQ(padded.identifier, 0xC001);
	EXPECT_EQ(padded.identifier_index, 0);
	EXPECT_EQ(padded.issu_capability, NSM_ISSU_CAPABLE);
	EXPECT_EQ(padded.issu_compatibility_version, 1);
	EXPECT_EQ(padded.digest_size, 48);
	EXPECT_EQ(padded.digest_field_length, 64);
	EXPECT_FALSE(padded.digest_exact_length);
	EXPECT_EQ(std::memcmp(padded.digest, page.groups[0].digest, 48), 0);

	const auto &exact = decoded.groups[1];
	EXPECT_EQ(exact.identifier, 0xC002);
	EXPECT_EQ(exact.issu_capability, NSM_ISSU_NOT_CAPABLE);
	EXPECT_EQ(exact.digest_size, 48);
	EXPECT_EQ(exact.digest_field_length, 48);
	EXPECT_TRUE(exact.digest_exact_length);
	EXPECT_EQ(std::memcmp(exact.digest, page.groups[1].digest, 48), 0);
}

TEST(QueryIssuSubcomponentInfo, FinalPageWithoutCount)
{
	nsm_issu_subcomponent_info_page page = {};
	page.group_count = 1;
	fillGroup(page.groups[0], 0xC001, 1, NSM_ISSU_CAPABLE, 2, 32, false,
		  0x70);
	page.sequence_token = 0;
	const auto buffer = encodePage(page);

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	ASSERT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_SUCCESS);
	EXPECT_FALSE(decoded.has_count);
	ASSERT_EQ(decoded.group_count, 1);
	EXPECT_EQ(decoded.groups[0].identifier_index, 1);
	EXPECT_EQ(decoded.groups[0].digest_field_length, 32);
	EXPECT_EQ(decoded.sequence_token, 0u);
}

TEST(QueryIssuSubcomponentInfo, EncodeRejectsBufferSmallerThanHeader)
{
	constexpr uint8_t sentinel = 0xA5;
	std::array<uint8_t, 64> buffer;
	buffer.fill(sentinel);
	size_t length = sizeof(nsm_msg_hdr) - 1;
	const auto page = firstPage();

	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page,
		      reinterpret_cast<nsm_msg *>(buffer.data()), &length),
		  NSM_SW_ERROR_LENGTH);
	// Nothing may be written before the capacity check passes
	for (const auto byte : buffer) {
		EXPECT_EQ(byte, sentinel);
	}
	EXPECT_EQ(length, sizeof(nsm_msg_hdr) - 1);
}

TEST(QueryIssuSubcomponentInfo, EncodeRejectsTooManyGroups)
{
	nsm_issu_subcomponent_info_page page = {};
	page.group_count = NSM_ISSU_SUBCOMPONENT_MAX_GROUPS_PER_PAGE + 1;
	std::array<uint8_t, NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE> buffer{};
	size_t length = buffer.size();

	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page,
		      reinterpret_cast<nsm_msg *>(buffer.data()), &length),
		  NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, MaximumGroupsOfTheSmallestSizeFitOnePage)
{
	// The smallest group is 19 bytes (B = 1, empty digest): 53 of them
	// and the token fill 9 + 53 * 19 + 6 = 1022 bytes of the 1 KiB page
	nsm_issu_subcomponent_info_page page = {};
	page.group_count = NSM_ISSU_SUBCOMPONENT_MAX_GROUPS_PER_PAGE;
	ASSERT_EQ(page.group_count, 53);
	for (uint8_t i = 0; i < page.group_count; ++i) {
		fillGroup(page.groups[i], 0xC001, i, NSM_ISSU_CAPABLE, 1, 0,
			  true, 0x10);
	}
	const auto buffer = encodePage(page);
	EXPECT_EQ(buffer.size(),
		  pageHeaderSize + 53 * (4 + 3 + 3 + 3 + 4 + recordHeaderSize) +
		      tokenRecordSize);
	EXPECT_LE(buffer.size(), size_t{NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE});

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	ASSERT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_SUCCESS);
	ASSERT_EQ(decoded.group_count, 53);
	EXPECT_EQ(decoded.groups[52].identifier_index, 52);
	EXPECT_EQ(decoded.groups[52].digest_size, 0);
	EXPECT_TRUE(decoded.groups[52].digest_exact_length);

	// A 54th group of the smallest size is one more than a page of
	// any length may carry
	std::vector<uint8_t> oversize(buffer.begin(),
				      buffer.end() - tokenRecordSize);
	const size_t groupSize = 4 + 3 + 3 + 3 + 4 + recordHeaderSize;
	oversize.insert(oversize.end(), buffer.begin() + pageHeaderSize,
			buffer.begin() + pageHeaderSize + groupSize);
	oversize.insert(oversize.end(), buffer.end() - tokenRecordSize,
			buffer.end());
	setTelemetryCount(oversize, 54 * 6 + 1);
	EXPECT_EQ(decodePage(oversize, cc, decoded, false),
		  NSM_SW_ERROR_LENGTH);
}

TEST(QueryIssuSubcomponentInfo, DecodeChecksExactDigestLengthAgainstSize)
{
	// One group with a 48-byte digest encoded with B = 1
	nsm_issu_subcomponent_info_page page = {};
	page.group_count = 1;
	fillGroup(page.groups[0], 0xC001, 0, NSM_ISSU_CAPABLE, 1, 48, true,
		  0x10);
	auto buffer = encodePage(page);

	// Equal Length and Digest Size are accepted
	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	ASSERT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_SUCCESS);
	ASSERT_EQ(decoded.group_count, 1);
	EXPECT_EQ(decoded.groups[0].digest_size, 48);
	EXPECT_EQ(decoded.groups[0].digest_field_length, 48);
	EXPECT_TRUE(decoded.groups[0].digest_exact_length);

	// Digest Size (tag 6) is the 2 data bytes in front of the digest
	// record: identifier 4, index 3, capability 3, version 3 bytes
	const size_t sizeData =
	    pageHeaderSize + 4 + 3 + 3 + 3 + recordHeaderSize;
	ASSERT_EQ(buffer[sizeData], 48);
	// Length 48 with Digest Size 47: B = 1 allows no padding
	buffer[sizeData] = 47;
	EXPECT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_ERROR_DATA);
	// Digest Size beyond the Length stays rejected
	buffer[sizeData] = 49;
	EXPECT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_ERROR_DATA);

	// The same mismatch with B = 0 is padding and stays accepted
	fillGroup(page.groups[0], 0xC001, 0, NSM_ISSU_CAPABLE, 1, 48, false,
		  0x10);
	buffer = encodePage(page);
	ASSERT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_SUCCESS);
	EXPECT_EQ(decoded.groups[0].digest_size, 48);
	EXPECT_EQ(decoded.groups[0].digest_field_length, 64);
	EXPECT_FALSE(decoded.groups[0].digest_exact_length);

	// An empty digest with B = 1 is Length 0 and Digest Size 0
	fillGroup(page.groups[0], 0xC001, 0, NSM_ISSU_CAPABLE, 1, 0, true,
		  0x10);
	buffer = encodePage(page);
	ASSERT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_SUCCESS);
	EXPECT_EQ(decoded.groups[0].digest_size, 0);
	EXPECT_EQ(decoded.groups[0].digest_field_length, 0);
	EXPECT_TRUE(decoded.groups[0].digest_exact_length);
}

TEST(QueryIssuSubcomponentInfo, EncodeRejectsOversizeDigest)
{
	nsm_issu_subcomponent_info_page page = {};
	page.group_count = 1;
	// B = 0: a 64-byte digest is a power of two already (B = 1 would
	// not hold it, its 6-bit Length ends at 63)
	fillGroup(page.groups[0], 0xC001, 0, NSM_ISSU_CAPABLE, 1,
		  NSM_ISSU_SUBCOMPONENT_DIGEST_MAX_SIZE, false, 0x10);
	// One byte more than the digest buffer of the group holds
	page.groups[0].digest_size = NSM_ISSU_SUBCOMPONENT_DIGEST_MAX_SIZE + 1;
	std::array<uint8_t, NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE> buffer{};
	size_t length = buffer.size();

	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page,
		      reinterpret_cast<nsm_msg *>(buffer.data()), &length),
		  NSM_SW_ERROR_DATA);

	// The largest digest the record holds is still accepted
	page.groups[0].digest_size = NSM_ISSU_SUBCOMPONENT_DIGEST_MAX_SIZE;
	length = buffer.size();
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page,
		      reinterpret_cast<nsm_msg *>(buffer.data()), &length),
		  NSM_SW_SUCCESS);
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsInvalidTokenRecord)
{
	auto buffer = encodePage(firstPage());
	// The Sequence Token record is the last one; clear its V bit
	uint8_t &flags = buffer[buffer.size() - tokenRecordSize + 1];
	ASSERT_EQ(flags & validBit, validBit);
	flags = static_cast<uint8_t>(flags & ~validBit);

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsTokenRecordOfAnotherEncoding)
{
	const auto original = encodePage(firstPage());
	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};

	// B = 1 with the four token bytes
	auto buffer = replaceTokenRecord(original, true, {1, 0, 0, 0});
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_DATA);
	// B = 0 with eight bytes
	buffer = replaceTokenRecord(original, false, {1, 0, 0, 0, 0, 0, 0, 0});
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_DATA);
	// B = 0 with four bytes is the record the encoder writes
	buffer = replaceTokenRecord(original, false, {1, 0, 0, 0});
	EXPECT_EQ(buffer, original);
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_SUCCESS);
}

TEST(QueryIssuSubcomponentInfo, CountBelongsToTheInitialPageOnly)
{
	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};

	// A page with the count answers token 0 only
	auto buffer = encodePage(firstPage());
	EXPECT_EQ(decodePage(buffer, cc, decoded, true), NSM_SW_SUCCESS);
	EXPECT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_ERROR_DATA);

	// A page without the count is a continuation page only
	auto page = firstPage();
	page.has_count = false;
	buffer = encodePage(page);
	EXPECT_EQ(decodePage(buffer, cc, decoded, false), NSM_SW_SUCCESS);
	EXPECT_EQ(decodePage(buffer, cc, decoded, true), NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, DecodeAcceptsMetadataBeforeTheCount)
{
	const auto original = encodePage(firstPage());

	// A UUID metadata record (tag 0xFE, 16 bytes) leads the page
	std::array<uint8_t, 32> record{};
	uint8_t *ptr = record.data();
	uint16_t remaining = record.size();
	const std::array<uint8_t, 16> uuid{};
	ASSERT_EQ(encode_nsm_paginated_aggregate_tag(
		      &ptr, &remaining, NSM_PAGINATED_AGGREGATE_UUID, false,
		      uuid.data(), uuid.size()),
		  NSM_SW_SUCCESS);
	std::vector<uint8_t> buffer(original.begin(),
				    original.begin() + pageHeaderSize);
	buffer.insert(buffer.end(), record.data(), ptr);
	buffer.insert(buffer.end(), original.begin() + pageHeaderSize,
		      original.end());
	setTelemetryCount(buffer, 14 + 1);

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	ASSERT_EQ(decodePage(buffer, cc, decoded), NSM_SW_SUCCESS);
	EXPECT_TRUE(decoded.has_count);
	EXPECT_EQ(decoded.subcomponent_count, 3);
	EXPECT_EQ(decoded.group_count, 2);

	// The count behind a group is still not the first data record
	auto page = firstPage();
	page.has_count = false;
	const auto groups = encodePage(page);
	buffer.assign(groups.begin(), groups.end() - tokenRecordSize);
	buffer.insert(buffer.end(), original.begin() + pageHeaderSize,
		      original.begin() + pageHeaderSize + 3);
	buffer.insert(buffer.end(), groups.end() - tokenRecordSize,
		      groups.end());
	setTelemetryCount(buffer, 14);
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsUnknownCapability)
{
	auto page = firstPage();
	page.groups[1].issu_capability = NSM_ISSU_CAPABLE + 1;
	const auto buffer = encodePage(page);

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsBytesAfterTheToken)
{
	auto buffer = encodePage(firstPage());
	// The Sequence Token record ends the page: anything behind it is
	// not a record the telemetry count covers
	buffer.push_back(0x00);

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, EncodeKeepsThePageWithinOneKibibyte)
{
	// 16 groups with 64-byte digests need more than 1 KiB. With spare
	// capacity behind the page limit the encoder still refuses them
	// instead of producing an oversize page
	nsm_issu_subcomponent_info_page page = {};
	page.has_count = true;
	page.subcomponent_count = 16;
	page.group_count = 16;
	for (uint8_t i = 0; i < page.group_count; ++i) {
		fillGroup(page.groups[i], 0xC001, i, NSM_ISSU_CAPABLE, 1, 64,
			  false, 0x10);
	}
	std::vector<uint8_t> buffer(2 * NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE,
				    0);
	size_t length = buffer.size();
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
		  NSM_SW_ERROR_LENGTH);

	// What fits is encoded, and never beyond the limit
	page.subcomponent_count = 10;
	page.group_count = 10;
	length = buffer.size();
	ASSERT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
		  NSM_SW_SUCCESS);
	EXPECT_LE(length, size_t{NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE});
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsTagOrderViolation)
{
	auto buffer = encodePage(firstPage());
	// Records: count (3 bytes), identifier (4 bytes), then the index
	// record whose tag is replaced by the capability tag
	const size_t indexTag = pageHeaderSize + 3 + 4;
	ASSERT_EQ(buffer[indexTag], NSM_ISSU_SUBCOMPONENT_IDENTIFIER_INDEX);
	buffer[indexTag] = NSM_ISSU_SUBCOMPONENT_ISSU_CAPABILITY;

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, DecodeSkipsUnknownTag)
{
	const auto original = encodePage(firstPage());

	// Insert an unknown record (tag 0x80, B = 1, 3 bytes) and a UUID
	// metadata record (tag 0xFE, 16 bytes) in front of the token record
	std::vector<uint8_t> buffer(original.begin(),
				    original.end() - tokenRecordSize);
	buffer.resize(buffer.size() + 64);
	uint8_t *ptr = buffer.data() + original.size() - tokenRecordSize;
	uint16_t remaining = 64;
	const std::array<uint8_t, 3> unknown{0xDE, 0xAD, 0xBE};
	ASSERT_EQ(encode_nsm_paginated_aggregate_tag(&ptr, &remaining, 0x80,
						     true, unknown.data(),
						     unknown.size()),
		  NSM_SW_SUCCESS);
	const std::array<uint8_t, 16> uuid{};
	ASSERT_EQ(encode_nsm_paginated_aggregate_tag(
		      &ptr, &remaining, NSM_PAGINATED_AGGREGATE_UUID, false,
		      uuid.data(), uuid.size()),
		  NSM_SW_SUCCESS);
	std::memcpy(ptr, original.data() + original.size() - tokenRecordSize,
		    tokenRecordSize);
	ptr += tokenRecordSize;
	buffer.resize(static_cast<size_t>(ptr - buffer.data()));
	setTelemetryCount(buffer, 14 + 2);

	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	ASSERT_EQ(decodePage(buffer, cc, decoded), NSM_SW_SUCCESS);
	EXPECT_EQ(decoded.group_count, 2);
	EXPECT_EQ(decoded.sequence_token, 1u);
}

TEST(QueryIssuSubcomponentInfo, DecodeReportsNonSuccessCompletionCode)
{
	std::array<uint8_t, NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE> buffer{};
	size_t length = buffer.size();
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	ASSERT_EQ(
	    encode_nsm_query_issu_subcomponent_info_resp(
		0, NSM_ERR_NOT_READY, ERR_NOT_SUPPORTED, nullptr, msg, &length),
	    NSM_SW_SUCCESS);

	uint8_t cc = NSM_SUCCESS;
	uint16_t reasonCode = ERR_NULL;
	nsm_issu_subcomponent_info_page decoded = {};
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_resp(
		      msg, length, true, &cc, &reasonCode, &decoded),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(cc, NSM_ERR_NOT_READY);
	EXPECT_EQ(reasonCode, ERR_NOT_SUPPORTED);
}

// The paginated aggregate record codec and the argument checks of the
// command 0xA request and response codecs.

namespace
{

// One record of a hand-built page
struct RawRecord {
	uint8_t tag;
	bool exactLength;
	std::vector<uint8_t> data;
	bool valid = true;
};

RawRecord countRecord(uint8_t count)
{
	return {NSM_ISSU_SUBCOMPONENT_COUNT, false, {count}};
}

RawRecord tokenRecord(uint8_t token)
{
	return {
	    NSM_PAGINATED_AGGREGATE_SEQUENCE_TOKEN, false, {token, 0, 0, 0}};
}

// The six records of one group with a 4-byte digest of exact length
std::vector<RawRecord> groupRecords()
{
	return {
	    {NSM_ISSU_SUBCOMPONENT_IDENTIFIER, false, {0x01, 0xC0}},
	    {NSM_ISSU_SUBCOMPONENT_IDENTIFIER_INDEX, false, {3}},
	    {NSM_ISSU_SUBCOMPONENT_ISSU_CAPABILITY, false, {1}},
	    {NSM_ISSU_SUBCOMPONENT_ISSU_COMPATIBILITY_VERSION, false, {9}},
	    {NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST_SIZE, false, {4, 0}},
	    {NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST,
	     true,
	     {0xAA, 0xBB, 0xCC, 0xDD}}};
}

// Count, one group, final token: positions 0, 1 to 6 and 7
std::vector<RawRecord> validRecords()
{
	std::vector<RawRecord> records{countRecord(1)};
	const auto group = groupRecords();
	records.insert(records.end(), group.begin(), group.end());
	records.push_back(tokenRecord(0));
	return records;
}

// A success response carrying the records as they are given, with the
// telemetry count set to their number
std::vector<uint8_t> rawPage(const std::vector<RawRecord> &records)
{
	const auto empty = encodePage(nsm_issu_subcomponent_info_page{});
	std::vector<uint8_t> buffer(empty.begin(),
				    empty.begin() + pageHeaderSize);
	for (const auto &record : records) {
		const size_t offset = buffer.size();
		const size_t size = recordHeaderSize + record.data.size();
		buffer.resize(offset + size);
		uint8_t *ptr = buffer.data() + offset;
		uint16_t remaining = static_cast<uint16_t>(size);
		EXPECT_EQ(encode_nsm_paginated_aggregate_tag(
			      &ptr, &remaining, record.tag, record.exactLength,
			      record.data.data(),
			      static_cast<uint16_t>(record.data.size())),
			  NSM_SW_SUCCESS);
		if (!record.valid) {
			buffer[offset + 1] = static_cast<uint8_t>(
			    buffer[offset + 1] & ~validBit);
		}
	}
	setTelemetryCount(buffer, records.size());
	return buffer;
}

int decodeRecords(const std::vector<RawRecord> &records,
		  bool initialPage = true)
{
	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	return decodePage(rawPage(records), cc, decoded, initialPage);
}

} // namespace

TEST(PaginatedAggregateTag, DecodeRejectsNullArguments)
{
	std::array<uint8_t, 8> record{0x42, validBit, 0x77};
	uint8_t *buffer = record.data();
	uint8_t *nullBuffer = nullptr;
	uint16_t size = record.size();
	uint8_t tag = 0, valid = 0, byteLength = 0;
	uint8_t *data = nullptr;
	uint16_t dataLength = 0;

	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(nullptr, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&nullBuffer, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, nullptr, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, nullptr,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     nullptr, &byteLength,
						     &data, &dataLength),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, nullptr, &data,
						     &dataLength),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength,
						     nullptr, &dataLength),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength, &data,
						     nullptr),
		  NSM_SW_ERROR_NULL);
	// A refused call consumes nothing
	EXPECT_EQ(buffer, record.data());
	EXPECT_EQ(size, record.size());

	// The same record with every argument present: compact length 2^0
	ASSERT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(tag, 0x42);
	EXPECT_EQ(valid, 1);
	EXPECT_EQ(byteLength, 0);
	EXPECT_EQ(dataLength, 1);
	EXPECT_EQ(data, record.data() + recordHeaderSize);
	EXPECT_EQ(data[0], 0x77);
	EXPECT_EQ(buffer, record.data() + 3);
	EXPECT_EQ(size, record.size() - 3);
}

TEST(PaginatedAggregateTag, DecodeChecksLengthsAgainstTheBuffer)
{
	// Compact length 2^10 = 1024 bytes is the largest: V = 1, Length = 10
	std::vector<uint8_t> record(recordHeaderSize + 1024, 0x5A);
	record[0] = 0x80;
	record[1] = static_cast<uint8_t>(validBit | (10 << 1));
	uint8_t tag = 0, valid = 0, byteLength = 0xFF;
	uint8_t *data = nullptr;
	uint16_t dataLength = 0;

	// Less than the two header bytes
	uint8_t *buffer = record.data();
	uint16_t size = recordHeaderSize - 1;
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_ERROR_LENGTH);

	// One data byte short
	size = static_cast<uint16_t>(record.size() - 1);
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_ERROR_LENGTH);
	EXPECT_EQ(buffer, record.data());

	// Exactly the record
	size = static_cast<uint16_t>(record.size());
	ASSERT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(tag, 0x80);
	EXPECT_EQ(byteLength, 0);
	EXPECT_EQ(dataLength, 1024);
	EXPECT_EQ(buffer, record.data() + record.size());
	EXPECT_EQ(size, 0);

	// Compact length 2^11 is beyond a page
	record[1] = static_cast<uint8_t>(validBit | (11 << 1));
	buffer = record.data();
	size = static_cast<uint16_t>(record.size());
	EXPECT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_ERROR_DATA);

	// The same length field with B = 1 is 11 bytes
	record[1] = static_cast<uint8_t>(0x80 | validBit | (11 << 1));
	ASSERT_EQ(decode_nsm_paginated_aggregate_tag(&buffer, &size, &tag,
						     &valid, &byteLength, &data,
						     &dataLength),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(byteLength, 1);
	EXPECT_EQ(dataLength, 11);
	EXPECT_EQ(size, record.size() - recordHeaderSize - 11);
}

TEST(PaginatedAggregateTag, EncodeRejectsNullArguments)
{
	std::array<uint8_t, 16> record{};
	uint8_t *buffer = record.data();
	uint8_t *nullBuffer = nullptr;
	uint16_t size = record.size();
	const uint8_t value = 0x33;

	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(nullptr, &size, 1, false,
						     &value, 1),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&nullBuffer, &size, 1,
						     false, &value, 1),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, nullptr, 1, false,
						     &value, 1),
		  NSM_SW_ERROR_NULL);
	// Data may be absent only when there is none to copy
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 1, true,
						     nullptr, 1),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(buffer, record.data());
	EXPECT_EQ(size, record.size());

	ASSERT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 7, true,
						     nullptr, 0),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(record[0], 7);
	// B = 1, Length = 0, V = 1
	EXPECT_EQ(record[1], 0x80 | validBit);
	EXPECT_EQ(buffer, record.data() + recordHeaderSize);
	EXPECT_EQ(size, record.size() - recordHeaderSize);
}

TEST(PaginatedAggregateTag, EncodeChecksTheLengthOfEachEncoding)
{
	std::vector<uint8_t> record(recordHeaderSize + 1024, 0);
	const std::vector<uint8_t> value(2048, 0x6C);
	uint8_t *buffer = record.data();
	uint16_t size = static_cast<uint16_t>(record.size());

	// B = 1: the 6-bit field holds at most 63
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 1, true,
						     value.data(), 64),
		  NSM_SW_ERROR_DATA);
	// B = 0: a power of two from 1 to 1024
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 1, false,
						     value.data(), 0),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 1, false,
						     value.data(), 3),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 1, false,
						     value.data(), 2048),
		  NSM_SW_ERROR_DATA);
	// A record larger than the space left
	size = recordHeaderSize + 3;
	EXPECT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 1, false,
						     value.data(), 4),
		  NSM_SW_ERROR_LENGTH);
	EXPECT_EQ(buffer, record.data());
	EXPECT_EQ(size, recordHeaderSize + 3);

	// The largest record of each encoding
	size = static_cast<uint16_t>(record.size());
	ASSERT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 0x21, true,
						     value.data(), 63),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(record[0], 0x21);
	EXPECT_EQ(record[1], 0x80 | (63 << 1) | validBit);
	EXPECT_EQ(record[recordHeaderSize + 62], 0x6C);
	EXPECT_EQ(buffer, record.data() + recordHeaderSize + 63);

	buffer = record.data();
	size = static_cast<uint16_t>(record.size());
	ASSERT_EQ(encode_nsm_paginated_aggregate_tag(&buffer, &size, 0x22,
						     false, value.data(), 1024),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(record[0], 0x22);
	EXPECT_EQ(record[1], (10 << 1) | validBit);
	EXPECT_EQ(record.back(), 0x6C);
	EXPECT_EQ(size, 0);
}

TEST(QueryIssuSubcomponentInfo, RequestCodecRejectsBadArguments)
{
	std::array<uint8_t,
		   sizeof(nsm_msg_hdr) +
		       sizeof(nsm_firmware_query_issu_subcomponent_info_req)>
	    buffer{};
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	nsm_firmware_issu_subcomponent_info_req request = {};
	request.component_classification = 0x000A;

	EXPECT_EQ(
	    encode_nsm_query_issu_subcomponent_info_req(0, &request, nullptr),
	    NSM_SW_ERROR_NULL);
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_req(0, nullptr, msg),
		  NSM_SW_ERROR_NULL);
	// The instance identifier is a 5-bit field
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_req(
		      NSM_INSTANCE_MAX + 1, &request, msg),
		  NSM_SW_ERROR_DATA);
	ASSERT_EQ(encode_nsm_query_issu_subcomponent_info_req(NSM_INSTANCE_MAX,
							      &request, msg),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(msg->hdr.instance_id, NSM_INSTANCE_MAX);

	nsm_firmware_issu_subcomponent_info_req decoded = {};
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_req(
		      nullptr, buffer.size(), &decoded),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_req(
		      msg, buffer.size(), nullptr),
		  NSM_SW_ERROR_NULL);
	// One byte short of the request
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_req(
		      msg, buffer.size() - 1, &decoded),
		  NSM_SW_ERROR_LENGTH);
	// A data size below the request fields
	auto *wire =
	    reinterpret_cast<nsm_firmware_query_issu_subcomponent_info_req *>(
		msg->payload);
	wire->hdr.data_size =
	    sizeof(nsm_firmware_issu_subcomponent_info_req) - 1;
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_req(
		      msg, buffer.size(), &decoded),
		  NSM_SW_ERROR_DATA);
	wire->hdr.data_size = sizeof(nsm_firmware_issu_subcomponent_info_req);
	ASSERT_EQ(decode_nsm_query_issu_subcomponent_info_req(
		      msg, buffer.size(), &decoded),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(decoded.component_classification, 0x000A);
}

TEST(QueryIssuSubcomponentInfo, EncodeRejectsBadArguments)
{
	std::array<uint8_t, NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE> buffer{};
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	const auto page = firstPage();
	size_t length = buffer.size();

	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, nullptr, &length),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, msg, nullptr),
		  NSM_SW_ERROR_NULL);
	// A success response needs its page
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, nullptr, msg, &length),
		  NSM_SW_ERROR_NULL);
	// The instance identifier is a 5-bit field
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      NSM_INSTANCE_MAX + 1, NSM_SUCCESS, ERR_NULL, &page, msg,
		      &length),
		  NSM_SW_ERROR_DATA);

	// An error response is the header, completion code and reason code
	const size_t errorSize =
	    sizeof(nsm_msg_hdr) + sizeof(nsm_common_non_success_resp);
	length = errorSize - 1;
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_ERR_INVALID_DATA, ERR_NOT_SUPPORTED, nullptr, msg,
		      &length),
		  NSM_SW_ERROR_LENGTH);
	length = errorSize;
	ASSERT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_ERR_INVALID_DATA, ERR_NOT_SUPPORTED, nullptr, msg,
		      &length),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(length, errorSize);
	const auto *error =
	    reinterpret_cast<const nsm_common_non_success_resp *>(msg->payload);
	EXPECT_EQ(error->command, NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION);
	EXPECT_EQ(error->completion_code, NSM_ERR_INVALID_DATA);
	EXPECT_EQ(le16toh(error->reason_code), ERR_NOT_SUPPORTED);

	// A success response needs room for the telemetry header, and its
	// record area is counted in 16 bits
	length = pageHeaderSize - 1;
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
		  NSM_SW_ERROR_LENGTH);
	length = pageHeaderSize + UINT16_MAX + 1;
	EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
		  NSM_SW_ERROR_LENGTH);
}

TEST(QueryIssuSubcomponentInfo, EncodeNeedsRoomForEveryRecord)
{
	// Count, one group with an exact 4-byte digest, token
	nsm_issu_subcomponent_info_page page = {};
	page.has_count = true;
	page.subcomponent_count = 1;
	page.group_count = 1;
	fillGroup(page.groups[0], 0xC001, 0, NSM_ISSU_CAPABLE, 1, 4, true,
		  0x10);
	const auto encoded = encodePage(page);
	ASSERT_EQ(encoded.size(), pageHeaderSize + 3 + 4 + 3 + 3 + 3 + 4 +
				      (recordHeaderSize + 4) + tokenRecordSize);

	// Every capacity that cuts a record is refused, whichever record it
	// cuts
	std::vector<uint8_t> buffer(encoded.size(), 0);
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	for (size_t capacity = pageHeaderSize; capacity < encoded.size();
	     ++capacity) {
		size_t length = capacity;
		EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
			      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
			  NSM_SW_ERROR_LENGTH)
		    << capacity;
		EXPECT_EQ(length, capacity);
	}

	// The exact capacity yields the same page
	size_t length = encoded.size();
	ASSERT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
		      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(length, encoded.size());
	EXPECT_EQ(buffer, encoded);

	// The same sweep with a padded digest (3 bytes in a 4-byte field)
	fillGroup(page.groups[0], 0xC001, 0, NSM_ISSU_CAPABLE, 1, 3, false,
		  0x10);
	const auto padded = encodePage(page);
	ASSERT_EQ(padded.size(), encoded.size());
	for (size_t capacity = pageHeaderSize; capacity < padded.size();
	     ++capacity) {
		size_t length = capacity;
		EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
			      0, NSM_SUCCESS, ERR_NULL, &page, msg, &length),
			  NSM_SW_ERROR_LENGTH)
		    << capacity;
	}
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsBadArguments)
{
	const auto buffer = encodePage(firstPage());
	const auto *msg = reinterpret_cast<const nsm_msg *>(buffer.data());
	uint8_t cc = NSM_ERROR;
	uint16_t reasonCode = ERR_NULL;
	nsm_issu_subcomponent_info_page decoded = {};

	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_resp(
		      nullptr, buffer.size(), true, &cc, &reasonCode, &decoded),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_resp(
		      msg, buffer.size(), true, nullptr, &reasonCode, &decoded),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_resp(
		      msg, buffer.size(), true, &cc, nullptr, &decoded),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_resp(
		      msg, buffer.size(), true, &cc, &reasonCode, nullptr),
		  NSM_SW_ERROR_NULL);

	// Too short for a completion code
	EXPECT_EQ(
	    decode_nsm_query_issu_subcomponent_info_resp(
		msg, sizeof(nsm_msg_hdr) + 1, true, &cc, &reasonCode, &decoded),
	    NSM_SW_ERROR_LENGTH);
	// A success completion code without the telemetry count
	EXPECT_EQ(
	    decode_nsm_query_issu_subcomponent_info_resp(
		msg, pageHeaderSize - 1, true, &cc, &reasonCode, &decoded),
	    NSM_SW_ERROR_LENGTH);
	EXPECT_EQ(cc, NSM_SUCCESS);

	// A record area beyond what 16 bits count
	std::vector<uint8_t> oversize(pageHeaderSize + UINT16_MAX + 1, 0);
	std::copy(buffer.begin(), buffer.end(), oversize.begin());
	EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_resp(
		      reinterpret_cast<const nsm_msg *>(oversize.data()),
		      oversize.size(), true, &cc, &reasonCode, &decoded),
		  NSM_SW_ERROR_LENGTH);
}

TEST(QueryIssuSubcomponentInfo, DecodeAcceptsHandBuiltPage)
{
	// The page the rejection tests below derive their inputs from
	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	ASSERT_EQ(decodePage(rawPage(validRecords()), cc, decoded),
		  NSM_SW_SUCCESS);
	EXPECT_EQ(cc, NSM_SUCCESS);
	EXPECT_TRUE(decoded.has_count);
	EXPECT_EQ(decoded.subcomponent_count, 1);
	ASSERT_EQ(decoded.group_count, 1);
	EXPECT_EQ(decoded.groups[0].identifier, 0xC001);
	EXPECT_EQ(decoded.groups[0].identifier_index, 3);
	EXPECT_EQ(decoded.groups[0].issu_capability, NSM_ISSU_CAPABLE);
	EXPECT_EQ(decoded.groups[0].issu_compatibility_version, 9);
	EXPECT_EQ(decoded.groups[0].digest_size, 4);
	EXPECT_EQ(decoded.groups[0].digest[3], 0xDD);
	EXPECT_EQ(decoded.sequence_token, 0u);
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsRecordCutByThePageEnd)
{
	auto buffer = rawPage(validRecords());
	buffer.pop_back();
	uint8_t cc = NSM_ERROR;
	nsm_issu_subcomponent_info_page decoded = {};
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_LENGTH);

	// A telemetry count of one record more than the page carries
	buffer = rawPage({countRecord(0), RawRecord{0x80, true, {0x01}}});
	setTelemetryCount(buffer, 3);
	EXPECT_EQ(decodePage(buffer, cc, decoded), NSM_SW_ERROR_LENGTH);
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsInvalidOrShortRecords)
{
	// Each data record with its V bit clear
	for (size_t position = 0; position + 1 < validRecords().size();
	     ++position) {
		auto records = validRecords();
		records[position].valid = false;
		EXPECT_EQ(decodeRecords(records), NSM_SW_ERROR_DATA)
		    << position;
	}

	// Each data record without the bytes of its value: an empty B = 1
	// record for the one-byte values, one byte for the two-byte values.
	// The digest is left out: an empty digest is a valid one.
	for (size_t position = 0; position + 2 < validRecords().size();
	     ++position) {
		auto records = validRecords();
		const bool twoBytes = records[position].data.size() == 2;
		records[position].exactLength = true;
		records[position].data.assign(twoBytes ? 1 : 0, 0x01);
		EXPECT_EQ(decodeRecords(records), NSM_SW_ERROR_DATA)
		    << position;
	}
}

TEST(QueryIssuSubcomponentInfo, DecodeRejectsGroupStructureViolations)
{
	const auto group = groupRecords();

	// A second identifier while the group of the first is open
	auto records = validRecords();
	records.insert(records.begin() + 2, group[0]);
	EXPECT_EQ(decodeRecords(records), NSM_SW_ERROR_DATA);

	// A group member with no identifier in front of it
	EXPECT_EQ(decodeRecords({countRecord(1), group[1], tokenRecord(0)}),
		  NSM_SW_ERROR_DATA);

	// A digest size above the 64 bytes a group holds, in a field that
	// is large enough for it
	records = validRecords();
	records[5].data = {100, 0};
	records[6] = {NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST, false,
		      std::vector<uint8_t>(128, 0xEE)};
	EXPECT_EQ(decodeRecords(records), NSM_SW_ERROR_DATA);
	// 64 bytes in the same field are accepted
	records[5].data = {64, 0};
	EXPECT_EQ(decodeRecords(records), NSM_SW_SUCCESS);

	// A page that ends inside a group, with and without a token
	EXPECT_EQ(
	    decodeRecords({countRecord(1), group[0], group[1], tokenRecord(0)}),
	    NSM_SW_ERROR_DATA);
	EXPECT_EQ(decodeRecords({countRecord(1), group[0], group[1]}),
		  NSM_SW_ERROR_DATA);
}

TEST(QueryIssuSubcomponentInfo, DecodeRequiresTheTokenAsLastRecord)
{
	// No token at all
	auto records = validRecords();
	records.pop_back();
	EXPECT_EQ(decodeRecords(records), NSM_SW_ERROR_DATA);

	// A record of an unknown tag behind the token
	records = validRecords();
	records.push_back({0x80, true, {0x01}});
	EXPECT_EQ(decodeRecords(records), NSM_SW_ERROR_DATA);

	// The same record in front of the token is skipped
	records = validRecords();
	records.insert(records.end() - 1, RawRecord{0x80, true, {0x01}});
	EXPECT_EQ(decodeRecords(records), NSM_SW_SUCCESS);

	// A continuation page of the token alone
	EXPECT_EQ(decodeRecords({tokenRecord(0)}, false), NSM_SW_SUCCESS);
}

// Codec tests for the NSM Type 6 ISSU State Change Event (event ID 0x02):
// the round trip, the maximum parent set and every structural rule the
// decoder enforces (transition, operation identifier, count and length).

namespace
{

constexpr size_t eventDataOffset = sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN;

std::vector<nsm_issu_component_identity> twoParents()
{
	return {{10, 0x0010, 0}, {10, 0x0011, 1}};
}

std::vector<uint8_t>
encodeEvent(uint8_t transition, uint32_t operationId,
	    const std::vector<nsm_issu_component_identity> &components,
	    bool ackr = true)
{
	std::vector<uint8_t> buffer(sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
					NSM_EVENT_DATA_MAX_LEN,
				    0);
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	EXPECT_EQ(encode_nsm_issu_state_change_event(
		      0, ackr, transition, operationId,
		      static_cast<uint8_t>(components.size()),
		      components.data(), msg),
		  NSM_SW_SUCCESS);
	buffer.resize(eventDataOffset + NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN +
		      components.size() * sizeof(nsm_issu_component_identity));
	return buffer;
}

struct DecodedEvent {
	int rc;
	uint8_t transition;
	uint32_t operationId;
	uint8_t count;
	std::array<nsm_issu_component_identity, NSM_ISSU_EVENT_MAX_COMPONENTS>
	    components;
};

DecodedEvent decodeEvent(const std::vector<uint8_t> &buffer)
{
	DecodedEvent out{};
	out.rc = decode_nsm_issu_state_change_event(
	    reinterpret_cast<const nsm_msg *>(buffer.data()), buffer.size(),
	    &out.transition, &out.operationId, &out.count,
	    out.components.data());
	return out;
}

} // namespace

TEST(IssuStateChangeEvent, RoundTripAndWireLayout)
{
	const auto parents = twoParents();
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 0x01020304, parents);

	const auto *msg = reinterpret_cast<const nsm_msg *>(buffer.data());
	EXPECT_EQ(msg->hdr.nvidia_msg_type, NSM_TYPE_FIRMWARE);
	const auto *event = reinterpret_cast<const nsm_event *>(msg->payload);
	EXPECT_EQ(event->event_id, NSM_ISSU_STATE_CHANGE_EVENT);
	EXPECT_EQ(event->event_class, NSM_GENERAL_EVENT_CLASS);
	EXPECT_EQ(event->ackr, 1);
	EXPECT_EQ(event->data_size,
		  NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN +
		      2 * sizeof(nsm_issu_component_identity));
	// Transition, little-endian operation identifier, count
	EXPECT_EQ(buffer[eventDataOffset], NSM_ISSU_TRANSITION_STARTING);
	EXPECT_EQ(buffer[eventDataOffset + 1], 0x04);
	EXPECT_EQ(buffer[eventDataOffset + 4], 0x01);
	EXPECT_EQ(buffer[eventDataOffset + 5], 2);

	const auto decoded = decodeEvent(buffer);
	ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
	EXPECT_EQ(decoded.transition, NSM_ISSU_TRANSITION_STARTING);
	EXPECT_EQ(decoded.operationId, 0x01020304u);
	ASSERT_EQ(decoded.count, 2);
	for (size_t i = 0; i < parents.size(); ++i) {
		EXPECT_EQ(decoded.components[i].classification,
			  parents[i].classification);
		EXPECT_EQ(decoded.components[i].identifier,
			  parents[i].identifier);
		EXPECT_EQ(decoded.components[i].index, parents[i].index);
	}
}

TEST(IssuStateChangeEvent, RoundTripEndedWithMaximumParents)
{
	std::vector<nsm_issu_component_identity> parents;
	for (uint16_t i = 0; i < NSM_ISSU_EVENT_MAX_COMPONENTS; ++i) {
		parents.push_back({1, static_cast<uint16_t>(0x100 + i),
				   static_cast<uint8_t>(i)});
	}
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_ENDED, 0xFFFFFFFF, parents, false);
	const auto *event = reinterpret_cast<const nsm_event *>(
	    reinterpret_cast<const nsm_msg *>(buffer.data())->payload);
	EXPECT_EQ(event->ackr, 0);
	EXPECT_EQ(event->data_size, 251);

	const auto decoded = decodeEvent(buffer);
	ASSERT_EQ(decoded.rc, NSM_SW_SUCCESS);
	EXPECT_EQ(decoded.transition, NSM_ISSU_TRANSITION_ENDED);
	EXPECT_EQ(decoded.operationId, 0xFFFFFFFFu);
	EXPECT_EQ(decoded.count, NSM_ISSU_EVENT_MAX_COMPONENTS);
	EXPECT_EQ(decoded.components[48].identifier, 0x130);
}

TEST(IssuStateChangeEvent, EncodeRejectsInvalidValues)
{
	const auto parents = twoParents();
	std::array<uint8_t, 512> buffer{};
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());

	// Transition outside Starting/Ended
	EXPECT_EQ(encode_nsm_issu_state_change_event(0, true, 2, 1, 2,
						     parents.data(), msg),
		  NSM_SW_ERROR_DATA);
	// Zero operation identifier
	EXPECT_EQ(encode_nsm_issu_state_change_event(
		      0, true, NSM_ISSU_TRANSITION_STARTING, 0, 2,
		      parents.data(), msg),
		  NSM_SW_ERROR_DATA);
	// Count 0 and count 50
	EXPECT_EQ(encode_nsm_issu_state_change_event(
		      0, true, NSM_ISSU_TRANSITION_STARTING, 1, 0,
		      parents.data(), msg),
		  NSM_SW_ERROR_DATA);
	EXPECT_EQ(encode_nsm_issu_state_change_event(
		      0, true, NSM_ISSU_TRANSITION_STARTING, 1,
		      NSM_ISSU_EVENT_MAX_COMPONENTS + 1, parents.data(), msg),
		  NSM_SW_ERROR_DATA);
	// Identities out of order and repeated
	const std::vector<nsm_issu_component_identity> unsorted{parents[1],
								parents[0]};
	EXPECT_EQ(encode_nsm_issu_state_change_event(
		      0, true, NSM_ISSU_TRANSITION_STARTING, 1, 2,
		      unsorted.data(), msg),
		  NSM_SW_ERROR_DATA);
	const std::vector<nsm_issu_component_identity> repeated{parents[0],
								parents[0]};
	EXPECT_EQ(encode_nsm_issu_state_change_event(
		      0, true, NSM_ISSU_TRANSITION_STARTING, 1, 2,
		      repeated.data(), msg),
		  NSM_SW_ERROR_DATA);
	// Null pointers
	EXPECT_EQ(encode_nsm_issu_state_change_event(
		      0, true, NSM_ISSU_TRANSITION_STARTING, 1, 2,
		      parents.data(), nullptr),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(
	    encode_nsm_issu_state_change_event(
		0, true, NSM_ISSU_TRANSITION_STARTING, 1, 2, nullptr, msg),
	    NSM_SW_ERROR_NULL);
}

TEST(IssuStateChangeEvent, DecodeRejectsBadTransition)
{
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	buffer[eventDataOffset] = 2;
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);
}

TEST(IssuStateChangeEvent, DecodeRejectsZeroOperationId)
{
	auto buffer = encodeEvent(NSM_ISSU_TRANSITION_ENDED, 1, twoParents());
	std::memset(buffer.data() + eventDataOffset + 1, 0, sizeof(uint32_t));
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);
}

TEST(IssuStateChangeEvent, DecodeRejectsCountOutOfRange)
{
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	buffer[eventDataOffset + 5] = 0;
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);
	buffer[eventDataOffset + 5] = NSM_ISSU_EVENT_MAX_COMPONENTS + 1;
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);
}

TEST(IssuStateChangeEvent, DecodeRejectsUnsortedOrRepeatedIdentities)
{
	const auto sorted =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	const size_t identitySize = sizeof(nsm_issu_component_identity);
	const size_t first =
	    eventDataOffset + NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN;

	// The two identities swapped
	auto buffer = sorted;
	std::swap_ranges(buffer.begin() + first,
			 buffer.begin() + first + identitySize,
			 buffer.begin() + first + identitySize);
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);

	// The first identity twice
	buffer = sorted;
	std::copy_n(buffer.begin() + first, identitySize,
		    buffer.begin() + first + identitySize);
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);

	// Each field orders the identities: classification first, the
	// index last
	const std::vector<nsm_issu_component_identity> ordered{
	    {1, 0x0200, 5}, {2, 0x0100, 0}, {2, 0x0100, 1}, {2, 0x0101, 0}};
	EXPECT_EQ(
	    decodeEvent(encodeEvent(NSM_ISSU_TRANSITION_ENDED, 1, ordered)).rc,
	    NSM_SW_SUCCESS);
}

TEST(IssuStateChangeEvent, DecodeRejectsEventStateAndOtherVersions)
{
	const auto valid =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());

	auto buffer = valid;
	auto *event = reinterpret_cast<nsm_event *>(
	    reinterpret_cast<nsm_msg *>(buffer.data())->payload);
	event->event_state = htole16(1);
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);

	buffer = valid;
	event = reinterpret_cast<nsm_event *>(
	    reinterpret_cast<nsm_msg *>(buffer.data())->payload);
	ASSERT_EQ(event->version, NSM_EVENT_VERSION);
	event->version = NSM_EVENT_VERSION_V1;
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);
}

TEST(IssuStateChangeEvent, DecodeRejectsCountLengthMismatch)
{
	// Count says three identities, the payload carries two
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	buffer[eventDataOffset + 5] = 3;
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_LENGTH);
	// Count says one identity, the payload carries two
	buffer[eventDataOffset + 5] = 1;
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_LENGTH);
}

TEST(IssuStateChangeEvent, DecodeRejectsTruncatedMessage)
{
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	buffer.pop_back();
	EXPECT_NE(decodeEvent(buffer).rc, NSM_SW_SUCCESS);
	// Header only, no fixed part
	buffer.resize(eventDataOffset);
	EXPECT_NE(decodeEvent(buffer).rc, NSM_SW_SUCCESS);
}

TEST(IssuStateChangeEvent, DecodeRejectsNullArguments)
{
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	const auto *msg = reinterpret_cast<const nsm_msg *>(buffer.data());
	uint8_t transition = 0;
	uint32_t operationId = 0;
	uint8_t count = 0;
	nsm_issu_component_identity components[NSM_ISSU_EVENT_MAX_COMPONENTS];
	EXPECT_EQ(decode_nsm_issu_state_change_event(nullptr, buffer.size(),
						     &transition, &operationId,
						     &count, components),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_issu_state_change_event(msg, buffer.size(),
						     nullptr, &operationId,
						     &count, components),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_issu_state_change_event(msg, buffer.size(),
						     &transition, &operationId,
						     &count, nullptr),
		  NSM_SW_ERROR_NULL);
}

TEST(IssuStateChangeEvent, DecodeRejectsNullOutputArguments)
{
	auto buffer =
	    encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	const auto *msg = reinterpret_cast<const nsm_msg *>(buffer.data());
	uint8_t transition = 0xFF;
	uint32_t operationId = 0;
	uint8_t count = 0;
	nsm_issu_component_identity components[NSM_ISSU_EVENT_MAX_COMPONENTS];
	EXPECT_EQ(decode_nsm_issu_state_change_event(msg, buffer.size(),
						     &transition, nullptr,
						     &count, components),
		  NSM_SW_ERROR_NULL);
	EXPECT_EQ(decode_nsm_issu_state_change_event(msg, buffer.size(),
						     &transition, &operationId,
						     nullptr, components),
		  NSM_SW_ERROR_NULL);
	// Nothing is written by a refused call
	EXPECT_EQ(transition, 0xFF);
	EXPECT_EQ(operationId, 0u);
	EXPECT_EQ(count, 0);
}

TEST(IssuStateChangeEvent, DecodeRejectsDataShorterThanTheFixedPart)
{
	// An event of this identifier whose data ends inside the operation
	// identifier
	std::vector<uint8_t> buffer(sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
					NSM_EVENT_DATA_MAX_LEN,
				    0);
	auto *msg = reinterpret_cast<nsm_msg *>(buffer.data());
	std::array<uint8_t, NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN - 1> data{
	    NSM_ISSU_TRANSITION_STARTING, 1, 0, 0, 0};
	ASSERT_EQ(encode_nsm_event(
		      0, NSM_TYPE_FIRMWARE, true, NSM_EVENT_VERSION,
		      NSM_ISSU_STATE_CHANGE_EVENT, NSM_GENERAL_EVENT_CLASS, 0,
		      data.size(), data.data(), msg),
		  NSM_SW_SUCCESS);
	buffer.resize(eventDataOffset + data.size());
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_LENGTH);

	// An event of another identifier is not decoded at all
	buffer = encodeEvent(NSM_ISSU_TRANSITION_STARTING, 1, twoParents());
	reinterpret_cast<nsm_event *>(
	    reinterpret_cast<nsm_msg *>(buffer.data())->payload)
	    ->event_id = NSM_ISSU_STATE_CHANGE_EVENT + 1;
	EXPECT_EQ(decodeEvent(buffer).rc, NSM_SW_ERROR_DATA);
}

TEST(IssuStateChangeEvent, FailedIssuFirmwareStateValue)
{
	// NSM Type 6 firmware state 10 is Failed ISSU; nsmd maps it to
	// Software.State.FirmwareState.FailedISSU
	EXPECT_EQ(NSM_FIRMWARE_STATE_UNKNOWN, 0);
	EXPECT_EQ(NSM_FIRMWARE_STATE_ACTIVATED, 1);
	EXPECT_EQ(NSM_FIRMWARE_STATE_FAILED_IMAGE_COPY, 9);
	EXPECT_EQ(NSM_FIRMWARE_STATE_FAILED_ISSU, 10);
	EXPECT_EQ(NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION, 0x0A);
	EXPECT_EQ(NSM_ISSU_STATE_CHANGE_EVENT, 0x02);
}
