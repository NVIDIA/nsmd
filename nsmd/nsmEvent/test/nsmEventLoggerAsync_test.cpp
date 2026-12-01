// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

// This executable links production dBusHandler.cpp and socketIo.cpp, not the
// always-success D-Bus or POSIX socket mocks. Run on an isolated system bus.
#include "dBusAsyncUtils.hpp"
#include "test/commonMock.hpp"

#include <com/nvidia/STEL/common.hpp>
#include <sdbusplus/asio/object_server.hpp>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <variant>
#include <vector>
#undef protected
#undef private

#define private public
#include "diagnostics.h"

#include "nsmEventLoggerEvent.hpp"
#undef private

namespace
{
using namespace nsm;
using STEL = sdbusplus::common::com::nvidia::STEL;
using Metadata = std::map<std::string, std::variant<std::string, uint64_t>>;
using Bytes = std::vector<uint8_t>;

Bytes record(uint16_t sequence = 0x1234,
             const Bytes& native = {0xaa, 0x00, 0xff}, uint8_t flags = 1)
{
    Bytes wire(19 + native.size());
    EXPECT_EQ(encode_nsm_event_logger_event(
                  3, flags, sequence, native.data(), native.size(),
                  reinterpret_cast<nsm_msg*>(wire.data()), wire.size()),
              NSM_SW_SUCCESS);
    return wire;
}

class EventLoggerAsyncTest : public testing::Test
{
  protected:
    static constexpr auto staticKey = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:1";
    static constexpr auto inventoryPath =
        "/xyz/openbmc_project/inventory/system/chassis/GPU_1";
    static constexpr auto deviceGuid = "6463b098-ca8d-55c1-a65a-4d03c14fb86d";
    static constexpr auto endpointUuid = "8463b098-ca8d-55c1-a65a-4d03c14fb86d";
    static constexpr auto service = STEL::default_service;
    static inline const auto path = std::string(STEL::namespace_path::value) +
                                    '/' + STEL::namespace_path::collector;
    static constexpr auto interface = STEL::interface;
    std::shared_ptr<sdbusplus::asio::connection> connection;
    std::unique_ptr<sdbusplus::asio::object_server> server;
    std::shared_ptr<sdbusplus::asio::dbus_interface> appendInterface;
    std::shared_ptr<MockNsmDevice> gpu;
    std::unique_ptr<NsmEventLoggerEvent> receiver;
    std::shared_ptr<NsmEventLoggerEvent::ReceiverState> state;
    std::optional<sdeventplus::Event> loopOwner;
    sd_event* loop = nullptr;
    bool acquiredName = false;
    bool attached = false;
    bool rejectAppend = false;
    bool holdAppendReplies = false;
    sd_bus_slot* manualAppendSlot = nullptr;
    std::vector<sd_bus_message*> heldAppends;
    std::vector<std::string> sources;
    std::vector<Metadata> writes;
    std::vector<std::string> destinations;
    std::vector<Bytes> wireRecords;

    void SetUp() override
    {
        // Meson launches a fresh session bus with dbus-run-session. Ensure
        // the production connection uses that bus, including under root.
        ASSERT_STREQ(std::getenv("NSMD_ASYNC_TEST_PRIVATE_BUS"), "1");
        const auto* address = std::getenv("DBUS_SESSION_BUS_ADDRESS");
        ASSERT_NE(address, nullptr);
        const std::string sessionAddress(address);
        ASSERT_TRUE(sessionAddress.starts_with("unix:path=/tmp/dbus-") ||
                    sessionAddress.starts_with("unix:abstract=/tmp/dbus-"));
        ASSERT_EQ(sessionAddress.find(';'), std::string::npos);
        ASSERT_EQ(setenv("DBUS_STARTER_BUS_TYPE", "session", 1), 0);
        ASSERT_EQ(setenv("DBUS_STARTER_ADDRESS", sessionAddress.c_str(), 1), 0);
        ASSERT_EQ(setenv("DBUS_SYSTEM_BUS_ADDRESS", sessionAddress.c_str(), 1),
                  0);
        connection = utils::DBusHandler::getAsioConnection();
        ASSERT_NE(connection, nullptr);
        const char* actualAddress = nullptr;
        ASSERT_GE(
            sd_bus_get_address(
                sdbusplus::bus::details::bus_friend::get_busp(*connection),
                &actualAddress),
            0);
        ASSERT_NE(actualAddress, nullptr);
        ASSERT_EQ(sessionAddress, actualAddress);
        // Unlike request_name(), flags=0 cannot replace an existing owner.
        ASSERT_EQ(
            sd_bus_request_name(
                sdbusplus::bus::details::bus_friend::get_busp(*connection),
                service, 0),
            1);
        acquiredName = true;
        server = std::make_unique<sdbusplus::asio::object_server>(connection);
        appendInterface = server->add_interface(path, interface);
        appendInterface->register_method(
            "AppendRecord",
            [this](sdbusplus::message_t& request,
                   const sdbusplus::message::object_path& source,
                   const Bytes& wire, const Metadata& data) {
            destinations.emplace_back(request.get_destination());
            sources.push_back(source.str);
            wireRecords.push_back(wire);
            writes.push_back(data);
            if (rejectAppend)
            {
                throw sdbusplus::exception::SdBusError(EIO,
                                                       "Injected append error");
            }
        });
        ASSERT_TRUE(appendInterface->initialize());
        gpu = std::make_shared<MockNsmDevice>(NSM_DEV_ID_GPU, 1, "MCTP_EID",
                                              "12", NSM_DEV_ROLE_RESERVED);
        gpu->deviceUuid = deviceGuid;
        gpu->uuid = endpointUuid;
        loopOwner = static_cast<const sdeventplus::Event&>(gpu->getEvent());
        loop = loopOwner->get();
        connection->attach_event(loop, SD_EVENT_PRIORITY_NORMAL);
        attached = true;
        receiver = std::make_unique<NsmEventLoggerEvent>(
            "Logger", "NSM_Event_Logger",
            "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:1",
            "/xyz/openbmc_project/inventory/system/chassis/GPU_1", gpu);
        state = receiver->state;
    }

    bool pumpUntil(const std::function<bool()>& condition)
    {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::seconds(3);
        while (!condition() && std::chrono::steady_clock::now() < deadline)
        {
            if (sd_event_run(loop, 10000) < 0)
            {
                ADD_FAILURE() << "sd-event failed";
                return false;
            }
        }
        return condition();
    }

    bool pending() const
    {
        // The fixture and live receiver own state; each outstanding submission
        // owns another reference until its final D-Bus callback returns.
        return state && state.use_count() > (receiver ? 2 : 1);
    }

    void TearDown() override
    {
        finishHeldAppends();
        if (pending())
        {
            if (!pumpUntil([this] { return !pending(); }))
            {
                ADD_FAILURE() << "Pending callbacks did not drain; stopping "
                                 "before fixture-owned callback state is freed";
                // Continuing to another fixture could dispatch this worker's
                // pending messages to that fixture's collector service.
                std::abort();
            }
        }
        receiver.reset();
        manualAppendSlot = sd_bus_slot_unref(manualAppendSlot);
        appendInterface.reset();
        server.reset();
        if (connection && attached)
        {
            connection->detach_event();
        }
        if (connection && acquiredName)
        {
            EXPECT_GE(
                sd_bus_release_name(
                    sdbusplus::bus::details::bus_friend::get_busp(*connection),
                    service),
                0);
        }
        state.reset();
        gpu.reset();
        loopOwner.reset();
    }

    int accept(const Bytes& wire)
    {
        return receiver->handle(12, NSM_TYPE_DIAGNOSTIC, NSM_EVENT_LOGGER_EVENT,
                                reinterpret_cast<const nsm_msg*>(wire.data()),
                                wire.size());
    }

    int accept(uint16_t sequence)
    {
        return accept(record(sequence, {0xaa, 0x00, 0xff}, 0));
    }

    Metadata metadata()
    {
        drain();
        EXPECT_FALSE(writes.empty());
        return writes.empty() ? Metadata{} : writes.back();
    }

    void drain()
    {
        ASSERT_TRUE(pumpUntil([this] { return !pending(); }));
    }

    void installControlledAppend()
    {
        server->remove_interface(appendInterface);
        appendInterface.reset();
        // A raw test endpoint lets the test hold replies while later
        // AppendRecord calls arrive. No production scheduler or D-Bus helper is
        // mocked.
        static const sd_bus_vtable methods[] = {
            SD_BUS_VTABLE_START(0),
            SD_BUS_METHOD("AppendRecord", "oaya{sv}", "",
                          [](sd_bus_message* request, void* context,
                             sd_bus_error*) -> int {
            auto& fixture = *static_cast<EventLoggerAsyncTest*>(context);
            if (fixture.holdAppendReplies)
            {
                fixture.heldAppends.push_back(sd_bus_message_ref(request));
                return 1;
            }
            return sd_bus_reply_method_return(request, nullptr);
        },
                          SD_BUS_VTABLE_UNPRIVILEGED),
            SD_BUS_VTABLE_END};
        ASSERT_GE(
            sd_bus_add_object_vtable(
                sdbusplus::bus::details::bus_friend::get_busp(*connection),
                &manualAppendSlot, path.c_str(), interface, methods, this),
            0);
    }

    void finishHeldAppends()
    {
        holdAppendReplies = false;
        for (auto* request : heldAppends)
        {
            EXPECT_GE(sd_bus_reply_method_return(request, nullptr), 0);
            sd_bus_message_unref(request);
        }
        heldAppends.clear();
    }
};

TEST_F(EventLoggerAsyncTest, AppendsOwnedPayloadWithoutAnEventLog)
{
    ASSERT_EQ(accept(7), NSM_SW_SUCCESS);
    EXPECT_TRUE(writes.empty()); // No synchronous call in receive callback.
    EXPECT_TRUE(pending());
    drain();
    ASSERT_EQ(writes.size(), 1u);
    ASSERT_EQ(wireRecords.size(), 1u);
    EXPECT_EQ(wireRecords[0], record(7, {0xaa, 0x00, 0xff}, 0));
    EXPECT_FALSE(writes[0].contains("namespace"));
    EXPECT_FALSE(writes[0].contains("NSM_MESSAGE_HEX"));
    EXPECT_FALSE(writes[0].contains("STEL_NATIVE_HEX"));
    EXPECT_EQ(state->submissionFailures, 0u);
}

TEST_F(EventLoggerAsyncTest, CallsPdcDirectlyWithoutNamespacePreflight)
{
    ASSERT_EQ(accept(8), NSM_SW_SUCCESS);
    drain();
    ASSERT_EQ(destinations.size(), 1u);
    EXPECT_EQ(destinations[0], service);
}

TEST_F(EventLoggerAsyncTest, PendingAppendSurvivesWellKnownNameRelease)
{
    installControlledAppend();
    holdAppendReplies = true;
    ASSERT_EQ(accept(8), NSM_SW_SUCCESS);
    ASSERT_TRUE(pumpUntil([this] { return heldAppends.size() == 1; }));
    ASSERT_GE(sd_bus_release_name(
                  sdbusplus::bus::details::bus_friend::get_busp(*connection),
                  service),
              0);
    acquiredName = false;
    finishHeldAppends();
    drain();
    EXPECT_EQ(state->submissionFailures, 0u);
}

TEST_F(EventLoggerAsyncTest, MissingCollectorInterfaceDoesNotCreateElsewhere)
{
    server->remove_interface(appendInterface);
    appendInterface.reset();
    ASSERT_EQ(accept(1), NSM_SW_SUCCESS);
    ASSERT_EQ(accept(2), NSM_SW_SUCCESS);
    drain();
    EXPECT_TRUE(writes.empty());
    EXPECT_EQ(state->submissionFailures, 2u);
}

TEST_F(EventLoggerAsyncTest, MissingPdcServiceDoesNotBlockOrCreateElsewhere)
{
    ASSERT_GE(sd_bus_release_name(
                  sdbusplus::bus::details::bus_friend::get_busp(*connection),
                  service),
              0);
    acquiredName = false;
    ASSERT_EQ(accept(1), NSM_SW_SUCCESS);
    drain();
    EXPECT_TRUE(writes.empty());
    EXPECT_EQ(state->submissionFailures, 1u);
}

TEST_F(EventLoggerAsyncTest, LaterEventsReachPdcAfterServiceReturns)
{
    auto* bus = sdbusplus::bus::details::bus_friend::get_busp(*connection);
    ASSERT_GE(sd_bus_release_name(bus, service), 0);
    acquiredName = false;
    ASSERT_EQ(accept(1), NSM_SW_SUCCESS);
    drain();
    ASSERT_TRUE(writes.empty());
    ASSERT_EQ(state->submissionFailures, 1u);

    ASSERT_EQ(sd_bus_request_name(bus, service, 0), 1);
    acquiredName = true;
    ASSERT_EQ(accept(2), NSM_SW_SUCCESS);
    drain();
    ASSERT_EQ(writes.size(), 1u);
    EXPECT_EQ(std::get<uint64_t>(writes[0].at("STEL_SEQUENCE")), 2u);
    EXPECT_EQ(state->submissionFailures, 1u);
}

TEST_F(EventLoggerAsyncTest, LaterAppendsReachPdcBeforeEarlierReplies)
{
    installControlledAppend();
    holdAppendReplies = true;
    constexpr uint16_t count = 60;
    for (uint16_t sequence = 0; sequence < count; ++sequence)
    {
        ASSERT_EQ(accept(sequence), NSM_SW_SUCCESS);
    }
    ASSERT_TRUE(pumpUntil([this] { return heldAppends.size() == count; }));
    EXPECT_EQ(state.use_count(), count + 2);
    EXPECT_EQ(state->submissionFailures, 0u);
    finishHeldAppends();
    drain();
    EXPECT_EQ(state->submissionFailures, 0u);
}

TEST_F(EventLoggerAsyncTest, AppendErrorDoesNotRetryAndLaterRecordIsAttempted)
{
    rejectAppend = true;
    ASSERT_EQ(accept(1), NSM_SW_SUCCESS);
    drain();
    ASSERT_EQ(accept(2), NSM_SW_SUCCESS);
    drain();
    ASSERT_EQ(writes.size(), 2u);
    EXPECT_EQ(std::get<uint64_t>(writes[0].at("STEL_SEQUENCE")), 1u);
    EXPECT_EQ(std::get<uint64_t>(writes[1].at("STEL_SEQUENCE")), 2u);
    EXPECT_EQ(
        std::get<uint64_t>(writes[1].at("HMC_SUBMISSION_UNCONFIRMED_TOTAL")),
        1u);
    EXPECT_EQ(state->submissionFailures, 2u);
}

TEST_F(EventLoggerAsyncTest, BurstSubmitsEveryRecordWithoutLocalQueueDrops)
{
    constexpr uint16_t count = 100;
    const Bytes native(247, 0xa5);
    for (uint16_t sequence = 0; sequence < count; ++sequence)
    {
        ASSERT_EQ(accept(record(sequence, native, 0)), NSM_SW_SUCCESS);
    }
    // All calls start before any bus reply is dispatched; no submission waits
    // for a previous record's result.
    EXPECT_EQ(state.use_count(), count + 2);
    EXPECT_TRUE(writes.empty());
    drain();
    ASSERT_EQ(writes.size(), count);
    ASSERT_EQ(wireRecords.size(), count);
    for (const auto& wire : wireRecords)
    {
        ASSERT_EQ(wire.size(), 266u);
        EXPECT_EQ(Bytes(wire.begin() + 19, wire.end()), native);
    }
    std::set<uint64_t> sequences;
    for (const auto& data : writes)
    {
        sequences.insert(std::get<uint64_t>(data.at("STEL_SEQUENCE")));
        EXPECT_EQ(std::get<uint64_t>(data.at("NSM_MESSAGE_LENGTH")), 266u);
        EXPECT_EQ(std::get<uint64_t>(data.at("STEL_NATIVE_LENGTH")), 247u);
        EXPECT_FALSE(data.contains("HMC_DROPPED_WAITING_TOTAL"));
    }
    EXPECT_EQ(sequences.size(), count);
    for (uint16_t sequence = 0; sequence < count; ++sequence)
    {
        EXPECT_TRUE(sequences.contains(sequence));
    }
    EXPECT_EQ(state->submissionFailures, 0u);
}

TEST_F(EventLoggerAsyncTest,
       PendingSubmissionsOwnStateAndPayloadAfterReceiverRemoval)
{
    ASSERT_EQ(accept(10), NSM_SW_SUCCESS);
    ASSERT_EQ(accept(11), NSM_SW_SUCCESS);
    std::weak_ptr<NsmDevice> weakDevice = gpu;
    receiver.reset();
    gpu.reset();
    EXPECT_TRUE(weakDevice.expired());
    EXPECT_TRUE(pending());
    drain();
    ASSERT_EQ(writes.size(), 2u);
    ASSERT_EQ(wireRecords.size(), 2u);
    EXPECT_EQ(wireRecords[0], record(10, {0xaa, 0x00, 0xff}, 0));
    EXPECT_EQ(wireRecords[1], record(11, {0xaa, 0x00, 0xff}, 0));
    EXPECT_TRUE(weakDevice.expired());
}

TEST_F(EventLoggerAsyncTest, EventLoopCallbackProgressesDuringRecordSubmission)
{
    size_t callbacks = 0;
    bool progressedDuringSubmission = false;
    using CallbackContext = std::tuple<size_t*, bool*, std::function<bool()>>;
    CallbackContext context{&callbacks, &progressedDuringSubmission,
                            [this] { return pending(); }};
    sd_event_source* source = nullptr;
    const auto result =
        sd_event_add_defer(loop, &source, [](sd_event_source*, void* userdata) {
        auto& [count, running,
               isPending] = *static_cast<CallbackContext*>(userdata);
        ++*count;
        *running = isPending();
        return 0;
    }, &context);
    const std::unique_ptr<sd_event_source, decltype(&sd_event_source_unref)>
        sourceOwner(source, sd_event_source_unref);
    ASSERT_GE(result, 0);
    ASSERT_EQ(accept(1), NSM_SW_SUCCESS);
    ASSERT_EQ(accept(2), NSM_SW_SUCCESS);
    drain();
    EXPECT_EQ(callbacks, 1u);
    EXPECT_TRUE(progressedDuringSubmission);
    EXPECT_EQ(writes.size(), 2u);
}

TEST_F(EventLoggerAsyncTest, PreservesIndependentFullWireAndNativeBytes)
{
    ASSERT_EQ(accept(record()), NSM_SW_SUCCESS);
    const auto data = metadata();
    const Bytes expected{0x10, 0xde, 0xc3, 0x89, 0x04, 0x00, 0x05, 0x00,
                         0x00, 0x00, 0x0b, 0x01, 0x01, 0x00, 0x00, 0x01,
                         0x00, 0x34, 0x12, 0xaa, 0x00, 0xff};
    ASSERT_EQ(wireRecords.size(), 1u);
    EXPECT_EQ(wireRecords[0], expected);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_MESSAGE_LENGTH")), 22u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_NATIVE_OFFSET")), 19u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_NATIVE_LENGTH")), 3u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_METADATA_VERSION")), 1u);
}

TEST_F(EventLoggerAsyncTest, PreservesReservedWireBitsAndReportsOnlyLost)
{
    for (const uint8_t envelopeFlags : {0xfe, 0xff})
    {
        SCOPED_TRACE(envelopeFlags);
        auto expected = record();
        expected[5] = 0xe0;
        expected[12] = envelopeFlags;
        ASSERT_EQ(accept(expected), NSM_SW_SUCCESS);
        const auto data = metadata();
        ASSERT_FALSE(wireRecords.empty());
        EXPECT_EQ(wireRecords.back(), expected);
        const uint64_t lost = envelopeFlags & NSM_EVENT_LOGGER_FLAG_LOST;
        EXPECT_EQ(std::get<uint64_t>(data.at("STEL_FLAGS")), lost);
        EXPECT_EQ(std::get<uint64_t>(data.at("STEL_FIRMWARE_LOST")), lost);
    }
    EXPECT_EQ(wireRecords.size(), 2u);
}

TEST_F(EventLoggerAsyncTest, OwnsBytesAfterReceiveBufferIsReused)
{
    auto wire = record();
    const auto expected = wire;
    ASSERT_EQ(accept(wire), NSM_SW_SUCCESS);
    std::fill(wire.begin(), wire.end(), 0);
    drain();
    ASSERT_EQ(wireRecords.size(), 1u);
    EXPECT_EQ(wireRecords[0], expected);
}

TEST_F(EventLoggerAsyncTest, EmptyNativePayloadRetainsEnvelope)
{
    const auto expected = record(7, {}, 0);
    ASSERT_EQ(accept(expected), NSM_SW_SUCCESS);
    const auto data = metadata();
    ASSERT_EQ(wireRecords.size(), 1u);
    EXPECT_EQ(wireRecords[0], expected);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_MESSAGE_LENGTH")), 19u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_NATIVE_LENGTH")), 0u);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_EVENT_DATA_LENGTH")), 8u);
}

TEST_F(EventLoggerAsyncTest, MaximumPayloadIsNotTruncated)
{
    Bytes native(247, 0xfe);
    native.front() = 0;
    native.back() = 0xff;
    const auto expected = record(0xffff, native, 0);
    ASSERT_EQ(accept(expected), NSM_SW_SUCCESS);
    const auto data = metadata();
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_MESSAGE_LENGTH")), 266u);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_EVENT_DATA_LENGTH")), 255u);
    ASSERT_EQ(wireRecords.size(), 1u);
    ASSERT_EQ(wireRecords[0], expected);
    EXPECT_EQ(Bytes(wireRecords[0].begin() + 19, wireRecords[0].end()), native);
}

TEST_F(EventLoggerAsyncTest, PreservesSequenceAndFirmwareLostWithoutInference)
{
    ASSERT_EQ(accept(record(0xffff)), NSM_SW_SUCCESS);
    auto data = metadata();
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_SEQUENCE")), 65535u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_FIRMWARE_LOST")), 1u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_FLAGS")), 1u);
    EXPECT_FALSE(data.contains("STEL_LOST_COUNT"));
    ASSERT_EQ(accept(record(0, {1}, 0)), NSM_SW_SUCCESS);
    data = metadata();
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_SEQUENCE")), 0u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_FIRMWARE_LOST")), 0u);
}

TEST_F(EventLoggerAsyncTest, PreservesExplicitInlineWireContract)
{
    ASSERT_EQ(accept(record()), NSM_SW_SUCCESS);
    const auto data = metadata();
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_MESSAGE_TYPE")), 4u);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_EVENT_ID")), 5u);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_EVENT_VERSION")), 0u);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_EVENT_CLASS")), 0u);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_EVENT_ACKR")), 0u);
    EXPECT_EQ(std::get<uint64_t>(data.at("NSM_EVENT_STATE")), 0u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_RECORD_VERSION")), 1u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_LOG_TYPE")), 0u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_RECORD_COUNT")), 1u);
}

TEST_F(EventLoggerAsyncTest, SendsEachBatchAsOneUnchangedAppend)
{
    for (const uint8_t count : {2, 5})
    {
        auto wire = record(0x42,
                           Bytes(NSM_EVENT_LOGGER_SOURCE_DATA_MAX_LEN, 0xa5));
        const size_t countOffset = sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
                                   offsetof(nsm_event_logger_envelope,
                                            record_count);
        wire[countOffset] = count;
        ASSERT_EQ(accept(wire), NSM_SW_SUCCESS);
        const auto data = metadata();
        EXPECT_EQ(std::get<uint64_t>(data.at("STEL_RECORD_COUNT")), count);
        EXPECT_EQ(std::get<uint64_t>(data.at("STEL_NATIVE_LENGTH")),
                  NSM_EVENT_LOGGER_SOURCE_DATA_MAX_LEN);
        ASSERT_FALSE(wireRecords.empty());
        EXPECT_EQ(wireRecords.back(), wire);
    }
    EXPECT_EQ(writes.size(), 2u);
    EXPECT_EQ(state->submissionFailures, 0u);
}

TEST_F(EventLoggerAsyncTest, SeparatesHardwareTopologyAndConfigurationIdentity)
{
    ASSERT_EQ(accept(record()), NSM_SW_SUCCESS);
    const auto data = metadata();
    EXPECT_EQ(std::get<std::string>(data.at("GPU_DEVICE_UUID")), deviceGuid);
    EXPECT_EQ(std::get<std::string>(data.at("MCTP_ENDPOINT_UUID")),
              endpointUuid);
    EXPECT_EQ(std::get<std::string>(data.at("NSM_CONFIGURATION_DEVICE_KEY")),
              staticKey);
    EXPECT_FALSE(data.contains("GPU_INVENTORY_PATH"));
    ASSERT_EQ(sources.size(), 1u);
    EXPECT_EQ(sources[0], inventoryPath);
    EXPECT_EQ(std::get<uint64_t>(data.at("MCTP_EID")), 12u);
}

TEST_F(EventLoggerAsyncTest, DoesNotInventMissingHardwareOrEndpointUuid)
{
    gpu->deviceUuid.clear();
    gpu->uuid.clear();
    ASSERT_EQ(accept(record()), NSM_SW_SUCCESS);
    const auto data = metadata();
    EXPECT_FALSE(data.contains("GPU_DEVICE_UUID"));
    EXPECT_FALSE(data.contains("MCTP_ENDPOINT_UUID"));
    EXPECT_EQ(std::get<std::string>(data.at("NSM_CONFIGURATION_DEVICE_KEY")),
              staticKey);
}

TEST_F(EventLoggerAsyncTest, IdentityIsSnapshottedAtReceipt)
{
    ASSERT_EQ(accept(record()), NSM_SW_SUCCESS);
    gpu->deviceUuid = "changed";
    gpu->uuid = "changed";
    const auto data = metadata();
    EXPECT_EQ(std::get<std::string>(data.at("GPU_DEVICE_UUID")), deviceGuid);
    EXPECT_EQ(std::get<std::string>(data.at("MCTP_ENDPOINT_UUID")),
              endpointUuid);
}

TEST_F(EventLoggerAsyncTest, ReceiptClocksAreNotFirmwareTimestamps)
{
    const auto beforeRealtime = utils::getReadingTimestamp();
    const auto beforeMonotonic = utils::getCurrentSteadyClockTimestampUs();
    ASSERT_EQ(accept(record()), NSM_SW_SUCCESS);
    const auto afterRealtime = utils::getReadingTimestamp();
    const auto afterMonotonic = utils::getCurrentSteadyClockTimestampUs();
    const auto data = metadata();
    const auto realtime =
        std::get<uint64_t>(data.at("HMC_RECEIPT_REALTIME_MS"));
    const auto monotonic =
        std::get<uint64_t>(data.at("HMC_RECEIPT_MONOTONIC_US"));
    EXPECT_GE(realtime, beforeRealtime);
    EXPECT_LE(realtime, afterRealtime);
    EXPECT_GE(monotonic, beforeMonotonic);
    EXPECT_LE(monotonic, afterMonotonic);
    EXPECT_EQ(std::get<uint64_t>(data.at("HMC_RECEIVER_START_MONOTONIC_US")),
              state->receiverStartMonotonicUs);
    EXPECT_FALSE(data.contains("FIRMWARE_TIMESTAMP"));
}

TEST_F(EventLoggerAsyncTest, UnconfirmedSubmissionDoesNotChangeFirmwareLost)
{
    receiver->state->submissionFailures = 5;
    ASSERT_EQ(accept(record(1, {0}, 0)), NSM_SW_SUCCESS);
    const auto data = metadata();
    EXPECT_FALSE(data.contains("HMC_DROPPED_WAITING_TOTAL"));
    EXPECT_EQ(std::get<uint64_t>(data.at("HMC_SUBMISSION_UNCONFIRMED_TOTAL")),
              5u);
    EXPECT_EQ(std::get<uint64_t>(data.at("STEL_FIRMWARE_LOST")), 0u);
    EXPECT_FALSE(data.contains("namespace"));
}

TEST_F(EventLoggerAsyncTest, RejectsMalformedAndTruncatedWireWithoutSubmitting)
{
    ASSERT_EQ(accept(record(1)), NSM_SW_SUCCESS);
    ASSERT_EQ(accept(record(2)), NSM_SW_SUCCESS);
    auto wire = record(3);
    wire[11] = 2;
    EXPECT_NE(accept(wire), NSM_SW_SUCCESS);
    wire = record(3);
    wire.pop_back();
    EXPECT_NE(accept(wire), NSM_SW_SUCCESS);
    wire = record(3);
    wire[15] = 0;
    EXPECT_EQ(accept(wire), NSM_SW_ERROR_DATA);
    drain();
    ASSERT_EQ(writes.size(), 2u);
    EXPECT_EQ(state->submissionFailures, 0u);
}

TEST_F(EventLoggerAsyncTest, ConcurrentAppendFailuresAreCountedWithoutRetry)
{
    rejectAppend = true;
    for (uint16_t sequence = 0; sequence < 60; ++sequence)
    {
        ASSERT_EQ(accept(sequence), NSM_SW_SUCCESS);
    }
    drain();
    EXPECT_EQ(writes.size(), 60u);
    EXPECT_EQ(state->submissionFailures, 60u);
}

TEST_F(EventLoggerAsyncTest, SubmissionFailureCounterSaturates)
{
    state->submissionFailures = std::numeric_limits<uint64_t>::max() - 1;
    rejectAppend = true;
    ASSERT_EQ(accept(1), NSM_SW_SUCCESS);
    ASSERT_EQ(accept(2), NSM_SW_SUCCESS);
    drain();
    EXPECT_EQ(writes.size(), 2u);
    EXPECT_EQ(state->submissionFailures, std::numeric_limits<uint64_t>::max());
}
} // namespace
