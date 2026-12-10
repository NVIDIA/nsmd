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

#include <endian.h>
#include <stdio.h>
#include <string.h>

#define DBG1(x)
#define DBG2(x)
#define DBGW(x)
#define DBGE(x) x

void printArrayAsHex(const uint8_t *array, size_t size)
{
	for (size_t i = 0; i < size; ++i) {
		printf("%02X ", array[i]);
	}
	printf("\n");
}

void encode_nsm_firmware_aggregate_tag_uint8(uint8_t **buffer, uint8_t tag,
					     uint8_t value,
					     uint16_t *buffer_size)
{
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	field->tag = tag;
	field->valid = 1;
	field->length = 0;
	field->reserved = 0;
	field->data[0] = value;
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint8_t) - 1;
	*buffer_size +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint8_t) - 1;
}

void encode_nsm_firmware_aggregate_tag_uint16(uint8_t **buffer, uint8_t tag,
					      uint16_t value,
					      uint16_t *buffer_size)
{
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	field->tag = tag;
	field->valid = 1;
	field->length = 1;
	field->reserved = 0;
	value = htole16(value);
	memcpy(field->data, &value, sizeof(uint16_t));
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint16_t) - 1;
	*buffer_size +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint16_t) - 1;
}

void encode_nsm_firmware_aggregate_tag_uint32(uint8_t **buffer, uint8_t tag,
					      uint32_t value,
					      uint16_t *buffer_size)
{
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	field->tag = tag;
	field->valid = 1;
	field->length = 2;
	field->reserved = 0;
	value = htole32(value);
	memcpy(field->data, &value, sizeof(uint32_t));
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint32_t) - 1;
	*buffer_size +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint32_t) - 1;
}

void encode_nsm_firmware_aggregate_tag_uint64(uint8_t **buffer, uint8_t tag,
					      uint64_t value,
					      uint16_t *buffer_size)
{
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	field->tag = tag;
	field->valid = 1;
	field->length = 3;
	field->reserved = 0;
	value = htole64(value);
	memcpy(field->data, &value, sizeof(uint64_t));
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint64_t) - 1;
	*buffer_size +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint64_t) - 1;
}

void encode_nsm_firmware_aggregate_tag_uint8_array(uint8_t **buffer,
						   uint8_t tag, uint8_t *value,
						   uint16_t *buffer_size)
{
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	field->tag = tag;
	field->valid = 1;
	field->length = 4;
	field->reserved = 0;
	memcpy(field->data, value, 16);
	*buffer += sizeof(struct nsm_firmware_aggregate_tag) + 16 - 1;
	*buffer_size += sizeof(struct nsm_firmware_aggregate_tag) + 16 - 1;
}

bool decode_nsm_firmware_aggregate_tag_uint8(uint8_t **buffer, uint8_t *tag,
					     uint8_t *valid, uint8_t *value,
					     uint16_t *buffer_size)
{
	if (*buffer_size <
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint8_t) - 1) {
		return false;
	}
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	*tag = field->tag;
	*valid = field->valid;
	if (field->valid) {
		*value = field->data[0];
	}
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint8_t) - 1;
	*buffer_size -=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint8_t) - 1;
	return true;
}

bool decode_nsm_firmware_aggregate_tag_uint16(uint8_t **buffer, uint8_t *tag,
					      uint8_t *valid, uint16_t *value,
					      uint16_t *buffer_size)
{
	if (*buffer_size <
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint16_t) - 1) {
		return false;
	}
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	*tag = field->tag;
	*valid = field->valid;
	if (field->valid) {
		memcpy(value, field->data, sizeof(uint16_t));
		*value = le16toh(*value);
	}
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint16_t) - 1;
	*buffer_size -=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint16_t) - 1;
	return true;
}

bool decode_nsm_firmware_aggregate_tag_uint32(uint8_t **buffer, uint8_t *tag,
					      uint8_t *valid, uint32_t *value,
					      uint16_t *buffer_size)
{
	if (*buffer_size <
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint32_t) - 1) {
		return false;
	}
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	*tag = field->tag;
	*valid = field->valid;
	if (field->valid) {
		memcpy(value, field->data, sizeof(uint32_t));
		*value = le32toh(*value);
	}
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint32_t) - 1;
	*buffer_size -=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint32_t) - 1;
	return true;
}

bool decode_nsm_firmware_aggregate_tag_uint64(uint8_t **buffer, uint8_t *tag,
					      uint8_t *valid, uint64_t *value,
					      uint16_t *buffer_size)
{
	if (*buffer_size <
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint64_t) - 1) {
		return false;
	}
	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	*tag = field->tag;
	*valid = field->valid;
	if (field->valid) {
		memcpy(value, field->data, sizeof(uint64_t));
		*value = le64toh(*value);
	}
	*buffer +=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint64_t) - 1;
	*buffer_size -=
	    sizeof(struct nsm_firmware_aggregate_tag) + sizeof(uint64_t) - 1;
	return true;
}

bool decode_nsm_firmware_aggregate_tag_uint8_array(uint8_t **buffer,
						   uint8_t *tag, uint8_t *valid,
						   uint8_t *value,
						   uint16_t *buffer_size)
{
	uint16_t length;
	if (*buffer_size < sizeof(struct nsm_firmware_aggregate_tag) + 4 - 1) {
		return false;
	}

	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;
	*tag = field->tag;
	*valid = field->valid;
	length = 1 << field->length;
	if (*buffer_size <
	    sizeof(struct nsm_firmware_aggregate_tag) + length - 1) {
		return false;
	}

	if (field->valid) {
		memcpy(value, field->data, length);
	}

	*buffer += sizeof(struct nsm_firmware_aggregate_tag) + length - 1;
	*buffer_size -= sizeof(struct nsm_firmware_aggregate_tag) + length - 1;
	return true;
}

/**
 * Skip the tag data by advancing the pointer
 * @param buffer: pointer to the buffer
 * @param buffer_size: size of the buffer
 * @return true if the tag is skipped, false otherwise
 */
bool decode_nsm_firmware_aggregate_tag_skip(uint8_t **buffer,
					    uint16_t *buffer_size)
{
	if (*buffer_size < sizeof(struct nsm_firmware_aggregate_tag)) {
		return false;
	}

	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*buffer;

	size_t data_len = 1 << field->length;
	size_t consumed_len =
	    sizeof(struct nsm_firmware_aggregate_tag) + data_len - 1;

	if (*buffer_size < consumed_len) {
		return false;
	}

	*buffer += consumed_len;
	*buffer_size -= consumed_len;
	return true;
}

int decode_nsm_query_get_erot_state_parameters_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_firmware_erot_state_info_req *fw_req)
{
	if (msg == NULL || fw_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_firmware_get_erot_state_info_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_get_erot_state_info_req *request =
	    (struct nsm_firmware_get_erot_state_info_req *)msg->payload;
	if (request->hdr.data_size < sizeof(*fw_req)) {
		return NSM_SW_ERROR_DATA;
	}

	// Convert multi-byte fields from little-endian wire format to host byte
	// order
	fw_req->component_classification =
	    le16toh(request->fq_req.component_classification);
	fw_req->component_identifier =
	    le16toh(request->fq_req.component_identifier);
	fw_req->component_classification_index =
	    request->fq_req.component_classification_index;

	return NSM_SW_SUCCESS;
}

int encode_nsm_query_get_erot_state_parameters_req(
    uint8_t instance_id, const struct nsm_firmware_erot_state_info_req *fw_req,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_firmware_get_erot_state_info_req *request =
	    (struct nsm_firmware_get_erot_state_info_req *)msg->payload;
	request->hdr.command = NSM_FW_GET_EROT_STATE_INFORMATION;
	request->hdr.data_size =
	    htole16(sizeof(struct nsm_firmware_erot_state_info_req));

	// Convert multi-byte fields to little-endian for wire format
	request->fq_req.component_classification =
	    htole16(fw_req->component_classification);
	request->fq_req.component_identifier =
	    htole16(fw_req->component_identifier);
	request->fq_req.component_classification_index =
	    fw_req->component_classification_index;

	return NSM_SW_SUCCESS;
}

int encode_nsm_query_get_erot_state_parameters_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_firmware_erot_state_info_resp *fw_info, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_FW_GET_EROT_STATE_INFORMATION, msg);
	}

	struct nsm_firmware_get_erot_state_info_resp *response =
	    (struct nsm_firmware_get_erot_state_info_resp *)msg->payload;
	response->hdr.command = NSM_FW_GET_EROT_STATE_INFORMATION;
	response->hdr.completion_code = cc;

	uint16_t telemetry_count = 0;
	uint16_t msg_size = sizeof(struct nsm_common_telemetry_resp);

	uint8_t *ptr = &(response->payload[0]);

	encode_nsm_firmware_aggregate_tag_uint8(
	    &ptr, NSM_FIRMWARE_BACKGROUND_COPY_POLICY_PERSISTENT,
	    fw_info->fq_resp_hdr.background_copy_policy, &msg_size);
	telemetry_count++;
	encode_nsm_firmware_aggregate_tag_uint8(
	    &ptr, NSM_FIRMWARE_ACTIVE_FIRMWARE_SLOT,
	    fw_info->fq_resp_hdr.active_slot, &msg_size);
	telemetry_count++;
	encode_nsm_firmware_aggregate_tag_uint8(
	    &ptr, NSM_FIRMWARE_ACTIVE_KEY_SET,
	    fw_info->fq_resp_hdr.active_keyset, &msg_size);
	telemetry_count++;
	encode_nsm_firmware_aggregate_tag_uint16(
	    &ptr, NSM_FIRMWARE_MINIMUM_SECURITY_VERSION_NUMBER,
	    fw_info->fq_resp_hdr.minimum_security_version, &msg_size);
	telemetry_count++;
	encode_nsm_firmware_aggregate_tag_uint8(
	    &ptr, NSM_FIRMWARE_INBAND_UPDATE_POLICY_PERSISTENT,
	    fw_info->fq_resp_hdr.inband_update_policy, &msg_size);
	telemetry_count++;
	encode_nsm_firmware_aggregate_tag_uint64(
	    &ptr, NSM_FIRMWARE_BOOT_STATUS_CODE,
	    fw_info->fq_resp_hdr.boot_status_code, &msg_size);
	telemetry_count++;
	encode_nsm_firmware_aggregate_tag_uint8(
	    &ptr, NSM_FIRMWARE_GLOBAL_FAILOVER_POLICY,
	    fw_info->fq_resp_hdr.global_failover_policy, &msg_size);
	telemetry_count++;
	encode_nsm_firmware_aggregate_tag_uint8(
	    &ptr, NSM_FIRMWARE_FIRMWARE_SLOT_COUNT,
	    fw_info->fq_resp_hdr.firmware_slot_count, &msg_size);
	telemetry_count++;

	for (int i = 0; i < fw_info->fq_resp_hdr.firmware_slot_count; i++) {
		encode_nsm_firmware_aggregate_tag_uint8(
		    &ptr, NSM_FIRMWARE_FIRMWARE_SLOT_ID,
		    fw_info->slot_info[i].slot_id, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint8_array(
		    &ptr, NSM_FIRMWARE_FIRMWARE_VERSION_STRING,
		    (uint8_t *)(&(
			fw_info->slot_info[i].firmware_version_string[0])),
		    &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint32(
		    &ptr, NSM_FIRMWARE_VERSION_COMPARISON_STAMP,
		    fw_info->slot_info[i].version_comparison_stamp, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint8(
		    &ptr, NSM_FIRMWARE_BUILD_TYPE,
		    fw_info->slot_info[i].build_type, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint8(
		    &ptr, NSM_FIRMWARE_SIGNING_TYPE,
		    fw_info->slot_info[i].signing_type, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint8(
		    &ptr, NSM_FIRMWARE_WRITE_PROTECT_STATE,
		    fw_info->slot_info[i].write_protect_state, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint8(
		    &ptr, NSM_FIRMWARE_FIRMWARE_STATE,
		    fw_info->slot_info[i].firmware_state, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint16(
		    &ptr, NSM_FIRMWARE_SECURITY_VERSION_NUMBER,
		    fw_info->slot_info[i].security_version_number, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint16(
		    &ptr, NSM_FIRMWARE_SIGNING_KEY_INDEX,
		    fw_info->slot_info[i].signing_key_index, &msg_size);
		telemetry_count++;
		encode_nsm_firmware_aggregate_tag_uint8(
		    &ptr, NSM_FIRMWARE_DOT_AUTH_STATE,
		    fw_info->slot_info[i].dot_auth_state, &msg_size);
		telemetry_count++;
	}

	response->hdr.telemetry_count = htole16(telemetry_count);

	DBG1(printf("Telemetry count = %u, resp buffer (size = %u):\n",
		    (uint32_t)telemetry_count, (uint32_t)msg_size);)
	DBG1(printArrayAsHex(&(response->payload[0]), msg_size);)

	return NSM_SW_SUCCESS;
}

int decode_nsm_query_firmware_header_information(
    struct nsm_firmware_erot_state_info_hdr_resp *fw_info_hdr, uint8_t **ptr,
    uint16_t *payload_size, uint16_t *telemetry_count)
{
	uint8_t tag, valid;
	bool rc_ok;

	while ((*payload_size >= sizeof(struct nsm_firmware_aggregate_tag)) &&
	       (*telemetry_count > 0)) {
		struct nsm_firmware_aggregate_tag *field =
		    (struct nsm_firmware_aggregate_tag *)*ptr;
		tag = field->tag;

		if (tag == NSM_FIRMWARE_BACKGROUND_COPY_POLICY_PERSISTENT) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid,
			    &(fw_info_hdr->background_copy_policy),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf(
					 "Decoded "
					 "NSM_FIRMWARE_BACKGROUND_COPY_POLICY_"
					 "PERSISTENT, "
					 "value = 0x%02x\n",
					 fw_info_hdr->background_copy_policy);)
			}
		} else if (tag == NSM_FIRMWARE_ACTIVE_FIRMWARE_SLOT) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid, &(fw_info_hdr->active_slot),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_ACTIVE_FIRMWARE_SLOT,"
					    " value = 0x%02x\n",
					    fw_info_hdr->active_slot);)
			}
		} else if (tag == NSM_FIRMWARE_ACTIVE_KEY_SET) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid, &(fw_info_hdr->active_keyset),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf(
					 "Decoded NSM_FIRMWARE_ACTIVE_KEY_SET, "
					 "value = 0x%02x\n",
					 fw_info_hdr->active_keyset);)
			}
		} else if (tag ==
			   NSM_FIRMWARE_MINIMUM_SECURITY_VERSION_NUMBER) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint16(
			    ptr, &tag, &valid,
			    &(fw_info_hdr->minimum_security_version),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(
				    printf(
					"Decoded "
					"NSM_FIRMWARE_MINIMUM_SECURITY_VERSION_"
					"NUMBER, value = 0x%04x\n",
					fw_info_hdr->minimum_security_version);)
			}
		} else if (tag ==
			   NSM_FIRMWARE_INBAND_UPDATE_POLICY_PERSISTENT) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid,
			    &(fw_info_hdr->inband_update_policy), payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_INBAND_UPDATE_POLICY_"
					    "PERSISTENT,"
					    " value = 0x%02x\n",
					    fw_info_hdr->inband_update_policy);)
			}
		} else if (tag == NSM_FIRMWARE_BOOT_STATUS_CODE) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint64(
			    ptr, &tag, &valid, &(fw_info_hdr->boot_status_code),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_BOOT_STATUS_CODE,"
					    " value = 0x%016lx\n",
					    fw_info_hdr->boot_status_code);)
			}
		} else if (tag == NSM_FIRMWARE_FIRMWARE_SLOT_COUNT) {
			if (decode_nsm_firmware_aggregate_tag_uint8(
				ptr, &tag, &valid,
				&(fw_info_hdr->firmware_slot_count),
				payload_size)) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_FIRMWARE_SLOT_COUNT, "
					    "value = 0x%02x\n",
					    fw_info_hdr->firmware_slot_count);)
				break;
			}
			rc_ok = false;
		} else if (tag == NSM_FIRMWARE_INBAND_UPDATE_POLICY_CURRENT) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid,
			    &(fw_info_hdr->inband_update_policy_current),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(
				    printf("Decoded "
					   "NSM_FIRMWARE_INBAND_UPDATE_POLICY_"
					   "CURRENT, "
					   "value = 0x%02x\n",
					   fw_info_hdr
					       ->inband_update_policy_current);)
			}
		} else if (tag == NSM_FIRMWARE_BACKGROUND_COPY_POLICY_CURRENT) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid,
			    &(fw_info_hdr->background_copy_policy_current),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf(
					 "Decoded "
					 "NSM_FIRMWARE_BACKGROUND_COPY_POLICY_"
					 "CURRENT, "
					 "value = 0x%02x\n",
					 fw_info_hdr
					     ->background_copy_policy_current);)
			}
		} else if (tag == NSM_FIRMWARE_AP_SKU_ID) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint32(
			    ptr, &tag, &valid, &(fw_info_hdr->ap_sku_id),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_AP_SKU_ID, "
					    "CURRENT, "
					    "value = 0x%08x\n",
					    fw_info_hdr->ap_sku_id);)
			}
		} else if (tag == NSM_FIRMWARE_GLOBAL_FAILOVER_POLICY) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid,
			    &(fw_info_hdr->global_failover_policy),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf(
					 "Decoded "
					 "NSM_FIRMWARE_GLOBAL_FAILOVER_POLICY, "
					 "value = 0x%02x\n",
					 fw_info_hdr->global_failover_policy);)
			}
		} else {
			/* Skip unsupported tag */
			DBG2(printf(
				 "Skipping unsupported tag in header: 0x%02x\n",
				 field->tag);)
			DBG2(printf("Left telemetries: %u, left payload: %u\n",
				    (uint32_t)(*telemetry_count),
				    (uint32_t)(*payload_size));)(
			    *telemetry_count)--;
			rc_ok = decode_nsm_firmware_aggregate_tag_skip(
			    ptr, payload_size);
			if (!rc_ok) {
				DBGE(printf("Error: The decoded message header "
					    "is not "
					    "properly encoded\n");)
				DBGE(printf("Left telemetries: %u, left "
					    "payload: %u\n",
					    (uint32_t)(*telemetry_count),
					    (uint32_t)(*payload_size));)
				return NSM_SW_ERROR_LENGTH;
			}
		}

		if (!rc_ok) {
			DBGE(printf("Error: The decoded message header is not "
				    "properly encoded\n");)
			DBGE(printf("Left telemetries: %u, left payload: %u\n",
				    (uint32_t)(*telemetry_count),
				    (uint32_t)(*payload_size));)
			return NSM_SW_ERROR_LENGTH;
		}
	}

	DBG2(printf("Success in decoding the response header\n");)
	return NSM_SW_SUCCESS;
}

int decode_nsm_query_firmware_slot_information(
    struct nsm_firmware_slot_info *fw_slot_info, uint8_t **ptr,
    uint16_t *payload_size, uint16_t *telemetry_count)
{
	uint8_t tag, valid;
	bool rc_ok;

	if ((*payload_size < sizeof(struct nsm_firmware_aggregate_tag)) ||
	    (*telemetry_count == 0)) {
		DBG2(printf("Error: Expected NSM_FIRMWARE_FIRMWARE_SLOT_ID, "
			    "but there is no more tags in the message\n");)
		return NSM_SW_ERROR_DATA;
	}

	struct nsm_firmware_aggregate_tag *field =
	    (struct nsm_firmware_aggregate_tag *)*ptr;
	tag = field->tag;

	// Firmware slot ID tag must be always as the first one
	if (tag == NSM_FIRMWARE_FIRMWARE_SLOT_ID) {
		if (!decode_nsm_firmware_aggregate_tag_uint8(
			ptr, &tag, &valid, &(fw_slot_info->slot_id),
			payload_size)) {
			return NSM_SW_ERROR_LENGTH;
		}
		(*telemetry_count)--;
		DBG2(printf(
			 "Decoded NSM_FIRMWARE_FIRMWARE_SLOT_ID, value = %u\n",
			 fw_slot_info->slot_id);)
	} else {
		return NSM_SW_ERROR_DATA;
	}

	while ((*payload_size >= sizeof(struct nsm_firmware_aggregate_tag)) &&
	       (*telemetry_count > 0)) {
		field = (struct nsm_firmware_aggregate_tag *)*ptr;
		tag = field->tag;

		if (tag == NSM_FIRMWARE_FIRMWARE_VERSION_STRING) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8_array(
			    ptr, &tag, &valid,
			    (uint8_t *)(&(
				fw_slot_info->firmware_version_string[0])),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(
				    printf(
					"Decoded "
					"NSM_FIRMWARE_FIRMWARE_VERSION_STRING, "
					"value = %s\n",
					(char
					     *)(fw_slot_info
						    ->firmware_version_string));)
			}
		} else if (tag == NSM_FIRMWARE_VERSION_COMPARISON_STAMP) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint32(
			    ptr, &tag, &valid,
			    &(fw_slot_info->version_comparison_stamp),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_VERSION_COMPARISON_"
					    "STAMP, value = %u\n",
					    fw_slot_info
						->version_comparison_stamp);)
			}
		} else if (tag == NSM_FIRMWARE_BUILD_TYPE) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid, &(fw_slot_info->build_type),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded NSM_FIRMWARE_BUILD_TYPE, "
					    "value = %u\n",
					    fw_slot_info->build_type);)
			}
		} else if (tag == NSM_FIRMWARE_SIGNING_TYPE) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid, &(fw_slot_info->signing_type),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(
				    printf("Decoded NSM_FIRMWARE_SIGNING_TYPE, "
					   "value = %u\n",
					   fw_slot_info->signing_type);)
			}
		} else if (tag == NSM_FIRMWARE_WRITE_PROTECT_STATE) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid,
			    &(fw_slot_info->write_protect_state), payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_WRITE_PROTECT_STATE, "
					    "value = %u\n",
					    fw_slot_info->write_protect_state);)
			}
		} else if (tag == NSM_FIRMWARE_FIRMWARE_STATE) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid, &(fw_slot_info->firmware_state),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf(
					 "Decoded NSM_FIRMWARE_FIRMWARE_STATE, "
					 "value = %u\n",
					 fw_slot_info->firmware_state);)
			}
		} else if (tag == NSM_FIRMWARE_SECURITY_VERSION_NUMBER) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint16(
			    ptr, &tag, &valid,
			    &(fw_slot_info->security_version_number),
			    payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(
				    printf(
					"Decoded "
					"NSM_FIRMWARE_SECURITY_VERSION_NUMBER, "
					"value = %u\n",
					fw_slot_info->security_version_number);)
			}
		} else if (tag == NSM_FIRMWARE_SIGNING_KEY_INDEX) {
			rc_ok = decode_nsm_firmware_aggregate_tag_uint16(
			    ptr, &tag, &valid,
			    &(fw_slot_info->signing_key_index), payload_size);
			if (rc_ok) {
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_SIGNING_KEY_INDEX, "
					    "value = %u\n",
					    fw_slot_info->signing_key_index);)
			}
		} else if (tag == NSM_FIRMWARE_DOT_AUTH_STATE) {
			uint8_t dot_auth_val = 0xFF;
			rc_ok = decode_nsm_firmware_aggregate_tag_uint8(
			    ptr, &tag, &valid, &dot_auth_val, payload_size);
			if (rc_ok) {
				/* valid=0: device unable to fetch; map to
				 * Unknown */
				fw_slot_info->dot_auth_state =
				    valid ? dot_auth_val : 0xFF;
				(*telemetry_count)--;
				DBG2(printf("Decoded "
					    "NSM_FIRMWARE_DOT_AUTH_STATE, "
					    "valid = %u, value = %u\n",
					    valid,
					    fw_slot_info->dot_auth_state);)
			}
		} else if (tag == NSM_FIRMWARE_FIRMWARE_SLOT_ID) {
			/* we are good, we reached new firmware slot id */
			return NSM_SW_SUCCESS;
		} else {
			/* Skip unsupported tag */
			DBG2(printf("Skipping unsupported tag in slot "
				    "information: 0x%02x\n",
				    field->tag);)
			DBG2(printf("Left telemetries: %u, left payload: %u\n",
				    (uint32_t)(*telemetry_count),
				    (uint32_t)(*payload_size));)(
			    *telemetry_count)--;
			rc_ok = decode_nsm_firmware_aggregate_tag_skip(
			    ptr, payload_size);
			if (!rc_ok) {
				DBGE(printf("Error: The decoded message slot "
					    "information is not properly "
					    "encoded\n");)
				DBGE(printf("Left telemetries: %u, left "
					    "payload: %u\n",
					    (uint32_t)(*telemetry_count),
					    (uint32_t)(*payload_size));)
				return NSM_SW_ERROR_LENGTH;
			}
		}

		if (!rc_ok) {
			DBGE(printf("Error: The decoded message slot "
				    "information is not properly encoded\n");)
			DBGE(printf("Left telemetries: %u, left payload: %u\n",
				    (uint32_t)(*telemetry_count),
				    (uint32_t)(*payload_size));)
			return NSM_SW_ERROR_LENGTH;
		}
	}

	DBG2(printf("Success in decoding the response slot information\n");)
	return NSM_SW_SUCCESS;
}

int decode_nsm_query_get_erot_state_parameters_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_firmware_erot_state_info_resp *fw_resp)
{
	if (msg == NULL || fw_resp == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	DBG1(printf("Received Resp buffer (size = %zi):\n", msg_len);)
	DBG1(printArrayAsHex(&(msg->payload[0]), msg_len);)

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_firmware_aggregate_tag)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_get_erot_state_info_resp *resp =
	    (struct nsm_firmware_get_erot_state_info_resp *)msg->payload;

	uint8_t *ptr = &(resp->payload[0]);
	uint16_t telemetry_count = resp->hdr.telemetry_count;
	uint16_t payload_size = (uint16_t)msg_len - sizeof(struct nsm_msg_hdr) -
				sizeof(struct nsm_common_telemetry_resp);
	DBG2(printf("Telemetry count = %u, msg max size = %u:\n",
		    (uint32_t)telemetry_count, (uint32_t)payload_size);)

	int ret = decode_nsm_query_firmware_header_information(
	    &(fw_resp->fq_resp_hdr), &ptr, &payload_size, &telemetry_count);
	if (ret) {
		DBGE(printf("Full payload (len = %zi):\n", msg_len);)
		DBGE(printArrayAsHex((const uint8_t *)msg, msg_len);)
		return ret;
	}

	DBG2(printf("Payload remaining size = %u):\n", (uint32_t)payload_size);)
	if (fw_resp->fq_resp_hdr.firmware_slot_count > 0) {
		int slot_info_len = sizeof(struct nsm_firmware_slot_info) *
				    fw_resp->fq_resp_hdr.firmware_slot_count;
		fw_resp->slot_info = malloc(slot_info_len);
		memset((char *)(fw_resp->slot_info), 0, slot_info_len);

		for (int i = 0; i < fw_resp->fq_resp_hdr.firmware_slot_count;
		     i++) {
			fw_resp->slot_info[i].dot_auth_state = 0xFF;
			int ret = decode_nsm_query_firmware_slot_information(
			    &(fw_resp->slot_info[i]), &ptr, &payload_size,
			    &telemetry_count);
			if (ret) {
				DBGE(printf("Full payload (len = %zi):\n",
					    msg_len);)
				DBGE(printArrayAsHex((const uint8_t *)msg,
						     msg_len);)
				return ret;
			}
		}
	} else {
		fw_resp->slot_info = NULL;
	}

	return NSM_SW_SUCCESS;
}

/* Size of the paginated aggregate record header (tag + length byte) */
#define NSM_PAGINATED_AGGREGATE_TAG_HDR_SIZE                                   \
	offsetof(struct nsm_paginated_aggregate_tag, data)

int decode_nsm_paginated_aggregate_tag(uint8_t **buffer, uint16_t *buffer_size,
				       uint8_t *tag, uint8_t *valid,
				       uint8_t *byte_length, uint8_t **data,
				       uint16_t *data_length)
{
	if (buffer == NULL || *buffer == NULL || buffer_size == NULL ||
	    tag == NULL || valid == NULL || byte_length == NULL ||
	    data == NULL || data_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (*buffer_size < NSM_PAGINATED_AGGREGATE_TAG_HDR_SIZE) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_paginated_aggregate_tag *field =
	    (struct nsm_paginated_aggregate_tag *)*buffer;
	uint16_t length;
	if (field->byte_length) {
		length = field->length;
	} else {
		if (field->length >
		    NSM_PAGINATED_AGGREGATE_MAX_COMPACT_LENGTH) {
			return NSM_SW_ERROR_DATA;
		}
		length = (uint16_t)(1u << field->length);
	}

	size_t consumed = NSM_PAGINATED_AGGREGATE_TAG_HDR_SIZE + length;
	if (*buffer_size < consumed) {
		return NSM_SW_ERROR_LENGTH;
	}

	*tag = field->tag;
	*valid = field->valid;
	*byte_length = field->byte_length;
	*data = field->data;
	*data_length = length;
	*buffer += consumed;
	*buffer_size -= (uint16_t)consumed;
	return NSM_SW_SUCCESS;
}

int encode_nsm_paginated_aggregate_tag(uint8_t **buffer, uint16_t *buffer_size,
				       uint8_t tag, bool byte_length,
				       const uint8_t *data,
				       uint16_t data_length)
{
	if (buffer == NULL || *buffer == NULL || buffer_size == NULL ||
	    (data == NULL && data_length != 0)) {
		return NSM_SW_ERROR_NULL;
	}

	uint8_t length_field;
	if (byte_length) {
		/* The 6-bit field carries the exact length */
		if (data_length > 63) {
			return NSM_SW_ERROR_DATA;
		}
		length_field = (uint8_t)data_length;
	} else {
		/* The 6-bit field carries log2 of the length */
		if (data_length == 0 ||
		    (data_length & (data_length - 1)) != 0 ||
		    data_length >
			(1u << NSM_PAGINATED_AGGREGATE_MAX_COMPACT_LENGTH)) {
			return NSM_SW_ERROR_DATA;
		}
		length_field = 0;
		while ((1u << length_field) < data_length) {
			length_field++;
		}
	}

	size_t consumed = NSM_PAGINATED_AGGREGATE_TAG_HDR_SIZE + data_length;
	if (*buffer_size < consumed) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_paginated_aggregate_tag *field =
	    (struct nsm_paginated_aggregate_tag *)*buffer;
	field->tag = tag;
	field->valid = 1;
	field->length = length_field & 0x3F;
	field->byte_length = byte_length ? 1 : 0;
	if (data_length != 0) {
		memcpy(field->data, data, data_length);
	}
	*buffer += consumed;
	*buffer_size -= (uint16_t)consumed;
	return NSM_SW_SUCCESS;
}

int encode_nsm_query_issu_subcomponent_info_req(
    uint8_t instance_id,
    const struct nsm_firmware_issu_subcomponent_info_req *fw_req,
    struct nsm_msg *msg)
{
	if (msg == NULL || fw_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_firmware_query_issu_subcomponent_info_req *request =
	    (struct nsm_firmware_query_issu_subcomponent_info_req *)
		msg->payload;
	request->hdr.command = NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION;
	request->hdr.data_size =
	    sizeof(struct nsm_firmware_issu_subcomponent_info_req);

	// Convert multi-byte fields to little-endian for wire format
	request->fq_req.sequence_token = htole32(fw_req->sequence_token);
	request->fq_req.component_classification =
	    htole16(fw_req->component_classification);
	request->fq_req.component_identifier =
	    htole16(fw_req->component_identifier);
	request->fq_req.component_classification_index =
	    fw_req->component_classification_index;

	return NSM_SW_SUCCESS;
}

int decode_nsm_query_issu_subcomponent_info_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_firmware_issu_subcomponent_info_req *fw_req)
{
	if (msg == NULL || fw_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_firmware_query_issu_subcomponent_info_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_query_issu_subcomponent_info_req *request =
	    (struct nsm_firmware_query_issu_subcomponent_info_req *)
		msg->payload;
	if (request->hdr.data_size < sizeof(*fw_req)) {
		return NSM_SW_ERROR_DATA;
	}

	// Convert multi-byte fields from little-endian wire format to host byte
	// order
	fw_req->sequence_token = le32toh(request->fq_req.sequence_token);
	fw_req->component_classification =
	    le16toh(request->fq_req.component_classification);
	fw_req->component_identifier =
	    le16toh(request->fq_req.component_identifier);
	fw_req->component_classification_index =
	    request->fq_req.component_classification_index;

	return NSM_SW_SUCCESS;
}

/* Encode one little-endian scalar as a compact (B = 0) record */
static int encode_issu_scalar_record(uint8_t **ptr, uint16_t *remaining,
				     uint8_t tag, uint64_t value, uint16_t size)
{
	uint8_t data[sizeof(uint64_t)];
	value = htole64(value);
	memcpy(data, &value, sizeof(data));
	return encode_nsm_paginated_aggregate_tag(ptr, remaining, tag, false,
						  data, size);
}

int encode_nsm_query_issu_subcomponent_info_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    const struct nsm_issu_subcomponent_info_page *page, struct nsm_msg *msg,
    size_t *msg_len)
{
	if (msg == NULL || msg_len == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	/* Nothing is written before the buffer is known to hold the header */
	if (*msg_len < sizeof(struct nsm_msg_hdr)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		if (*msg_len < sizeof(struct nsm_msg_hdr) +
				   sizeof(struct nsm_common_non_success_resp)) {
			return NSM_SW_ERROR_LENGTH;
		}
		*msg_len = sizeof(struct nsm_msg_hdr) +
			   sizeof(struct nsm_common_non_success_resp);
		return encode_reason_code(
		    cc, reason_code, NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION,
		    msg);
	}

	if (page == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (page->group_count > NSM_ISSU_SUBCOMPONENT_MAX_GROUPS_PER_PAGE) {
		return NSM_SW_ERROR_DATA;
	}

	const size_t hdr_size = sizeof(struct nsm_msg_hdr) +
				sizeof(struct nsm_common_telemetry_resp);
	if (*msg_len < hdr_size || *msg_len - hdr_size > UINT16_MAX) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_query_issu_subcomponent_info_resp *response =
	    (struct nsm_firmware_query_issu_subcomponent_info_resp *)
		msg->payload;
	response->hdr.command = NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION;
	response->hdr.completion_code = cc;

	/* A page is at most 1 KiB including the headers, whatever spare
	 * capacity the caller offers */
	size_t capacity = *msg_len;
	if (capacity > NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE) {
		capacity = NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE;
	}

	uint8_t *ptr = &(response->payload[0]);
	uint16_t remaining = (uint16_t)(capacity - hdr_size);
	uint16_t telemetry_count = 0;
	int ret;

	if (page->has_count) {
		ret = encode_issu_scalar_record(
		    &ptr, &remaining, NSM_ISSU_SUBCOMPONENT_COUNT,
		    page->subcomponent_count, sizeof(uint8_t));
		if (ret != NSM_SW_SUCCESS) {
			return ret;
		}
		telemetry_count++;
	}

	for (uint8_t i = 0; i < page->group_count; i++) {
		const struct nsm_issu_subcomponent_group *group =
		    &page->groups[i];
		if (group->digest_size >
		    NSM_ISSU_SUBCOMPONENT_DIGEST_MAX_SIZE) {
			return NSM_SW_ERROR_DATA;
		}

		ret = encode_issu_scalar_record(
		    &ptr, &remaining, NSM_ISSU_SUBCOMPONENT_IDENTIFIER,
		    group->identifier, sizeof(uint16_t));
		if (ret != NSM_SW_SUCCESS) {
			return ret;
		}
		ret = encode_issu_scalar_record(
		    &ptr, &remaining, NSM_ISSU_SUBCOMPONENT_IDENTIFIER_INDEX,
		    group->identifier_index, sizeof(uint8_t));
		if (ret != NSM_SW_SUCCESS) {
			return ret;
		}
		ret = encode_issu_scalar_record(
		    &ptr, &remaining, NSM_ISSU_SUBCOMPONENT_ISSU_CAPABILITY,
		    group->issu_capability, sizeof(uint8_t));
		if (ret != NSM_SW_SUCCESS) {
			return ret;
		}
		ret = encode_issu_scalar_record(
		    &ptr, &remaining,
		    NSM_ISSU_SUBCOMPONENT_ISSU_COMPATIBILITY_VERSION,
		    group->issu_compatibility_version, sizeof(uint8_t));
		if (ret != NSM_SW_SUCCESS) {
			return ret;
		}
		ret = encode_issu_scalar_record(
		    &ptr, &remaining,
		    NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST_SIZE,
		    group->digest_size, sizeof(uint16_t));
		if (ret != NSM_SW_SUCCESS) {
			return ret;
		}

		if (group->digest_exact_length) {
			/* B = 1: Length equals Digest Size, no padding */
			ret = encode_nsm_paginated_aggregate_tag(
			    &ptr, &remaining,
			    NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST, true,
			    group->digest, group->digest_size);
		} else {
			/* B = 0: smallest power of two that holds the
			 * digest, zero padded */
			uint8_t padded[NSM_ISSU_SUBCOMPONENT_DIGEST_MAX_SIZE] =
			    {0};
			uint16_t padded_len = 1;
			while (padded_len < group->digest_size) {
				padded_len <<= 1;
			}
			memcpy(padded, group->digest, group->digest_size);
			ret = encode_nsm_paginated_aggregate_tag(
			    &ptr, &remaining,
			    NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST, false,
			    padded, padded_len);
		}
		if (ret != NSM_SW_SUCCESS) {
			return ret;
		}
		telemetry_count += 6;
	}

	/* The Sequence Token record ends every page */
	ret = encode_issu_scalar_record(&ptr, &remaining,
					NSM_PAGINATED_AGGREGATE_SEQUENCE_TOKEN,
					page->sequence_token, sizeof(uint32_t));
	if (ret != NSM_SW_SUCCESS) {
		return ret;
	}
	telemetry_count++;

	response->hdr.telemetry_count = htole16(telemetry_count);
	*msg_len = (size_t)(ptr - (uint8_t *)msg);
	return NSM_SW_SUCCESS;
}

int decode_nsm_query_issu_subcomponent_info_resp(
    const struct nsm_msg *msg, size_t msg_len, bool initial_page, uint8_t *cc,
    uint16_t *reason_code, struct nsm_issu_subcomponent_info_page *page)
{
	if (msg == NULL || cc == NULL || reason_code == NULL || page == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	DBG1(printf("Received Resp buffer (size = %zi):\n", msg_len);)
	DBG1(printArrayAsHex(&(msg->payload[0]), msg_len);)

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	const size_t hdr_size = sizeof(struct nsm_msg_hdr) +
				sizeof(struct nsm_common_telemetry_resp);
	if (msg_len < hdr_size || msg_len - hdr_size > UINT16_MAX) {
		return NSM_SW_ERROR_LENGTH;
	}

	memset(page, 0, sizeof(*page));

	struct nsm_firmware_query_issu_subcomponent_info_resp *resp =
	    (struct nsm_firmware_query_issu_subcomponent_info_resp *)
		msg->payload;
	uint8_t *ptr = &(resp->payload[0]);
	uint16_t telemetry_count = le16toh(resp->hdr.telemetry_count);
	uint16_t payload_size = (uint16_t)(msg_len - hdr_size);
	DBG2(printf("Telemetry count = %u, payload size = %u\n",
		    (uint32_t)telemetry_count, (uint32_t)payload_size);)

	bool group_open = false;
	bool have_token = false;
	/* A record of tags 1 to 7 was decoded */
	bool data_seen = false;
	uint8_t expected_tag = NSM_ISSU_SUBCOMPONENT_IDENTIFIER;
	struct nsm_issu_subcomponent_group *group = NULL;

	for (uint16_t i = 0; i < telemetry_count; i++) {
		uint8_t tag, valid, byte_length;
		uint8_t *data;
		uint16_t data_len;
		rc = decode_nsm_paginated_aggregate_tag(
		    &ptr, &payload_size, &tag, &valid, &byte_length, &data,
		    &data_len);
		if (rc != NSM_SW_SUCCESS) {
			DBGE(printf("Record %u does not fit the page\n", i);)
			return rc;
		}
		const bool last = (i + 1 == telemetry_count);

		switch (tag) {
		case NSM_ISSU_SUBCOMPONENT_COUNT:
			/* First data record of the initial page, never on a
			 * continuation page */
			if (!initial_page || data_seen || !valid ||
			    data_len < sizeof(uint8_t)) {
				return NSM_SW_ERROR_DATA;
			}
			data_seen = true;
			page->has_count = true;
			page->subcomponent_count = data[0];
			break;
		case NSM_ISSU_SUBCOMPONENT_IDENTIFIER:
			/* Starts a group; the previous one must be complete */
			if (group_open || !valid ||
			    data_len < sizeof(uint16_t)) {
				return NSM_SW_ERROR_DATA;
			}
			if (page->group_count >=
			    NSM_ISSU_SUBCOMPONENT_MAX_GROUPS_PER_PAGE) {
				return NSM_SW_ERROR_LENGTH;
			}
			data_seen = true;
			group = &page->groups[page->group_count];
			memcpy(&group->identifier, data, sizeof(uint16_t));
			group->identifier = le16toh(group->identifier);
			group_open = true;
			expected_tag = NSM_ISSU_SUBCOMPONENT_IDENTIFIER_INDEX;
			break;
		case NSM_ISSU_SUBCOMPONENT_IDENTIFIER_INDEX:
		case NSM_ISSU_SUBCOMPONENT_ISSU_CAPABILITY:
		case NSM_ISSU_SUBCOMPONENT_ISSU_COMPATIBILITY_VERSION:
		case NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST_SIZE:
		case NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST:
			/* Tags 3 to 7 follow tag 2 in order, each once */
			if (!group_open || tag != expected_tag || !valid) {
				return NSM_SW_ERROR_DATA;
			}
			if (tag == NSM_ISSU_SUBCOMPONENT_IDENTIFIER_INDEX) {
				if (data_len < sizeof(uint8_t)) {
					return NSM_SW_ERROR_DATA;
				}
				group->identifier_index = data[0];
			} else if (tag ==
				   NSM_ISSU_SUBCOMPONENT_ISSU_CAPABILITY) {
				/* An unknown capability invalidates the
				 * inventory */
				if (data_len < sizeof(uint8_t) ||
				    data[0] > NSM_ISSU_CAPABLE) {
					return NSM_SW_ERROR_DATA;
				}
				group->issu_capability = data[0];
			} else if (
			    tag ==
			    NSM_ISSU_SUBCOMPONENT_ISSU_COMPATIBILITY_VERSION) {
				if (data_len < sizeof(uint8_t)) {
					return NSM_SW_ERROR_DATA;
				}
				group->issu_compatibility_version = data[0];
			} else if (
			    tag ==
			    NSM_ISSU_SUBCOMPONENT_COMPATIBILITY_DIGEST_SIZE) {
				if (data_len < sizeof(uint16_t)) {
					return NSM_SW_ERROR_DATA;
				}
				memcpy(&group->digest_size, data,
				       sizeof(uint16_t));
				group->digest_size =
				    le16toh(group->digest_size);
			} else {
				/* B = 0: encoded length >= Digest Size, only
				 * the first Digest Size bytes are the digest.
				 * B = 1: Length equals Digest Size (an empty
				 * digest is Length 0) */
				if (group->digest_size > data_len ||
				    group->digest_size >
					NSM_ISSU_SUBCOMPONENT_DIGEST_MAX_SIZE ||
				    (byte_length != 0 &&
				     data_len != group->digest_size)) {
					return NSM_SW_ERROR_DATA;
				}
				group->digest_field_length = data_len;
				group->digest_exact_length = byte_length != 0;
				memcpy(group->digest, data, group->digest_size);
				group_open = false;
				page->group_count++;
			}
			expected_tag++;
			break;
		case NSM_PAGINATED_AGGREGATE_SEQUENCE_TOKEN:
			/* Last record of every page, never inside a group:
			 * B = 0 and a 4-byte value */
			if (!last || group_open || !valid || byte_length != 0 ||
			    data_len != sizeof(uint32_t)) {
				return NSM_SW_ERROR_DATA;
			}
			memcpy(&page->sequence_token, data, sizeof(uint32_t));
			page->sequence_token = le32toh(page->sequence_token);
			have_token = true;
			break;
		default:
			/* UUID, Timestamp and unknown tags are skipped */
			DBG2(printf("Skipping record tag 0x%02x (len %u)\n",
				    tag, data_len);)
			break;
		}
	}

	/* The token is refused inside a group and is the last record, so a
	 * page that has it does not end inside a group */
	if (!have_token) {
		DBGE(printf("Page without Sequence Token\n");)
		return NSM_SW_ERROR_DATA;
	}
	if (initial_page && !page->has_count) {
		DBGE(printf("Initial page without Subcomponent Count\n");)
		return NSM_SW_ERROR_DATA;
	}
	if (payload_size != 0) {
		/* The Sequence Token record ends the page */
		DBGE(printf("%u bytes after the Sequence Token\n",
			    (uint32_t)payload_size);)
		return NSM_SW_ERROR_DATA;
	}

	return NSM_SW_SUCCESS;
}

/* True when a sorts before b by classification, identifier, index */
static bool issu_identity_precedes(const struct nsm_issu_component_identity *a,
				   const struct nsm_issu_component_identity *b)
{
	if (a->classification != b->classification) {
		return a->classification < b->classification;
	}
	if (a->identifier != b->identifier) {
		return a->identifier < b->identifier;
	}
	return a->index < b->index;
}

int encode_nsm_issu_state_change_event(
    uint8_t instance_id, bool ackr, uint8_t transition, uint32_t operation_id,
    uint8_t component_count,
    const struct nsm_issu_component_identity *components, struct nsm_msg *msg)
{
	if (msg == NULL || components == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (transition > NSM_ISSU_TRANSITION_ENDED || operation_id == 0 ||
	    component_count == 0 ||
	    component_count > NSM_ISSU_EVENT_MAX_COMPONENTS) {
		return NSM_SW_ERROR_DATA;
	}
	/* The identities are unique and sorted */
	for (size_t i = 1; i < component_count; i++) {
		if (!issu_identity_precedes(&components[i - 1],
					    &components[i])) {
			return NSM_SW_ERROR_DATA;
		}
	}

	uint8_t data[NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN +
		     NSM_ISSU_EVENT_MAX_COMPONENTS *
			 sizeof(struct nsm_issu_component_identity)];
	struct nsm_issu_state_change_event_payload *payload =
	    (struct nsm_issu_state_change_event_payload *)data;
	payload->transition = transition;
	payload->operation_id = htole32(operation_id);
	payload->component_count = component_count;
	for (size_t i = 0; i < component_count; i++) {
		payload->components[i].classification =
		    htole16(components[i].classification);
		payload->components[i].identifier =
		    htole16(components[i].identifier);
		payload->components[i].index = components[i].index;
	}

	const uint8_t data_size =
	    NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN +
	    component_count * sizeof(struct nsm_issu_component_identity);
	return encode_nsm_event(instance_id, NSM_TYPE_FIRMWARE, ackr,
				NSM_EVENT_VERSION, NSM_ISSU_STATE_CHANGE_EVENT,
				NSM_GENERAL_EVENT_CLASS, 0, data_size, data,
				msg);
}

int decode_nsm_issu_state_change_event(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *transition,
    uint32_t *operation_id, uint8_t *component_count,
    struct nsm_issu_component_identity *components)
{
	if (msg == NULL || transition == NULL || operation_id == NULL ||
	    component_count == NULL || components == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	uint16_t event_state = 0;
	uint8_t data_size = 0;
	uint8_t data[NSM_EVENT_DATA_MAX_LEN];
	int rc = decode_nsm_event_with_data(
	    msg, msg_len, NSM_ISSU_STATE_CHANGE_EVENT, NSM_GENERAL_EVENT_CLASS,
	    &event_state, &data_size, data);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	/* A General-class event of this version carries no event state */
	const struct nsm_event *event = (const struct nsm_event *)msg->payload;
	if (event->version != NSM_EVENT_VERSION || event_state != 0) {
		return NSM_SW_ERROR_DATA;
	}
	if (data_size < NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN) {
		return NSM_SW_ERROR_LENGTH;
	}

	const struct nsm_issu_state_change_event_payload *payload =
	    (const struct nsm_issu_state_change_event_payload *)data;
	if (payload->component_count == 0 ||
	    payload->component_count > NSM_ISSU_EVENT_MAX_COMPONENTS) {
		return NSM_SW_ERROR_DATA;
	}
	if (data_size != NSM_ISSU_STATE_CHANGE_EVENT_FIXED_LEN +
			     payload->component_count *
				 sizeof(struct nsm_issu_component_identity)) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (payload->transition > NSM_ISSU_TRANSITION_ENDED) {
		return NSM_SW_ERROR_DATA;
	}
	const uint32_t id = le32toh(payload->operation_id);
	if (id == 0) {
		return NSM_SW_ERROR_DATA;
	}

	for (size_t i = 0; i < payload->component_count; i++) {
		components[i].classification =
		    le16toh(payload->components[i].classification);
		components[i].identifier =
		    le16toh(payload->components[i].identifier);
		components[i].index = payload->components[i].index;
		/* The identities are unique and sorted */
		if (i > 0 && !issu_identity_precedes(&components[i - 1],
						     &components[i])) {
			return NSM_SW_ERROR_DATA;
		}
	}
	*transition = payload->transition;
	*operation_id = id;
	*component_count = payload->component_count;

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_irreversible_config_req(
    uint8_t instance_id,
    const struct nsm_firmware_irreversible_config_req *fw_req,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_firmware_irreversible_config_req_command *request =
	    (struct nsm_firmware_irreversible_config_req_command *)msg->payload;
	request->hdr.command = NSM_FW_IRREVERSABLE_CONFIGURATION;
	request->hdr.data_size =
	    sizeof(struct nsm_firmware_irreversible_config_req);
	memcpy(&request->irreversible_cfg_req, fw_req,
	       sizeof(struct nsm_firmware_irreversible_config_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_irreversible_config_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_firmware_irreversible_config_req *fw_req)
{
	if (msg == NULL || fw_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_firmware_irreversible_config_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_irreversible_config_req_command *request =
	    (struct nsm_firmware_irreversible_config_req_command *)msg->payload;
	if (request->hdr.data_size < sizeof(*fw_req)) {
		return NSM_SW_ERROR_DATA;
	}

	*fw_req = request->irreversible_cfg_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_irreversible_config_request_0_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_firmware_irreversible_config_request_0_resp *cfg_resp,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_FW_IRREVERSABLE_CONFIGURATION, msg);
	}

	struct nsm_firmware_irreversible_config_request_0_resp_command
	    *response =
		(struct nsm_firmware_irreversible_config_request_0_resp_command
		     *)msg->payload;
	response->hdr.command = NSM_FW_IRREVERSABLE_CONFIGURATION;
	response->hdr.completion_code = cc;

	uint16_t msg_size =
	    sizeof(struct nsm_common_resp) +
	    sizeof(struct nsm_firmware_irreversible_config_request_0_resp);

	response->hdr.data_size = htole16(msg_size);

	memcpy(&(response->irreversible_cfg_query), cfg_resp,
	       sizeof(struct nsm_firmware_irreversible_config_request_0_resp));

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_irreversible_config_request_1_resp(uint8_t instance_id,
							   uint8_t cc,
							   uint16_t reason_code,
							   struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_FW_IRREVERSABLE_CONFIGURATION, msg);
	}

	struct nsm_firmware_irreversible_config_request_1_resp_command
	    *response =
		(struct nsm_firmware_irreversible_config_request_1_resp_command
		     *)msg->payload;
	response->hdr.command = NSM_FW_IRREVERSABLE_CONFIGURATION;
	response->hdr.completion_code = cc;

	uint16_t msg_size = sizeof(struct nsm_common_resp);

	response->hdr.data_size = htole16(msg_size);

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_irreversible_config_request_2_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_firmware_irreversible_config_request_2_resp *cfg_resp,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_FW_IRREVERSABLE_CONFIGURATION, msg);
	}

	struct nsm_firmware_irreversible_config_request_2_resp_command
	    *response =
		(struct nsm_firmware_irreversible_config_request_2_resp_command
		     *)msg->payload;
	response->hdr.command = NSM_FW_IRREVERSABLE_CONFIGURATION;
	response->hdr.completion_code = cc;

	uint16_t msg_size =
	    sizeof(struct nsm_common_resp) +
	    sizeof(struct nsm_firmware_irreversible_config_request_2_resp);

	response->hdr.data_size = htole16(msg_size);

	memcpy(&(response->irreversible_cfg_enable_response), cfg_resp,
	       sizeof(struct nsm_firmware_irreversible_config_request_2_resp));

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_irreversible_config_request_0_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code,
    struct nsm_firmware_irreversible_config_request_0_resp *cfg_resp)
{
	if (msg == NULL || cfg_resp == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(
		    struct nsm_firmware_irreversible_config_request_0_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_irreversible_config_request_0_resp_command *resp =
	    (struct nsm_firmware_irreversible_config_request_0_resp_command *)
		msg->payload;

	memcpy(cfg_resp, &(resp->irreversible_cfg_query),
	       sizeof(struct nsm_firmware_irreversible_config_request_0_resp));

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_irreversible_config_request_1_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr)) {
		return NSM_SW_ERROR_LENGTH;
	}

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_irreversible_config_request_2_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code,
    struct nsm_firmware_irreversible_config_request_2_resp *cfg_resp)
{
	if (msg == NULL || cfg_resp == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(
		    struct nsm_firmware_irreversible_config_request_2_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_irreversible_config_request_2_resp_command *resp =
	    (struct nsm_firmware_irreversible_config_request_2_resp_command *)
		msg->payload;

	memcpy(cfg_resp, &(resp->irreversible_cfg_enable_response),
	       sizeof(struct nsm_firmware_irreversible_config_request_2_resp));

	return NSM_SW_SUCCESS;
}

int decode_nsm_code_auth_key_perm_query_req(
    const struct nsm_msg *msg, size_t msg_len,
    uint16_t *component_classification, uint16_t *component_identifier,
    uint8_t *component_classification_index)
{
	if (msg == NULL || component_classification == NULL ||
	    component_identifier == NULL ||
	    component_classification_index == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_code_auth_key_perm_query_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_code_auth_key_perm_query_req *req =
	    (struct nsm_code_auth_key_perm_query_req *)msg->payload;
	if (req->hdr.data_size <
	    sizeof(struct nsm_code_auth_key_perm_query_req) -
		NSM_REQUEST_CONVENTION_LEN) {
		return NSM_SW_ERROR_DATA;
	}
	*component_classification = req->component_classification;
	*component_identifier = req->component_identifier;
	*component_classification_index = req->component_classification_index;

	return NSM_SW_SUCCESS;
}

int encode_nsm_code_auth_key_perm_query_req(
    uint8_t instance_id, uint16_t component_classification,
    uint16_t component_identifier, uint8_t component_classification_index,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_code_auth_key_perm_query_req *req =
	    (struct nsm_code_auth_key_perm_query_req *)msg->payload;
	req->hdr.command = NSM_FW_QUERY_CODE_AUTH_KEY_PERM;
	req->hdr.data_size =
	    htole16(sizeof(struct nsm_code_auth_key_perm_query_req) -
		    NSM_REQUEST_CONVENTION_LEN);
	req->component_classification = component_classification;
	req->component_identifier = component_identifier;
	req->component_classification_index = component_classification_index;

	return NSM_SUCCESS;
}

int decode_nsm_code_auth_key_perm_query_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *active_component_key_index,
    uint16_t *pending_component_key_index, uint8_t *permission_bitmap_length,
    uint8_t *active_component_key_perm_bitmap,
    uint8_t *pending_component_key_perm_bitmap, uint8_t *efuse_key_perm_bitmap,
    uint8_t *pending_efuse_key_perm_bitmap)
{
	if (msg == NULL || active_component_key_index == NULL ||
	    pending_component_key_index == NULL ||
	    permission_bitmap_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_code_auth_key_perm_query_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	size_t expected_bitmap_length =
	    msg_len - sizeof(struct nsm_msg_hdr) -
	    sizeof(struct nsm_code_auth_key_perm_query_resp);
	struct nsm_code_auth_key_perm_query_resp *resp =
	    (struct nsm_code_auth_key_perm_query_resp *)msg->payload;
	if (expected_bitmap_length !=
	    (size_t)resp->permission_bitmap_length * 4u) {
		return NSM_SW_ERROR_LENGTH;
	}
	*active_component_key_index = resp->active_component_key_index;
	*pending_component_key_index = resp->pending_component_key_index;
	*permission_bitmap_length = resp->permission_bitmap_length;
	if (active_component_key_perm_bitmap != NULL) {
		const uint8_t *bitmap_ptr =
		    msg->payload +
		    sizeof(struct nsm_code_auth_key_perm_query_resp);
		memcpy(active_component_key_perm_bitmap, bitmap_ptr,
		       resp->permission_bitmap_length);
	}
	if (pending_component_key_perm_bitmap != NULL) {
		const uint8_t *bitmap_ptr =
		    msg->payload +
		    sizeof(struct nsm_code_auth_key_perm_query_resp) +
		    resp->permission_bitmap_length;
		memcpy(pending_component_key_perm_bitmap, bitmap_ptr,
		       resp->permission_bitmap_length);
	}
	if (efuse_key_perm_bitmap != NULL) {
		const uint8_t *bitmap_ptr =
		    msg->payload +
		    sizeof(struct nsm_code_auth_key_perm_query_resp) +
		    resp->permission_bitmap_length * 2u;
		memcpy(efuse_key_perm_bitmap, bitmap_ptr,
		       resp->permission_bitmap_length);
	}
	if (pending_efuse_key_perm_bitmap != NULL) {
		const uint8_t *bitmap_ptr =
		    msg->payload +
		    sizeof(struct nsm_code_auth_key_perm_query_resp) +
		    resp->permission_bitmap_length * 3u;
		memcpy(pending_efuse_key_perm_bitmap, bitmap_ptr,
		       resp->permission_bitmap_length);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_code_auth_key_perm_query_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    uint16_t active_component_key_index, uint16_t pending_component_key_index,
    uint8_t permission_bitmap_length, uint8_t *active_component_key_perm_bitmap,
    uint8_t *pending_component_key_perm_bitmap, uint8_t *efuse_key_perm_bitmap,
    uint8_t *pending_efuse_key_perm_bitmap, struct nsm_msg *msg)
{
	if (msg == NULL || (permission_bitmap_length != 0 &&
			    (active_component_key_perm_bitmap == NULL ||
			     pending_component_key_perm_bitmap == NULL ||
			     efuse_key_perm_bitmap == NULL ||
			     pending_efuse_key_perm_bitmap == NULL))) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_FW_QUERY_CODE_AUTH_KEY_PERM, msg);
	}

	struct nsm_code_auth_key_perm_query_resp *resp =
	    (struct nsm_code_auth_key_perm_query_resp *)msg->payload;
	resp->hdr.command = NSM_FW_QUERY_CODE_AUTH_KEY_PERM;
	resp->hdr.completion_code = cc;
	resp->hdr.data_size =
	    htole16(sizeof(struct nsm_code_auth_key_perm_query_resp) -
		    NSM_RESPONSE_CONVENTION_LEN) +
	    permission_bitmap_length;
	resp->active_component_key_index = active_component_key_index;
	resp->pending_component_key_index = pending_component_key_index;
	resp->permission_bitmap_length = permission_bitmap_length;
	uint8_t *bitmap_ptr =
	    msg->payload + sizeof(struct nsm_code_auth_key_perm_query_resp);
	memcpy(bitmap_ptr, active_component_key_perm_bitmap,
	       permission_bitmap_length);
	bitmap_ptr += permission_bitmap_length;
	memcpy(bitmap_ptr, pending_component_key_perm_bitmap,
	       permission_bitmap_length);
	bitmap_ptr += permission_bitmap_length;
	memcpy(bitmap_ptr, efuse_key_perm_bitmap, permission_bitmap_length);
	bitmap_ptr += permission_bitmap_length;
	memcpy(bitmap_ptr, pending_efuse_key_perm_bitmap,
	       permission_bitmap_length);

	return NSM_SW_SUCCESS;
}

int decode_nsm_code_auth_key_perm_update_req(
    const struct nsm_msg *msg, size_t msg_len,
    enum nsm_code_auth_key_perm_request_type *request_type,
    uint16_t *component_classification, uint16_t *component_identifier,
    uint8_t *component_classification_index, uint64_t *nonce,
    uint8_t *permission_bitmap_length, uint8_t *permission_bitmap)
{
	if (msg == NULL || request_type == NULL ||
	    component_classification == NULL || component_identifier == NULL ||
	    component_classification_index == NULL || nonce == NULL ||
	    permission_bitmap_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	size_t expected_bitmap_length =
	    msg_len - sizeof(struct nsm_msg_hdr) -
	    sizeof(struct nsm_code_auth_key_perm_update_req);
	struct nsm_code_auth_key_perm_update_req *req =
	    (struct nsm_code_auth_key_perm_update_req *)msg->payload;
	if (expected_bitmap_length != req->permission_bitmap_length) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (req->request_type !=
		NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_MOST_RESTRICTIVE_VALUE &&
	    req->request_type !=
		NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_SPECIFIED_VALUE) {
		return NSM_SW_ERROR_DATA;
	}
	*request_type = req->request_type;
	*component_classification = req->component_classification;
	*component_identifier = req->component_identifier;
	*component_classification_index = req->component_classification_index;
	*nonce = req->nonce;
	*permission_bitmap_length = req->permission_bitmap_length;
	if (permission_bitmap != NULL) {
		const uint8_t *bitmap_ptr =
		    msg->payload +
		    sizeof(struct nsm_code_auth_key_perm_update_req);
		memcpy(permission_bitmap, bitmap_ptr, expected_bitmap_length);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_code_auth_key_perm_update_req(
    uint8_t instance_id, enum nsm_code_auth_key_perm_request_type request_type,
    uint16_t component_classification, uint16_t component_identifier,
    uint8_t component_classification_index, uint64_t nonce,
    uint8_t permission_bitmap_length, uint8_t *permission_bitmap,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (request_type !=
		NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_MOST_RESTRICTIVE_VALUE &&
	    request_type !=
		NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_SPECIFIED_VALUE) {
		return NSM_SW_ERROR_DATA;
	}
	if (request_type ==
		NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_MOST_RESTRICTIVE_VALUE &&
	    permission_bitmap_length != 0) {
		return NSM_SW_ERROR_DATA;
	}
	if (request_type ==
		NSM_CODE_AUTH_KEY_PERM_REQUEST_TYPE_SPECIFIED_VALUE &&
	    (permission_bitmap_length == 0 || permission_bitmap == NULL)) {
		return NSM_SW_ERROR_DATA;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_code_auth_key_perm_update_req *req =
	    (struct nsm_code_auth_key_perm_update_req *)msg->payload;
	req->hdr.command = NSM_FW_UPDATE_CODE_AUTH_KEY_PERM;
	req->hdr.data_size =
	    htole16(sizeof(struct nsm_code_auth_key_perm_update_req) -
		    NSM_REQUEST_CONVENTION_LEN + permission_bitmap_length);
	req->request_type = request_type;
	req->component_classification = component_classification;
	req->component_identifier = component_identifier;
	req->component_classification_index = component_classification_index;
	req->nonce = nonce;
	req->permission_bitmap_length = permission_bitmap_length;
	if (permission_bitmap_length != 0) {
		uint8_t *bitmap_ptr =
		    msg->payload +
		    sizeof(struct nsm_code_auth_key_perm_update_req);
		memcpy(bitmap_ptr, permission_bitmap, permission_bitmap_length);
	}

	return NSM_SUCCESS;
}

int decode_nsm_code_auth_key_perm_update_resp(const struct nsm_msg *msg,
					      size_t msg_len, uint8_t *cc,
					      uint16_t *reason_code,
					      uint32_t *update_method)
{
	if (msg == NULL || update_method == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}
	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_code_auth_key_perm_update_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_code_auth_key_perm_update_resp *resp =
	    (struct nsm_code_auth_key_perm_update_resp *)msg->payload;
	if (resp->hdr.data_size <
	    sizeof(struct nsm_code_auth_key_perm_update_resp) -
		NSM_RESPONSE_CONVENTION_LEN) {
		return NSM_SW_ERROR_DATA;
	}
	*update_method = resp->update_method;

	return NSM_SW_SUCCESS;
}

int encode_nsm_code_auth_key_perm_update_resp(uint8_t instance_id, uint8_t cc,
					      uint16_t reason_code,
					      uint32_t update_method,
					      struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_FW_UPDATE_CODE_AUTH_KEY_PERM, msg);
	}

	struct nsm_code_auth_key_perm_update_resp *resp =
	    (struct nsm_code_auth_key_perm_update_resp *)msg->payload;
	resp->hdr.command = NSM_FW_UPDATE_CODE_AUTH_KEY_PERM;
	resp->hdr.completion_code = cc;
	resp->hdr.data_size =
	    htole16(sizeof(struct nsm_code_auth_key_perm_update_resp) -
		    NSM_RESPONSE_CONVENTION_LEN);
	resp->update_method = update_method;

	return NSM_SW_SUCCESS;
}

int encode_nsm_query_firmware_security_version_number_req(
    uint8_t instance_id,
    const struct nsm_firmware_security_version_number_req *fw_req,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_firmware_security_version_number_req_command *request =
	    (struct nsm_firmware_security_version_number_req_command *)
		msg->payload;
	request->hdr.command = NSM_FW_QUERY_MIN_SECURITY_VERSION_NUMBER;
	request->hdr.data_size =
	    sizeof(struct nsm_firmware_security_version_number_req);
	memcpy(&request->fq_req, fw_req,
	       sizeof(struct nsm_firmware_security_version_number_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_query_firmware_security_version_number_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_firmware_security_version_number_req *fw_req)
{
	if (msg == NULL || fw_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(
		    struct nsm_firmware_security_version_number_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_security_version_number_req_command *request =
	    (struct nsm_firmware_security_version_number_req_command *)
		msg->payload;
	if (request->hdr.data_size < sizeof(*fw_req)) {
		return NSM_SW_ERROR_DATA;
	}

	*fw_req = request->fq_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_query_firmware_security_version_number_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_firmware_security_version_number_resp *sec_info,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_FW_QUERY_MIN_SECURITY_VERSION_NUMBER,
		    msg);
	}

	struct nsm_firmware_security_version_number_resp_command *response =
	    (struct nsm_firmware_security_version_number_resp_command *)
		msg->payload;
	response->hdr.command = NSM_FW_QUERY_MIN_SECURITY_VERSION_NUMBER;
	response->hdr.completion_code = cc;

	uint16_t msg_size =
	    sizeof(struct nsm_common_resp) +
	    sizeof(struct nsm_firmware_security_version_number_resp);

	response->hdr.data_size = htole16(msg_size);

	memcpy(&(response->sec_ver_resp), sec_info,
	       sizeof(struct nsm_firmware_security_version_number_resp));

	return NSM_SW_SUCCESS;
}

int decode_nsm_query_firmware_security_version_number_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code,
    struct nsm_firmware_security_version_number_resp *sec_resp)
{
	if (msg == NULL || sec_resp == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(
		    struct nsm_firmware_security_version_number_resp_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_security_version_number_resp_command *resp =
	    (struct nsm_firmware_security_version_number_resp_command *)
		msg->payload;

	memcpy(sec_resp, &(resp->sec_ver_resp),
	       sizeof(struct nsm_firmware_security_version_number_resp));

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_update_sec_ver_req(
    uint8_t instance_id,
    const struct nsm_firmware_update_min_sec_ver_req *fw_req,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_firmware_update_min_sec_ver_req_command *request =
	    (struct nsm_firmware_update_min_sec_ver_req_command *)msg->payload;
	request->hdr.command = NSM_FW_UPDATE_MIN_SECURITY_VERSION_NUMBER;
	request->hdr.data_size =
	    sizeof(struct nsm_firmware_update_min_sec_ver_req);
	memcpy(&request->ver_update_req, fw_req,
	       sizeof(struct nsm_firmware_update_min_sec_ver_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_update_sec_ver_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_firmware_update_min_sec_ver_req *fw_req)
{
	if (msg == NULL || fw_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_firmware_update_min_sec_ver_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_update_min_sec_ver_req_command *request =
	    (struct nsm_firmware_update_min_sec_ver_req_command *)msg->payload;
	if (request->hdr.data_size < sizeof(*fw_req)) {
		return NSM_SW_ERROR_DATA;
	}

	*fw_req = request->ver_update_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_update_sec_ver_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_firmware_update_min_sec_ver_resp *sec_resp, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_FW_UPDATE_MIN_SECURITY_VERSION_NUMBER,
		    msg);
	}

	struct nsm_firmware_update_min_sec_ver_resp_command *response =
	    (struct nsm_firmware_update_min_sec_ver_resp_command *)msg->payload;
	response->hdr.command = NSM_FW_UPDATE_MIN_SECURITY_VERSION_NUMBER;
	response->hdr.completion_code = cc;

	uint16_t msg_size = sizeof(struct nsm_common_resp) +
			    sizeof(struct nsm_firmware_update_min_sec_ver_resp);

	response->hdr.data_size = htole16(msg_size);

	memcpy(&(response->sec_ver_resp), sec_resp,
	       sizeof(struct nsm_firmware_update_min_sec_ver_resp));

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_update_sec_ver_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code,
    struct nsm_firmware_update_min_sec_ver_resp *sec_resp)
{
	if (msg == NULL || sec_resp == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_firmware_update_min_sec_ver_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_update_min_sec_ver_resp_command *resp =
	    (struct nsm_firmware_update_min_sec_ver_resp_command *)msg->payload;

	memcpy(sec_resp, &(resp->sec_ver_resp),
	       sizeof(struct nsm_firmware_update_min_sec_ver_resp));

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_set_rot_property_req(
    uint8_t instance_id, const struct nsm_firmware_set_rot_property_req *fw_req,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_firmware_set_rot_property_req_command *request =
	    (struct nsm_firmware_set_rot_property_req_command *)msg->payload;
	request->hdr.command = NSM_FW_SET_ROT_PROPERTY;
	request->hdr.data_size =
	    sizeof(struct nsm_firmware_set_rot_property_req);

	// Convert multi-byte fields to little-endian for wire format
	request->rot_property_req.component_classification =
	    htole16(fw_req->component_classification);
	request->rot_property_req.component_identifier =
	    htole16(fw_req->component_identifier);
	request->rot_property_req.component_classification_index =
	    fw_req->component_classification_index;
	request->rot_property_req.property = fw_req->property;
	request->rot_property_req.argument_length = fw_req->argument_length;
	memcpy(request->rot_property_req.argument_data, fw_req->argument_data,
	       sizeof(fw_req->argument_data));

	// Convert AP SKU ID to little-endian if this is an AP SKU ID property
	if (request->rot_property_req.property == NSM_ROT_PROPERTY_AP_SKU_ID) {
		uint32_t sku_id;
		memcpy(&sku_id, request->rot_property_req.argument_data,
		       sizeof(uint32_t));
		sku_id = htole32(sku_id);
		memcpy(request->rot_property_req.argument_data, &sku_id,
		       sizeof(uint32_t));
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_set_rot_property_req_by_params(
    uint8_t instance_id, uint16_t classification, uint16_t identifier,
    uint8_t index, uint8_t property, const uint8_t *argument_data,
    uint8_t argument_length, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (argument_data == NULL || argument_length == 0) {
		return NSM_SW_ERROR_DATA;
	}
	struct nsm_firmware_set_rot_property_req req = {0};
	if (argument_length > sizeof(req.argument_data)) {
		return NSM_SW_ERROR_DATA;
	}

	req.component_classification = classification;
	req.component_identifier = identifier;
	req.component_classification_index = index;
	req.property = property;
	req.argument_length = argument_length;
	memcpy(req.argument_data, argument_data, argument_length);
	return encode_nsm_firmware_set_rot_property_req(instance_id, &req, msg);
}

int decode_nsm_firmware_set_rot_property_resp(const struct nsm_msg *msg,
					      size_t msg_len, uint8_t *cc,
					      uint16_t *reason_code)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_firmware_set_rot_property_resp_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_set_rot_property_resp(uint8_t instance_id, uint8_t cc,
					      uint16_t reason_code,
					      struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_FW_SET_ROT_PROPERTY, msg);
	}

	struct nsm_firmware_set_rot_property_resp_command *response =
	    (struct nsm_firmware_set_rot_property_resp_command *)msg->payload;
	response->hdr.command = NSM_FW_SET_ROT_PROPERTY;
	response->hdr.completion_code = cc;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_cak_install_req(
    uint8_t instance_id, const struct nsm_dot_cak_install_req *dot_cak_req,
    struct nsm_msg *msg)
{
	if (msg == NULL || dot_cak_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_cak_install_req_command *request =
	    (struct nsm_dot_cak_install_req_command *)msg->payload;
	request->hdr.command = NSM_FW_DOT_CAK_INSTALL;
	request->hdr.reserved1 = 0;
	request->hdr.reserved2 = 0;

	request->hdr.data_size =
	    htole16(sizeof(struct nsm_dot_cak_install_req));

	memcpy(&(request->dot_cak_install_req), dot_cak_req,
	       sizeof(struct nsm_dot_cak_install_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_cak_install_req(const struct nsm_msg *msg, size_t msg_len,
				   struct nsm_dot_cak_install_req *dot_cak_req)
{
	if (msg == NULL || dot_cak_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_cak_install_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_cak_install_req_command *request =
	    (struct nsm_dot_cak_install_req_command *)msg->payload;

	*dot_cak_req = request->dot_cak_install_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_cak_install_resp(uint8_t instance_id, uint8_t cc,
				    uint16_t reason_code, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_FW_DOT_CAK_INSTALL, msg);
	}

	struct nsm_common_resp *response =
	    (struct nsm_common_resp *)msg->payload;
	response->command = NSM_FW_DOT_CAK_INSTALL;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = 0; // No additional data for DOT CAK Install

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_cak_install_resp(const struct nsm_msg *msg, size_t msg_len,
				    uint8_t *cc, uint16_t *reason_code)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	*reason_code = ERR_NULL;

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_common_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_cak_bypass_req(uint8_t instance_id, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	nsm_dot_cak_bypass_req *request =
	    (nsm_dot_cak_bypass_req *)msg->payload;
	request->command = NSM_FW_DOT_CAK_BYPASS;
	request->reserved1 = 0;
	request->reserved2 = 0;
	request->data_size = 0;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_cak_bypass_req(const struct nsm_msg *msg, size_t msg_len)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(nsm_dot_cak_bypass_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_cak_bypass_resp(uint8_t instance_id, uint8_t cc,
				   uint16_t reason_code, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_FW_DOT_CAK_BYPASS, msg);
	}

	nsm_dot_cak_bypass_resp *response =
	    (nsm_dot_cak_bypass_resp *)msg->payload;
	response->command = NSM_FW_DOT_CAK_BYPASS;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = 0;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_cak_bypass_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	*reason_code = ERR_NULL;

	return NSM_SW_SUCCESS;
}

int encode_nsm_firmware_image_copy_control_req(
    uint8_t instance_id,
    const struct nsm_firmware_image_copy_control_req *fw_req,
    const struct nsm_firmware_image_copy_component_entry *component_entries,
    struct nsm_msg *msg)
{
	if (msg == NULL || fw_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	// Validate component_entries if component_count > 0
	if (fw_req->component_count > 0 && component_entries == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_firmware_image_copy_control_req_command *request =
	    (struct nsm_firmware_image_copy_control_req_command *)msg->payload;
	request->hdr.command = NSM_FW_IMAGE_COPY_CONTROL;
	request->hdr.data_size =
	    htole16(sizeof(struct nsm_firmware_image_copy_control_req) +
		    (fw_req->component_count *
		     sizeof(struct nsm_firmware_image_copy_component_entry)));
	memcpy(&request->image_copy_control_req, fw_req,
	       sizeof(struct nsm_firmware_image_copy_control_req));

	// Encode component entries if present
	if (fw_req->component_count > 0) {
		uint8_t *component_data =
		    msg->payload + sizeof(struct nsm_common_req) +
		    sizeof(struct nsm_firmware_image_copy_control_req);

		for (uint8_t i = 0; i < fw_req->component_count; ++i) {
			struct nsm_firmware_image_copy_component_entry *entry =
			    (struct nsm_firmware_image_copy_component_entry *)
				component_data;

			entry->component_classification = htole16(
			    component_entries[i].component_classification);
			entry->component_identifier =
			    htole16(component_entries[i].component_identifier);
			entry->component_classification_index =
			    component_entries[i].component_classification_index;

			component_data += sizeof(
			    struct nsm_firmware_image_copy_component_entry);
		}
	}

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_image_copy_control_query_progress_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code,
    struct nsm_firmware_image_copy_control_query_progress_resp
	*image_copy_control_query)
{
	if (msg == NULL || image_copy_control_query == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(
		    struct
		    nsm_firmware_image_copy_control_query_progress_resp_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_firmware_image_copy_control_query_progress_resp_command
	    *resp =
		(struct
		 nsm_firmware_image_copy_control_query_progress_resp_command *)
		    msg->payload;

	memcpy(
	    image_copy_control_query, &(resp->image_copy_control_query),
	    sizeof(struct nsm_firmware_image_copy_control_query_progress_resp));

	return NSM_SW_SUCCESS;
}

int decode_nsm_firmware_image_copy_control_initiate_copy_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr)) {
		return NSM_SW_ERROR_LENGTH;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_lock_req(uint8_t instance_id,
			    const struct nsm_dot_lock_req *dot_lock_req,
			    struct nsm_msg *msg)
{
	if (msg == NULL || dot_lock_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_lock_req_command *request =
	    (struct nsm_dot_lock_req_command *)msg->payload;

	request->hdr.command = NSM_FW_DOT_LOCK;
	request->hdr.reserved1 = 0;
	request->hdr.reserved2 = 0;
	request->hdr.data_size = htole16(sizeof(struct nsm_dot_lock_req));

	memcpy(&(request->dot_lock_req), dot_lock_req,
	       sizeof(struct nsm_dot_lock_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_lock_req(const struct nsm_msg *msg, size_t msg_len,
			    struct nsm_dot_lock_req *dot_lock_req)
{
	if (msg == NULL || dot_lock_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_lock_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_lock_req_command *request =
	    (struct nsm_dot_lock_req_command *)msg->payload;

	*dot_lock_req = request->dot_lock_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_lock_resp(uint8_t instance_id, uint8_t cc,
			     uint16_t reason_code, const uint8_t *dot_blob,
			     struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code, NSM_FW_DOT_LOCK,
					  msg);
	}

	struct nsm_dot_lock_resp *response =
	    (struct nsm_dot_lock_resp *)msg->payload;
	response->command = NSM_FW_DOT_LOCK;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = htole16(DOT_BLOB_SIZE);

	if (dot_blob != NULL) {
		memcpy(response->dot_blob, dot_blob, DOT_BLOB_SIZE);
	} else {
		memset(response->dot_blob, 0, DOT_BLOB_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_lock_resp(const struct nsm_msg *msg, size_t msg_len,
			     uint8_t *cc, uint16_t *reason_code,
			     uint8_t *dot_blob)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	*reason_code = ERR_NULL;

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_dot_lock_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_lock_resp *response =
	    (struct nsm_dot_lock_resp *)msg->payload;

	if (dot_blob != NULL) {
		memcpy(dot_blob, response->dot_blob, DOT_BLOB_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_unlock_challenge_req(
    uint8_t instance_id,
    const struct nsm_dot_unlock_challenge_req *unlock_challenge_req,
    struct nsm_msg *msg)
{
	if (msg == NULL || unlock_challenge_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_unlock_challenge_req_command *request =
	    (struct nsm_dot_unlock_challenge_req_command *)msg->payload;

	request->hdr.command = NSM_FW_DOT_UNLOCK_CHALLENGE;
	request->hdr.reserved1 = 0;
	request->hdr.data_size =
	    htole16(sizeof(struct nsm_dot_unlock_challenge_req));
	request->hdr.reserved2 = 0;

	request->unlock_challenge_req.unlock_type =
	    htole32(unlock_challenge_req->unlock_type);

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_unlock_challenge_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_dot_unlock_challenge_req *unlock_challenge_req)
{
	if (msg == NULL || unlock_challenge_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_unlock_challenge_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_unlock_challenge_req_command *request =
	    (struct nsm_dot_unlock_challenge_req_command *)msg->payload;

	unlock_challenge_req->unlock_type =
	    le32toh(request->unlock_challenge_req.unlock_type);

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_unlock_challenge_resp(uint8_t instance_id, uint8_t cc,
					 uint16_t reason_code,
					 const uint8_t *challenge,
					 struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_FW_DOT_UNLOCK_CHALLENGE, msg);
	}

	struct nsm_dot_unlock_challenge_resp *response =
	    (struct nsm_dot_unlock_challenge_resp *)msg->payload;
	response->command = NSM_FW_DOT_UNLOCK_CHALLENGE;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = htole16(DOT_CHALLENGE_SIZE);

	if (challenge != NULL) {
		memcpy(response->challenge, challenge, DOT_CHALLENGE_SIZE);
	} else {
		memset(response->challenge, 0, DOT_CHALLENGE_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_unlock_challenge_resp(const struct nsm_msg *msg,
					 size_t msg_len, uint8_t *cc,
					 uint16_t *reason_code,
					 uint8_t *challenge)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	*reason_code = ERR_NULL;

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_unlock_challenge_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_unlock_challenge_resp *response =
	    (struct nsm_dot_unlock_challenge_resp *)msg->payload;

	if (challenge != NULL) {
		memcpy(challenge, response->challenge, DOT_CHALLENGE_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_unlock_req(uint8_t instance_id,
			      const struct nsm_dot_unlock_req *dot_unlock_req,
			      struct nsm_msg *msg)
{
	if (msg == NULL || dot_unlock_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_unlock_req_command *request =
	    (struct nsm_dot_unlock_req_command *)msg->payload;

	request->hdr.command = NSM_FW_DOT_UNLOCK;
	request->hdr.reserved1 = 0;
	request->hdr.reserved2 = 0;
	request->hdr.data_size = htole16(sizeof(struct nsm_dot_unlock_req));

	memcpy(&(request->dot_unlock_req), dot_unlock_req,
	       sizeof(struct nsm_dot_unlock_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_unlock_req(const struct nsm_msg *msg, size_t msg_len,
			      struct nsm_dot_unlock_req *dot_unlock_req)
{
	if (msg == NULL || dot_unlock_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_unlock_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_unlock_req_command *request =
	    (struct nsm_dot_unlock_req_command *)msg->payload;

	*dot_unlock_req = request->dot_unlock_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_unlock_resp(uint8_t instance_id, uint8_t cc,
			       uint16_t reason_code, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code, NSM_FW_DOT_UNLOCK,
					  msg);
	}

	struct nsm_common_resp *response =
	    (struct nsm_common_resp *)msg->payload;
	response->command = NSM_FW_DOT_UNLOCK;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = 0;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_unlock_resp(const struct nsm_msg *msg, size_t msg_len,
			       uint8_t *cc, uint16_t *reason_code)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	*reason_code = ERR_NULL;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_get_info_req(uint8_t instance_id, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	nsm_dot_get_info_req *request = (nsm_dot_get_info_req *)msg->payload;
	request->command = NSM_FW_DOT_GET_INFO;
	request->reserved1 = 0;
	request->data_size = htole16(0);
	request->reserved2 = 0;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_get_info_req(const struct nsm_msg *msg, size_t msg_len)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(nsm_dot_get_info_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_get_info_resp(uint8_t instance_id, uint8_t cc,
				 uint16_t reason_code, uint16_t version,
				 uint8_t fuse_change_state,
				 uint8_t transfers_remaining,
				 const uint8_t *dot_blob, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code, NSM_FW_DOT_GET_INFO,
					  msg);
	}

	struct nsm_dot_get_info_resp *response =
	    (struct nsm_dot_get_info_resp *)msg->payload;
	response->command = NSM_FW_DOT_GET_INFO;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = htole16(DOT_GET_INFO_DATA_SIZE);
	response->version = htole16(version);
	response->fuse_change_state = fuse_change_state;
	response->transfers_remaining = transfers_remaining;

	if (dot_blob != NULL) {
		memcpy(response->dot_blob, dot_blob, 1024);
	}

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_get_info_resp(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *cc, uint16_t *reason_code,
				 uint16_t *version, uint8_t *fuse_change_state,
				 uint8_t *transfers_remaining,
				 uint8_t *dot_blob)
{
	if (msg == NULL || cc == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_common_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_dot_get_info_resp *response =
	    (struct nsm_dot_get_info_resp *)msg->payload;

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_dot_get_info_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	if (version != NULL) {
		*version = le16toh(response->version);
	}
	if (fuse_change_state != NULL) {
		*fuse_change_state = response->fuse_change_state;
	}
	if (transfers_remaining != NULL) {
		*transfers_remaining = response->transfers_remaining;
	}
	if (dot_blob != NULL) {
		memcpy(dot_blob, response->dot_blob, DOT_BLOB_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_get_status_req(uint8_t instance_id, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	nsm_dot_get_status_req *request =
	    (nsm_dot_get_status_req *)msg->payload;
	request->command = NSM_FW_DOT_GET_STATUS;
	request->reserved1 = 0;
	request->data_size = htole16(0);
	request->reserved2 = 0;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_get_status_req(const struct nsm_msg *msg, size_t msg_len)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(nsm_dot_get_status_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_get_status_resp(uint8_t instance_id, uint8_t cc,
				   uint16_t reason_code, uint8_t status,
				   struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_FW_DOT_GET_STATUS, msg);
	}

	struct nsm_dot_get_status_resp *response =
	    (struct nsm_dot_get_status_resp *)msg->payload;
	response->command = NSM_FW_DOT_GET_STATUS;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = htole16(1);
	response->status = status;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_get_status_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code,
				   uint8_t *status)
{
	if (msg == NULL || cc == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_common_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_dot_get_status_resp *response =
	    (struct nsm_dot_get_status_resp *)msg->payload;

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_get_status_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	if (status != NULL) {
		*status = response->status;
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_cak_rotate_req(
    uint8_t instance_id,
    const struct nsm_dot_cak_rotate_req *dot_cak_rotate_req,
    struct nsm_msg *msg)
{
	if (msg == NULL || dot_cak_rotate_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_cak_rotate_req_command *request =
	    (struct nsm_dot_cak_rotate_req_command *)msg->payload;

	request->hdr.command = NSM_FW_DOT_CAK_ROTATE;
	request->hdr.reserved1 = 0;
	request->hdr.reserved2 = 0;
	request->hdr.data_size = htole16(sizeof(struct nsm_dot_cak_rotate_req));

	memcpy(&(request->dot_cak_rotate_req), dot_cak_rotate_req,
	       sizeof(struct nsm_dot_cak_rotate_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_cak_rotate_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_dot_cak_rotate_req *dot_cak_rotate_req)
{
	if (msg == NULL || dot_cak_rotate_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_cak_rotate_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_cak_rotate_req_command *request =
	    (struct nsm_dot_cak_rotate_req_command *)msg->payload;

	*dot_cak_rotate_req = request->dot_cak_rotate_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_cak_rotate_resp(uint8_t instance_id, uint8_t cc,
				   uint16_t reason_code,
				   const uint8_t *dot_blob, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_FW_DOT_CAK_ROTATE, msg);
	}

	struct nsm_dot_cak_rotate_resp *response =
	    (struct nsm_dot_cak_rotate_resp *)msg->payload;
	response->command = NSM_FW_DOT_CAK_ROTATE;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = htole16(DOT_BLOB_SIZE);

	if (dot_blob != NULL) {
		memcpy(response->dot_blob, dot_blob, DOT_BLOB_SIZE);
	} else {
		memset(response->dot_blob, 0, DOT_BLOB_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_cak_rotate_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code,
				   uint8_t *dot_blob)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	*reason_code = ERR_NULL;

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_cak_rotate_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_cak_rotate_resp *response =
	    (struct nsm_dot_cak_rotate_resp *)msg->payload;

	if (dot_blob != NULL) {
		memcpy(dot_blob, response->dot_blob, DOT_BLOB_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_override_req(
    uint8_t instance_id, const struct nsm_dot_override_req *dot_override_req,
    struct nsm_msg *msg)
{
	if (msg == NULL || dot_override_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_override_req_command *request =
	    (struct nsm_dot_override_req_command *)msg->payload;

	request->hdr.command = NSM_FW_DOT_OVERRIDE;
	request->hdr.reserved1 = 0;
	request->hdr.reserved2 = 0;
	request->hdr.data_size = htole16(sizeof(struct nsm_dot_override_req));

	memcpy(&(request->dot_override_req), dot_override_req,
	       sizeof(struct nsm_dot_override_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_override_req(const struct nsm_msg *msg, size_t msg_len,
				struct nsm_dot_override_req *dot_override_req)
{
	if (msg == NULL || dot_override_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_override_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_override_req_command *request =
	    (struct nsm_dot_override_req_command *)msg->payload;

	*dot_override_req = request->dot_override_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_override_resp(uint8_t instance_id, uint8_t cc,
				 uint16_t reason_code, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code, NSM_FW_DOT_OVERRIDE,
					  msg);
	}

	nsm_dot_override_resp *response = (nsm_dot_override_resp *)msg->payload;
	response->command = NSM_FW_DOT_OVERRIDE;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = 0;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_override_resp(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *cc, uint16_t *reason_code)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_common_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	*reason_code = ERR_NULL;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_disable_req(
    uint8_t instance_id, const struct nsm_dot_disable_req *dot_disable_req,
    struct nsm_msg *msg)
{
	if (msg == NULL || dot_disable_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_disable_req_command *request =
	    (struct nsm_dot_disable_req_command *)msg->payload;

	request->hdr.command = NSM_FW_DOT_DISABLE;
	request->hdr.reserved1 = 0;
	request->hdr.reserved2 = 0;
	request->hdr.data_size = htole16(sizeof(struct nsm_dot_disable_req));

	memcpy(&(request->dot_disable_req), dot_disable_req,
	       sizeof(struct nsm_dot_disable_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_disable_req(const struct nsm_msg *msg, size_t msg_len,
			       struct nsm_dot_disable_req *dot_disable_req)
{
	if (msg == NULL || dot_disable_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_disable_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_disable_req_command *request =
	    (struct nsm_dot_disable_req_command *)msg->payload;

	*dot_disable_req = request->dot_disable_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_disable_resp(uint8_t instance_id, uint8_t cc,
				uint16_t reason_code, const uint8_t *dot_blob,
				struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code, NSM_FW_DOT_DISABLE,
					  msg);
	}

	struct nsm_dot_disable_resp *response =
	    (struct nsm_dot_disable_resp *)msg->payload;
	response->command = NSM_FW_DOT_DISABLE;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = htole16(DOT_BLOB_SIZE);

	if (dot_blob != NULL) {
		memcpy(response->dot_blob, dot_blob, DOT_BLOB_SIZE);
	} else {
		memset(response->dot_blob, 0, DOT_BLOB_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_disable_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *reason_code,
				uint8_t *dot_blob)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	*reason_code = ERR_NULL;

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_dot_disable_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_disable_resp *response =
	    (struct nsm_dot_disable_resp *)msg->payload;

	if (dot_blob != NULL) {
		memcpy(dot_blob, response->dot_blob, DOT_BLOB_SIZE);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_recovery_req(
    uint8_t instance_id, const struct nsm_dot_recovery_req *dot_recovery_req,
    struct nsm_msg *msg)
{
	if (msg == NULL || dot_recovery_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_dot_recovery_req_command *request =
	    (struct nsm_dot_recovery_req_command *)msg->payload;

	request->hdr.command = NSM_FW_DOT_RECOVERY;
	request->hdr.reserved1 = 0;
	request->hdr.reserved2 = 0;
	request->hdr.data_size = htole16(sizeof(struct nsm_dot_recovery_req));

	memcpy(&(request->dot_recovery_req), dot_recovery_req,
	       sizeof(struct nsm_dot_recovery_req));

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_recovery_req(const struct nsm_msg *msg, size_t msg_len,
				struct nsm_dot_recovery_req *dot_recovery_req)
{
	if (msg == NULL || dot_recovery_req == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_dot_recovery_req_command)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_dot_recovery_req_command *request =
	    (struct nsm_dot_recovery_req_command *)msg->payload;

	*dot_recovery_req = request->dot_recovery_req;

	return NSM_SW_SUCCESS;
}

int encode_nsm_dot_recovery_resp(uint8_t instance_id, uint8_t cc,
				 uint16_t reason_code, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_FIRMWARE;

	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code, NSM_FW_DOT_RECOVERY,
					  msg);
	}

	nsm_dot_recovery_resp *response = (nsm_dot_recovery_resp *)msg->payload;
	response->command = NSM_FW_DOT_RECOVERY;
	response->completion_code = cc;
	response->reserved = 0;
	response->data_size = 0;

	return NSM_SW_SUCCESS;
}

int decode_nsm_dot_recovery_resp(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *cc, uint16_t *reason_code)
{
	if (msg == NULL || cc == NULL || reason_code == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_common_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	*reason_code = ERR_NULL;

	return NSM_SW_SUCCESS;
}
