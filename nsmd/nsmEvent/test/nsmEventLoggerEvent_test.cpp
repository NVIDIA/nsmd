// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"
#undef protected
#undef private

#define private public
#define protected public
#include "diagnostics.h"

#include "nsmEventLoggerEvent.hpp"
#undef protected
#undef private

namespace nsm
{
requester::Coroutine createNsmEventLoggerEvent(SensorManager& manager,
                                               const std::string& interface,
                                               const std::string& objPath);
}

namespace
{
using namespace nsm;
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

struct EventLoggerTest : testing::Test, utils::DBusTest, SensorManagerTest
{
    static constexpr auto configInterface =
        "xyz.openbmc_project.Configuration.NSM_Event_Logger";
    static constexpr auto configPath = "/xyz/openbmc_project/inventory/test";
    static constexpr auto staticKey = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:1";
    static constexpr auto inventoryPath =
        "/xyz/openbmc_project/inventory/system/chassis/GPU_1";
    static constexpr auto deviceGuid = "6463b098-ca8d-55c1-a65a-4d03c14fb86d";
    static constexpr auto endpointUuid = "8463b098-ca8d-55c1-a65a-4d03c14fb86d";
    static constexpr eid_t eid = 12;

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> gpu;
    std::unique_ptr<NsmEventLoggerEvent> receiver;

    EventLoggerTest() : SensorManagerTest(devices)
    {
        gpu = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(staticKey));
        gpu->eid = eid;
        gpu->deviceUuid = deviceGuid;
        gpu->uuid = endpointUuid;
        receiver = std::make_unique<NsmEventLoggerEvent>(
            "Logger", "NSM_Event_Logger", staticKey, inventoryPath, gpu);
    }

    ~EventLoggerTest() override
    {
        receiver.reset();
        cleanupDeviceSensors(devices);
    }

    int accept(const Bytes& wire)
    {
        return receiver->handle(
            eid, NSM_TYPE_DIAGNOSTIC, NSM_EVENT_LOGGER_EVENT,
            reinterpret_cast<const nsm_msg*>(wire.data()), wire.size());
    }

    dbus::PropertyMap config = {
        {"Name", std::string("Logger")},
        {"UUID", std::string(staticKey)},
        {"OriginOfCondition", std::string(inventoryPath)},
    };

    uint8_t create(const char* path = configPath)
    {
        utils::MockDbusAsync::propertyMap(path, configInterface) = config;
        auto task = createNsmEventLoggerEvent(mockManager, configInterface, path);
        EXPECT_TRUE(task.done());
        EXPECT_EQ(task.exception(), nullptr);
        return task.data();
    }
};

TEST_F(EventLoggerTest, RejectsWrongDispatchTypeAndEvent)
{
    const auto wire = record();
    const auto* msg = reinterpret_cast<const nsm_msg*>(wire.data());
    EXPECT_EQ(receiver->handle(eid, NSM_TYPE_DEVICE_CONFIGURATION,
                               NSM_EVENT_LOGGER_EVENT, msg, wire.size()),
              NSM_SW_ERROR_DATA);
    EXPECT_EQ(receiver->handle(eid, NSM_TYPE_DIAGNOSTIC, 0, msg, wire.size()),
              NSM_SW_ERROR_DATA);
    EXPECT_EQ(receiver->state.use_count(), 1);
    EXPECT_EQ(receiver->state->submissionFailures, 0u);
}

TEST_F(EventLoggerTest, RejectsNullWire)
{
    EXPECT_EQ(receiver->handle(eid, NSM_TYPE_DIAGNOSTIC, NSM_EVENT_LOGGER_EVENT,
                               nullptr, 22),
              NSM_SW_ERROR_NULL);
    EXPECT_EQ(receiver->state.use_count(), 1);
    EXPECT_EQ(receiver->state->submissionFailures, 0u);
}

TEST_F(EventLoggerTest, RejectsWrongEid)
{
    const auto wire = record();
    EXPECT_EQ(receiver->handle(
                  eid + 1, NSM_TYPE_DIAGNOSTIC, NSM_EVENT_LOGGER_EVENT,
                  reinterpret_cast<const nsm_msg*>(wire.data()), wire.size()),
              NSM_SW_ERROR_DATA);
    EXPECT_EQ(receiver->state.use_count(), 1);
    EXPECT_EQ(receiver->state->submissionFailures, 0u);
}

TEST_F(EventLoggerTest, RejectsExpiredDevice)
{
    receiver->device.reset();
    EXPECT_EQ(accept(record()), NSM_SW_ERROR_DATA);
    EXPECT_EQ(receiver->state.use_count(), 1);
    EXPECT_EQ(receiver->state->submissionFailures, 0u);
}

TEST_F(EventLoggerTest,
       FactoryRegistersDedicatedTypeFourEventWithoutQueueConfiguration)
{
    ASSERT_EQ(create(), NSM_SW_SUCCESS);
    ASSERT_FALSE(gpu->deviceEvents.empty());
    const auto& events = gpu->eventDispatcher.eventsMap;
    ASSERT_TRUE(events.contains(NSM_TYPE_DIAGNOSTIC));
    ASSERT_TRUE(
        events.at(NSM_TYPE_DIAGNOSTIC).contains(NSM_EVENT_LOGGER_EVENT));
    auto created = std::dynamic_pointer_cast<NsmEventLoggerEvent>(
        events.at(NSM_TYPE_DIAGNOSTIC).at(NSM_EVENT_LOGGER_EVENT));
    ASSERT_NE(created, nullptr);
    EXPECT_EQ(created->state->staticDeviceKey, staticKey);
    EXPECT_EQ(created->state->originOfCondition, inventoryPath);
}

TEST_F(EventLoggerTest, DuplicateConfigKeepsFirstReceiver)
{
    const auto initialCount = gpu->deviceEvents.size();
    ASSERT_EQ(create(), NSM_SW_SUCCESS);
    ASSERT_EQ(gpu->deviceEvents.size(), initialCount + 1);
    const auto& events = gpu->eventDispatcher.eventsMap.at(NSM_TYPE_DIAGNOSTIC);
    const auto first = events.at(NSM_EVENT_LOGGER_EVENT);
    ASSERT_NE(first, nullptr);
    config["Name"] = std::string("DuplicateLogger");
    EXPECT_EQ(create("/xyz/openbmc_project/inventory/duplicate"),
              NSM_SW_ERROR_DATA);
    EXPECT_EQ(gpu->deviceEvents.size(), initialCount + 1);
    EXPECT_EQ(events.at(NSM_EVENT_LOGGER_EVENT), first);
}

TEST_F(EventLoggerTest, FactoryRejectsEveryMissingRequiredString)
{
    for (const auto* field : {"Name", "UUID", "OriginOfCondition"})
    {
        SCOPED_TRACE(field);
        const auto value = config.at(field);
        config.erase(field);
        EXPECT_EQ(create(), NSM_SW_ERROR_DATA);
        config.emplace(field, value);
    }
    EXPECT_FALSE(gpu->eventDispatcher.eventsMap.contains(NSM_TYPE_DIAGNOSTIC));
}

TEST_F(EventLoggerTest, FactoryRejectsEmptyAndWronglyTypedRequiredStrings)
{
    for (const auto* field : {"Name", "UUID", "OriginOfCondition"})
    {
        SCOPED_TRACE(field);
        const auto value = config.at(field);
        config[field] = std::string{};
        EXPECT_EQ(create(), NSM_SW_ERROR_DATA);
        config[field] = uint64_t{1};
        EXPECT_EQ(create(), NSM_SW_ERROR_DATA);
        config[field] = value;
    }
}

TEST_F(EventLoggerTest, FactoryRejectsNonGpuDevice)
{
    config["UUID"] = std::string("STATIC:1:0:NSM_DEVICE_INSTANCE_NUMBER:1");
    EXPECT_EQ(create(), NSM_SW_ERROR_DATA);
}
TEST_F(EventLoggerTest, FactoryRejectsUnresolvedGpu)
{
    NullReturnMockSensorManager manager(devices);
    utils::MockDbusAsync::propertyMap(configPath, configInterface) = config;
    auto task = createNsmEventLoggerEvent(manager, configInterface, configPath);
    ASSERT_TRUE(task.done());
    ASSERT_EQ(task.exception(), nullptr);
    EXPECT_EQ(task.data(), NSM_SW_ERROR);
    EXPECT_FALSE(gpu->eventDispatcher.eventsMap.contains(NSM_TYPE_DIAGNOSTIC));
}

struct DispatchProbe : NsmEvent
{
    DispatchProbe() : NsmEvent("probe", "probe") {}
    size_t calls = 0;
    int handle(eid_t, NsmType, NsmEventId, const nsm_msg*, size_t) override
    {
        ++calls;
        return NSM_SW_ERROR_LENGTH;
    }
};

TEST_F(EventLoggerTest, UsesStandardDispatcherBeforeAndAfterRegistration)
{
    const auto wire = record();
    const auto* msg = reinterpret_cast<const nsm_msg*>(wire.data());
    auto& dispatcher = gpu->eventDispatcher;
    EXPECT_EQ(dispatcher.handle(eid, NSM_TYPE_DIAGNOSTIC,
                                NSM_EVENT_LOGGER_EVENT, msg, wire.size()),
              NSM_SW_ERROR_DATA);

    auto probe = std::make_shared<DispatchProbe>();
    ASSERT_EQ(
        dispatcher.addEvent(NSM_TYPE_DIAGNOSTIC, NSM_EVENT_LOGGER_EVENT, probe),
        NSM_SW_SUCCESS);
    EXPECT_EQ(dispatcher.handle(eid, NSM_TYPE_DIAGNOSTIC,
                                NSM_EVENT_LOGGER_EVENT, msg, wire.size()),
              NSM_SW_ERROR_LENGTH);
    EXPECT_EQ(probe->calls, 1);
}

} // namespace
