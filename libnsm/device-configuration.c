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

#include "device-configuration.h"
#include "base.h"
#include <endian.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int encode_set_protection_options_req(uint8_t instance_id,
				      uint8_t protection_mode,
				      struct nsm_msg *msg)
{
	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_SET_PROTECTION_OPTIONS, msg);
	if (rc == NSM_SW_SUCCESS) {
		struct nsm_set_protection_options_req *req =
		    (struct nsm_set_protection_options_req *)msg->payload;
		req->hdr.data_size = sizeof(uint8_t);
		req->protection_mode = protection_mode;
	}
	return rc;
}

int decode_set_protection_options_req(const struct nsm_msg *msg, size_t msg_len,
				      uint8_t *protection_mode)
{
	int rc = decode_common_req(msg, msg_len);
	if (rc == NSM_SW_SUCCESS) {
		if (protection_mode == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_set_protection_options_req)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_set_protection_options_req *req =
		    (struct nsm_set_protection_options_req *)msg->payload;

		if (req->hdr.data_size != sizeof(uint8_t)) {
			return NSM_SW_ERROR_LENGTH;
		}
		*protection_mode = req->protection_mode;
	}
	return rc;
}

int encode_set_protection_options_resp(uint8_t instance_id, uint8_t cc,
				       uint16_t reason_code,
				       struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_PROTECTION_OPTIONS, msg);
}

int decode_set_protection_options_resp(const struct nsm_msg *msg,
				       size_t msg_len, uint8_t *cc,
				       uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_protection_options_req(uint8_t instance_id, struct nsm_msg *msg)
{
	return encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				 NSM_GET_PROTECTION_OPTIONS, msg);
}

int decode_get_protection_options_req(const struct nsm_msg *msg, size_t msg_len)
{
	return decode_common_req(msg, msg_len);
}

int encode_get_protection_options_resp(uint8_t instance_id, uint8_t cc,
				       uint16_t reason_code,
				       uint8_t protection_mode,
				       struct nsm_msg *msg)
{
	int rc = encode_common_resp(instance_id, cc, reason_code,
				    NSM_TYPE_DEVICE_CONFIGURATION,
				    NSM_GET_PROTECTION_OPTIONS, msg);
	if (rc == NSM_SW_SUCCESS && cc == NSM_SUCCESS) {
		struct nsm_get_protection_options_resp *resp =
		    (struct nsm_get_protection_options_resp *)msg->payload;
		resp->hdr.data_size = htole16(sizeof(uint8_t));
		resp->protection_mode = protection_mode;
	}
	return rc;
}

int decode_get_protection_options_resp(const struct nsm_msg *msg,
				       size_t msg_len, uint8_t *cc,
				       uint16_t *reason_code,
				       uint8_t *protection_mode)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (rc == NSM_SW_SUCCESS && *cc == NSM_SUCCESS) {
		if (protection_mode == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_get_protection_options_resp)) {
			return NSM_SW_ERROR_LENGTH;
		}
		if (data_size != sizeof(uint8_t)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_get_protection_options_resp *resp =
		    (struct nsm_get_protection_options_resp *)msg->payload;
		*protection_mode = resp->protection_mode;
	}
	return rc;
}

static int encode_fatal_error_injection_payload(const uint8_t *data,
						size_t data_size,
						uint8_t *fault_payload)
{
	if (data_size != sizeof(struct nsm_error_injection_fatal_payload)) {
		return NSM_SW_ERROR_LENGTH;
	}
	struct nsm_error_injection_fatal_payload *in_payload =
	    (struct nsm_error_injection_fatal_payload *)data;
	struct nsm_error_injection_fatal_payload *out_payload =
	    (struct nsm_error_injection_fatal_payload *)fault_payload;

	out_payload->error_injection_subtype =
	    htole16(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_FATAL) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->payload_bitmap = htole32(in_payload->payload_bitmap);

	return NSM_SW_SUCCESS;
}

static int encode_port_recovery_error_injection_payload(const uint8_t *data,
							size_t data_size,
							uint8_t *fault_payload)
{
	if (data_size !=
	    sizeof(struct nsm_error_injection_port_recovery_payload)) {
		return NSM_SW_ERROR_LENGTH;
	}
	struct nsm_error_injection_port_recovery_payload *in_payload =
	    (struct nsm_error_injection_port_recovery_payload *)data;
	struct nsm_error_injection_port_recovery_payload *out_payload =
	    (struct nsm_error_injection_port_recovery_payload *)fault_payload;

	out_payload->error_injection_subtype =
	    htole16(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_PORT_RECOVERY) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->l1_payload = in_payload->l1_payload;
	out_payload->l2_payload = in_payload->l2_payload;
	out_payload->l3_payload = in_payload->l3_payload;
	out_payload->reserved = in_payload->reserved;

	return NSM_SW_SUCCESS;
}

static int encode_usb_emulation_error_injection_payload(const uint8_t *data,
							size_t data_size,
							uint8_t *fault_payload)
{
	if (data_size != sizeof(struct nsm_error_injection_usb_emu_payload)) {
		return NSM_SW_ERROR_LENGTH;
	}
	struct nsm_error_injection_usb_emu_payload *in_payload =
	    (struct nsm_error_injection_usb_emu_payload *)data;
	struct nsm_error_injection_usb_emu_payload *out_payload =
	    (struct nsm_error_injection_usb_emu_payload *)fault_payload;

	out_payload->error_injection_subtype =
	    htole16(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_USB_EMULATION) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->payload = in_payload->payload;
	out_payload->bus_number = in_payload->bus_number;
	out_payload->error = in_payload->error;
	out_payload->address = in_payload->address;

	return NSM_SW_SUCCESS;
}

static int encode_leak_detect_error_injection_payload(const uint8_t *data,
						      size_t data_size,
						      uint8_t *fault_payload)
{
	// min check for size when number of sensors is 0
	if (data_size < (sizeof(struct nsm_error_injection_leak_payload) -
			 sizeof(uint16_t))) {
		return NSM_SW_ERROR_LENGTH;
	}
	struct nsm_error_injection_leak_payload *in_payload =
	    (struct nsm_error_injection_leak_payload *)data;
	struct nsm_error_injection_leak_payload *out_payload =
	    (struct nsm_error_injection_leak_payload *)fault_payload;

	out_payload->error_injection_subtype =
	    htole16(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->number_of_sensors = htole16(in_payload->number_of_sensors);

	if (data_size !=
	    (sizeof(struct nsm_error_injection_leak_payload) -
	     sizeof(uint16_t) +
	     (in_payload->number_of_sensors * 2 * sizeof(uint16_t)))) {
		return NSM_SW_ERROR_LENGTH;
	}

	for (uint16_t i = 0; i < in_payload->number_of_sensors; i++) {
		out_payload->sensors_data[i * 2] =
		    htole16(in_payload->sensors_data[i * 2]);
		out_payload->sensors_data[i * 2 + 1] =
		    htole16(in_payload->sensors_data[i * 2 + 1]);
	}

	return NSM_SW_SUCCESS;
}

static int decode_fatal_error_injection_payload(uint8_t *data,
						size_t *data_size,
						const uint8_t *fault_payload,
						size_t payload_size)
{
	if (data == NULL || data_size == NULL || fault_payload == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (payload_size != sizeof(struct nsm_error_injection_fatal_payload)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_error_injection_fatal_payload *out_payload =
	    (struct nsm_error_injection_fatal_payload *)data;
	const struct nsm_error_injection_fatal_payload *in_payload =
	    (const struct nsm_error_injection_fatal_payload *)fault_payload;

	out_payload->error_injection_subtype =
	    le16toh(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_FATAL) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->payload_bitmap = le32toh(in_payload->payload_bitmap);

	*data_size = sizeof(struct nsm_error_injection_fatal_payload);
	return NSM_SW_SUCCESS;
}

static int
decode_port_recovery_error_injection_payload(uint8_t *data, size_t *data_size,
					     const uint8_t *fault_payload,
					     size_t payload_size)
{
	if (data == NULL || data_size == NULL || fault_payload == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (payload_size !=
	    sizeof(struct nsm_error_injection_port_recovery_payload)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_error_injection_port_recovery_payload *out_payload =
	    (struct nsm_error_injection_port_recovery_payload *)data;
	const struct nsm_error_injection_port_recovery_payload *in_payload =
	    (const struct nsm_error_injection_port_recovery_payload *)
		fault_payload;

	out_payload->error_injection_subtype =
	    le16toh(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_PORT_RECOVERY) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->l1_payload = in_payload->l1_payload;
	out_payload->l2_payload = in_payload->l2_payload;
	out_payload->l3_payload = in_payload->l3_payload;
	out_payload->reserved = in_payload->reserved;

	*data_size = sizeof(struct nsm_error_injection_port_recovery_payload);
	return NSM_SW_SUCCESS;
}

static int
decode_usb_emulation_error_injection_payload(uint8_t *data, size_t *data_size,
					     const uint8_t *fault_payload,
					     size_t payload_size)
{
	if (data == NULL || data_size == NULL || fault_payload == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (payload_size !=
	    sizeof(struct nsm_error_injection_usb_emu_payload)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_error_injection_usb_emu_payload *out_payload =
	    (struct nsm_error_injection_usb_emu_payload *)data;
	const struct nsm_error_injection_usb_emu_payload *in_payload =
	    (const struct nsm_error_injection_usb_emu_payload *)fault_payload;

	out_payload->error_injection_subtype =
	    le16toh(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_USB_EMULATION) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->payload = in_payload->payload;
	out_payload->bus_number = in_payload->bus_number;
	out_payload->error = in_payload->error;
	out_payload->address = in_payload->address;

	*data_size = sizeof(struct nsm_error_injection_usb_emu_payload);
	return NSM_SW_SUCCESS;
}

static int
decode_leak_detect_error_injection_payload(uint8_t *data, size_t *data_size,
					   const uint8_t *fault_payload,
					   size_t payload_size)
{
	if (data == NULL || data_size == NULL || fault_payload == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	// min size is with zero sensors
	if (payload_size < (sizeof(struct nsm_error_injection_leak_payload) -
			    sizeof(uint16_t))) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_error_injection_leak_payload *out_payload =
	    (struct nsm_error_injection_leak_payload *)data;
	const struct nsm_error_injection_leak_payload *in_payload =
	    (const struct nsm_error_injection_leak_payload *)fault_payload;

	out_payload->error_injection_subtype =
	    le16toh(in_payload->error_injection_subtype);
	if (out_payload->error_injection_subtype !=
	    EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
		return NSM_SW_ERROR_DATA;
	}
	out_payload->number_of_sensors = le16toh(in_payload->number_of_sensors);

	size_t expected_payload_size =
	    sizeof(struct nsm_error_injection_leak_payload) - sizeof(uint16_t) +
	    (in_payload->number_of_sensors * 2 * sizeof(uint16_t));

	if (payload_size != expected_payload_size) {
		return NSM_SW_ERROR_LENGTH;
	}

	for (uint16_t i = 0; i < in_payload->number_of_sensors; i++) {
		out_payload->sensors_data[i * 2] =
		    le16toh(in_payload->sensors_data[i * 2]); // sensor_id
		out_payload->sensors_data[i * 2 + 1] = le16toh(
		    in_payload->sensors_data[i * 2 + 1]); // sensor_value
	}

	*data_size = expected_payload_size;
	return NSM_SW_SUCCESS;
}

static int
decode_gpio_spoofing_error_injection_payload(uint8_t *data, size_t *data_size,
					     const uint8_t *fault_payload,
					     size_t payload_size)
{
	if (data == NULL || data_size == NULL || fault_payload == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	// min size is with zero gpio
	if (payload_size <
	    (sizeof(struct nsm_error_injection_gpio_spoofing_payload) -
	     sizeof(uint16_t))) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_error_injection_gpio_spoofing_payload *out_payload =
	    (struct nsm_error_injection_gpio_spoofing_payload *)data;
	const struct nsm_error_injection_gpio_spoofing_payload *in_payload =
	    (const struct nsm_error_injection_gpio_spoofing_payload *)
		fault_payload;

	out_payload->count_of_gpio = le16toh(in_payload->count_of_gpio);

	size_t expected_payload_size =
	    sizeof(struct nsm_error_injection_gpio_spoofing_payload) -
	    sizeof(uint16_t) + (in_payload->count_of_gpio * sizeof(uint16_t));

	if (payload_size != expected_payload_size) {
		return NSM_SW_ERROR_LENGTH;
	}

	for (uint16_t i = 0; i < in_payload->count_of_gpio; i++) {
		out_payload->gpio_data[i] = le16toh(in_payload->gpio_data[i]);
	}

	*data_size = expected_payload_size;
	return NSM_SW_SUCCESS;
}

static int encode_gpio_spoofing_error_injection_payload(const uint8_t *data,
							size_t data_size,
							uint8_t *fault_payload)
{
	// min check for size when number of gpio is 0
	if (data_size <
	    (sizeof(struct nsm_error_injection_gpio_spoofing_payload) -
	     sizeof(uint16_t))) {
		return NSM_SW_ERROR_LENGTH;
	}
	struct nsm_error_injection_gpio_spoofing_payload *in_payload =
	    (struct nsm_error_injection_gpio_spoofing_payload *)data;
	struct nsm_error_injection_gpio_spoofing_payload *out_payload =
	    (struct nsm_error_injection_gpio_spoofing_payload *)fault_payload;

	out_payload->count_of_gpio = htole16(in_payload->count_of_gpio);
	if (data_size !=
	    (sizeof(struct nsm_error_injection_gpio_spoofing_payload) -
	     sizeof(uint16_t) +
	     (in_payload->count_of_gpio * sizeof(uint16_t)))) {
		return NSM_SW_ERROR_LENGTH;
	}
	for (uint16_t i = 0; i < in_payload->count_of_gpio; i++) {
		out_payload->gpio_data[i] = htole16(in_payload->gpio_data[i]);
	}

	return NSM_SW_SUCCESS;
}

int encode_set_error_injection_payload_req(uint8_t instance_id,
					   const uint8_t *data,
					   size_t data_size,
					   uint16_t error_injection_type,
					   uint16_t error_injection_subtype,
					   struct nsm_msg *msg)
{
	if (msg == NULL || data == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {NSM_REQUEST, instance_id,
					 NSM_TYPE_DEVICE_CONFIGURATION};
	uint8_t rc = pack_nsm_header_v2(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	struct nsm_set_error_injection_payload_req *request =
	    (struct nsm_set_error_injection_payload_req *)msg->payload;
	request->hdr.command = NSM_SET_ERROR_INJECTION_PAYLOAD;
	request->hdr.data_size = htole16(data_size + sizeof(request->offset) +
					 sizeof(request->error_injection_type));
	request->offset = 0;
	request->error_injection_type = htole16(error_injection_type);

	if (error_injection_type == EI_DEVICE_ERRORS) {
		if (error_injection_subtype == EI_DEVICE_ERRORS_SUBTYPE_FATAL) {
			return encode_fatal_error_injection_payload(
			    data, data_size, request->fault_payload);
		} else if (error_injection_subtype ==
			   EI_DEVICE_ERRORS_SUBTYPE_PORT_RECOVERY) {
			return encode_port_recovery_error_injection_payload(
			    data, data_size, request->fault_payload);
		} else if (error_injection_subtype ==
			   EI_DEVICE_ERRORS_SUBTYPE_USB_EMULATION) {
			return encode_usb_emulation_error_injection_payload(
			    data, data_size, request->fault_payload);
		} else if (error_injection_subtype ==
			   EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
			return encode_leak_detect_error_injection_payload(
			    data, data_size, request->fault_payload);
		} else {
			return NSM_SW_ERROR_DATA;
		}
	} else if (error_injection_type == EI_GPIO_SPOOFING) {
		return encode_gpio_spoofing_error_injection_payload(
		    data, data_size, request->fault_payload);
	} else {
		return NSM_SW_ERROR_DATA;
	}
	return rc;
}

int decode_set_error_injection_payload_req(const struct nsm_msg *msg,
					   size_t msg_len,
					   uint16_t *error_injection_type,
					   uint16_t *error_injection_subtype,
					   uint8_t *data, size_t *data_size)
{
	int rc = decode_common_req(msg, msg_len);
	if (rc == NSM_SW_SUCCESS) {
		if (data == NULL || data_size == NULL ||
		    error_injection_type == NULL ||
		    error_injection_subtype == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_set_error_injection_payload_req)) {
			return NSM_SW_ERROR_LENGTH;
		}

		struct nsm_set_error_injection_payload_req *req =
		    (struct nsm_set_error_injection_payload_req *)msg->payload;

		*error_injection_type = le16toh(req->error_injection_type);
		uint16_t resp_data_size = le16toh(req->hdr.data_size);
		size_t header_overhead =
		    sizeof(struct nsm_set_error_injection_payload_req) -
		    sizeof(uint8_t);
		if (resp_data_size < header_overhead) {
			return NSM_SW_ERROR_LENGTH;
		}
		uint16_t fault_payload_size = resp_data_size - header_overhead;
		size_t available_payload_size =
		    msg_len - sizeof(struct nsm_msg_hdr) -
		    offsetof(struct nsm_set_error_injection_payload_req,
			     fault_payload);
		if (fault_payload_size > available_payload_size) {
			return NSM_SW_ERROR_LENGTH;
		}

		if (*error_injection_type == EI_DEVICE_ERRORS) {
			uint16_t subtype;
			if (fault_payload_size < sizeof(subtype)) {
				return NSM_SW_ERROR_LENGTH;
			}
			memcpy(&subtype, req->fault_payload, sizeof(subtype));
			*error_injection_subtype = le16toh(subtype);

			if (*error_injection_subtype ==
			    EI_DEVICE_ERRORS_SUBTYPE_FATAL) {
				return decode_fatal_error_injection_payload(
				    data, data_size, req->fault_payload,
				    fault_payload_size);
			} else if (*error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_PORT_RECOVERY) {
				return decode_port_recovery_error_injection_payload(
				    data, data_size, req->fault_payload,
				    fault_payload_size);
			} else if (*error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_USB_EMULATION) {
				return decode_usb_emulation_error_injection_payload(
				    data, data_size, req->fault_payload,
				    fault_payload_size);
			} else if (*error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
				return decode_leak_detect_error_injection_payload(
				    data, data_size, req->fault_payload,
				    fault_payload_size);
			} else {
				return NSM_SW_ERROR;
			}
		} else if (*error_injection_type == EI_GPIO_SPOOFING) {
			*error_injection_subtype = 0;
			return decode_gpio_spoofing_error_injection_payload(
			    data, data_size, req->fault_payload,
			    fault_payload_size);
		} else {
			return NSM_SW_ERROR;
		}
	}
	return rc;
}

int encode_set_error_injection_payload_resp(uint8_t instance_id, uint8_t cc,
					    uint16_t reason_code,
					    struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_ERROR_INJECTION_PAYLOAD, msg);
}

int decode_set_error_injection_payload_resp(const struct nsm_msg *msg,
					    size_t msg_len, uint8_t *cc,
					    uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_error_injection_payload_req(uint8_t instance_id,
					   uint16_t error_injection_type,
					   uint16_t error_injection_subtype,
					   struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {NSM_REQUEST, instance_id,
					 NSM_TYPE_DEVICE_CONFIGURATION};
	uint8_t rc = pack_nsm_header_v2(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	if (error_injection_type > EI_GPIO_SPOOFING) {
		return NSM_SW_ERROR_DATA;
	}
	if (error_injection_type == EI_DEVICE_ERRORS) {
		if (error_injection_subtype >
		    EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
			return NSM_SW_ERROR_DATA;
		}
	}

	struct nsm_get_error_injection_payload_req *request =
	    (struct nsm_get_error_injection_payload_req *)msg->payload;
	request->hdr.command = NSM_GET_ERROR_INJECTION_PAYLOAD;
	request->hdr.data_size = htole16(sizeof(uint32_t));
	uint32_t id_val;
	struct nsm_error_injection_id *id_ptr =
	    (struct nsm_error_injection_id *)&id_val;
	id_ptr->error_injection_type = error_injection_type;
	id_ptr->error_injection_subtype = error_injection_subtype;
	request->error_injection_id = htole32(id_val);
	return rc;
}

int decode_get_error_injection_payload_req(const struct nsm_msg *msg,
					   size_t msg_len,
					   uint16_t *error_injection_type,
					   uint16_t *error_injection_subtype)
{
	int rc = decode_common_req(msg, msg_len);
	if (rc == NSM_SW_SUCCESS) {
		if (error_injection_type == NULL ||
		    error_injection_subtype == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len !=
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_get_error_injection_payload_req)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_get_error_injection_payload_req *req =
		    (struct nsm_get_error_injection_payload_req *)msg->payload;
		if (req->hdr.data_size != sizeof(uint32_t)) {
			return NSM_SW_ERROR_LENGTH;
		}
		uint32_t error_injection_id = le32toh(req->error_injection_id);
		struct nsm_error_injection_id *id =
		    (struct nsm_error_injection_id *)&error_injection_id;
		*error_injection_type = id->error_injection_type;
		*error_injection_subtype = id->error_injection_subtype;
	}
	return rc;
}

int encode_get_error_injection_payload_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    uint16_t error_injection_type, uint16_t error_injection_subtype,
    const uint8_t *data, size_t data_size, struct nsm_msg *msg)
{
	int rc = encode_common_resp(instance_id, cc, reason_code,
				    NSM_TYPE_DEVICE_CONFIGURATION,
				    NSM_GET_ERROR_INJECTION_PAYLOAD, msg);
	if (rc == NSM_SW_SUCCESS && cc == NSM_SUCCESS) {
		if (data == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		struct nsm_get_error_injection_payload_resp *resp =
		    (struct nsm_get_error_injection_payload_resp *)msg->payload;
		resp->offset = 0;
		resp->error_injection_type = htole16(error_injection_type);

		if (error_injection_type == EI_DEVICE_ERRORS) {
			if (error_injection_subtype ==
			    EI_DEVICE_ERRORS_SUBTYPE_FATAL) {
				return encode_fatal_error_injection_payload(
				    data, data_size, resp->fault_payload);
			} else if (error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_PORT_RECOVERY) {
				return encode_port_recovery_error_injection_payload(
				    data, data_size, resp->fault_payload);
			} else if (error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_USB_EMULATION) {
				return encode_usb_emulation_error_injection_payload(
				    data, data_size, resp->fault_payload);
			} else if (error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
				return encode_leak_detect_error_injection_payload(
				    data, data_size, resp->fault_payload);
			} else {
				return NSM_SW_ERROR_DATA;
			}
		} else if (error_injection_type == EI_GPIO_SPOOFING) {
			return encode_gpio_spoofing_error_injection_payload(
			    data, data_size, resp->fault_payload);
		} else {
			return NSM_SW_ERROR_DATA;
		}
	}
	return rc;
}

int decode_get_error_injection_payload_resp(const struct nsm_msg *msg,
					    size_t msg_len,
					    uint16_t error_injection_type,
					    uint16_t error_injection_subtype,
					    uint8_t *cc, uint16_t *reason_code,
					    uint8_t *data, size_t *data_size)
{
	uint16_t resp_data_size = 0;
	int rc =
	    decode_common_resp(msg, msg_len, cc, &resp_data_size, reason_code);
	if (rc == NSM_SW_SUCCESS && *cc == NSM_SUCCESS) {

		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_get_error_injection_payload_resp)) {
			return NSM_SW_ERROR_LENGTH;
		}

		struct nsm_get_error_injection_payload_resp *resp =
		    (struct nsm_get_error_injection_payload_resp *)msg->payload;
		struct nsm_get_error_injection_payload_resp *out_payload =
		    (struct nsm_get_error_injection_payload_resp *)data;

		out_payload->error_injection_type =
		    le16toh(resp->error_injection_type);

		if (out_payload->error_injection_type != error_injection_type) {
			return NSM_SW_ERROR_DATA;
		}

		uint16_t fault_payload_size =
		    msg_len -
		    (sizeof(struct nsm_msg_hdr) +
		     sizeof(struct nsm_get_error_injection_payload_resp) -
		     sizeof(uint8_t));
		if (error_injection_type == EI_DEVICE_ERRORS) {
			if (error_injection_subtype ==
			    EI_DEVICE_ERRORS_SUBTYPE_FATAL) {
				return decode_fatal_error_injection_payload(
				    data, data_size, resp->fault_payload,
				    fault_payload_size);
			} else if (error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_PORT_RECOVERY) {
				return decode_port_recovery_error_injection_payload(
				    data, data_size, resp->fault_payload,
				    fault_payload_size);
			} else if (error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_USB_EMULATION) {
				return decode_usb_emulation_error_injection_payload(
				    data, data_size, resp->fault_payload,
				    fault_payload_size);
			} else if (error_injection_subtype ==
				   EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
				return decode_leak_detect_error_injection_payload(
				    data, data_size, resp->fault_payload,
				    fault_payload_size);
			} else {
				return NSM_SW_ERROR;
			}
		} else if (error_injection_type == EI_GPIO_SPOOFING) {
			return decode_gpio_spoofing_error_injection_payload(
			    data, data_size, resp->fault_payload,
			    fault_payload_size);
		} else {
			return NSM_SW_ERROR;
		}
	}
	return rc;
}

int encode_activate_error_injection_payload_req(
    uint8_t instance_id, uint16_t error_injection_type,
    uint16_t error_injection_subtype, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {NSM_REQUEST, instance_id,
					 NSM_TYPE_DEVICE_CONFIGURATION};
	uint8_t rc = pack_nsm_header_v2(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	if (error_injection_type > EI_GPIO_SPOOFING) {
		return NSM_SW_ERROR_DATA;
	}
	if (error_injection_type == EI_DEVICE_ERRORS) {
		if (error_injection_subtype >
		    EI_DEVICE_ERRORS_SUBTYPE_LEAK_DETECT) {
			return NSM_SW_ERROR_DATA;
		}
	}

	struct nsm_activate_error_injection_payload_req *request =
	    (struct nsm_activate_error_injection_payload_req *)msg->payload;
	request->hdr.command = NSM_ACTIVATE_ERROR_INJECTION;
	request->hdr.data_size = htole16(sizeof(struct nsm_error_injection_id));
	uint32_t id_val;
	struct nsm_error_injection_id *id_ptr =
	    (struct nsm_error_injection_id *)&id_val;
	id_ptr->error_injection_type = error_injection_type;
	id_ptr->error_injection_subtype = error_injection_subtype;
	request->error_injection_id = htole32(id_val);
	return rc;
}

int decode_activate_error_injection_payload_req(
    const struct nsm_msg *msg, size_t msg_len, uint16_t *error_injection_type,
    uint16_t *error_injection_subtype)
{
	int rc = decode_common_req(msg, msg_len);
	if (rc == NSM_SW_SUCCESS) {
		if (error_injection_type == NULL ||
		    error_injection_subtype == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len !=
		    sizeof(struct nsm_msg_hdr) +
			sizeof(
			    struct nsm_activate_error_injection_payload_req)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_activate_error_injection_payload_req *req =
		    (struct nsm_activate_error_injection_payload_req *)
			msg->payload;
		if (req->hdr.data_size != sizeof(uint32_t)) {
			return NSM_SW_ERROR_LENGTH;
		}
		uint32_t error_injection_id = le32toh(req->error_injection_id);
		struct nsm_error_injection_id *id =
		    (struct nsm_error_injection_id *)&error_injection_id;
		*error_injection_type = id->error_injection_type;
		*error_injection_subtype = id->error_injection_subtype;
	}
	return rc;
}

int encode_activate_error_injection_payload_resp(uint8_t instance_id,
						 uint8_t cc,
						 uint16_t reason_code,
						 struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_ACTIVATE_ERROR_INJECTION, msg);
}

int decode_activate_error_injection_payload_resp(const struct nsm_msg *msg,
						 size_t msg_len, uint8_t *cc,
						 uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_set_error_injection_mode_v1_req(uint8_t instance_id,
					   const uint8_t mode,
					   struct nsm_msg *msg)
{
	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_SET_ERROR_INJECTION_MODE_V1, msg);
	if (rc == NSM_SW_SUCCESS) {
		struct nsm_set_error_injection_mode_v1_req *req =
		    (struct nsm_set_error_injection_mode_v1_req *)msg->payload;
		req->hdr.data_size = htole16(sizeof(uint8_t));
		req->mode = mode;
	}
	return rc;
}

int decode_set_error_injection_mode_v1_req(const struct nsm_msg *msg,
					   size_t msg_len, uint8_t *mode)
{
	int rc = decode_common_req(msg, msg_len);
	if (rc == NSM_SW_SUCCESS) {
		if (mode == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_set_error_injection_mode_v1_req)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_set_error_injection_mode_v1_req *req =
		    (struct nsm_set_error_injection_mode_v1_req *)msg->payload;

		if (req->hdr.data_size != sizeof(uint8_t)) {
			return NSM_SW_ERROR_LENGTH;
		}
		*mode = req->mode;
	}
	return rc;
}

int encode_set_error_injection_mode_v1_resp(uint8_t instance_id, uint8_t cc,
					    uint16_t reason_code,
					    struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_ERROR_INJECTION_MODE_V1, msg);
}

int decode_set_error_injection_mode_v1_resp(const struct nsm_msg *msg,
					    size_t msg_len, uint8_t *cc,
					    uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_error_injection_mode_v1_req(uint8_t instance_id,
					   struct nsm_msg *msg)
{
	return encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				 NSM_GET_ERROR_INJECTION_MODE_V1, msg);
}

int decode_get_error_injection_mode_v1_req(const struct nsm_msg *msg,
					   size_t msg_len)
{
	return decode_common_req(msg, msg_len);
}

int encode_get_error_injection_mode_v1_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    const struct nsm_error_injection_mode_v1 *data, struct nsm_msg *msg)
{
	int rc = encode_common_resp(instance_id, cc, reason_code,
				    NSM_TYPE_DEVICE_CONFIGURATION,
				    NSM_GET_ERROR_INJECTION_MODE_V1, msg);
	if (rc == NSM_SW_SUCCESS && cc == NSM_SUCCESS) {
		if (data == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		struct nsm_get_error_injection_mode_v1_resp *resp =
		    (struct nsm_get_error_injection_mode_v1_resp *)msg->payload;
		resp->hdr.data_size =
		    htole16(sizeof(struct nsm_error_injection_mode_v1));
		resp->data.mode = data->mode;
		resp->data.flags.byte = htole32(data->flags.byte);
	}
	return rc;
}

int decode_get_error_injection_mode_v1_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_error_injection_mode_v1 *data)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (rc == NSM_SW_SUCCESS && *cc == NSM_SUCCESS) {
		if (data == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_get_error_injection_mode_v1_resp)) {
			return NSM_SW_ERROR_LENGTH;
		}
		if (data_size != sizeof(struct nsm_error_injection_mode_v1)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_get_error_injection_mode_v1_resp *resp =
		    (struct nsm_get_error_injection_mode_v1_resp *)msg->payload;
		data->mode = resp->data.mode;
		data->flags.byte = le32toh(resp->data.flags.byte);
	}
	return rc;
}

int encode_set_current_error_injection_types_v1_req(
    uint8_t instance_id, const struct nsm_error_injection_types_mask *data,
    struct nsm_msg *msg)
{
	int rc =
	    encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
			      NSM_SET_CURRENT_ERROR_INJECTION_TYPES_V1, msg);
	if (rc == NSM_SW_SUCCESS) {
		if (data == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		struct nsm_set_error_injection_types_mask_req *req =
		    (struct nsm_set_error_injection_types_mask_req *)
			msg->payload;
		req->hdr.data_size =
		    htole16(sizeof(struct nsm_error_injection_types_mask));
		req->data = *data;
	}
	return rc;
}

int decode_set_current_error_injection_types_v1_req(
    const struct nsm_msg *msg, size_t msg_len,
    struct nsm_error_injection_types_mask *data)
{
	int rc = decode_common_req(msg, msg_len);
	if (rc == NSM_SW_SUCCESS) {
		if (data == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(struct nsm_set_error_injection_types_mask_req)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_set_error_injection_types_mask_req *req =
		    (struct nsm_set_error_injection_types_mask_req *)
			msg->payload;
		if (req->hdr.data_size !=
		    sizeof(struct nsm_error_injection_types_mask)) {
			return NSM_SW_ERROR_LENGTH;
		}
		*data = req->data;
	}
	return rc;
}

int encode_set_current_error_injection_types_v1_resp(uint8_t instance_id,
						     uint8_t cc,
						     uint16_t reason_code,
						     struct nsm_msg *msg)
{
	return encode_common_resp(
	    instance_id, cc, reason_code, NSM_TYPE_DEVICE_CONFIGURATION,
	    NSM_SET_CURRENT_ERROR_INJECTION_TYPES_V1, msg);
}

int decode_set_current_error_injection_types_v1_resp(const struct nsm_msg *msg,
						     size_t msg_len,
						     uint8_t *cc,
						     uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_NULL;
	}
	return rc;
}

int encode_get_supported_error_injection_types_v1_req(uint8_t instance_id,
						      struct nsm_msg *msg)
{
	return encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				 NSM_GET_SUPPORTED_ERROR_INJECTION_TYPES_V1,
				 msg);
}

int encode_get_current_error_injection_types_v1_req(uint8_t instance_id,
						    struct nsm_msg *msg)
{
	return encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				 NSM_GET_CURRENT_ERROR_INJECTION_TYPES_V1, msg);
}

int decode_get_error_injection_types_v1_req(const struct nsm_msg *msg,
					    size_t msg_len)
{
	return decode_common_req(msg, msg_len);
}

static int encode_get_error_injection_types_v1_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code, uint8_t command,
    const struct nsm_error_injection_types_mask *data, struct nsm_msg *msg)
{
	int rc =
	    encode_common_resp(instance_id, cc, reason_code,
			       NSM_TYPE_DEVICE_CONFIGURATION, command, msg);
	if (rc == NSM_SW_SUCCESS && cc == NSM_SUCCESS) {
		if (data == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		struct nsm_get_error_injection_types_mask_resp *resp =
		    (struct nsm_get_error_injection_types_mask_resp *)
			msg->payload;
		resp->hdr.data_size =
		    htole16(sizeof(struct nsm_error_injection_types_mask));
		resp->data = *data;
	}
	return rc;
}

int encode_get_supported_error_injection_types_v1_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    const struct nsm_error_injection_types_mask *data, struct nsm_msg *msg)
{
	return encode_get_error_injection_types_v1_resp(
	    instance_id, cc, reason_code,
	    NSM_GET_SUPPORTED_ERROR_INJECTION_TYPES_V1, data, msg);
}

int encode_get_current_error_injection_types_v1_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    const struct nsm_error_injection_types_mask *data, struct nsm_msg *msg)
{
	return encode_get_error_injection_types_v1_resp(
	    instance_id, cc, reason_code,
	    NSM_GET_CURRENT_ERROR_INJECTION_TYPES_V1, data, msg);
}

int decode_get_error_injection_types_v1_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_error_injection_types_mask *data)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (rc == NSM_SW_SUCCESS && *cc == NSM_SUCCESS) {
		if (data == NULL) {
			return NSM_SW_ERROR_NULL;
		}
		if (msg_len <
		    sizeof(struct nsm_msg_hdr) +
			sizeof(
			    struct nsm_get_error_injection_types_mask_resp)) {
			return NSM_SW_ERROR_LENGTH;
		}
		if (data_size !=
		    sizeof(struct nsm_error_injection_types_mask)) {
			return NSM_SW_ERROR_LENGTH;
		}
		struct nsm_get_error_injection_types_mask_resp *resp =
		    (struct nsm_get_error_injection_types_mask_resp *)
			msg->payload;
		*data = resp->data;
	}
	return rc;
}

int encode_get_fpga_diagnostics_settings_req(
    uint8_t instance_id, enum fpga_diagnostics_settings_data_index data_index,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_get_fpga_diagnostics_settings_req *request =
	    (struct nsm_get_fpga_diagnostics_settings_req *)msg->payload;

	request->hdr.command = NSM_GET_FPGA_DIAGNOSTICS_SETTINGS;
	request->hdr.data_size = 1;
	request->data_index = data_index;

	return NSM_SW_SUCCESS;
}

int decode_get_fpga_diagnostics_settings_req(
    const struct nsm_msg *msg, size_t msg_len,
    enum fpga_diagnostics_settings_data_index *data_index)
{
	if (msg == NULL || data_index == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_get_fpga_diagnostics_settings_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_fpga_diagnostics_settings_req *request =
	    (struct nsm_get_fpga_diagnostics_settings_req *)msg->payload;

	if (request->hdr.data_size <
	    sizeof(struct nsm_get_fpga_diagnostics_settings_req) -
		NSM_REQUEST_CONVENTION_LEN) {
		return NSM_SW_ERROR_DATA;
	}

	*data_index = request->data_index;
	return NSM_SW_SUCCESS;
}

int encode_get_fpga_diagnostics_settings_resp(uint8_t instance_id, uint8_t cc,
					      uint16_t reason_code,
					      const uint16_t data_size,
					      uint8_t *data,
					      struct nsm_msg *msg)
{
	if (msg == NULL || data == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & 0x1f;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_GET_FPGA_DIAGNOSTICS_SETTINGS, msg);
	}

	struct nsm_get_fpga_diagnostics_settings_resp *resp =
	    (struct nsm_get_fpga_diagnostics_settings_resp *)msg->payload;

	resp->hdr.command = NSM_GET_FPGA_DIAGNOSTICS_SETTINGS;
	resp->hdr.completion_code = cc;
	resp->hdr.data_size = htole16(data_size);
	memcpy(resp->data, data, data_size);
	return NSM_SW_SUCCESS;
}

int decode_get_fpga_diagnostics_settings_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc, uint16_t *data_size,
    uint16_t *reason_code, uint8_t *data, size_t data_size_max)
{
	if (msg == NULL || cc == NULL || data_size == NULL ||
	    reason_code == NULL || data == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_get_fpga_diagnostics_settings_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_fpga_diagnostics_settings_resp *resp =
	    (struct nsm_get_fpga_diagnostics_settings_resp *)msg->payload;

	*data_size = le16toh(resp->hdr.data_size);
	if (sizeof(struct nsm_msg_hdr) +
		offsetof(struct nsm_get_fpga_diagnostics_settings_resp, data) +
		(size_t)*data_size >
	    msg_len) {
		return NSM_SW_ERROR_LENGTH;
	}
	if ((size_t)*data_size > data_size_max) {
		return NSM_SW_ERROR_LENGTH;
	}
	memcpy(data, resp->data, *data_size);
	return NSM_SW_SUCCESS;
}

int encode_get_fpga_diagnostics_settings_wp_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_fpga_diagnostics_settings_wp *data, struct nsm_msg *msg)
{
	return encode_get_fpga_diagnostics_settings_resp(
	    instance_id, cc, reason_code,
	    sizeof(struct nsm_fpga_diagnostics_settings_wp), (uint8_t *)data,
	    msg);
}

int decode_get_fpga_diagnostics_settings_wp_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_fpga_diagnostics_settings_wp *data)
{
	uint16_t data_size = 0;
	int ret = decode_get_fpga_diagnostics_settings_resp(
	    msg, msg_len, cc, &data_size, reason_code, (uint8_t *)data,
	    sizeof(struct nsm_fpga_diagnostics_settings_wp));
	if (ret != NSM_SW_SUCCESS || *cc != NSM_SUCCESS)
		return ret;
	if (data_size < sizeof(struct nsm_fpga_diagnostics_settings_wp))
		ret = NSM_SW_ERROR_LENGTH;
	return ret;
}

int encode_get_fpga_diagnostics_settings_wp_jumper_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_fpga_diagnostics_settings_wp_jumper *data, struct nsm_msg *msg)
{
	return encode_get_fpga_diagnostics_settings_resp(
	    instance_id, cc, reason_code,
	    sizeof(struct nsm_fpga_diagnostics_settings_wp_jumper),
	    (uint8_t *)data, msg);
}

int decode_get_fpga_diagnostics_settings_wp_jumper_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_fpga_diagnostics_settings_wp_jumper *data)
{
	uint16_t data_size = 0;
	int ret = decode_get_fpga_diagnostics_settings_resp(
	    msg, msg_len, cc, &data_size, reason_code, (uint8_t *)data,
	    sizeof(struct nsm_fpga_diagnostics_settings_wp_jumper));
	if (ret != NSM_SW_SUCCESS || *cc != NSM_SUCCESS)
		return ret;
	if (data_size < sizeof(struct nsm_fpga_diagnostics_settings_wp_jumper))
		ret = NSM_SW_ERROR_LENGTH;
	return ret;
}

int encode_get_power_supply_status_resp(uint8_t instance_id, uint8_t cc,
					uint16_t reason_code,
					uint8_t power_supply_status,
					struct nsm_msg *msg)
{
	return encode_get_fpga_diagnostics_settings_resp(
	    instance_id, cc, reason_code, sizeof(uint8_t), &power_supply_status,
	    msg);
}

int decode_get_power_supply_status_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code,
					uint8_t *power_supply_status)
{
	uint16_t data_size = 0;
	int ret = decode_get_fpga_diagnostics_settings_resp(
	    msg, msg_len, cc, &data_size, reason_code,
	    (uint8_t *)power_supply_status, sizeof(uint8_t));
	if (ret != NSM_SW_SUCCESS || *cc != NSM_SUCCESS)
		return ret;
	if (data_size < sizeof(uint8_t))
		ret = NSM_SW_ERROR_LENGTH;
	return ret;
}

int encode_get_gpu_presence_resp(uint8_t instance_id, uint8_t cc,
				 uint16_t reason_code, uint8_t presence,
				 struct nsm_msg *msg)
{
	return encode_get_fpga_diagnostics_settings_resp(
	    instance_id, cc, reason_code, sizeof(uint8_t), &presence, msg);
}

int decode_get_gpu_presence_resp(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *cc, uint16_t *reason_code,
				 uint8_t *presence)
{
	uint16_t data_size = 0;
	int ret = decode_get_fpga_diagnostics_settings_resp(
	    msg, msg_len, cc, &data_size, reason_code, (uint8_t *)presence,
	    sizeof(uint8_t));
	if (ret != NSM_SW_SUCCESS || *cc != NSM_SUCCESS)
		return ret;
	if (data_size < sizeof(uint8_t))
		ret = NSM_SW_ERROR_LENGTH;
	return ret;
}

int encode_get_gpu_power_status_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code, uint8_t power_status,
				     struct nsm_msg *msg)
{
	return encode_get_fpga_diagnostics_settings_resp(
	    instance_id, cc, reason_code, sizeof(uint8_t), &power_status, msg);
}

int decode_get_gpu_power_status_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code,
				     uint8_t *power_status)
{
	uint16_t data_size = 0;
	int ret = decode_get_fpga_diagnostics_settings_resp(
	    msg, msg_len, cc, &data_size, reason_code, (uint8_t *)power_status,
	    sizeof(uint8_t));
	if (ret != NSM_SW_SUCCESS || *cc != NSM_SUCCESS)
		return ret;
	if (data_size < sizeof(uint8_t))
		ret = NSM_SW_ERROR_LENGTH;
	return ret;
}

int encode_get_gpu_ist_mode_resp(uint8_t instance_id, uint8_t cc,
				 uint16_t reason_code, uint8_t mode,
				 struct nsm_msg *msg)
{
	return encode_get_fpga_diagnostics_settings_resp(
	    instance_id, cc, reason_code, sizeof(uint8_t), &mode, msg);
}

int decode_get_gpu_ist_mode_resp(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *cc, uint16_t *reason_code,
				 uint8_t *mode)
{
	uint16_t data_size = 0;
	int ret = decode_get_fpga_diagnostics_settings_resp(
	    msg, msg_len, cc, &data_size, reason_code, mode, sizeof(uint8_t));
	if (ret != NSM_SW_SUCCESS || *cc != NSM_SUCCESS)
		return ret;
	if (data_size < sizeof(uint8_t))
		ret = NSM_SW_ERROR_LENGTH;
	return ret;
}

int encode_enable_disable_gpu_ist_mode_req(uint8_t instance_id,
					   uint8_t device_index, uint8_t value,
					   struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_enable_disable_gpu_ist_mode_req *request =
	    (struct nsm_enable_disable_gpu_ist_mode_req *)msg->payload;

	request->hdr.command = NSM_ENABLE_DISABLE_GPU_IST_MODE;
	request->hdr.data_size = 2;
	request->device_index = device_index;
	request->value = value;

	return NSM_SW_SUCCESS;
}

int decode_enable_disable_gpu_ist_mode_req(const struct nsm_msg *msg,
					   size_t msg_len,
					   uint8_t *device_index,
					   uint8_t *value)
{
	if (msg == NULL || device_index == NULL || value == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_enable_disable_gpu_ist_mode_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_enable_disable_gpu_ist_mode_req *request =
	    (struct nsm_enable_disable_gpu_ist_mode_req *)msg->payload;

	if (request->hdr.data_size <
	    sizeof(struct nsm_enable_disable_gpu_ist_mode_req) -
		NSM_REQUEST_CONVENTION_LEN) {
		return NSM_SW_ERROR_DATA;
	}

	*device_index = request->device_index;
	*value = request->value;
	return NSM_SW_SUCCESS;
}

int encode_enable_disable_gpu_ist_mode_resp(uint8_t instance_id, uint8_t cc,
					    uint16_t reason_code,
					    struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_ENABLE_DISABLE_GPU_IST_MODE, msg);
}

int decode_enable_disable_gpu_ist_mode_resp(const struct nsm_msg *msg,
					    size_t msg_len, uint8_t *cc,
					    uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_reconfiguration_permissions_v1_req(
    uint8_t instance_id,
    enum reconfiguration_permissions_v1_index setting_index,
    struct nsm_msg *msg)
{

	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_get_reconfiguration_permissions_v1_req *request =
	    (struct nsm_get_reconfiguration_permissions_v1_req *)msg->payload;

	request->hdr.command = NSM_GET_RECONFIGURATION_PERMISSIONS_V1;
	request->hdr.data_size = 1;
	request->setting_index = setting_index;

	return NSM_SW_SUCCESS;
}
int decode_get_reconfiguration_permissions_v1_req(
    const struct nsm_msg *msg, size_t msg_len,
    enum reconfiguration_permissions_v1_index *setting_index)
{
	if (msg == NULL || setting_index == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_get_reconfiguration_permissions_v1_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_reconfiguration_permissions_v1_req *request =
	    (struct nsm_get_reconfiguration_permissions_v1_req *)msg->payload;

	if (request->hdr.data_size <
	    sizeof(struct nsm_get_reconfiguration_permissions_v1_req) -
		NSM_REQUEST_CONVENTION_LEN) {
		return NSM_SW_ERROR_DATA;
	}

	*setting_index = request->setting_index;
	return NSM_SW_SUCCESS;
}

int encode_get_reconfiguration_permissions_v1_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_reconfiguration_permissions_v1 *data, struct nsm_msg *msg)
{
	if (msg == NULL || data == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & 0x1f;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_GET_RECONFIGURATION_PERMISSIONS_V1,
		    msg);
	}

	struct nsm_get_reconfiguration_permissions_v1_resp *resp =
	    (struct nsm_get_reconfiguration_permissions_v1_resp *)msg->payload;

	uint16_t data_size = sizeof(struct nsm_reconfiguration_permissions_v1);
	resp->hdr.command = NSM_GET_RECONFIGURATION_PERMISSIONS_V1;
	resp->hdr.completion_code = cc;
	resp->hdr.data_size = htole16(data_size);
	resp->data = *data;
	return NSM_SW_SUCCESS;
}

int decode_get_reconfiguration_permissions_v1_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_reconfiguration_permissions_v1 *data)
{
	if (msg == NULL || cc == NULL || reason_code == NULL || data == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_get_reconfiguration_permissions_v1_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_reconfiguration_permissions_v1_resp *resp =
	    (struct nsm_get_reconfiguration_permissions_v1_resp *)msg->payload;

	*data = resp->data;
	return NSM_SW_SUCCESS;
}

int encode_set_reconfiguration_permissions_v1_req(
    uint8_t instance_id,
    enum reconfiguration_permissions_v1_index setting_index,
    enum reconfiguration_permissions_v1_setting configuration,
    uint8_t permission, struct nsm_msg *msg)
{

	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_set_reconfiguration_permissions_v1_req *request =
	    (struct nsm_set_reconfiguration_permissions_v1_req *)msg->payload;

	request->hdr.command = NSM_SET_RECONFIGURATION_PERMISSIONS_V1;
	request->hdr.data_size = 3;
	request->setting_index = setting_index;
	request->configuration = configuration;
	request->permission = permission;

	return NSM_SW_SUCCESS;
}

int decode_set_reconfiguration_permissions_v1_req(
    const struct nsm_msg *msg, size_t msg_len,
    enum reconfiguration_permissions_v1_index *setting_index,
    enum reconfiguration_permissions_v1_setting *configuration,
    uint8_t *permission)
{
	if (msg == NULL || setting_index == NULL || configuration == NULL ||
	    permission == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_set_reconfiguration_permissions_v1_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_set_reconfiguration_permissions_v1_req *request =
	    (struct nsm_set_reconfiguration_permissions_v1_req *)msg->payload;

	if (request->hdr.data_size <
	    sizeof(struct nsm_set_reconfiguration_permissions_v1_req) -
		NSM_REQUEST_CONVENTION_LEN) {
		return NSM_SW_ERROR_DATA;
	}

	*setting_index = request->setting_index;
	*configuration = request->configuration;
	*permission = request->permission;
	return NSM_SW_SUCCESS;
}

int encode_set_reconfiguration_permissions_v1_resp(uint8_t instance_id,
						   uint8_t cc,
						   uint16_t reason_code,
						   struct nsm_msg *msg)
{

	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_RECONFIGURATION_PERMISSIONS_V1, msg);
}

int decode_set_reconfiguration_permissions_v1_resp(const struct nsm_msg *msg,
						   size_t msg_len, uint8_t *cc,
						   uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_confidential_compute_mode_v1_req(uint8_t instance_id,
						struct nsm_msg *msg)
{
	return encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				 NSM_GET_CONFIDENTIAL_COMPUTE_MODE_V1, msg);
}

int decode_get_confidential_compute_mode_v1_req(const struct nsm_msg *msg,
						size_t msg_len)
{
	return decode_common_req(msg, msg_len);
}

int encode_get_confidential_compute_mode_v1_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code, uint8_t current_mode,
    uint8_t pending_mode, struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & 0x1f;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_GET_CONFIDENTIAL_COMPUTE_MODE_V1, msg);
	}

	struct nsm_get_confidential_compute_mode_v1_resp *resp =
	    (struct nsm_get_confidential_compute_mode_v1_resp *)msg->payload;

	resp->hdr.command = NSM_GET_CONFIDENTIAL_COMPUTE_MODE_V1;
	resp->hdr.completion_code = cc;
	resp->hdr.data_size =
	    htole16(sizeof(struct nsm_get_confidential_compute_mode_v1_resp) -
		    sizeof(struct nsm_common_resp));
	resp->current_mode = current_mode;
	resp->pending_mode = pending_mode;
	return NSM_SW_SUCCESS;
}

int decode_get_confidential_compute_mode_v1_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc, uint16_t *data_size,
    uint16_t *reason_code, uint8_t *current_mode, uint8_t *pending_mode)
{
	if (msg == NULL || cc == NULL || data_size == NULL ||
	    current_mode == NULL || pending_mode == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len !=
	    (sizeof(struct nsm_msg_hdr)) +
		sizeof(struct nsm_get_confidential_compute_mode_v1_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_confidential_compute_mode_v1_resp *resp =
	    (struct nsm_get_confidential_compute_mode_v1_resp *)msg->payload;

	*data_size = le16toh(resp->hdr.data_size);

	if ((*data_size) !=
	    (sizeof(struct nsm_get_confidential_compute_mode_v1_resp) -
	     sizeof(struct nsm_common_resp))) {
		return NSM_SW_ERROR_DATA;
	}
	*current_mode = resp->current_mode;
	*pending_mode = resp->pending_mode;
	return NSM_SW_SUCCESS;
}

int encode_set_confidential_compute_mode_v1_req(uint8_t instance_id,
						uint8_t mode,
						struct nsm_msg *msg)
{
	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_SET_CONFIDENTIAL_COMPUTE_MODE_V1, msg);
	if (rc == NSM_SW_SUCCESS) {
		struct nsm_set_confidential_compute_mode_v1_req *req =
		    (struct nsm_set_confidential_compute_mode_v1_req *)
			msg->payload;
		req->hdr.data_size =
		    sizeof(struct nsm_set_confidential_compute_mode_v1_req) -
		    sizeof(struct nsm_common_req);
		req->mode = mode;
	}
	return rc;
}

int decode_set_confidential_compute_mode_v1_req(const struct nsm_msg *msg,
						size_t msg_len, uint8_t *mode)
{
	if (msg == NULL || mode == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len !=
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_set_confidential_compute_mode_v1_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_set_confidential_compute_mode_v1_req *request =
	    (struct nsm_set_confidential_compute_mode_v1_req *)msg->payload;

	if (request->hdr.data_size !=
	    sizeof(struct nsm_set_confidential_compute_mode_v1_req) -
		sizeof(struct nsm_common_req)) {
		return NSM_SW_ERROR_DATA;
	}

	*mode = request->mode;
	return NSM_SW_SUCCESS;
}

int encode_set_confidential_compute_mode_v1_resp(uint8_t instance_id,
						 uint8_t cc,
						 uint16_t reason_code,
						 struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_CONFIDENTIAL_COMPUTE_MODE_V1, msg);
}

int decode_set_confidential_compute_mode_v1_resp(const struct nsm_msg *msg,
						 size_t msg_len, uint8_t *cc,
						 uint16_t *data_size,
						 uint16_t *reason_code)
{
	return decode_common_resp(msg, msg_len, cc, data_size, reason_code);
}

// Get EGM Mode Command, NSM T5 spec
int encode_get_EGM_mode_req(uint8_t instance_id, struct nsm_msg *msg)
{
	return encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				 NSM_GET_EGM_MODE, msg);
}

int decode_get_EGM_mode_req(const struct nsm_msg *msg, size_t msg_len)
{
	return decode_common_req(msg, msg_len);
}

// Get EGM Mode Command, NSM T5 spec
int encode_get_EGM_mode_resp(uint8_t instance_id, uint8_t cc,
			     uint16_t reason_code, bitfield8_t *flags,
			     struct nsm_msg *msg)
{
	if (msg == NULL || flags == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & 0x1f;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SUCCESS) {
		return rc;
	}
	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code, NSM_GET_EGM_MODE,
					  msg);
	}

	struct nsm_get_EGM_mode_resp *resp =
	    (struct nsm_get_EGM_mode_resp *)msg->payload;
	resp->hdr.command = NSM_GET_EGM_MODE;
	resp->hdr.completion_code = cc;
	uint16_t data_size = htole16(sizeof(struct nsm_get_EGM_mode_resp) -
				     sizeof(struct nsm_common_resp));
	resp->hdr.data_size = htole16(data_size);
	memcpy(&(resp->flags), flags, data_size);

	return NSM_SW_SUCCESS;
}

// Get EGM Mode Command, NSM T5 spec
int decode_get_EGM_mode_resp(const struct nsm_msg *msg, size_t msg_len,
			     uint8_t *cc, uint16_t *data_size,
			     uint16_t *reason_code, bitfield8_t *flags)
{
	if (msg == NULL || cc == NULL || data_size == NULL || flags == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len != (sizeof(struct nsm_msg_hdr)) +
			   sizeof(struct nsm_get_EGM_mode_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_EGM_mode_resp *resp =
	    (struct nsm_get_EGM_mode_resp *)msg->payload;

	if (resp->hdr.command != NSM_GET_EGM_MODE) {
		return NSM_SW_ERROR_DATA;
	}
	*data_size = le16toh(resp->hdr.data_size);

	if ((*data_size) != (sizeof(struct nsm_get_EGM_mode_resp) -
			     sizeof(struct nsm_common_resp))) {
		return NSM_SW_ERROR_DATA;
	}
	memcpy(flags, &(resp->flags), sizeof(bitfield8_t));

	return NSM_SW_SUCCESS;
}

// Set EGM Mode Command, NSM T5 spec
int encode_set_EGM_mode_req(uint8_t instance_id, uint8_t requested_mode,
			    struct nsm_msg *msg)
{
	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_SET_EGM_MODE, msg);

	if (rc == NSM_SW_SUCCESS) {
		struct nsm_set_EGM_mode_req *request =
		    (struct nsm_set_EGM_mode_req *)msg->payload;
		request->hdr.data_size = htole16(sizeof(uint8_t));
		request->requested_mode = requested_mode;
	}
	return rc;
}

// Set EGM Mode Command, NSM T5 spec
int decode_set_EGM_mode_req(const struct nsm_msg *msg, size_t msg_len,
			    uint8_t *requested_mode)
{
	if (msg == NULL || requested_mode == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len !=
	    sizeof(struct nsm_msg_hdr) + sizeof(struct nsm_set_EGM_mode_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_set_EGM_mode_req *request =
	    (struct nsm_set_EGM_mode_req *)msg->payload;

	if (request->hdr.data_size != sizeof(uint8_t)) {
		return NSM_SW_ERROR_DATA;
	}

	*requested_mode = request->requested_mode;
	return NSM_SW_SUCCESS;
}

int encode_set_EGM_mode_resp(uint8_t instance_id, uint8_t cc,
			     uint16_t reason_code, struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_EGM_MODE, msg);
}

int decode_set_EGM_mode_resp(const struct nsm_msg *msg, size_t msg_len,
			     uint8_t *cc, uint16_t *data_size,
			     uint16_t *reason_code)
{
	return decode_common_resp(msg, msg_len, cc, data_size, reason_code);
}

int encode_set_device_mode_setting_req(
    uint8_t instance_id, uint8_t device_mode_index,
    enum nsm_l1_prediction_mode_config device_mode, struct nsm_msg *msg)
{
	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_SET_DEVICE_MODE_SETTING, msg);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_set_device_mode_setting_req *request =
	    (struct nsm_set_device_mode_setting_req *)msg->payload;

	request->hdr.data_size =
	    sizeof(struct nsm_set_device_mode_setting_req) -
	    sizeof(struct nsm_common_req);
	request->device_mode_index = device_mode_index;
	request->device_mode = device_mode;

	return NSM_SW_SUCCESS;
}

int decode_set_device_mode_settings_req(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *device_mode_index,
    enum nsm_l1_prediction_mode_config *device_mode)
{
	if (msg == NULL || device_mode_index == NULL || device_mode == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len != sizeof(struct nsm_msg_hdr) +
			   sizeof(struct nsm_set_device_mode_setting_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_set_device_mode_setting_req *request =
	    (struct nsm_set_device_mode_setting_req *)msg->payload;

	if (request->hdr.data_size !=
	    sizeof(struct nsm_set_device_mode_setting_req) -
		sizeof(struct nsm_common_req)) {
		return NSM_SW_ERROR_DATA;
	}

	*device_mode_index = request->device_mode_index;
	*device_mode = request->device_mode;

	return NSM_SW_SUCCESS;
}

int encode_set_device_mode_settings_resp(uint8_t instance_id, uint8_t cc,
					 uint16_t reason_code,
					 struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_DEVICE_MODE_SETTING, msg);
}

int decode_set_device_mode_setting_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_device_mode_setting_req(uint8_t instance_id,
				       uint8_t device_mode_index,
				       struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_get_device_mode_setting_req *request =
	    (struct nsm_get_device_mode_setting_req *)msg->payload;

	request->hdr.command = NSM_GET_DEVICE_MODE_SETTING;
	request->hdr.data_size = 1;
	request->device_mode_index = device_mode_index;

	return NSM_SW_SUCCESS;
}

int decode_get_device_mode_setting_req(const struct nsm_msg *msg,
				       size_t msg_len,
				       uint8_t *device_mode_index)
{
	if (msg == NULL || device_mode_index == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_get_device_mode_setting_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_device_mode_setting_req *request =
	    (struct nsm_get_device_mode_setting_req *)msg->payload;

	if (request->hdr.data_size <
	    sizeof(struct nsm_get_device_mode_setting_req) -
		sizeof(struct nsm_common_req)) {
		return NSM_SW_ERROR_DATA;
	}

	*device_mode_index = request->device_mode_index;
	return NSM_SW_SUCCESS;
}

int encode_get_device_mode_settings_resp(uint8_t instance_id, uint8_t cc,
					 uint16_t reason_code,
					 uint8_t device_mode,
					 struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_GET_DEVICE_MODE_SETTING, msg);
	}

	struct nsm_get_device_mode_setting_resp *resp =
	    (struct nsm_get_device_mode_setting_resp *)msg->payload;

	uint16_t data_size =
	    htole16(sizeof(struct nsm_get_device_mode_setting_resp) -
		    sizeof(struct nsm_common_resp));
	resp->hdr.data_size = htole16(data_size);
	resp->hdr.command = NSM_GET_DEVICE_MODE_SETTING;
	resp->hdr.completion_code = cc;
	resp->device_mode = device_mode;

	return NSM_SW_SUCCESS;
}

int decode_get_device_mode_setting_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, enum nsm_l1_prediction_mode_config *device_mode)
{
	if (msg == NULL || cc == NULL || reason_code == NULL ||
	    device_mode == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_get_device_mode_setting_resp)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_device_mode_setting_resp *resp =
	    (struct nsm_get_device_mode_setting_resp *)msg->payload;

	*device_mode = resp->device_mode;

	return NSM_SW_SUCCESS;
}

int encode_get_device_mode_settings_v2_req(uint8_t instance_id,
					   uint32_t device_mode_index,
					   struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_GET_DEVICE_MODE_SETTINGS_V2, msg);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_get_device_mode_settings_v2_req *request =
	    (struct nsm_get_device_mode_settings_v2_req *)msg->payload;

	request->hdr.data_size = sizeof(request->device_mode_index);
	request->device_mode_index = htole32(device_mode_index);

	return NSM_SW_SUCCESS;
}

int decode_get_device_mode_settings_v2_req(const struct nsm_msg *msg,
					   size_t msg_len,
					   uint32_t *device_mode_index)
{
	if (msg == NULL || device_mode_index == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_get_device_mode_settings_v2_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_device_mode_settings_v2_req *request =
	    (struct nsm_get_device_mode_settings_v2_req *)msg->payload;

	if (request->hdr.data_size != sizeof(request->device_mode_index)) {
		return NSM_SW_ERROR_DATA;
	}

	*device_mode_index = le32toh(request->device_mode_index);
	return NSM_SW_SUCCESS;
}

int encode_get_device_mode_settings_v2_resp(uint8_t instance_id, uint8_t cc,
					    uint16_t reason_code,
					    const uint8_t *current_mode_data,
					    uint16_t current_mode_length,
					    const uint8_t *pending_mode_data,
					    uint16_t pending_mode_length,
					    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & INSTANCEID_MASK;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_GET_DEVICE_MODE_SETTINGS_V2, msg);
	}

	if (current_mode_data == NULL && current_mode_length > 0) {
		return NSM_SW_ERROR_NULL;
	}
	if (pending_mode_data == NULL && pending_mode_length > 0) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_get_device_mode_settings_v2_resp *resp =
	    (struct nsm_get_device_mode_settings_v2_resp *)msg->payload;

	resp->hdr.command = NSM_GET_DEVICE_MODE_SETTINGS_V2;
	resp->hdr.completion_code = cc;
	resp->current_mode_length = htole16(current_mode_length);
	resp->pending_mode_length = htole16(pending_mode_length);

	uint16_t data_size = sizeof(resp->current_mode_length) +
			     sizeof(resp->pending_mode_length) +
			     current_mode_length + pending_mode_length;
	resp->hdr.data_size = htole16(data_size);

	if (current_mode_length > 0) {
		memcpy(resp->mode_data, current_mode_data, current_mode_length);
	}
	if (pending_mode_length > 0) {
		memcpy(resp->mode_data + current_mode_length, pending_mode_data,
		       pending_mode_length);
	}

	return NSM_SW_SUCCESS;
}

int decode_get_device_mode_settings_v2_resp(const struct nsm_msg *msg,
					    size_t msg_len, uint8_t *cc,
					    uint16_t *reason_code,
					    uint8_t *current_mode_data,
					    uint16_t *current_mode_length,
					    uint8_t *pending_mode_data,
					    uint16_t *pending_mode_length)
{
	if (msg == NULL || cc == NULL || reason_code == NULL ||
	    current_mode_length == NULL || pending_mode_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_get_device_mode_settings_v2_resp) -
			  sizeof(uint8_t)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_device_mode_settings_v2_resp *resp =
	    (struct nsm_get_device_mode_settings_v2_resp *)msg->payload;

	*current_mode_length = le16toh(resp->current_mode_length);
	*pending_mode_length = le16toh(resp->pending_mode_length);

	uint16_t expected_data_size = sizeof(resp->current_mode_length) +
				      sizeof(resp->pending_mode_length) +
				      *current_mode_length +
				      *pending_mode_length;
	if (le16toh(resp->hdr.data_size) != expected_data_size) {
		return NSM_SW_ERROR_LENGTH;
	}

	if (sizeof(struct nsm_msg_hdr) +
		offsetof(struct nsm_get_device_mode_settings_v2_resp,
			 mode_data) +
		(size_t)*current_mode_length + (size_t)*pending_mode_length >
	    msg_len) {
		return NSM_SW_ERROR_LENGTH;
	}

	if (*current_mode_length > 0 && current_mode_data != NULL) {
		memcpy(current_mode_data, resp->mode_data,
		       *current_mode_length);
	}
	if (*pending_mode_length > 0 && pending_mode_data != NULL) {
		memcpy(pending_mode_data,
		       resp->mode_data + *current_mode_length,
		       *pending_mode_length);
	}

	return NSM_SW_SUCCESS;
}

int encode_set_device_mode_settings_v2_req(uint8_t instance_id,
					   uint32_t device_mode_index,
					   const uint8_t *device_mode_data,
					   uint16_t device_mode_data_length,
					   struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (device_mode_data == NULL && device_mode_data_length > 0) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_SET_DEVICE_MODE_SETTINGS_V2, msg);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_set_device_mode_settings_v2_req *request =
	    (struct nsm_set_device_mode_settings_v2_req *)msg->payload;

	request->hdr.data_size =
	    sizeof(request->device_mode_index) + device_mode_data_length;
	request->device_mode_index = htole32(device_mode_index);

	if (device_mode_data_length > 0) {
		memcpy(request->device_mode_data, device_mode_data,
		       device_mode_data_length);
	}

	return NSM_SW_SUCCESS;
}

int decode_set_device_mode_settings_v2_req(const struct nsm_msg *msg,
					   size_t msg_len,
					   uint32_t *device_mode_index,
					   uint8_t *device_mode_data,
					   uint16_t *device_mode_data_length)
{
	if (msg == NULL || device_mode_index == NULL ||
	    device_mode_data_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_set_device_mode_settings_v2_req) -
			  sizeof(uint8_t)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_set_device_mode_settings_v2_req *request =
	    (struct nsm_set_device_mode_settings_v2_req *)msg->payload;

	if (request->hdr.data_size < sizeof(request->device_mode_index)) {
		return NSM_SW_ERROR_DATA;
	}

	*device_mode_index = le32toh(request->device_mode_index);
	*device_mode_data_length =
	    request->hdr.data_size - sizeof(request->device_mode_index);

	if (sizeof(struct nsm_msg_hdr) +
		offsetof(struct nsm_set_device_mode_settings_v2_req,
			 device_mode_data) +
		(size_t)*device_mode_data_length >
	    msg_len) {
		return NSM_SW_ERROR_LENGTH;
	}

	if (*device_mode_data_length > 0 && device_mode_data != NULL) {
		memcpy(device_mode_data, request->device_mode_data,
		       *device_mode_data_length);
	}

	return NSM_SW_SUCCESS;
}

int encode_set_device_mode_settings_v2_resp(uint8_t instance_id, uint8_t cc,
					    uint16_t reason_code,
					    struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_DEVICE_MODE_SETTINGS_V2, msg);
}

int decode_set_device_mode_settings_v2_resp(const struct nsm_msg *msg,
					    size_t msg_len, uint8_t *cc,
					    uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_supported_device_modes_req(uint8_t instance_id,
					  struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_common_req *request = (struct nsm_common_req *)msg->payload;
	request->command = NSM_GET_SUPPORTED_DEVICE_MODES_V2;
	request->data_size = 0;

	return NSM_SW_SUCCESS;
}

int decode_get_supported_device_modes_req(const struct nsm_msg *msg,
					  size_t msg_len)
{
	return decode_common_req(msg, msg_len);
}

int encode_get_supported_device_modes_resp(uint8_t instance_id, uint8_t cc,
					   uint16_t reason_code,
					   uint16_t handle, uint16_t mode_count,
					   const uint32_t *supported_mode_list,
					   struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & INSTANCEID_MASK;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_GET_SUPPORTED_DEVICE_MODES_V2, msg);
	}

	if (supported_mode_list == NULL && mode_count > 0) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_get_supported_device_modes_resp *resp =
	    (struct nsm_get_supported_device_modes_resp *)msg->payload;

	resp->hdr.command = NSM_GET_SUPPORTED_DEVICE_MODES_V2;
	resp->hdr.completion_code = cc;
	resp->handle = htole16(handle);
	resp->mode_count = htole16(mode_count);

	uint16_t data_size = sizeof(resp->handle) + sizeof(resp->mode_count) +
			     mode_count * sizeof(resp->supported_mode_list[0]);
	resp->hdr.data_size = htole16(data_size);

	for (uint16_t i = 0; i < mode_count; i++) {
		resp->supported_mode_list[i] = htole32(supported_mode_list[i]);
	}

	return NSM_SW_SUCCESS;
}

int decode_get_supported_device_modes_resp(const struct nsm_msg *msg,
					   size_t msg_len, uint8_t *cc,
					   uint16_t *reason_code,
					   uint16_t *handle,
					   uint16_t *mode_count,
					   uint32_t *supported_mode_list)
{
	if (msg == NULL || cc == NULL || reason_code == NULL ||
	    handle == NULL || mode_count == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_get_supported_device_modes_resp *response =
	    (struct nsm_get_supported_device_modes_resp *)msg->payload;

	if (msg_len < sizeof(struct nsm_msg_hdr) + sizeof(response->hdr) +
			  sizeof(response->handle) +
			  sizeof(response->mode_count)) {
		return NSM_SW_ERROR_LENGTH;
	}

	*handle = le16toh(response->handle);
	*mode_count = le16toh(response->mode_count);

	uint16_t expected_data_size =
	    sizeof(response->handle) + sizeof(response->mode_count) +
	    (*mode_count) * sizeof(response->supported_mode_list[0]);

	if (le16toh(response->hdr.data_size) != expected_data_size) {
		return NSM_SW_ERROR_LENGTH;
	}

	if (*mode_count > 0 && supported_mode_list != NULL) {
		for (uint16_t i = 0; i < *mode_count; i++) {
			supported_mode_list[i] =
			    le32toh(response->supported_mode_list[i]);
		}
	}

	return NSM_SW_SUCCESS;
}

#define NSM_SUPPORTED_MODES_PAGED_FIXED_DATA_SIZE (2 * sizeof(uint32_t))
#define NSM_SUPPORTED_MODES_PAGED_MAX_COUNT                                    \
	((UINT16_MAX - NSM_SUPPORTED_MODES_PAGED_FIXED_DATA_SIZE) /            \
	 sizeof(uint32_t))

int encode_get_supported_device_modes_paged_req(uint8_t instance_id,
						uint32_t handle,
						struct nsm_msg *msg)
{
	int rc = encode_common_req(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				   NSM_GET_SUPPORTED_DEVICE_MODES_V2, msg);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_get_supported_device_modes_paged_req *request =
	    (struct nsm_get_supported_device_modes_paged_req *)msg->payload;
	request->hdr.data_size = sizeof(request->handle);
	request->handle = htole32(handle);
	return NSM_SW_SUCCESS;
}

int decode_get_supported_device_modes_paged_req(const struct nsm_msg *msg,
						size_t msg_len,
						uint32_t *handle)
{
	if (handle == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	int rc = decode_common_req(msg, msg_len);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	if (msg_len !=
	    sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_get_supported_device_modes_paged_req)) {
		return NSM_SW_ERROR_LENGTH;
	}

	const struct nsm_get_supported_device_modes_paged_req *request =
	    (const struct nsm_get_supported_device_modes_paged_req *)
		msg->payload;
	if (request->hdr.data_size != sizeof(request->handle)) {
		return NSM_SW_ERROR_DATA;
	}
	*handle = le32toh(request->handle);
	return NSM_SW_SUCCESS;
}

int encode_get_supported_device_modes_paged_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code, uint32_t next_handle,
    uint32_t mode_count, const uint32_t *supported_mode_list,
    struct nsm_msg *msg)
{
	if (cc == NSM_SUCCESS) {
		if (mode_count > NSM_SUPPORTED_MODES_PAGED_MAX_COUNT) {
			return NSM_SW_ERROR_DATA;
		}
		if (mode_count > 0 && supported_mode_list == NULL) {
			return NSM_SW_ERROR_NULL;
		}
	}

	int rc = encode_common_resp(instance_id, cc, reason_code,
				    NSM_TYPE_DEVICE_CONFIGURATION,
				    NSM_GET_SUPPORTED_DEVICE_MODES_V2, msg);
	if (rc != NSM_SW_SUCCESS || cc != NSM_SUCCESS) {
		return rc;
	}

	struct nsm_get_supported_device_modes_paged_resp *resp =
	    (struct nsm_get_supported_device_modes_paged_resp *)msg->payload;
	resp->hdr.data_size =
	    htole16(NSM_SUPPORTED_MODES_PAGED_FIXED_DATA_SIZE +
		    mode_count * sizeof(uint32_t));
	resp->next_handle = htole32(next_handle);
	resp->mode_count = htole32(mode_count);
	for (uint32_t i = 0; i < mode_count; i++) {
		resp->supported_mode_list[i] = htole32(supported_mode_list[i]);
	}
	return NSM_SW_SUCCESS;
}

int decode_get_supported_device_modes_paged_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint32_t *next_handle, uint32_t *mode_count,
    uint32_t *supported_mode_list, uint32_t max_modes)
{
	if (next_handle == NULL || mode_count == NULL ||
	    (supported_mode_list == NULL && max_modes > 0)) {
		return NSM_SW_ERROR_NULL;
	}

	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	const size_t fixed_len = sizeof(struct nsm_msg_hdr) +
				 sizeof(struct nsm_common_resp) +
				 NSM_SUPPORTED_MODES_PAGED_FIXED_DATA_SIZE;
	if (msg_len < fixed_len) {
		return NSM_SW_ERROR_LENGTH;
	}

	const struct nsm_get_supported_device_modes_paged_resp *resp =
	    (const struct nsm_get_supported_device_modes_paged_resp *)
		msg->payload;
	uint32_t count = le32toh(resp->mode_count);
	if (count > NSM_SUPPORTED_MODES_PAGED_MAX_COUNT ||
	    data_size != NSM_SUPPORTED_MODES_PAGED_FIXED_DATA_SIZE +
			     count * sizeof(uint32_t)) {
		return NSM_SW_ERROR_DATA;
	}
	if (msg_len != fixed_len + count * sizeof(uint32_t)) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (count > max_modes) {
		return NSM_SW_ERROR_LENGTH;
	}

	*next_handle = le32toh(resp->next_handle);
	*mode_count = count;
	for (uint32_t i = 0; i < count; i++) {
		supported_mode_list[i] = le32toh(resp->supported_mode_list[i]);
	}
	return NSM_SW_SUCCESS;
}

/* --- Get/Set Device Config (Type 5, commands 0x10, 0x11) — V2 header --- */

int encode_set_device_config_v2_req(uint8_t instance_id,
				    uint32_t device_config_type,
				    const uint8_t *data, uint16_t data_length,
				    struct nsm_msg *msg)
{
	if (msg == NULL || (data == NULL && data_length > 0)) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_set_device_config_v2_req *request =
	    (struct nsm_set_device_config_v2_req *)msg->payload;

	if ((uint32_t)sizeof(request->device_config_type) +
		(uint32_t)data_length >
	    UINT16_MAX) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header_v2(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	request->hdr.command = NSM_SET_DEVICE_CONFIG_V2;
	request->hdr.data_size =
	    htole16(sizeof(request->device_config_type) + data_length);
	request->device_config_type = htole32(device_config_type);

	if (data_length > 0) {
		memcpy(request->data, data, data_length);
	}

	return NSM_SW_SUCCESS;
}

int decode_set_device_config_v2_req(const struct nsm_msg *msg, size_t msg_len,
				    uint32_t *device_config_type, uint8_t *data,
				    uint16_t *data_length)
{
	if (msg == NULL || device_config_type == NULL || data_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_common_req_v2(msg, msg_len);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_set_device_config_v2_req *request =
	    (struct nsm_set_device_config_v2_req *)msg->payload;

	if (request->hdr.command != NSM_SET_DEVICE_CONFIG_V2) {
		return NSM_SW_ERROR_DATA;
	}

	uint16_t payload_size = le16toh(request->hdr.data_size);
	if (payload_size < sizeof(request->device_config_type)) {
		return NSM_SW_ERROR_DATA;
	}

	*device_config_type = le32toh(request->device_config_type);
	*data_length = payload_size - sizeof(request->device_config_type);

	if ((size_t)sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_common_req_v2) + (size_t)payload_size >
	    msg_len) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (*data_length > 0 && data == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (*data_length > 0) {
		memcpy(data, request->data, *data_length);
	}

	return NSM_SW_SUCCESS;
}

int encode_set_device_config_v2_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code, struct nsm_msg *msg)
{
	return encode_common_resp(instance_id, cc, reason_code,
				  NSM_TYPE_DEVICE_CONFIGURATION,
				  NSM_SET_DEVICE_CONFIG_V2, msg);
}

int decode_set_device_config_v2_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code)
{
	uint16_t data_size = 0;
	int rc = decode_common_resp(msg, msg_len, cc, &data_size, reason_code);
	if (data_size != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	return rc;
}

int encode_get_device_config_v2_req(uint8_t instance_id,
				    uint32_t device_config_type,
				    const uint8_t *query_data,
				    uint16_t query_length, struct nsm_msg *msg)
{
	if (msg == NULL || (query_data == NULL && query_length > 0)) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_get_device_config_v2_req *request =
	    (struct nsm_get_device_config_v2_req *)msg->payload;

	if ((uint32_t)sizeof(request->device_config_type) +
		(uint32_t)query_length >
	    UINT16_MAX) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header_v2(&header, &(msg->hdr));
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	request->hdr.command = NSM_GET_DEVICE_CONFIG_V2;
	request->hdr.data_size =
	    htole16(sizeof(request->device_config_type) + query_length);
	request->device_config_type = htole32(device_config_type);

	if (query_length > 0) {
		memcpy(request->device_config_query, query_data, query_length);
	}

	return NSM_SW_SUCCESS;
}

int decode_get_device_config_v2_req(const struct nsm_msg *msg, size_t msg_len,
				    uint32_t *device_config_type,
				    uint8_t *query_data, uint16_t *query_length)
{
	if (msg == NULL || device_config_type == NULL || query_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_common_req_v2(msg, msg_len);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	struct nsm_get_device_config_v2_req *request =
	    (struct nsm_get_device_config_v2_req *)msg->payload;

	if (request->hdr.command != NSM_GET_DEVICE_CONFIG_V2) {
		return NSM_SW_ERROR_DATA;
	}

	uint16_t payload_size = le16toh(request->hdr.data_size);
	if (payload_size < sizeof(request->device_config_type)) {
		return NSM_SW_ERROR_DATA;
	}

	*device_config_type = le32toh(request->device_config_type);
	*query_length = payload_size - sizeof(request->device_config_type);

	if ((size_t)sizeof(struct nsm_msg_hdr) +
		sizeof(struct nsm_common_req_v2) + (size_t)payload_size >
	    msg_len) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (*query_length > 0 && query_data == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (*query_length > 0) {
		memcpy(query_data, request->device_config_query, *query_length);
	}

	return NSM_SW_SUCCESS;
}

int encode_get_device_config_v2_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code,
				     const uint8_t *current_config_data,
				     uint16_t current_config_length,
				     const uint8_t *pending_config_data,
				     uint16_t pending_config_length,
				     struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & INSTANCEID_MASK;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;

	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}

	if (cc != NSM_SUCCESS) {
		return encode_reason_code(cc, reason_code,
					  NSM_GET_DEVICE_CONFIG_V2, msg);
	}

	if (current_config_data == NULL && current_config_length > 0) {
		return NSM_SW_ERROR_NULL;
	}
	if (pending_config_data == NULL && pending_config_length > 0) {
		return NSM_SW_ERROR_NULL;
	}
	{
		uint32_t fixed =
		    (uint32_t)sizeof(uint16_t) + (uint32_t)sizeof(uint16_t);
		uint32_t total = fixed + (uint32_t)current_config_length +
				 (uint32_t)pending_config_length;
		if (total > UINT16_MAX) {
			return NSM_SW_ERROR_LENGTH;
		}
	}

	struct nsm_get_device_config_v2_resp *resp =
	    (struct nsm_get_device_config_v2_resp *)msg->payload;

	resp->hdr.command = NSM_GET_DEVICE_CONFIG_V2;
	resp->hdr.completion_code = cc;
	resp->current_config_length = htole16(current_config_length);
	resp->pending_config_length = htole16(pending_config_length);

	uint16_t data_size =
	    (uint16_t)((uint32_t)sizeof(resp->current_config_length) +
		       (uint32_t)sizeof(resp->pending_config_length) +
		       (uint32_t)current_config_length +
		       (uint32_t)pending_config_length);
	resp->hdr.data_size = htole16(data_size);

	if (current_config_length > 0) {
		memcpy(resp->config_data, current_config_data,
		       current_config_length);
	}
	if (pending_config_length > 0) {
		memcpy(resp->config_data + current_config_length,
		       pending_config_data, pending_config_length);
	}

	return NSM_SW_SUCCESS;
}

int decode_get_device_config_v2_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code,
				     uint8_t *current_config_data,
				     uint16_t *current_config_length,
				     uint8_t *pending_config_data,
				     uint16_t *pending_config_length)
{
	if (msg == NULL || cc == NULL || reason_code == NULL ||
	    current_config_length == NULL || pending_config_length == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}

	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_get_device_config_v2_resp) -
			  sizeof(uint8_t)) {
		return NSM_SW_ERROR_LENGTH;
	}

	struct nsm_get_device_config_v2_resp *resp =
	    (struct nsm_get_device_config_v2_resp *)msg->payload;

	*current_config_length = le16toh(resp->current_config_length);
	*pending_config_length = le16toh(resp->pending_config_length);

	uint32_t expected_data_size =
	    (uint32_t)sizeof(resp->current_config_length) +
	    (uint32_t)sizeof(resp->pending_config_length) +
	    (uint32_t)*current_config_length + (uint32_t)*pending_config_length;
	if (expected_data_size > UINT16_MAX) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (le16toh(resp->hdr.data_size) != expected_data_size) {
		return NSM_SW_ERROR_LENGTH;
	}

	if (sizeof(struct nsm_msg_hdr) +
		offsetof(struct nsm_get_device_config_v2_resp, config_data) +
		(size_t)*current_config_length +
		(size_t)*pending_config_length >
	    msg_len) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (*current_config_length > 0 && current_config_data == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (*pending_config_length > 0 && pending_config_data == NULL) {
		return NSM_SW_ERROR_NULL;
	}

	if (*current_config_length > 0) {
		memcpy(current_config_data, resp->config_data,
		       *current_config_length);
	}
	if (*pending_config_length > 0) {
		memcpy(pending_config_data,
		       resp->config_data + *current_config_length,
		       *pending_config_length);
	}

	return NSM_SW_SUCCESS;
}

int encode_nsm_device_config_request_event_v1(uint8_t instance_id, bool ackr,
					      struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	return encode_nsm_event(instance_id, NSM_TYPE_DEVICE_CONFIGURATION,
				ackr, NSM_EVENT_VERSION,
				NSM_DEVICE_CONFIGURATION_REQUEST_EVENT_V1,
				NSM_GENERAL_EVENT_CLASS, 0, 0, NULL, msg);
}

int decode_nsm_device_config_request_event_v1(const struct nsm_msg *msg,
					      size_t msg_len,
					      uint8_t *event_class,
					      uint16_t *event_state)
{
	if (msg == NULL || event_state == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (msg->hdr.nvidia_msg_type != NSM_TYPE_DEVICE_CONFIGURATION) {
		return NSM_SW_ERROR_DATA;
	}

	uint8_t data_size = 0;
	int result = decode_nsm_event(
	    msg, msg_len, NSM_DEVICE_CONFIGURATION_REQUEST_EVENT_V1,
	    NSM_GENERAL_EVENT_CLASS, event_state, &data_size);
	if (result != NSM_SW_SUCCESS) {
		return result;
	}
	if (data_size > 0) {
		return NSM_SW_ERROR_DATA;
	}
	if (event_class != NULL) {
		*event_class = NSM_GENERAL_EVENT_CLASS;
	}
	return NSM_SW_SUCCESS;
}

/* MMIO access configuration type over Device Config v2 */

static int mmio_request_valid(uint64_t address, uint16_t length_dwords)
{
	if (address % NSM_MMIO_DWORD_BYTES != 0) {
		return NSM_SW_ERROR_DATA;
	}
	if (length_dwords < NSM_MMIO_ACCESS_MIN_LENGTH_DWORDS ||
	    length_dwords > NSM_MMIO_ACCESS_MAX_LENGTH_DWORDS) {
		return NSM_SW_ERROR_DATA;
	}
	return NSM_SW_SUCCESS;
}

int encode_get_device_config_mmio_req(uint8_t instance_id,
				      uint32_t device_config_type,
				      uint64_t address, uint16_t length_dwords,
				      struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	int rc = mmio_request_valid(address, length_dwords);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	struct nsm_mmio_access_query query;
	query.address = htole64(address);
	query.length_dwords = htole16(length_dwords);
	query.reserved = 0;
	return encode_get_device_config_v2_req(instance_id, device_config_type,
					       (const uint8_t *)&query,
					       (uint16_t)sizeof(query), msg);
}

int decode_get_device_config_mmio_resp(const struct nsm_msg *msg,
				       size_t msg_len, uint16_t length_dwords,
				       uint8_t *cc, uint16_t *reason_code,
				       uint8_t *data)
{
	if (msg == NULL || cc == NULL || reason_code == NULL || data == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (length_dwords < NSM_MMIO_ACCESS_MIN_LENGTH_DWORDS ||
	    length_dwords > NSM_MMIO_ACCESS_MAX_LENGTH_DWORDS) {
		return NSM_SW_ERROR_DATA;
	}
	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}
	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		offsetof(struct nsm_get_device_config_v2_resp, config_data)) {
		return NSM_SW_ERROR_LENGTH;
	}
	const struct nsm_get_device_config_v2_resp *resp =
	    (const struct nsm_get_device_config_v2_resp *)msg->payload;
	const uint16_t expected =
	    (uint16_t)(NSM_MMIO_DWORD_BYTES * length_dwords);
	if (le16toh(resp->current_config_length) != expected ||
	    le16toh(resp->pending_config_length) != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (le16toh(resp->hdr.data_size) !=
	    (uint16_t)(sizeof(resp->current_config_length) +
		       sizeof(resp->pending_config_length) + expected)) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (msg_len <
	    sizeof(struct nsm_msg_hdr) +
		offsetof(struct nsm_get_device_config_v2_resp, config_data) +
		expected) {
		return NSM_SW_ERROR_LENGTH;
	}
	memcpy(data, resp->config_data, expected);
	return NSM_SW_SUCCESS;
}

int encode_set_device_config_mmio_req(uint8_t instance_id,
				      uint32_t device_config_type,
				      uint64_t address, uint16_t length_dwords,
				      const uint8_t *data, struct nsm_msg *msg)
{
	if (msg == NULL || data == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	int rc = mmio_request_valid(address, length_dwords);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	uint8_t body[sizeof(struct nsm_mmio_access_query) +
		     NSM_MMIO_DWORD_BYTES * NSM_MMIO_ACCESS_MAX_LENGTH_DWORDS];
	struct nsm_mmio_access_query query;
	query.address = htole64(address);
	query.length_dwords = htole16(length_dwords);
	query.reserved = 0;
	const size_t data_bytes = NSM_MMIO_DWORD_BYTES * length_dwords;
	memcpy(body, &query, sizeof(query));
	memcpy(body + sizeof(query), data, data_bytes);
	return encode_set_device_config_v2_req(
	    instance_id, device_config_type, body,
	    (uint16_t)(sizeof(query) + data_bytes), msg);
}

/* Get Supported Device Configs (Type 5, command 0x12) */

int encode_get_supported_device_configs_req(uint8_t instance_id,
					    uint32_t handle,
					    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_REQUEST;
	header.instance_id = instance_id & INSTANCEID_MASK;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;
	uint8_t rc = pack_nsm_header_v2(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	struct nsm_get_supported_device_configs_req *request =
	    (struct nsm_get_supported_device_configs_req *)msg->payload;
	request->hdr.command = NSM_GET_SUPPORTED_DEVICE_CONFIGS;
	request->hdr.reserved1 = 0;
	request->hdr.data_size = htole16(sizeof(request->handle));
	request->hdr.reserved2 = 0;
	request->handle = htole32(handle);
	return NSM_SW_SUCCESS;
}

int decode_get_supported_device_configs_req(const struct nsm_msg *msg,
					    size_t msg_len, uint32_t *handle)
{
	if (msg == NULL || handle == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (msg_len < sizeof(struct nsm_msg_hdr) +
			  sizeof(struct nsm_get_supported_device_configs_req)) {
		return NSM_SW_ERROR_LENGTH;
	}
	const struct nsm_get_supported_device_configs_req *request =
	    (const struct nsm_get_supported_device_configs_req *)msg->payload;
	if (request->hdr.command != NSM_GET_SUPPORTED_DEVICE_CONFIGS) {
		return NSM_SW_ERROR_DATA;
	}
	if (le16toh(request->hdr.data_size) != sizeof(request->handle)) {
		return NSM_SW_ERROR_LENGTH;
	}
	*handle = le32toh(request->handle);
	return NSM_SW_SUCCESS;
}

int encode_get_supported_device_configs_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code, uint32_t next_handle,
    uint32_t total_count, const uint32_t *config_types, uint16_t count,
    struct nsm_msg *msg)
{
	if (msg == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	struct nsm_header_info header = {0};
	header.nsm_msg_type = NSM_RESPONSE;
	header.instance_id = instance_id & INSTANCEID_MASK;
	header.nvidia_msg_type = NSM_TYPE_DEVICE_CONFIGURATION;
	uint8_t rc = pack_nsm_header(&header, &msg->hdr);
	if (rc != NSM_SW_SUCCESS) {
		return rc;
	}
	if (cc != NSM_SUCCESS) {
		return encode_reason_code(
		    cc, reason_code, NSM_GET_SUPPORTED_DEVICE_CONFIGS, msg);
	}
	if (count > 0 && config_types == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	if (count > total_count) {
		return NSM_SW_ERROR_DATA;
	}
	const size_t data_size =
	    2 * sizeof(uint32_t) + sizeof(uint32_t) * count;
	if (data_size > UINT16_MAX) {
		return NSM_SW_ERROR_LENGTH;
	}
	struct nsm_get_supported_device_configs_resp *resp =
	    (struct nsm_get_supported_device_configs_resp *)msg->payload;
	resp->hdr.command = NSM_GET_SUPPORTED_DEVICE_CONFIGS;
	resp->hdr.completion_code = cc;
	resp->hdr.reserved = 0;
	resp->hdr.data_size = htole16((uint16_t)data_size);
	resp->next_handle = htole32(next_handle);
	resp->total_count = htole32(total_count);
	for (uint16_t i = 0; i < count; i++) {
		resp->config_types[i] = htole32(config_types[i]);
	}
	return NSM_SW_SUCCESS;
}

int decode_get_supported_device_configs_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint32_t *next_handle, uint32_t *total_count,
    uint32_t *config_types, uint16_t capacity, uint16_t *count)
{
	if (msg == NULL || cc == NULL || reason_code == NULL ||
	    next_handle == NULL || total_count == NULL || count == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	*count = 0;
	int rc = decode_reason_code_and_cc(msg, msg_len, cc, reason_code);
	if (rc != NSM_SW_SUCCESS || *cc != NSM_SUCCESS) {
		return rc;
	}
	const size_t fixed =
	    sizeof(struct nsm_msg_hdr) +
	    offsetof(struct nsm_get_supported_device_configs_resp,
		     config_types);
	if (msg_len < fixed) {
		return NSM_SW_ERROR_LENGTH;
	}
	const struct nsm_get_supported_device_configs_resp *resp =
	    (const struct nsm_get_supported_device_configs_resp *)msg->payload;
	const uint16_t data_size = le16toh(resp->hdr.data_size);
	if (data_size < 2 * sizeof(uint32_t) ||
	    (data_size - 2 * sizeof(uint32_t)) % sizeof(uint32_t) != 0) {
		return NSM_SW_ERROR_LENGTH;
	}
	const uint16_t n =
	    (uint16_t)((data_size - 2 * sizeof(uint32_t)) / sizeof(uint32_t));
	if (msg_len < fixed + sizeof(uint32_t) * n) {
		return NSM_SW_ERROR_LENGTH;
	}
	*next_handle = le32toh(resp->next_handle);
	*total_count = le32toh(resp->total_count);
	*count = n;
	if (n > *total_count) {
		return NSM_SW_ERROR_DATA;
	}
	if (n > capacity) {
		return NSM_SW_ERROR_LENGTH;
	}
	if (n > 0 && config_types == NULL) {
		return NSM_SW_ERROR_NULL;
	}
	for (uint16_t i = 0; i < n; i++) {
		config_types[i] = le32toh(resp->config_types[i]);
	}
	return NSM_SW_SUCCESS;
}
