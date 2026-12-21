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
 * the tables do not exist and bindGpuRows and enableRows do nothing.
 */
namespace nsm::nst
{

/** The tables below, by name: what a call site passes to bindGpuRows. */
enum class RowSet : uint8_t
{
    gpuPowerCap,
    gpuPowerSmoothing,
    gpuPowerSmoothingProfile,
    gpuMigMode,
    gpuEccFlag,
    gpuEgmMode,
    gpuCcMode,
    gpuClock,
    gpuPowerSmoothingFlag,
    gpuPowerSmoothingSetting,
    gpuDriver,
    gpuPcieByte,
    gpuReset,
    gpuPcieLink,
    gpuUtilizationDuration,
    gpuSramEcc,
    gpuDramRowRemap,
    gpuDramEcc,
    nvlinkPort,
    pciePort,
};

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)

using Row = nsm_shmem_utils::NstRow;
/** One bound row to switch on or off (enableRows). */
using RowEnable = nsm_shmem_utils::NstRowEnable;

/** The marker nsmd publishes for an invalid 32-bit power value. */
inline constexpr double invalidPowerLimit = 4294967295.0;

/** The markers nsmd publishes for a value it has not read, or that the
 *  device reports as invalid: the largest number of the type of the
 *  value (Sentinel<T>::notAvailable, INVALID_UINT32_VALUE), as the number
 *  a record holds. */
inline constexpr double noValueUint32 =
    static_cast<double>(std::numeric_limits<uint32_t>::max());
inline constexpr double noValueInt64 =
    static_cast<double>(std::numeric_limits<int64_t>::max());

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

/** GPU power smoothing object: the total module power setting and its
 *  floor, watts. */
inline constexpr std::array<Row, 2> gpuPowerSmoothingSettingRows{{
    {"com.nvidia.PowerSmoothing.PowerSmoothing", "CurrentTempSetting",
     &tal::nst::gpu::ps_current_tmp_setting, invalidPowerLimit},
    {"com.nvidia.PowerSmoothing.PowerSmoothing", "CurrentTempFloorSetting",
     &tal::nst::gpu::ps_current_tmp_floor_setting, invalidPowerLimit},
}};

/** GPU processor object, flags (on or off; a bool record is streamed as
 *  the catalog type boolean): the MIG mode. */
inline constexpr std::array<Row, 1> gpuMigModeRows{{
    {"com.nvidia.MigMode", "MIGModeEnabled", &tal::nst::gpu::mig_mode_enabled},
}};

/** GPU processor object, flags: the ECC mode, its pending value and the
 *  SRAM ECC error threshold. */
inline constexpr std::array<Row, 3> gpuEccFlagRows{{
    {"xyz.openbmc_project.Memory.MemoryECC", "ECCModeEnabled",
     &tal::nst::gpu::ecc_mode_enabled},
    {"xyz.openbmc_project.Memory.MemoryECC", "PendingECCState",
     &tal::nst::gpu::ecc_mode_pending},
    {"xyz.openbmc_project.Memory.MemoryECC", "isThresholdExceeded",
     &tal::nst::gpu::sram_ecc_threshold_exceeded},
}};

/** GPU processor object, flags: the EGM mode and its pending value. */
inline constexpr std::array<Row, 2> gpuEgmModeRows{{
    {"com.nvidia.EgmMode", "EGMModeEnabled", &tal::nst::gpu::egm_mode_enabled},
    {"com.nvidia.EgmMode", "PendingEGMModeState",
     &tal::nst::gpu::egm_mode_pending},
}};

/** GPU processor object, flags: the confidential compute mode, the
 *  developer mode and their pending values. */
inline constexpr std::array<Row, 4> gpuCcModeRows{{
    {"com.nvidia.CCMode", "CCModeEnabled", &tal::nst::gpu::cc_mode_enabled},
    {"com.nvidia.CCMode", "PendingCCModeState",
     &tal::nst::gpu::cc_mode_pending},
    {"com.nvidia.CCMode", "CCDevModeEnabled",
     &tal::nst::gpu::cc_dev_mode_enabled},
    {"com.nvidia.CCMode", "PendingCCDevModeState",
     &tal::nst::gpu::cc_dev_mode_pending},
}};

/** GPU processor object, flags: the clock speed lock. */
inline constexpr std::array<Row, 1> gpuClockRows{{
    {"xyz.openbmc_project.Inventory.Item.Cpu.OperatingConfig", "SpeedLocked",
     &tal::nst::gpu::clock_speed_locked},
}};

/** GPU power smoothing object, flags: the feature switches. */
inline constexpr std::array<Row, 3> gpuPowerSmoothingFlagRows{{
    {"com.nvidia.PowerSmoothing.PowerSmoothing", "PowerSmoothingEnabled",
     &tal::nst::gpu::ps_enabled},
    {"com.nvidia.PowerSmoothing.PowerSmoothing", "ImmediateRampDownEnabled",
     &tal::nst::gpu::ps_immediate_ramp_down_enabled},
    {"com.nvidia.PowerSmoothing.PowerSmoothing",
     "DelayedPowerSmoothingSupported", &tal::nst::gpu::ps_delayed_supported},
}};

/** Driver software object of a GPU, a value of the GPU: whether the driver
 *  is loaded. nsmd publishes "off" also while the state is not known. */
inline constexpr std::array<Row, 1> gpuDriverRows{{
    {"xyz.openbmc_project.State.Decorator.OperationalStatus", "Functional",
     &tal::nst::gpu::driver_functional},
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

/** GPU processor performance object: the accumulated utilization times.
 *  nsmd publishes them in nanoseconds and the catalog rows are in seconds;
 *  nvidia-tal knows the unit of the two properties and converts the value
 *  for the stream. */
inline constexpr std::array<Row, 2> gpuUtilizationDurationRows{{
    {"xyz.openbmc_project.State.ProcessorPerformance",
     "AccumulatedGPUContextUtilizationDuration",
     &tal::nst::gpu::accumulated_gpu_context_util_duration},
    {"xyz.openbmc_project.State.ProcessorPerformance",
     "AccumulatedSMUtilizationDuration",
     &tal::nst::gpu::accumulated_sm_util_duration},
}};

/** GPU processor object: the SRAM ECC error counts, which hold the largest
 *  64-bit number until they are read. */
inline constexpr std::array<Row, 2> gpuSramEccRows{{
    {"xyz.openbmc_project.Memory.MemoryECC", "ceCount",
     &tal::nst::gpu::sram_ecc_correctable_count, noValueInt64},
    {"xyz.openbmc_project.Memory.MemoryECC", "ueCount",
     &tal::nst::gpu::sram_ecc_uncorrectable_count, noValueInt64},
}};

/** Memory (DRAM) object of a GPU. Its values are values of the GPU: the
 *  tables are bound to the DRAM object with the GPU as the device, without
 *  an identity suffix. Each value holds the largest number of its type
 *  until it is read.
 *
 *  The row remapping counts. The five
 *  remapping availability bank counts have no row: they are numbers of
 *  banks, not counts of events, and the catalog has no type for them. */
inline constexpr std::array<Row, 2> gpuDramRowRemapRows{{
    {"com.nvidia.MemoryRowRemapping", "ceRowRemappingCount",
     &tal::nst::gpu::dram_row_remap_correctable_count, noValueUint32},
    {"com.nvidia.MemoryRowRemapping", "ueRowRemappingCount",
     &tal::nst::gpu::dram_row_remap_uncorrectable_count, noValueUint32},
}};

/** Memory (DRAM) object of a GPU: the ECC error counts. */
inline constexpr std::array<Row, 2> gpuDramEccRows{{
    {"xyz.openbmc_project.Memory.MemoryECC", "ceCount",
     &tal::nst::gpu::dram_ecc_correctable_count, noValueInt64},
    {"xyz.openbmc_project.Memory.MemoryECC", "ueCount",
     &tal::nst::gpu::dram_ecc_uncorrectable_count, noValueInt64},
}};

/** NVLink port of a GPU, a device of its own in the stream (schema
 *  nvlink_port, identity: the GPU's and "_" and the port name): the
 *  link-down and recovery counts, the bytes received and transmitted, the
 *  lanes in use and the packet and error counters. Bound per port object
 *  in createNVLinkFeature. RXWidth is a copy of TXWidth in nsmd and has no
 *  row. The rows of the counters follow the supported mask of each
 *  response (NsmPortMetrics): a counter the port does not report carries
 *  no row. Without a row: TXWait (a 64-bit count of ticks, the catalog has
 *  no type for it), and RXNoProtocolBytes and TXNoProtocolBytes (nsmd
 *  writes the data rate of the port to both). */
inline constexpr std::array<Row, 31> nvlinkPortRows{{
    {"xyz.openbmc_project.Metrics.IBPort", "LinkDownCount",
     &tal::nst::nvlink_port::link_down_count},
    {"xyz.openbmc_project.Metrics.IBPort", "LinkErrorRecoveryCounter",
     &tal::nst::nvlink_port::link_error_recovery_count},
    {"xyz.openbmc_project.Metrics.IBPort", "UnintentionalLinkDownCount",
     &tal::nst::nvlink_port::unintentional_link_down_count},
    {"xyz.openbmc_project.Metrics.IBPort", "IntentionalLinkDownCount",
     &tal::nst::nvlink_port::intentional_link_down_count},
    {"xyz.openbmc_project.Metrics.PortMetricsOem2", "RXBytes",
     &tal::nst::nvlink_port::rx_bytes},
    {"xyz.openbmc_project.Metrics.PortMetricsOem2", "TXBytes",
     &tal::nst::nvlink_port::tx_bytes},
    {"xyz.openbmc_project.Metrics.PortMetricsOem3", "TXWidth",
     &tal::nst::nvlink_port::lanes_in_use},
    // packet and error counters, 64-bit on the device
    {"xyz.openbmc_project.Metrics.IBPort", "EffectiveError",
     &tal::nst::nvlink_port::effective_error},
    {"xyz.openbmc_project.Metrics.IBPort", "IBG2RXPkts",
     &tal::nst::nvlink_port::ibg2_rx_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "IBG2TXPkts",
     &tal::nst::nvlink_port::ibg2_tx_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "MalformedPkts",
     &tal::nst::nvlink_port::malformed_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "MTUDiscard",
     &tal::nst::nvlink_port::mtu_discard},
    {"xyz.openbmc_project.Metrics.IBPort", "QP1DroppedPkts",
     &tal::nst::nvlink_port::qp1_dropped_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "RXErrors",
     &tal::nst::nvlink_port::rx_errors},
    {"xyz.openbmc_project.Metrics.PortPacketCounters", "RXMulticastPkts",
     &tal::nst::nvlink_port::rx_multicast_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "RXPkts",
     &tal::nst::nvlink_port::rx_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "RXRemotePhysicalErrorPkts",
     &tal::nst::nvlink_port::rx_remote_physical_error_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "RXSwitchRelayErrorPkts",
     &tal::nst::nvlink_port::rx_switch_relay_error_packets},
    {"xyz.openbmc_project.Metrics.PortPacketCounters", "RXUnicastPkts",
     &tal::nst::nvlink_port::rx_unicast_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "SymbolErrors",
     &tal::nst::nvlink_port::symbol_errors},
    {"xyz.openbmc_project.Metrics.IBPort", "TotalRawError",
     &tal::nst::nvlink_port::total_raw_error},
    {"xyz.openbmc_project.Metrics.PortPacketCounters", "TXBroadcastPkts",
     &tal::nst::nvlink_port::tx_broadcast_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "TXDiscardPkts",
     &tal::nst::nvlink_port::tx_discard_packets},
    {"xyz.openbmc_project.Metrics.PortPacketCounters", "TXMulticastPkts",
     &tal::nst::nvlink_port::tx_multicast_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "TXPkts",
     &tal::nst::nvlink_port::tx_packets},
    {"xyz.openbmc_project.Metrics.PortPacketCounters", "TXUnicastPkts",
     &tal::nst::nvlink_port::tx_unicast_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "VL15DroppedPkts",
     &tal::nst::nvlink_port::vl15_dropped_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "VL15TXPkts",
     &tal::nst::nvlink_port::vl15_tx_packets},
    {"xyz.openbmc_project.Metrics.IBPort", "VL15TXData",
     &tal::nst::nvlink_port::vl15_tx_bytes},
    // flags
    {"xyz.openbmc_project.Metrics.PortMetricsOem3", "TrainingError",
     &tal::nst::nvlink_port::training_error},
    {"xyz.openbmc_project.Metrics.PortMetricsOem3", "RuntimeError",
     &tal::nst::nvlink_port::runtime_error},
}};

/** PCIe port of a GPU, a device of its own in the stream (schema
 *  pcie_port, identity: the GPU's and "_PCIe_0"): the error and
 *  recovery counts. nsmd keys these records on the processor object, so
 *  the table is bound to that object with the port's identity suffix.
 *  UnsupportedRequestCount is handed over as itself since the fix of
 *  NsmPciGroup2 that precedes this table. */
inline constexpr std::array<Row, 9> pciePortRows{{
    {"xyz.openbmc_project.PCIe.PCIeECC", "ceCount",
     &tal::nst::pcie_port::correctable_error_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "nonfeCount",
     &tal::nst::pcie_port::nonfatal_error_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "feCount",
     &tal::nst::pcie_port::fatal_error_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "L0ToRecoveryCount",
     &tal::nst::pcie_port::l0_to_recovery_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "ReplayCount",
     &tal::nst::pcie_port::replay_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "ReplayRolloverCount",
     &tal::nst::pcie_port::replay_rollover_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "NAKSentCount",
     &tal::nst::pcie_port::nak_sent_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "NAKReceivedCount",
     &tal::nst::pcie_port::nak_received_count},
    {"xyz.openbmc_project.PCIe.PCIeECC", "UnsupportedRequestCount",
     &tal::nst::pcie_port::unsupported_request_count},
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
        case RowSet::gpuMigMode:
            return gpuMigModeRows;
        case RowSet::gpuEccFlag:
            return gpuEccFlagRows;
        case RowSet::gpuEgmMode:
            return gpuEgmModeRows;
        case RowSet::gpuCcMode:
            return gpuCcModeRows;
        case RowSet::gpuClock:
            return gpuClockRows;
        case RowSet::gpuPowerSmoothingFlag:
            return gpuPowerSmoothingFlagRows;
        case RowSet::gpuPowerSmoothingSetting:
            return gpuPowerSmoothingSettingRows;
        case RowSet::gpuDriver:
            return gpuDriverRows;
        case RowSet::gpuPcieByte:
            return gpuPcieByteRows;
        case RowSet::gpuReset:
            return gpuResetRows;
        case RowSet::gpuPcieLink:
            return gpuPcieLinkRows;
        case RowSet::gpuUtilizationDuration:
            return gpuUtilizationDurationRows;
        case RowSet::gpuSramEcc:
            return gpuSramEccRows;
        case RowSet::gpuDramRowRemap:
            return gpuDramRowRemapRows;
        case RowSet::gpuDramEcc:
            return gpuDramEccRows;
        case RowSet::nvlinkPort:
            return nvlinkPortRows;
        case RowSet::pciePort:
            return pciePortRows;
    }
    return {};
}

/** bindGpuRows for a table named by RowSet: the form call sites use. */
inline void bindGpuRows(const std::string& objPath, NsmDevice& device,
                        RowSet set, std::string_view identitySuffix = {})
{
    bindGpuRows(objPath, device, rowsOf(set), identitySuffix);
}

/** Switch bound rows of one object on or off, for values a device may or
 *  may not report (SharedMemoryManager::enableNstRows). */
inline void enableRows(const std::string& objPath,
                       std::span<const RowEnable> rows)
{
    nsm_shmem_utils::SharedMemoryManager::enableNstRows(objPath, rows);
}

#else // no NST or no shared memory: nothing is bound

/** One bound row to switch on or off (enableRows). */
struct RowEnable
{
    std::string_view interface;
    std::string_view property;
    bool enabled;
};

inline void bindGpuRows(const std::string& /*objPath*/, NsmDevice& /*device*/,
                        RowSet /*set*/,
                        std::string_view /*identitySuffix*/ = {})
{}

inline void enableRows(const std::string& /*objPath*/,
                       std::span<const RowEnable> /*rows*/)
{}

#endif

} // namespace nsm::nst
