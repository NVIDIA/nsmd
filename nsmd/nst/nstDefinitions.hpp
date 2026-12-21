/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "config.h"

#include "common/globals.hpp"
#include "nsmDevice.hpp"
#include "nsmNumericSensor/nsmNumericSensorFactory.hpp"

#include <nst/definitions.hpp>
#include <tal.hpp>

#include <string>
#include <string_view>

/**
 * NST streaming in nsmd (producer contract v3).
 * nsmd's whole contribution is two static facts per value, carried on the
 * records it already hands to nvidia-tal (tal::TelemetryData::definition and
 * ::identity): the catalog row the value is, and the identity of the device
 * it belongs to (its position, NsmDevice::nstIdentity(), e.g. "GPU_0";
 * decided 19 Nov 2026). The nvidia-tal NST module
 * registers a value at first sight of a record that carries both, rebinds it
 * when the identity changes and owns catalog, libnst, transport, settings
 * and counters. There is no registration call and no lifecycle hook
 * in nsmd (nvidia-tal lib/nst/README.md).
 *
 * This header holds the one rule nsmd owns: which catalog row an nsmd
 * numeric sensor is. The knob side is nstKnobBridge.hpp.
 */
namespace nsm::nst
{

/** How often nsmd updates a value, in milliseconds: the third fact on a
 *  record (tal::TelemetryData::periodMs). A sensor in the priority loop is
 *  read on every polling cycle (sensor-polling-time); every other streamed
 *  sensor is read in turn, at most once per round-robin refresh limit
 *  (rr-refresh-limit). Both are nsmd build options, so the period follows
 *  the image nsmd was built for. A nominal value: a cycle that overruns
 *  and a round-robin queue that is not served in time make the real gap
 *  longer, never shorter. A longer period could be asked for later, a
 *  shorter one cannot be met. */
constexpr uint32_t periodMs(bool priority)
{
    return static_cast<uint32_t>(priority ? SENSOR_POLLING_TIME
                                          : DEFAULT_RR_REFRESH_LIMIT_IN_MS);
}

/** NSM_Temp sensor ids of the SMA on the VR-NVL processor module: the
 *  external (board) temperature, the SMA die temperature and the GPU
 *  voltage-regulator temperature. */
constexpr uint8_t smaExternalTemperatureSensorId = 16;
constexpr uint8_t smaDieTemperatureSensorId = 17;
constexpr uint8_t smaGpuVrTemperatureSensorId = 18;
/** More NSM_Temp sensor ids of that SMA: the bus bar thermistor, and the
 *  CPU die and CPU SoC temperature as the SMA reads them. */
constexpr uint8_t smaBusBarTemperatureSensorId = 19;
constexpr uint8_t smaCpuDieTemperatureSensorId = 216;
constexpr uint8_t smaCpuSocTemperatureSensorId = 217;

/** Sensor ids of the hot-swap controller (HSC) of a GPU module and of its
 *  companion (HSCC), read through the GPU SMA: NSM_Temp, NSM_Power and
 *  NSM_Voltage each number their sensors on their own. */
constexpr uint8_t gpuSmaHsccTemperatureSensorId = 168;
constexpr uint8_t gpuSmaHscTemperatureSensorId = 192;
constexpr uint8_t gpuSmaHscPowerSensorId = 128;
constexpr uint8_t gpuSmaHsccPowerSensorId = 192;
constexpr uint8_t gpuSmaHscOutputVoltageSensorId = 128;
constexpr uint8_t gpuSmaHscInputVoltageSensorId = 192;
constexpr uint8_t gpuSmaHsccOutputVoltageSensorId = 208;
constexpr uint8_t gpuSmaHsccInputVoltageSensorId = 224;

/** NSM device role of the GPU SMA, and of the SMA of a processor module.
 *  The rows added with the HSC and the bus bar are bound to the role: other
 *  boards behind an MCTP bridge use the same sensor ids for other parts (a
 *  baseboard SMA has HSC sensors with these ids and names). */
constexpr uint8_t gpuSmaDeviceRole = NSM_MCTP_BRIDGE_DEV_ROLE_SXM_SMA;
constexpr uint8_t processorModuleSmaDeviceRole =
    NSM_MCTP_BRIDGE_DEV_ROLE_HPM_SMA;

/** The device kind (entity-manager "Kind") of the SMA of a processor module
 *  managed by the HMC, the one device that owns the total GPU power. */
constexpr std::string_view processorModuleSmaKind = "hmc_hpm_sma";

/** The row of a hot-swap controller sensor of the GPU SMA, by NSM sensor
 *  type and sensor id; nullptr: not streamed. */
inline const tal::nst::Definition*
    gpuSmaHotSwapDefinitionFor(const NumericSensorInfo& info)
{
    if (info.type == "NSM_Temp")
    {
        switch (info.sensorId)
        {
            case gpuSmaHsccTemperatureSensorId:
                return &tal::nst::gpu_sma::hscc_temperature;
            case gpuSmaHscTemperatureSensorId:
                return &tal::nst::gpu_sma::hsc_temperature;
            default:
                return nullptr;
        }
    }
    if (info.type == "NSM_Power")
    {
        switch (info.sensorId)
        {
            case gpuSmaHscPowerSensorId:
                return &tal::nst::gpu_sma::hsc_power;
            case gpuSmaHsccPowerSensorId:
                return &tal::nst::gpu_sma::hscc_power;
            default:
                return nullptr;
        }
    }
    if (info.type == "NSM_Voltage")
    {
        switch (info.sensorId)
        {
            case gpuSmaHscOutputVoltageSensorId:
                return &tal::nst::gpu_sma::hsc_output_voltage;
            case gpuSmaHscInputVoltageSensorId:
                return &tal::nst::gpu_sma::hsc_input_voltage;
            case gpuSmaHsccOutputVoltageSensorId:
                return &tal::nst::gpu_sma::hscc_output_voltage;
            case gpuSmaHsccInputVoltageSensorId:
                return &tal::nst::gpu_sma::hscc_input_voltage;
            default:
                return nullptr;
        }
    }
    return nullptr;
}

/** NSM device role of the SMA on an IO board; a platform that has no
 *  role of its own for the bay C SMA gives it this role too. */
constexpr uint8_t boardSmaDeviceRole = NSM_MCTP_BRIDGE_DEV_ROLE_CX_SMA;
/** NSM device role of the bay C SMA where the platform names it. */
constexpr uint8_t bayCSmaDeviceRole = NSM_MCTP_BRIDGE_DEV_ROLE_BAY_C_SMA;

/**
 * The rule that names the catalog row for an nsmd numeric sensor. Inputs
 * are what the sensor was created from: the device's NSM identification, the
 * NSM sensor type and sensor id of the entity-manager definition. The names
 * on the right are the catalog's generated constants (nvidia-tal
 * nst/definitions.hpp): a name the catalog does not define does not build.
 * Returns nullptr when the sensor is not streamed.
 *
 * STOPGAP parts (clean-up X6 / laundry): the two SMA-attached board schemas
 * cannot be told apart from the NSM fields alone on this platform, so the
 * entity-manager name decides between "gpu_sma" and "processor_module" until
 * the entity-manager definition carries the catalog device type. The rows
 * of the hot-swap controller, the bus bar and the CPU temperatures the SMA
 * reads do not use the name: they are bound to the NSM device role.
 */
inline const tal::nst::Definition* definitionFor(const NumericSensorInfo& info,
                                                 NsmDevice& device)
{
    const uint8_t deviceType = device.getDeviceType();
    const bool temp = info.type == "NSM_Temp";
    const bool power = info.type == "NSM_Power";
    const bool energy = info.type == "NSM_Energy";
    const bool voltage = info.type == "NSM_Voltage";
    const bool peakPower = info.type == "NSM_Power_PeakValue";

    if (deviceType == NSM_DEV_ID_GPU)
    {
        if (temp && info.sensorId == 0)
        {
            return &tal::nst::gpu::tavg;
        }
        if (temp && info.sensorId == 2)
        {
            return &tal::nst::gpu::tlimit;
        }
        if (power && info.sensorId == 0)
        {
            return &tal::nst::gpu::power;
        }
        if (power && info.sensorId == 1)
        {
            return &tal::nst::gpu::dram_power;
        }
        if (peakPower && info.sensorId == 0)
        {
            return &tal::nst::gpu::peak_power;
        }
        if (energy && info.sensorId == 0)
        {
            return &tal::nst::gpu::energy;
        }
        if (voltage && info.sensorId == 0)
        {
            return &tal::nst::gpu::voltage;
        }
        return nullptr;
    }
    if (deviceType != NSM_DEV_ID_MCTP_BRIDGE)
    {
        return nullptr;
    }
    const uint8_t deviceRole = device.getDeviceRole();
    // The hot-swap controller of a GPU module and its companion, read
    // through the GPU SMA.
    if (deviceRole == gpuSmaDeviceRole)
    {
        if (const auto* hotSwap = gpuSmaHotSwapDefinitionFor(info))
        {
            return hotSwap;
        }
    }
    // The bus bar thermistor and the CPU temperatures the SMA of a
    // processor module reads. No other board of that role has these ids.
    if (deviceRole == processorModuleSmaDeviceRole && temp)
    {
        switch (info.sensorId)
        {
            case smaBusBarTemperatureSensorId:
                return &tal::nst::processor_module::busbar_temperature;
            case smaCpuDieTemperatureSensorId:
                return &tal::nst::processor_module::cpu_die_temperature;
            case smaCpuSocTemperatureSensorId:
                return &tal::nst::processor_module::cpu_soc_temperature;
            default:
                break;
        }
    }
    // SMA / management controllers (the MCTP bridge device type on VR-NVL)
    if (temp)
    {
        // The SMAs on the IO boards and on bay C (managed by the BMC) are
        // two device types in the catalog, each with one row: the SMA die
        // temperature. The bay C SMA is known by its own NSM device role
        // where the platform gives it one. Where both carry the IO board
        // role the NSM fields are the same, so the entity-manager name
        // decides (same stopgap as for the GPU SMA below).
        if (device.getDeviceRole() == bayCSmaDeviceRole)
        {
            return info.sensorId == smaDieTemperatureSensorId
                       ? &tal::nst::bay_c_sma::die_temperature
                       : nullptr;
        }
        if (device.getDeviceRole() == boardSmaDeviceRole)
        {
            if (info.sensorId != smaDieTemperatureSensorId)
            {
                return nullptr;
            }
            if (info.name.find("IO_Board_SMA") != std::string::npos)
            {
                return &tal::nst::io_board_sma::die_temperature;
            }
            if (info.name.find("Bay_C_SMA") != std::string::npos)
            {
                return &tal::nst::bay_c_sma::die_temperature;
            }
            return nullptr;
        }
        const bool gpuSma = info.name.find("GPU_SMA") != std::string::npos;
        switch (info.sensorId)
        {
            case smaDieTemperatureSensorId:
                return gpuSma
                           ? &tal::nst::gpu_sma::die_temperature
                           : &tal::nst::processor_module::sma_die_temperature;
            case smaExternalTemperatureSensorId:
                return &tal::nst::processor_module::external_sma_temperature;
            case smaGpuVrTemperatureSensorId:
                return &tal::nst::processor_module::gpu_vr_temperature;
            default:
                return nullptr;
        }
    }
    return nullptr;
}

/**
 * The rule that names the catalog row for an nsmd composite sensor: a value
 * nsmd derives from other sensors and that never passes definitionFor(). The
 * one row is the total GPU power (the sum of the GPU power readings), owned
 * by the SMA of a processor module managed by the HMC. Inputs are the name
 * of the composite and the device kind it is created for. A baseboard SMA
 * has a composite of the same name and is not a processor module: the kind
 * tells them apart. Returns nullptr when the composite is not streamed.
 */
inline const tal::nst::Definition*
    definitionForComposite(std::string_view name, std::string_view deviceKind)
{
    if (deviceKind == processorModuleSmaKind &&
        name == totalGpuPowerSensorPath.filename().string())
    {
        return &tal::nst::processor_module::total_gpu_power;
    }
    return nullptr;
}

} // namespace nsm::nst
