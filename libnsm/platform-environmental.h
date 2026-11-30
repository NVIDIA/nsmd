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

#ifndef PLATFORM_ENVIRONMENTAL_H
#define PLATFORM_ENVIRONMENTAL_H

#ifdef __cplusplus
extern "C" {
#endif

#include "base.h"
#include <stdbool.h>

enum clock_output_enable_state_index {
	PCIE_CLKBUF_INDEX = 0x80,
	NVHS_CLKBUF_INDEX = 0x81,
	IBLINK_CLKBUF_INDEX = 0x82,
};

static const uint8_t MAX_VERSION_STRING_SIZE = 100;
static const uint32_t INVALID_POWER_LIMIT = 0xFFFFFFFF;
static const uint32_t INVALID_UINT32_VALUE = 0xFFFFFFFF;
static const uint16_t INVALID_UINT16_VALUE = 0xFFFF;

/** @brief NSM Type3 platform environmental commands
 */
enum nsm_platform_environmental_commands {
	NSM_GET_TEMPERATURE_READING = 0x00,
	NSM_READ_THERMAL_PARAMETER = 0x02,
	NSM_GET_POWER = 0x03,
	NSM_GET_MAX_OBSERVED_POWER = 0x04,
	NSM_GET_ENERGY_COUNT = 0x06,
	NSM_GET_VOLTAGE = 0x0F,
	NSM_GET_ALTITUDE_PRESSURE = 0x6A,
	NSM_GET_INVENTORY_INFORMATION = 0x0C,
	NSM_GET_DRIVER_INFO = 0x0E,
	NSM_GET_MIG_MODE = 0x4d,
	NSM_SET_CLOCK_LIMIT = 0x10,
	NSM_GET_CLOCK_LIMIT = 0x11,
	NSM_SET_LEAK_DETECTION_THRESHOLDS = 0x16,
	NSM_GET_LEAK_DETECTION_INFO = 0x17,
	NSM_GET_CURRENT_CLOCK_FREQUENCY = 0x0B,
	NSM_GET_PSTATE_INFORMATION = 0x42,
	NSM_GET_CLOCK_EVENT_REASON_CODES = 0x44,
	NSM_GET_ACCUMULATED_GPU_UTILIZATION_TIME = 0x46,
	NSM_GET_CURRENT_UTILIZATION = 0x47,
	NSM_SET_MIG_MODE = 0x4e,
	NSM_GET_ECC_MODE = 0x4f,
	NSM_GET_ECC_ERROR_COUNTS = 0x7d,
	NSM_GET_PROGRAMMABLE_EDPP_SCALING_FACTOR = 0x09,
	NSM_SET_PROGRAMMABLE_EDPP_SCALING_FACTOR = 0x0A,
	NSM_SET_ECC_MODE = 0x7c,
	NSM_GET_CLOCK_OUTPUT_ENABLE_STATE = 0x61,
	NSM_GET_MEMORY_CAPACITY_UTILIZATION = 0xAD,
	NSM_GET_ROW_REMAP_STATE_FLAGS = 0x7F,
	NSM_GET_ROW_REMAPPING_COUNTS = 0x7E,
	NSM_SET_POWER_LIMITS = 0x08,
	NSM_GET_POWER_LIMITS = 0x07,
	NSM_GET_SUPPORTED_GPM_METRICS = 0x48,
	NSM_QUERY_AGGREGATE_GPM_METRICS = 0x49,
	NSM_QUERY_PER_INSTANCE_GPM_METRICS = 0x4A,
	NSM_QUERY_PER_INSTANCE_GPM_METRICS_V2 = 0xAB,
	NSM_GET_VIOLATION_DURATION = 0x45,
	NSM_SET_SPI = 0x80,
	NSM_GET_SPI = 0x81,
	// Power Smoothing Opcodes
	NSM_PWR_SMOOTHING_TOGGLE_FEATURESTATE = 0x75,
	NSM_PWR_SMOOTHING_GET_FEATURE_INFO = 0x76,
	NSM_PWR_SMOOTHING_GET_HARDWARE_CIRCUITRY_LIFETIME_USAGE = 0x77,
	NSM_PWR_SMOOTHING_GET_PRESET_PROFILE_INFORMATION = 0x78,
	NSM_PWR_SMOOTHING_UPDATE_PRESET_PROFILE_PARAMETERS = 0x79,
	NSM_PWR_SMOOTHING_GET_CURRENT_PROFILE_INFORMATION = 0x7a,
	NSM_PWR_SMOOTHING_SET_ACTIVE_PRESET_PROFILE = 0x7b,
	NSM_PWR_SMOOTHING_QUERY_ADMIN_OVERRIDE = 0x71,
	NSM_PWR_SMOOTHING_SETUP_ADMIN_OVERRIDE = 0x72,
	NSM_PWR_SMOOTHING_APPLY_ADMIN_OVERRIDE = 0x73,
	NSM_PWR_SMOOTHING_TOGGLE_IMMEDIATE_RAMP_DOWN = 0x74,
	NSM_GET_ROW_REMAP_AVAILABILITY = 0xAC,
	// Workload Power Profile Opcode
	NSM_GET_WORKLOAD_POWER_PROFILE_INFO = 0xA3,
	NSM_GET_WORKLOAD_POWER_PROFILE_STATUS_INFO = 0xA4,
	NSM_ENABLE_WORKLOAD_POWER_PROFILE = 0xA5,
	NSM_DISABLE_WORKLOAD_POWER_PROFILE = 0xA6,
	NSM_PWR_SMOOTHING_GET_FEATURE_INFO_V2 = 0xA7,
	NSM_PWR_SMOOTHING_GET_CURRENT_PROFILE_INFORMATION_V2 = 0xA8,
	NSM_PWR_SMOOTHING_GET_PRESET_PROFILE_INFORMATION_V2 = 0xA9,
	NSM_PWR_SMOOTHING_QUERY_ADMIN_OVERRIDE_V2 = 0xAA
};

#ifdef ENABLE_GRACE_SPI_OPERATIONS
/** @brief NSM Set SPI Commands
 */
enum nsm_set_spi_command {
	NSM_CONFIGURE_SPI_TRANSACTION = 0x00,
	NSM_WRITE_SPI_DATA = 0x02
};

/** @brief NSM Set SPI Configure payload */
struct nsm_spi_configure_transaction {
	uint8_t command_byte;
	uint8_t unused;
	uint8_t bytes_to_write_lsb;
	uint8_t bytes_to_write_msb;
	uint8_t bytes_to_read_lsb;
	uint8_t bytes_to_read_msb;
	uint8_t mode;
	uint8_t target;
	uint8_t bus;
	uint8_t reserved;
	uint8_t turnaround_cycles;
	uint8_t command_bytes;
};

/** @brief NSM Get SPI Commands
 */
enum nsm_get_spi_command {
	NSM_GET_SPI_TRANSACTION_STATUS = 0x01,
	NSM_READ_SPI_DATA = 0x03
};

enum nsm_spi_command {
	NSM_SPI_STATUS_REG = 0x05,
	NSM_SPI_WRITE_ENABLE = 0x06,
	NSM_SPI_4_BYTE_ADDRESS_MODE = 0xb7,
	NSM_SPI_READ = 0x13,
	NSM_SPI_WRITE = 0x12,
	NSM_SPI_ERASE = 0xdc
};

enum nsm_spi_status { NSM_SPI_READY, NSM_SPI_BUSY, NSM_SPI_ERROR };
#endif

/** @brief NSM Type3 platform environmental events
 */
enum nsm_platform_environmental_events {
	NSM_RESET_REQUIRED_EVENT = 0x00,
	NSM_XID_EVENT = 0x01,
	NSM_CPER_EVENT = 0x02,
	NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT = 0x03
};

/** @brief Tags of the Enforced Power Limit Changed event records
 *
 *  Defined for this event ID only (Event ID and Tag together name the
 *  field); not the Power Limit ID of Get Power Limits.
 */
enum nsm_enforced_power_limit_tag {
	NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER = 0x00,
	NSM_ENFORCED_POWER_LIMIT_TAG_TOTAL_GPU_POWER = 0x01
};

/* Enforced Power Limit Changed event data: a Telemetry count (NvU16), then
 * that many aggregate sample records of the NSM Base Specification, each a
 * tag, a validity/length byte (V = 1, B = 0, Length = 2) and four data bytes
 * holding the enforced limit in milliwatts (NvU32), little-endian. */
#define NSM_ENFORCED_POWER_LIMIT_COUNT_LEN 2
#define NSM_ENFORCED_POWER_LIMIT_RECORD_DATA_LEN 4
#define NSM_ENFORCED_POWER_LIMIT_RECORD_LEN                                    \
	(2 + NSM_ENFORCED_POWER_LIMIT_RECORD_DATA_LEN)
/* Event Data Size is one byte: (255 - 2) / 6 records at most */
#define NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS 42
/* Event Data Size of an event carrying n records */
#define NSM_ENFORCED_POWER_LIMIT_CHANGED_DATA_LEN(n)                           \
	(NSM_ENFORCED_POWER_LIMIT_COUNT_LEN +                                  \
	 (n) * NSM_ENFORCED_POWER_LIMIT_RECORD_LEN)

/** @struct nsm_enforced_power_limit_record
 *
 *  One record of the Enforced Power Limit Changed event, decoded (host byte
 *  order; not a wire layout).
 */
struct nsm_enforced_power_limit_record {
	uint8_t tag;	   /* enum nsm_enforced_power_limit_tag, or unknown */
	bool valid;	   /* V bit of the record */
	uint32_t limit_mw; /* enforced power limit, milliwatts */
};

/** @brief Table 27 – CPEREvent class eventData header (not the UEFI CPER
 *         record header). Prepended to CPER payload before logging.
 */
struct nsm_cper_event_data_header {
	uint8_t format_version;
	uint8_t format_type;
	uint16_t event_data_length;
} __attribute__((packed));

enum nsm_mnnvlink_peer_type {
	NSM_PEER_TYPE_DIRECT = 0x00,
	NSM_PEER_TYPE_BRIDGE = 0x01
};

enum nsm_inventory_property_identifiers {
	BOARD_PART_NUMBER = 0,
	SERIAL_NUMBER = 1,
	MARKETING_NAME = 2,
	DEVICE_PART_NUMBER = 3,
	FRU_PART_NUMBER = 4,
	MEMORY_VENDOR = 5,
	MEMORY_PART_NUMBER = 6,
	MAXIMUM_MEMORY_CAPACITY = 7,
	BUILD_DATE = 8,
	FIRMWARE_VERSION = 9,
	DEVICE_GUID = 10,
	INFO_ROM_VERSION = 11,
	PRODUCT_LENGTH = 12,
	PRODUCT_WIDTH = 13,
	PRODUCT_HEIGHT = 14,
	RATED_DEVICE_POWER_LIMIT = 15,
	MINIMUM_DEVICE_POWER_LIMIT = 16,
	MAXIMUM_DEVICE_POWER_LIMIT = 17,
	MAXIMUM_MODULE_POWER_LIMIT = 18,
	MINIMUM_MODULE_POWER_LIMIT = 19,
	RATED_MODULE_POWER_LIMIT = 20,
	DEFAULT_BOOST_CLOCKS = 21,
	DEFAULT_BASE_CLOCKS = 22,
	MINIMUM_EDPP_SCALING_FACTOR = 24,
	MAXIMUM_EDPP_SCALING_FACTOR = 25,
	MINIMUM_GRAPHICS_CLOCK_LIMIT = 26,
	MAXIMUM_GRAPHICS_CLOCK_LIMIT = 27,
	MINIMUM_MEMORY_CLOCK_LIMIT = 28,
	MAXIMUM_MEMORY_CLOCK_LIMIT = 29,
	GPU_IBGUID = 30,
	CHASSIS_SERIAL_NUMBER = 31,
	TRAY_SLOT_NUMBER = 32,
	TRAY_SLOT_INDEX = 33,
	GPU_HOST_ID = 34,
	GPU_MODULE_ID = 35,
	GPU_NVLINK_PEER_TYPE = 36,
	ASSET_TAG = 37,
	RATED_GPU_BASE_POWER_LIMIT = 38,
	MINIMUM_GPU_BASE_POWER_LIMIT = 39,
	MAXIMUM_GPU_BASE_POWER_LIMIT = 40,
	PRODUCT_NAME = 41,
	FPGA_FIRMWARE_VERSION = 128,
	PCIERETIMER_0_EEPROM_VERSION = 144,
	PCIERETIMER_1_EEPROM_VERSION = 145,
	PCIERETIMER_2_EEPROM_VERSION = 146,
	PCIERETIMER_3_EEPROM_VERSION = 147,
	PCIERETIMER_4_EEPROM_VERSION = 148,
	PCIERETIMER_5_EEPROM_VERSION = 149,
	PCIERETIMER_6_EEPROM_VERSION = 150,
	PCIERETIMER_7_EEPROM_VERSION = 151
};

// Driver states as specified in your documentation.
typedef enum {
	DriverStateUnknown = 0,
	DriverNotLoaded = 1,
	DriverLoaded = 2
} DriverStateEnum;

enum nsm_clock_type { GRAPHICS_CLOCK = 0, MEMORY_CLOCK = 1 };

struct nsm_inventory_property_record {
	uint8_t property_id;
	uint8_t data_type : 4;
	uint8_t reserved : 4;
	uint16_t data_length;
	uint8_t data[1];
} __attribute__((packed));

struct nsm_pcie_clock_buffer_data {
	// 7:0 GPU PCIe clocks
	uint8_t clk_buf_gpu1 : 1;
	uint8_t clk_buf_gpu2 : 1;
	uint8_t clk_buf_gpu3 : 1;
	uint8_t clk_buf_gpu4 : 1;
	uint8_t clk_buf_gpu5 : 1;
	uint8_t clk_buf_gpu6 : 1;
	uint8_t clk_buf_gpu7 : 1;
	uint8_t clk_buf_gpu8 : 1;

	// 15:8 retimer PCIe clocks
	uint8_t clk_buf_retimer1 : 1;
	uint8_t clk_buf_retimer2 : 1;
	uint8_t clk_buf_retimer3 : 1;
	uint8_t clk_buf_retimer4 : 1;
	uint8_t clk_buf_retimer5 : 1;
	uint8_t clk_buf_retimer6 : 1;
	uint8_t clk_buf_retimer7 : 1;
	uint8_t clk_buf_retimer8 : 1;

	// 17:16 NVSwitch PCIe clocks
	uint8_t clk_buf_nvSwitch_1 : 1;
	uint8_t clk_buf_nvSwitch_2 : 1;
	// 21:18 Reserved
	uint8_t clk_buf_reserved18_21 : 4;
	// 22 NVLink Mgmt Nic
	uint8_t clk_buf_nvlinkMgmt_nic : 1;
	uint8_t clk_buf_reserved23 : 1;

	// 31:23 reserved
	uint8_t clk_buf_reserved24_31;
} __attribute__((packed));

struct nsm_nvhs_clock_buffer_data {
	// 7:0 SXM NVHS
	uint8_t clk_buf_sxm_nvhs1 : 1;
	uint8_t clk_buf_sxm_nvhs2 : 1;
	uint8_t clk_buf_sxm_nvhs3 : 1;
	uint8_t clk_buf_sxm_nvhs4 : 1;
	uint8_t clk_buf_sxm_nvhs5 : 1;
	uint8_t clk_buf_sxm_nvhs6 : 1;
	uint8_t clk_buf_sxm_nvhs7 : 1;
	uint8_t clk_buf_sxm_nvhs8 : 1;

	// 11:8 NVSwitch NVHS
	uint8_t clk_buf_nvSwitch_nvhs1 : 1;
	uint8_t clk_buf_nvSwitch_nvhs2 : 1;
	uint8_t clk_buf_nvSwitch_nvhs3 : 1;
	uint8_t clk_buf_nvSwitch_nvhs4 : 1;
	// 31:12 reserved
	uint8_t clk_buf_reserved12_15 : 4;

	uint8_t clk_buf_reserved16_23;
	uint8_t clk_buf_reserved24_31;
} __attribute__((packed));

struct nsm_iblink_clock_buffer_data {
	// 1:0 NVSwitch IBlink clocks
	uint8_t clk_buf_nvSwitch_1 : 1;
	uint8_t clk_buf_nvSwitch_2 : 1;
	// Bit 2 NVLink Mgmt Nic Iblink
	uint8_t clk_buf_nvlinkMgmt_nic : 1;
	// Bits 31:3 reserved
	uint8_t clk_buf_reserved4_7 : 5;

	uint8_t clk_buf_reserved8_15;
	uint8_t clk_buf_reserved16_23;
	uint8_t clk_buf_reserved24_31;
} __attribute__((packed));

#ifdef ENABLE_GRACE_SPI_OPERATIONS
/** @struct nsm_send_spi_command_req
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_send_spi_command_req {
	struct nsm_common_req hdr;
	uint8_t nsm_spi_command;
	uint8_t spi_data_select;
	uint8_t spi_command;
} __attribute__((packed));

/** @struct nsm_send_spi_command_resp
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_send_spi_command_resp {
	struct nsm_common_resp hdr;
} __attribute__((packed));

/** @struct nsm_send_spi_transaction_req
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_send_spi_transaction_req {
	struct nsm_common_req hdr;
	uint8_t command_byte;
	uint8_t unused;
	uint8_t bytes_to_write_lsb;
	uint8_t bytes_to_write_msb;
	uint8_t bytes_to_read_lsb;
	uint8_t bytes_to_read_msb;
	uint8_t mode;
	uint8_t target;
	uint8_t bus;
	uint8_t reserved;
	uint8_t turnaround_cycles;
	uint8_t command_bytes;
} __attribute__((packed));

/** @struct nsm_send_spi_transaction_resp
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_send_spi_transaction_resp {
	struct nsm_common_resp hdr;
} __attribute__((packed));

/** @struct nsm_send_spi_read_set_addr_req
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_send_spi_operation_req {
	struct nsm_common_req hdr;
	uint8_t command_byte;
	uint8_t block;
	uint8_t spi_command;
	uint8_t addr_byte_3;
	uint8_t addr_byte_2;
	uint8_t addr_byte_1;
	uint8_t addr_byte_0;
} __attribute__((packed));

/** @struct nsm_send_spi_read_set_addr_resp
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_send_spi_operation_resp {
	struct nsm_common_resp hdr;
} __attribute__((packed));

/** @struct nsm_send_spi_read_set_addr_resp
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_read_spi_status_req {
	struct nsm_common_req hdr;
	uint8_t nsm_spi_command;
} __attribute__((packed));

/** @struct nsm_send_spi_read_set_addr_resp
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_read_spi_status_resp {
	struct nsm_common_resp hdr;
	uint8_t spi_status;
	uint16_t target_availability;
	uint16_t bus_availability;
} __attribute__((packed));

/** @struct nsm_read_spi_byte_req
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_read_spi_block_req {
	struct nsm_common_req hdr;
	uint8_t nsm_spi_command;
	uint8_t spi_data_select;
} __attribute__((packed));

/** @struct nsm_read_spi_byte_resp
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_read_spi_block_resp {
	struct nsm_common_resp hdr;
	uint8_t data[30];
} __attribute__((packed));

/** @struct nsm_read_spi_byte_resp
 *
 *  Structure representing NSM send spi command.
 */
struct nsm_read_spi_last_block_resp {
	struct nsm_common_resp hdr;
	uint8_t data[16];
} __attribute__((packed));
#endif

/** @struct nsm_get_driver_info_resp
 *
 *  Structure representing NSM get Driver Information response.
 */
struct nsm_get_driver_info_resp {
	struct nsm_common_resp hdr;
	enum8 driver_state;
	uint8_t driver_version[1];
} __attribute__((packed));

/** @struct nsm_get_pstate_resp
 *
 *  Structure representing NSM get P-state information response.
 */
struct nsm_get_pstate_resp {
	struct nsm_common_resp hdr;
	uint32_t pstate;
} __attribute__((packed));

/** @struct nsm_get_inventory_information_req
 *
 *  Structure representing NSM get inventory information request.
 */
struct nsm_get_inventory_information_req {
	struct nsm_common_req hdr;
	uint8_t property_identifier;
} __attribute__((packed));

/** @struct nsm_get_inventory_information_resp
 *
 *  Structure representing NSM get inventory information response.
 */
struct nsm_get_inventory_information_resp {
	struct nsm_common_resp hdr;
	uint8_t inventory_information[1];
} __attribute__((packed));

/** @struct nsm_get_numeric_sensor_reading_req
 *
 *  Structure representing NSM request to get reading of certain numeric
 * sensors.
 */
struct nsm_get_numeric_sensor_reading_req {
	struct nsm_common_req hdr;
	uint8_t sensor_id;
} __attribute__((packed));

/** @struct nsm_get_numeric_sensor_reading_uint32_resp
 *
 *  Structure representing NSM response to get reading of certain numeric
 * sensors.
 */
struct nsm_get_numeric_sensor_reading_uint32_resp {
	struct nsm_common_resp hdr;
	uint32_t reading;
} __attribute__((packed));

/** @struct nsm_get_temperature_reading_req
 *
 *  Structure representing NSM get temperature reading request.
 */
typedef struct nsm_get_numeric_sensor_reading_req
    nsm_get_temperature_reading_req;

/** @struct nsm_get_temperature_reading_resp
 *
 *  Structure representing NSM get temperature reading response.
 */
struct nsm_get_temperature_reading_resp {
	struct nsm_common_resp hdr;
	int32_t reading;
} __attribute__((packed));

/** @struct nsm_read_thermal_parameter_req
 *
 *  Structure representing NSM read thermal parameter request.
 */
struct nsm_read_thermal_parameter_req {
	struct nsm_common_req hdr;
	uint8_t parameter_id;
} __attribute__((packed));

/** @struct nsm_read_thermal_parameter_resp
 *
 *  Structure representing NSM get temperature reading response.
 */
struct nsm_read_thermal_parameter_resp {
	struct nsm_common_resp hdr;
	int32_t threshold;
} __attribute__((packed));

/** @struct nsm_get_current_power_draw_req
 *
 *  Structure representing NSM get current power draw request.
 */
struct nsm_get_current_power_draw_req {
	struct nsm_common_req hdr;
	uint8_t sensor_id;
	uint8_t averaging_interval;
} __attribute__((packed));

/** @struct nsm_get_current_power_draw_resp
 *
 *  Structure representing NSM get current power draw response.
 */
typedef struct nsm_get_numeric_sensor_reading_uint32_resp
    nsm_get_current_power_draw_resp;

/** @struct nsm_get_max_observed_power_req
 *
 *  Structure representing NSM get max observed power request.
 */
typedef struct nsm_get_current_power_draw_req nsm_get_max_observed_power_req;

/** @struct nsm_get_max_observed_power_req
 *
 *  Structure representing NSM get max observed power response.
 */
typedef struct nsm_get_numeric_sensor_reading_uint32_resp
    nsm_get_max_observed_power_resp;

/** @struct nsm_get_current_energy_count_req
 *
 *  Structure representing NSM get current energy count request.
 */
typedef struct nsm_get_numeric_sensor_reading_req
    nsm_get_current_energy_count_req;

/** @struct nsm_get_current_energy_count_resp
 *
 *  Structure representing NSM get current energy count response.
 */
struct nsm_get_current_energy_count_resp {
	struct nsm_common_resp hdr;
	uint64_t reading;
} __attribute__((packed));

/** @struct nsm_get_voltage_req
 *
 *  Structure representing NSM get voltage request.
 */
typedef struct nsm_get_numeric_sensor_reading_req nsm_get_voltage_req;

/** @struct nsm_get_voltage_resp
 *
 *  Structure representing NSM get voltage response.
 */
typedef struct nsm_get_numeric_sensor_reading_uint32_resp nsm_get_voltage_resp;

/** @struct nsm_get_altitude_pressure_resp
 *
 *  Structure representing NSM get altitude pressure response.
 */
typedef struct nsm_get_numeric_sensor_reading_uint32_resp
    nsm_get_altitude_pressure_resp;

/** @struct nsm_aggregate_resp
 *
 *  Structure representing NSM aggregator variant response.
 */
struct nsm_aggregate_resp {
	uint8_t command;
	uint8_t completion_code;
	uint16_t telemetry_count;
} __attribute__((packed));

/** @struct nsm_aggregate_resp_sample
 *
 *  Structure representing NSM telemetry sample of aggregator variant response.
 *  Metadata byte layout: len_encoding(bit7), reserved(bits6-4),
 * length(bits3-1), valid(bit0). When len_encoding=0 (compact encoding): data
 * size = 1 << length (power-of-2). When len_encoding=1 (byte length encoding):
 * data size = length (actual byte count).
 */
struct nsm_aggregate_resp_sample {
	uint8_t tag;
	uint8_t valid : 1;
	uint8_t length : 3;
	uint8_t reserved : 3;
	uint8_t len_encoding : 1;
	uint8_t data[1];
} __attribute__((packed));

/** @struct nsm_aggregate_paginated_req_prefix
 *
 * Sequence Token prefix prepended to paginated aggregate command payloads.
 * seq_token = 0x00000000 for the initial request;
 * echo the value from tag 0xFD of the previous response for continuations.
 */
struct nsm_aggregate_paginated_req_prefix {
	uint32_t sequence_token; /* little-endian, opaque page handle */
} __attribute__((packed));

/** @struct nsm_sequence_token_record
 *
 * Data field of the Sequence Token Record (tag 0xFD).
 * Tag = 0xFD, B = 0, Length = 2 (data size = 2^2 = 4 bytes), Valid = 1.
 * next_sequence_token != 0 means additional pages remain.
 * next_sequence_token == 0 means this is the final page.
 */
struct nsm_sequence_token_record {
	uint32_t next_sequence_token; /* little-endian */
} __attribute__((packed));

struct nsm_clock_limit {
	uint32_t requested_limit_min;
	uint32_t requested_limit_max;
	uint32_t present_limit_min;
	uint32_t present_limit_max;
} __attribute__((packed));

/** @struct nsm_get_clock_output_enabled_state_req
 *
 *  Structure representing NSM get clock output enabled state request.
 */
struct nsm_get_clock_output_enabled_state_req {
	struct nsm_common_req hdr;
	uint8_t index;
} __attribute__((packed));

/** @struct nsm_get_clock_output_enabled_state_resp
 *
 *  Structure representing NSM get clock output enabled state response.
 */
struct nsm_get_clock_output_enabled_state_resp {
	struct nsm_common_resp hdr;
	uint32_t clk_buf_data;
} __attribute__((packed));

/** @struct nsm_get_clock_limit_req
 *
 *  Structure representing NSM get clock limit request.
 */
struct nsm_get_clock_limit_req {
	struct nsm_common_req hdr;
	uint8_t clock_id;
} __attribute__((packed));

/** @struct nsm_get_clock_limit_resp
 *
 *  Structure representing NSM get clock limit response.
 */
struct nsm_get_clock_limit_resp {
	struct nsm_common_resp hdr;
	struct nsm_clock_limit clock_limit;
} __attribute__((packed));

/** @struct nsm_get_curr_clock_freq_req
 *
 *  Structure representing NSM get curr clock freq request.
 */
struct nsm_get_curr_clock_freq_req {
	struct nsm_common_req hdr;
	uint8_t clock_id;
} __attribute__((packed));

/** @struct nsm_get_curr_clock_freq_resp
 *
 *  Structure representing NSM get current clock freq response.
 */
struct nsm_get_curr_clock_freq_resp {
	struct nsm_common_resp hdr;
	uint32_t clockFreq;
} __attribute__((packed));

/** @struct nsm_memory_capacity_utilization
 *
 *  Structure representing Memory Capacity Utilization.
 */
struct nsm_memory_capacity_utilization {
	uint32_t reserved_memory;
	uint32_t used_memory;
} __attribute__((packed));

/** @struct nsm_get_memory_capacity_util_resp
 *
 *  Structure representing Get Memory Capacity Utilization response.
 */
struct nsm_get_memory_capacity_util_resp {
	struct nsm_common_resp hdr;
	struct nsm_memory_capacity_utilization data;
} __attribute__((packed));

/** @struct nsm_get_current_clock_event_reason_code_resp
 *
 *  Structure representing Get Current Clock Event Reason Code response.
 */
struct nsm_get_current_clock_event_reason_code_resp {
	struct nsm_common_resp hdr;
	bitfield32_t flags;
} __attribute__((packed));

/** @struct nsm_get_accum_GPU_util_time_resp
 *
 *  Structure representing Get Accumulated GPU Utilization time response.
 */
struct nsm_get_accum_GPU_util_time_resp {
	struct nsm_common_resp hdr;
	uint32_t context_util_time;
	uint32_t SM_util_time;
} __attribute__((packed));

struct nsm_get_current_utilization_data {
	uint32_t gpu_utilization;
	uint32_t memory_utilization;
} __attribute__((packed));

/** @struct nsm_get_current_utilization
 *
 *  Structure representing Get Current Utilization response.
 */
struct nsm_get_current_utilization_resp {
	struct nsm_common_resp hdr;
	struct nsm_get_current_utilization_data data;
} __attribute__((packed));

/** @struct nsm_xid_event_payload
 *
 *  Structure representing payload of NSM xid event
 */
struct nsm_xid_event_payload {
	uint8_t flag;
	uint8_t reserved[3];
	uint32_t reason;
	uint32_t sequence_number;
	uint64_t timestamp;
} __attribute__((packed));

/** @struct nsm_get_supported_gpm_metrics_req
 *
 *  Structure representing Get Supported GPM Metrics request.
 */
struct nsm_get_supported_gpm_metrics_req {
	struct nsm_common_req hdr;
	uint8_t metric_type;
} __attribute__((packed));

/** @struct nsm_get_supported_gpm_metrics_resp
 *
 *  Structure representing Get Supported GPM Metrics response.
 */
struct nsm_get_supported_gpm_metrics_resp {
	struct nsm_common_resp hdr;
	uint16_t mask_size;
	uint16_t max_metrics_per_command;
	uint8_t supported_metrics_bitmask[1];
} __attribute__((packed));

/** @struct nsm_query_aggregate_gpm_metrics_req
 *
 *  Structure representing Query Aggregate GPM Metrics request.
 */
struct nsm_query_aggregate_gpm_metrics_req {
	struct nsm_common_req hdr;
	uint8_t retrieval_source;
	uint8_t gpu_instance;
	uint8_t compute_instance;
	uint8_t metrics_bitfield[1];
} __attribute__((packed));

/** @struct nsm_query_per_instance_gpm_metrics_req
 *
 *  Structure representing Query Per-instance GPM Metrics request.
 */
struct nsm_query_per_instance_gpm_metrics_req {
	struct nsm_common_req hdr;
	uint8_t retrieval_source;
	uint8_t gpu_instance;
	uint8_t compute_instance;
	uint8_t metric_id;
	uint32_t instance_bitmask;
} __attribute__((packed));

/** @struct nsm_query_per_instance_gpm_metrics_v2_req
 *
 *  Structure representing Query Per-instance GPM Metrics request v2.
 */
struct nsm_query_per_instance_gpm_metrics_v2_req {
	struct nsm_common_req hdr;
	uint8_t retrieval_source;
	uint8_t gpu_instance;
	uint8_t compute_instance;
	uint8_t metric_id;
	bitfield8_t instance_bitmask[1];
} __attribute__((packed));

struct nsm_violation_duration {
	bitfield64_t supported_counter;
	uint64_t hw_violation_duration;
	uint64_t global_sw_violation_duration;
	uint64_t power_violation_duration;
	uint64_t thermal_violation_duration;
	uint64_t counter4;
	uint64_t counter5;
	uint64_t counter6;
	uint64_t counter7;
} __attribute__((packed));

struct nsm_get_violation_duration_resp {
	struct nsm_common_resp hdr;
	struct nsm_violation_duration data;
} __attribute__((packed));

/** @struct nsm_pwr_smoothing_featureinfo_data
 * Bit	Description
 * 0	    Power Smoothing feature is supported.
 * 1  	Power Smoothing feature is enabled.
 * 2   	Immediate ramp down is enabled.
 * 3:31	Reserved
 */
struct nsm_pwr_smoothing_featureinfo_data {
	uint32_t feature_flag;
	uint32_t currentTmpSetting;
	uint32_t currentTmpFloorSetting;
	uint16_t maxTmpFloorSettingInPercent;
	uint16_t minTmpFloorSettingInPercent;
} __attribute__((packed));

/** @struct nsm_get_power_smoothing_feat_resp
 *  Structure representing NSM get Power Smoothing Feature response.
 */
struct nsm_get_power_smoothing_feat_resp {
	struct nsm_common_resp hdr;
	struct nsm_pwr_smoothing_featureinfo_data data;
} __attribute__((packed));

/** @struct nsm_row_remap_availability
 *
 *  Structure representing Row Remapping Availability.
 */
struct nsm_row_remap_availability {
	uint16_t no_remapping;
	uint16_t low_remapping;
	uint16_t partial_remapping;
	uint16_t high_remapping;
	uint16_t max_remapping;
} __attribute__((packed));

/** @struct nsm_get_row_remap_availability_resp
 *
 *  Structure representing NSM get row remap availability response.
 */
struct nsm_get_row_remap_availability_resp {
	struct nsm_common_resp hdr;
	struct nsm_row_remap_availability data;
} __attribute__((packed));
/** @enum nsm_leak_state
 *
 *  Enum representing the state of leak detection sensor.
 */
enum nsm_leak_state {
	NSM_LEAK_STATE_NOMINAL_READING = 0,
	NSM_LEAK_STATE_LEAK = 1,
	NSM_LEAK_STATE_SENSOR_SHORT = 2,
	NSM_LEAK_STATE_SENSOR_OPEN = 3
};

/** @enum nsm_leak_threshold_level
 *
 *  Enum representing the level of leak detection threshold.
 */
enum nsm_leak_threshold_level {
	NSM_LEAK_THRESHOLD_LEVEL_MIN_LEAK = 0,
	NSM_LEAK_THRESHOLD_LEVEL_MAX_LEAK = 1,
	NSM_LEAK_THRESHOLD_LEVEL_MAX_NORMAL = 2
};
/** @struct nsm_get_leak_detection_info_req
 *
 *  Structure representing NSM get leak detection info request.
 */
struct nsm_get_leak_detection_info_req {
	struct nsm_common_req hdr;
} __attribute__((packed));

/** @struct nsm_leak_detection_sensors_data
 *
 *  Structure representing NSM leak detection sensors data.
 */
struct nsm_leak_detection_sensors_data {
	uint8_t sensor_id;
	uint8_t leak_state;
	uint16_t adc_reading;
	uint16_t thresholds[1];
} __attribute__((packed));

/** @struct nsm_get_leak_detection_info_resp
 *
 *  Structure representing NSM get leak detection info response.
 */
struct nsm_get_leak_detection_info_resp {
	struct nsm_common_resp hdr;
	uint8_t number_of_sensors;
	uint8_t number_of_threshold_levels;
	uint8_t sensors_data[1];
} __attribute__((packed));

/** @struct nsm_leak_detection_thresholds_data
 *
 *  Structure representing NSM leak detection thresholds data.
 */
struct nsm_leak_detection_thresholds_data {
	uint8_t sensor_id;
	uint8_t reserved;
	uint16_t thresholds[1];
} __attribute__((packed));

/** @struct nsm_set_leak_detection_thresholds_req
 *
 *  Structure representing NSM set leak detection thresholds request.
 */
struct nsm_set_leak_detection_thresholds_req {
	struct nsm_common_req hdr;
	uint8_t number_of_sensors;
	uint8_t number_of_threshold_levels;
	uint8_t thresholds_data[1];
} __attribute__((packed));

/** @struct nsm_set_leak_detection_thresholds_resp
 *
 *  Structure representing NSM set leak detection thresholds response.
 */
struct nsm_set_leak_detection_thresholds_resp {
	struct nsm_common_resp hdr;
} __attribute__((packed));

/** @brief Encode a Get Leak Detection Info request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_leak_detection_info_req(uint8_t instance_id,
				       struct nsm_msg *msg);

/** @brief Decode a Get Leak Detection Info request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_leak_detection_info_req(const struct nsm_msg *msg,
				       size_t msg_len);

/** @brief Encode a Get Leak Detection Info response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] number_of_sensors - Number of leak detection sensors
 *  @param[in] number_of_threshold_levels - Number of threshold levels per
 * sensor
 *  @param[in] sensors_data - Pointer to sensors data array
 *  @param[in] sensors_data_len - Length of sensors data in bytes
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_leak_detection_info_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    uint8_t number_of_sensors, uint8_t number_of_threshold_levels,
    uint8_t *sensors_data, size_t sensors_data_len, struct nsm_msg *msg);

/** @brief Decode a Get Leak Detection Info response message
 *
 *  @param[in] msg - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Pointer to response message completion code
 *  @param[out] reason_code - Pointer to reason code
 *  @param[out] number_of_sensors - Pointer to number of leak detection sensors
 *  @param[out] number_of_threshold_levels - Pointer to number of threshold
 * levels
 *  @param[out] sensors_data - Buffer to store decoded sensor data
 *  @param[out] sensors_data_len - On input, size of buffer; on output, bytes
 * written
 *  @return nsm_completion_codes
 */
int decode_get_leak_detection_info_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code,
					uint8_t *number_of_sensors,
					uint8_t *number_of_threshold_levels,
					uint8_t *sensors_data,
					size_t *sensors_data_len);

/** @brief Encode a Set Leak Detection Thresholds request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] number_of_sensors - Number of sensors
 *  @param[in] number_of_threshold_levels - Number of threshold levels
 *  @param[in] thresholds_data - Pointer to thresholds data array
 *  @param[in] thresholds_data_len - Length of thresholds data in bytes
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_leak_detection_thresholds_req(uint8_t instance_id,
					     uint8_t number_of_sensors,
					     uint8_t number_of_threshold_levels,
					     uint8_t *thresholds_data,
					     size_t thresholds_data_len,
					     struct nsm_msg *msg);

/** @brief Decode a Set Leak Detection Thresholds request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] number_of_sensors - Pointer to number of sensors
 *  @param[out] number_of_threshold_levels - Pointer to number of threshold
 * levels
 *  @param[out] thresholds_data - Buffer to store decoded thresholds data
 *  @param[out] thresholds_data_len - On input, size of buffer; on output, bytes
 * written
 *  @return nsm_completion_codes
 */
int decode_set_leak_detection_thresholds_req(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *number_of_sensors,
    uint8_t *number_of_threshold_levels, uint8_t *thresholds_data,
    size_t *thresholds_data_len);

/** @brief Encode a Set Leak Detection Thresholds response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_leak_detection_thresholds_resp(uint8_t instance_id, uint8_t cc,
					      uint16_t reason_code,
					      struct nsm_msg *msg);

/** @brief Decode a Set Leak Detection Thresholds response message
 *
 *  @param[in] msg - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Pointer to response message completion code
 *  @param[out] reason_code - Pointer to reason code
 *  @return nsm_completion_codes
 */
int decode_set_leak_detection_thresholds_resp(const struct nsm_msg *msg,
					      size_t msg_len, uint8_t *cc,
					      uint16_t *reason_code);

#ifdef ENABLE_GRACE_SPI_OPERATIONS
/** @brief Encode a spi command request
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] command - SPI command
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_send_spi_command_req(uint8_t instance_id, struct nsm_msg *msg,
				enum nsm_spi_command command);

/** @brief Decode a send spi command response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int decode_send_spi_command_resp(const struct nsm_msg *msg, size_t msg_len,
				 uint8_t *cc, uint16_t *reason_code);

/** @brief Encode a spi transaction request
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_send_spi_transaction_req(uint8_t instance_id, struct nsm_msg *msg,
				    uint16_t write_bytes, uint16_t read_bytes);

/** @brief Decode a send spi command response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int decode_send_spi_transaction_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code);

/** @brief Encode a spi set operation request
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] spi_address
 *  @param[in] operation
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_send_spi_operation_req(uint8_t instance_id, struct nsm_msg *msg,
				  uint32_t address,
				  enum nsm_spi_command command);

/** @brief Decode a read spi command response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int decode_send_spi_operation_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code);

/** @brief Encode a spi read status register request
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_read_spi_status_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode a read spi status register response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int decode_read_spi_status_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *reason_code,
				enum nsm_spi_status *spiStatus);

/** @brief Encode a spi read request
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_read_spi_block_req(uint8_t instance_id, struct nsm_msg *msg,
			      uint8_t block);

/** @brief Decode a read spi command response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */

int decode_read_spi_last_block_resp(const struct nsm_msg *msg, size_t msg_len,
				    uint8_t *cc, uint16_t *reason_code,
				    uint8_t *data, uint8_t data_size);
/** @brief Decode a read spi command response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int decode_read_spi_block_resp(const struct nsm_msg *msg, size_t msg_len,
			       uint8_t *cc, uint16_t *reason_code,
			       uint8_t *data, uint8_t data_size);
#endif

/** @brief Encode a platform env metric request that doesnt have any request
 * payload
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_platform_env_command_no_payload_req(
    uint8_t instance_id, struct nsm_msg *msg,
    enum nsm_platform_environmental_commands command);

/** @brief Encode a platform env metric request that doesnt have any request
 * payload
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int decode_get_platform_env_command_no_payload_req(
    const struct nsm_msg *msg, size_t msg_len,
    __attribute__((unused)) enum nsm_platform_environmental_commands command);

/** @brief Encode a Get Driver Information request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_driver_info_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode a Get Driver Information request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_driver_info_req(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode a Get Driver Information response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data_size - data size
 *  @param[in] driver_info_data - driver related info
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_driver_info_resp(uint8_t instance_id, uint8_t cc,
				uint16_t reason_code, const uint16_t data_size,
				const uint8_t *driver_info_data,
				struct nsm_msg *msg);

/** @brief Decode a Get Driver Information response message
 *
 *  @param[in] msg - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] driver_state - State of the driver
 *  @param[out] driver_version - Version of the driver
 *  @return nsm_completion_codes
 */
int decode_get_driver_info_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *reason_code,
				enum8 *driver_state, char *driver_version);

/** @brief Encode a Get P-State Information request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_pstate_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode a Get P-State Information request message
 *
 *  Server-side counterpart of encode_get_pstate_req. Used by
 *  mockupResponder and any firmware-side simulator that accepts
 *  Cmd 0x42 requests from the BMC.
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_pstate_req(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode a Get P-State Information response message
 *
 *  Server-side counterpart of decode_get_pstate_resp. Used by
 *  mockupResponder and any firmware-side simulator that answers
 *  Cmd 0x42 requests from the BMC.
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - Completion code
 *  @param[in] reason_code - NSM reason code (ignored when cc == NSM_SUCCESS)
 *  @param[in] pstate - P-state number (host byte order); written to the
 *              response payload only when cc == NSM_SUCCESS
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_pstate_resp(uint8_t instance_id, uint8_t cc,
			   uint16_t reason_code, uint32_t pstate,
			   struct nsm_msg *msg);

/** @brief Decode a Get P-State Information response message
 *
 *  @param[in] msg - Response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Completion code
 *  @param[out] reason_code - Reason code
 *  @param[out] pstate - P-state number (host byte order), valid only when
 *              the return value and cc indicate success
 *  @return nsm_completion_codes
 */
int decode_get_pstate_resp(const struct nsm_msg *msg, size_t msg_len,
			   uint8_t *cc, uint16_t *reason_code,
			   uint32_t *pstate);

/** @struct nsm_get_MIG_reading_resp
 *
 *  Structure representing NSM get MIG Mode response.
 */
struct nsm_get_MIG_mode_resp {
	struct nsm_common_resp hdr;
	bitfield8_t flags;
} __attribute__((packed));

/** @struct nsm_set_mig_mode_req
 *
 *  Structure representing NSM set mig mode request.
 */
struct nsm_set_MIG_mode_req {
	struct nsm_common_req hdr;
	uint8_t requested_mode;
} __attribute__((packed));

/** @struct nsm_get_ECC_mode_resp
 *
 *  Structure representing NSM get ECC Mode response.
 */
struct nsm_get_ECC_mode_resp {
	struct nsm_common_resp hdr;
	bitfield8_t flags;
} __attribute__((packed));

/** @struct nsm_set_ECC_mode_req
 *
 *  Structure representing NSM set ECC mode request.
 */
struct nsm_set_ECC_mode_req {
	struct nsm_common_req hdr;
	uint8_t requested_mode;
} __attribute__((packed));

/** @struct nsm_ECC_error_counts
 *
 *  Structure representing NSM ECC error counts.
 */
struct nsm_ECC_error_counts {
	bitfield16_t flags;
	uint32_t sram_corrected;
	uint32_t sram_uncorrected_secded;
	uint32_t sram_uncorrected_parity;
	uint32_t dram_corrected;
	uint32_t dram_uncorrected;
} __attribute__((packed));

/** @struct nsm_get_ECC_error_counts_resp
 *
 *  Structure representing NSM get ECC error counts response.
 */
struct nsm_get_ECC_error_counts_resp {
	struct nsm_common_resp hdr;
	struct nsm_ECC_error_counts errorCounts;
} __attribute__((packed));

/** @struct nsm_EDPp_scaling_factors
 *
 *  Structure representing All the Programmable EDPp scaling factor.
 */
struct nsm_EDPp_scaling_factors {
	uint8_t persistent_scaling_factor;
	uint8_t oneshot_scaling_factor;
	uint8_t enforced_scaling_factor;
} __attribute__((packed));

/** @struct nsm_get_programmable_EDPp_scaling_factor_resp
 *
 *  Structure representing Get Programmable EDPp Scaling Factor response.
 */
struct nsm_get_programmable_EDPp_scaling_factor_resp {
	struct nsm_common_resp hdr;
	struct nsm_EDPp_scaling_factors scaling_factors;
} __attribute__((packed));

/** @struct nsm_set_programmable_EDPp_scaling_factor_req
 *
 *  Structure representing Set Programmable EDPp Scaling Factor request.
 */
struct nsm_set_programmable_EDPp_scaling_factor_req {
	struct nsm_common_req hdr;
	uint8_t action;
	uint8_t persistence;
	uint8_t scaling_factor;
} __attribute__((packed));

/** @struct nsm_set_clock_limit_req
 *
 *  Structure representing NSM set clock limit request.
 */
struct nsm_set_clock_limit_req {
	struct nsm_common_req hdr;
	uint8_t clock_id;
	uint8_t flags;
	uint32_t limit_min;
	uint32_t limit_max;
} __attribute__((packed));

/** @struct nsm_get_row_remap_state_resp
 *
 *  Structure representing NSM get row remap state response.
 */
struct nsm_get_row_remap_state_resp {
	struct nsm_common_resp hdr;
	bitfield8_t flags;
} __attribute__((packed));

/** @struct nsm_get_row_remapping_counts_resp
 *
 *  Structure representing Get Row Remapping counts response.
 */
struct nsm_get_row_remapping_counts_resp {
	struct nsm_common_resp hdr;
	uint32_t correctable_error;
	uint32_t uncorrectable_error;
} __attribute__((packed));

/** @struct nsm_get_power_limit_req
 *
 *  Structure representing NSM Get Power limits request.
 */
struct nsm_get_power_limit_req {
	struct nsm_common_req hdr;
	uint32_t id;
} __attribute__((packed));

/** @struct nsm_get_power_limit_resp
 *
 *  Structure representing NSM Get Power limits request.
 */
struct nsm_get_power_limit_resp {
	struct nsm_common_resp hdr;
	uint32_t requested_persistent_limit;
	uint32_t requested_oneshot_limit;
	uint32_t enforced_limit;
} __attribute__((packed));

/**
 @brief Power Limit Id
*/
enum power_limit_id {
	DEVICE = 0,
	MODULE = 1,
	SWITCH = 2,
};
/** @brief Operation to be performed on power limits
 */
enum power_limit_action { NEW_LIMIT = 0, DEFAULT_LIMIT = 1 };

enum edpp_scaling_factor_action {
	NEW_SCALING_FACTOR = 0,
	RESET_TO_DEFAULT = 1
};

/**
 @brief Lifetime of power limit
*/
enum power_limit_persistence { ONE_SHOT = 0, PERSISTENT = 1 };
/** @struct nsm_set_power_limit_req
 *
 *  Structure representing NSM set Power limits request.
 */
struct nsm_set_power_limit_req {
	struct nsm_common_req hdr;
	uint32_t id;
	uint8_t action;
	uint8_t persistance;
	uint32_t power_limit;
} __attribute__((packed));

/** @struct nsm_hardwarecircuitry_data
 * 32 bit NvUFXP8_24 representing Get Hardware Circuitry Lifetime Usage data
 */
struct nsm_hardwarecircuitry_data {
	uint32_t reading;
} __attribute__((packed));

/** @struct nsm_hardwareciruitry_resp
 *  Structure representing NSM Get Hardware Circuitry Lifetime Usage Response
 */
struct nsm_hardwareciruitry_resp {
	struct nsm_common_resp hdr;
	struct nsm_hardwarecircuitry_data data;
} __attribute__((packed));

/** @struct
 *
 *  Structure representing admin override mask
 */
typedef union {
	uint8_t byte;
	struct {
		uint8_t tmp_floor_override : 1;
		uint8_t rampup_rate_override : 1;
		uint8_t rampdown_rate_override : 1;
		uint8_t hysteresis_value_override : 1;
		uint8_t unused : 4;
	} __attribute__((packed)) bits;
} nsm_currentprofile_admin_override_mask;

struct nsm_get_current_profile_data {
	uint8_t current_active_profile_id;
	nsm_currentprofile_admin_override_mask admin_override_mask;
	uint16_t current_percent_tmp_floor;
	uint32_t current_rampup_rate_in_miliwatts_per_second;
	uint32_t current_rampdown_rate_in_miliwatts_per_second;
	uint32_t current_rampdown_hysteresis_value_in_milisec;
} __attribute__((packed));

/** @struct nsm_get_current_profile_info_req
 *
 *  Structure representing NSM get current profile info request.
 */
struct nsm_get_current_profile_info_req {
	struct nsm_common_req hdr;
} __attribute__((packed));

/** @struct nsm_get_current_profile_info_resp
 *
 *  Structure representing NSM get current profile info response.
 */
struct nsm_get_current_profile_info_resp {
	struct nsm_common_resp hdr;
	struct nsm_get_current_profile_data data;
} __attribute__((packed));

/** @struct nsm_query_admin_override_data
 *
 *  Structure representing NSM query admin override data cached in SW
 * controller state.
 */
struct nsm_admin_override_data {
	uint16_t admin_override_percent_tmp_floor;
	uint16_t reserved;
	uint32_t admin_override_ramup_rate_in_miliwatts_per_second;
	uint32_t admin_override_rampdown_rate_in_miliwatts_per_second;
	uint32_t admin_override_rampdown_hysteresis_value_in_milisec;
} __attribute__((packed));

/** @struct nsm_query_admin_override_resp
 *
 *  Structure representing NSM query admin override response.
 */
struct nsm_query_admin_override_resp {
	struct nsm_common_resp hdr;
	struct nsm_admin_override_data data;
} __attribute__((packed));

/** @struct nsm_set_active_preset_profile_req
 *  Structure representing NSM TSet Active Preset Profile.
 */
struct nsm_set_active_preset_profile_req {
	struct nsm_common_req hdr;
	uint8_t profile_id;
} __attribute__((packed));

/** @struct nsm_setup_admin_override_req
 *  Structure representing NSM TSet Active Preset Profile.
 ParameterID
      0        	% TMP Floor
      1        	Ramp-up rate
      2        	Ramp-down rate
      3        	Hysteresis for ramp down
      4-255     reserved
 */
struct nsm_setup_admin_override_req {
	struct nsm_common_req hdr;
	uint8_t parameter_id;
	uint8_t reservedByte1;
	uint8_t reservedByte2;
	uint8_t reservedByte3;
	uint32_t param_value;
} __attribute__((packed));

/** @struct nsm_toggle_immediate_rampdown_req
 *  Structure representing NSM Toggle Immediate Ramp Down
 */
struct nsm_toggle_immediate_rampdown_req {
	struct nsm_common_req hdr;
	uint8_t ramp_down_toggle;
} __attribute__((packed));

/** @struct nsm_toggle_feature_state_req
 *  Structure representing NSM Toggle Feature State.
 */
struct nsm_toggle_feature_state_req {
	struct nsm_common_req hdr;
	uint8_t feature_state;
} __attribute__((packed));

/** @struct nsm_all_preset_profile_meta_data
 *  Structure representing metadata for "Get Preset Profile Information"
 */
struct nsm_get_all_preset_profile_meta_data {
	uint8_t max_profiles_supported;
	uint8_t reservedByte1;
	uint8_t reservedByte2;
	uint8_t reservedByte3;
} __attribute__((packed));

/** @struct nsm_all_preset_profile_meta_data
 *  Structure representing metadata for "Get Preset Profile Information"
 */
struct nsm_get_all_preset_profile_resp_metadata {
	uint8_t max_profiles_supported;
	uint8_t reservedByte1;
	uint8_t reservedByte2;
	uint8_t reservedByte3;
	uint8_t profiles[1];
} __attribute__((packed));

/** @struct nsm_preset_profile_data
 *  Structure representing individual profile info
 */
struct nsm_preset_profile_data {
	uint16_t tmp_floor_setting_in_percent;
	uint8_t reservedByte1;
	uint8_t reservedByte2;
	uint32_t ramp_up_rate_in_miliwattspersec;
	uint32_t ramp_down_rate_in_miliwattspersec;
	uint32_t ramp_hysterisis_rate_in_milisec;
} __attribute__((packed));

/** @struct nsm_all_preset_profile_resp
 *
 *  Structure representing NSM query "Get Preset Profile Information" response.
 */
struct nsm_get_all_preset_profile_resp {
	struct nsm_common_resp hdr;
	struct nsm_get_all_preset_profile_resp_metadata data;
} __attribute__((packed));

/** @struct nsm_update_preset_profile_req
 *  Structure representing NSM TSet Active Preset Profile.
 ParameterID
      0        	% TMP Floor
      1        	Ramp-up rate
      2        	Ramp-down rate
      3        	Hysteresis for ramp down
      4-255     reserved
 */
struct nsm_update_preset_profile_req {
	struct nsm_common_req hdr;
	uint8_t profile_id;
	uint8_t parameter_id;
	uint8_t reservedByte1;
	uint8_t reservedByte2;
	uint32_t param_value;
} __attribute__((packed));

/** @struct workload_power_profile_status
 *  Structure representing workload_power_profile_status
 */
struct workload_power_profile_status {
	bitfield256_t supported_profile_mask;
	bitfield256_t requested_profile_maks;
	bitfield256_t enforced_profile_mask;
} __attribute__((packed));

/** @struct nsm_get_workload_power_profile_status_info_resp
 *
 *  Structure representing NSM Get Pre-set profile Status Information
 */
struct nsm_get_workload_power_profile_status_info_resp {
	struct nsm_common_resp hdr;
	struct workload_power_profile_status data;
} __attribute__((packed));

/** @struct nsm_enable_workload_power_profile_req
 *  Structure representing NSM Enable Workload Power Profile
 */
struct nsm_enable_workload_power_profile_req {
	struct nsm_common_req hdr;
	bitfield256_t profile_mask;
} __attribute__((packed));

/** @struct nsm_disable_workload_power_profile_req
 *  Structure representing NSM Enable Workload Power Profile
 */
struct nsm_disable_workload_power_profile_req {
	struct nsm_common_req hdr;
	bitfield256_t profile_mask;
} __attribute__((packed));

/** @struct nsm_get_workload_power_profile_info_req
 *  Structure representing NSM Get Pre-set profile Information
 */
struct nsm_get_workload_power_profile_info_req {
	struct nsm_common_req hdr;
	uint16_t identifier;
} __attribute__((packed));

/** @struct nsm_all_workload_profile_meta_data
 *  Structure representing metadata for "Workload Power Profile Get Pre-set
 * profile Information"
 */
struct nsm_all_workload_power_profile_meta_data {
	uint16_t next_identifier;
	uint8_t number_of_profiles;
	uint8_t reservedByte1;
} __attribute__((packed));

/** @struct nsm_all_workload_power_profile_resp_meta_data
 *  Structure representing metadata for "Workload Power Profile Get Pre-set
 * profile Information"
 */
struct nsm_all_workload_power_profile_resp_meta_data {
	uint16_t next_identifier;
	uint8_t number_of_profiles;
	uint8_t reservedByte1;
	uint8_t profiles[1];
} __attribute__((packed));

/** @struct nsm_workload_power_profile_data
 *  Structure representing individual profile info
 */
struct nsm_workload_power_profile_data {
	uint16_t profile_id;
	uint16_t priority;
	bitfield256_t conflict_mask;
} __attribute__((packed));

/** @struct nsm_workload_power_profile_get_all_preset_profile_resp
 *
 *  Structure representing NSM query "Workload Power profile Get Preset Profile
 * Information" response.
 */
struct nsm_workload_power_profile_get_all_preset_profile_resp {
	struct nsm_common_resp hdr;
	struct nsm_all_workload_power_profile_resp_meta_data data;
} __attribute__((packed));

/** @brief Encode a Get Inventory Information request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] property_identifier - unique identifier representing a device
 * property
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_inventory_information_req(uint8_t instance_id,
					 uint8_t property_identifier,
					 struct nsm_msg *msg);

/** @brief Decode a Get Inventory Information request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] property_identifier - unique identifier representing a device
 * property
 *  @return nsm_completion_codes
 */
int decode_get_inventory_information_req(const struct nsm_msg *msg,
					 size_t msg_len,
					 uint8_t *property_identifier);

/** @brief Encode a Get Inventory Information response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] inventory_information_len - inventory information size in bytes
 *  @param[in] inventory_information - Inventory Information
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_inventory_information_resp(uint8_t instance_id, uint8_t cc,
					  uint16_t reason_code,
					  const uint16_t data_size,
					  const uint8_t *inventory_information,
					  struct nsm_msg *msg);

/** @brief Decode a Get Inventory Information response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc     - pointer to response message completion code
 *  @param[out] reason_code     - pointer to reason code
 *  @param[out] data_size - data size in bytes
 *  @param[out] inventory_information - Inventory Information
 *  @return nsm_completion_codes
 */
int decode_get_inventory_information_resp(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *cc,
					  uint16_t *reason_code,
					  uint16_t *data_size,
					  uint8_t *inventory_information);

/**
 * @brief Decode a Get Inventory Information response message payload as uint32
 *
 * @param[in] inventory_information - Inventory Information
 * @param[in] data_size - data size in bytes
 * @return uint32_t Decoded uint32_t
 */
uint32_t
decode_inventory_information_as_uint32(const uint8_t *inventory_information,
				       const uint16_t data_size);

/** @brief Encode a Get temperature readings request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] sensor_id - sensor id
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_temperature_reading_req(uint8_t instance, uint8_t sensor_id,
				       struct nsm_msg *msg);

/** @brief Decode a Get temperature readings request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] sensor_id - sensor id
 *  @return nsm_completion_codes
 */
int decode_get_temperature_reading_req(const struct nsm_msg *msg,
				       size_t msg_len, uint8_t *sensor_id);

/** @brief Encode a Get temperature readings response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] temperature_reading - temperature reading
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_temperature_reading_resp(uint8_t instance_id, uint8_t cc,
					uint16_t reason_code,
					double temperature_reading,
					struct nsm_msg *msg);

/** @brief Decode a Get temperature readings response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code     - pointer to reason code
 *  @param[out] temperature_reading - temperature_reading
 *  @return nsm_completion_codes
 */
int decode_get_temperature_reading_resp(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *cc,
					uint16_t *reason_code,
					double *temperature_reading);

/** @brief Encode a read thermal parameter request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] parameter_id - parameter id
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_read_thermal_parameter_req(uint8_t instance, uint8_t parameter_id,
				      struct nsm_msg *msg);

/** @brief Decode a read thermal parameter request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] parameter_id - parameter id
 *  @return nsm_completion_codes
 */
int decode_read_thermal_parameter_req(const struct nsm_msg *msg, size_t msg_len,
				      uint8_t *parameter_id);

/** @brief Encode a read thermal parameter response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] threshold - threshold value
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_read_thermal_parameter_resp(uint8_t instance_id, uint8_t cc,
				       uint16_t reason_code, int32_t threshold,
				       struct nsm_msg *msg);

/** @brief Decode a read thermal parameter response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] threshold - threshold value
 *  @return nsm_completion_codes
 */
int decode_read_thermal_parameter_resp(const struct nsm_msg *msg,
				       size_t msg_len, uint8_t *cc,
				       uint16_t *reason_code,
				       int32_t *threshold);

/** @brief Encode data of a read thermal parameter response message
 *
 *  @param[in] threshold - threshold
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_thermal_parameter_data(int32_t threshold, uint8_t *data,
					    size_t *data_len);

/** @brief Decode data of a read thermal parameter response message
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] threshold - threshold
 *  @return nsm_completion_codes
 */
int decode_aggregate_thermal_parameter_data(const uint8_t *data,
					    size_t data_len,
					    int32_t *threshold);

/** @brief Encode a Get current power draw request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] sensor_id - sensor id
 *  @param[in] averaging_interval - averaging interval
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_power_draw_req(uint8_t instance_id, uint8_t sensor_id,
				      uint8_t averaging_interval,
				      struct nsm_msg *msg);

/** @brief Decode a Get current power draw request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] sensor_id - sensor id
 *  @param[out] averaging_interval - averaging interval
 *  @return nsm_completion_codes
 */
int decode_get_current_power_draw_req(const struct nsm_msg *msg, size_t msg_len,
				      uint8_t *sensor_id,
				      uint8_t *averaging_interval);

/** @brief Encode a Get current power draw response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] reading - current power draw reading
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_power_draw_resp(uint8_t instance_id, uint8_t cc,
				       uint16_t reason_code, uint32_t reading,
				       struct nsm_msg *msg);

/** @brief Decode a Get current power draw response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] reading - current power draw reading
 *  @return nsm_completion_codes
 */
int decode_get_current_power_draw_resp(const struct nsm_msg *msg,
				       size_t msg_len, uint8_t *cc,
				       uint16_t *reason_code,
				       uint32_t *reading);

/** @brief Encode reading of a Get current power draw response message
 *
 *  @param[in] reading - current power draw reading
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_get_current_power_draw_reading(uint32_t reading,
						    uint8_t *data,
						    size_t *data_len);

/** @brief Decode reading of a Get current power draw response message
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] reading - current power draw reading
 *  @return nsm_completion_codes
 */
int decode_aggregate_get_current_power_draw_reading(const uint8_t *data,
						    size_t data_len,
						    uint32_t *reading);

/** @brief Encode a Get max observed power request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] sensor_id - sensor id
 *  @param[in] averaging_interval - averaging interval
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_max_observed_power_req(uint8_t instance_id, uint8_t sensor_id,
				      uint8_t averaging_interval,
				      struct nsm_msg *msg);

/** @brief Decode a Get max observed power request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] sensor_id - sensor id
 *  @param[out] averaging_interval - averaging interval
 *  @return nsm_completion_codes
 */
int decode_get_max_observed_power_req(const struct nsm_msg *msg, size_t msg_len,
				      uint8_t *sensor_id,
				      uint8_t *averaging_interval);

/** @brief Encode a Get max observed power response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] reading - current power draw reading
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_max_observed_power_resp(uint8_t instance_id, uint8_t cc,
				       uint16_t reason_code, uint32_t reading,
				       struct nsm_msg *msg);

/** @brief Decode a Get max observed power response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] reading - current power draw reading
 *  @return nsm_completion_codes
 */
int decode_get_max_observed_power_resp(const struct nsm_msg *msg,
				       size_t msg_len, uint8_t *cc,
				       uint16_t *reason_code,
				       uint32_t *reading);

/** @brief Encode a Get Current Energy Counter Value request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] sensor_id - sensor id
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_energy_count_req(uint8_t instance, uint8_t sensor_id,
					struct nsm_msg *msg);

/** @brief Decode a Get Current Energy Counter Value request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] sensor_id - sensor id
 *  @return nsm_completion_codes
 */
int decode_get_current_energy_count_req(const struct nsm_msg *msg,
					size_t msg_len, uint8_t *sensor_id);

/** @brief Encode a Get Current Energy Counter Value response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] energy_reading - temperature reading
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_energy_count_resp(uint8_t instance_id, uint8_t cc,
					 uint16_t reason_code,
					 uint64_t energy_reading,
					 struct nsm_msg *msg);

/** @brief Decode a Get Current Energy Counter Value response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] energy_reading - temperature_reading
 *  @return nsm_completion_codes
 */
int decode_get_current_energy_count_resp(const struct nsm_msg *msg,
					 size_t msg_len, uint8_t *cc,
					 uint16_t *reason_code,
					 uint64_t *energy_reading);

/** @brief Encode a Get Voltage request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] sensor_id - sensor id
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_voltage_req(uint8_t instance, uint8_t sensor_id,
			   struct nsm_msg *msg);

/** @brief Decode a Get Voltage request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] sensor_id - sensor id
 *  @return nsm_completion_codes
 */
int decode_get_voltage_req(const struct nsm_msg *msg, size_t msg_len,
			   uint8_t *sensor_id);

/** @brief Encode a Get Voltage response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] voltage - voltage reading
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_voltage_resp(uint8_t instance_id, uint8_t cc,
			    uint16_t reason_code, uint32_t voltage,
			    struct nsm_msg *msg);

/** @brief Decode a Get Voltage response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] voltage - voltage reading
 *  @return nsm_completion_codes
 */
int decode_get_voltage_resp(const struct nsm_msg *msg, size_t msg_len,
			    uint8_t *cc, uint16_t *reason_code,
			    uint32_t *voltage);

/** @brief Encode a Get Altitude Pressure request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_altitude_pressure_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Encode a Get Altitude Pressure response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - reason code
 *  @param[in] reading - altitude pressure reading
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_altitude_pressure_resp(uint8_t instance_id, uint8_t cc,
				      uint16_t reason_code, uint32_t reading,
				      struct nsm_msg *msg);

/** @brief Decode a Get Altitude Pressure response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] reading - altitude pressure reading
 *  @return nsm_completion_codes
 */
int decode_get_altitude_pressure_resp(const struct nsm_msg *msg, size_t msg_len,
				      uint8_t *cc, uint16_t *reason_code,
				      uint32_t *reading);

/** @brief Encode timestamp of a Get current power draw response message
 *
 *  @param[in] timestamp - timestamp of current power draw reading
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_timestamp_data(uint64_t timestamp, uint8_t *data,
				    size_t *data_len);

/** @brief Decode timestamp of a Get current power draw response message
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] timestamp - timestamp of current power draw reading
 *  @return nsm_completion_codes
 */
int decode_aggregate_timestamp_data(const uint8_t *data, size_t data_len,
				    uint64_t *timestamp);

/** @brief Encode an aggregate response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] command - NSM command
 *  @param[in] cc - response message completion code
 *  @param[in] telemetry_count - telemetry count
 *  @param[out] msg - response message
 *  @return nsm_completion_codes
 */
int encode_aggregate_resp(uint8_t instance_id, uint8_t command, uint8_t cc,
			  uint16_t telemetry_count, struct nsm_msg *msg);

/** @brief Decode an aggregate response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] consumed_len - consumed number of bytes of message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] telemetry_count - telemetry count
 *  @return nsm_completion_codes
 */
int decode_aggregate_resp(const struct nsm_msg *msg, size_t msg_len,
			  size_t *consumed_len, uint8_t *cc,
			  uint16_t *telemetry_count);

/** @brief Encode a telemetry sample of an aggregate response message
 *
 *  The caller selects the encoding via len_encoding (defaults to compact):
 *    - len_encoding=0 (compact): data occupies the smallest power-of-2 sized
 *      field that can hold data_len; the field is zero-padded.
 *    - len_encoding=1 (byte length): the length field holds the actual byte
 *      count, so data_len must be in the range 1-7.
 *
 *  @param[in] tag - tag of telemetry sample
 *  @param[in] valid - valid flag of telemetry sample
 *  @param[in] data - telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] sample - telemetry sample of an aggregate response message
 *  @param[out] sample_len - consumed number of bytes of message
 *  @param[in] len_encoding - 0 for compact (power-of-2), 1 for byte length
 *  @return nsm_completion_codes
 */
int encode_aggregate_resp_sample(uint8_t tag, bool valid, const uint8_t *data,
				 size_t data_len,
				 struct nsm_aggregate_resp_sample *sample,
				 size_t *sample_len,
#ifdef __cplusplus
				 uint8_t len_encoding = 0);
#else
				 uint8_t len_encoding);
#endif

/** @brief Decode a telemetry sample of an aggregate response message
 *
 *  @param[in] sample    - telemetry sample of an aggregate response message
 *  @param[in] msg_len - Length of a message
 *  @param[out] consumed_len - consumed number of bytes of message
 *                             (0 if the sample does not fit in msg_len)
 *  @param[out] tag - pointer to tag of telemetry sample
 *  @param[out] valid - pointer to valid bit of telemetry sample
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int decode_aggregate_resp_sample(const struct nsm_aggregate_resp_sample *sample,
				 size_t msg_len, size_t *consumed_len,
				 uint8_t *tag, bool *valid,
				 const uint8_t **data, size_t *data_len);

/** @brief Decode the data field of a Sequence Token Record (tag 0xFD).
 *
 * Called when decode_aggregate_resp_sample() returns tag == 0xFD.
 *
 * @param[in]  data       Pointer to sample data (from
 * decode_aggregate_resp_sample)
 * @param[in]  data_len   Length of data field; must be >= 4
 * @param[out] next_token Next Sequence Token; 0x00000000 = final page
 * @return NSM_SW_SUCCESS on success
 * @return NSM_SW_ERROR_LENGTH if data_len < 4
 */
int decode_sequence_token_record(const uint8_t *data, size_t data_len,
				 uint32_t *next_token);

/** @brief Encode data of a Get temperature readings response message
 *
 *  @param[in] temperature_reading - temperature_reading
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_temperature_reading_data(double temperature_reading,
					      uint8_t *data, size_t *data_len);

/** @brief Decode data of a Get temperature readings response message
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] temperature_reading - temperature_reading
 *  @return nsm_completion_codes
 */
int decode_aggregate_temperature_reading_data(const uint8_t *data,
					      size_t data_len,
					      double *temperature_reading);

/** @brief Encode a Get MIG mode request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_MIG_mode_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Encode a Get MIG mode response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] flags - bits indicating MIG modes
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_MIG_mode_resp(uint8_t instance_id, uint8_t cc,
			     uint16_t reason_code, bitfield8_t *flags,
			     struct nsm_msg *msg);

/** @brief Decode a Get MIG mode response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] flags - flags indicating MIG modes
 *  @return nsm_completion_codes
 */
int decode_get_MIG_mode_resp(const struct nsm_msg *msg, size_t msg_len,
			     uint8_t *cc, uint16_t *data_size,
			     uint16_t *reason_code, bitfield8_t *flags);

/** @brief Encode a Get MIG mode event response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] flags - bits indicating MIG modes
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_MIG_mode_event_resp(uint8_t instance_id, uint8_t cc,
				   uint16_t reason_code,
				   const bitfield8_t *flags,
				   struct nsm_msg *msg);

/** @brief Decode a Get MIG mode event response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - completion code
 *  @param[out] reason_code - completion code
 *  @param[out] flags - flags indicating MIG modes
 *  @return nsm_completion_codes
 */
int decode_get_MIG_mode_event_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code,
				   bitfield8_t *flags);

/** @brief Encode a Set Mig Mode request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] requested_mode - Requested Mode
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_MIG_mode_req(uint8_t instance, uint8_t requested_mode,
			    struct nsm_msg *msg);

/** @brief Decode a Set Mig Mode request request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] requested_mode - Requested Mode
 *  @return nsm_completion_codes
 */
int decode_set_MIG_mode_req(const struct nsm_msg *msg, size_t msg_len,
			    uint8_t *requested_mode);

/** @brief Encode a Set MIG mode response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_MIG_mode_resp(uint8_t instance_id, uint8_t cc,
			     uint16_t reason_code, struct nsm_msg *msg);

/** @brief Decode a Set MIG mode response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data_size - data size in bytes
 *  @param[out] reason_code - completion code
 *  @return nsm_completion_codes
 */
int decode_set_MIG_mode_resp(const struct nsm_msg *msg, size_t msg_len,
			     uint8_t *cc, uint16_t *data_size,
			     uint16_t *reason_code);

/** @brief Encode a Set MIG mode event response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_MIG_mode_event_resp(uint8_t instance_id, uint8_t cc,
				   uint16_t reason_code, struct nsm_msg *msg);

/** @brief Decode a Set MIG mode event response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - completion code
 *  @return nsm_completion_codes
 */
int decode_set_MIG_mode_event_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code);

/** @brief Encode a Get ECC mode request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_ECC_mode_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Encode a Get ECC mode response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] flags - bits indicating ECC modes
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_ECC_mode_resp(uint8_t instance_id, uint8_t cc,
			     uint16_t reason_code, bitfield8_t *flags,
			     struct nsm_msg *msg);

/** @brief Decode a Get ECC mode response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data_size - data size in bytes
 *  @param[out] reason_code - completion code
 *  @param[out] flags - flags indicating ECC modes
 *  @return nsm_completion_codes
 */
int decode_get_ECC_mode_resp(const struct nsm_msg *msg, size_t msg_len,
			     uint8_t *cc, uint16_t *data_size,
			     uint16_t *reason_code, bitfield8_t *flags);

/** @brief Encode a Get ECC mode event response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] flags - bits indicating ECC modes
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_ECC_mode_event_resp(uint8_t instance_id, uint8_t cc,
				   uint16_t reason_code,
				   const bitfield8_t *flags,
				   struct nsm_msg *msg);

/** @brief Decode a Get ECC mode event response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Completion code
 *  @param[out] reason_code - NSM reason code
 *  @param[out] flags - flags indicating ECC modes
 *  @return nsm_completion_codes
 */
int decode_get_ECC_mode_event_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code,
				   bitfield8_t *flags);

/** @brief Encode a Set ECC Mode request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] requested_mode - Requested Mode
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_ECC_mode_req(uint8_t instance, uint8_t requested_mode,
			    struct nsm_msg *msg);

/** @brief Decode a Set ECC Mode request request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] requested_mode - Requested Mode
 *  @return nsm_completion_codes
 */
int decode_set_ECC_mode_req(const struct nsm_msg *msg, size_t msg_len,
			    uint8_t *requested_mode);

/** @brief Encode a Set ECC mode response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_ECC_mode_resp(uint8_t instance_id, uint8_t cc,
			     uint16_t reason_code, struct nsm_msg *msg);

/** @brief Decode a Set ECC mode response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data_size - data size in bytes
 *  @param[out] reason_code - completion code
 *  @return nsm_completion_codes
 */
int decode_set_ECC_mode_resp(const struct nsm_msg *msg, size_t msg_len,
			     uint8_t *cc, uint16_t *data_size,
			     uint16_t *reason_code);

/** @brief Encode a Set ECC mode event response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_ECC_mode_event_resp(uint8_t instance_id, uint8_t cc,
				   uint16_t reason_code, struct nsm_msg *msg);

/** @brief Decode a Set ECC mode event response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - completion code
 *  @return nsm_completion_codes
 */
int decode_set_ECC_mode_event_resp(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *cc, uint16_t *reason_code);

/** @brief Encode a Get ECC error counts request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_ECC_error_counts_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Encode a Get ECC error counts response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] errorCounts - struct indicating ECC error counts
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_ECC_error_counts_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code,
				     struct nsm_ECC_error_counts *errorCounts,
				     struct nsm_msg *msg);

/** @brief Dncode a Get ECC error counts response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] errorCounts - struct indicating ECC error counts
 *  @return nsm_completion_codes
 */
int decode_get_ECC_error_counts_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *data_size,
				     uint16_t *reason_code,
				     struct nsm_ECC_error_counts *errorCounts);

/** @brief Encode data of a Get Current Energy Count readings response message
 *
 *  @param[in] energy_count - energy_count
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_energy_count_data(uint64_t energy_count, uint8_t *data,
				       size_t *data_len);

/** @brief Decode data of a Get Current Energy Count readings response message
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] energy_count - energy_count
 *  @return nsm_completion_codes
 */
int decode_aggregate_energy_count_data(const uint8_t *data, size_t data_len,
				       uint64_t *energy_count);

/** @brief Encode data of a Get Voltage readings response message
 *
 *  @param[in] voltage - voltage
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_voltage_data(uint32_t voltage, uint8_t *data,
				  size_t *data_len);

/** @brief Decode data of a Get Voltage readings response message
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] voltage - voltage
 *  @return nsm_completion_codes
 */
int decode_aggregate_voltage_data(const uint8_t *data, size_t data_len,
				  uint32_t *voltage);

/** @brief Encode a Set Clock Limit request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] clock_id - clock Id (Graphics/Memory)
 *  @param[in] flags - Peristence/Clear
 *  @param[in] limit_min - minimum clock frequency desired by the client
 *  @param[in] limit_max - maximum clock frequency desired by the client
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_clock_limit_req(uint8_t instance, uint8_t clock_id,
			       uint8_t flags, uint32_t limit_min,
			       uint32_t limit_max, struct nsm_msg *msg);

/** @brief Decode a Set Clock Limit request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] clock_id - clock Id (Graphics/Memory)
 *  @param[out] flags - Peristence/Clear
 *  @param[out] limit_min - minimum clock frequency desired by the client
 *  @param[out] limit_max - maximum clock frequency desired by the client
 *  @return nsm_completion_codes
 */
int decode_set_clock_limit_req(const struct nsm_msg *msg, size_t msg_len,
			       uint8_t *clock_id, uint8_t *flags,
			       uint32_t *limit_min, uint32_t *limit_max);

/** @brief Encode a Set Clock Limit response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_clock_limit_resp(uint8_t instance_id, uint8_t cc,
				uint16_t reason_code, struct nsm_msg *msg);

/** @brief Decode a Set Clock Limit response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @return nsm_completion_codes
 */
int decode_set_clock_limit_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *data_size,
				uint16_t *reason_code);

/** @brief Encode a Get Programmable EDPp Scaling Factor request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_programmable_EDPp_scaling_factor_req(uint8_t instance_id,
						    struct nsm_msg *msg);

/** @brief Encode a Get Programmable EDPp Scaling Factor response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] scaling_factors - struct representing programmable EDPp scaling
 * factors
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_programmable_EDPp_scaling_factor_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_EDPp_scaling_factors *scaling_factors, struct nsm_msg *msg);

/** @brief Dncode a Get Programmable EDPp Scaling Factor response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] scaling_factors - struct representing programmable EDPp scaling
 * factors
 *  @return nsm_completion_codes
 */
int decode_get_programmable_EDPp_scaling_factor_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc, uint16_t *data_size,
    uint16_t *reason_code, struct nsm_EDPp_scaling_factors *scaling_factors);

/** @brief Encode a Set Programmable EDPp Scaling Factor request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] action - Action to be perform on EDPp Scaling factor
 *  @param[in] persistence - Life Time of EDPp scaling factor
 *  @param[in] scaling_factor - Requested EDPp scaling factor as an integer
 * percentage value
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_programmable_EDPp_scaling_factor_req(uint8_t instance_id,
						    uint8_t action,
						    uint8_t persistence,
						    uint8_t scaling_factor,
						    struct nsm_msg *msg);

/** @brief Decode a Set Programmable EDPp Scaling Factor request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] action - Action to be perform on EDPp Scaling factor
 *  @param[out] persistence - Life Time of EDPp scaling factor
 *  @param[out] scaling_factor - Requested EDPp scaling factor as an integer
 * percentage value
 *  @return nsm_completion_codes
 */
int decode_set_programmable_EDPp_scaling_factor_req(const struct nsm_msg *msg,
						    size_t msg_len,
						    uint8_t *action,
						    uint8_t *persistence,
						    uint8_t *scaling_factor);

/** @brief Encode a Set Programmable EDPp Scaling Factor response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_programmable_EDPp_scaling_factor_resp(uint8_t instance_id,
						     uint8_t cc,
						     uint16_t reason_code,
						     struct nsm_msg *msg);

/** @brief Dncode a Set Programmable EDPp Scaling Factor response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @return nsm_completion_codes
 */
int decode_set_programmable_EDPp_scaling_factor_resp(const struct nsm_msg *msg,
						     size_t msg_len,
						     uint8_t *cc,
						     uint16_t *data_size,
						     uint16_t *reason_code);

/** @brief Encode a Get clock limit request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] clock_id - clock id, Graphics(0)/Memory(1) clock
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_clock_limit_req(uint8_t instance, uint8_t clock_id,
			       struct nsm_msg *msg);

/** @brief Decode a Get clock limit request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] clock_id - clock id, Graphics(0)/Memory(1) clock
 *  @return nsm_completion_codes
 */
int decode_get_clock_limit_req(const struct nsm_msg *msg, size_t msg_len,
			       uint8_t *clock_id);

/** @brief Encode a Get ECC error counts response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] clock_limit - struct indicating clock limit
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_clock_limit_resp(uint8_t instance_id, uint8_t cc,
				uint16_t reason_code,
				struct nsm_clock_limit *clock_limit,
				struct nsm_msg *msg);

/** @brief Dncode a Get ECC error counts response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] errorCounts - struct indicating clock limit
 *  @return nsm_completion_codes
 */
int decode_get_clock_limit_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *data_size,
				uint16_t *reason_code,
				struct nsm_clock_limit *clock_limit);

/** @brief Encode a Get Current Clock Frequency req message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] clock_id - clock id, Graphics(0)/Memory(1) clock
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_curr_clock_freq_req(uint8_t instance, uint8_t clock_id,
				   struct nsm_msg *msg);

/** @brief Decode a Get Current Clock Frequency request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] clock_id - clock id, Graphics(0)/Memory(1) clock
 *  @return nsm_completion_codes
 */
int decode_get_curr_clock_freq_req(const struct nsm_msg *msg, size_t msg_len,
				   uint8_t *clock_id);

/** @brief Encode a Get Current Clock Frequency response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] clockFreq - current clock Freq in MhZ
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_curr_clock_freq_resp(uint8_t instance_id, uint8_t cc,
				    uint16_t reason_code, uint32_t *clockFreq,
				    struct nsm_msg *msg);

/** @brief Decode a Get Current Clock Frequency response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] clockFreq - current clock Freq in MhZ
 *  @return nsm_completion_codes
 */
int decode_get_curr_clock_freq_resp(const struct nsm_msg *msg, size_t msg_len,
				    uint8_t *cc, uint16_t *data_size,
				    uint16_t *reason_code, uint32_t *clockFreq);

/** @brief Encode a Get Current Clock Event Reason Code request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_clock_event_reason_code_req(uint8_t instance_id,
						   struct nsm_msg *msg);

/** @brief Decode a Get Current Clock Event Reason Code request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_current_clock_event_reason_code_req(const struct nsm_msg *msg,
						   size_t msg_len);

/** @brief Encode a Get Current Clock Event Reason Code response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] flags - bits representing throttle reason
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_clock_event_reason_code_resp(uint8_t instance_id,
						    uint8_t cc,
						    uint16_t reason_code,
						    bitfield32_t *flags,
						    struct nsm_msg *msg);

/** @brief Dncode a Get Current Clock Event Reason Code response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] flags - bits representing throttle reason
 *  @return nsm_completion_codes
 */
int decode_get_current_clock_event_reason_code_resp(const struct nsm_msg *msg,
						    size_t msg_len, uint8_t *cc,
						    uint16_t *data_size,
						    uint16_t *reason_code,
						    bitfield32_t *flags);

/** @brief Encode a Get Accumulated GPU Utilization request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_accum_GPU_util_time_req(uint8_t instance, struct nsm_msg *msg);

/** @brief Encode a Get Accumulated GPU Utilization response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] context_util_time - Accumulated context utilization time in
 * milliseconds
 *  @param[in] SM_util_time - Accumulated SM utilization time in milliseconds
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_accum_GPU_util_time_resp(uint8_t instance_id, uint8_t cc,
					uint16_t reason_code,
					uint32_t *context_util_time,
					uint32_t *SM_util_time,
					struct nsm_msg *msg);

/** @brief Dncode a Get Accumulated GPU Utilization response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] context_util_time - Accumulated context utilization time in
 * milliseconds
 *  @param[out] SM_util_time - Accumulated SM utilization time in milliseconds
 *  @return nsm_completion_codes
 */
int decode_get_accum_GPU_util_time_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc, uint16_t *data_size,
    uint16_t *reason_code, uint32_t *context_util_time, uint32_t *SM_util_time);

/** @brief Encode a Get Current Utilization request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_utilization_req(uint8_t instance, struct nsm_msg *msg);

/** @brief Encode a Get Current Utilization response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data - Current SM Utilization for the GPU (in percentage) and
 *                    Current memory bandwidth utilization for the GPU (in
 * percentage)
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_utilization_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    const struct nsm_get_current_utilization_data *data, struct nsm_msg *msg);

/** @brief Decode a Get Current Utilization response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data - Current SM Utilization for the GPU (in percentage) and
 *                     Current memory bandwidth utilization for the GPU (in
 * percentage)
 *  @return nsm_completion_codes
 */
int decode_get_current_utilization_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc, uint16_t *data_size,
    uint16_t *reason_code, struct nsm_get_current_utilization_data *data);

/** @brief Encode a Get Current Utilization event response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data - Current SM Utilization for the GPU (in percentage) and
 *                    Current memory bandwidth utilization for the GPU (in
 * percentage)
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_current_utilization_event_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_get_current_utilization_data *data, struct nsm_msg *msg);

/** @brief Decode a Get Current Utilization event response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - Completion code
 *  @param[out] reason_code - NSM reason code
 *  @param[out] data - Current SM Utilization for the GPU (in percentage) and
 *                     Current memory bandwidth utilization for the GPU (in
 * percentage)
 *  @return nsm_completion_codes
 */
int decode_get_current_utilization_event_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_get_current_utilization_data *data);

/** @brief Encode a Set Power Limits request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] id - Power Limit Id
 *  @param[in]  action - operation to be performed
 *  @param[in] persistence - lifetime of power limit one-shot/persistent
 *  @param[in]  power_limit - power limit to set
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_power_limit_req(uint8_t instance, uint32_t id, uint8_t action,
			       uint8_t persistence, uint32_t power_limit,
			       struct nsm_msg *msg);

/** @brief Encode a Set Power Limits request for device message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in]  action - operation to be performed
 *  @param[in] persistence - lifetime of power limit one-shot/persistent
 *  @param[in]  power_limit - power limit to set
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_device_power_limit_req(uint8_t instance, uint8_t action,
				      uint8_t persistence, uint32_t power_limit,
				      struct nsm_msg *msg);

/** @brief Encode a Set Power Limits request for module message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in]  action - operation to be performed
 *  @param[in] persistence - lifetime of power limit one-shot/persistent
 *  @param[in]  power_limit - power limit to set
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_module_power_limit_req(uint8_t instance, uint8_t action,
				      uint8_t persistence, uint32_t power_limit,
				      struct nsm_msg *msg);

/** @brief Decode a Set Power Limits request message
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out]  action - operation to be performed
 *  @param[out] persistence - lifetime of power limit one-shot/persistent
 *  @param[out]  power_limit - power limit to set
 *  @return nsm_completion_codes
 */
int decode_set_power_limit_req(const struct nsm_msg *msg, size_t msg_len,
			       uint32_t *id, uint8_t *action,
			       uint8_t *persistence, uint32_t *power_limit);

/** @brief Encode a Set Power Limits response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_set_power_limit_resp(uint8_t instance_id, uint8_t cc,
				uint16_t reason_code, struct nsm_msg *msg);

/** @brief Decode a Set Power Limits response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @return nsm_completion_codes
 */
int decode_set_power_limit_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *data_size,
				uint16_t *reason_code);

/** @brief Encode a Get Power Limits request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] id - Power Limit Id
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_power_limit_req(uint8_t instance_id, uint32_t id,
			       struct nsm_msg *msg);

/** @brief Encode a Get Power Limits request for device message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_device_power_limit_req(uint8_t instance, struct nsm_msg *msg);

/** @brief Encode a Get Power Limits request for module message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_module_power_limit_req(uint8_t instance, struct nsm_msg *msg);

/** @brief Decode a Get Power Limits request message
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[in] id - Power Limit Id
 *  @return nsm_completion_codes
 */
int decode_get_power_limit_req(const struct nsm_msg *msg, size_t msg_len,
			       uint32_t *id);

/** @brief Encode a Set Power Limits response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] requested_persistent_limit - Requested Persistent Power Limit
 *  @param[in] requested_oneshot_limit - Requested One Sshot Power Limit
 *  @param[in] enforced_limit - Enforced Power Limit
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_power_limit_resp(uint8_t instance_id, uint8_t cc,
				uint16_t reason_code,
				uint32_t requested_persistent_limit,
				uint32_t requested_oneshot_limit,
				uint32_t enforced_limit, struct nsm_msg *msg);

/** @brief Decode a Set Power Limits response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] requested_persistent_limit - Requested Persistent Power Limit
 *  @param[out] requested_oneshot_limit - Requested One Sshot Power Limit
 *  @param[out] enforced_limit - Enforced Power Limit
 *  @return nsm_completion_codes
 */
int decode_get_power_limit_resp(const struct nsm_msg *msg, size_t msg_len,
				uint8_t *cc, uint16_t *data_size,
				uint16_t *reason_code,
				uint32_t *requested_persistent_limit,
				uint32_t *requested_oneshot_limit,
				uint32_t *enforced_limit);

/** @brief Encode a Get Clock Output Enabled State request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] index - index, PCIe(0x80)/NVHS(0x81)/IBLink(0x82)
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_clock_output_enable_state_req(uint8_t instance_id, uint8_t index,
					     struct nsm_msg *msg);

/** @brief Decode a Get Clock Output Enabled State request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] index - index, PCIe(0x80)/NVHS(0x81)/IBLink(0x82)
 *  @return nsm_completion_codes
 */
int decode_get_clock_output_enable_state_req(const struct nsm_msg *msg,
					     size_t msg_len, uint8_t *index);
/** @brief Encode a Get Clock Output Enabled State response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] clk_buf - clock buffer data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_clock_output_enable_state_resp(uint8_t instance_id, uint8_t cc,
					      uint16_t reason_code,
					      uint32_t clk_buf,
					      struct nsm_msg *msg);

/** @brief Decode a Clock Output Enabled State response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data_size - pointer to response message data size
 *  @param[out] reason_code - pointer to response message reason code
 *  @param[out] clk_buf - pointer to response message clock buffer data
 *  @return nsm_completion_codes
 */
int decode_get_clock_output_enable_state_resp(const struct nsm_msg *msg,
					      size_t msg_len, uint8_t *cc,
					      uint16_t *reason_code,
					      uint16_t *data_size,
					      uint32_t *clk_buf);

/** @brief Encode a Get Row Remap State request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_row_remap_state_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode a Get row remap state request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_row_remap_state_req(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode a Get row remap state response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] flags - bits indicating row remap state flags
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_row_remap_state_resp(uint8_t instance_id, uint8_t cc,
				    uint16_t reason_code, bitfield8_t *flags,
				    struct nsm_msg *msg);

/** @brief Decode a Get row remap state response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] flags - flags indicating row remap state
 *  @return nsm_completion_codes
 */
int decode_get_row_remap_state_resp(const struct nsm_msg *msg, size_t msg_len,
				    uint8_t *cc, uint16_t *data_size,
				    uint16_t *reason_code, bitfield8_t *flags);

/** @brief Encode a Get Row Remapping Counts request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_row_remapping_counts_req(uint8_t instance_id,
					struct nsm_msg *msg);

/** @brief Decode a Get row remapping counts request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_row_remapping_counts_req(const struct nsm_msg *msg,
					size_t msg_len);

/** @brief Encode a Get Row Remapping Counts response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] correctable_error - Correctable error count
 *  @param[in] uncorrectabale_error - Uncorrectable error count
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_row_remapping_counts_resp(uint8_t instance_id, uint8_t cc,
					 uint16_t reason_code,
					 uint32_t correctable_error,
					 uint32_t uncorrectable_error,
					 struct nsm_msg *msg);

/** @brief Dncode a Get Row Remapping Counts response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] correctable_error - Correctable error count
 *  @param[out] uncorrectabale_error - Uncorrectable error count
 *  @return nsm_completion_codes
 */
int decode_get_row_remapping_counts_resp(const struct nsm_msg *msg,
					 size_t msg_len, uint8_t *cc,
					 uint16_t *data_size,
					 uint16_t *reason_code,
					 uint32_t *correctable_error,
					 uint32_t *uncorrectable_error);
/** @brief Encode a Get Memory Capacity Utilization request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_memory_capacity_util_req(uint8_t instance_id,
					struct nsm_msg *msg);

/** @brief Decode a Get Memory Capacity Utilization request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_memory_capacity_util_req(const struct nsm_msg *msg,
					size_t msg_len);

/** @brief Encode a Get Memory Capacity Utilization response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data - struct representing memory capacity Utilization
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_memory_capacity_util_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_memory_capacity_utilization *data, struct nsm_msg *msg);

/** @brief Decode a Get Memory Capacity Utilization response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] data - struct representing memory capacity Utilization
 *  @return nsm_completion_codes
 */
int decode_get_memory_capacity_util_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc, uint16_t *data_size,
    uint16_t *reason_code, struct nsm_memory_capacity_utilization *data);

/** @brief Encode a Get Memory Capacity Utilization event response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data - struct representing memory capacity Utilization
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_memory_capacity_util_event_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_memory_capacity_utilization *data, struct nsm_msg *msg);

/** @brief Decode a Get Memory Capacity Utilization event response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] data - struct representing memory capacity Utilization
 *  @return nsm_completion_codes
 */
int decode_get_memory_capacity_util_event_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_memory_capacity_utilization *data);

/** @brief Create a xid (Driver Event Message) event message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] ackr - acknowledgement request
 *  @param[in] payload - xid event payload
 *  @param[in] message_text - xid event message text
 *  @param[in] message_text_size - xid event message text length
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_nsm_xid_event(uint8_t instance_id, bool ackr,
			 struct nsm_xid_event_payload payload,
			 const char *message_text, size_t message_text_size,
			 struct nsm_msg *msg);

/** @brief Decode a xid (Driver Event Message) event message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] event_class - event class
 *  @param[out] event_state - event state
 *  @param[out] payload - xid event payload
 *  @param[out] message_text - xid event message text
 *  @param[out] message_text_size - xid event message text length
 *  @return nsm_completion_codes
 */
int decode_nsm_xid_event(const struct nsm_msg *msg, size_t msg_len,
			 uint8_t *event_class, uint16_t *event_state,
			 struct nsm_xid_event_payload *payload,
			 char *message_text, size_t *message_text_size);

/** @brief Create a Reset Required event message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] ackr - acknowledgement request
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_nsm_reset_required_event(uint8_t instance_id, bool ackr,
				    struct nsm_msg *msg);

/** @brief Decode a Reset Required event message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] event_class - event class
 *  @param[out] event_state - event state
 *  @return nsm_completion_codes
 */
int decode_nsm_reset_required_event(const struct nsm_msg *msg, size_t msg_len,
				    uint8_t *event_class,
				    uint16_t *event_state);

/** @brief Create an Enforced Power Limit Changed event message (Type 3,
 *         event ID 0x03, General class, event state 0)
 *
 *  The caller sizes msg for sizeof(struct nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
 *  NSM_ENFORCED_POWER_LIMIT_CHANGED_DATA_LEN(record_count).
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] ackr - acknowledgement request
 *  @param[in] records - records to carry, in order
 *  @param[in] record_count - number of records, at most
 *                            NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_nsm_enforced_power_limit_changed_event(
    uint8_t instance_id, bool ackr,
    const struct nsm_enforced_power_limit_record *records,
    uint16_t record_count, struct nsm_msg *msg);

/** @brief Decode an Enforced Power Limit Changed event message
 *
 *  Structural validation only: the event ID and class, the Telemetry count,
 *  every record holding exactly four data bytes, and the records filling
 *  Data Size exactly. Records of an unknown tag and records with V = 0 are
 *  returned as they are; the caller decides what to use.
 *
 *  @param[in] msg - event message
 *  @param[in] msg_len - Length of event message
 *  @param[out] event_state - event state
 *  @param[out] records - decoded records, in order
 *  @param[in] max_records - capacity of records
 *  @param[out] record_count - number of records decoded (0 on failure)
 *  @return nsm_completion_codes: NSM_SW_ERROR_LENGTH also when the event
 *          carries more than max_records records
 */
int decode_nsm_enforced_power_limit_changed_event(
    const struct nsm_msg *msg, size_t msg_len, uint16_t *event_state,
    struct nsm_enforced_power_limit_record *records, size_t max_records,
    uint16_t *record_count);

/** @brief Encode a Get Supported GPM Metrics request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] metric_type - metric type (0 = aggregate, 1 = individual)
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_supported_gpm_metrics_req(uint8_t instance_id,
					 uint8_t metric_type,
					 struct nsm_msg *msg);

/** @brief Decode a Get Supported GPM Metrics request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[out] metric_type - metric type (0 = aggregate, 1 = individual)
 *  @return nsm_completion_codes
 */
int decode_get_supported_gpm_metrics_req(const struct nsm_msg *msg,
					 size_t msg_len, uint8_t *metric_type);

/** @brief Encode a Get Supported GPM Metrics response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] mask_size - size of the supported metrics bitmask in bytes
 *  @param[in] max_metrics_per_command - maximum metrics per command
 *  @param[in] supported_metrics_bitmask - pointer to supported metrics bitmask
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_supported_gpm_metrics_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code, uint16_t mask_size,
    uint16_t max_metrics_per_command, const uint8_t *supported_metrics_bitmask,
    struct nsm_msg *msg);

/** @brief Decode a Get Supported GPM Metrics response message
 *
 *  @param[in] msg - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - pointer to reason code
 *  @param[out] mask_size - size of the supported metrics bitmask in bytes
 *  @param[out] max_metrics_per_command - maximum metrics per command
 *  @param[out] supported_metrics_bitmask - pointer to supported metrics bitmask
 *  @param[in,out] supported_metrics_bitmask_size - in: size of caller's buffer,
 * out: actual size written
 *  @return nsm_completion_codes
 */
int decode_get_supported_gpm_metrics_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *mask_size,
    uint16_t *max_metrics_per_command, uint8_t *supported_metrics_bitmask,
    uint16_t *supported_metrics_bitmask_size);

/** @brief Encode an Query Aggregate GPM Metrics request message
 *
 *  @param[in] instance - NSM instance ID
 *  @param[in] retrieval_source - retrieval source
 *  @param[in] gpu_instance - GPU instance
 *  @param[in] compute_instance - compute instance
 *  @param[in] metrics_bitfield - pointer to Metrics bitfield inside msg buffer
 *  @param[in] metrics_bitfield_length - length of Metrics bitfield
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_aggregate_gpm_metrics_req(
    uint8_t instance, uint8_t retrieval_source, uint8_t gpu_instance,
    uint8_t compute_instance, const uint8_t *metrics_bitfield,
    size_t metrics_bitfield_length, struct nsm_msg *msg);

/** @brief Decode an Query Aggregate GPM Metrics response message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[in-out] retrieval_source - retrieval source
 *  @param[in-out] gpu_instance - GPU instance
 *  @param[in-out] compute_instance - compute instance
 *  @param[in-out] metrics_bitfield - pointer to Metrics bitfield
 *  @param[in-out] metrics_bitfield_length - length of Metrics bitfield
 *  @return nsm_completion_codes
 */
int decode_query_aggregate_gpm_metrics_req(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *retrieval_source,
    uint8_t *gpu_instance, uint8_t *compute_instance,
    const uint8_t **metrics_bitfield, size_t *metrics_bitfield_length);

/** @brief Encode an Query Per-instance GPM Metrics request message
 *
 *  @param[in] instance - NSM instance ID
 *  @param[in] retrieval_source - retrieval source
 *  @param[in] gpu_instance - GPU instance
 *  @param[in] compute_instance - compute instance
 *  @param[in] metric_id - metric Id
 *  @param[in] instance_bitmask - instance bitmask
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_per_instance_gpm_metrics_req(
    uint8_t instance, uint8_t retrieval_source, uint8_t gpu_instance,
    uint8_t compute_instance, uint8_t metric_id, uint32_t instance_bitmask,
    struct nsm_msg *msg);

/** @brief Decode an Query Per-instance GPM Metrics response message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[in-out] retrieval_source - retrieval source
 *  @param[in-out] gpu_instance - GPU instance
 *  @param[in-out] compute_instance - compute instance
 *  @param[in-out] metric_id - metric Id
 *  @param[in-out] instance_bitmask - instance bitmask
 *  @return nsm_completion_codes
 */
int decode_query_per_instance_gpm_metrics_req(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *retrieval_source,
    uint8_t *gpu_instance, uint8_t *compute_instance, uint8_t *metric_id,
    uint32_t *instance_bitmask);

/** @brief Encode an Query Per-instance GPM Metrics request v2 message
 *
 *  @param[in] instance - NSM instance ID
 *  @param[in] retrieval_source - retrieval source
 *  @param[in] gpu_instance - GPU instance
 *  @param[in] compute_instance - compute instance
 *  @param[in] metric_id - metric Id
 *  @param[in] instance_bitmask - instance bitmask
 *  @param[in] instance_bitmask_length - length of instance bitmask
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_query_per_instance_gpm_metrics_v2_req(
    uint8_t instance, uint8_t retrieval_source, uint8_t gpu_instance,
    uint8_t compute_instance, uint8_t metric_id,
    const bitfield8_t *instance_bitmask, size_t instance_bitmask_length,
    struct nsm_msg *msg);

/** @brief Decode an Query Per-instance GPM Metrics request v2 message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @param[in-out] retrieval_source - retrieval source
 *  @param[in-out] gpu_instance - GPU instance
 *  @param[in-out] compute_instance - compute instance
 *  @param[in-out] metric_id - metric Id
 *  @param[in-out] instance_bitmask - instance bitmask
 *  @param[in-out] instance_bitmask_length - length of instance bitmask
 *  @return nsm_completion_codes
 */
int decode_query_per_instance_gpm_metrics_v2_req(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *retrieval_source,
    uint8_t *gpu_instance, uint8_t *compute_instance, uint8_t *metric_id,
    bitfield8_t **instance_bitmask, size_t *instance_bitmask_length);

/** @brief Encode data of an GPM Metric in percentage unit
 *
 *  @param[in] percentage - percentage
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_gpm_metric_percentage_data(double percentage,
						uint8_t *data,
						size_t *data_len);

/** @brief Decode data of an GPM Metric in percentage unit
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] percentage - percentage
 *  @return nsm_completion_codes
 */
int decode_aggregate_gpm_metric_percentage_data(const uint8_t *data,
						size_t data_len,
						double *percentage);

/** @brief Encode data of an GPM Metric in bandwidth (bytes per second) unit
 *
 *  @param[in] bandwidth - bandwidth
 *  @param[out] data - pointer to telemetry sample data
 *  @param[out] data_len - number of bytes in telemetry sample data
 *  @return nsm_completion_codes
 */
int encode_aggregate_gpm_metric_bandwidth_data(uint64_t bandwidth,
					       uint8_t *data, size_t *data_len);

/** @brief Decode data of an GPM Metric in percentage unit
 *
 *  @param[in] data - pointer to telemetry sample data
 *  @param[in] data_len - number of bytes in telemetry sample data
 *  @param[out] bandwidth - bandwidth
 *  @return nsm_completion_codes
 */
int decode_aggregate_gpm_metric_bandwidth_data(const uint8_t *data,
					       size_t data_len,
					       uint64_t *bandwidth);

/** @brief Encode a Get Violation Duration request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_violation_duration_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode a Get Violation Duration request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_violation_duration_req(const struct nsm_msg *msg,
				      size_t msg_len);

/** @brief Encode a Get Violation Duration response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data - struct representing violation duration
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_violation_duration_resp(uint8_t instance_id, uint8_t cc,
				       uint16_t reason_code,
				       struct nsm_violation_duration *data,
				       struct nsm_msg *msg);

/** @brief Decode a Get Violation Duration response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] data - struct representing violation duration
 *  @return nsm_completion_codes
 */
int decode_get_violation_duration_resp(const struct nsm_msg *msg,
				       size_t msg_len, uint8_t *cc,
				       uint16_t *data_size,
				       uint16_t *reason_code,
				       struct nsm_violation_duration *data);

/** @brief Encode a Get Violation Duration event response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data - struct representing violation duration
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_violation_duration_event_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_violation_duration *data, struct nsm_msg *msg);

/** @brief Decode a Get Violation Duration event response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] reason_code - reason code
 *  @param[out] data - struct representing violation duration
 *  @return nsm_completion_codes
 */
int decode_get_violation_duration_event_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_violation_duration *data);

/** @brief Encode a Get Power Smoothing Feature Info request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_powersmoothing_featinfo_req(uint8_t instance_id,
					   struct nsm_msg *msg);

/** @brief Decode a Get Power Smoothing Feature Info request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_powersmoothing_featinfo_req(const struct nsm_msg *msg,
					   size_t msg_len);

/** @brief Encode Get Power Smoothing Feature Info response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] data - feature info
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_powersmoothing_featinfo_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_pwr_smoothing_featureinfo_data *data, struct nsm_msg *msg);

/** @brief Decode Get Power Smoothing Feature Info response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data - feature info
 *  @return nsm_completion_codes
 */
int decode_get_powersmoothing_featinfo_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *data_size,
    struct nsm_pwr_smoothing_featureinfo_data *data);

// ** Get Hardware Circuitry Lifetime Usage **
int encode_get_hardware_lifetime_cricuitry_req(uint8_t instance_id,
					       struct nsm_msg *msg);
int decode_get_hardware_lifetime_cricuitry_req(const struct nsm_msg *msg,
					       size_t msg_len);
int encode_get_hardware_lifetime_cricuitry_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_hardwarecircuitry_data *data, struct nsm_msg *msg);
int decode_get_hardware_lifetime_cricuitry_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *data_size,
    struct nsm_hardwarecircuitry_data *data);

// ** Get Current Profile Info **
int encode_get_current_profile_info_req(uint8_t instance_id,
					struct nsm_msg *msg);
int decode_get_current_profile_info_req(const struct nsm_msg *msg,
					size_t msg_len);
int encode_get_current_profile_info_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_get_current_profile_data *data, struct nsm_msg *msg);
int decode_get_current_profile_info_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *data_size,
    struct nsm_get_current_profile_data *data);

/** @brief Encode Admin Override request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 */
int encode_query_admin_override_req(uint8_t instance_id, struct nsm_msg *msg);

/** @brief Decode Admin Override request message
 *
 *  @param[in] msg    - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_query_admin_override_req(const struct nsm_msg *msg, size_t msg_len);

/** @brief Encode Admin Override response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] data - admin override data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */

int encode_query_admin_override_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code,
				     struct nsm_admin_override_data *data,
				     struct nsm_msg *msg);

/** @brief Decode Admin Override response message
 *
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data - admin override data
 *  @return nsm_completion_codes
 */
int decode_query_admin_override_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code,
				     uint16_t *data_size,
				     struct nsm_admin_override_data *data);

// ** Set Active Preset Profile **
int encode_set_active_preset_profile_req(uint8_t instance_id,
					 uint8_t profile_id,
					 struct nsm_msg *msg);
int decode_set_active_preset_profile_req(const struct nsm_msg *msg,
					 size_t msg_len, uint8_t *profile_id);
int encode_set_active_preset_profile_resp(uint8_t instance_id, uint8_t cc,
					  uint16_t reason_code,
					  struct nsm_msg *msg);
int decode_set_active_preset_profile_resp(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *cc,
					  uint16_t *reason_code);

// ** Setup Admin Override **
int encode_setup_admin_override_req(uint8_t instance_id, uint8_t parameter_id,
				    uint32_t param_value, struct nsm_msg *msg);
int decode_setup_admin_override_req(const struct nsm_msg *msg, size_t msg_len,
				    uint8_t *parameter_id,
				    uint32_t *param_value);
int encode_setup_admin_override_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code, struct nsm_msg *msg);
int decode_setup_admin_override_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code);

// ** Apply Admin Override **
int encode_apply_admin_override_req(uint8_t instance_id, struct nsm_msg *msg);
int decode_apply_admin_override_req(const struct nsm_msg *msg, size_t msg_len);
int encode_apply_admin_override_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code, struct nsm_msg *msg);
int decode_apply_admin_override_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code);

// ** Toggle Immediate Ramp down **
int encode_toggle_immediate_rampdown_req(uint8_t instance_id,
					 uint8_t ramp_down_toggle,
					 struct nsm_msg *msg);
int decode_toggle_immediate_rampdown_req(const struct nsm_msg *msg,
					 size_t msg_len,
					 uint8_t *ramp_down_toggle);

int encode_toggle_immediate_rampdown_resp(uint8_t instance_id, uint8_t cc,
					  uint16_t reason_code,
					  struct nsm_msg *msg);
int decode_toggle_immediate_rampdown_resp(const struct nsm_msg *msg,
					  size_t msg_len, uint8_t *cc,
					  uint16_t *reason_code);

// ** Toggle Feature State **
int encode_toggle_feature_state_req(uint8_t instance_id, uint8_t feature_state,
				    struct nsm_msg *msg);
int decode_toggle_feature_state_req(const struct nsm_msg *msg, size_t msg_len,
				    uint8_t *feature_state);
int encode_toggle_feature_state_resp(uint8_t instance_id, uint8_t cc,
				     uint16_t reason_code, struct nsm_msg *msg);
int decode_toggle_feature_state_resp(const struct nsm_msg *msg, size_t msg_len,
				     uint8_t *cc, uint16_t *reason_code);
// ** Get Preset Profile Information **
int encode_get_preset_profile_req(uint8_t instance_id, struct nsm_msg *msg);
int decode_get_preset_profile_req(const struct nsm_msg *msg, size_t msg_len);
int encode_get_preset_profile_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_get_all_preset_profile_meta_data *data,
    struct nsm_preset_profile_data *profile_data,
    uint8_t max_number_of_profiles, struct nsm_msg *msg);

int decode_get_preset_profile_metadata_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, struct nsm_get_all_preset_profile_meta_data *data,
    uint8_t *number_of_profiles);
int decode_get_preset_profile_data_from_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint8_t max_supported_profile, uint8_t profile_id,
    struct nsm_preset_profile_data *profle_data);

//**Update Preset Profile Parameters**/
int encode_update_preset_profile_param_req(uint8_t instance_id,
					   uint8_t profile_id,
					   uint8_t parameter_id,
					   uint32_t param_value,
					   struct nsm_msg *msg);
int decode_update_preset_profile_param_req(const struct nsm_msg *msg,
					   size_t msg_len, uint8_t *profile_id,
					   uint8_t *parameter_id,
					   uint32_t *param_value);
int encode_update_preset_profile_param_resp(uint8_t instance_id, uint8_t cc,
					    uint16_t reason_code,
					    struct nsm_msg *msg);
int decode_update_preset_profile_param_resp(const struct nsm_msg *msg,
					    size_t msg_len, uint8_t *cc,
					    uint16_t *reason_code);
double NvUFXP4_12ToDouble(uint16_t reading);
uint16_t doubleToNvUFXP4_12(double reading);
double NvUFXP8_24ToDouble(uint32_t reading);
uint32_t doubleToNvUFXP8_24(double reading);
uint8_t doubleToNvU8(double reading);

/** @brief Encode a Get Row Remap Availability request message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_row_remap_availability_req(uint8_t instance_id,
					  struct nsm_msg *msg);

/** @brief Decode a Get Row Remap Availability request message
 *
 *  @param[in] msg - request message
 *  @param[in] msg_len - Length of request message
 *  @return nsm_completion_codes
 */
int decode_get_row_remap_availability_req(const struct nsm_msg *msg,
					  size_t msg_len);

/** @brief Encode a Get Row Remap Availability response message
 *
 *  @param[in] instance_id - NSM instance ID
 *  @param[in] cc - pointer to response message completion code
 *  @param[in] reason_code - NSM reason code
 *  @param[in] data - struct representing row remap availability data
 *  @param[out] msg - Message will be written to this
 *  @return nsm_completion_codes
 */
int encode_get_row_remap_availability_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_row_remap_availability *data, struct nsm_msg *msg);

/** @brief Dncode a Get Row Remap Availability response message
 *  @param[in] msg    - response message
 *  @param[in] msg_len - Length of response message
 *  @param[out] cc - pointer to response message completion code
 *  @param[out] data_size - data size
 *  @param[out] reason_code - reason code
 *  @param[out] data - struct representing row remap availability data
 *  @return nsm_completion_codes
 */
int decode_get_row_remap_availability_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc, uint16_t *data_size,
    uint16_t *reason_code, struct nsm_row_remap_availability *data);

// ** Get Workload Power Profile Information  **
int encode_get_workload_power_profile_info_req(uint8_t instance_id,
					       uint16_t identifier,
					       struct nsm_msg *msg);
int decode_get_workload_power_profile_info_req(const struct nsm_msg *msg,
					       size_t msg_len,
					       uint16_t *identifier);
int encode_get_workload_power_profile_info_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct nsm_all_workload_power_profile_meta_data *data,
    struct nsm_workload_power_profile_data *profile_data,
    uint8_t max_number_of_profiles, struct nsm_msg *msg);

int decode_get_workload_power_profile_info_metadata_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code,
    struct nsm_all_workload_power_profile_meta_data *data,
    uint8_t *number_of_profiles);
int decode_get_workload_power_profile_info_data_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint8_t max_supported_profile, uint8_t offset,
    struct nsm_workload_power_profile_data *profle_data);

// ** Get Workload Power Profiles Status Information  **
int encode_get_workload_power_profile_status_req(uint8_t instance_id,
						 struct nsm_msg *msg);
int decode_get_workload_power_profile_status_req(const struct nsm_msg *msg,
						 size_t msg_len);
int encode_get_workload_power_profile_status_resp(
    uint8_t instance_id, uint8_t cc, uint16_t reason_code,
    struct workload_power_profile_status *data, struct nsm_msg *msg);

int decode_get_workload_power_profile_status_resp(
    const struct nsm_msg *msg, size_t msg_len, uint8_t *cc,
    uint16_t *reason_code, uint16_t *data_size,
    struct workload_power_profile_status *data);

// ** Enable Workload Power Profiles **
int encode_enable_workload_power_profile_req(uint8_t instance_id,
					     bitfield256_t *profile_mask,
					     struct nsm_msg *msg);
int decode_enable_workload_power_profile_req(const struct nsm_msg *msg,
					     size_t msg_len,
					     bitfield256_t *profile_mask);
int encode_enable_workload_power_profile_resp(uint8_t instance_id, uint8_t cc,
					      uint16_t reason_code,
					      struct nsm_msg *msg);
int decode_enable_workload_power_profile_resp(const struct nsm_msg *msg,
					      size_t msg_len, uint8_t *cc,
					      uint16_t *reason_code);

// ** Disable Workload Power Profiles **
int encode_disable_workload_power_profile_req(uint8_t instance_id,
					      bitfield256_t *profile_mask,
					      struct nsm_msg *msg);
int decode_disable_workload_power_profile_req(const struct nsm_msg *msg,
					      size_t msg_len,
					      bitfield256_t *profile_mask);
int encode_disable_workload_power_profile_resp(uint8_t instance_id, uint8_t cc,
					       uint16_t reason_code,
					       struct nsm_msg *msg);
int decode_disable_workload_power_profile_resp(const struct nsm_msg *msg,
					       size_t msg_len, uint8_t *cc,
					       uint16_t *reason_code);

#ifdef __cplusplus
}
#endif
#endif
