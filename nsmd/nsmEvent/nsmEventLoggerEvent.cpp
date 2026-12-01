// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "nsmEventLoggerEvent.hpp"

#include "diagnostics.h"

#include "dBusAsyncUtils.hpp"
#include "nsmDevice.hpp"
#include "nsmEventInfo.hpp"
#include "nsmObjectFactory.hpp"
#include "sensorManager.hpp"
#include "utils.hpp"

#include <com/nvidia/STEL/common.hpp>
#include <phosphor-logging/lg2.hpp>

#include <exception>
#include <limits>
#include <utility>

namespace nsm
{
namespace
{

using STEL = sdbusplus::common::com::nvidia::STEL;

const auto collectorPath = std::string(STEL::namespace_path::value) + '/' +
                           STEL::namespace_path::collector;

static void incrementCounter(uint64_t& counter)
{
    if (counter != std::numeric_limits<uint64_t>::max())
    {
        ++counter;
    }
}

} // namespace

NsmEventLoggerEvent::NsmEventLoggerEvent(const std::string& name,
                                         const std::string& type,
                                         const std::string& staticDeviceKey,
                                         const std::string& originOfCondition,
                                         std::weak_ptr<NsmDevice> device) :
    NsmEvent(name, type), state(std::make_shared<ReceiverState>()),
    device(device)
{
    state->staticDeviceKey = staticDeviceKey;
    state->originOfCondition = originOfCondition;
    state->receiverStartMonotonicUs = utils::getCurrentSteadyClockTimestampUs();
}

int NsmEventLoggerEvent::handle(eid_t eid, NsmType type, NsmEventId eventId,
                                const nsm_msg* event, size_t eventLen)
{
    if (type != NSM_TYPE_DIAGNOSTIC || eventId != NSM_EVENT_LOGGER_EVENT)
    {
        return NSM_SW_ERROR_DATA;
    }

    Record record;
    const uint8_t* source = nullptr;
    auto rc = decode_nsm_event_logger_event(
        event, eventLen, &record.flags, &record.sequence, &record.recordCount,
        &source, &record.sourceLength);
    if (state->shouldLog("Event Logger decode", nsm_sw_codes(rc)))
    {
        lg2::warning("Event Logger: invalid record", "EID", eid, "RC", rc);
    }
    if (rc != NSM_SW_SUCCESS)
    {
        return rc;
    }
    auto sourceDevice = device.lock();
    const bool sourceMismatch = !sourceDevice || sourceDevice->getEid() != eid;
    if (state->shouldLog("Event Logger source mapping", sourceMismatch))
    {
        lg2::warning("Event Logger: source does not match configured GPU",
                     "EID", eid, "GPU", state->originOfCondition);
    }
    if (sourceMismatch)
    {
        return NSM_SW_ERROR_DATA;
    }

    const auto* bytes = reinterpret_cast<const uint8_t*>(event);
    record.sourceOffset = static_cast<size_t>(source - bytes);
    if (record.sourceOffset > eventLen ||
        record.sourceLength > eventLen - record.sourceOffset)
    {
        return NSM_SW_ERROR_LENGTH;
    }
    record.eid = eid;
    record.deviceUuid = getEventDeviceUuid(device);
    record.mctpUuid = sourceDevice->getUuid();
    record.receiptRealtimeMs = utils::getReadingTimestamp();
    record.receiptMonotonicUs = utils::getCurrentSteadyClockTimestampUs();
    record.wire.assign(bytes, bytes + eventLen);

    submit(state, std::move(record));
    // Submission is asynchronous; this is not a persistence acknowledgement.
    return NSM_SW_SUCCESS;
}

NsmEventLoggerEvent::Metadata
    NsmEventLoggerEvent::buildMetadata(const ReceiverState& state,
                                       const Record& record)
{
    Metadata data{
        {"STEL_METADATA_VERSION", uint64_t{1}},
        {"NSM_MESSAGE_LENGTH", uint64_t{record.wire.size()}},
        {"STEL_NATIVE_OFFSET", uint64_t{record.sourceOffset}},
        {"STEL_NATIVE_LENGTH", uint64_t{record.sourceLength}},
        {"NSM_MESSAGE_TYPE", uint64_t{NSM_TYPE_DIAGNOSTIC}},
        {"NSM_EVENT_ID", uint64_t{NSM_EVENT_LOGGER_EVENT}},
        {"NSM_EVENT_VERSION", uint64_t{NSM_EVENT_VERSION}},
        {"NSM_EVENT_CLASS", uint64_t{NSM_GENERAL_EVENT_CLASS}},
        {"NSM_EVENT_STATE", uint64_t{0}},
        {"NSM_EVENT_ACKR", uint64_t{0}},
        {"NSM_EVENT_DATA_LENGTH",
         uint64_t{NSM_EVENT_LOGGER_ENVELOPE_SIZE + record.sourceLength}},
        {"STEL_RECORD_VERSION", uint64_t{NSM_EVENT_LOGGER_RECORD_VERSION}},
        {"STEL_LOG_TYPE", uint64_t{0}},
        {"STEL_RECORD_COUNT", uint64_t{record.recordCount}},
        {"STEL_SEQUENCE", uint64_t{record.sequence}},
        {"STEL_FLAGS", uint64_t{record.flags}},
        {"STEL_FIRMWARE_LOST",
         uint64_t{(record.flags & NSM_EVENT_LOGGER_FLAG_LOST) != 0}},
        {"NSM_CONFIGURATION_DEVICE_KEY", state.staticDeviceKey},
        {"MCTP_EID", uint64_t{record.eid}},
        {"HMC_RECEIPT_REALTIME_MS", record.receiptRealtimeMs},
        {"HMC_RECEIPT_MONOTONIC_US", record.receiptMonotonicUs},
        {"HMC_RECEIVER_START_MONOTONIC_US", state.receiverStartMonotonicUs},
        {"HMC_SUBMISSION_UNCONFIRMED_TOTAL", state.submissionFailures}};
    if (!record.deviceUuid.empty())
    {
        data.emplace("GPU_DEVICE_UUID", record.deviceUuid);
    }
    if (!record.mctpUuid.empty())
    {
        data.emplace("MCTP_ENDPOINT_UUID", record.mctpUuid);
    }
    return data;
}

void NsmEventLoggerEvent::submit(std::shared_ptr<ReceiverState> state,
                                 Record record)
{
    try
    {
        auto& connection = utils::DBusHandler::getAsioConnection();
        // This serializes the owned wire bytes into one asynchronous request.
        // There is no local queue, preflight call, retry or filesystem work.
        connection->async_method_call(
            [state, eid = record.eid](const boost::system::error_code& ec) {
            submissionResult(state, eid, !ec);
        }, STEL::default_service, collectorPath, STEL::interface,
            "AppendRecord",
            sdbusplus::message::object_path{state->originOfCondition},
            record.wire, buildMetadata(*state, record));
    }
    catch (const std::exception&)
    {
        // Construction or serialization can fail before a callback exists.
        // Record the unconfirmed submission without exposing exception text.
        submissionResult(state, record.eid, false,
                         "could not construct or submit AppendRecord");
    }
}

void NsmEventLoggerEvent::submissionResult(
    const std::shared_ptr<ReceiverState>& state, eid_t eid, bool accepted,
    const char* localFailure)
{
    if (!accepted)
    {
        // A lost reply leaves admission unknown. Retrying could duplicate a
        // record already queued by the recorder.
        incrementCounter(state->submissionFailures);
    }
    if (state->shouldLog("Event Logger admission", !accepted,
                         localFailure != nullptr))
    {
        lg2::warning("Event Logger: recorder acceptance not confirmed: {CAUSE}",
                     "EID", eid, "TOTAL", state->submissionFailures, "CAUSE",
                     localFailure ? localFailure : "AppendRecord call failed");
    }
}

requester::Coroutine createNsmEventLoggerEvent(SensorManager& manager,
                                               const std::string& interface,
                                               const std::string& objPath)
{
    const auto properties = co_await utils::coGetAllDbusProperty(
        utils::entityManagerServiceStr, objPath, interface);
    const auto name = utils::getOptionalString(properties, "Name");
    const auto uuid = utils::getOptionalString(properties, "UUID");
    const auto origin = utils::getOptionalString(properties,
                                                 "OriginOfCondition");
    if (!name || name->empty() || !uuid || uuid->empty() || !origin ||
        origin->empty())
    {
        lg2::error("Event Logger: missing or invalid configuration", "PATH",
                   objPath);
        co_return NSM_SW_ERROR_DATA;
    }
    auto device = manager.getNsmDeviceFromStaticUUID(*uuid);
    if (!device)
    {
        lg2::error("Event Logger: unable to resolve configured device", "PATH",
                   objPath);
        co_return NSM_SW_ERROR;
    }
    if (device->getDeviceType() != NSM_DEV_ID_GPU)
    {
        lg2::error("Event Logger: configuration does not select a GPU", "PATH",
                   objPath);
        co_return NSM_SW_ERROR_DATA;
    }
    const auto type = interface.substr(interface.find_last_of('.') + 1);
    auto event = std::make_shared<NsmEventLoggerEvent>(
        utils::makeDBusNameValid(*name), type, *uuid, *origin, device);
    const auto status = device->addDeviceEvent(
        std::move(event), NSM_TYPE_DIAGNOSTIC, NSM_EVENT_LOGGER_EVENT);
    if (status != NSM_SW_SUCCESS)
    {
        lg2::error("Event Logger: duplicate GPU receiver", "PATH", objPath);
    }
    co_return status;
}

REGISTER_NSM_CREATION_FUNCTION(
    createNsmEventLoggerEvent,
    "xyz.openbmc_project.Configuration.NSM_Event_Logger");

} // namespace nsm
