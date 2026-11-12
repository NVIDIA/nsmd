// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
#include "fpga/fpga-tables.h"

#include <cstdint>
#include <cstring>

#include <gtest/gtest.h>

extern "C" const struct nsm_fpga_part nsm_fpga_part_health;

namespace
{
// Decode a state rule from a BOARD_STATUS_LO word that follows CAPTURE
bool decodeStatus(const nsm_fpga_rule *rule, uint32_t status, uint8_t &state,
		  uint8_t &health)
{
	uint8_t group[16] = {};
	std::memcpy(group + 4, &status, sizeof(status));
	if (!nsm_fpga_compare_holds(&rule->valid_if, nullptr, 0, group,
				    sizeof(group), 0)) {
		return false;
	}
	uint32_t word = 0;
	if (!nsm_fpga_rule_word(rule, nullptr, 0, group, sizeof(group),
				&word)) {
		return false;
	}
	nsm_fpga_decode_state(rule, word, &state, &health);
	return true;
}
} // namespace

TEST(fpgaRulesHealth, partHoldsPllLocksFrequencyAndUptime)
{
	EXPECT_EQ(nsm_fpga_part_health.rule_count, 15u);
	ASSERT_EQ(nsm_fpga_part_health.group_count, 1u);
	const auto &group = nsm_fpga_part_health.groups[0];
	EXPECT_STREQ(group.name, "FPGA_BoardHealth");
	ASSERT_EQ(group.setup_count, 6u);
	for (size_t i = 0; i < group.setup_count; ++i) {
		EXPECT_EQ(group.setup[i].station, 71);
		EXPECT_EQ(group.setup[i].op, NSM_FPGA_OP_READ32);
	}
	EXPECT_EQ(group.setup[1].u.csr.address, 0x04u);
	EXPECT_EQ(group.setup[1].capture, NSM_FPGA_BUF_GROUP);
	EXPECT_EQ(group.setup[5].u.csr.address, 0x38u);
}

TEST(fpgaRulesHealth, everyRuleIsValidOnTheMap)
{
	const auto *p0 = nsm_fpga_map_p0();
	for (size_t i = 0; i < nsm_fpga_part_health.rule_count; ++i) {
		EXPECT_TRUE(
		    nsm_fpga_rule_valid(p0, &nsm_fpga_part_health.rules[i]))
		    << nsm_fpga_part_health.rules[i].name;
	}
	EXPECT_TRUE(
	    nsm_fpga_word_legal(p0, 71, NSM_FPGA_OP_READ32, 0x1c, 0, 0xf));
	EXPECT_TRUE(
	    nsm_fpga_word_legal(p0, 71, NSM_FPGA_OP_READ32, 0x38, 0, 0xf));
	EXPECT_FALSE(
	    nsm_fpga_word_legal(p0, 71, NSM_FPGA_OP_READ32, 0x3c, 0, 0xf));
	/* the station takes whole words only */
	EXPECT_FALSE(
	    nsm_fpga_word_legal(p0, 71, NSM_FPGA_OP_READ32, 0x04, 0, 0x1));
}

TEST(fpgaRulesHealth, mainPllNeedsAFilledSnapshot)
{
	const auto *rule =
	    nsm_fpga_find_rule(nsm_fpga_map_p0(), "HGX_FPGA_0_Main_PLL_Lock");
	ASSERT_NE(rule, nullptr);
	uint8_t state = 0;
	uint8_t health = 0;
	EXPECT_FALSE(decodeStatus(rule, 0, state, health));
	ASSERT_TRUE(decodeStatus(rule, 0x3, state, health));
	EXPECT_EQ(state, NSM_FPGA_STATE_ENABLED);
	EXPECT_EQ(health, NSM_FPGA_HEALTH_OK);
	ASSERT_TRUE(decodeStatus(rule, 0x2, state, health));
	EXPECT_EQ(state, NSM_FPGA_STATE_FAULT);
	EXPECT_EQ(health, NSM_FPGA_HEALTH_CRITICAL);
}

TEST(fpgaRulesHealth, tilePllFollowsPresenceThenLock)
{
	const auto *rule = nsm_fpga_find_rule(nsm_fpga_map_p0(),
					      "HGX_FPGA_1_Tile_PLL_11_Lock");
	ASSERT_NE(rule, nullptr);
	uint8_t state = 0;
	uint8_t health = 0;
	ASSERT_TRUE(decodeStatus(rule, 0x3, state, health));
	EXPECT_EQ(state, NSM_FPGA_STATE_ABSENT);
	EXPECT_EQ(health, NSM_FPGA_HEALTH_OK);
	ASSERT_TRUE(
	    decodeStatus(rule, 0x3 | 1u << 26 | 1u << 14, state, health));
	EXPECT_EQ(state, NSM_FPGA_STATE_ENABLED);
	ASSERT_TRUE(decodeStatus(rule, 0x3 | 1u << 26, state, health));
	EXPECT_EQ(state, NSM_FPGA_STATE_FAULT);
	EXPECT_EQ(health, NSM_FPGA_HEALTH_CRITICAL);
}

TEST(fpgaRulesHealth, frequencyNeedsAFreshMeasurement)
{
	const auto *rule =
	    nsm_fpga_find_rule(nsm_fpga_map_p0(), "HGX_FPGA_0_Clock_Frequency");
	ASSERT_NE(rule, nullptr);
	EXPECT_STREQ(rule->numeric.sensor_type, "frequency");
	uint8_t group[16] = {};
	const uint32_t hz = 250000000;
	std::memcpy(group + 12, &hz, sizeof(hz));
	/* CAPTURE bit 30 marks the PCIe fields valid */
	EXPECT_FALSE(nsm_fpga_compare_holds(&rule->run_if, nullptr, 0, group,
					    sizeof(group), 0));
	group[3] = 0x40;
	EXPECT_TRUE(nsm_fpga_compare_holds(&rule->run_if, nullptr, 0, group,
					   sizeof(group), 0));
	/* ready without fresh is a stale measurement */
	group[8] = 0x8;
	EXPECT_FALSE(nsm_fpga_compare_holds(&rule->valid_if, nullptr, 0, group,
					    sizeof(group), 0));
	group[8] = 0x10;
	EXPECT_FALSE(nsm_fpga_compare_holds(&rule->valid_if, nullptr, 0, group,
					    sizeof(group), 0));
	/* the reference difference bits do not affect the frequency */
	for (const uint8_t status : {0x18, 0x19, 0x1a, 0x1c, 0x1f}) {
		group[8] = status;
		EXPECT_TRUE(nsm_fpga_compare_holds(&rule->valid_if, nullptr, 0,
						   group, sizeof(group), 0));
	}
	double value = 0;
	ASSERT_TRUE(nsm_fpga_decode_numeric(&rule->numeric, nullptr, 0, group,
					    sizeof(group), &value));
	EXPECT_DOUBLE_EQ(value, 250000000.0);
}

TEST(fpgaRulesHealth, uptimeIsTheLiveSecondsWord)
{
	const auto *rule =
	    nsm_fpga_find_rule(nsm_fpga_map_p0(), "HGX_FPGA_0_Uptime");
	ASSERT_NE(rule, nullptr);
	EXPECT_STREQ(rule->numeric.sensor_type, "time");
	/* capture, status, clock status, frequency and the uptime seconds */
	uint8_t group[20] = {};
	const uint32_t seconds = 234557;
	std::memcpy(group + 16, &seconds, sizeof(seconds));
	double value = 0;
	ASSERT_TRUE(nsm_fpga_decode_numeric(&rule->numeric, nullptr, 0, group,
					    sizeof(group), &value));
	EXPECT_DOUBLE_EQ(value, 234557.0);
	/* the live word needs no snapshot, so a timed out capture keeps it */
	EXPECT_EQ(rule->valid_if.buffer, NSM_FPGA_BUF_NONE);
	EXPECT_EQ(rule->run_if.buffer, NSM_FPGA_BUF_NONE);
	const uint32_t top = 0xffffffff;
	std::memcpy(group + 16, &top, sizeof(top));
	ASSERT_TRUE(nsm_fpga_decode_numeric(&rule->numeric, nullptr, 0, group,
					    sizeof(group), &value));
	EXPECT_DOUBLE_EQ(value, 4294967295.0);
	EXPECT_FALSE(nsm_fpga_decode_numeric(&rule->numeric, nullptr, 0, group,
					     19, &value));
}
