/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "nsmDevice.hpp"
#include "nsmNumericSensor/nsmNumericSensorFactory.hpp"

#include <nst/definitions.hpp>
#include <tal.hpp>

#include <string>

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

/** NSM_Temp sensor ids of the SMA on the VR-NVL processor module: the
 *  external (board) temperature, the SMA die temperature and the GPU
 *  voltage-regulator temperature. */
constexpr uint8_t smaExternalTemperatureSensorId = 16;
constexpr uint8_t smaDieTemperatureSensorId = 17;
constexpr uint8_t smaGpuVrTemperatureSensorId = 18;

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
 * the entity-manager definition carries the catalog device type.
 */
inline const tal::nst::Definition* definitionFor(const NumericSensorInfo& info,
                                                 NsmDevice& device)
{
    const uint8_t deviceType = device.getDeviceType();
    const bool temp = info.type == "NSM_Temp";
    const bool power = info.type == "NSM_Power";
    const bool energy = info.type == "NSM_Energy";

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
        if (power && info.sensorId == 5)
        {
            return &tal::nst::gpu::recommended_power_limit;
        }
        if (power && info.sensorId == 6)
        {
            return &tal::nst::gpu::recommended_base_power;
        }
        if (energy && info.sensorId == 0)
        {
            return &tal::nst::gpu::energy;
        }
        return nullptr;
    }
    // SMA / management controllers (the MCTP bridge device type on VR-NVL)
    if (deviceType == NSM_DEV_ID_MCTP_BRIDGE && temp)
    {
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

} // namespace nsm::nst
