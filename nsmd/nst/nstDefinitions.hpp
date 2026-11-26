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
 * NST streaming in nsmd (design chapter 4; producer contract v3, D4-15).
 * nsmd's whole contribution is two static facts per value, carried on the
 * records it already hands to nvidia-tal (tal::TelemetryData::definition and
 * ::identity): the catalogue row the value is, and the identity of the device
 * it belongs to (the MCTP endpoint UUID, DGXOPENBMC-30949). The nvidia-tal
 * NST module registers a value at first sight of a record that carries both,
 * rebinds it when the identity changes and owns catalogue, libnst, transport,
 * settings and counters. There is no registration call and no lifecycle hook
 * in nsmd (nvidia-tal lib/nst/README.md).
 *
 * This header holds the one rule nsmd owns: which catalogue row an nsmd
 * numeric sensor is. The knob side is nstKnobBridge.hpp.
 */
namespace nsm::nst
{

/**
 * The rule that names the catalogue row for an nsmd numeric sensor. Inputs
 * are what the sensor was created from: the device's NSM identification, the
 * NSM sensor type and sensor id of the entity-manager definition. The names
 * on the right are the catalogue's generated constants (nvidia-tal
 * nst/definitions.hpp): a name the catalogue does not define does not build.
 * Returns nullptr when the sensor is not streamed.
 *
 * STOPGAP parts (clean-up X6 / laundry): the two SMA-attached board schemas
 * cannot be told apart from the NSM fields alone on this platform, so the
 * entity-manager name decides between "gpu_sma" and "processor_module" until
 * the entity-manager definition carries the catalogue device type.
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
