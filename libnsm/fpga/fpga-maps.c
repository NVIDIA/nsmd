// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
#include "fpga-maps.h"

#include <string.h>

const struct nsm_fpga_map_identity
    nsm_fpga_map_identity_table[NSM_FPGA_PLATFORM_COUNT] = {
	[NSM_FPGA_PLATFORM_LP30] = {"LP30",
				    "P0 ibc1 schema 14",
				    NSM_FPGA_P0_CONFIGURATION_TYPE,
				    NSM_FPGA_P0_IDENTITY_ADDRESS,
				    NSM_FPGA_P0_IDENTITY_DWORDS,
				    {0xec, 0x68, 0xf2, 0xb2, 0x2e, 0xa5, 0xb7,
				     0xdf, 0xe6, 0x56, 0x81, 0x73, 0x53, 0xa4,
				     0xbf, 0x60, 0x60, 0xb4, 0x5a, 0x98, 0x9d,
				     0x51, 0x36, 0x31, 0xa0, 0x1c, 0x39, 0x9e,
				     0xb8, 0xf5, 0x95, 0x29}},
};

const struct nsm_fpga_map_identity *
nsm_fpga_map_identity_by_platform(const char *platform)
{
	if (platform == NULL) {
		return NULL;
	}
	for (size_t i = 0; i < NSM_FPGA_PLATFORM_COUNT; ++i) {
		if (strcmp(nsm_fpga_map_identity_table[i].platform, platform) ==
		    0) {
			return &nsm_fpga_map_identity_table[i];
		}
	}
	return NULL;
}
