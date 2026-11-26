/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "nsmDevice.hpp"
#include "nsmSetAsync/asyncOperationManager.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdeventplus/event.hpp>
#include <tal.hpp>
#include <tal_poster.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>

/**
 * Actuation bridge (producer contract v3). A GPU
 * power-limit control declares its catalog knobs with ONE
 * tal::TelemetryAggregator::registerKnob call per knob,
 *
 *   key  = (object path, interface, property): the REAL D-Bus property of
 *          the control object whose value the knob's write changes; the
 *          module never reads it, it names the knob in the D-Bus read-out
 *   meta = KnobMeta{&tal::nst::gpu::knobs::<name>, device.nstIdentity(),
 *          anchorPath}
 *
 * where the identity may still be empty (entity-manager configuration before
 * MCTP discovery): the module HOLDS the knob until the first record of its
 * anchor path carries the identity (contract v3 C.8). The anchor is the
 * knob's own object path when that path is fed (PowerLimitWatts on the GPU
 * inventory object, fed by NsmPowerCap; the base power limit control
 * object, fed by NsmPersistentPowerLimit and NsmOneShotPowerLimit).
 *
 * The one GPU knob, keyed on its object's Control.Power.Persistency
 * property (the one-shot write lands in OneShotPowerLimit, fed as a record
 * of the same object):
 *
 *   gpu::knobs::base_power_limit_oneshot
 *       Oem.Nvidia.GPUBasePowerWatts.SetPoint, one-shot write,
 *       key OneShotPowerLimit
 *
 * The persistent write of GPUBasePowerWatts and both writes of
 * PowerLimitWatts (the GPU power cap) stay Redfish-only: the catalogue
 * carries no knob for them. Whether a knob is announced over NST is the
 * catalog's `announce` flag.
 * The module runs the setter on nsmd's loop through the poster (loopPost);
 * nsmd never sees the request. This header is the glue between the module's
 * KnobApply shape and nsmd's asynchronous setters; it holds no state beyond
 * the one poster.
 */
namespace nsm::nst
{

/** The asynchronous setter of a power-limit control: the AsyncSetOperation
 *  handler shape, value = tuple<bool persistent, uint32_t watts>. */
using KnobSetter = std::function<requester::Coroutine(
    const AsyncSetOperationValueType&, AsyncOperationStatusType*,
    std::shared_ptr<NsmDevice>)>;

inline tal::nst::KnobStatus knobStatus(AsyncOperationStatusType status)
{
    switch (status)
    {
        case AsyncOperationStatusType::Success:
            return tal::nst::KnobStatus::Ok;
        case AsyncOperationStatusType::InvalidArgument:
            return tal::nst::KnobStatus::InvalidValue;
        case AsyncOperationStatusType::UnsupportedRequest:
            return tal::nst::KnobStatus::Unsupported;
        case AsyncOperationStatusType::Timeout:
            return tal::nst::KnobStatus::Timeout;
        default:
            return tal::nst::KnobStatus::Failed;
    }
}

/** Detached coroutine on nsmd's loop: the same asynchronous setter the
 *  AsyncOperationManager runs for a D-Bus PATCH, completion reported through
 *  done(). */
inline requester::Coroutine applyPowerLimit(KnobSetter setter,
                                            std::shared_ptr<NsmDevice> device,
                                            uint32_t watts, bool persistent,
                                            tal::nst::KnobDone done)
{
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    try
    {
        co_await setter(std::make_tuple(persistent, watts), &status, device);
    }
    catch (const std::exception& e)
    {
        lg2::error("NST: power-limit apply threw: {ERR}", "ERR", e.what());
        status = AsyncOperationStatusType::InternalFailure;
    }
    done(knobStatus(status));
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

/** The hop from the module's worker onto nsmd's default sd_event loop: one
 *  poster for the process. */
inline tal::nst::LoopPost loopPost()
{
    static std::unique_ptr<tal::LoopPoster> poster;
    if (!poster)
    {
        poster = std::make_unique<tal::LoopPoster>(
            sdeventplus::Event::get_default());
    }
    return poster->asPost();
}

/** The module's KnobApply for a power-limit setter: validates the requested
 *  watts, then runs the setter as a detached coroutine on nsmd's loop (the
 *  module always calls Apply through loopPost(), so this runs on the loop).
 *  `persistent` is what this knob's write means to the device. */
inline tal::nst::KnobApply makeApply(KnobSetter setter,
                                     std::shared_ptr<NsmDevice> device,
                                     bool persistent)
{
    return [setter = std::move(setter), device = std::move(device),
            persistent](double watts, tal::nst::KnobDone done) {
        if (!(watts >= 0.0) ||
            watts > static_cast<double>(std::numeric_limits<uint32_t>::max()))
        {
            done(tal::nst::KnobStatus::InvalidValue);
            return;
        }
        applyPowerLimit(setter, device,
                        static_cast<uint32_t>(std::llround(watts)), persistent,
                        std::move(done))
            .detach();
    };
}

} // namespace nsm::nst
