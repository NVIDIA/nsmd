// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
/* clang-format off */
/* Generated from fpga-rules-lp30-pdb.rows by gen-fpga-rules.py, do not edit. */
#include "fpga-tables.h"

#include <math.h>

static const struct nsm_fpga_command rows_PDB_Rail_0_Power_Good[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .u = {.xfer = {0x55, {0x79, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_state_entry states_PDB_Rail_0_Power_Good[] = {
    {0x800, 0x800, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
    {0x20, 0x20, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {0x10, 0x10, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {8, 8, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {4, 4, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {0, 0, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
};

static const struct nsm_fpga_state_entry states_PDB_Rail_0_Under_Voltage[] = {
    {8, 8, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {0, 0, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
};

static const struct nsm_fpga_state_entry states_PDB_Rail_0_Over_Voltage[] = {
    {0x20, 0x20, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {0, 0, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
};

static const struct nsm_fpga_state_entry states_PDB_Rail_0_Over_Current[] = {
    {0x10, 0x10, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {0, 0, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
};

static const struct nsm_fpga_state_entry states_PDB_Rail_0_Over_Temperature[] = {
    {4, 4, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
    {0, 0, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
};

static const struct nsm_fpga_command rows_PDB_Rail_1_Power_Good[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .u = {.xfer = {0x56, {0x79, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_2_Power_Good[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .u = {.xfer = {0x57, {0x79, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_3_Power_Good[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .u = {.xfer = {0x58, {0x79, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_4_Power_Good[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .u = {.xfer = {0x59, {0x79, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_5_Power_Good[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .u = {.xfer = {0x5a, {0x79, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_0_Input_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0x88, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_0_Output_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_0_Temp[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0x8d, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_1_Input_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0x88, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_1_Output_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_1_Temp[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0x8d, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_2_Input_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0x88, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_2_Output_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_2_Temp[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0x8d, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_3_Input_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0x88, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_3_Output_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_3_Temp[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0x8d, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_4_Input_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0x88, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_4_Output_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_4_Temp[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0x8d, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_5_Input_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0x88, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_5_Output_Voltage[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_5_Temp[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0x8d, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_0_Current[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0x8c, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_0_Input_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0x97, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_0_Output_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0x8c, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x55, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_1_Current[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0x8c, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_1_Input_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0x97, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_1_Output_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0x8c, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x56, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_2_Current[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0x8c, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_2_Input_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0x97, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_2_Output_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0x8c, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x57, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_3_Current[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0x8c, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_3_Input_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0x97, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_3_Output_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0x8c, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x58, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_4_Current[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0x8c, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_4_Input_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0x97, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_4_Output_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0x8c, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x59, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_5_Current[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0x8c, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_5_Input_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0x97, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_command rows_PDB_Rail_5_Output_Power[] = {
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0xd5, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0x8c, 0, 0}, 1, 2, 0, 0}}},
    {.op = NSM_FPGA_OP_I2C_XFER, .station = 2, .capture = NSM_FPGA_BUF_ITEM, .u = {.xfer = {0x5a, {0x8b, 0, 0}, 1, 2, 0, 0}}},
};

static const struct nsm_fpga_rule rules_pdb[] = {
    {.name = "PDB_Rail_0_Power_Good",
     .commands = rows_PDB_Rail_0_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_0_Power_Good) / sizeof(rows_PDB_Rail_0_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Power_Good,
     .state_count = sizeof(states_PDB_Rail_0_Power_Good) / sizeof(states_PDB_Rail_0_Power_Good[0])},
    {.name = "PDB_Rail_0_Under_Voltage",
     .commands = rows_PDB_Rail_0_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_0_Power_Good) / sizeof(rows_PDB_Rail_0_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Under_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Under_Voltage) / sizeof(states_PDB_Rail_0_Under_Voltage[0])},
    {.name = "PDB_Rail_0_Over_Voltage",
     .commands = rows_PDB_Rail_0_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_0_Power_Good) / sizeof(rows_PDB_Rail_0_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Over_Voltage) / sizeof(states_PDB_Rail_0_Over_Voltage[0])},
    {.name = "PDB_Rail_0_Over_Current",
     .commands = rows_PDB_Rail_0_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_0_Power_Good) / sizeof(rows_PDB_Rail_0_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Current,
     .state_count = sizeof(states_PDB_Rail_0_Over_Current) / sizeof(states_PDB_Rail_0_Over_Current[0])},
    {.name = "PDB_Rail_0_Over_Temperature",
     .commands = rows_PDB_Rail_0_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_0_Power_Good) / sizeof(rows_PDB_Rail_0_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Temperature,
     .state_count = sizeof(states_PDB_Rail_0_Over_Temperature) / sizeof(states_PDB_Rail_0_Over_Temperature[0])},
    {.name = "PDB_Rail_1_Power_Good",
     .commands = rows_PDB_Rail_1_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_1_Power_Good) / sizeof(rows_PDB_Rail_1_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Power_Good,
     .state_count = sizeof(states_PDB_Rail_0_Power_Good) / sizeof(states_PDB_Rail_0_Power_Good[0])},
    {.name = "PDB_Rail_1_Under_Voltage",
     .commands = rows_PDB_Rail_1_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_1_Power_Good) / sizeof(rows_PDB_Rail_1_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Under_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Under_Voltage) / sizeof(states_PDB_Rail_0_Under_Voltage[0])},
    {.name = "PDB_Rail_1_Over_Voltage",
     .commands = rows_PDB_Rail_1_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_1_Power_Good) / sizeof(rows_PDB_Rail_1_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Over_Voltage) / sizeof(states_PDB_Rail_0_Over_Voltage[0])},
    {.name = "PDB_Rail_1_Over_Current",
     .commands = rows_PDB_Rail_1_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_1_Power_Good) / sizeof(rows_PDB_Rail_1_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Current,
     .state_count = sizeof(states_PDB_Rail_0_Over_Current) / sizeof(states_PDB_Rail_0_Over_Current[0])},
    {.name = "PDB_Rail_1_Over_Temperature",
     .commands = rows_PDB_Rail_1_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_1_Power_Good) / sizeof(rows_PDB_Rail_1_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Temperature,
     .state_count = sizeof(states_PDB_Rail_0_Over_Temperature) / sizeof(states_PDB_Rail_0_Over_Temperature[0])},
    {.name = "PDB_Rail_2_Power_Good",
     .commands = rows_PDB_Rail_2_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_2_Power_Good) / sizeof(rows_PDB_Rail_2_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Power_Good,
     .state_count = sizeof(states_PDB_Rail_0_Power_Good) / sizeof(states_PDB_Rail_0_Power_Good[0])},
    {.name = "PDB_Rail_2_Under_Voltage",
     .commands = rows_PDB_Rail_2_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_2_Power_Good) / sizeof(rows_PDB_Rail_2_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Under_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Under_Voltage) / sizeof(states_PDB_Rail_0_Under_Voltage[0])},
    {.name = "PDB_Rail_2_Over_Voltage",
     .commands = rows_PDB_Rail_2_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_2_Power_Good) / sizeof(rows_PDB_Rail_2_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Over_Voltage) / sizeof(states_PDB_Rail_0_Over_Voltage[0])},
    {.name = "PDB_Rail_2_Over_Current",
     .commands = rows_PDB_Rail_2_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_2_Power_Good) / sizeof(rows_PDB_Rail_2_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Current,
     .state_count = sizeof(states_PDB_Rail_0_Over_Current) / sizeof(states_PDB_Rail_0_Over_Current[0])},
    {.name = "PDB_Rail_2_Over_Temperature",
     .commands = rows_PDB_Rail_2_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_2_Power_Good) / sizeof(rows_PDB_Rail_2_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Temperature,
     .state_count = sizeof(states_PDB_Rail_0_Over_Temperature) / sizeof(states_PDB_Rail_0_Over_Temperature[0])},
    {.name = "PDB_Rail_3_Power_Good",
     .commands = rows_PDB_Rail_3_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_3_Power_Good) / sizeof(rows_PDB_Rail_3_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Power_Good,
     .state_count = sizeof(states_PDB_Rail_0_Power_Good) / sizeof(states_PDB_Rail_0_Power_Good[0])},
    {.name = "PDB_Rail_3_Under_Voltage",
     .commands = rows_PDB_Rail_3_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_3_Power_Good) / sizeof(rows_PDB_Rail_3_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Under_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Under_Voltage) / sizeof(states_PDB_Rail_0_Under_Voltage[0])},
    {.name = "PDB_Rail_3_Over_Voltage",
     .commands = rows_PDB_Rail_3_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_3_Power_Good) / sizeof(rows_PDB_Rail_3_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Over_Voltage) / sizeof(states_PDB_Rail_0_Over_Voltage[0])},
    {.name = "PDB_Rail_3_Over_Current",
     .commands = rows_PDB_Rail_3_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_3_Power_Good) / sizeof(rows_PDB_Rail_3_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Current,
     .state_count = sizeof(states_PDB_Rail_0_Over_Current) / sizeof(states_PDB_Rail_0_Over_Current[0])},
    {.name = "PDB_Rail_3_Over_Temperature",
     .commands = rows_PDB_Rail_3_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_3_Power_Good) / sizeof(rows_PDB_Rail_3_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Temperature,
     .state_count = sizeof(states_PDB_Rail_0_Over_Temperature) / sizeof(states_PDB_Rail_0_Over_Temperature[0])},
    {.name = "PDB_Rail_4_Power_Good",
     .commands = rows_PDB_Rail_4_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_4_Power_Good) / sizeof(rows_PDB_Rail_4_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Power_Good,
     .state_count = sizeof(states_PDB_Rail_0_Power_Good) / sizeof(states_PDB_Rail_0_Power_Good[0])},
    {.name = "PDB_Rail_4_Under_Voltage",
     .commands = rows_PDB_Rail_4_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_4_Power_Good) / sizeof(rows_PDB_Rail_4_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Under_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Under_Voltage) / sizeof(states_PDB_Rail_0_Under_Voltage[0])},
    {.name = "PDB_Rail_4_Over_Voltage",
     .commands = rows_PDB_Rail_4_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_4_Power_Good) / sizeof(rows_PDB_Rail_4_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Over_Voltage) / sizeof(states_PDB_Rail_0_Over_Voltage[0])},
    {.name = "PDB_Rail_4_Over_Current",
     .commands = rows_PDB_Rail_4_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_4_Power_Good) / sizeof(rows_PDB_Rail_4_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Current,
     .state_count = sizeof(states_PDB_Rail_0_Over_Current) / sizeof(states_PDB_Rail_0_Over_Current[0])},
    {.name = "PDB_Rail_4_Over_Temperature",
     .commands = rows_PDB_Rail_4_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_4_Power_Good) / sizeof(rows_PDB_Rail_4_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Temperature,
     .state_count = sizeof(states_PDB_Rail_0_Over_Temperature) / sizeof(states_PDB_Rail_0_Over_Temperature[0])},
    {.name = "PDB_Rail_5_Power_Good",
     .commands = rows_PDB_Rail_5_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_5_Power_Good) / sizeof(rows_PDB_Rail_5_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Power_Good,
     .state_count = sizeof(states_PDB_Rail_0_Power_Good) / sizeof(states_PDB_Rail_0_Power_Good[0])},
    {.name = "PDB_Rail_5_Under_Voltage",
     .commands = rows_PDB_Rail_5_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_5_Power_Good) / sizeof(rows_PDB_Rail_5_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Under_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Under_Voltage) / sizeof(states_PDB_Rail_0_Under_Voltage[0])},
    {.name = "PDB_Rail_5_Over_Voltage",
     .commands = rows_PDB_Rail_5_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_5_Power_Good) / sizeof(rows_PDB_Rail_5_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Voltage,
     .state_count = sizeof(states_PDB_Rail_0_Over_Voltage) / sizeof(states_PDB_Rail_0_Over_Voltage[0])},
    {.name = "PDB_Rail_5_Over_Current",
     .commands = rows_PDB_Rail_5_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_5_Power_Good) / sizeof(rows_PDB_Rail_5_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Current,
     .state_count = sizeof(states_PDB_Rail_0_Over_Current) / sizeof(states_PDB_Rail_0_Over_Current[0])},
    {.name = "PDB_Rail_5_Over_Temperature",
     .commands = rows_PDB_Rail_5_Power_Good,
     .command_count = sizeof(rows_PDB_Rail_5_Power_Good) / sizeof(rows_PDB_Rail_5_Power_Good[0]),
     .kind = NSM_FPGA_RULE_STATE,
     .group = "PDB",
     .states = states_PDB_Rail_0_Over_Temperature,
     .state_count = sizeof(states_PDB_Rail_0_Over_Temperature) / sizeof(states_PDB_Rail_0_Over_Temperature[0])},
    {.name = "PDB_Rail_0_Input_Voltage",
     .commands = rows_PDB_Rail_0_Input_Voltage,
     .command_count = sizeof(rows_PDB_Rail_0_Input_Voltage) / sizeof(rows_PDB_Rail_0_Input_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_0_Output_Voltage",
     .commands = rows_PDB_Rail_0_Output_Voltage,
     .command_count = sizeof(rows_PDB_Rail_0_Output_Voltage) / sizeof(rows_PDB_Rail_0_Output_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_0_Temp",
     .commands = rows_PDB_Rail_0_Temp,
     .command_count = sizeof(rows_PDB_Rail_0_Temp) / sizeof(rows_PDB_Rail_0_Temp[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "temperature", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.19230769230769232, .bias = -275.40384615384613, .min_value = -40.0, .max_value = 150.0},
     .group = "PDB"},
    {.name = "PDB_Rail_1_Input_Voltage",
     .commands = rows_PDB_Rail_1_Input_Voltage,
     .command_count = sizeof(rows_PDB_Rail_1_Input_Voltage) / sizeof(rows_PDB_Rail_1_Input_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_1_Output_Voltage",
     .commands = rows_PDB_Rail_1_Output_Voltage,
     .command_count = sizeof(rows_PDB_Rail_1_Output_Voltage) / sizeof(rows_PDB_Rail_1_Output_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_1_Temp",
     .commands = rows_PDB_Rail_1_Temp,
     .command_count = sizeof(rows_PDB_Rail_1_Temp) / sizeof(rows_PDB_Rail_1_Temp[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "temperature", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.19230769230769232, .bias = -275.40384615384613, .min_value = -40.0, .max_value = 150.0},
     .group = "PDB"},
    {.name = "PDB_Rail_2_Input_Voltage",
     .commands = rows_PDB_Rail_2_Input_Voltage,
     .command_count = sizeof(rows_PDB_Rail_2_Input_Voltage) / sizeof(rows_PDB_Rail_2_Input_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_2_Output_Voltage",
     .commands = rows_PDB_Rail_2_Output_Voltage,
     .command_count = sizeof(rows_PDB_Rail_2_Output_Voltage) / sizeof(rows_PDB_Rail_2_Output_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_2_Temp",
     .commands = rows_PDB_Rail_2_Temp,
     .command_count = sizeof(rows_PDB_Rail_2_Temp) / sizeof(rows_PDB_Rail_2_Temp[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "temperature", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.19230769230769232, .bias = -275.40384615384613, .min_value = -40.0, .max_value = 150.0},
     .group = "PDB"},
    {.name = "PDB_Rail_3_Input_Voltage",
     .commands = rows_PDB_Rail_3_Input_Voltage,
     .command_count = sizeof(rows_PDB_Rail_3_Input_Voltage) / sizeof(rows_PDB_Rail_3_Input_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_3_Output_Voltage",
     .commands = rows_PDB_Rail_3_Output_Voltage,
     .command_count = sizeof(rows_PDB_Rail_3_Output_Voltage) / sizeof(rows_PDB_Rail_3_Output_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_3_Temp",
     .commands = rows_PDB_Rail_3_Temp,
     .command_count = sizeof(rows_PDB_Rail_3_Temp) / sizeof(rows_PDB_Rail_3_Temp[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "temperature", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.19230769230769232, .bias = -275.40384615384613, .min_value = -40.0, .max_value = 150.0},
     .group = "PDB"},
    {.name = "PDB_Rail_4_Input_Voltage",
     .commands = rows_PDB_Rail_4_Input_Voltage,
     .command_count = sizeof(rows_PDB_Rail_4_Input_Voltage) / sizeof(rows_PDB_Rail_4_Input_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_4_Output_Voltage",
     .commands = rows_PDB_Rail_4_Output_Voltage,
     .command_count = sizeof(rows_PDB_Rail_4_Output_Voltage) / sizeof(rows_PDB_Rail_4_Output_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_4_Temp",
     .commands = rows_PDB_Rail_4_Temp,
     .command_count = sizeof(rows_PDB_Rail_4_Temp) / sizeof(rows_PDB_Rail_4_Temp[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "temperature", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.19230769230769232, .bias = -275.40384615384613, .min_value = -40.0, .max_value = 150.0},
     .group = "PDB"},
    {.name = "PDB_Rail_5_Input_Voltage",
     .commands = rows_PDB_Rail_5_Input_Voltage,
     .command_count = sizeof(rows_PDB_Rail_5_Input_Voltage) / sizeof(rows_PDB_Rail_5_Input_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_5_Output_Voltage",
     .commands = rows_PDB_Rail_5_Output_Voltage,
     .command_count = sizeof(rows_PDB_Rail_5_Output_Voltage) / sizeof(rows_PDB_Rail_5_Output_Voltage[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "voltage", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.02149151085321298, .min_value = 0.0, .max_value = 88.0},
     .group = "PDB"},
    {.name = "PDB_Rail_5_Temp",
     .commands = rows_PDB_Rail_5_Temp,
     .command_count = sizeof(rows_PDB_Rail_5_Temp) / sizeof(rows_PDB_Rail_5_Temp[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "temperature", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .scale = 0.19230769230769232, .bias = -275.40384615384613, .min_value = -40.0, .max_value = 150.0},
     .group = "PDB"},
    {.name = "PDB_Rail_0_Current",
     .commands = rows_PDB_Rail_0_Current,
     .command_count = sizeof(rows_PDB_Rail_0_Current) / sizeof(rows_PDB_Rail_0_Current[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "current", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 400.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_0_Input_Power",
     .commands = rows_PDB_Rail_0_Input_Power,
     .command_count = sizeof(rows_PDB_Rail_0_Input_Power) / sizeof(rows_PDB_Rail_0_Input_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.02374845635033723, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_0_Output_Power",
     .commands = rows_PDB_Rail_0_Output_Power,
     .command_count = sizeof(rows_PDB_Rail_0_Output_Power) / sizeof(rows_PDB_Rail_0_Output_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .factor = {.buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .offset = 4, .scale = 0.02149151085321298}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_1_Current",
     .commands = rows_PDB_Rail_1_Current,
     .command_count = sizeof(rows_PDB_Rail_1_Current) / sizeof(rows_PDB_Rail_1_Current[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "current", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 400.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_1_Input_Power",
     .commands = rows_PDB_Rail_1_Input_Power,
     .command_count = sizeof(rows_PDB_Rail_1_Input_Power) / sizeof(rows_PDB_Rail_1_Input_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.02374845635033723, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_1_Output_Power",
     .commands = rows_PDB_Rail_1_Output_Power,
     .command_count = sizeof(rows_PDB_Rail_1_Output_Power) / sizeof(rows_PDB_Rail_1_Output_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .factor = {.buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .offset = 4, .scale = 0.02149151085321298}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_2_Current",
     .commands = rows_PDB_Rail_2_Current,
     .command_count = sizeof(rows_PDB_Rail_2_Current) / sizeof(rows_PDB_Rail_2_Current[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "current", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 400.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_2_Input_Power",
     .commands = rows_PDB_Rail_2_Input_Power,
     .command_count = sizeof(rows_PDB_Rail_2_Input_Power) / sizeof(rows_PDB_Rail_2_Input_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.02374845635033723, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_2_Output_Power",
     .commands = rows_PDB_Rail_2_Output_Power,
     .command_count = sizeof(rows_PDB_Rail_2_Output_Power) / sizeof(rows_PDB_Rail_2_Output_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .factor = {.buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .offset = 4, .scale = 0.02149151085321298}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_3_Current",
     .commands = rows_PDB_Rail_3_Current,
     .command_count = sizeof(rows_PDB_Rail_3_Current) / sizeof(rows_PDB_Rail_3_Current[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "current", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 400.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_3_Input_Power",
     .commands = rows_PDB_Rail_3_Input_Power,
     .command_count = sizeof(rows_PDB_Rail_3_Input_Power) / sizeof(rows_PDB_Rail_3_Input_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.02374845635033723, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_3_Output_Power",
     .commands = rows_PDB_Rail_3_Output_Power,
     .command_count = sizeof(rows_PDB_Rail_3_Output_Power) / sizeof(rows_PDB_Rail_3_Output_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .factor = {.buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .offset = 4, .scale = 0.02149151085321298}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_4_Current",
     .commands = rows_PDB_Rail_4_Current,
     .command_count = sizeof(rows_PDB_Rail_4_Current) / sizeof(rows_PDB_Rail_4_Current[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "current", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 400.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_4_Input_Power",
     .commands = rows_PDB_Rail_4_Input_Power,
     .command_count = sizeof(rows_PDB_Rail_4_Input_Power) / sizeof(rows_PDB_Rail_4_Input_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.02374845635033723, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_4_Output_Power",
     .commands = rows_PDB_Rail_4_Output_Power,
     .command_count = sizeof(rows_PDB_Rail_4_Output_Power) / sizeof(rows_PDB_Rail_4_Output_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .factor = {.buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .offset = 4, .scale = 0.02149151085321298}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_5_Current",
     .commands = rows_PDB_Rail_5_Current,
     .command_count = sizeof(rows_PDB_Rail_5_Current) / sizeof(rows_PDB_Rail_5_Current[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "current", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 400.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_5_Input_Power",
     .commands = rows_PDB_Rail_5_Input_Power,
     .command_count = sizeof(rows_PDB_Rail_5_Input_Power) / sizeof(rows_PDB_Rail_5_Input_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.02374845635033723, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
    {.name = "PDB_Rail_5_Output_Power",
     .commands = rows_PDB_Rail_5_Output_Power,
     .command_count = sizeof(rows_PDB_Rail_5_Output_Power) / sizeof(rows_PDB_Rail_5_Output_Power[0]),
     .kind = NSM_FPGA_RULE_NUMERIC,
     .numeric = {.sensor_type = "power", .format = NSM_FPGA_FORMAT_FIXED, .buffer = NSM_FPGA_BUF_ITEM, .offset = 2, .bit_width = 16, .scale = 0.004317043688482128, .per_milliohm = true, .scale_pow2 = {.buffer = NSM_FPGA_BUF_ITEM, .mask = 0xc0, .max_exponent = 2, .offset = 0}, .factor = {.buffer = NSM_FPGA_BUF_ITEM, .bit_width = 16, .is_signed = true, .offset = 4, .scale = 0.02149151085321298}, .min_value = 0.0, .max_value = 35000.0},
     .group = "PDB",
     .valid_if = {.buffer = NSM_FPGA_BUF_ITEM, .op = NSM_FPGA_CMP_GE, .width = 1, .mask = 0xc0, .value = 0x40}},
};

static const struct nsm_fpga_command setup_PDB[] = {
    {.op = NSM_FPGA_OP_READ32, .station = 72, .capture = NSM_FPGA_BUF_GROUP, .u = {.csr = {0xc, 0}}},
    {.op = NSM_FPGA_OP_READ32, .station = 72, .capture = NSM_FPGA_BUF_GROUP, .u = {.csr = {4, 0}}, .run_if = {.buffer = NSM_FPGA_BUF_GROUP, .width = 1, .mask = 0xff, .value = 0}},
    {.op = NSM_FPGA_OP_WRITE32, .station = 72, .u = {.csr = {8, 0x50444231}}, .run_if = {.buffer = NSM_FPGA_BUF_WORD, .mask = 9, .value = 9}},
    {.op = NSM_FPGA_OP_READ32, .station = 72, .u = {.csr = {0xc, 0}}, .expect = {.op = NSM_FPGA_CMP_LE, .mask = 0xff, .value = 1}, .on_expect_fail = NSM_FPGA_END_GROUP, .group_state = NSM_FPGA_STATE_UNAVAILABLE_OFFLINE, .group_health = NSM_FPGA_HEALTH_WARNING},
    {.op = NSM_FPGA_OP_READ32, .station = 72, .u = {.csr = {0xc, 0}}, .expect = {.mask = 0xff, .value = 1}, .on_expect_fail = NSM_FPGA_END_GROUP, .group_state = NSM_FPGA_STATE_UNAVAILABLE_OFFLINE, .group_health = NSM_FPGA_HEALTH_OK},
    {.op = NSM_FPGA_OP_READ32, .station = 72, .u = {.csr = {4, 0}}, .expect = {.mask = 0x10, .value = 0x10}, .on_expect_fail = NSM_FPGA_END_GROUP, .group_state = NSM_FPGA_STATE_UNAVAILABLE_OFFLINE, .group_health = NSM_FPGA_HEALTH_WARNING},
};

static const struct nsm_fpga_group groups_pdb[] = {
    {.name = "PDB",
     .setup = setup_PDB,
     .setup_count = sizeof(setup_PDB) / sizeof(setup_PDB[0])},
};

extern const struct nsm_fpga_part nsm_fpga_part_pdb;
const struct nsm_fpga_part nsm_fpga_part_pdb = {
    .rules = rules_pdb,
    .rule_count = sizeof(rules_pdb) / sizeof(rules_pdb[0]),
    .groups = groups_pdb,
    .group_count = sizeof(groups_pdb) / sizeof(groups_pdb[0]),
};
