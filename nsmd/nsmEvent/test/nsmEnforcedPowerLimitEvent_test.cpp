// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

/**
 * The enforced GPU base power limit, pushed by the GPU: the Enforced Power
 * Limit Changed event (Type 3, event ID 0x03) puts the GPU Base Power record
 * on the base power limit control object as a poll response would, and the
 * batch is handed over at once. With NST built, the PowerCap record carries
 * gpu::base_power_limit_enforced and the device position. Other tags, V = 0 and
 * a malformed event leave the object alone.
 */

#include "config.h"

// First: commonMock.hpp opens the private members of the nsmd classes to
// the test (private/protected defined as public before it includes
// nsmDevice.hpp), so no header before it may include nsmDevice.hpp. The
// cached record batch of SharedMemoryManager is inspected the same way.
#include "test/commonMock.hpp"
using namespace nsm;

#include "platform-environmental.h"

#include "nsmEnforcedPowerLimitEvent.hpp"
#include "nsmPowerLimit.hpp"
#ifdef NVIDIA_SHMEM
#include "sharedMemCommon.hpp"
#endif

#ifdef ENABLE_NST
#include <nst/definitions.hpp>
#endif
#include <sdbusplus/bus.hpp>
#include <sdbusplus/test/sdbus_mock.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace
{

constexpr eid_t gpuEid = 30;
const std::string objPath =
    "/xyz/openbmc_project/control/GPU_0/Processor_Base_Power_Limit";

std::vector<uint8_t>
    eventMsg(const std::vector<nsm_enforced_power_limit_record>& records)
{
    std::vector<uint8_t> msg(
        sizeof(nsm_msg_hdr) + NSM_EVENT_MIN_LEN +
        NSM_ENFORCED_POWER_LIMIT_CHANGED_DATA_LEN(records.size()));
    EXPECT_EQ(NSM_SW_SUCCESS, encode_nsm_enforced_power_limit_changed_event(
                                  0, false, records.data(),
                                  static_cast<uint16_t>(records.size()),
                                  reinterpret_cast<nsm_msg*>(msg.data())));
    return msg;
}

size_t pending()
{
#ifdef NVIDIA_SHMEM
    return nsm_shmem_utils::SharedMemoryManager::pendingTelemetryCount();
#else
    return 0;
#endif
}

/** GPU_0 with its base power limit control object, as createGPUPowerLimit
 *  builds it: discovered (UUID set), so its records carry the identity.
 *  The control object's interfaces sit on a mocked bus: no bus daemon. */
class NsmEnforcedPowerLimitEventTest : public testing::Test
{
  protected:
    NsmEnforcedPowerLimitEventTest() :
        bus(sdbusplus::get_mocked_new(&sdbusMock)),
        device(std::make_shared<MockNsmDevice>(
            0, 0, "MCTP_UUID", "11111111-1111-1111-1111-111111111111", 0)),
        cap(std::make_shared<PowerLimitsIntf>(bus, objPath.c_str())),
        persistency(
            std::make_shared<PowerPersistencyIntf>(bus, objPath.c_str())),
        sensor(std::make_shared<NsmPersistentPowerLimit>(
            "GPU_0_Base_Power_Limit", "NSM_GPU_BASE_POWER_LIMIT", cap, nullptr,
            nullptr, device, GPU_BASE, persistency, objPath)),
        handler("GPU_0_EnforcedPowerLimitChanged", sensor)
    {
        cap->powerCap(1800);
        persistency->persistency(false);
        persistency->persistentPowerLimit(std::nan(""));
        clearBatch();
    }

    ~NsmEnforcedPowerLimitEventTest() override
    {
        // Sensors a test put on the device hold the device: release them
        device->deviceSensors.clear();
        clearBatch();
    }

    static void clearBatch()
    {
#ifdef NVIDIA_SHMEM
        nsm_shmem_utils::SharedMemoryManager::telemetryData.clear();
#endif
    }

    /** One unrelated record waiting in the batch: gone after a flush. */
    static void seedBatch()
    {
#ifdef NVIDIA_SHMEM
        std::vector<uint8_t> raw;
        nsm_shmem_utils::SharedMemoryManager::cacheTALData(
            "/seed", "Seed", "Value", raw,
            nv::sensor_aggregation::DbusVariantType{uint32_t{1}});
#endif
    }

    int send(const std::vector<nsm_enforced_power_limit_record>& records)
    {
        auto msg = eventMsg(records);
        return handler.handle(gpuEid, NSM_TYPE_PLATFORM_ENVIRONMENTAL,
                              NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT,
                              reinterpret_cast<const nsm_msg*>(msg.data()),
                              msg.size());
    }

    testing::NiceMock<sdbusplus::SdBusMock> sdbusMock;
    sdbusplus::bus_t bus;
    std::shared_ptr<MockNsmDevice> device;
    std::shared_ptr<PowerLimitsIntf> cap;
    std::shared_ptr<PowerPersistencyIntf> persistency;
    std::shared_ptr<NsmPersistentPowerLimit> sensor;
    NsmEnforcedPowerLimitEvent handler;
};

} // namespace

TEST_F(NsmEnforcedPowerLimitEventTest, EventLandsOnPowerCapInWattsLikeThePoll)
{
    sensor->onEnforcedLimitEvent(1750000);
    EXPECT_EQ(cap->powerCap(), 1750u);
    // milliwatts are truncated to watts, as the poll does
    sensor->onEnforcedLimitEvent(1750999);
    EXPECT_EQ(cap->powerCap(), 1750u);
    // no valid limit reads 0, as the poll reports it
    sensor->onEnforcedLimitEvent(INVALID_POWER_LIMIT);
    EXPECT_EQ(cap->powerCap(), 0u);
}

TEST_F(NsmEnforcedPowerLimitEventTest,
       PersistencyFollowsThePendingLimitOfTheLastPoll)
{
    persistency->persistentPowerLimit(1750.0);
    sensor->onEnforcedLimitEvent(1750000);
    EXPECT_TRUE(persistency->persistency());
    sensor->onEnforcedLimitEvent(1700000);
    EXPECT_FALSE(persistency->persistency());

    // nothing pending (NaN): the flag stays as the poll left it
    persistency->persistentPowerLimit(std::nan(""));
    persistency->persistency(false);
    sensor->onEnforcedLimitEvent(1750000);
    EXPECT_FALSE(persistency->persistency());
}

#if defined(ENABLE_NST) && defined(NVIDIA_SHMEM)
TEST_F(NsmEnforcedPowerLimitEventTest,
       RecordIsTheEnforcedRowOfTheDevicePosition)
{
    sensor->onEnforcedLimitEvent(1700000);
    const auto& batch = nsm_shmem_utils::SharedMemoryManager::telemetryData;
    ASSERT_EQ(batch.size(), 1u);
    EXPECT_EQ(batch[0].devicePath, objPath);
    EXPECT_EQ(batch[0].interface, std::string(cap->interface));
    EXPECT_EQ(batch[0].propName, "PowerCap");
    EXPECT_EQ(std::get<uint32_t>(batch[0].value), 1700u);
    EXPECT_EQ(batch[0].definition, &tal::nst::gpu::base_power_limit_enforced);
    EXPECT_EQ(batch[0].identity, "GPU_0");
}
#endif

TEST_F(NsmEnforcedPowerLimitEventTest,
       BasePowerRecordIsAppliedAndHandedOverAtOnce)
{
    seedBatch();
    EXPECT_EQ(
        send({{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1650000}}),
        NSM_SW_SUCCESS);
    EXPECT_EQ(cap->powerCap(), 1650u);
    // flushed: the seeded record and the PowerCap record are gone
    EXPECT_EQ(pending(), 0u);
}

TEST_F(NsmEnforcedPowerLimitEventTest,
       OtherTagsAndInvalidRecordsLeaveTheObjectAlone)
{
    seedBatch();
    const size_t before = pending();
    EXPECT_EQ(
        send({{NSM_ENFORCED_POWER_LIMIT_TAG_TOTAL_GPU_POWER, true, 2100000},
              {NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, false, 0},
              {0x09, true, 5}}),
        NSM_SW_SUCCESS);
    EXPECT_EQ(cap->powerCap(), 1800u);
    // nothing applied, nothing flushed
    EXPECT_EQ(pending(), before);
}

TEST_F(NsmEnforcedPowerLimitEventTest, LatestBasePowerRecordWins)
{
    EXPECT_EQ(
        send({{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1700000},
              {NSM_ENFORCED_POWER_LIMIT_TAG_TOTAL_GPU_POWER, true, 2100000},
              {NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1720000}}),
        NSM_SW_SUCCESS);
    EXPECT_EQ(cap->powerCap(), 1720u);
}

TEST_F(NsmEnforcedPowerLimitEventTest, MalformedEventIsRefused)
{
    auto msg = eventMsg(
        {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1650000}});
    // Data Size says 8, one byte is missing
    EXPECT_EQ(handler.handle(gpuEid, NSM_TYPE_PLATFORM_ENVIRONMENTAL,
                             NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT,
                             reinterpret_cast<const nsm_msg*>(msg.data()),
                             msg.size() - 1),
              NSM_SW_ERROR_LENGTH);
    EXPECT_EQ(cap->powerCap(), 1800u);
}

TEST_F(NsmEnforcedPowerLimitEventTest, EventAfterTheObjectIsGoneIsDropped)
{
    NsmEnforcedPowerLimitEvent orphan("orphan",
                                      std::weak_ptr<NsmPersistentPowerLimit>{});
    auto msg = eventMsg(
        {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1650000}});
    EXPECT_EQ(orphan.handle(gpuEid, NSM_TYPE_PLATFORM_ENVIRONMENTAL,
                            NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT,
                            reinterpret_cast<const nsm_msg*>(msg.data()),
                            msg.size()),
              NSM_SW_SUCCESS);
    EXPECT_EQ(cap->powerCap(), 1800u);
}

// The device dispatches Type 3 / event 0x03 to the handler registered for
// it, as createNsmEnforcedPowerLimitEvent registers it
TEST_F(NsmEnforcedPowerLimitEventTest, DeviceDispatchesTheEventToItsHandler)
{
    device->addDeviceEvent(
        std::make_shared<NsmEnforcedPowerLimitEvent>("dispatch", sensor),
        NSM_TYPE_PLATFORM_ENVIRONMENTAL,
        NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT);
    auto msg = eventMsg(
        {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1690000}});
    EXPECT_EQ(device->eventDispatcher.handle(
                  gpuEid, NSM_TYPE_PLATFORM_ENVIRONMENTAL,
                  NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT,
                  reinterpret_cast<const nsm_msg*>(msg.data()), msg.size()),
              NSM_SW_SUCCESS);
    EXPECT_EQ(cap->powerCap(), 1690u);
}

// EnforcedPowerLimitEventSupported: the handler goes on the GPU's base power
// limit control object, not on a copy limit of the same GPU
TEST_F(NsmEnforcedPowerLimitEventTest, CreateRegistersTheHandlerOnTheBaseLimit)
{
    const std::string copyPath =
        "/xyz/openbmc_project/control/GPU_0/CPU_Power_Limit_Copy";
    auto copyCap = std::make_shared<PowerLimitsIntf>(bus, copyPath.c_str());
    auto copyPersistency =
        std::make_shared<PowerPersistencyIntf>(bus, copyPath.c_str());
    copyCap->powerCap(900);
    device->deviceSensors.push_back(std::make_shared<NsmPersistentPowerLimit>(
        "GPU_0_Copy_Power_Limit", "NSM_GPU_COPY_CPU_POWER_LIMIT", copyCap,
        nullptr, nullptr, device, CPU_LIMIT_GPU_COPY, copyPersistency));
    device->deviceSensors.push_back(sensor);

    ASSERT_TRUE(createNsmEnforcedPowerLimitEvent(device, "GPU_0"));
    auto msg = eventMsg(
        {{NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER, true, 1690000}});
    EXPECT_EQ(device->eventDispatcher.handle(
                  gpuEid, NSM_TYPE_PLATFORM_ENVIRONMENTAL,
                  NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT,
                  reinterpret_cast<const nsm_msg*>(msg.data()), msg.size()),
              NSM_SW_SUCCESS);
    EXPECT_EQ(cap->powerCap(), 1690u);
    EXPECT_EQ(copyCap->powerCap(), 900u);
}

// A GPU without a base power limit control object (GPUBasePowerLimitSupported
// off) gets no handler
TEST_F(NsmEnforcedPowerLimitEventTest, CreateWithoutBaseLimitRegistersNothing)
{
    const auto events = device->deviceEvents.size();
    EXPECT_FALSE(createNsmEnforcedPowerLimitEvent(device, "GPU_0"));
    EXPECT_EQ(device->deviceEvents.size(), events);
}
