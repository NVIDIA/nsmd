// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
/* clang-format off */
/* Generated from fpga-rules-lp30-health.rows by gen-fpga-rules.py, do not edit. */
#include "fpga-tables.h"

#include <math.h>

static const struct nsm_fpga_state_entry states_Main_PLL_Lock[] = {
    {1, 1, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_0_Lock[] = {
    {0x8000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {8, 8, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_1_Lock[] = {
    {0x10000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x10, 0x10, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_2_Lock[] = {
    {0x20000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x20, 0x20, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_3_Lock[] = {
    {0x40000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x40, 0x40, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_4_Lock[] = {
    {0x80000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x80, 0x80, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_5_Lock[] = {
    {0x100000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x100, 0x100, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_6_Lock[] = {
    {0x200000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x200, 0x200, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_7_Lock[] = {
    {0x400000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x400, 0x400, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_8_Lock[] = {
    {0x800000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x800, 0x800, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_9_Lock[] = {
    {0x1000000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x1000, 0x1000, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_10_Lock[] = {
    {0x2000000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x2000, 0x2000, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_state_entry states_Tile_PLL_11_Lock[] = {
    {0x4000000, 0, NSM_FPGA_STATE_ABSENT, NSM_FPGA_HEALTH_OK},
    {0x4000, 0x4000, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
    {0, 0, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
};

static const struct nsm_fpga_rule rules_health[] = {
    {.name = "Main_PLL_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Main_PLL_Lock,
     .state_count = sizeof(states_Main_PLL_Lock) / sizeof(states_Main_PLL_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_0_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_0_Lock,
     .state_count = sizeof(states_Tile_PLL_0_Lock) / sizeof(states_Tile_PLL_0_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_1_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_1_Lock,
     .state_count = sizeof(states_Tile_PLL_1_Lock) / sizeof(states_Tile_PLL_1_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_2_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_2_Lock,
     .state_count = sizeof(states_Tile_PLL_2_Lock) / sizeof(states_Tile_PLL_2_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_3_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_3_Lock,
     .state_count = sizeof(states_Tile_PLL_3_Lock) / sizeof(states_Tile_PLL_3_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_4_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_4_Lock,
     .state_count = sizeof(states_Tile_PLL_4_Lock) / sizeof(states_Tile_PLL_4_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_5_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_5_Lock,
     .state_count = sizeof(states_Tile_PLL_5_Lock) / sizeof(states_Tile_PLL_5_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_6_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_6_Lock,
     .state_count = sizeof(states_Tile_PLL_6_Lock) / sizeof(states_Tile_PLL_6_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_7_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_7_Lock,
     .state_count = sizeof(states_Tile_PLL_7_Lock) / sizeof(states_Tile_PLL_7_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_8_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_8_Lock,
     .state_count = sizeof(states_Tile_PLL_8_Lock) / sizeof(states_Tile_PLL_8_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_9_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_9_Lock,
     .state_count = sizeof(states_Tile_PLL_9_Lock) / sizeof(states_Tile_PLL_9_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_10_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_10_Lock,
     .state_count = sizeof(states_Tile_PLL_10_Lock) / sizeof(states_Tile_PLL_10_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Tile_PLL_11_Lock",
     .kind = NSM_FPGA_RULE_STATE,
     .numeric = {.buffer = NSM_FPGA_BUF_GROUP, .offset = 4},
     .group = "FPGA_BoardHealth",
     .states = states_Tile_PLL_11_Lock,
     .state_count = sizeof(states_Tile_PLL_11_Lock) / sizeof(states_Tile_PLL_11_Lock[0]),
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 4, .mask = 2, .value = 2}},
    {.name = "Clock_Frequency",
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "frequency", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_GROUP, .offset = 12, .bit_width = 32, .scale = 1.0, .min_value = 0.0, .max_value = 1000000000.0},
     .group = "FPGA_BoardHealth",
     .valid_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .offset = 8, .mask = 0x18, .value = 0x18},
     .run_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 4, .mask = 0x40000000, .value = 0x40000000}},
    {.name = "Uptime",
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "time", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_GROUP, .offset = 16, .bit_width = 32, .scale = 1.0, .min_value = 0.0, .max_value = 4294967295.0},
     .group = "FPGA_BoardHealth"},
};

static const struct nsm_fpga_command setup_FPGA_BoardHealth[] = {
    {.op = NSM_FPGA_OP_READ32, .station = 71, .u = {.csr = {0, 0}}, .expect = {.mask = 0xffffffff, .value = 0x31544c48}, .on_expect_fail = NSM_FPGA_END_GROUP, .group_state = NSM_FPGA_STATE_UNAVAILABLE_OFFLINE, .group_health = NSM_FPGA_HEALTH_WARNING},
    {.op = NSM_FPGA_OP_READ32, .station = 71, .capture = NSM_FPGA_BUF_GROUP, .u = {.csr = {4, 0}}},
    {.op = NSM_FPGA_OP_READ32, .station = 71, .capture = NSM_FPGA_BUF_GROUP, .u = {.csr = {0x10, 0}}},
    {.op = NSM_FPGA_OP_READ32, .station = 71, .capture = NSM_FPGA_BUF_GROUP, .u = {.csr = {0x18, 0}}},
    {.op = NSM_FPGA_OP_READ32, .station = 71, .capture = NSM_FPGA_BUF_GROUP, .u = {.csr = {0x1c, 0}}},
    {.op = NSM_FPGA_OP_READ32, .station = 71, .capture = NSM_FPGA_BUF_GROUP, .u = {.csr = {0x38, 0}}},
};

static const struct nsm_fpga_group groups_health[] = {
    {.name = "FPGA_BoardHealth",
     .setup = setup_FPGA_BoardHealth,
     .setup_count = sizeof(setup_FPGA_BoardHealth) / sizeof(setup_FPGA_BoardHealth[0])},
};

extern const struct nsm_fpga_part nsm_fpga_part_health;
const struct nsm_fpga_part nsm_fpga_part_health = {
    .rules = rules_health,
    .rule_count = sizeof(rules_health) / sizeof(rules_health[0]),
    .groups = groups_health,
    .group_count = sizeof(groups_health) / sizeof(groups_health[0]),
};
