// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
#include "fpga/fpga-tables.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <utility>

namespace
{
static std::array<uint8_t, 64> moduleGroup(uint8_t flags, uint8_t monitors,
					   uint8_t laneMonitors)
{
	std::array<uint8_t, 64> group{};
	group[11] = monitors;
	group[12] = laneMonitors;
	group[13] = flags;
	return group;
}

// Monitor group: 2 flags, 3 and 4 temperature, 5 and 6 supply voltage
static std::array<uint8_t, 8> monitorGroup(uint8_t flags, uint16_t temp,
					   uint16_t volt)
{
	return {0x01,
		0xed,
		flags,
		static_cast<uint8_t>(temp >> 8),
		static_cast<uint8_t>(temp & 0xff),
		static_cast<uint8_t>(volt >> 8),
		static_cast<uint8_t>(volt & 0xff),
		0};
}

template <size_t N>
static void expectState(const nsm_fpga_rule *rule,
			const std::array<uint8_t, N> &group, uint8_t state,
			uint8_t health)
{
	uint32_t word = 0;
	uint8_t gotState = 0;
	uint8_t gotHealth = 0;
	ASSERT_TRUE(nsm_fpga_rule_word(rule, nullptr, 0, group.data(),
				       group.size(), &word));
	ASSERT_TRUE(nsm_fpga_decode_state(rule, word, &gotState, &gotHealth));
	EXPECT_EQ(gotState, state);
	EXPECT_EQ(gotHealth, health);
}
} // namespace

TEST(fpgaRulesOptics, everyRuleAndGroupIsValid)
{
	const auto *p0 = nsm_fpga_map_p0();
	for (int n = 0; n < 5; ++n) {
		for (const char *item : {"Supply_Voltage", "Temp_Alarm",
					 "Voltage_Alarm", "Tx_Bias"}) {
			const std::string name =
			    "Optics_" + std::to_string(n) + "_" + item;
			const auto *rule = nsm_fpga_find_rule(p0, name.c_str());
			ASSERT_NE(rule, nullptr) << name;
			EXPECT_TRUE(nsm_fpga_rule_valid(p0, rule)) << name;
		}
		const auto module = "Optics_" + std::to_string(n);
		const auto *group = nsm_fpga_find_group(p0, module.c_str());
		const auto *status =
		    nsm_fpga_find_group(p0, (module + "_Status").c_str());
		ASSERT_NE(group, nullptr);
		ASSERT_NE(status, nullptr);
		/* the lane vectors read in the status group */
		EXPECT_EQ(nsm_fpga_find_group(p0, (module + "_Lanes").c_str()),
			  nullptr);
		/* the monitor group skips the identifier and page 1 reads */
		EXPECT_LT(group->setup_count, status->setup_count);
		EXPECT_EQ(group->cleanup_count, 1u);
		for (const auto *g : {group, status}) {
			EXPECT_TRUE(nsm_fpga_commands_valid(p0, g->setup,
							    g->setup_count));
			EXPECT_TRUE(nsm_fpga_commands_valid(p0, g->cleanup,
							    g->cleanup_count));
		}
		for (const char *item :
		     {"", "_Power_Good", "_Module_State", "_Inventory"}) {
			const auto *rule =
			    nsm_fpga_find_rule(p0, (module + item).c_str());
			ASSERT_NE(rule, nullptr) << module << item;
			EXPECT_EQ(std::string(rule->group), module + "_Status");
		}
	}
}

TEST(fpgaRulesOptics, alarmsDecodeTheLatchedFlags)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *temp = nsm_fpga_find_rule(p0, "Optics_0_Temp_Alarm");
	const auto *volt = nsm_fpga_find_rule(p0, "Optics_4_Voltage_Alarm");
	ASSERT_NE(temp, nullptr);
	ASSERT_NE(volt, nullptr);
	EXPECT_STREQ(temp->group, "Optics_0");
	EXPECT_STREQ(volt->group, "Optics_4");
	expectState(temp, monitorGroup(0x00, 0x2180, 0x80e8),
		    NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK);
	expectState(temp, monitorGroup(0x01, 0x2180, 0x80e8),
		    NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL);
	expectState(temp, monitorGroup(0x08, 0x2180, 0x80e8),
		    NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_WARNING);
	expectState(volt, monitorGroup(0x20, 0x2180, 0x80e8),
		    NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL);
	expectState(volt, monitorGroup(0x44, 0x2180, 0x80e8),
		    NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_WARNING);
	/* a supply monitor that reads 0 gives no voltage alarm */
	const auto noVcc = monitorGroup(0, 0x2180, 0);
	EXPECT_FALSE(nsm_fpga_compare_holds(&volt->valid_if, nullptr, 0,
					    noVcc.data(), noVcc.size(), 0));
	EXPECT_TRUE(nsm_fpga_compare_holds(&temp->valid_if, nullptr, 0,
					   noVcc.data(), noVcc.size(), 0));
}

TEST(fpgaRulesOptics, supplyVoltageIsHundredMicrovoltsPerCount)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *rule = nsm_fpga_find_rule(p0, "Optics_2_Supply_Voltage");
	ASSERT_NE(rule, nullptr);
	EXPECT_EQ(rule->kind, NSM_FPGA_RULE_NUMERIC);
	EXPECT_STREQ(rule->numeric.sensor_type, "voltage");
	EXPECT_EQ(rule->command_count, 0u);
	EXPECT_STREQ(rule->group, "Optics_2");
	const auto group = monitorGroup(0, 0x2180, 0x80e8);
	double value = 0;
	ASSERT_TRUE(nsm_fpga_decode_numeric(
	    &rule->numeric, nullptr, 0, group.data(), group.size(), &value));
	EXPECT_NEAR(value, 3.3, 1e-6);
	EXPECT_TRUE(nsm_fpga_compare_holds(&rule->valid_if, nullptr, 0,
					   group.data(), group.size(), 0));
	/* a short group buffer gives no reading */
	EXPECT_FALSE(nsm_fpga_decode_numeric(&rule->numeric, nullptr, 0,
					     group.data(), 6, &value));
}

TEST(fpgaRulesOptics, txBiasAppliesTheModuleScalingFactor)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *rule = nsm_fpga_find_rule(p0, "Optics_3_Tx_Bias");
	ASSERT_NE(rule, nullptr);
	EXPECT_EQ(rule->kind, NSM_FPGA_RULE_ARRAY);
	EXPECT_EQ(rule->numeric.vector, NSM_FPGA_VECTOR_TX_BIAS);
	EXPECT_STREQ(rule->group, "Optics_3_Status");
	EXPECT_TRUE(nsm_fpga_rule_valid(p0, rule));
	const std::array<uint8_t, 16> lanes{0x0f, 0xa0, 0x61, 0xa8};
	/* byte 160 bits 3 and 4: 0 is 1x, 1 is 2x, 2 is 4x */
	for (auto [monitors, factor] :
	     {std::pair{uint8_t{0x01}, 1.0}, std::pair{uint8_t{0x09}, 2.0},
	      std::pair{uint8_t{0x11}, 4.0}}) {
		const auto group = moduleGroup(0, 0x03, monitors);
		double value = 0;
		ASSERT_TRUE(nsm_fpga_decode_element(
		    &rule->numeric, 0, lanes.data(), lanes.size(), group.data(),
		    group.size(), &value));
		EXPECT_NEAR(value, 8.0 * factor, 1e-6);
		ASSERT_TRUE(nsm_fpga_decode_element(
		    &rule->numeric, 1, lanes.data(), lanes.size(), group.data(),
		    group.size(), &value));
		EXPECT_NEAR(value, 50.0 * factor, 1e-6);
		EXPECT_TRUE(nsm_fpga_compare_holds(&rule->valid_if, nullptr, 0,
						   group.data(), group.size(),
						   0));
	}
	/* the reserved scaling code does not decode */
	const auto reserved = moduleGroup(0, 0x03, 0x19);
	double value = 0;
	EXPECT_FALSE(nsm_fpga_decode_element(&rule->numeric, 0, lanes.data(),
					     lanes.size(), reserved.data(),
					     reserved.size(), &value));
	/* without the bias monitor no vector is published */
	const auto none = moduleGroup(0, 0x03, 0x18);
	EXPECT_FALSE(nsm_fpga_compare_holds(&rule->valid_if, nullptr, 0,
					    none.data(), none.size(), 0));
}
