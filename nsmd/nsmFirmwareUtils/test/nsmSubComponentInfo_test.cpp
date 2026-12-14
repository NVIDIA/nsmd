// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

// Tests for the paginated Query ISSU Subcomponent Information (NSM Type 6
// command 0xA) lifecycle of NsmSubComponentInfo against a mocked device and
// for the creation from a RoT chassis entry

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

using namespace ::testing;

#define private public
#define protected public

#include "firmware-utils.h"

#include "nsmSubComponentInfo.hpp"

#include <sdbusplus/bus/match.hpp>
#include <sdbusplus/server/manager.hpp>
#include <xyz/openbmc_project/Association/Definitions/server.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <format>
#include <map>
#include <variant>

using namespace nsm;
using namespace std::chrono_literals;

namespace
{

// File-local copy of SensorManagerTest::allocMessage, which is private to
// that fixture and so not reachable from a derived fixture's lambda.
void allocResponse(const std::vector<uint8_t>& response,
                   std::shared_ptr<const nsm_msg>& responseMsg,
                   size_t& responseLen)
{
    responseLen = response.size();
    if (responseLen > 0)
    {
        responseMsg = std::shared_ptr<const nsm_msg>(
            reinterpret_cast<const nsm_msg*>(malloc(responseLen)),
            [](const nsm_msg* ptr) { free((void*)ptr); });
        memcpy((uint8_t*)responseMsg.get(), response.data(), responseLen);
    }
}

} // namespace

namespace
{

struct GroupSpec
{
    uint16_t identifier;
    uint8_t index;
    uint8_t capability;
    uint8_t version;
    uint16_t digestSize;
    bool exactLength;
    uint8_t seed;
};

static void fillGroup(nsm_issu_subcomponent_group& group, const GroupSpec& spec)
{
    group = {};
    group.identifier = spec.identifier;
    group.identifier_index = spec.index;
    group.issu_capability = spec.capability;
    group.issu_compatibility_version = spec.version;
    group.digest_size = spec.digestSize;
    group.digest_exact_length = spec.exactLength;
    for (uint16_t i = 0; i < spec.digestSize; ++i)
    {
        group.digest[i] = static_cast<uint8_t>(spec.seed + i);
    }
}

// Encodes one page: the count record when count has a value, the groups
// and the sequence token
static Response makePage(std::optional<uint8_t> count,
                         const std::vector<GroupSpec>& groups,
                         uint32_t sequenceToken, uint8_t cc = NSM_SUCCESS)
{
    nsm_issu_subcomponent_info_page page = {};
    page.has_count = count.has_value();
    page.subcomponent_count = count.value_or(0);
    page.group_count = static_cast<uint8_t>(groups.size());
    for (size_t i = 0; i < groups.size(); ++i)
    {
        fillGroup(page.groups[i], groups[i]);
    }
    page.sequence_token = sequenceToken;

    Response buffer(NSM_PAGINATED_AGGREGATE_MAX_PAGE_SIZE, 0);
    size_t length = buffer.size();
    auto* msg = reinterpret_cast<nsm_msg*>(buffer.data());
    EXPECT_EQ(encode_nsm_query_issu_subcomponent_info_resp(
                  0, cc, cc == NSM_SUCCESS ? ERR_NULL : ERR_NOT_SUPPORTED,
                  &page, msg, &length),
              NSM_SW_SUCCESS);
    buffer.resize(length);
    return buffer;
}

static std::string digestHex(uint8_t seed, uint16_t size)
{
    std::string hex;
    for (uint16_t i = 0; i < size; ++i)
    {
        hex += std::format("{:02x}", static_cast<uint8_t>(seed + i));
    }
    return hex;
}

// The two-page inventory of three subcomponents (one padded B = 0 digest,
// two exact B = 1 digests) used by most tests
static std::vector<Response> validInventory()
{
    return {makePage(3,
                     {{0xC001, 0, NSM_ISSU_CAPABLE, 1, 48, false, 0x10},
                      {0xC002, 0, NSM_ISSU_NOT_CAPABLE, 1, 48, true, 0x40}},
                     1),
            makePage(std::nullopt,
                     {{0xC001, 1, NSM_ISSU_CAPABLE, 2, 32, true, 0x80}}, 0)};
}

} // namespace

struct NsmSubComponentInfoTest :
    public Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    const uuid_t gpuUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:1";
    const NsmSubComponentInfo::ParentComponent parent{10, 0x0010, 0};

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> gpu;

    // Responder state: tokens seen in the requests and the number of queries
    std::vector<uint32_t> tokens;
    size_t queries = 0;

    NsmSubComponentInfoTest() : SensorManagerTest(devices)
    {
        gpu = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(gpuUuid));
        EXPECT_NE(gpu, nullptr);
        advertiseCommand(true);
        commandListRetrieved(true);
    }

    ~NsmSubComponentInfoTest() override
    {
        cleanupDeviceSensors(devices);
    }

    void advertiseCommand(bool advertised)
    {
        gpu->messageTypesToCommandCodeMatrix
            [NSM_TYPE_FIRMWARE][NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION] =
            advertised;
    }

    // Whether the supported commands of the Type 6 message are known
    void commandListRetrieved(bool retrieved)
    {
        gpu->areMessageTypesRetrieved = true;
        gpu->retrievedMessageTypes = {NSM_TYPE_FIRMWARE};
        gpu->commandCodesRetrieved[NSM_TYPE_FIRMWARE] = retrieved;
    }

    // What NsmDevice::setOffline() and setOnline() do to the device and to
    // the object: setOnline() calls the online hook before it marks the
    // device active
    void goOffline()
    {
        gpu->isDeviceActive = false;
        ++gpu->offlineCount;
    }

    void goOnline(const std::shared_ptr<NsmSubComponentInfo>& info)
    {
        info->onDeviceOnline();
        gpu->isDeviceActive = true;
    }

    std::shared_ptr<NsmSubComponentInfo>
        makeInfo(const std::string& componentName)
    {
        return std::make_shared<NsmSubComponentInfo>("ISSU_" + componentName,
                                                     "NSM_ChassisRoT", gpu,
                                                     parent, componentName);
    }

    // sensorIO action that answers the pages in order (the last one is
    // repeated) and records the sequence token of every request
    auto pageResponder(std::vector<Response> pages,
                       nsm_sw_codes rc = NSM_SW_SUCCESS)
    {
        return [this, pages = std::move(pages),
                rc](eid_t, Request& request,
                    std::shared_ptr<const nsm_msg>& responseMsg,
                    size_t& responseLen, bool) -> requester::Coroutine {
            nsm_firmware_issu_subcomponent_info_req req{};
            EXPECT_EQ(decode_nsm_query_issu_subcomponent_info_req(
                          reinterpret_cast<const nsm_msg*>(request.data()),
                          request.size(), &req),
                      NSM_SW_SUCCESS);
            EXPECT_EQ(req.component_classification, parent.classification);
            EXPECT_EQ(req.component_identifier, parent.identifier);
            EXPECT_EQ(req.component_classification_index, parent.index);
            tokens.push_back(req.sequence_token);
            const size_t index = std::min(queries, pages.size() - 1);
            queries++;
            if (rc == NSM_SW_SUCCESS)
            {
                allocResponse(pages[index], responseMsg, responseLen);
            }
            // coverity[missing_return]
            co_return rc;
        };
    }

    bool isQueuedForStaticPoll(const std::shared_ptr<NsmSubComponentInfo>& info)
    {
        const std::shared_ptr<NsmObject> object = info;
        return std::ranges::find(gpu->staticSensors, object) !=
               gpu->staticSensors.end();
    }

    static uint64_t nowInUsec()
    {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }

    // What the polling task does with a queued static sensor that is due:
    // update() it, stamp it and take it off the queue once it succeeded
    void runStaticPoll(const std::shared_ptr<NsmSubComponentInfo>& info,
                       uint64_t now = nowInUsec())
    {
        ASSERT_TRUE(isQueuedForStaticPoll(info));
        ASSERT_TRUE(info->needsUpdate(now));
        auto coro = info->update(gpu);
        ASSERT_TRUE(coro.done());
        info->setLastUpdatedTimeStamp(now);
        if (coro.data() == NSM_SW_SUCCESS)
        {
            const std::shared_ptr<NsmObject> object = info;
            std::erase(gpu->staticSensors, object);
        }
    }
};

TEST_F(NsmSubComponentInfoTest, Constructor_PathsAndParent)
{
    auto info = makeInfo("GPU_SubComp_Ctor");

    EXPECT_EQ(info->getName(), "ISSU_GPU_SubComp_Ctor");
    EXPECT_EQ(info->getComponentName(), "GPU_SubComp_Ctor");
    // The firmware inventory object path of the component itself
    EXPECT_EQ(info->getObjectPath(),
              "/xyz/openbmc_project/software/GPU_SubComp_Ctor");
    EXPECT_EQ(info->getParent().classification, 10);
    EXPECT_EQ(info->getParent().identifier, 0x0010);
    EXPECT_EQ(info->getParent().index, 0);
    EXPECT_FALSE(info->isPublished());
}

TEST_F(NsmSubComponentInfoTest, ValidTwoPages_PublishesInventory)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(2)
        .WillRepeatedly(pageResponder(validInventory()));

    auto info = makeInfo("GPU_SubComp_Valid");
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    EXPECT_EQ(coro.data(), NSM_SW_SUCCESS);

    // Page 2 was requested with the token of page 1
    EXPECT_THAT(tokens, ElementsAre(0u, 1u));
    ASSERT_TRUE(info->isPublished());

    const auto published = info->dbusObject->subComponents();
    ASSERT_EQ(published.size(), 3u);
    // Identifier as 0x%04X, index, ISSU capable, version byte, lower-case
    // digest
    EXPECT_EQ(std::get<0>(published[0]), "0xC001");
    EXPECT_EQ(std::get<1>(published[0]), 0);
    EXPECT_TRUE(std::get<2>(published[0]));
    EXPECT_EQ(std::get<3>(published[0]), 1);
    EXPECT_EQ(std::get<4>(published[0]), digestHex(0x10, 48));
    EXPECT_EQ(std::get<0>(published[1]), "0xC002");
    EXPECT_EQ(std::get<1>(published[1]), 0);
    EXPECT_FALSE(std::get<2>(published[1]));
    EXPECT_EQ(std::get<4>(published[1]), digestHex(0x40, 48));
    // Padding of the B = 0 digest is dropped: exactly digest_size bytes
    EXPECT_EQ(std::get<4>(published[0]).size(), 96u);
    // The second instance of 0xC001 is told apart by its index
    EXPECT_EQ(std::get<0>(published[2]), "0xC001");
    EXPECT_EQ(std::get<1>(published[2]), 1);
    EXPECT_EQ(std::get<3>(published[2]), 2);
    EXPECT_EQ(std::get<4>(published[2]), digestHex(0x80, 32));
}

TEST_F(NsmSubComponentInfoTest, SharedPath_SignalsNameThisInterfaceOnly)
{
    // Another object of this process on the firmware inventory object
    // path, as the write protection and GPU software inventory objects of
    // nsmd are, under the ObjectManager nsmd has at the root
    const std::string path = "/xyz/openbmc_project/software/GPU_SubComp_Shared";
    const std::string subComponentsInterface =
        "com.nvidia.Software.SubComponents";
    auto& bus = utils::DBusHandler::getBus();
    sdbusplus::server::manager_t objectManager(bus, "/");
    using NeighborObject = sdbusplus::server::object_t<
        sdbusplus::server::xyz::openbmc_project::association::Definitions>;
    NeighborObject neighbor(bus, path.c_str(),
                            NeighborObject::action::emit_object_added);

    using PropertyValue = std::variant<
        std::vector<
            std::tuple<std::string, uint8_t, bool, uint8_t, std::string>>,
        std::vector<std::tuple<std::string, std::string, std::string>>>;
    std::vector<std::vector<std::string>> added;
    std::vector<std::vector<std::string>> removed;
    const std::string rule =
        "type='signal',interface='org.freedesktop.DBus.ObjectManager',"
        "sender='" +
        bus.get_unique_name() + "',arg0path='" + path + "',member='";
    sdbusplus::bus::match_t addedMatch(bus, rule + "InterfacesAdded'",
                                       [&](sdbusplus::message_t& msg) {
        sdbusplus::object_path object;
        std::map<std::string, std::map<std::string, PropertyValue>> interfaces;
        msg.read(object, interfaces);
        std::vector<std::string> names;
        for (const auto& [name, properties] : interfaces)
        {
            names.push_back(name);
        }
        added.push_back(std::move(names));
    });
    sdbusplus::bus::match_t removedMatch(bus, rule + "InterfacesRemoved'",
                                         [&](sdbusplus::message_t& msg) {
        sdbusplus::object_path object;
        std::vector<std::string> names;
        msg.read(object, names);
        removed.push_back(std::move(names));
    });
    // Reads the signals this process sent back from the bus
    const auto drain = [&](const std::vector<std::vector<std::string>>& seen,
                           size_t count) {
        for (size_t i = 0; i < 100 && seen.size() < count; ++i)
        {
            bus.process_discard();
            if (seen.size() < count)
            {
                bus.wait(20ms);
            }
        }
    };

    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .WillRepeatedly(pageResponder(validInventory()));
    auto info = makeInfo("GPU_SubComp_Shared");
    ASSERT_EQ(info->getObjectPath(), path);
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    ASSERT_TRUE(info->isPublished());

    // Added: the interface alone, the neighbor is not announced again
    drain(added, 1);
    ASSERT_EQ(added.size(), 1u);
    EXPECT_EQ(added[0], std::vector<std::string>{subComponentsInterface});

    // Removed, here because the command is no longer supported: the
    // interface alone, the neighbor stays
    advertiseCommand(false);
    auto second = info->update(gpu);
    ASSERT_TRUE(second.done());
    EXPECT_FALSE(info->isPublished());
    drain(removed, 1);
    ASSERT_EQ(removed.size(), 1u);
    EXPECT_EQ(removed[0], std::vector<std::string>{subComponentsInterface});
    EXPECT_TRUE(neighbor.associations().empty());
}

TEST_F(NsmSubComponentInfoTest, ZeroDigestSize_PublishesEmptyDigest)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .WillOnce(pageResponder(
            {makePage(1, {{0xC003, 0, NSM_ISSU_CAPABLE, 3, 0, true, 0}}, 0)}));

    auto info = makeInfo("GPU_SubComp_NoDigest");
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    EXPECT_EQ(coro.data(), NSM_SW_SUCCESS);
    ASSERT_TRUE(info->isPublished());
    const auto published = info->dbusObject->subComponents();
    ASSERT_EQ(published.size(), 1u);
    EXPECT_EQ(std::get<0>(published[0]), "0xC003");
    EXPECT_EQ(std::get<3>(published[0]), 3);
    EXPECT_EQ(std::get<4>(published[0]), "");
}

TEST_F(NsmSubComponentInfoTest, EmptyInventory_PublishesEmptyArray)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(1)
        .WillRepeatedly(pageResponder({makePage(0, {}, 0)}));

    auto info = makeInfo("GPU_SubComp_Empty");
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    EXPECT_EQ(coro.data(), NSM_SW_SUCCESS);
    // Valid and empty: the interface exists, a reader of the property
    // gets an empty array
    ASSERT_TRUE(info->isPublished());
    EXPECT_TRUE(info->dbusObject->subComponents().empty());
    // Not retried
    EXPECT_EQ(queries, 1u);
}

// A second query after a published inventory: what it answers, and the
// records the object then has (none: the interface is removed)
struct Transition
{
    const char* name;
    std::vector<Response> first;
    std::vector<Response> second;
    int rc;
    std::optional<size_t> records;
};

struct NsmSubComponentTransitionTest :
    public NsmSubComponentInfoTest,
    public WithParamInterface<Transition>
{};

TEST_P(NsmSubComponentTransitionTest, SecondQueryUpdatesOrRemovesTheObject)
{
    const auto& transition = GetParam();
    auto info = makeInfo(std::string("GPU_SubComp_") + transition.name);
    {
        InSequence seq;
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(static_cast<int>(transition.first.size()))
            .WillRepeatedly(pageResponder(transition.first));
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(static_cast<int>(transition.second.size()))
            .WillRepeatedly(pageResponder(transition.second));
    }

    auto first = info->update(gpu);
    ASSERT_TRUE(first.done());
    ASSERT_TRUE(info->isPublished());
    const auto* object = info->dbusObject.get();

    // The responder repeats its last page; reset so the second query
    // starts at its first page
    queries = 0;
    auto second = info->update(gpu);
    ASSERT_TRUE(second.done());
    EXPECT_EQ(second.data(), transition.rc);
    // One query: a retry is left to the static poll
    EXPECT_EQ(queries, transition.second.size());
    ASSERT_EQ(info->isPublished(), transition.records.has_value());
    if (transition.records)
    {
        // Same D-Bus object: the property changed in place
        EXPECT_EQ(info->dbusObject.get(), object);
        EXPECT_EQ(info->dbusObject->subComponents().size(),
                  *transition.records);
    }
}

INSTANTIATE_TEST_SUITE_P(
    Transitions, NsmSubComponentTransitionTest,
    Values(Transition{"EmptyThenNonEmpty",
                      {makePage(0, {}, 0)},
                      validInventory(),
                      NSM_SW_SUCCESS,
                      3},
           Transition{"NonEmptyThenEmpty",
                      validInventory(),
                      {makePage(0, {}, 0)},
                      NSM_SW_SUCCESS,
                      0},
           Transition{"EmptyThenEmpty",
                      {makePage(0, {}, 0)},
                      {makePage(0, {}, 0)},
                      NSM_SW_SUCCESS,
                      0},
           // Not ready is invalid: the last valid inventory, empty or not,
           // stays published and the error keeps the object in the static
           // queue
           Transition{"InvalidAfterEmpty",
                      {makePage(0, {}, 0)},
                      {makePage(std::nullopt, {}, 0, NSM_ERR_NOT_READY)},
                      NSM_SW_ERROR,
                      0},
           Transition{"InvalidAfterNonEmpty",
                      validInventory(),
                      {makePage(std::nullopt, {}, 0, NSM_ERR_NOT_READY)},
                      NSM_SW_ERROR,
                      3},
           // A duplicate identifier/index pair is a device defect: the
           // interface is removed and the answer is final until the next
           // online transition
           Transition{"DuplicatePair",
                      validInventory(),
                      {makePage(2,
                                {{0xC001, 0, NSM_ISSU_CAPABLE, 1, 4, true, 1},
                                 {0xC001, 0, NSM_ISSU_CAPABLE, 2, 4, true, 2}},
                                0)},
                      NSM_SW_SUCCESS,
                      std::nullopt}),
    [](const TestParamInfo<Transition>& info) { return info.param.name; });

TEST_F(NsmSubComponentInfoTest, UnsupportedAfterEmpty_RemovesObject)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(1)
        .WillRepeatedly(pageResponder({makePage(0, {}, 0)}));

    auto info = makeInfo("GPU_SubComp_EmptyToUnsupported");
    auto first = info->update(gpu);
    ASSERT_TRUE(info->isPublished());

    // The command is not advertised any more: no query, no object
    advertiseCommand(false);
    auto second = info->update(gpu);
    ASSERT_TRUE(second.done());
    EXPECT_EQ(second.data(), NSM_SW_SUCCESS);
    EXPECT_FALSE(info->isPublished());
    EXPECT_EQ(queries, 1u);
}

TEST_F(NsmSubComponentInfoTest, Offline_KeepsEmptyInventory)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(2)
        .WillRepeatedly(pageResponder({makePage(0, {}, 0)}));

    auto info = makeInfo("GPU_SubComp_EmptyOffline");
    auto coro = info->update(gpu);
    ASSERT_TRUE(info->isPublished());
    const auto* object = info->dbusObject.get();

    // Offline: the empty inventory stays; online: queried by the static
    // poll and replaced in place
    goOffline();
    EXPECT_TRUE(info->isPublished());
    EXPECT_TRUE(info->dbusObject->subComponents().empty());
    goOnline(info);
    EXPECT_EQ(queries, 1u);
    runStaticPoll(info);
    ASSERT_TRUE(info->isPublished());
    EXPECT_EQ(info->dbusObject.get(), object);
    EXPECT_TRUE(info->dbusObject->subComponents().empty());
    EXPECT_EQ(queries, 2u);
}

TEST_F(NsmSubComponentInfoTest, UnsupportedCompletionCode_NoObjectOneQuery)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(1)
        .WillRepeatedly(pageResponder(
            {makePage(std::nullopt, {}, 0, NSM_ERR_UNSUPPORTED_COMMAND_CODE)}));

    auto info = makeInfo("GPU_SubComp_Unsupported");
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    EXPECT_EQ(coro.data(), NSM_SW_SUCCESS);
    EXPECT_FALSE(info->isPublished());
    EXPECT_EQ(queries, 1u);
}

TEST_F(NsmSubComponentInfoTest, CommandNotAdvertised_NoQuery)
{
    advertiseCommand(false);
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _)).Times(0);

    auto info = makeInfo("GPU_SubComp_Gate");
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    EXPECT_EQ(coro.data(), NSM_SW_SUCCESS);
    EXPECT_FALSE(info->isPublished());
}

TEST_F(NsmSubComponentInfoTest, InvalidResult_IsRetriedByTheStaticPoll)
{
    // Count 2 but a single group on the final page, twice; then a valid
    // inventory
    {
        InSequence seq;
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(2)
            .WillRepeatedly(pageResponder({makePage(
                2, {{0xC001, 0, NSM_ISSU_CAPABLE, 1, 4, true, 1}}, 0)}));
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(1)
            .WillRepeatedly(pageResponder({makePage(
                1, {{0xC001, 0, NSM_ISSU_CAPABLE, 1, 4, true, 1}}, 0)}));
    }

    auto info = makeInfo("GPU_SubComp_Invalid");
    gpu->addSensor(info, PollingType::Static);

    // One query per pass: the error keeps the object queued, nothing is
    // published, and the failure is remembered so that a repeat is not
    // logged again
    uint64_t now = nowInUsec();
    runStaticPoll(info, now);
    EXPECT_EQ(queries, 1u);
    EXPECT_TRUE(isQueuedForStaticPoll(info));
    EXPECT_FALSE(info->isPublished());
    EXPECT_TRUE(info->lastQueryInvalid);

    // Not due again before the refresh limit of the static poll
    EXPECT_FALSE(info->needsUpdate(now + 1));
    now += RR_REFRESH_LIMIT_IN_USEC + 1;
    runStaticPoll(info, now);
    EXPECT_EQ(queries, 2u);
    EXPECT_TRUE(isQueuedForStaticPoll(info));
    EXPECT_TRUE(info->lastQueryInvalid);

    // A later pass gets a complete answer: published, off the queue
    now += RR_REFRESH_LIMIT_IN_USEC + 1;
    runStaticPoll(info, now);
    EXPECT_EQ(queries, 3u);
    EXPECT_FALSE(isQueuedForStaticPoll(info));
    EXPECT_TRUE(info->isPublished());
    EXPECT_FALSE(info->lastQueryInvalid);
}

TEST_F(NsmSubComponentInfoTest, NoReply_IsInvalid)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(1)
        .WillRepeatedly(pageResponder({}, NSM_SW_ERROR_TIMEOUT));

    auto info = makeInfo("GPU_SubComp_Timeout");
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    EXPECT_EQ(coro.data(), NSM_SW_ERROR);
    EXPECT_FALSE(info->isPublished());
}

TEST_F(NsmSubComponentInfoTest, TokenThatDoesNotAdvance_IsInvalid)
{
    // Page 1 with token 1, page 2 again with token 1: the loop is bounded
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(2)
        .WillRepeatedly(pageResponder(
            {makePage(4, {{0xC001, 0, NSM_ISSU_CAPABLE, 1, 4, true, 1}}, 1),
             makePage(std::nullopt,
                      {{0xC002, 0, NSM_ISSU_CAPABLE, 1, 4, true, 1}}, 1)}));

    auto info = makeInfo("GPU_SubComp_Token");
    auto coro = info->update(gpu);
    ASSERT_TRUE(coro.done());
    EXPECT_EQ(coro.data(), NSM_SW_ERROR);
    EXPECT_FALSE(info->isPublished());
    EXPECT_THAT(tokens, ElementsAre(0u, 1u));
}

TEST_F(NsmSubComponentInfoTest, RepeatedCountOrBadCapability_IsInvalid)
{
    auto info = makeInfo("GPU_SubComp_Malformed");
    {
        InSequence seq;
        // Count repeated on page 2
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(2)
            .WillRepeatedly(pageResponder(
                {makePage(2, {{0xC001, 0, NSM_ISSU_CAPABLE, 1, 4, true, 1}}, 1),
                 makePage(2, {{0xC002, 0, NSM_ISSU_CAPABLE, 1, 4, true, 1}},
                          0)}));
        // ISSU capability outside 0/1
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(1)
            .WillRepeatedly(pageResponder(
                {makePage(1, {{0xC001, 0, 2, 1, 4, true, 1}}, 0)}));
    }

    auto repeated = info->update(gpu);
    EXPECT_EQ(repeated.data(), NSM_SW_ERROR);
    EXPECT_FALSE(info->isPublished());
    auto capability = info->update(gpu);
    EXPECT_EQ(capability.data(), NSM_SW_ERROR);
    EXPECT_FALSE(info->isPublished());
}

TEST_F(NsmSubComponentInfoTest, Offline_KeepsObject_Online_RequeriesIt)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(4)
        .WillRepeatedly(pageResponder(validInventory()));

    auto info = makeInfo("GPU_SubComp_Offline");
    auto coro = info->update(gpu);
    ASSERT_TRUE(info->isPublished());
    const auto* object = info->dbusObject.get();

    // The last published inventory stays while the endpoint is offline
    goOffline();
    EXPECT_TRUE(info->isPublished());
    EXPECT_EQ(info->dbusObject->subComponents().size(), 3u);
    EXPECT_EQ(queries, 2u);

    // The responder repeats its last page; reset so the online query sees
    // page 1 again
    queries = 0;
    // The hook sends nothing: it queues the object for the static poll
    goOnline(info);
    EXPECT_EQ(queries, 0u);
    // Queued once, whatever the number of online transitions
    info->onDeviceOnline();
    EXPECT_EQ(std::ranges::count(gpu->staticSensors,
                                 std::shared_ptr<NsmObject>(info)),
              1);
    runStaticPoll(info);
    EXPECT_TRUE(info->isPublished());
    // Replaced in place
    EXPECT_EQ(info->dbusObject.get(), object);
    EXPECT_EQ(queries, 2u);
    EXPECT_FALSE(isQueuedForStaticPoll(info));
}

TEST_F(NsmSubComponentInfoTest, OnlineRequeryInvalid_KeepsLastValidInventory)
{
    {
        InSequence seq;
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(2)
            .WillRepeatedly(pageResponder(validInventory()));
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(1)
            .WillRepeatedly(pageResponder({}, NSM_SW_ERROR_TIMEOUT));
    }

    auto info = makeInfo("GPU_SubComp_OnlineInvalid");
    gpu->addSensor(info, PollingType::Static);
    runStaticPoll(info);
    ASSERT_TRUE(info->isPublished());

    // The query after the online transition times out: the last complete,
    // validated inventory stays and the object stays queued for a retry.
    // The poll right after the online transition runs it at once, with no
    // wait for the refresh limit.
    goOffline();
    goOnline(info);
    runStaticPoll(info);
    EXPECT_EQ(queries, 3u);
    EXPECT_TRUE(info->isPublished());
    EXPECT_EQ(info->dbusObject->subComponents().size(), 3u);
    EXPECT_TRUE(isQueuedForStaticPoll(info));
}

TEST_F(NsmSubComponentInfoTest, OnlineTransition_QueriesOnceTheDeviceIsActive)
{
    // NsmDevice::setOnline() runs the online hooks of the sensors before it
    // marks the device active, and the sensorIO() of NsmDevice refuses
    // every request of an inactive device. The responder hands a request
    // sent while the device is inactive to that gate.
    // setOnline() needs the service readiness object of the daemon
    struct ServiceReady
    {
        std::unique_ptr<NsmServiceReadyIntf> object;
        ~ServiceReady()
        {
            if (object)
            {
                NsmServiceReadyIntf::instance = nullptr;
            }
        }
    } serviceReady;
    if (!NsmServiceReadyIntf::instance)
    {
        serviceReady.object.reset(
            new NsmServiceReadyIntf(utils::DBusHandler::getBus(),
                                    "/test/subcomponents/ready", devices));
        NsmServiceReadyIntf::instance = serviceReady.object.get();
    }
    EXPECT_CALL(*gpu, refreshCapabilitySensor())
        .WillOnce([]() -> requester::Coroutine {
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    });
    size_t refused = 0;
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .WillRepeatedly(
            [this, &refused, answer = pageResponder(validInventory())](
                eid_t eid, Request& request,
                std::shared_ptr<const nsm_msg>& responseMsg,
                size_t& responseLen, bool bypassCommandCheck) {
        if (!gpu->isOnline())
        {
            refused++;
            return gpu->NsmDevice::sensorIO(eid, request, responseMsg,
                                            responseLen, bypassCommandCheck);
        }
        return answer(eid, request, responseMsg, responseLen,
                      bypassCommandCheck);
    });

    auto info = makeInfo("GPU_SubComp_Reonline");
    gpu->addSensor(info, PollingType::Static);
    runStaticPoll(info);
    ASSERT_TRUE(info->isPublished());
    ASSERT_EQ(queries, 2u);

    // The endpoint goes away and comes back
    goOffline();
    queries = 0;
    auto online = gpu->setOnline();
    ASSERT_TRUE(online.done());
    ASSERT_TRUE(gpu->isOnline());

    // Nothing was sent to the inactive device; the static poll queries it
    // once it is active, at the first attempt
    EXPECT_EQ(refused, 0u);
    EXPECT_EQ(queries, 0u);
    runStaticPoll(info);
    EXPECT_TRUE(info->isPublished());
    EXPECT_EQ(queries, 2u);
    EXPECT_EQ(refused, 0u);
}

TEST_F(NsmSubComponentInfoTest, OnlineBeforeFirstQuery_StaysQueuedOnce)
{
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _)).Times(0);

    // Still queued from discovery: the online transition sends nothing and
    // does not queue it twice
    auto info = makeInfo("GPU_SubComp_EarlyOnline");
    gpu->addSensor(info, PollingType::Static);
    info->onDeviceOnline();
    EXPECT_FALSE(info->isPublished());
    EXPECT_EQ(std::ranges::count(gpu->staticSensors,
                                 std::shared_ptr<NsmObject>(info)),
              1);
}

TEST_F(NsmSubComponentInfoTest, Requery_ReplacesInventoryInPlace)
{
    auto info = makeInfo("GPU_SubComp_Replace");
    {
        InSequence seq;
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(2)
            .WillRepeatedly(pageResponder(validInventory()));
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(1)
            .WillRepeatedly(pageResponder({makePage(
                1, {{0xC009, 0, NSM_ISSU_NOT_CAPABLE, 7, 4, true, 0xA0}}, 0)}));
    }

    auto first = info->update(gpu);
    ASSERT_TRUE(info->isPublished());
    const auto* object = info->dbusObject.get();
    EXPECT_EQ(info->dbusObject->subComponents().size(), 3u);

    auto second = info->update(gpu);
    ASSERT_TRUE(second.done());
    EXPECT_EQ(second.data(), NSM_SW_SUCCESS);
    ASSERT_TRUE(info->isPublished());
    // Same D-Bus object: the property changed in place (PropertiesChanged),
    // no InterfacesRemoved/Added pair
    EXPECT_EQ(info->dbusObject.get(), object);
    const auto published = info->dbusObject->subComponents();
    ASSERT_EQ(published.size(), 1u);
    EXPECT_EQ(std::get<0>(published[0]), "0xC009");
    EXPECT_EQ(std::get<1>(published[0]), 0);
    EXPECT_FALSE(std::get<2>(published[0]));
    EXPECT_EQ(std::get<3>(published[0]), 7);
}

TEST_F(NsmSubComponentInfoTest, OfflineDuringPagination_DiscardsTheAnswer)
{
    // The endpoint goes offline and comes back while the first page is
    // outstanding (an activation that resets it): no further page is
    // requested, the answer is discarded and the error keeps the object
    // queued. The inventory published before stays. The query after the
    // online transition runs at the next pass, although the polling task
    // stamped the interrupted one.
    auto info = makeInfo("GPU_SubComp_Superseded");
    {
        InSequence seq;
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(2)
            .WillRepeatedly(pageResponder(validInventory()));
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .WillOnce([this, info, answer = pageResponder(validInventory())](
                          eid_t eid, Request& request,
                          std::shared_ptr<const nsm_msg>& responseMsg,
                          size_t& responseLen, bool bypassCommandCheck) {
            goOffline();
            goOnline(info);
            return answer(eid, request, responseMsg, responseLen,
                          bypassCommandCheck);
        });
        EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
            .Times(2)
            .WillRepeatedly(pageResponder(validInventory()));
    }

    gpu->addSensor(info, PollingType::Static);
    runStaticPoll(info);
    ASSERT_TRUE(info->isPublished());
    ASSERT_FALSE(isQueuedForStaticPoll(info));
    const auto* object = info->dbusObject.get();

    // An offline and online transition queues it again; the endpoint goes
    // away once more while the first page of that query is outstanding
    goOffline();
    goOnline(info);
    queries = 0;
    uint64_t now = nowInUsec();
    runStaticPoll(info, now);
    EXPECT_EQ(queries, 1u);
    EXPECT_TRUE(isQueuedForStaticPoll(info));
    EXPECT_EQ(info->dbusObject.get(), object);
    // Not a device failure
    EXPECT_FALSE(info->lastQueryInvalid);

    // Due at once, not after the refresh limit
    queries = 0;
    runStaticPoll(info, now + 1);
    EXPECT_EQ(queries, 2u);
    EXPECT_FALSE(isQueuedForStaticPoll(info));
    EXPECT_EQ(info->dbusObject.get(), object);
    EXPECT_EQ(info->dbusObject->subComponents().size(), 3u);
}

TEST_F(NsmSubComponentInfoTest, FailedQuery_NotDueBeforeTheRefreshLimit)
{
    // Without an offline transition a failed query waits for the refresh
    // limit, also while the device is offline
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(1)
        .WillRepeatedly(pageResponder({}, NSM_SW_ERROR_TIMEOUT));

    auto info = makeInfo("GPU_SubComp_Paced");
    gpu->addSensor(info, PollingType::Static);
    const uint64_t now = nowInUsec();
    runStaticPoll(info, now);
    EXPECT_TRUE(isQueuedForStaticPoll(info));
    EXPECT_FALSE(info->needsUpdate(now + 1));
    goOffline();
    EXPECT_FALSE(info->needsUpdate(now + 1));
}

TEST_F(NsmSubComponentInfoTest, CommandListNotRetrieved_StaysQueuedNoQuery)
{
    // The Get Supported Command Codes request of the Type 6 message failed:
    // the gate reads false, but that is not an answer of the device. No
    // query, no object, and the object stays queued until the polling task
    // has retrieved the supported commands.
    EXPECT_CALL(*gpu, sensorIO(_, _, _, _, _))
        .Times(2)
        .WillRepeatedly(pageResponder(validInventory()));
    advertiseCommand(false);
    commandListRetrieved(false);

    auto info = makeInfo("GPU_SubComp_NoCommandList");
    gpu->addSensor(info, PollingType::Static);
    uint64_t now = nowInUsec();
    runStaticPoll(info, now);
    EXPECT_EQ(queries, 0u);
    EXPECT_TRUE(isQueuedForStaticPoll(info));
    EXPECT_FALSE(info->isPublished());
    // Nothing failed on the device: a later failure is still logged
    EXPECT_FALSE(info->lastQueryInvalid);

    // Retrieved on a later pass, with the command advertised
    commandListRetrieved(true);
    advertiseCommand(true);
    now += RR_REFRESH_LIMIT_IN_USEC + 1;
    runStaticPoll(info, now);
    EXPECT_EQ(queries, 2u);
    EXPECT_FALSE(isQueuedForStaticPoll(info));
    EXPECT_TRUE(info->isPublished());
}

TEST_F(NsmSubComponentInfoTest, DeviceGone_OnlineHookDoesNothing)
{
    auto device = std::make_shared<MockNsmDevice>(
        1, 7, "NSM_DEVICE_INSTANCE_NUMBER", "7", NSM_DEV_ROLE_RESERVED);
    auto info = std::make_shared<NsmSubComponentInfo>(
        "ISSU_GPU_SubComp_Gone", "NSM_ChassisRoT", device, parent,
        "GPU_SubComp_Gone");
    device.reset();

    info->onDeviceOnline();
    EXPECT_FALSE(info->isPublished());
}

// Creation from the RoT chassis entry that sets ISSUEnabled

struct NsmSubComponentInfoCreationTest :
    public Test,
    public utils::DBusTest,
    public SensorManagerTest
{
    const uuid_t gpuUuid = "STATIC:0:0:NSM_DEVICE_INSTANCE_NUMBER:1";
    const std::string chassisName = "HGX_IRoT_GPU_0";
    // What addIssuComponentFromSlot() makes of the two slots of the GPU
    const std::vector<IssuComponent> gpuComponents{
        {"HGX_FW_GPU_0", {10, 0xC000, 0}}};

    NsmDeviceTable devices;
    std::shared_ptr<MockNsmDevice> gpu;

    NsmSubComponentInfoCreationTest() : SensorManagerTest(devices)
    {
        gpu = std::dynamic_pointer_cast<MockNsmDevice>(
            mockManager.getNsmDeviceFromStaticUUID(gpuUuid));
        EXPECT_NE(gpu, nullptr);
    }

    ~NsmSubComponentInfoCreationTest() override
    {
        cleanupDeviceSensors(devices);
    }

    std::vector<std::shared_ptr<NsmSubComponentInfo>>
        create(const std::optional<std::vector<IssuComponent>>& components = {})
    {
        return createSubComponentInfos(gpu, chassisName, "NSM_ChassisRoT",
                                       components.value_or(gpuComponents));
    }

    template <typename T>
    std::vector<std::shared_ptr<T>> sensorsOf(const SensorQueue& queue)
    {
        std::vector<std::shared_ptr<T>> found;
        for (const auto& sensor : queue)
        {
            if (auto object = std::dynamic_pointer_cast<T>(sensor))
            {
                found.push_back(object);
            }
        }
        return found;
    }
};

TEST_F(NsmSubComponentInfoCreationTest, CreatesInventory)
{
    const auto created = create();

    // One subcomponent inventory per component
    ASSERT_EQ(created.size(), 1u);
    const auto& sub = created[0];
    EXPECT_EQ(sub->getName(), "HGX_IRoT_GPU_0_HGX_FW_GPU_0");
    EXPECT_EQ(sub->getComponentName(), "HGX_FW_GPU_0");
    EXPECT_EQ(sub->getObjectPath(),
              "/xyz/openbmc_project/software/HGX_FW_GPU_0");
    EXPECT_EQ(sub->getParent().classification, 10);
    EXPECT_EQ(sub->getParent().identifier, 0xC000);
    EXPECT_EQ(sub->getParent().index, 0);
    EXPECT_FALSE(sub->isPublished());

    // Queried by the static poll, never polled periodically
    EXPECT_EQ(sensorsOf<NsmSubComponentInfo>(gpu->staticSensors), created);
    EXPECT_TRUE(sensorsOf<NsmSubComponentInfo>(gpu->roundRobinSensors).empty());
}

TEST_F(NsmSubComponentInfoCreationTest, EveryComponentGetsItsInventory)
{
    // Vera: the FMC and the firmware of one socket behind one RoT chassis
    const auto created = create(std::vector<IssuComponent>{
        {"HGX_SBIOS_FMC_0", {10, 2, 0}}, {"HGX_SBIOS_FW_0", {10, 513, 0}}});

    ASSERT_EQ(created.size(), 2u);
    EXPECT_EQ(created[0]->getComponentName(), "HGX_SBIOS_FMC_0");
    EXPECT_EQ(created[0]->getParent().identifier, 2);
    EXPECT_EQ(created[1]->getComponentName(), "HGX_SBIOS_FW_0");
    EXPECT_EQ(created[1]->getParent().identifier, 513);
    EXPECT_EQ(sensorsOf<NsmSubComponentInfo>(gpu->staticSensors), created);
}

TEST_F(NsmSubComponentInfoCreationTest, NoComponent_CreatesNothing)
{
    // ISSUEnabled asks for the subcomponent inventory of the firmware
    // components of the chassis: a chassis without an AP slot that names
    // its firmware inventory object is a configuration error and registers
    // nothing
    const size_t sensorsBefore = gpu->deviceSensors.size();

    EXPECT_TRUE(create(std::vector<IssuComponent>{}).empty());

    EXPECT_EQ(gpu->deviceSensors.size(), sensorsBefore);
}

TEST_F(NsmSubComponentInfoCreationTest, NoDevice_CreatesNothing)
{
    const size_t sensorsBefore = gpu->deviceSensors.size();

    EXPECT_TRUE(createSubComponentInfos(nullptr, chassisName, "NSM_ChassisRoT",
                                        gpuComponents)
                    .empty());

    EXPECT_EQ(gpu->deviceSensors.size(), sensorsBefore);
}

TEST(IssuComponentFromSlot, EachComponentOfTheChassisIsListedInSlotOrder)
{
    // The four slots of a Vera socket: two components, two slots each. The
    // first slot also carries another association before the software one.
    std::vector<IssuComponent> components;
    addIssuComponentFromSlot(
        components, 10, 2, 0,
        {{"inventory_SKU", "associated_SKU",
          "/xyz/openbmc_project/inventory/system/component/HGX_CPU_0"},
         {"software", "ActiveSlot",
          "/xyz/openbmc_project/software/HGX_SBIOS_FMC_0"}});
    addIssuComponentFromSlot(
        components, 10, 2, 0,
        {{"software", "InactiveSlot",
          "/xyz/openbmc_project/software/HGX_SBIOS_FMC_0"}});
    addIssuComponentFromSlot(
        components, 10, 513, 0,
        {{"software", "ActiveSlot",
          "/xyz/openbmc_project/software/HGX_SBIOS_FW_0"}});
    addIssuComponentFromSlot(
        components, 10, 513, 0,
        {{"software", "InactiveSlot",
          "/xyz/openbmc_project/software/HGX_SBIOS_FW_0"}});

    ASSERT_EQ(components.size(), 2u);
    EXPECT_EQ(components[0].name, "HGX_SBIOS_FMC_0");
    EXPECT_EQ(components[0].parent.classification, 10);
    EXPECT_EQ(components[0].parent.identifier, 2);
    EXPECT_EQ(components[0].parent.index, 0);
    EXPECT_EQ(components[1].name, "HGX_SBIOS_FW_0");
    EXPECT_EQ(components[1].parent.identifier, 513);
}

TEST(IssuComponentFromSlot, SlotWithoutASoftwareAssociationIsSkipped)
{
    // Without its firmware inventory object the component has no name to
    // publish the subcomponents under
    std::vector<IssuComponent> components;
    addIssuComponentFromSlot(components, 10, 2, 0, {});
    addIssuComponentFromSlot(
        components, 10, 2, 0,
        {{"chassis", "firmware_slot",
          "/xyz/openbmc_project/inventory/system/chassis/HGX_IRoT_CPU_0"}});
    addIssuComponentFromSlot(components, 10, 2, 0,
                             {{"software", "ActiveSlot", ""}});
    EXPECT_TRUE(components.empty());
}

TEST(IssuComponentFromSlot, IdentityOutOfRangeIsSkipped)
{
    // A truncated classification, identifier or index would query another
    // component and publish its subcomponents under this name
    std::vector<IssuComponent> components;
    const std::vector<utils::Association> software{
        {"software", "ActiveSlot",
         "/xyz/openbmc_project/software/HGX_FW_GPU_0"}};
    addIssuComponentFromSlot(components, 0x1000A, 0xC000, 0, software);
    addIssuComponentFromSlot(components, 10, 0x1C000, 0, software);
    addIssuComponentFromSlot(components, 10, 0xC000, 0x100, software);
    EXPECT_TRUE(components.empty());

    // The largest values that fit are kept
    addIssuComponentFromSlot(components, UINT16_MAX, UINT16_MAX, UINT8_MAX,
                             software);
    ASSERT_EQ(components.size(), 1u);
    EXPECT_EQ(components[0].parent.classification, UINT16_MAX);
    EXPECT_EQ(components[0].parent.identifier, UINT16_MAX);
    EXPECT_EQ(components[0].parent.index, UINT8_MAX);
}
