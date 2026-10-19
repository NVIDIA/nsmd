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

#ifndef NETWORK_PORT_H
#define NETWORK_PORT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "base.h"

// Min size is when no counter is sent in response
#define PORT_COUNTER_TELEMETRY_MIN_DATA_SIZE 4
// Max size is when all 27 counters are supported
#define PORT_COUNTER_TELEMETRY_MAX_DATA_SIZE 260
#define FABRIC_MANAGER_STATE_DATA_SIZE 18
#define PORT_MASK_DATA_SIZE 32
// defined in MBps
#define MAXLINKBANDWIDTH 50000
#define ETH_PORT_TELEMETRY_COUNTER_ENABLED_COUNT 21
// defined MAC address length
#define MAC_ADDRESS_LENGTH 8
#define RAW_ERRORS_PER_LANE_COUNT 4
#define NSM_LLDP_PACKET_MAX_DATA_SIZE 1024U

/** @brief NSM Type1 network port telemetry commands
 */
enum nsm_network_port_commands {
	NSM_GET_PORT_TELEMETRY_COUNTER = 0x01,
	NSM_GET_PORT_HEALTH_THRESHOLDS = 0x02,
#ifdef ENABLE_SYSTEM_GUID
	NSM_SET_SYSTEM_GUID = 0x03,
	NSM_GET_SYSTEM_GUID = 0x04,
#endif
	NSM_SET_LINK_DISABLE_STICKY = 0x05,
	NSM_GET_LINK_DISABLE_STICKY = 0x06,
	NSM_SET_PORT_HEALTH_THRESHOLDS = 0x07,
	NSM_SET_SWITCH_ISOLATION_MODE = 0x08,
	NSM_GET_SWITCH_ISOLATION_MODE = 0x09,
	NSM_SET_POWER_MODE = 0x0a,
	NSM_GET_POWER_MODE = 0x0b,
	NSM_SET_POWER_PROFILE = 0x0c,
	NSM_GET_POWER_PROFILE = 0x0d,
	NSM_GET_FABRIC_MANAGER_STATE = 0x0e,
	NSM_GET_ETH_PORT_TELEMETRY_COUNTER = 0x0f,
	NSM_GET_PORT_ECC_COUNTERS = 0x10,
	NSM_GET_NETWORK_ADDRESSES = 0x11,
	NSM_QUERY_PORT_CHARACTERISTICS_V2 =
	    0x12, /* Query Port Characteristics v2 (aggregate) */
	NSM_CLEAR_PORT_METRIC_STATE = 0x13, /* Clear Port Metric State */
	NSM_QUERY_PORT_TELEMETRY_COUNTER_V2 =
	    0x14, /* Query Port Telemetry Counter v2 */
	NSM_QUERY_PORT_TELEMETRY_CAPABILITIES =
	    0x15, /* Query Port Telemetry Capabilities */
	NSM_GET_LLDP_PACKET = 0x16,
	NSM_GET_MODULE_INVENTORY_INFORMATION =
	    0x18, /* Get Module Inventory Information (aggregate) */
	NSM_QUERY_PORTS_AVAILABLE = 0x41,
	NSM_QUERY_PORT_CHARACTERISTICS = 0x42,
	NSM_QUERY_PORT_STATUS = 0x43,
	NSM_SET_PORT_DISABLE_FUTURE = 0x44,
	NSM_GET_PORT_DISABLE_FUTURE = 0x45,
	NSM_GET_NVLINK_LED_STATUS = 0x60
};

/** @brief NVLink LED status
 */
enum nsm_nvlink_led_state {
	NSM_NVLINK_LED_OFF = 0x01,
	NSM_NVLINK_LED_GREEN = 0x02,
	NSM_NVLINK_LED_GREEN_BLINK = 0x03,
	NSM_NVLINK_LED_AMBER = 0x04,
	NSM_NVLINK_LED_AMBER_BLINK = 0x05,
	NSM_NVLINK_LED_ERROR = 0x06
};

/** @brief Port state
 */
enum nsm_port_state {
	NSM_PORTSTATE_DOWN = 0x01,
	NSM_PORTSTATE_UP = 0x02,
	NSM_PORTSTATE_RESERVED = 0x03,
	NSM_PORTSTATE_SLEEP = 0x04,
	NSM_PORTSTATE_DOWN_LOCK = 0x05,
	NSM_PORTSTATE_POLLING = 0x06,
	NSM_PORTSTATE_TRAINING = 0x07,
	NSM_PORTSTATE_TRAINING_FAILURE = 0x08,
	NSM_PORTSTATE_TRAINING_FAILURE_LOCKED = 0x09,
	NSM_PORTSTATE_PHYSICAL_UP = 0x0A
};

/** @brief Port status
 */
enum nsm_port_status {
	NSM_PORTSTATUS_DISABLED = 0x01,
	NSM_PORTSTATUS_ENABLED = 0x02
};

/** @brief NSM Type 1 network ports events
 */
enum nsm_network_ports_events {
	NSM_THRESHOLD_EVENT = 0x00,
	NSM_FABRIC_MANAGER_STATE_EVENT = 0x01,
};

/** @brief FM State
 */
enum nsm_fabric_manager_state {
	NSM_FM_STATE_RESERVED = 0x00,
	NSM_FM_STATE_OFFLINE = 0x01,
	NSM_FM_STATE_STANDBY = 0x02,
	NSM_FM_STATE_CONFIGURED = 0x03,
	NSM_FM_STATE_RESERVED_TIMEOUT = 0x04,
	NSM_FM_STATE_ERROR = 0x05
};

/** @brief FM Report Status
 */
enum nsm_fm_report_status {
	NSM_FM_REPORT_STATUS_RESERVED = 0x00,
	NSM_FM_REPORT_STATUS_NOT_RECEIVED = 0x01,
	NSM_FM_REPORT_STATUS_RECEIVED = 0x02,
	NSM_FM_REPORT_STATUS_TIMEOUT = 0x03
};

enum nsm_link_health_state {
	NSM_LINK_HEALTH_NA = 0,
	NSM_LINK_HEALTH_ATTENTION = 1,
	NSM_LINK_HEALTH_HEALTHY = 2
};

/** @brief Metric type that triggered the transition to Attention state
 *
 *  Values match the metric_type encoding of the PDDR register in the GPU PRM,
 *  which is authoritative here. The NSM spec table lists a different order and
 *  is incorrect.
 */
enum nsm_attention_trigger {
	NSM_ATTENTION_TRIGGER_NA = 0,
	NSM_ATTENTION_TRIGGER_PLR_TX_BANDWIDTH_LOSS = 1,
	NSM_ATTENTION_TRIGGER_RECOVERY_BANDWIDTH_LOSS = 2,
	NSM_ATTENTION_TRIGGER_EFFECTIVE_BER = 3,
	NSM_ATTENTION_TRIGGER_SYMBOL_ERROR_COUNT = 4,
	NSM_ATTENTION_TRIGGER_RAW_BER = 5,
	NSM_ATTENTION_TRIGGER_PLR_RX_BANDWIDTH_LOSS = 6,
	NSM_ATTENTION_TRIGGER_PORT_TOTAL_BANDWIDTH_LOSS = 7,
	NSM_ATTENTION_TRIGGER_LINK_DOWN_COUNT = 8,
	NSM_ATTENTION_TRIGGER_SYMBOL_BER = 9
};

/** @brief Aggregate record tags of Query Port Characteristics v2 (0x12)
 *
 *  Tags 0x00-0x03 carry the same u32 encodings as the corresponding fields
 *  of the Query Port Characteristics (0x42) response. Tag 0x04 is the Link
 *  Health record (struct nsm_link_health_record). 0x05-0xFE are reserved and
 *  skipped by their Length; 0xFF is the aggregate timestamp.
 */
enum nsm_port_characteristics_v2_tag {
	NSM_PORT_CHARACTERISTICS_V2_TAG_PORT_STATUS = 0x00,
	NSM_PORT_CHARACTERISTICS_V2_TAG_LINE_RATE = 0x01,
	NSM_PORT_CHARACTERISTICS_V2_TAG_DATA_RATE = 0x02,
	NSM_PORT_CHARACTERISTICS_V2_TAG_LANE_INFO = 0x03,
	NSM_PORT_CHARACTERISTICS_V2_TAG_LINK_HEALTH = 0x04,
	NSM_PORT_CHARACTERISTICS_V2_TAG_TIMESTAMP = 0xFF
};

/** @brief link_health_config_changed field of the Link Health record
 *
 *  Whether a link health metric parameter was modified after the current
 *  Attention state latched. 3 is reserved.
 */
enum nsm_link_health_config_changed {
	NSM_LINK_HEALTH_CONFIG_NA = 0,
	NSM_LINK_HEALTH_CONFIG_CURRENT = 1,
	NSM_LINK_HEALTH_CONFIG_PREVIOUS = 2
};

/* attention_trigger_metric: 0 none, 1..15 Health Agent metric slot index,
 * 16..127 reserved. */
#define NSM_LINK_HEALTH_METRIC_SLOT_MAX 15

enum port_down_reason_code {
	NSM_PORT_DOWN_REASON_CODE_NO_LINK_DOWN = 0x00,
	NSM_PORT_DOWN_REASON_CODE_UNKNOWN = 0x01,
	NSM_PORT_DOWN_REASON_CODE_HI_SER_BER = 0x02,
	NSM_PORT_DOWN_REASON_CODE_BLOCK_LOCK_LOSS = 0x03,
	NSM_PORT_DOWN_REASON_CODE_ALIGNMENT_LOSS = 0x04,
	NSM_PORT_DOWN_REASON_CODE_FEC_SYNC_LOSS = 0x05,
	NSM_PORT_DOWN_REASON_CODE_PLL_LOCK_LOSS = 0x06,
	NSM_PORT_DOWN_REASON_CODE_FIFO_OVERFLOW = 0x07,
	NSM_PORT_DOWN_REASON_CODE_FALSE_SKIP_CONDITION = 0x08,
	NSM_PORT_DOWN_REASON_CODE_MINOR_ERR_THRESHOLD = 0x09,
	NSM_PORT_DOWN_REASON_CODE_PHY_LAYER_RETRANSMIT_TIMEOUT = 0x0A,
	NSM_PORT_DOWN_REASON_CODE_HEARTBEAT_ERRORS = 0x0B,
	NSM_PORT_DOWN_REASON_CODE_LINK_LAYER_CREDIT_MON_WD = 0x0C,
	NSM_PORT_DOWN_REASON_CODE_LINK_LAYER_INTEGRITY_THRESHOLD = 0x0D,
	NSM_PORT_DOWN_REASON_CODE_LINK_LAYER_BUFFER_OVERRUN = 0x0E,
	NSM_PORT_DOWN_REASON_CODE_OOB_CMD_LINK_HEALTHY = 0x0F,
	NSM_PORT_DOWN_REASON_CODE_OOB_CMD_LINK_HI_BER = 0x10,
	NSM_PORT_DOWN_REASON_CODE_INBAND_CMD_LINK_HEALTHY = 0x11,
	NSM_PORT_DOWN_REASON_CODE_INBAND_CMD_LINK_HI_BER = 0x12,
	NSM_PORT_DOWN_REASON_CODE_DOWN_BY_VERIFICATION_GW = 0x13,
	NSM_PORT_DOWN_REASON_CODE_RECEIVED_REMOTE_FAULT = 0x14,
	NSM_PORT_DOWN_REASON_CODE_RECEIEVED_TS1 = 0x15,
	NSM_PORT_DOWN_REASON_CODE_DOWN_BY_MGMT_CMD = 0x16,
	NSM_PORT_DOWN_REASON_CODE_CABLE_UNPLUGGED = 0x17,
	NSM_PORT_DOWN_REASON_CODE_CABLE_ACCESS_ISSUES = 0x18,
	NSM_PORT_DOWN_REASON_CODE_THERMAL_SHUTDOWN = 0x19,
	NSM_PORT_DOWN_REASON_CODE_CURRENT_ISSUE = 0x1A,
	NSM_PORT_DOWN_REASON_CODE_POWER_BUDGET = 0x1B,
	NSM_PORT_DOWN_REASON_CODE_FAST_RECOVERY_RAW_BER = 0x1C,
	NSM_PORT_DOWN_REASON_CODE_FAST_RECOVERY_EFFECTIVE_BER = 0x1D,
	NSM_PORT_DOWN_REASON_CODE_FAST_RECOVERY_SYMBOL_BER = 0x1E,
	NSM_PORT_DOWN_REASON_CODE_FAST_RECOVERY_CREDIT_WATCHDOG = 0x1F,
	NSM_PORT_DOWN_REASON_CODE_PEER_SLEEP = 0x20,
	NSM_PORT_DOWN_REASON_CODE_PEER_DISABLE = 0x21,
	NSM_PORT_DOWN_REASON_CODE_PEER_DISABLE_LOCK = 0x22,
	NSM_PORT_DOWN_REASON_CODE_PEER_THERMAL_EVENT = 0x23,
	NSM_PORT_DOWN_REASON_CODE_PEER_FORCE_EVENT = 0x24,
	NSM_PORT_DOWN_REASON_CODE_PEER_RESET_EVENT = 0x25
};

enum nsm_network_address_property_tag {
	NSM_TAG_LINK_TYPE = 0,
	NSM_TAG_MAC_ADDRESS = 1,
	NSM_TAG_PERMANENT_MAC_ADDRESS = 2,
	NSM_TAG_NODE_GUID = 3,
	NSM_TAG_PORT_GUID = 4
};

enum nsm_network_address_link_type {
	NSM_PORT_PROTOCOL_UNKNOWN = -1,
	NSM_PORT_PROTOCOL_ETHERNET = 0,
	NSM_PORT_PROTOCOL_INFINIBAND = 1
};

enum nsm_ecc_counters_tag {
	NSM_TAG_ECC_RX_SYMBOL_ERRORS_BYTES = 0,
	NSM_TAG_ECC_CORRECTED_BITS = 1,
	NSM_TAG_ECC_RAW_ERRORS_LANE_0 = 2,
	NSM_TAG_ECC_RAW_ERRORS_LANE_1 = 3,
	NSM_TAG_ECC_RAW_ERRORS_LANE_2 = 4,
	NSM_TAG_ECC_RAW_ERRORS_LANE_3 = 5
};

/** @brief Direction byte values for NSM_GET_LLDP_PACKET request (cmd 0x16).
 */
enum nsm_lldp_direction {
	NSM_LLDP_DIRECTION_TX = 0,
	NSM_LLDP_DIRECTION_RX = 1,
};

/** @struct nsm_get_lldp_packet_req
 *
 *  Request payload for NSM Type 1 Command 0x16 Get LLDP Packet.
 */
struct nsm_get_lldp_packet_req {
	struct nsm_common_req hdr;
	uint16_t port_number;
	uint16_t reserved;
	uint8_t direction;
	uint8_t reserved2;
	uint16_t reserved3;
} __attribute__((packed));

/** @struct nsm_get_lldp_packet_resp
 *
 *  Response payload for NSM Type 1 Command 0x16 Get LLDP Packet. The
 *  trailing data[] is variable-length: 0..NSM_LLDP_PACKET_MAX_DATA_SIZE
 *  bytes carrying the raw LLDP frame.
 */
struct nsm_get_lldp_packet_resp {
	struct nsm_common_resp hdr;
	uint8_t data[1];
} __attribute__((packed));

struct nsm_supported_port_counter {
	uint8_t port_rcv_pkts : 1;
	uint8_t port_rcv_data : 1;
	uint8_t port_multicast_rcv_pkts : 1;
	uint8_t port_unicast_rcv_pkts : 1;
	uint8_t port_malformed_pkts : 1;
	uint8_t vl15_dropped : 1;
	uint8_t port_rcv_errors : 1;
	uint8_t port_xmit_pkts : 1;

	uint8_t port_xmit_pkts_vl15 : 1;
	uint8_t port_xmit_data : 1;
	uint8_t port_xmit_data_vl15 : 1;
	uint8_t port_unicast_xmit_pkts : 1;
	uint8_t port_multicast_xmit_pkts : 1;
	uint8_t port_bcast_xmit_pkts : 1;
	uint8_t port_xmit_discard : 1;
	uint8_t port_neighbor_mtu_discards : 1;

	uint8_t port_rcv_ibg2_pkts : 1;
	uint8_t port_xmit_ibg2_pkts : 1;
	uint8_t symbol_ber : 1;
	uint8_t link_error_recovery_counter : 1;
	uint8_t link_downed_counter : 1;
	uint8_t port_rcv_remote_physical_errors : 1;
	uint8_t port_rcv_switch_relay_errors : 1;
	uint8_t QP1_dropped : 1;

	uint8_t xmit_wait : 1;
	uint8_t effective_ber : 1;
	uint8_t total_raw_error : 1;
	uint8_t effective_error : 1;
	uint8_t symbol_error : 1;
	uint8_t total_raw_ber : 1;
	uint8_t unintentional_link_down_count : 1;
	uint8_t intentional_link_down_count : 1;
} __attribute__((packed));

struct nsm_port_counter_data {
	struct nsm_supported_port_counter supported_counter;
	uint64_t port_rcv_pkts;
	uint64_t port_rcv_data;
	uint64_t port_multicast_rcv_pkts;
	uint64_t port_unicast_rcv_pkts;
	uint64_t port_malformed_pkts;
	uint64_t vl15_dropped;
	uint64_t port_rcv_errors;
	uint64_t port_xmit_pkts;
	uint64_t port_xmit_pkts_vl15;
	uint64_t port_xmit_data;
	uint64_t port_xmit_data_vl15;
	uint64_t port_unicast_xmit_pkts;
	uint64_t port_multicast_xmit_pkts;
	uint64_t port_bcast_xmit_pkts;
	uint64_t port_xmit_discard;
	uint64_t port_neighbor_mtu_discards;
	uint64_t port_rcv_ibg2_pkts;
	uint64_t port_xmit_ibg2_pkts;
	uint64_t symbol_ber;
	uint64_t link_error_recovery_counter;
	uint64_t link_downed_counter;
	uint64_t port_rcv_remote_physical_errors;
	uint64_t port_rcv_switch_relay_errors;
	uint64_t QP1_dropped;
	uint64_t xmit_wait;
	uint64_t effective_ber;
	uint64_t total_raw_error;
	uint64_t effective_error;
	uint64_t symbol_error;
	uint64_t total_raw_ber;
	uint64_t unintentional_link_down_count;
	uint64_t intentional_link_down_count;
} __attribute__((packed));

enum ethernet_port_counter_data_tag {
	ETHERNET_PORT_COUNTER_TAG_RX_BYTES = 0,
	ETHERNET_PORT_COUNTER_TAG_TX_BYTES = 1,
	ETHERNET_PORT_COUNTER_TAG_RX_UNICAST_BYTES = 2,
	ETHERNET_PORT_COUNTER_TAG_RX_MULTICAST_BYTES = 3,
	ETHERNET_PORT_COUNTER_TAG_RX_BROADCAST_BYTES = 4,
	ETHERNET_PORT_COUNTER_TAG_TX_UNICAST_BYTES = 5,
	ETHERNET_PORT_COUNTER_TAG_TX_MULTICAST_BYTES = 6,
	ETHERNET_PORT_COUNTER_TAG_TX_BROADCAST_BYTES = 7,
	ETHERNET_PORT_COUNTER_TAG_RX_FCS_ERRORS = 8,
	ETHERNET_PORT_COUNTER_TAG_RX_ALIGNMENT_ERRORS = 9,
	ETHERNET_PORT_COUNTER_TAG_RX_FALSE_CARRIER_DETECTIONS = 10,
	ETHERNET_PORT_COUNTER_TAG_RX_RUNT_BYTES = 11,
	ETHERNET_PORT_COUNTER_TAG_RX_JABBER_BYTES = 12,
	ETHERNET_PORT_COUNTER_TAG_RX_XON_FRAMES = 13,
	ETHERNET_PORT_COUNTER_TAG_RX_XOFF_FRAMES = 14,
	ETHERNET_PORT_COUNTER_TAG_TX_XON_FRAMES = 15,
	ETHERNET_PORT_COUNTER_TAG_TX_XOFF_FRAMES = 16,
	ETHERNET_PORT_COUNTER_TAG_RX_SINGLE_COLLISION_FRAMES = 17,
	ETHERNET_PORT_COUNTER_TAG_RX_MULTIPLE_COLLISION_FRAMES = 18,
	ETHERNET_PORT_COUNTER_TAG_RX_LATE_COLLISION_FRAMES = 19,
	ETHERNET_PORT_COUNTER_TAG_RX_EXCESSIVE_COLLISION_FRAMES = 20,
};

typedef union {
	uint64_t ethernet_port_counter_data_64bit;
	uint32_t ethernet_port_counter_data_32bit;
} nsm_ethernet_port_counter_data;

/** @struct nsm_get_port_telemetry_counter_req
 *
 *  Structure representing NSM get port telemetry counter request.
 */
struct nsm_get_ethernet_port_telemetry_counter_req {
	struct nsm_common_req hdr;
	uint16_t port_number;
} __attribute__((packed));

struct status {
	uint32_t link_state : 3;
	uint32_t sub_link_state : 5;
	uint32_t rx_detect_state : 2;
	uint32_t port_down_reason_code : 6;
	uint32_t link_health : 2;
	uint32_t attention_trigger : 8;
	uint32_t unused : 6;
} __attribute__((packed));

struct nsm_port_characteristics_data {
	struct status port_status;
	uint32_t nv_port_line_rate_mbps;
	uint32_t nv_port_data_rate_kbps;
	uint32_t status_lane_info;
} __attribute__((packed));

struct nsm_power_mode_data {
	uint8_t l1_hw_mode_control;
	uint32_t l1_hw_mode_threshold;
	uint8_t l1_fw_throttling_mode;
	uint8_t l1_prediction_mode;
	uint16_t l1_hw_active_time;
	uint16_t l1_hw_inactive_time;
	uint16_t l1_prediction_inactive_time;
} __attribute__((packed));

struct nsm_fabric_manager_state_data {
	uint8_t fm_state;
	uint8_t report_status;
	uint64_t last_restart_timestamp;
	uint64_t duration_since_last_restart_sec;
} __attribute__((packed));

#ifdef ENABLE_SYSTEM_GUID
/** @struct nsm_set_system_guid_req
 *
 *  Structure representing NSM set system guid request.
 */
struct nsm_set_system_guid_req {
	struct nsm_common_req hdr;
	uint8_t SysGUID_0;
	uint8_t SysGUID_1;
	uint8_t SysGUID_2;
	uint8_t SysGUID_3;
	uint8_t SysGUID_4;
	uint8_t SysGUID_5;
	uint8_t SysGUID_6;
	uint8_t SysGUID_7;
} __attribute__((packed));

/** @struct nsm_set_system_guid_resp
 *
 *  Structure representing NSM set system guid response.
 */
struct nsm_set_system_guid_resp {
	struct nsm_common_resp hdr;
} __attribute__((packed));

/** @struct nsm_get_system_guid_req
 *
 *  Structure representing NSM get system guid request.
 */
struct nsm_get_system_guid_req {
	struct nsm_common_req hdr;
} __attribute__((packed));

/** @struct nsm_get_system_guid_resp
 *
 *  Structure representing NSM get system guid response.
 */
struct nsm_get_system_guid_resp {
	struct nsm_common_resp hdr;
	uint8_t SysGUID_0;
	uint8_t SysGUID_1;
	uint8_t SysGUID_2;
	uint8_t SysGUID_3;
	uint8_t SysGUID_4;
	uint8_t SysGUID_5;
	uint8_t SysGUID_6;
	uint8_t SysGUID_7;
} __attribute__((packed));
#endif

/** @struct nsm_get_nvlink_agg_led_status_req
 *
 *  Structure representing NSM get system guid request.
 */
struct nsm_get_nvlink_agg_led_status_req {
	struct nsm_common_req hdr;
} __attribute__((packed));

/** @struct nsm_get_nvlink_agg_led_status_resp
 *
 *  Structure representing NSM get system guid response.
 */
struct nsm_get_nvlink_agg_led_status_resp {
	struct nsm_common_resp hdr;
	uint8_t LED_State_Aggregate;
	uint8_t LED_State_GPU_0;
	uint8_t LED_State_GPU_1;
	uint8_t LED_State_GPU_2;
	uint8_t LED_State_GPU_3;
	uint8_t LED_State_GPU_4;
	uint8_t LED_State_GPU_5;
	uint8_t LED_State_GPU_6;
	uint8_t LED_State_GPU_7;
} __attribute__((packed));

/** @struct nsm_common_port_req
 *
 *  Structure representing NSM common port request.
 */
struct nsm_common_port_req {
	struct nsm_common_req hdr;
	uint8_t port_number;
} __attribute__((packed));

/** @struct nsm_get_port_telemetry_counter_req
 *
 *  Structure representing NSM get port telemetry counter request.
 */
typedef struct nsm_common_port_req nsm_get_port_telemetry_counter_req;

/** @struct nsm_get_port_telemetry_counter_resp
 *
 *  Structure representing NSM get port telemetry counter response.
 */
struct nsm_get_port_telemetry_counter_resp {
	struct nsm_common_resp hdr;
	uint8_t data[1];
} __attribute__((packed));

/** @struct nsm_query_port_status_req
 *
 *  Structure representing NSM query port status request.
 */
typedef struct nsm_common_port_req nsm_query_port_status_req;

/** @struct nsm_query_port_status_resp
 *
 *  Structure representing NSM query port status response.
 */
struct nsm_query_port_status_resp {
	struct nsm_common_resp hdr;
	uint8_t port_state;
	uint8_t port_status;
} __attribute__((packed));

/** @struct nsm_query_port_characteristics_req
 *
 *  Structure representing NSM query port characteristics request.
 */
typedef struct nsm_common_port_req nsm_query_port_characteristics_req;

/** @struct nsm_query_port_characteristics_resp
 *
 *  Structure representing NSM query port characteristics response.
 */
struct nsm_query_port_characteristics_resp {
	struct nsm_common_resp hdr;
	struct nsm_port_characteristics_data data;
} __attribute__((packed));

/** @struct nsm_query_port_characteristics_v2_req
 *
 *  Structure representing NSM Query Port Characteristics v2 (0x12) request.
 *  The response is an aggregate (struct nsm_aggregate_resp followed by
 *  records, see enum nsm_port_characteristics_v2_tag).
 */
struct nsm_query_port_characteristics_v2_req {
	struct nsm_common_req hdr;
	uint16_t port_number; /* one-based logical port, as for 0x42 */
	uint16_t reserved;
} __attribute__((packed));

/** @struct nsm_link_health_record
 *
 *  Decoded Link Health record (Tag 0x04 of Query Port Characteristics v2).
 *  Wire layout of the u32: [3:0] link_health, [4] reserved,
 *  [12:5] attention_trigger, [19:13] attention_trigger_metric,
 *  [21:20] link_health_config_changed, [31:22] reserved.
 */
struct nsm_link_health_record {
	uint8_t link_health;		    /* enum nsm_link_health_state */
	uint8_t attention_trigger;	    /* enum nsm_attention_trigger */
	uint8_t attention_trigger_metric;   /* 0 none, 1..15 slot index */
	uint8_t link_health_config_changed; /* enum
					       nsm_link_health_config_changed */
};

/** @struct nsm_clear_port_metric_state_req
 *
 *  Fixed part of the NSM Clear Port Metric State (0x13) request. The
 *  tag_count TagID bytes follow this structure in the payload.
 */
struct nsm_clear_port_metric_state_req {
	struct nsm_common_req hdr;
	uint16_t port_number; /* one-based, same numbering as 0x12 / 0x42 */
	uint16_t reserved;
	uint16_t tag_count;
} __attribute__((packed));

/* Request data bytes preceding the TagID list: port_number + reserved +
 * tag_count. */
#define NSM_CLEAR_PORT_METRIC_STATE_REQ_FIXED_DATA_SIZE 6

/** @struct nsm_clear_port_metric_state_resp
 *
 *  Structure representing NSM Clear Port Metric State response (no data).
 */
typedef struct nsm_common_resp nsm_clear_port_metric_state_resp;

/** @struct nsm_query_ports_available_req
 *
 *  Structure representing NSM query ports available request.
 */
typedef struct nsm_common_req nsm_query_ports_available_req;

/** @struct nsm_query_ports_available_resp
 *
 *  Structure representing NSM query ports available response.
 */
struct nsm_query_ports_available_resp {
	struct nsm_common_resp hdr;
	uint8_t number_of_ports;
} __attribute__((packed));

/** @struct nsm_set_port_disable_future_req
 *
 *  Structure representing NSM set port disable future request.
 */
struct nsm_set_port_disable_future_req {
	struct nsm_common_req hdr;
	bitfield8_t port_mask[PORT_MASK_DATA_SIZE];
} __attribute__((packed));

/** @struct nsm_set_port_disable_future_resp
 *
 *  Structure representing NSM set port disable future response.
 */
typedef struct nsm_common_resp nsm_set_port_disable_future_resp;

/** @struct nsm_get_port_disable_future_req
 *
 *  Structure representing NSM get port disable future request.
 */
typedef struct nsm_common_req nsm_get_port_disable_future_req;

/** @struct nsm_get_port_disable_future_resp
 *
 *  Structure representing NSM get port disable future response.
 */
struct nsm_get_port_disable_future_resp {
	struct nsm_common_resp hdr;
	bitfield8_t port_mask[PORT_MASK_DATA_SIZE];
} __attribute__((packed));

/** @struct nsm_get_power_mode_req
 *
 *  Structure representing NSM get power mode request.
 */
typedef struct nsm_common_req nsm_get_power_mode_req;

/** @struct nsm_get_power_mode_resp
 *
 *  Structure representing NSM get power mode response.
 */
struct nsm_get_power_mode_resp {
	struct nsm_common_resp hdr;
	struct nsm_power_mode_data data;
} __attribute__((packed));

/** @struct nsm_get_switch_isolation_mode_resp
 *
 *  Structure representing NSM Get Switch Isolation Mode response.
 */
struct nsm_get_switch_isolation_mode_resp {
	struct nsm_common_resp hdr;
	uint8_t isolation_mode;
} __attribute__((packed));

enum nsm_switch_isolation_mode {
	SWITCH_COMMUNICATION_MODE_ENABLED = 0,
	SWITCH_COMMUNICATION_MODE_DISABLED = 1
};
/** @struct nsm_set_switch_isolation_mode_req
 *
 *  Structure representing NSM Set Switch Isolation Mode response.
 */
struct nsm_set_switch_isolation_mode_req {
	struct nsm_common_req hdr;
	uint8_t isolation_mode;
} __attribute__((packed));

#define NSM_POWER_PROFILE_NAME_LEN 20
#define NSM_POWER_PROFILE_MAX_COUNT 16
/** Profile ID that applies the hardware (INI) default settings. */
#define NSM_POWER_PROFILE_ID_HW_DEFAULT 0

/** @struct nsm_set_power_profile_req
 *
 *  Structure representing NSM Set Power Profile request (Type 1, 0x0C).
 */
struct nsm_set_power_profile_req {
	struct nsm_common_req hdr;
	uint8_t profile_id;
} __attribute__((packed));

/** @struct nsm_power_profile_entry
 *
 *  One entry of the Get Power Profile response: profile ID followed by a
 *  null-terminated ASCII name.
 */
struct nsm_power_profile_entry {
	uint8_t profile_id;
	char profile_name[NSM_POWER_PROFILE_NAME_LEN];
} __attribute__((packed));

/** @struct nsm_get_power_profile_resp
 *
 *  Structure representing NSM Get Power Profile response (Type 1, 0x0D).
 *  data_size is 2 + sizeof(struct nsm_power_profile_entry) * profile_count.
 */
struct nsm_get_power_profile_resp {
	struct nsm_common_resp hdr;
	uint8_t active_profile_id;
	uint8_t profile_count;
	struct nsm_power_profile_entry entries[1];
} __attribute__((packed));

/** @struct nsm_set_power_mode_req
 *
 *  Structure representing NSM set power mode request.
 */
struct nsm_set_power_mode_req {
	struct nsm_common_req hdr;
	uint8_t l1_hw_mode_control;
	uint8_t reserved;
	uint32_t l1_hw_mode_threshold;
	uint8_t l1_fw_throttling_mode;
	uint8_t l1_prediction_mode;
	uint16_t l1_hw_active_time;
	uint16_t l1_hw_inactive_time;
	uint16_t l1_prediction_inactive_time;
} __attribute__((packed));

/** @struct nsm_set_power_mode_resp
 *
 *  Structure representing NSM set power mode response.
 */
typedef struct nsm_common_resp nsm_set_power_mode_resp;

/** @struct nsm_health_event_payload
 *
 *  Structure representing NSM Ports health event payload.
 */
struct nsm_health_event_payload {
	uint8_t portNumber;
	uint32_t reserved1 : 24;
	uint8_t port_rcv_errors_threshold : 1;
	uint8_t port_xmit_discard_threshold : 1;
	uint8_t symbol_ber_threshold : 1;
	uint8_t port_rcv_remote_physical_errors_threshold : 1;
	uint8_t port_rcv_switch_relay_errors_threshold : 1;
	uint8_t effective_ber_threshold : 1;
	uint8_t estimated_effective_ber_threshold : 1;
	uint32_t reserved2 : 25;
} __attribute__((packed));

/** @struct nsm_get_fabric_manager_state_req
 *
 *  Structure representing NSM get fabric manager state request.
 */
typedef struct nsm_common_req nsm_get_fabric_manager_state_req;

/** @struct nsm_get_fabric_manager_state_resp
 *
 *  Structure representing NSM get fabric manager state response.
 */
struct nsm_get_fabric_manager_state_resp {
	struct nsm_common_resp hdr;
	struct nsm_fabric_manager_state_data data;
} __attribute__((packed));

/** @struct nsm_get_fabric_manager_state_event_payload
 *
 *  Structure representing payload of NSM get fabric manager state event
 */
typedef struct nsm_fabric_manager_state_data
    nsm_get_fabric_manager_state_event_payload;

/** @struct nsm_get_network_addresses_req
 *
 *  Structure representing NSM get port network addresses request.
 */
struct nsm_get_network_addresses_req {
	struct nsm_common_req hdr;
	uint16_t port_number;
} __attribute__((packed));

/** @struct network_address_sample_data
 *
 *  Union representing get network addresses response sample data.
 */
typedef union {
	uint8_t mac_address[MAC_ADDRESS_LENGTH];
	uint64_t network_identifier_64bit;
	uint8_t link_type;
} network_address_sample_data;

/** @brief Encode Get Network Addresses request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - Port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_network_addresses_req(uint8_t instance_id, uint16_t port_number,
				     struct nsm_msg *msg);

/** @brief Decode Get Network Addresses request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - port number
 *  @return nsm_completion_codes
 */
int decode_get_network_addresses_req(const struct nsm_msg *msg, size_t msg_len,
				     uint16_t *port_number);

/** @brief Decode a Get Network Addresses request message
 *
 *  @param[out] tag - pointer to telemetry sample tag
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @param[out] address - pointer to network address sample data
 *  @return nsm_completion_codes
 */
int decode_aggregate_network_address_data(uint8_t tag, const uint8_t *data,
					  size_t data_len,
					  network_address_sample_data *address);

/** @brief Encode a Aggregate Network Address Data request message
 *
 *  @param[in] tag - telemetry sample tag
 *  @param[in] address - pointer to network address sample data
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 */
int encode_aggregate_network_address_data(
    uint8_t tag, const network_address_sample_data *address, uint8_t *data,
    size_t *data_len);

/** @struct nsm_get_port_ecc_counters_req
 *
 *  Structure representing NSM get port ecc counters request.
 */
struct nsm_get_port_ecc_counters_req {
	struct nsm_common_req hdr;
	uint16_t port_number;
} __attribute__((packed));

/** @brief NSM Type-1 cmd 0x14/0x15 Telemetry v2 counter group IDs.
 *
 * Groups 0x01-0x08 defined in "Telemetry Counters v2" (NSM Type 1 - Network
 * ports spec, Bracha Hod). Group 0x09 defined in "OOB Optical Modules
 * Telemetry" (DR-08, Bracha Hod), added for CX-8/CX-9 optical module
 * telemetry.
 */
enum nsm_port_telemetry_v2_group_id {
	NSM_PORT_TELEMETRY_GROUP_PHY_ERRORS = 0x01,
	NSM_PORT_TELEMETRY_GROUP_PHY_RECOVERY = 0x02,
	NSM_PORT_TELEMETRY_GROUP_PHY_PLR = 0x03,
	NSM_PORT_TELEMETRY_GROUP_LINK_STATE = 0x04,
	NSM_PORT_TELEMETRY_GROUP_IB_STATISTICS = 0x05,
	NSM_PORT_TELEMETRY_GROUP_IB_HEALTH_AND_ERRORS = 0x06,
	NSM_PORT_TELEMETRY_GROUP_ETH_STATISTICS = 0x07,
	NSM_PORT_TELEMETRY_GROUP_ETH_HEALTH_AND_ERRORS = 0x08,
	NSM_PORT_TELEMETRY_GROUP_OPTICAL_MODULE = 0x09,
};

/** @struct nsm_port_telemetry_v2_plr_counters
 *
 * PLR counter group payload (group_id = NSM_PORT_TELEMETRY_GROUP_PHY_PLR in
 * cmd 0x14).
 * Each counter is delivered as a separate aggregate sample record.
 * Field order matches the DR-02 tag assignment for group 0x03.
 */
struct nsm_port_telemetry_v2_plr_counters {
	uint64_t plr_rcv_codes;		     /* tag 0x00 */
	uint64_t plr_rcv_code_err;	     /* tag 0x01 */
	uint64_t plr_rcv_uncorrectable_code; /* tag 0x02 */
	uint64_t plr_xmit_codes;	     /* tag 0x03 */
	uint64_t plr_xmit_retry_codes;	     /* tag 0x04 */
	uint64_t plr_xmit_retry_events;	     /* tag 0x05 */
} __attribute__((packed));

/** @struct nsm_query_port_telemetry_v2_req
 *
 * NSM Type-1 cmd 0x14 — Query Port Telemetry Counter v2 request.
 * Fixed 12-byte request ("Query Port Telemetry v2", NSM Type 1 - Network
 * ports spec, Bracha Hod): bytes 9-11 are reserved, 0 from the requester
 * and ignored by the responder; any other length is rejected with
 * NSM_ERR_INVALID_DATA_LENGTH (Base Spec 7.3.3).
 */
struct nsm_query_port_telemetry_v2_req {
	struct nsm_common_req hdr;
	uint32_t sequence_token; /* 0 for initial; echoed for continuation */
	uint16_t port_index;	 /* target port, 1-based */
	uint8_t reserved[2];	 /* must be 0 */
	uint8_t group_id;	 /* enum nsm_port_telemetry_v2_group_id value */
	uint8_t reserved2[3];	 /* must be 0 */
} __attribute__((packed));

/** @struct nsm_query_port_telemetry_caps_req
 *
 * NSM Type-1 cmd 0x15 — Query Port Telemetry Capabilities request.
 */
struct nsm_query_port_telemetry_caps_req {
	struct nsm_common_req hdr; /* no request data: data_size == 0 */
} __attribute__((packed));

/** @struct nsm_query_port_telemetry_caps_resp
 *
 * NSM Type-1 cmd 0x15 — Query Port Telemetry Capabilities response.
 */
struct nsm_query_port_telemetry_caps_resp {
	struct nsm_common_resp hdr;
	uint8_t max_supported_group_id; /* highest enum
					 * nsm_port_telemetry_v2_group_id
					 * value supported by the responder */
	uint8_t
	    max_counter_records_per_resp; /* max records per response page */
	/* NvU8[32]; for group N, bit (N % 8) of byte (N / 8) set => group N
	 * supported. E.g. group 1 -> byte 0, bit 1; group 9 (Optical Module)
	 * -> byte 1, bit 1.
	 */
	uint8_t supported_groups_bitmask[32];
	uint8_t reserved[2]; /* 0 from responder, ignored by requester */
} __attribute__((packed));

#ifdef ENABLE_SYSTEM_GUID
/** @brief Encode a Set System GUID request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @param[out] sysGuid - System Guid (8 bytes)
 *  @param[out] sysGuid_len - System Guid buffer length
 *  @return nsm_completion_codes
 */
int encode_set_system_guid_req(uint8_t instance_id, struct nsm_msg *msg,
			       uint8_t *sys_guid, size_t sys_guid_len);

/** @brief Decode a Set System GUID response message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_set_system_guid_resp(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode a Get System GUID request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int encode_get_system_guid_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode a Get System GUID response message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code
 *  @param[out] sysGuid - System Guid will be written to this (8 bytes)
 *  @param[out] sysGuid_len - System Guid buffer length
 *  @return nsm_completion_codes
 */
int decode_get_system_guid_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *reason_code,
				uint8_t *sys_guid, size_t sys_guid_len);

#endif

/** @brief Encode a Get NVLink LED status request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */

int encode_get_nvlink_agg_led_status_req(uint8_t instance_id,
					 struct nsm_msg *msg);

/** @brief Decode a Get NVLink LED status response message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] nvlink_agg_led_status - NVLink LED status byte will be written
 * to this
 *  @return nsm_completion_codes
 */
int decode_get_nvlink_agg_led_status_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, enum nsm_nvlink_led_state *nvlink_agg_led_status);

/** @brief Encode a Get port telemetry counter request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_port_telemetry_counter_req(uint8_t instance_id,
					  uint8_t port_number,
					  struct nsm_msg *msg);

/** @brief Decode a Get port telemetry counter request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - port number
 *  @return nsm_completion_codes
 */
int decode_get_port_telemetry_counter_req(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *port_number);

/** @brief Encode a Get port telemetry counter response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] data - port telemetry counter data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_port_telemetry_counter_resp(uint8_t instance_id, uint8_t cc,
					   uint16_t reason_code,
					   struct nsm_port_counter_data *data,
					   struct nsm_msg *msg);

/** @brief Decode a Get port telemetry counter response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code     - pointer to reason code
 *  @param[out] data_size - data size in bytes
 *  @param[out] data - port telemetry counter data
 *  @return nsm_completion_codes
 */
int decode_get_port_telemetry_counter_resp(const struct nsm_msg *msg,
					   size_t msg_len, uint8_t *cc,
					   uint16_t *reason_code,
					   uint16_t *data_size,
					   struct nsm_port_counter_data *data);

/** @brief Encode a Query port status request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_port_status_req(uint8_t instance_id, uint8_t port_number,
				 struct nsm_msg *msg);

/** @brief Decode a Query port status request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - port number
 *  @return nsm_completion_codes
 */
int decode_query_port_status_req(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *port_number);

/** @brief Encode a Query port status response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] port_state - port state data
 *  @param[in] port_status - port status data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_port_status_resp(uint8_t instance_id, uint8_t cc,
				  uint16_t reason_code, uint8_t port_state,
				  uint8_t port_status, struct nsm_msg *msg);

/** @brief Decode a Query port status response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code     - pointer to reason code
 *  @param[out] data_size - data size in bytes
 *  @param[out] port_state - port state data
 *  @param[out] port_status - port status data
 *  @return nsm_completion_codes
 */
int decode_query_port_status_resp(const struct nsm_msg *msg, size_t msg_len,
				  uint8_t *cc, uint16_t *reason_code,
				  uint16_t *data_size, uint8_t *port_state,
				  uint8_t *port_status);

/** @brief Encode a query port characteristics request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_port_characteristics_req(uint8_t instance_id,
					  uint8_t port_number,
					  struct nsm_msg *msg);

/** @brief Decode a query port characteristics request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - port number
 *  @return nsm_completion_codes
 */
int decode_query_port_characteristics_req(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *port_number);

/** @brief Encode a query port characteristics response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] data - port characteristics data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_port_characteristics_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_port_characteristics_data *data, struct nsm_msg *msg);

/** @brief Decode a query port characteristics response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code     - pointer to reason code
 *  @param[out] data_size - data size in bytes
 *  @param[out] data - port characteristics data
 *  @return nsm_completion_codes
 */
int decode_query_port_characteristics_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *data_size,
    struct nsm_port_characteristics_data *data);

/** @brief Encode a Query Port Characteristics v2 (0x12) request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - one-based logical port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_port_characteristics_v2_req(uint8_t instance_id,
					     uint16_t port_number,
					     struct nsm_msg *msg);

/** @brief Decode a Query Port Characteristics v2 (0x12) request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - one-based logical port number
 *  @return nsm_completion_codes
 */
int decode_query_port_characteristics_v2_req(const struct nsm_msg *msg,
					     size_t msg_len,
					     uint16_t *port_number);

/** @brief Encode the header of a Query Port Characteristics v2 (0x12)
 *         aggregate response message
 *
 *  Like encode_query_port_telemetry_v2_resp() this stamps the NSM header
 *  with NSM_TYPE_NETWORK_PORT; records are appended by the caller with
 *  encode_aggregate_resp_sample(). A non-success cc is encoded as a
 *  reason-code response.
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code (used when cc != NSM_SUCCESS)
 *  @param[in] telemetry_count - number of records that follow
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_port_characteristics_v2_resp(uint8_t instance_id, uint8_t cc,
					      uint16_t reason_code,
					      uint16_t telemetry_count,
					      struct nsm_msg *msg);

/** @brief Encode a u32 record (Tags 0x00-0x03) of a Query Port
 *         Characteristics v2 response
 *
 *  @param[in] value - record value
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_port_characteristics_v2_u32_record(uint32_t value, uint8_t *data,
					      size_t *data_len);

/** @brief Decode a u32 record (Tags 0x00-0x03) of a Query Port
 *         Characteristics v2 response
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data (must be 4)
 *  @param[out] value - decoded value in host byte order
 *  @return nsm_completion_codes; NSM_SW_ERROR_LENGTH if data_len != 4
 */
int decode_port_characteristics_v2_u32_record(const uint8_t *data,
					      size_t data_len, uint32_t *value);

/** @brief Encode a Link Health record (Tag 0x04) of a Query Port
 *         Characteristics v2 response
 *
 *  @param[in] record - record fields to pack
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_link_health_record(const struct nsm_link_health_record *record,
			      uint8_t *data, size_t *data_len);

/** @brief Decode a Link Health record (Tag 0x04) of a Query Port
 *         Characteristics v2 response
 *
 *  Fields are returned as received; range checks (reserved encodings) are
 *  left to the caller.
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data (must be 4)
 *  @param[out] record - decoded record
 *  @return nsm_completion_codes; NSM_SW_ERROR_LENGTH if data_len != 4
 */
int decode_link_health_record(const uint8_t *data, size_t data_len,
			      struct nsm_link_health_record *record);

/** @brief Encode a Clear Port Metric State (0x13) request message
 *
 *  The caller allocates sizeof(struct nsm_msg_hdr) +
 *  sizeof(struct nsm_clear_port_metric_state_req) + tag_count bytes.
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - one-based logical port number
 *  @param[in] tag_count - number of TagIDs (1..249)
 *  @param[in] tag_ids - TagIDs to clear (enum nsm_port_characteristics_v2_tag)
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_clear_port_metric_state_req(uint8_t instance_id,
				       uint16_t port_number, uint16_t tag_count,
				       const uint8_t *tag_ids,
				       struct nsm_msg *msg);

/** @brief Decode a Clear Port Metric State (0x13) request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - one-based logical port number
 *  @param[out] tag_count - number of TagIDs
 *  @param[out] tag_ids - pointer to the TagID list inside msg
 *  @return nsm_completion_codes
 */
int decode_clear_port_metric_state_req(const struct nsm_msg *msg,
				       size_t msg_len, uint16_t *port_number,
				       uint16_t *tag_count,
				       const uint8_t **tag_ids);

/** @brief Encode a Clear Port Metric State (0x13) response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_clear_port_metric_state_resp(uint8_t instance_id, uint8_t cc,
					uint16_t reason_code,
					struct nsm_msg *msg);

/** @brief Decode a Clear Port Metric State (0x13) response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code - pointer to reason code
 *  @return nsm_completion_codes
 */
int decode_clear_port_metric_state_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code);

/** @brief Encode a query ports available request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_ports_available_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode a query ports available request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_query_ports_available_req(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode a query ports available response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] number_of_ports - number of ports
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_ports_available_resp(uint8_t instance_id, uint8_t cc,
				      uint16_t reason_code,
				      uint8_t number_of_ports,
				      struct nsm_msg *msg);

/** @brief Decode a query ports available response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code     - pointer to reason code
 *  @param[out] data_size - data size in bytes
 *  @param[out] number_of_ports - number of ports
 *  @return nsm_completion_codes
 */
int decode_query_ports_available_resp(const struct nsm_msg *msg, size_t msg_len,
				      uint8_t *cc, uint16_t *reason_code,
				      uint16_t *data_size,
				      uint8_t *number_of_ports);

/** @brief Encode a set port disable future request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] mask - pointer to array bitfield8_t[32] containing mask
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_port_disable_future_req(uint8_t instance,
				       const bitfield8_t *mask,
				       struct nsm_msg *msg);

/** @brief Decode a set port disable future request message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] mask  - pointer to array bitfield8_t[32] for receiving mask
 *  @return nsm_completion_codes
 */
int decode_set_port_disable_future_req(const struct nsm_msg *msg,
				       size_t msg_len,
				       bitfield8_t mask[PORT_MASK_DATA_SIZE]);

/** @brief Encode a set port disable future response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - completion code
 *  @param[in] reason_code - reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_port_disable_future_resp(uint8_t instance, uint8_t cc,
					uint16_t reason_code,
					struct nsm_msg *msg);

/** @brief Decode a set port disable future response message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code  - pointer to reason code
 *  @return nsm_completion_codes
 */
int decode_set_port_disable_future_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code);

/** @brief Encode a get port disable future request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_port_disable_future_req(uint8_t instance, struct nsm_msg *msg);

/** @brief Decode a get port disable future request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_port_disable_future_req(const struct nsm_msg *msg,
				       size_t msg_len);

/** @brief Encode a get port disable future response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] mask - pointer to array bitfield8_t[32] containing mask
 *  @param[in] cc - completion code
 *  @param[in] reason_code - reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_port_disable_future_resp(uint8_t instance, uint8_t cc,
					uint16_t reason_code,
					const bitfield8_t *mask,
					struct nsm_msg *msg);

/** @brief Decode a get port disable future response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code  - pointer to reason code
 *  @param[out] mask  - pointer to array bitfield8_t[32] for receiving mask
 *  @return nsm_completion_codes
 */
int decode_get_port_disable_future_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code,
					bitfield8_t mask[PORT_MASK_DATA_SIZE]);

/** @brief Create a Get power mode request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_power_mode_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode Get power mode request message
 *
 *  @param[in] msg    - Request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_power_mode_req(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode a get power mode response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Response message completion code
 *  @param[in] reason_code - Reason code
 *  @param[in] data - Power mode data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_power_mode_resp(uint8_t instance_id, uint8_t cc,
			       uint16_t reason_code,
			       struct nsm_power_mode_data *data,
			       struct nsm_msg *msg);

/** @brief Decode a get power mode response message
 *
 *  @param[in] msg    - Response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - Pointer to response message completion code
 *  @param[out] reason_code     - Pointer to reason code
 *  @param[out] data_size - Data size in bytes
 *  @param[out] data - Power mode data
 *  @return nsm_completion_codes
 */
int decode_get_power_mode_resp(const struct nsm_msg *msg, size_t msg_len,
			       uint8_t *cc, uint16_t *reason_code,
			       uint16_t *data_size,
			       struct nsm_power_mode_data *data);

/** @brief Encode Set Power Mode request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] data - Power Mode data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_power_mode_req(uint8_t instance, struct nsm_msg *msg,
			      struct nsm_power_mode_data data);

/** @brief Decode a Set Power Mode request request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] data - Power Mode data
 *  @return nsm_completion_codes
 */
int decode_set_power_mode_req(const struct nsm_msg *msg, size_t msg_len,
			      struct nsm_power_mode_data *data);

/** @brief Encode Set Power Mode response message
 *
 *  @param[in] cc - NSM Completion Code
 *  @param[in] reason_code - Reason Code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_power_mode_resp(uint8_t instance, uint16_t reason_code,
			       struct nsm_msg *req);

/** @brief Decode Set Power Mode response message
 *
 *  @param[in] resp    - response message
 *  @param[in] respLen - Length of response message
 *  @param[out] cc     - Completion Code
 *  @param[out] reason_code  - Reason Code
 *  @return nsm_completion_codes
 */
int decode_set_power_mode_resp(const struct nsm_msg *msg, size_t msgLen,
			       uint8_t *cc, uint16_t *reason_code);

/** @brief Encode a ports health event message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] ackr - acknowledgement request
 *  @param[in] payload - Pointer to health event payload
 *  @param[out] msg - Pointer to encoded message will be written to this
 *  @return nsm_completion_codes
 */
int encode_nsm_health_event(uint8_t instance_id, bool ackr,
			    const struct nsm_health_event_payload *payload,
			    struct nsm_msg *msg);

/** @brief Decode a ports health event message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] event_state - Pointer to decoded event state
 *  @param[out] payload - Pointer do decoded health event payload
 *  @return nsm_completion_codes
 */
int decode_nsm_health_event(const struct nsm_msg *msg, size_t msg_len,
			    uint16_t *event_state,
			    struct nsm_health_event_payload *payload);
/** @brief Encode Get Switch Isolation request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_switch_isolation_mode_req(uint8_t instance, struct nsm_msg *msg);

/** @brief Decode a Get Switch Isolation Mode request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_switch_isolation_mode_req(const struct nsm_msg *msg,
					 size_t msg_len);

/** @brief Encode Get Switch Isolation Mode response message
 *
 *  @param[in] cc - NSM Completion Code
 *  @param[in] reason_code - Reason Code
 *  @param[in] isolation_mode - isolation mode
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_switch_isolation_mode_resp(uint8_t instance, uint8_t cc,
					  uint16_t reason_code,
					  uint8_t isolation_mode,
					  struct nsm_msg *msg);

/** @brief Decode Get Switch Isolation Mode response message
 *
 *  @param[in] resp    - response message
 *  @param[in] respLen - Length of response message
 *  @param[out] cc     - Completion Code
 *  @param[out] reason_code  - Reason Code
 *  @param[out] isolation_mode - Isolation Mode
 *  @return nsm_completion_codes
 */
int decode_get_switch_isolation_mode_resp(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *cc,
					  uint16_t *reason_code,
					  uint8_t *isolation_mode);

/** @brief Encode Set Switch Isolation request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] isolation_mode - Isolation Mode
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_switch_isolation_mode_req(uint8_t instance,
					 uint8_t isolation_mode,
					 struct nsm_msg *msg);

/** @brief Decode a Set Switch Isolation Mode request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] isolation_mode - Isolation Mode
 *  @return nsm_completion_codes
 */
int decode_set_switch_isolation_mode_req(const struct nsm_msg *msg,
					 size_t msg_len,
					 uint8_t *isolation_mode);
/** @brief Encode Set Switch Isolation Mode response message
 *
 *  @param[in] cc - NSM Completion Code
 *  @param[in] reason_code - Reason Code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_switch_isolation_mode_resp(uint8_t instance, uint8_t cc,
					  uint16_t reason_code,
					  struct nsm_msg *msg);

/** @brief Decode Set Switch Isolation Mode response message
 *
 *  @param[in] resp    - response message
 *  @param[in] respLen - Length of response message
 *  @param[out] cc     - Completion Code
 *  @param[out] reason_code  - Reason Code
 *  @return nsm_completion_codes
 */
int decode_set_switch_isolation_mode_resp(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *cc,
					  uint16_t *reason_code);

/** @brief Encode Set Power Profile request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] profile_id - profile to apply; 0 applies the hardware defaults
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_power_profile_req(uint8_t instance_id, uint8_t profile_id,
				 struct nsm_msg *msg);

/** @brief Decode Set Power Profile request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] profile_id - requested profile ID
 *  @return nsm_completion_codes
 */
int decode_set_power_profile_req(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *profile_id);

/** @brief Encode Set Power Profile response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - NSM Completion Code
 *  @param[in] reason_code - Reason Code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_power_profile_resp(uint8_t instance_id, uint8_t cc,
				  uint16_t reason_code, struct nsm_msg *msg);

/** @brief Decode Set Power Profile response message
 *
 *  @param[in] msg - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Completion Code
 *  @param[out] reason_code - Reason Code
 *  @return nsm_completion_codes
 */
int decode_set_power_profile_resp(const struct nsm_msg *msg, size_t msg_len,
				  uint8_t *cc, uint16_t *reason_code);

/** @brief Encode Get Power Profile request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_power_profile_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode Get Power Profile request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_power_profile_req(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode Get Power Profile response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - NSM Completion Code
 *  @param[in] reason_code - Reason Code
 *  @param[in] active_profile_id - currently applied profile ID
 *  @param[in] profile_count - number of entries, at most
 *                             NSM_POWER_PROFILE_MAX_COUNT
 *  @param[in] entries - profile entries; may be NULL when profile_count is 0
 *  @param[out] msg - Message will be written to this. Must hold
 *                    sizeof(struct nsm_msg_hdr) + sizeof(struct
 *                    nsm_common_resp) + 2 + profile_count * sizeof(struct
 *                    nsm_power_profile_entry) bytes.
 *  @return nsm_completion_codes
 */
int encode_get_power_profile_resp(uint8_t instance_id, uint8_t cc,
				  uint16_t reason_code,
				  uint8_t active_profile_id,
				  uint8_t profile_count,
				  const struct nsm_power_profile_entry *entries,
				  struct nsm_msg *msg);

/** @brief Decode Get Power Profile response message
 *
 *  Validates that data_size equals 2 + 21 * profile_count, that the count is
 *  within NSM_POWER_PROFILE_MAX_COUNT and max_entries, and that profile IDs
 *  are unique. Each copied name is always null-terminated.
 *
 *  @param[in] msg - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Completion Code
 *  @param[out] reason_code - Reason Code
 *  @param[out] active_profile_id - currently applied profile ID
 *  @param[out] profile_count - number of entries reported by the device
 *  @param[out] entries - buffer receiving the entries; may be NULL when
 *                        max_entries is 0
 *  @param[in] max_entries - capacity of entries
 *  @return nsm_completion_codes
 */
int decode_get_power_profile_resp(const struct nsm_msg *msg, size_t msg_len,
				  uint8_t *cc, uint16_t *reason_code,
				  uint8_t *active_profile_id,
				  uint8_t *profile_count,
				  struct nsm_power_profile_entry *entries,
				  uint8_t max_entries);

/** @brief Encode a get fabric manager state request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_fabric_manager_state_req(uint8_t instance_id,
					struct nsm_msg *msg);

/** @brief Decode a get fabric manager state request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_fabric_manager_state_req(const struct nsm_msg *msg,
					size_t msg_len);

/** @brief Encode a get fabric manager state response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Response message completion code
 *  @param[in] reason_code - Reason code
 *  @param[in] data - Fabric manager state data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_fabric_manager_state_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_fabric_manager_state_data *data, struct nsm_msg *msg);

/** @brief Decode a get fabric manager state response message
 *
 *  @param[in] msg    - Response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - Pointer to response message completion code
 *  @param[out] reason_code     - Pointer to reason code
 *  @param[out] data_size - Data size in bytes
 *  @param[out] data - Fabric manager state data
 *  @return nsm_completion_codes
 */
int decode_get_fabric_manager_state_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *data_size,
    struct nsm_fabric_manager_state_data *data);

/** @brief Create a get fabric manager state event message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] ackr - acknowledgement request
 *  @param[in] payload - fabric manager state event payload
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_nsm_get_fabric_manager_state_event(
    uint8_t instance_id, bool ackr,
    nsm_get_fabric_manager_state_event_payload payload, struct nsm_msg *msg);

/** @brief Decode a get fabric manager state event message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] event_class - event class
 *  @param[out] event_state - event state
 *  @param[out] payload - fabric manager state event payload
 *  @return nsm_completion_codes
 */
int decode_nsm_get_fabric_manager_state_event(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *event_class,
    uint16_t *event_state, nsm_get_fabric_manager_state_event_payload *payload);

/** @brief Encode a get Ethernet port telemetry counter request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - Port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_eth_port_telemetry_counter_req(uint8_t instance_id,
					      uint16_t port_number,
					      struct nsm_msg *msg);

/** @brief Decode a get Ethernet port telemetry counter request message
 *
 *  @param[in] msg - Request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - Port number
 *  @return nsm_completion_codes
 */
int decode_get_eth_port_telemetry_counter_req(const struct nsm_msg *msg,
					      size_t msg_len,
					      uint16_t *port_number);

/** @brief Decode aggregate Ethernet port telemetry data
 *
 *  @param[in] data - Data buffer
 *  @param[in] data_len - Length of data buffer
 *  @param[out] counter_reading - Decoded counter_reading
 *  @return nsm_completion_codes
 */
int decode_aggregate_eth_port_telemetry_data(
    const uint8_t *data, size_t *data_len, uint8_t tag,
    nsm_ethernet_port_counter_data *counter_reading);

/** @brief Encode aggregate Ethernet port telemetry data
 *
 *  @param[in] counter_reading - counter_reading to encode
 *  @param[out] data - Data buffer
 *  @param[out] data_len - Length of data buffer
 *  @return nsm_completion_codes
 */
int encode_aggregate_eth_port_telemetry_data(
    uint8_t tag, nsm_ethernet_port_counter_data *counter_reading, uint8_t *data,
    size_t *data_len);

/** @brief Encode a Get Port ECC Counters request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - Port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_port_ecc_counters_req(uint8_t instance_id, uint16_t port_number,
				     struct nsm_msg *msg);

/** @brief Decode a Get Port ECC Counters request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - port number
 *  @return nsm_completion_codes
 */
int decode_get_port_ecc_counters_req(const struct nsm_msg *msg, size_t msg_len,
				     uint16_t *port_number);

/** @brief Decode a aggregate port ecc counter data
 *
 *  @param[in] tag - tag
 *  @param[in] data - data
 *  @param[in] data_len - data length
 *  @param[out] counter_value - counter value
 *  @return nsm_completion_codes
 */
int decode_aggregate_port_ecc_counter_data(uint8_t tag, const uint8_t *data,
					   size_t data_len,
					   uint64_t *counter_value);

/** @brief Encode a aggregate port ecc counter data
 *
 *  @param[in] tag - tag
 *  @param[in] counter_value - counter value
 *  @param[out] data - data
 *  @param[out] data_len - data length
 *  @return nsm_completion_codes
 */
int encode_aggregate_port_ecc_counter_data(uint8_t tag, uint64_t counter_value,
					   uint8_t *data, size_t *data_len);

/*
 * NSM Type 1 Command 0x16 — Get LLDP Packet.
 *
 *   Request   : v1-header + uint16 port_number + uint16 reserved +
 *                 uint8 direction + uint8 reserved2 + uint16 reserved3
 *                 (direction: 0 = TX, 1 = RX)
 *   Response  : v1-header + raw LLDP frame bytes (IEEE 802.1AB), 0..1024 bytes
 *                 (response data_size in nsm_common_resp.data_size is the
 *                  byte count; empty buffer reported as CC=0x00 + size=0
 *                  per OMD-REQ-05 working assumption).
 */

/** @brief Encode a Get LLDP Packet (cmd 0x16) request message.
 *
 *  @param[in]  instance_id - NSM instance ID
 *  @param[in]  port_number - Port index on the network port (0-based)
 *  @param[in]  direction   - enum nsm_lldp_direction (0 = TX, 1 = RX)
 *  @param[out] msg         - Message will be written here
 *  @return nsm_completion_codes
 */
int encode_get_lldp_packet_req(uint8_t instance_id, uint16_t port_number,
			       uint8_t direction, struct nsm_msg *msg);

/** @brief Decode a Get LLDP Packet (cmd 0x16) request message.
 *
 *  @param[in]  msg         - request message
 *  @param[in]  msg_len     - Length of request message
 *  @param[out] port_number - Port index parsed from the request
 *  @param[out] direction   - Direction byte parsed from the request
 *  @return nsm_completion_codes
 */
int decode_get_lldp_packet_req(const struct nsm_msg *msg, size_t msg_len,
			       uint16_t *port_number, uint8_t *direction);

/** @brief Encode a Get LLDP Packet (cmd 0x16) response message.
 *
 *  @param[in]  instance_id - NSM instance ID
 *  @param[in]  cc          - response completion code
 *  @param[in]  reason_code - reason code (only meaningful when cc != 0)
 *  @param[in]  data        - raw LLDP frame bytes (may be NULL iff data_size ==
 * 0)
 *  @param[in]  data_size   - byte count, 0..NSM_LLDP_PACKET_MAX_DATA_SIZE
 *  @param[out] msg         - Message will be written here
 *  @param[in]  msg_len     - size of msg buffer in bytes
 *  @return nsm_completion_codes
 */
int encode_get_lldp_packet_resp(uint8_t instance_id, uint8_t cc,
				uint16_t reason_code, const uint8_t *data,
				uint16_t data_size, struct nsm_msg *msg,
				size_t msg_len);

/** @brief Decode a Get LLDP Packet (cmd 0x16) response message.
 *
 *  @param[in]  msg         - response message
 *  @param[in]  msg_len     - Length of response message
 *  @param[out] cc          - response completion code
 *  @param[out] reason_code - reason code (only meaningful when *cc != 0)
 *  @param[out] data        - caller-provided buffer of at least
 *                             NSM_LLDP_PACKET_MAX_DATA_SIZE bytes; on success
 *                             the raw LLDP frame is copied here
 *  @param[in,out] data_size - on input: capacity of data[] (must be >=
 *                              NSM_LLDP_PACKET_MAX_DATA_SIZE);
 *                              on output: number of bytes written
 *  @return nsm_completion_codes; NSM_SW_SUCCESS with *data_size == 0 indicates
 *          the working-assumption empty-buffer case (OMD-REQ-05).
 */
int decode_get_lldp_packet_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *reason_code,
				uint8_t *data, uint16_t *data_size);

/** @brief Encode Query Port Telemetry Counter v2 request (cmd 0x14).
 *
 * @param[in]  instance_id    NSM instance ID
 * @param[in]  port_index     Target port index (1-based)
 * @param[in]  group_id       Counter group to query, see
 *                            enum nsm_port_telemetry_v2_group_id
 * @param[in]  sequence_token Sequence Token (0x00000000 for initial request)
 * @param[out] msg            Output NSM message buffer (caller allocates)
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_NULL if msg is NULL
 * @return NSM_SW_ERROR_DATA if group_id is out of range
 */
int encode_query_port_telemetry_v2_req(uint8_t instance_id, uint16_t port_index,
				       uint8_t group_id,
				       uint32_t sequence_token,
				       struct nsm_msg *msg);

/** @brief Decode Query Port Telemetry Counter v2 request (cmd 0x14).
 *
 * @param[in]  msg             Incoming NSM message
 * @param[in]  msg_len         Message length in bytes
 * @param[out] port_index      Target port index (1-based)
 * @param[out] group_id        Requested group ID, see
 *                             enum nsm_port_telemetry_v2_group_id
 * @param[out] sequence_token  Sequence Token (0x00000000 for initial request)
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_LENGTH on truncated message
 */
int decode_query_port_telemetry_v2_req(const struct nsm_msg *msg,
				       size_t msg_len, uint16_t *port_index,
				       uint8_t *group_id,
				       uint32_t *sequence_token);

/** @brief Decode Query Port Telemetry Counter v2 response header (cmd 0x14).
 *
 * Validates the response header and extracts telemetry_count.
 * Per-sample data is iterated by the caller via decode_aggregate_resp_sample().
 *
 * @param[in]  msg             Incoming NSM message
 * @param[in]  msg_len         Message length in bytes
 * @param[out] cc              Completion code
 * @param[out] reason_code     Reason code (when cc != NSM_SUCCESS)
 * @param[out] telemetry_count Number of aggregate sample records in this page
 * @param[out] consumed_len    Bytes consumed by the response header
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_LENGTH on truncated message
 */
int decode_query_port_telemetry_v2_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code,
					uint16_t *telemetry_count,
					size_t *consumed_len);

/** @brief Encode Query Port Telemetry Counter v2 response header (cmd 0x14).
 *
 * Unlike encode_aggregate_resp() (platform-environmental.c), this stamps the
 * NSM header with NSM_TYPE_NETWORK_PORT so the wire header matches the
 * Type-1 Network Ports protocol that cmd 0x14 belongs to. Per-sample data is
 * appended by the caller via encode_aggregate_resp_sample().
 *
 * @param[in]  instance_id     NSM instance ID
 * @param[in]  cc              Completion code
 * @param[in]  telemetry_count Number of aggregate sample records in this page
 * @param[out] msg             Output NSM message buffer (caller allocates)
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_NULL if msg is NULL
 */
int encode_query_port_telemetry_v2_resp(uint8_t instance_id, uint8_t cc,
					uint16_t telemetry_count,
					struct nsm_msg *msg);

/** @brief Encode Query Port Telemetry Capabilities request (cmd 0x15).
 *
 * The request carries no data (data_size == 0).
 *
 * @param[in]  instance_id  NSM instance ID
 * @param[out] msg          Output NSM message buffer (caller allocates)
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_NULL if msg is NULL
 */
int encode_query_port_telemetry_caps_req(uint8_t instance_id,
					 struct nsm_msg *msg);

/** @brief Decode Query Port Telemetry Capabilities request (cmd 0x15).
 *
 * @param[in]  msg          Incoming NSM message
 * @param[in]  msg_len      Message length in bytes
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_NULL if msg is NULL
 * @return NSM_SW_ERROR_LENGTH on truncated message
 * @return NSM_SW_ERROR_DATA if data_size != 0
 */
int decode_query_port_telemetry_caps_req(const struct nsm_msg *msg,
					 size_t msg_len);

/** @brief Decode Query Port Telemetry Capabilities response (cmd 0x15).
 *
 * @param[in]  msg                          Incoming NSM message
 * @param[in]  msg_len                      Message length in bytes
 * @param[out] cc                           Completion code
 * @param[out] max_supported_group_id       Highest supported group ID
 * @param[out] max_counter_records_per_resp Max records per response page
 * @param[out] supported_groups_bitmask     Caller-provided 32-byte buffer;
 *                                          filled with the NvU8[32]
 *                                          supported-groups bitmask
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_LENGTH on truncated message
 */
int decode_query_port_telemetry_caps_resp(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *cc,
					  uint8_t *max_supported_group_id,
					  uint8_t *max_counter_records_per_resp,
					  uint8_t *supported_groups_bitmask);

/** @brief Encode Query Port Telemetry Capabilities response (cmd 0x15).
 *
 * @param[in]  instance_id                  NSM instance ID
 * @param[in]  cc                           Completion code
 * @param[in]  reason_code                  Reason code (when cc != NSM_SUCCESS)
 * @param[in]  max_supported_group_id       Highest supported group ID
 * @param[in]  max_counter_records_per_resp Max records per response page
 * @param[in]  supported_groups_bitmask     32-byte NvU8[32] supported-groups
 *                                          bitmask (caller-owned buffer)
 * @param[out] msg                          Output NSM message buffer
 *                                          (caller allocates)
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_NULL if msg, supported_groups_bitmask is NULL
 */
int encode_query_port_telemetry_caps_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    uint8_t max_supported_group_id, uint8_t max_counter_records_per_resp,
    const uint8_t *supported_groups_bitmask, struct nsm_msg *msg);

/**
 * Group 0x09 (Optical Module Metrics) aggregate sample tag assignment,
 * per NVBug 6253174. Tags are laid out as four contiguous 8-lane blocks;
 * the block base identifies the metric and (tag - base) is the lane index.
 *
 *   Tag   Standardized Counter Name
 *   0x00  tx_power_lane_0            0x08  rx_power_lane_0
 *   0x01  tx_power_lane_1            0x09  rx_power_lane_1
 *   0x02  tx_power_lane_2            0x0A  rx_power_lane_2
 *   0x03  tx_power_lane_3            0x0B  rx_power_lane_3
 *   0x04  tx_power_lane_4            0x0C  rx_power_lane_4
 *   0x05  tx_power_lane_5            0x0D  rx_power_lane_5
 *   0x06  tx_power_lane_6            0x0E  rx_power_lane_6
 *   0x07  tx_power_lane_7            0x0F  rx_power_lane_7
 *   0x10  bias_current_lane_0        0x18  snr_lane_0
 *   0x11  bias_current_lane_1        0x19  snr_lane_1
 *   0x12  bias_current_lane_2        0x1A  snr_lane_2
 *   0x13  bias_current_lane_3        0x1B  snr_lane_3
 *   0x14  bias_current_lane_4        0x1C  snr_lane_4
 *   0x15  bias_current_lane_5        0x1D  snr_lane_5
 *   0x16  bias_current_lane_6        0x1E  snr_lane_6
 *   0x17  bias_current_lane_7        0x1F  snr_lane_7
 *
 * Tag 0x20 (tx_bias_scaling_factor) is a single per-module record, not part
 * of a lane block.
 *
 * Units, per the Type 1 spec group 0x09 BMC conversion rules. Lanes 0-7 are
 * module media lanes, not port SerDes lanes:
 *   TX power (0x00-0x07): 1 uW LSB; mW = raw / 1000
 *   RX power (0x08-0x0F): 1 uW LSB; mW = raw / 1000
 *   TX bias  (0x10-0x17): 2 uA LSB before scaling;
 *                         uA = raw * 2 * scale, mA = uA / 1000
 *   Bias scale (0x20):    scale is 1, 2 or 4; assume 1x when the tag is
 *                         absent
 *   Media SNR (0x18-0x1F): dB = raw / 256; zero is a valid reading
 */
enum nsm_optical_module_tag_base {
	NSM_OPTICAL_MODULE_TAG_TX_POWER_BASE = 0x00,
	NSM_OPTICAL_MODULE_TAG_RX_POWER_BASE = 0x08,
	NSM_OPTICAL_MODULE_TAG_BIAS_CURRENT_BASE = 0x10,
	NSM_OPTICAL_MODULE_TAG_SNR_BASE = 0x18,
	NSM_OPTICAL_MODULE_TAG_BIAS_SCALING_FACTOR = 0x20,
};

/**
 * Encoded values of the tx_bias_scaling_factor record (tag 0x20). The wire
 * value is an encoded index, not the multiplier itself; the spec table
 * defines which multiplier each encoding maps to.
 */
enum nsm_optical_module_bias_scaling_factor {
	NSM_OPTICAL_MODULE_BIAS_SCALE_1X = 0,
	NSM_OPTICAL_MODULE_BIAS_SCALE_2X = 1,
	NSM_OPTICAL_MODULE_BIAS_SCALE_4X = 2,
};

/**
 * Per-lane optical module power/bias-current sample record payload.
 * Used for group 0x09 tags 0x00-0x17 (TX power, RX power, bias current).
 */
struct nsm_optical_module_power_bias_record {
	uint16_t value_le; /* NvU16, little-endian */
} __attribute__((packed));

/**
 * Per-lane optical module SNR sample record payload.
 * Used for group 0x09 tags 0x18-0x1F (signal-to-noise ratio).
 *
 * Raw value; caller must divide by 256 to get dB (e.g. raw 5665 ->
 * 22.13 dB). Not an IEEE 754 float. Zero is a valid reading.
 */
struct nsm_optical_module_snr_record {
	uint32_t raw_value_le; /* raw PRM value, little-endian */
} __attribute__((packed));

/**
 * @brief Decode one optical module power/bias-current record from a group
 * 0x09 sample (tags 0x00-0x17).
 *
 * @param[in]  data       Pointer to the sample data field
 * @param[in]  data_len   Must equal 2 (sizeof NvU16), as derived from the
 *                        aggregate sample metadata length field
 * @param[out] out_value  Decoded NvU16 value, host byte order. Raw device
 *                        units: 1 uW per LSB for TX/RX power, 2 uA per LSB
 *                        (before the tag 0x20 scaling factor) for bias
 *                        current. The caller applies the conversion.
 * @return NSM_SW_SUCCESS; NSM_SW_ERROR_LENGTH if data_len != 2
 */
int decode_optical_module_power_bias_lane_record(const uint8_t *data,
						 size_t data_len,
						 uint16_t *out_value);

/**
 * @brief Decode one optical module SNR record from a group 0x09 sample
 * (tags 0x18-0x1F).
 *
 * Returns the raw PRM value as received on the wire. The caller must
 * divide by 256 to convert to dB (e.g. raw 5665 -> 22.13 dB).
 *
 * @param[in]  data           Pointer to the sample data field
 * @param[in]  data_len       Must equal 4 (sizeof raw_value_le), as derived
 *                            from the aggregate sample metadata length field
 * @param[out] out_raw_value  Decoded raw PRM value, host byte order
 * @return NSM_SW_SUCCESS; NSM_SW_ERROR_LENGTH if data_len != 4
 */
int decode_optical_module_snr_lane_record(const uint8_t *data, size_t data_len,
					  uint32_t *out_raw_value);

/**
 * Optical module TX bias-current scaling factor record payload.
 * Used for group 0x09 tag 0x20. One record per module, not per lane.
 */
struct nsm_optical_module_bias_scaling_record {
	uint8_t value; /* enum nsm_optical_module_bias_scaling_factor */
} __attribute__((packed));

/**
 * @brief Decode the optical module TX bias-current scaling factor record
 * from a group 0x09 sample (tag 0x20).
 *
 * Returns the encoded wire value as received. The multiplier each encoding
 * maps to is defined by the spec table, not by the wire, so the caller owns
 * that mapping and decides how to treat encodings it does not recognize.
 *
 * @param[in]  data               Pointer to the sample data field
 * @param[in]  data_len           Must equal 1, as derived from the aggregate
 *                                sample metadata length field
 * @param[out] out_encoded_scale  Decoded wire value; see
 *                                enum nsm_optical_module_bias_scaling_factor
 * @return NSM_SW_SUCCESS; NSM_SW_ERROR_LENGTH if data_len != 1
 */
int decode_optical_module_bias_scaling_record(const uint8_t *data,
					      size_t data_len,
					      uint8_t *out_encoded_scale);

/*
 * NSM Type 1 Command 0x18 — Get Module Inventory Information.
 *
 *   Request  : v1 header + uint16 port_number (one-based logical port,
 *              little-endian), dataSize 2. The request decoder also accepts
 *              a 4-byte payload (port_number + reserved u16) sent by
 *              firmware and tools released before the record set was
 *              finalized.
 *   Response : aggregate — struct nsm_aggregate_resp (command, cc,
 *              num_records) followed by num_records records, each a
 *              struct nsm_aggregate_resp_sample (Tag, Metadata, Data).
 *              Metadata: bit 7 length format (0), bits 3:1 length L (data
 *              size 2^L bytes), bit 0 valid; bits 6:4 are undefined and
 *              ignored. Records may arrive in any order.
 *   Empty cage: NSM_SUCCESS with num_records = 0 per the specification;
 *              firmware released before the record set was finalized
 *              answers NSM_ERR_INVALID_STATE_FOR_COMMAND (0x80) instead.
 *              Both are handled by the caller, not by the decoder.
 */

/** @brief Record tags of Get Module Inventory Information (0x18): tags
 *  0x00-0x07 of the specified record set.
 */
enum nsm_module_inventory_tag {
	NSM_MODULE_INVENTORY_TAG_SERIAL_NUMBER = 0x00, /* NvU8[16] */
	NSM_MODULE_INVENTORY_TAG_VENDOR_NAME =
	    0x01, /* NvU8[16], space padded */
	NSM_MODULE_INVENTORY_TAG_PART_NUMBER = 0x02, /* NvU8[16] */
	NSM_MODULE_INVENTORY_TAG_CABLE_IDENTIFIER =
	    0x03, /* NvU8, nsm_cable_identifier */
	NSM_MODULE_INVENTORY_TAG_DATE_CODE = 0x04, /* NvU8[8] ASCII */
	NSM_MODULE_INVENTORY_TAG_FW_VERSION =
	    0x05, /* NvU32, 0 = not available */
	NSM_MODULE_INVENTORY_TAG_HW_REVISION = 0x06, /* NvU8[4] ASCII */
	NSM_MODULE_INVENTORY_TAG_CABLE_TYPE = 0x07,  /* NvU8, nsm_cable_type */
};

/* Number of rows in nsm_module_inventory_tag_info[]: the tags are
 * contiguous from 0x00, so the count follows the last enumerator. */
#define NSM_MODULE_INVENTORY_TAG_COUNT (NSM_MODULE_INVENTORY_TAG_CABLE_TYPE + 1)

/** @brief Cable identifier values of the tag 0x03 record. Identifiers 5, 6,
 *  7, 8 and 10 are CMIS-managed form factors; the other defined values are
 *  SFF-managed.
 */
enum nsm_cable_identifier {
	NSM_CABLE_IDENTIFIER_QSFP28 = 0,
	NSM_CABLE_IDENTIFIER_QSFP_PLUS = 1,
	NSM_CABLE_IDENTIFIER_SFP28_OR_SFP_PLUS = 2,
	NSM_CABLE_IDENTIFIER_QSA = 3,
	NSM_CABLE_IDENTIFIER_BACKPLANE = 4,
	NSM_CABLE_IDENTIFIER_SFP_DD = 5,
	NSM_CABLE_IDENTIFIER_QSFP_DD = 6,
	NSM_CABLE_IDENTIFIER_QSFP_CMIS = 7,
	NSM_CABLE_IDENTIFIER_OSFP = 8,
	NSM_CABLE_IDENTIFIER_C2C = 9,
	NSM_CABLE_IDENTIFIER_DSFP = 10,
	NSM_CABLE_IDENTIFIER_QSFP_SPLIT_CABLE = 11,
	NSM_CABLE_IDENTIFIER_CPO = 12,
	NSM_CABLE_IDENTIFIER_OE = 13,
	NSM_CABLE_IDENTIFIER_ELS = 14,
};
#define NSM_CABLE_IDENTIFIER_MAX NSM_CABLE_IDENTIFIER_ELS
/* Value published when no cable identifier record is available */
#define NSM_CABLE_IDENTIFIER_UNAVAILABLE 0xFF

/** @brief Cable type values of the tag 0x07 record: the media class of the
 *  installed module or cable. 4 (unplugged) is a presence indication, not a
 *  media class; values above NSM_CABLE_TYPE_MAX are reserved.
 */
enum nsm_cable_type {
	NSM_CABLE_TYPE_UNIDENTIFIED = 0,
	NSM_CABLE_TYPE_ACTIVE_CABLE = 1,
	NSM_CABLE_TYPE_OPTICAL_MODULE = 2,
	NSM_CABLE_TYPE_PASSIVE_COPPER = 3,
	NSM_CABLE_TYPE_UNPLUGGED = 4,
	NSM_CABLE_TYPE_TWISTED_PAIR = 5,
	NSM_CABLE_TYPE_CPO = 6,
	NSM_CABLE_TYPE_OE = 7,
	NSM_CABLE_TYPE_ELS = 8,
};
#define NSM_CABLE_TYPE_MAX NSM_CABLE_TYPE_ELS

/* Data sizes of the known records (bytes) */
#define NSM_MODULE_INVENTORY_SERIAL_NUMBER_SIZE 16
#define NSM_MODULE_INVENTORY_VENDOR_NAME_SIZE 16
#define NSM_MODULE_INVENTORY_PART_NUMBER_SIZE 16
#define NSM_MODULE_INVENTORY_CABLE_IDENTIFIER_SIZE 1
#define NSM_MODULE_INVENTORY_DATE_CODE_SIZE 8
#define NSM_MODULE_INVENTORY_FW_VERSION_SIZE 4
#define NSM_MODULE_INVENTORY_HW_REVISION_SIZE 4
#define NSM_MODULE_INVENTORY_CABLE_TYPE_SIZE 1

/* Response-level limits enforced by the response decoder */
#define NSM_MODULE_INVENTORY_MAX_RECORDS 32
#define NSM_MODULE_INVENTORY_MAX_RECORD_DATA_SIZE 64

/* Request data sizes accepted by the request decoder: the specified 2-byte
 * payload and the 4-byte payload (port_number + reserved u16) of firmware
 * and tools released before the record set was finalized */
#define NSM_GET_MODULE_INVENTORY_INFORMATION_REQ_DATA_SIZE 2
#define NSM_GET_MODULE_INVENTORY_INFORMATION_REQ_WITH_RESERVED_DATA_SIZE 4

/* fields_present bit of a record tag (enum nsm_module_inventory_tag) */
#define NSM_MODULE_INVENTORY_FIELD(tag) ((uint8_t)(1u << (tag)))
#ifdef __cplusplus
static_assert(NSM_MODULE_INVENTORY_TAG_COUNT <= 8,
	      "fields_present holds one bit per tag");
#else
_Static_assert(NSM_MODULE_INVENTORY_TAG_COUNT <= 8,
	       "fields_present holds one bit per tag");
#endif

/** @struct nsm_get_module_inventory_information_req
 *
 *  Structure representing NSM Get Module Inventory Information (0x18)
 *  request. The response is an aggregate (struct nsm_aggregate_resp
 *  followed by records, see enum nsm_module_inventory_tag).
 */
struct nsm_get_module_inventory_information_req {
	struct nsm_common_req hdr;
	uint16_t port_number; /* one-based logical port, little-endian */
} __attribute__((packed));

/** @struct nsm_module_inventory_tag_desc
 *
 *  One row of the Get Module Inventory Information record table: the tag,
 *  the data size the specification defines for it and a display name.
 */
struct nsm_module_inventory_tag_desc {
	uint8_t tag;
	size_t length; /* expected record data size in bytes */
	const char *name;
};

/** @brief The record table of Get Module Inventory Information (0x18),
 *  indexed in tag order. Shared by the response decoder, the mockup
 *  responder and nsmtool so that the keying lives in one place.
 */
extern const struct nsm_module_inventory_tag_desc
    nsm_module_inventory_tag_info[NSM_MODULE_INVENTORY_TAG_COUNT];

/** @brief Look up a tag in nsm_module_inventory_tag_info[]
 *
 *  @param[in] tag - record tag
 *  @return the table row, or NULL for a tag the table does not define
 */
const struct nsm_module_inventory_tag_desc *
nsm_module_inventory_find_tag(uint8_t tag);

/** @struct nsm_module_inventory
 *
 *  Decoded Get Module Inventory Information response. The byte arrays hold
 *  the record data as received (not NUL-terminated, vendor padding kept);
 *  nsm_module_inventory_text() trims and sanitizes them. fields_present
 *  carries one NSM_MODULE_INVENTORY_FIELD(tag) bit per record that was
 *  present with Valid = 1; a field whose bit is clear holds zeros
 *  (cable_identifier holds NSM_CABLE_IDENTIFIER_UNAVAILABLE; a zero
 *  cable_type is NSM_CABLE_TYPE_UNIDENTIFIED).
 */
struct nsm_module_inventory {
	uint8_t serial_number[NSM_MODULE_INVENTORY_SERIAL_NUMBER_SIZE];
	uint8_t vendor_name[NSM_MODULE_INVENTORY_VENDOR_NAME_SIZE];
	uint8_t part_number[NSM_MODULE_INVENTORY_PART_NUMBER_SIZE];
	uint8_t cable_identifier;
	uint8_t date_code[NSM_MODULE_INVENTORY_DATE_CODE_SIZE];
	uint32_t fw_version; /* host byte order, 0 = not available */
	uint8_t hw_revision[NSM_MODULE_INVENTORY_HW_REVISION_SIZE];
	uint8_t cable_type;	/* enum nsm_cable_type (media class) */
	uint8_t fields_present; /* NSM_MODULE_INVENTORY_FIELD() bitmask */
	uint16_t num_records;	/* num_records field of the response */
};

/** @brief Encode a Get Module Inventory Information (0x18) request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] port_number - one-based logical port number
 *  @param[out] msg - Message will be written to this
 *  @return nsm_sw_codes
 */
int encode_get_module_inventory_information_req(uint8_t instance_id,
						uint16_t port_number,
						struct nsm_msg *msg);

/** @brief Decode a Get Module Inventory Information (0x18) request message
 *
 *  Accepts the specified 2-byte payload and the 4-byte payload
 *  (port_number + reserved u16) sent by firmware and tools released before
 *  the record set was finalized.
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] port_number - one-based logical port number
 *  @return nsm_sw_codes
 */
int decode_get_module_inventory_information_req(const struct nsm_msg *msg,
						size_t msg_len,
						uint16_t *port_number);

/** @brief Encode the header of a Get Module Inventory Information (0x18)
 *         aggregate response message
 *
 *  Like encode_query_port_characteristics_v2_resp() this stamps the NSM
 *  header with NSM_TYPE_NETWORK_PORT; records are appended by the caller
 *  with encode_module_inventory_record(). A non-success cc is encoded as a
 *  reason-code response.
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - response message completion code
 *  @param[in] reason_code - reason code (used when cc != NSM_SUCCESS)
 *  @param[in] num_records - number of records that follow
 *  @param[out] msg - Message will be written to this
 *  @return nsm_sw_codes
 */
int encode_get_module_inventory_information_resp(uint8_t instance_id,
						 uint8_t cc,
						 uint16_t reason_code,
						 uint16_t num_records,
						 struct nsm_msg *msg);

struct nsm_aggregate_resp_sample;

/** @brief Encode one record of a Get Module Inventory Information response
 *
 *  Compact length encoding (bit 7 of the metadata byte = 0): the data field
 *  occupies the smallest power-of-2 size that holds data_len, zero padded.
 *  The known records are all power-of-2 sized, so the data is stored as is.
 *
 *  @param[in] tag - record tag (enum nsm_module_inventory_tag or other)
 *  @param[in] valid - Valid bit of the record
 *  @param[in] data - record data
 *  @param[in] data_len - number of bytes in record data
 *  @param[out] record - record written here (caller sizes the buffer)
 *  @param[out] record_len - number of bytes written
 *  @return nsm_sw_codes
 */
int encode_module_inventory_record(uint8_t tag, bool valid, const uint8_t *data,
				   size_t data_len,
				   struct nsm_aggregate_resp_sample *record,
				   size_t *record_len);

/** @brief Decode a Get Module Inventory Information (0x18) response message
 *
 *  Response-level, bounds-checked record walk into a plain struct. The
 *  whole response is rejected (nothing is usable) when:
 *    - NSM_SW_ERROR_LENGTH: num_records exceeds the payload, a record
 *      overruns the buffer, more than NSM_MODULE_INVENTORY_MAX_RECORDS
 *      records, or a record longer than
 *      NSM_MODULE_INVENTORY_MAX_RECORD_DATA_SIZE bytes;
 *    - NSM_SW_ERROR_DATA: a known tag with a data size other than the
 *      table's (this rejects firmware that keys the records differently,
 *      e.g. 0x01 serial number ... 0x0B hardware revision), a known tag
 *      repeated, or the serial number record (tag 0x00) missing from a
 *      non-empty record set.
 *  Unknown tags are skipped by their length; a record with Valid = 0 is
 *  treated as absent. A non-success completion code is returned in cc with
 *  the reason code and NSM_SW_SUCCESS; num_records = 0 decodes to
 *  fields_present = 0.
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code - pointer to reason code
 *  @param[out] inventory - decoded records
 *  @return nsm_sw_codes
 */
int decode_get_module_inventory_information_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_module_inventory *inventory);

/** @brief Copy the text of a record into a NUL-terminated buffer
 *
 *  Trailing spaces and NULs (and leading ones when strip_leading is set) are
 *  removed; every other byte outside printable ASCII is replaced by '?'.
 *  Shared by the D-Bus producer (Asset, Revision, DateCode values) and
 *  nsmtool.
 *
 *  @param[in] data - record data as received
 *  @param[in] data_len - number of bytes in data
 *  @param[in] strip_leading - also remove leading spaces and NULs
 *  @param[out] text - output buffer, NUL-terminated whenever text_size > 0
 *  @param[in] text_size - size of the output buffer in bytes
 *  @return number of characters written, not counting the NUL
 */
size_t nsm_module_inventory_text(const uint8_t *data, size_t data_len,
				 bool strip_leading, char *text,
				 size_t text_size);

#ifdef __cplusplus
}
#endif
#endif
