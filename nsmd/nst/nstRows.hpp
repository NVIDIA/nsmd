/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "nsmDevice.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)
#include "nsmCommon/sharedMemCommon.hpp"

#include <nst/definitions.hpp>

#include <array>
#include <limits>
#endif

/**
 * NST catalog rows of the GPU values that are not numeric sensors (those
 * are named by definitionFor, nstDefinitions.hpp). A value object of such a
 * value hands its record to nvidia-tal keyed on a D-Bus interface and
 * property; a table here names the catalog row of that interface and
 * property, and the function that creates the object binds the table to the
 * object path and the device (bindGpuRows). The value classes are not
 * changed and hold no device. The record is the one shared memory gets,
 * in the unit of its D-Bus property; no record is made for the stream.
 *
 * Adding a value: one line in the table of its object, or a new table and
 * one bindGpuRows call at the end of the function that creates the object.
 * The names on the right are the catalog's generated constants: a name the
 * catalog does not define does not build.
 *
 * A call site needs no build switch and names a table by RowSet: in a
 * build without NST or without shared memory (ENABLE_NST, NVIDIA_SHMEM)
 * the tables do not exist and bindGpuRows does nothing.
 */
namespace nsm::nst
{

/** The tables below, by name: what a call site passes to bindGpuRows. */
enum class RowSet : uint8_t
{
    gpuPowerCap,
    gpuPowerSmoothing,
    gpuPowerSmoothingProfile,
    gpuPcieByte,
    gpuReset,
    gpuPcieLink,
};

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)

using Row = nsm_shmem_utils::NstRow;

/** The markers nsmd publishes for a value it has not read, or that the
 *  device reports as invalid: the largest number of the type of the
 *  value (Sentinel<T>::notAvailable, INVALID_UINT32_VALUE), as the number
 *  a record holds. */
inline constexpr double noValueUint32 =
    static_cast<double>(std::numeric_limits<uint32_t>::max());

/** GPU power cap object (Redfish PowerLimitWatts): the limits last
 *  requested, watts, NaN when none. The enforced limit is named in
 *  NsmPowerCap. */
inline constexpr std::array<Row, 2> gpuPowerCapRows{{
    {"xyz.openbmc_project.Control.Power.Persistency", "PersistentPowerLimit",
     &tal::nst::gpu::power_cap_requested_persistent},
    {"xyz.openbmc_project.Control.Power.Persistency", "OneShotPowerLimit",
     &tal::nst::gpu::power_cap_requested_oneshot},
}};

/** GPU power smoothing object: the remaining lifetime of the circuitry,
 *  percent. */
inline constexpr std::array<Row, 1> gpuPowerSmoothingRows{{
    {"com.nvidia.PowerSmoothing.PowerSmoothing", "LifeTimeRemaining",
     &tal::nst::gpu::ps_lifetime_remaining},
}};

/** GPU power smoothing object, profile in effect: the total module power
 *  floor, percent. The ramp rates (watts per second) and the ramp-down
 *  hysteresis (a setting in seconds) of the profile have no row: the
 *  catalog has no type for them. */
inline constexpr std::array<Row, 1> gpuPowerSmoothingProfileRows{{
    {"com.nvidia.PowerSmoothing.CurrentPowerProfile", "TMPFloorPercent",
     &tal::nst::gpu::ps_current_tmp_floor_percent, noValueUint32},
}};

/** GPU processor performance object: the PCIe bytes received and
 *  transmitted. The four throttle durations of this object have no row:
 *  nsmd publishes them whatever the supported mask of the response says,
 *  so a counter the GPU does not support would be streamed as zero. */
inline constexpr std::array<Row, 2> gpuPcieByteRows{{
    {"xyz.openbmc_project.State.ProcessorPerformance", "PCIeRXBytes",
     &tal::nst::gpu::pcie_rx_bytes},
    {"xyz.openbmc_project.State.ProcessorPerformance", "PCIeTXBytes",
     &tal::nst::gpu::pcie_tx_bytes},
}};

/** GPU reset statistics object: the reset counts, NaN until reported. */
inline constexpr std::array<Row, 7> gpuResetRows{{
    {"com.nvidia.ResetCounters.ResetCounterMetrics", "PF_FLR_ResetEntryCount",
     &tal::nst::gpu::reset_pf_flr_entry_count},
    {"com.nvidia.ResetCounters.ResetCounterMetrics", "PF_FLR_ResetExitCount",
     &tal::nst::gpu::reset_pf_flr_exit_count},
    {"com.nvidia.ResetCounters.ResetCounterMetrics",
     "ConventionalResetEntryCount",
     &tal::nst::gpu::reset_conventional_entry_count},
    {"com.nvidia.ResetCounters.ResetCounterMetrics",
     "ConventionalResetExitCount",
     &tal::nst::gpu::reset_conventional_exit_count},
    {"com.nvidia.ResetCounters.ResetCounterMetrics",
     "FundamentalResetEntryCount",
     &tal::nst::gpu::reset_fundamental_entry_count},
    {"com.nvidia.ResetCounters.ResetCounterMetrics",
     "FundamentalResetExitCount", &tal::nst::gpu::reset_fundamental_exit_count},
    {"com.nvidia.ResetCounters.ResetCounterMetrics", "IRoTResetExitCount",
     &tal::nst::gpu::reset_irot_exit_count},
}};

/** GPU processor object, PCIe link: the lanes in use and the lanes the
 *  link supports at most. */
inline constexpr std::array<Row, 2> gpuPcieLinkRows{{
    {"xyz.openbmc_project.PCIe.PCIeECC", "LanesInUse",
     &tal::nst::gpu::pcie_lanes_in_use},
    {"xyz.openbmc_project.PCIe.PCIeECC", "MaxLanes",
     &tal::nst::gpu::pcie_max_lanes},
}};

/** Bind a table of GPU rows to an object of a device; no-op for a device
 *  that is not a GPU. identitySuffix names a part of the GPU that is a
 *  device of its own in the stream (a port): "_" and the port name. */
inline void bindGpuRows(const std::string& objPath, NsmDevice& device,
                        std::span<const Row> rows,
                        std::string_view identitySuffix = {})
{
    if (device.getDeviceType() == NSM_DEV_ID_GPU)
    {
        nsm_shmem_utils::SharedMemoryManager::bindNstRows(objPath, &device,
                                                          rows, identitySuffix);
    }
}

/** The table a RowSet names. */
constexpr std::span<const Row> rowsOf(RowSet set)
{
    switch (set)
    {
        case RowSet::gpuPowerCap:
            return gpuPowerCapRows;
        case RowSet::gpuPowerSmoothing:
            return gpuPowerSmoothingRows;
        case RowSet::gpuPowerSmoothingProfile:
            return gpuPowerSmoothingProfileRows;
        case RowSet::gpuPcieByte:
            return gpuPcieByteRows;
        case RowSet::gpuReset:
            return gpuResetRows;
        case RowSet::gpuPcieLink:
            return gpuPcieLinkRows;
    }
    return {};
}

/** bindGpuRows for a table named by RowSet: the form call sites use. */
inline void bindGpuRows(const std::string& objPath, NsmDevice& device,
                        RowSet set, std::string_view identitySuffix = {})
{
    bindGpuRows(objPath, device, rowsOf(set), identitySuffix);
}

#else // no NST or no shared memory: nothing is bound

inline void bindGpuRows(const std::string& /*objPath*/, NsmDevice& /*device*/,
                        RowSet /*set*/,
                        std::string_view /*identitySuffix*/ = {})
{}

#endif

} // namespace nsm::nst
