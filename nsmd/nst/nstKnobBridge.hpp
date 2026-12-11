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
#include <optional>
#include <string>
#include <tuple>
#include <utility>

/**
 * Actuation bridge (producer contract v3): the knobs nsmd offers over NST.
 *
 * A knob is the NST face of a control nsmd can already set through D-Bus.
 * The control registers its D-Bus PATCH with the AsyncOperationManager as an
 * AsyncSetOperationInfo (handler, sensor, device); the knob runs that same
 * operation: the handler with the knob's value, then the refresh of the
 * sensor, so the control's value is read back from the device after the
 * write. Unlike a D-Bus PATCH, the knob reports its outcome before the
 * refresh (see applyKnob). A control declares each catalog knob with one
 * nst::registerKnob call next to its PATCH registration:
 *
 *   nst::registerKnob(objPath, interface, property, meta, operation,
 *                     toValue);
 *
 *   key      = (objPath, interface, property): the REAL D-Bus property of
 *              the control object whose value the knob's write changes; the
 *              module never reads it, it names the knob in the D-Bus
 *              read-out
 *   meta     = KnobMeta{&tal::nst::<schema>::knobs::<name>,
 *              device.nstIdentity(), anchorPath}
 *   operation = the control's PATCH AsyncSetOperationInfo
 *   toValue  = KnobValue: the knob's number (the module hands every knob
 *              value over as a double) to the value the operation's handler
 *              takes, or nullopt to refuse it as InvalidValue
 *
 * The identity in meta may still be empty (entity-manager configuration
 * before MCTP discovery): the module HOLDS the knob until the first record
 * of its anchor path carries the identity (contract v3 C.8). The anchor is
 * the knob's own object path when that path is fed.
 *
 * Adding a knob: its catalog entry in nvidia-tal, then one registerKnob call
 * for a control that registers its PATCH operation; a new KnobValue only
 * when no converter below matches what the handler takes.
 *
 * The knobs today, keyed on the control object's Control.Power.Persistency
 * property (the one-shot write lands in OneShotPowerLimit, fed as a record of
 * the same object):
 *
 *   gpu::knobs::base_power_limit_oneshot
 *       Oem.Nvidia.GPUBasePowerWatts.SetPoint, one-shot write,
 *       key OneShotPowerLimit, toValue powerLimitValue(false)
 *
 * The persistent write of GPUBasePowerWatts and both writes of
 * PowerLimitWatts (the GPU power cap) stay Redfish-only: the catalogue
 * carries no knob for them. Whether a knob is announced over NST is the
 * catalog's `announce` flag.
 *
 * The module runs Apply on nsmd's loop through the poster (loopPost); nsmd
 * never sees the request. This header holds no state beyond the one poster.
 */
namespace nsm::nst
{

/** A knob's value converter: the number the module hands over to the value
 *  the control's PATCH handler takes; nullopt refuses it as InvalidValue
 *  without running the operation. */
using KnobValue =
    std::function<std::optional<AsyncSetOperationValueType>(double)>;

/** The converter of a power-limit knob: watts from 0 to the largest
 *  uint32_t, rounded to the nearest watt, as tuple{persistent, watts}, the
 *  value of the power-limit PATCH handlers. `persistent` is what this knob's
 *  write means to the device. */
inline KnobValue powerLimitValue(bool persistent)
{
    return [persistent](
               double watts) -> std::optional<AsyncSetOperationValueType> {
        if (!(watts >= 0.0) ||
            watts > static_cast<double>(std::numeric_limits<uint32_t>::max()))
        {
            return std::nullopt;
        }
        return std::make_tuple(persistent,
                               static_cast<uint32_t>(std::llround(watts)));
    };
}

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

/** Detached coroutine on nsmd's loop: the control's PATCH operation, the
 *  handler with the knob's value, then the refresh of the operation's sensor
 *  when the device is online, so the control's value is read back from the
 *  device. A handler that throws is reported to the requester as in the
 *  AsyncOperationManager's setImpl: InvalidArgument stays InvalidArgument,
 *  any other std::exception is InternalFailure, and there is no refresh.
 *  One difference from a D-Bus PATCH: the outcome is reported through done()
 *  right after the handler, so the reply does not wait for the refresh. The
 *  refresh has no handler here: an exception from it leaves this coroutine
 *  (requester::Coroutine logs and keeps it) after the reply, so the reported
 *  outcome stays as it was, where setImpl, which reports after the refresh,
 *  would report InternalFailure. */
inline requester::Coroutine applyKnob(AsyncSetOperationInfo operation,
                                      AsyncSetOperationValueType value,
                                      tal::nst::KnobDone done)
{
    AsyncOperationStatusType status = AsyncOperationStatusType::Success;
    bool threw = false;
    try
    {
        co_await operation.handler(value, &status, operation.device);
    }
    catch (
        const sdbusplus::error::xyz::openbmc_project::common::InvalidArgument&)
    {
        lg2::error("NST: knob apply refused the value as an invalid argument");
        status = AsyncOperationStatusType::InvalidArgument;
        threw = true;
    }
    catch (const std::exception& e)
    {
        lg2::error("NST: knob apply threw: {ERR}", "ERR", e.what());
        status = AsyncOperationStatusType::InternalFailure;
        threw = true;
    }
    done(knobStatus(status));

    if (!threw && operation.sensor && operation.device->isOnline())
    {
        co_await operation.sensor->update(operation.device);
    }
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

/** The module's KnobApply for a control: converts the knob's value, then runs
 *  the control's PATCH operation as a detached coroutine on nsmd's loop (the
 *  module always calls Apply through loopPost(), so this runs on the loop). A
 *  value the converter refuses is InvalidValue, with no write. */
inline tal::nst::KnobApply makeApply(AsyncSetOperationInfo operation,
                                     KnobValue toValue)
{
    return [operation = std::move(operation), toValue = std::move(toValue)](
               double knobValue, tal::nst::KnobDone done) {
        auto value = toValue(knobValue);
        if (!value)
        {
            done(tal::nst::KnobStatus::InvalidValue);
            return;
        }
        applyKnob(operation, std::move(*value), std::move(done)).detach();
    };
}

/** Declare one catalog knob of a control to the NST module (see the comment
 *  at the top of this header). A failure (the poster could not be created)
 *  is logged and leaves the control without the knob; the control and its
 *  PATCH path are unaffected. Returns true when the module took the knob. */
inline bool
    registerKnob(const std::string& objPath, const std::string& interface,
                 const std::string& property, const tal::nst::KnobMeta& meta,
                 AsyncSetOperationInfo operation, KnobValue toValue) noexcept
{
    try
    {
        return tal::TelemetryAggregator::registerKnob(
            objPath, interface, property, meta,
            makeApply(std::move(operation), std::move(toValue)), loopPost());
    }
    catch (const std::exception& e)
    {
        lg2::error("NST: knob {PROP} of {PATH} not declared: {ERR}", "PROP",
                   property, "PATH", objPath, "ERR", e.what());
        return false;
    }
}

} // namespace nsm::nst
