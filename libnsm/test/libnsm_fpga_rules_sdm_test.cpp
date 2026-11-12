// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
#include "fpga/fpga-tables.h"

#include <array>

#include <gtest/gtest.h>

extern "C" const struct nsm_fpga_part nsm_fpga_part_sdm;

TEST(fpgaRulesSdm, partHoldsTheRules)
{
	EXPECT_EQ(nsm_fpga_part_sdm.rule_count, 18u);
	EXPECT_EQ(nsm_fpga_part_sdm.group_count, 0u);
}

TEST(fpgaRulesSdm, chipIdRule)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *chipId = nsm_fpga_find_rule(p0, "HGX_FPGA_0_Chip_Id");
	ASSERT_NE(chipId, nullptr);
	ASSERT_EQ(chipId->command_count, 9u);
	EXPECT_EQ(chipId->commands[0].op, NSM_FPGA_OP_POP);
	EXPECT_EQ(chipId->commands[0].station, 37);
	EXPECT_EQ(chipId->commands[2].op, NSM_FPGA_OP_WRITE32);
	EXPECT_EQ(chipId->commands[2].u.csr.address, 4u);
	EXPECT_EQ(chipId->commands[2].u.csr.value, 0x07000012u);
	EXPECT_EQ(chipId->commands[4].expect.value, 0x07002000u);
	EXPECT_EQ(chipId->commands[6].capture, NSM_FPGA_BUF_ITEM);
	EXPECT_EQ(chipId->commands[8].capture, NSM_FPGA_BUF_ITEM);
	ASSERT_EQ(chipId->cleanup_count, 1u);
	EXPECT_EQ(chipId->cleanup[0].op, NSM_FPGA_OP_POP);
	EXPECT_EQ(chipId->kind, NSM_FPGA_RULE_IDENTITY);
	EXPECT_TRUE(nsm_fpga_rule_valid(p0, chipId));
}

TEST(fpgaRulesSdm, idcodeRule)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *idcode = nsm_fpga_find_rule(p0, "HGX_FPGA_1_Idcode");
	ASSERT_NE(idcode, nullptr);
	ASSERT_EQ(idcode->command_count, 7u);
	EXPECT_EQ(idcode->commands[0].op, NSM_FPGA_OP_POP);
	EXPECT_EQ(idcode->commands[2].u.csr.address, 4u);
	EXPECT_EQ(idcode->commands[2].u.csr.value, 0x07000010u);
	EXPECT_EQ(idcode->commands[4].expect.value, 0x07001000u);
	EXPECT_EQ(idcode->commands[6].capture, NSM_FPGA_BUF_ITEM);
	EXPECT_EQ(idcode->kind, NSM_FPGA_RULE_IDENTITY);
	EXPECT_TRUE(nsm_fpga_rule_valid(p0, idcode));
	size_t count = 0;
	const auto *fields = nsm_fpga_rule_identity(idcode, &count);
	ASSERT_EQ(count, 1u);
	EXPECT_EQ(fields[0].asset, NSM_FPGA_ASSET_MODEL);
	EXPECT_EQ(fields[0].length, 4);
	const std::array<uint8_t, 4> raw = {0xdd, 0x30, 0x4c, 0x03};
	char text[NSM_FPGA_IDENTITY_TEXT_MAX];
	ASSERT_TRUE(nsm_fpga_decode_identity(&fields[0], raw.data(), raw.size(),
					     nullptr, 0, text, sizeof(text)));
	EXPECT_STREQ(text, "0x034c30dd");
}

TEST(fpgaRulesSdm, voltageRuleUsesTheGuardedTwoWordQuery)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *volt = nsm_fpga_find_rule(p0, "HGX_FPGA_0_SDM_Voltage_0");
	ASSERT_NE(volt, nullptr);
	EXPECT_EQ(volt->kind, NSM_FPGA_RULE_NUMERIC);
	EXPECT_STREQ(volt->numeric.sensor_type, "voltage");
	EXPECT_STREQ(volt->group, "FPGA_Sdm_Voltage");
	/* GET_VOLTAGE header at offset 0, then channel mask 0x4 at offset 4 */
	bool header = false;
	bool argument = false;
	for (size_t i = 0; i < volt->command_count; ++i) {
		const auto &row = volt->commands[i];
		if (row.op != NSM_FPGA_OP_WRITE32) {
			continue;
		}
		header |=
		    row.u.csr.address == 0 && row.u.csr.value == 0x07001018u;
		argument |= row.u.csr.address == 4 && row.u.csr.value == 4u;
	}
	EXPECT_TRUE(header);
	EXPECT_TRUE(argument);
	EXPECT_TRUE(nsm_fpga_rule_valid(p0, volt));
	/* one unsigned 16.16 word: 0x0000cccd is 0.8 V */
	const std::array<uint8_t, 4> item{0xcd, 0xcc, 0x00, 0x00};
	double value = 0;
	ASSERT_TRUE(nsm_fpga_decode_numeric(&volt->numeric, item.data(),
					    item.size(), nullptr, 0, &value));
	EXPECT_NEAR(value, 0.8, 1e-4);
}

TEST(fpgaRulesSdm, temperatureRulesSendTheirLocationArgument)
{
	const auto *p0 = nsm_fpga_map_p0();
	struct {
		const char *name;
		uint32_t argument;
		bool served;
	} cases[] = {
	    {"HGX_FPGA_0_SDM_Temp_0", 0x00000001u, true},
	    {"HGX_FPGA_0_Core_0_Temp_0", 0x00010001u, true},
	    {"HGX_FPGA_0_Core_1_Temp_0", 0x00020001u, true},
	    {"HGX_FPGA_0_Core_2_Temp_0", 0x00030001u, true},
	    {"HGX_FPGA_0_Core_3_Temp_0", 0x00040001u, true},
	    {"HGX_FPGA_1_Transceiver_0_Temp_0", 0x00050001u, true},
	    {"HGX_FPGA_1_Transceiver_1_Temp_0", 0x00070001u, true},
	    {"HGX_FPGA_1_Transceiver_2_Temp_0", 0x00080001u, true},
	    {"HGX_FPGA_1_Transceiver_3_Temp_0", 0x000a0001u, true},
	};
	for (const auto &c : cases) {
		const auto *temp = nsm_fpga_find_rule(p0, c.name);
		ASSERT_NE(temp, nullptr) << c.name;
		EXPECT_EQ(temp->kind, NSM_FPGA_RULE_NUMERIC);
		EXPECT_STREQ(temp->numeric.sensor_type, "temperature");
		EXPECT_STREQ(temp->group, "FPGA_Sdm");
		bool header = false;
		bool argument = false;
		for (size_t i = 0; i < temp->command_count; ++i) {
			const auto &row = temp->commands[i];
			if (row.op != NSM_FPGA_OP_WRITE32) {
				continue;
			}
			header |= row.u.csr.address == 0 &&
				  row.u.csr.value == 0x07001019u;
			argument |= row.u.csr.address == 4 &&
				    row.u.csr.value == c.argument;
		}
		EXPECT_TRUE(header) << c.name;
		EXPECT_TRUE(argument) << c.name;
		/* every location the image accepts is served */
		EXPECT_EQ(nsm_fpga_rule_valid(p0, temp), c.served) << c.name;
		EXPECT_EQ(nsm_fpga_word_legal(p0, 37, NSM_FPGA_OP_WRITE32, 4,
					      c.argument, 0xf),
			  c.served)
		    << c.name;
	}
	/* one signed 24.8 word: 0x2a40 is 42.25 C */
	const auto *core = nsm_fpga_find_rule(p0, "HGX_FPGA_0_Core_1_Temp_0");
	ASSERT_NE(core, nullptr);
	const std::array<uint8_t, 4> item{0x40, 0x2a, 0x00, 0x00};
	double value = 0;
	ASSERT_TRUE(nsm_fpga_decode_numeric(&core->numeric, item.data(),
					    item.size(), nullptr, 0, &value));
	EXPECT_NEAR(value, 42.25, 1e-6);
}

TEST(fpgaRulesSdm, voltageRulesSendOneChannelBit)
{
	const auto *p0 = nsm_fpga_map_p0();
	struct {
		const char *name;
		uint32_t mask;
	} cases[] = {
	    {"HGX_FPGA_0_SDM_Voltage_0", 0x004u},
	    {"HGX_FPGA_0_SDM_Voltage_1", 0x008u},
	    {"HGX_FPGA_0_SDM_Voltage_2", 0x010u},
	    {"HGX_FPGA_1_SDM_Voltage_3", 0x020u},
	    {"HGX_FPGA_1_SDM_Voltage_4", 0x040u},
	    {"HGX_FPGA_1_SDM_Voltage_5", 0x080u},
	    {"HGX_FPGA_1_SDM_Voltage_6", 0x200u},
	};
	for (const auto &c : cases) {
		const auto *volt = nsm_fpga_find_rule(p0, c.name);
		ASSERT_NE(volt, nullptr) << c.name;
		EXPECT_STREQ(volt->numeric.sensor_type, "voltage");
		bool argument = false;
		for (size_t i = 0; i < volt->command_count; ++i) {
			const auto &row = volt->commands[i];
			argument |= row.op == NSM_FPGA_OP_WRITE32 &&
				    row.u.csr.address == 4 &&
				    row.u.csr.value == c.mask;
		}
		EXPECT_TRUE(argument) << c.name;
		EXPECT_TRUE(nsm_fpga_rule_valid(p0, volt)) << c.name;
	}
	/* channels 1, 8 and 10 are not in the image */
	for (const uint32_t mask : {0x002u, 0x100u, 0x400u}) {
		EXPECT_FALSE(nsm_fpga_word_legal(p0, 37, NSM_FPGA_OP_WRITE32, 4,
						 mask, 0xf))
		    << mask;
	}
}

TEST(fpgaRulesSdm, readingsRejectOutOfRangeAndShortReplies)
{
	const auto *p0 = nsm_fpga_map_p0();
	const auto *temp =
	    nsm_fpga_find_rule(p0, "HGX_FPGA_0_Transceiver_2_Temp_0");
	const auto *volt = nsm_fpga_find_rule(p0, "HGX_FPGA_0_SDM_Voltage_0");
	ASSERT_NE(temp, nullptr);
	ASSERT_NE(volt, nullptr);
	double value = 7.0;
	/* 127 C is above 125 C, -41 C is below -40 C */
	const std::array<uint8_t, 4> hot{0x00, 0x7f, 0x00, 0x00};
	const std::array<uint8_t, 4> cold{0x00, 0xd7, 0xff, 0xff};
	EXPECT_FALSE(nsm_fpga_decode_numeric(&temp->numeric, hot.data(),
					     hot.size(), nullptr, 0, &value));
	EXPECT_FALSE(nsm_fpga_decode_numeric(&temp->numeric, cold.data(),
					     cold.size(), nullptr, 0, &value));
	/* 0x00040000 is 4 V, above 3.6 V */
	const std::array<uint8_t, 4> high{0x00, 0x00, 0x04, 0x00};
	EXPECT_FALSE(nsm_fpga_decode_numeric(&volt->numeric, high.data(),
					     high.size(), nullptr, 0, &value));
	/* a short reply cannot hold the word */
	EXPECT_FALSE(nsm_fpga_decode_numeric(&volt->numeric, high.data(), 2,
					     nullptr, 0, &value));
	EXPECT_FALSE(nsm_fpga_decode_numeric(&temp->numeric, hot.data(), 1,
					     nullptr, 0, &value));
	EXPECT_DOUBLE_EQ(value, 7.0);
}
