// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
#include "fpga/fpga-tables.h"

#include <cstdint>
#include <string>
#include <utility>

#include <gtest/gtest.h>

extern "C" const struct nsm_fpga_part nsm_fpga_part_pdb;

TEST(fpgaRulesPdb, partHoldsElevenRulesPerRail)
{
	EXPECT_EQ(nsm_fpga_part_pdb.rule_count, 66u);
	EXPECT_EQ(nsm_fpga_part_pdb.group_count, 1u);
}

TEST(fpgaRulesPdb, groupClaimsAnUnclaimedSelectorAfterTheHandover)
{
	const auto *p0 = nsm_fpga_map_p0();
	ASSERT_EQ(nsm_fpga_part_pdb.group_count, 1u);
	const auto &group = nsm_fpga_part_pdb.groups[0];
	EXPECT_STREQ(group.name, "PDB");
	ASSERT_EQ(group.setup_count, 6u);
	for (size_t i = 0; i < group.setup_count; ++i) {
		EXPECT_EQ(group.setup[i].station, 72);
		EXPECT_EQ(group.setup[i].on_expect_fail,
			  i < 3 ? 0 : NSM_FPGA_END_GROUP);
	}
	/* CLAIM_RESULT at 0xc and STATUS at 0x4 into the group buffer */
	EXPECT_EQ(group.setup[0].op, NSM_FPGA_OP_READ32);
	EXPECT_EQ(group.setup[0].u.csr.address, 0x0cu);
	EXPECT_EQ(group.setup[0].capture, NSM_FPGA_BUF_GROUP);
	EXPECT_EQ(group.setup[1].op, NSM_FPGA_OP_READ32);
	EXPECT_EQ(group.setup[1].u.csr.address, 0x04u);
	EXPECT_EQ(group.setup[1].capture, NSM_FPGA_BUF_GROUP);
	EXPECT_EQ(group.setup[2].op, NSM_FPGA_OP_WRITE32);
	EXPECT_EQ(group.setup[2].u.csr.address, 0x08u);
	EXPECT_EQ(group.setup[2].u.csr.value, 0x50444231u);
	EXPECT_EQ(group.setup[3].op, NSM_FPGA_OP_READ32);
	EXPECT_EQ(group.setup[3].u.csr.address, 0x0cu);
	EXPECT_EQ(group.setup[4].op, NSM_FPGA_OP_READ32);
	EXPECT_EQ(group.setup[4].u.csr.address, 0x0cu);
	EXPECT_EQ(group.setup[5].op, NSM_FPGA_OP_READ32);
	EXPECT_EQ(group.setup[5].u.csr.address, 0x04u);
	EXPECT_TRUE(nsm_fpga_word_legal(p0, 72, NSM_FPGA_OP_WRITE32, 0x08,
					0x50444231, 0xf));
	EXPECT_TRUE(
	    nsm_fpga_word_legal(p0, 72, NSM_FPGA_OP_READ32, 0x0c, 0, 0xf));
	EXPECT_FALSE(
	    nsm_fpga_word_legal(p0, 72, NSM_FPGA_OP_READ32, 0x10, 0, 0xf));
	/* the claim goes out only for result 0, supported and bus idle */
	struct {
		uint8_t claimResult;
		uint32_t status;
		bool claims;
	} claimCases[] = {
	    {0, 0x09, true},  {0, 0x0d, true},	{0, 0x01, false},
	    {0, 0x08, false}, {1, 0x1f, false}, {2, 0x0d, false},
	};
	for (const auto &c : claimCases) {
		const uint8_t buf[4] = {c.claimResult, 0, 0, 0};
		const bool readsStatus = nsm_fpga_compare_holds(
		    &group.setup[1].run_if, nullptr, 0, buf, sizeof(buf), 0);
		EXPECT_EQ(readsStatus, c.claimResult == 0);
		/* a skipped status read leaves the claim result as the word */
		const uint32_t word = readsStatus ? c.status : c.claimResult;
		EXPECT_EQ(nsm_fpga_compare_holds(&group.setup[2].run_if,
						 nullptr, 0, buf, sizeof(buf),
						 word),
			  c.claims)
		    << int(c.claimResult) << " " << c.status;
	}
	/* the row that ends the group and its health, -1 reads the rails */
	struct {
		uint8_t claimResult;
		uint32_t status;
		int endsAt;
		uint8_t health;
	} cases[] = {
	    {0, 0x0f, 4, NSM_FPGA_HEALTH_OK},
	    {2, 0x1f, 3, NSM_FPGA_HEALTH_WARNING},
	    {1, 0x0f, 5, NSM_FPGA_HEALTH_WARNING},
	    {1, 0x1f, -1, 0},
	};
	for (const auto &c : cases) {
		int endsAt = -1;
		for (size_t i = 3; i < group.setup_count && endsAt < 0; ++i) {
			const uint32_t value =
			    i == 5 ? c.status : c.claimResult;
			if (!nsm_fpga_compare_holds(&group.setup[i].expect,
						    nullptr, 0, nullptr, 0,
						    value)) {
				endsAt = static_cast<int>(i);
			}
		}
		EXPECT_EQ(endsAt, c.endsAt) << int(c.claimResult);
		if (endsAt > 0) {
			EXPECT_EQ(group.setup[endsAt].group_state,
				  NSM_FPGA_STATE_UNAVAILABLE_OFFLINE);
			EXPECT_EQ(group.setup[endsAt].group_health, c.health);
		}
	}
}

namespace
{
/* The spec nsmd decodes with for an entry whose fitted shunt is microOhms */
nsm_fpga_numeric_spec withShunt(const nsm_fpga_numeric_spec &spec,
				double microOhms)
{
	auto scaled = spec;
	scaled.scale *= 1000.0 / microOhms;
	return scaled;
}
} // namespace

TEST(fpgaRulesPdb, currentAndPowerReadPerMilliohmAndAlwaysRun)
{
	const auto *p0 = nsm_fpga_map_p0();
	const std::pair<const char *, bool> items[] = {
	    {"Current", true},	       {"Input_Power", true},
	    {"Output_Power", true},    {"Input_Voltage", false},
	    {"Output_Voltage", false}, {"Temp", false}};
	for (int r = 0; r < 6; ++r) {
		for (const auto &[item, perMilliohm] : items) {
			const std::string name =
			    "PDB_Rail_" + std::to_string(r) + "_" + item;
			const auto *rule = nsm_fpga_find_rule(p0, name.c_str());
			ASSERT_NE(rule, nullptr) << name;
			EXPECT_EQ(rule->numeric.per_milliohm, perMilliohm)
			    << name;
			EXPECT_EQ(rule->run_if.buffer, NSM_FPGA_BUF_NONE)
			    << name;
		}
	}
}

TEST(fpgaRulesPdb, railPowerGoodIsOneStatusWordTransaction)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *rail =
	    nsm_fpga_find_rule(p0, "HGX_Chassis_0_PDB_Rail_5_Power_Good");
	ASSERT_NE(rail, nullptr);
	EXPECT_EQ(rail->kind, NSM_FPGA_RULE_STATE);
	EXPECT_STREQ(rail->group, "PDB");
	ASSERT_EQ(rail->command_count, 1u);
	EXPECT_EQ(rail->commands[0].op, NSM_FPGA_OP_I2C_XFER);
	EXPECT_EQ(rail->commands[0].station, 2);
	EXPECT_EQ(rail->commands[0].u.xfer.dev_addr, 0x5a);
	EXPECT_EQ(rail->commands[0].u.xfer.write_count, 1);
	EXPECT_EQ(rail->commands[0].u.xfer.write[0], 0x79);
	EXPECT_EQ(rail->commands[0].u.xfer.read_count, 2);
	EXPECT_EQ(rail->commands[0].capture, NSM_FPGA_BUF_NONE);
	/* bit 11 set is a critical fault, a fault bit on a good rail is
	 * Critical health, a clean word is Enabled and OK */
	struct {
		uint32_t word;
		uint8_t state;
		uint8_t health;
	} cases[] = {
	    {0x0000, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
	    {0x0800, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
	    {0x0820, NSM_FPGA_STATE_FAULT, NSM_FPGA_HEALTH_CRITICAL},
	    {0x0020, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
	    {0x0010, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
	    {0x0008, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
	    {0x0004, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_CRITICAL},
	    {0x0001, NSM_FPGA_STATE_ENABLED, NSM_FPGA_HEALTH_OK},
	};
	for (const auto &c : cases) {
		uint8_t state = 0;
		uint8_t health = 0;
		ASSERT_TRUE(
		    nsm_fpga_decode_state(rail, c.word, &state, &health));
		EXPECT_EQ(state, c.state);
		EXPECT_EQ(health, c.health);
	}
	EXPECT_TRUE(nsm_fpga_rule_valid(p0, rail));
	const auto *standby =
	    nsm_fpga_find_rule(p0, "HGX_Chassis_0_PDB_Rail_0_Power_Good");
	ASSERT_NE(standby, nullptr);
	EXPECT_EQ(standby->commands[0].u.xfer.dev_addr, 0x55);
}

TEST(fpgaRulesPdb, eachFaultIsOneStatusWordBit)
{
	const auto *p0 = nsm_fpga_map_p0();
	struct {
		const char *name;
		uint32_t bit;
	} faults[] = {
	    {"HGX_Chassis_0_PDB_Rail_2_Under_Voltage", 0x0008},
	    {"HGX_Chassis_0_PDB_Rail_2_Over_Voltage", 0x0020},
	    {"HGX_Chassis_0_PDB_Rail_2_Over_Current", 0x0010},
	    {"HGX_Chassis_0_PDB_Rail_2_Over_Temperature", 0x0004},
	};
	for (const auto &f : faults) {
		const auto *rule = nsm_fpga_find_rule(p0, f.name);
		ASSERT_NE(rule, nullptr);
		EXPECT_EQ(rule->kind, NSM_FPGA_RULE_STATE);
		EXPECT_STREQ(rule->group, "PDB");
		ASSERT_EQ(rule->command_count, 1u);
		EXPECT_EQ(rule->commands[0].u.xfer.dev_addr, 0x57);
		EXPECT_EQ(rule->commands[0].u.xfer.write[0], 0x79);
		EXPECT_TRUE(nsm_fpga_rule_valid(p0, rule));
		uint8_t state = 0;
		uint8_t health = 0;
		ASSERT_TRUE(
		    nsm_fpga_decode_state(rule, f.bit, &state, &health));
		EXPECT_EQ(state, NSM_FPGA_STATE_ENABLED);
		EXPECT_EQ(health, NSM_FPGA_HEALTH_CRITICAL);
		/* power good alone, or another fault bit, leaves this one OK */
		ASSERT_TRUE(nsm_fpga_decode_state(
		    rule, 0x0800 | (0x3c & ~f.bit), &state, &health));
		EXPECT_EQ(health, NSM_FPGA_HEALTH_OK);
	}
}

TEST(fpgaRulesPdb, railReadingsDecodeTheXdp712DirectFormat)
{
	const auto *p0 = nsm_fpga_map_p0();
	struct {
		const char *name;
		uint8_t command;
		const char *type;
		uint16_t raw;
		double expected;
	} cases[] = {
	    /* about 54 V: raw * 100 / 4653 */
	    {"PDB_Rail_0_Input_Voltage", 0x88, "voltage", 2513, 54.0082},
	    {"PDB_Rail_3_Output_Voltage", 0x8b, "voltage", 2512, 53.9867},
	    /* about 40 C: (1640 * 10 - 14321) / 52 */
	    {"PDB_Rail_5_Temp", 0x8d, "temperature", 1640, 39.9808},
	};
	for (const auto &c : cases) {
		const auto *rule = nsm_fpga_find_rule(p0, c.name);
		ASSERT_NE(rule, nullptr) << c.name;
		EXPECT_EQ(rule->kind, NSM_FPGA_RULE_NUMERIC);
		EXPECT_STREQ(rule->numeric.sensor_type, c.type);
		EXPECT_STREQ(rule->group, "PDB");
		ASSERT_EQ(rule->command_count, 1u);
		EXPECT_EQ(rule->commands[0].op, NSM_FPGA_OP_I2C_XFER);
		EXPECT_EQ(rule->commands[0].u.xfer.write[0], c.command);
		EXPECT_EQ(rule->commands[0].u.xfer.read_count, 2);
		EXPECT_EQ(rule->commands[0].capture, NSM_FPGA_BUF_ITEM);
		EXPECT_TRUE(nsm_fpga_rule_valid(p0, rule));
		const uint8_t item[2] = {static_cast<uint8_t>(c.raw & 0xff),
					 static_cast<uint8_t>(c.raw >> 8)};
		double value = 0;
		ASSERT_TRUE(nsm_fpga_decode_numeric(
		    &rule->numeric, item, sizeof(item), nullptr, 0, &value));
		EXPECT_NEAR(value, c.expected, 1e-3) << c.name;
	}
}

TEST(fpgaRulesPdb, railReadingsRejectOutOfRangeAndShortReplies)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *vin = nsm_fpga_find_rule(p0, "PDB_Rail_1_Input_Voltage");
	const auto *temp = nsm_fpga_find_rule(p0, "PDB_Rail_1_Temp");
	ASSERT_NE(vin, nullptr);
	ASSERT_NE(temp, nullptr);
	double value = 7.0;
	/* a negative word is below 0 V, 0x7fff is above 88 V */
	const uint8_t negative[2] = {0xff, 0xff};
	const uint8_t huge[2] = {0xff, 0x7f};
	EXPECT_FALSE(nsm_fpga_decode_numeric(&vin->numeric, negative, 2,
					     nullptr, 0, &value));
	EXPECT_FALSE(nsm_fpga_decode_numeric(&vin->numeric, huge, 2, nullptr, 0,
					     &value));
	/* 0x7fff is far above 150 C, raw 0 is far below -40 C */
	const uint8_t zero[2] = {0x00, 0x00};
	EXPECT_FALSE(nsm_fpga_decode_numeric(&temp->numeric, huge, 2, nullptr,
					     0, &value));
	EXPECT_FALSE(nsm_fpga_decode_numeric(&temp->numeric, zero, 2, nullptr,
					     0, &value));
	/* one byte cannot hold the 16-bit word */
	EXPECT_FALSE(nsm_fpga_decode_numeric(&vin->numeric, huge, 1, nullptr, 0,
					     &value));
	EXPECT_DOUBLE_EQ(value, 7.0);
}

TEST(fpgaRulesPdb, railCurrentAndPowerFollowShuntAndSenseRange)
{
	const auto *p0 = nsm_fpga_map_p0();
	struct {
		const char *name;
		uint8_t command;
		const char *type;
		uint8_t config;
		uint16_t raw;
		double microOhms;
		double expected;
	} cases[] = {
	    /* 25 mV, 0.15 milliohm: raw * 100 / (11582 * 0.15) */
	    {"PDB_Rail_1_Current", 0x8c, "current", 0x40, 1737, 150, 99.9827},
	    /* 50 mV doubles the reading of the same raw word */
	    {"PDB_Rail_4_Current", 0x8c, "current", 0x80, 1737, 150, 199.9655},
	    /* run rail, 0.3 milliohm, 25 mV */
	    {"PDB_Rail_5_Current", 0x8c, "current", 0x40, 3475, 300, 100.0115},
	    /* 25 mV, 0.15 milliohm: raw * 1000 / (21054 * 0.15) */
	    {"PDB_Rail_2_Input_Power", 0x97, "power", 0x40, 1579, 150, 500.0},
	    /* standby rail, 3 milliohm, words above 0x7fff stay positive */
	    {"PDB_Rail_0_Current", 0x8c, "current", 0x40, 34746, 3000, 100.0},
	    {"PDB_Rail_0_Input_Power", 0x97, "power", 0x40, 63162, 3000,
	     1000.0},
	};
	for (const auto &c : cases) {
		const auto *rule = nsm_fpga_find_rule(p0, c.name);
		ASSERT_NE(rule, nullptr) << c.name;
		EXPECT_EQ(rule->kind, NSM_FPGA_RULE_NUMERIC);
		EXPECT_STREQ(rule->numeric.sensor_type, c.type);
		EXPECT_STREQ(rule->group, "PDB");
		ASSERT_EQ(rule->command_count, 2u);
		EXPECT_EQ(rule->commands[0].u.xfer.write[0], 0xd5);
		EXPECT_EQ(rule->commands[0].u.xfer.read_count, 2);
		EXPECT_EQ(rule->commands[1].u.xfer.write[0], c.command);
		EXPECT_EQ(rule->commands[1].u.xfer.read_count, 2);
		EXPECT_TRUE(nsm_fpga_rule_valid(p0, rule));
		const uint8_t item[4] = {c.config, 0x00,
					 static_cast<uint8_t>(c.raw & 0xff),
					 static_cast<uint8_t>(c.raw >> 8)};
		EXPECT_TRUE(nsm_fpga_compare_holds(
		    &rule->valid_if, item, sizeof(item), nullptr, 0, 0));
		double value = 0;
		const auto spec = withShunt(rule->numeric, c.microOhms);
		ASSERT_TRUE(nsm_fpga_decode_numeric(&spec, item, sizeof(item),
						    nullptr, 0, &value));
		EXPECT_NEAR(value, c.expected, 0.05) << c.name;
	}
}

TEST(fpgaRulesPdb, railCurrentNeedsAKnownSenseRange)
{
	const auto *rule =
	    nsm_fpga_find_rule(nsm_fpga_map_p0(), "PDB_Rail_3_Current");
	ASSERT_NE(rule, nullptr);
	/* range 00 is not a sense range, 11 is past the exponent bound */
	uint8_t item[4] = {0x00, 0x00, 0x10, 0x00};
	EXPECT_FALSE(nsm_fpga_compare_holds(&rule->valid_if, item, sizeof(item),
					    nullptr, 0, 0));
	item[0] = 0xc0;
	double value = 7.0;
	EXPECT_FALSE(nsm_fpga_decode_numeric(&rule->numeric, item, sizeof(item),
					     nullptr, 0, &value));
	EXPECT_DOUBLE_EQ(value, 7.0);
}

TEST(fpgaRulesPdb, railOutputPowerIsCurrentTimesOutputVoltage)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *rule = nsm_fpga_find_rule(p0, "PDB_Rail_1_Output_Power");
	ASSERT_NE(rule, nullptr);
	EXPECT_EQ(rule->kind, NSM_FPGA_RULE_NUMERIC);
	EXPECT_STREQ(rule->numeric.sensor_type, "power");
	EXPECT_STREQ(rule->group, "PDB");
	EXPECT_TRUE(nsm_fpga_rule_valid(p0, rule));
	ASSERT_EQ(rule->command_count, 3u);
	EXPECT_EQ(rule->commands[0].u.xfer.write[0], 0xd5);
	EXPECT_EQ(rule->commands[1].u.xfer.write[0], 0x8c);
	EXPECT_EQ(rule->commands[2].u.xfer.write[0], 0x8b);
	/* 1737 is 99.98 A at 25 mV and 0.15 milliohm, VOUT 2512 is 53.99 V */
	uint8_t item[6] = {0x40, 0x00, 0xc9, 0x06, 0xd0, 0x09};
	EXPECT_TRUE(nsm_fpga_compare_holds(&rule->valid_if, item, sizeof(item),
					   nullptr, 0, 0));
	const auto spec = withShunt(rule->numeric, 150);
	double value = 0;
	ASSERT_TRUE(nsm_fpga_decode_numeric(&spec, item, sizeof(item), nullptr,
					    0, &value));
	EXPECT_NEAR(value, 99.9827 * 2512 * 100.0 / 4653, 0.05);
	/* a negative output voltage gives a negative power outside the range */
	item[5] = 0xf6;
	value = 7.0;
	EXPECT_FALSE(nsm_fpga_decode_numeric(&spec, item, sizeof(item), nullptr,
					     0, &value));
	EXPECT_DOUBLE_EQ(value, 7.0);
	/* a reply without the output voltage word does not decode */
	EXPECT_FALSE(nsm_fpga_decode_numeric(&rule->numeric, item, 4, nullptr,
					     0, &value));
	EXPECT_DOUBLE_EQ(value, 7.0);
}
