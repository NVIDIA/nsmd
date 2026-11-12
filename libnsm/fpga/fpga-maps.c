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
				    {0x50, 0xdf, 0x0e, 0xb5, 0xdd, 0xeb, 0x79,
				     0x7c, 0x74, 0x91, 0x71, 0x60, 0xad, 0x8c,
				     0x32, 0xb1, 0x2f, 0xd0, 0x6e, 0xa5, 0x47,
				     0xd8, 0x3b, 0x55, 0xfa, 0xc6, 0xc6, 0x83,
				     0x91, 0x1f, 0x95, 0x9f}},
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
