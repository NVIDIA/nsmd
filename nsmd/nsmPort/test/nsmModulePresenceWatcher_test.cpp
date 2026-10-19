/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// Unit tests for NsmModulePresenceWatcher, the coupling between pldmd's
// presence objects and the module inventory sensors:
//   - one record per presence object, its port taken from the
//     associated_port entry of the object's own Associations: in the
//     InterfacesAdded payload, arriving later, replaced or removed
//   - a sensor registered after its presence object was published
//   - an object first seen through a Presence change: the only blocking
//     lookups (mapper endpoint, Available), made once
//   - a Presence value counts only while the object is Available: an object
//     without a valid reading, or a removed one, leaves presence unknown and
//     the identity in place
//   - pldmd losing its bus name forgets every object and does not discard
//     the response to a request on the wire
//   - InterfacesRemoved drops the record; a rename keeps the presence
//   - unrelated interfaces and objects, expired sensors
//   - the match rules and the message parsers, with a connection that owns
//     pldmd's bus name and publishes a presence object

#include "network-ports.h"

#include "test/mockDBusHandler.hpp"
#include "test/mockSensorManager.hpp"

#include <sdbusplus/server/manager.hpp>
#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/State/Decorator/Availability/server.hpp>
#include <xyz/openbmc_project/State/PresenceState/server.hpp>

#include <chrono>
#include <cstring>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace ::testing;

#define private public
#define protected public

#include "nsmModulePresenceWatcher.hpp"

#undef protected
#undef private

using namespace nsm;

namespace
{

using Presence = NsmOpticalModuleInventory::Presence;
using Associations = NsmModulePresenceWatcher::Associations;

constexpr auto presenceStateInterface =
    "xyz.openbmc_project.State.PresenceState";
constexpr auto availabilityInterface =
    "xyz.openbmc_project.State.Decorator.Availability";
constexpr auto associationInterface =
    "xyz.openbmc_project.Association.Definitions";

std::string uniqueSuffix()
{
    static size_t counter = 0;
    return std::to_string(++counter);
}

// The Associations of a presence object pldmd has bound to a port.
Associations boundTo(const std::string& portPath)
{
    return {{"associated_port", "module_presence", portPath}};
}

// The InterfacesAdded payload of a presence object; an unset value leaves
// the property out, an unset port the binding (as pldmd creates the object).
dbus::InterfaceMap presenceInterfaces(std::optional<bool> present,
                                      std::optional<bool> available,
                                      const std::string& portPath = {})
{
    dbus::InterfaceMap interfaces;
    auto& properties = interfaces[presenceStateInterface];
    if (present.has_value())
    {
        properties["Presence"] = *present;
    }
    auto& availability = interfaces[availabilityInterface];
    if (available.has_value())
    {
        availability["Available"] = *available;
    }
    interfaces[associationInterface]["Associations"] =
        portPath.empty() ? Associations{} : boundTo(portPath);
    return interfaces;
}

std::vector<uint8_t> padded(std::string_view text, size_t width)
{
    std::vector<uint8_t> field(width, ' ');
    std::memcpy(field.data(), text.data(), std::min(text.size(), width));
    return field;
}

// A valid response with the serial number record only (the minimum the
// decoder accepts), enough to commit an identity.
Response serialOnlyResponse()
{
    Response response(sizeof(nsm_msg_hdr) + sizeof(nsm_aggregate_resp), 0);
    std::array<uint8_t, 64> buffer{};
    auto sample = reinterpret_cast<nsm_aggregate_resp_sample*>(buffer.data());
    size_t len = 0;
    auto serial = padded("MT2325FT01001", 16);
    EXPECT_EQ(encode_module_inventory_record(
                  NSM_MODULE_INVENTORY_TAG_SERIAL_NUMBER, true, serial.data(),
                  serial.size(), sample, &len),
              NSM_SW_SUCCESS);
    response.insert(response.end(), buffer.begin(),
                    std::next(buffer.begin(), static_cast<long>(len)));
    auto msg = reinterpret_cast<nsm_msg*>(response.data());
    EXPECT_EQ(encode_get_module_inventory_information_resp(0, NSM_SUCCESS,
                                                           ERR_NULL, 1, msg),
              NSM_SW_SUCCESS);
    return response;
}

// The presence object as pldmd publishes it: three interfaces announced by
// one InterfacesAdded with their values, released by InterfacesRemoved.
struct PublishedPresenceObject
{
    using AssociationsIntf = sdbusplus::server::object_t<
        sdbusplus::server::xyz::openbmc_project::association::Definitions>;
    using AvailabilityIntf =
        sdbusplus::server::object_t<sdbusplus::server::xyz::openbmc_project::
                                        state::decorator::Availability>;
    using PresenceIntf = sdbusplus::server::object_t<
        sdbusplus::server::xyz::openbmc_project::state::PresenceState>;

    PublishedPresenceObject(sdbusplus::bus_t& bus, const std::string& path,
                            bool present, bool available,
                            const Associations& binding) :
        associations(bus, path.c_str(), AssociationsIntf::action::defer_emit),
        availability(bus, path.c_str(), AvailabilityIntf::action::defer_emit),
        presence(bus, path.c_str(), PresenceIntf::action::defer_emit)
    {
        associations.associations(binding, /*skipSignal=*/true);
        availability.available(available, /*skipSignal=*/true);
        presence.presence(present, /*skipSignal=*/true);
        presence.emit_object_added();
    }

    AssociationsIntf associations;
    AvailabilityIntf availability;
    // Destroyed first: its InterfacesRemoved still lists the three
    // interfaces.
    PresenceIntf presence;
};

} // namespace

class NsmModulePresenceWatcherTest : public Test, public utils::DBusTest
{
  protected:
    NsmModulePresenceWatcherTest() :
        suffix(uniqueSuffix()), portPath(portPathOf("Port_" + suffix)),
        presencePath("/xyz/openbmc_project/state/CX_0_Port_" + suffix +
                     "_Plug"),
        bus(sdbusplus::bus::new_default()), watcher(bus),
        sensor(makeSensor(portPath))
    {
        watcher.registerSensor(portPath, sensor);
    }

    ~NsmModulePresenceWatcherTest() override
    {
        // The mock is shared by the cases: check its expectations here.
        Mock::VerifyAndClearExpectations(&mockDBus);
    }

    static std::string portPathOf(const std::string& portName)
    {
        return "/xyz/openbmc_project/inventory/system/chassis/CX_0/"
               "NetworkAdapters/NIC_0/Ports/" +
               portName;
    }

    std::shared_ptr<NsmOpticalModuleInventory>
        makeSensor(const std::string& path)
    {
        return std::make_shared<NsmOpticalModuleInventory>(
            bus, std::string(path.substr(path.rfind('/') + 1)),
            "NSM_NVLinkWithNetworkPort", path, 1);
    }

    GetAssociatedObjectsResponse bound() const
    {
        return std::vector<std::string>{portPath};
    }
    static GetAssociatedObjectsResponse unbound()
    {
        return std::vector<std::string>{};
    }

    // The identity response to the request the sensor issued last.
    uint8_t deliverIdentity()
    {
        auto response = serialOnlyResponse();
        return sensor->handleResponseMsg(
            reinterpret_cast<const nsm_msg*>(response.data()), response.size());
    }

    // A read that answers with an identity, with nothing between the
    // request and its response: update() records the generation when it
    // issues the request.
    void commitIdentity()
    {
        sensor->requestGeneration = sensor->getGeneration();
        EXPECT_EQ(deliverIdentity(), NSM_SW_SUCCESS);
        EXPECT_TRUE(sensor->baseIntf->available());
    }

    std::string suffix;
    std::string portPath;
    std::string presencePath;
    sdbusplus::bus_t bus;
    NsmModulePresenceWatcher watcher;
    std::shared_ptr<NsmOpticalModuleInventory> sensor;
};

TEST_F(NsmModulePresenceWatcherTest, RegistrationKnowsNoObjectUntilOneIsSeen)
{
    EXPECT_EQ(watcher.knownObjectCount(), 0u);
    EXPECT_EQ(watcher.boundObjectCount(), 0u);
    EXPECT_EQ(watcher.sensorsByPort.size(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

// ===========================================================================
// The port binding comes from the object's own Associations
// ===========================================================================

TEST_F(NsmModulePresenceWatcherTest,
       InterfacesAddedWithTheBindingAppliesThePresence)
{
    // No lookup: the payload carries the port and the reading.
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(true, true, portPath));
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Present);
    EXPECT_TRUE(sensor->isRefreshRequested());
    EXPECT_EQ(watcher.eventsApplied, 1u);
}

TEST_F(NsmModulePresenceWatcherTest,
       BindingArrivingAfterTheObjectAppliesTheRecordedReading)
{
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);
    // pldmd creates the object unbound, before its first reading.
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, false));
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(watcher.boundObjectCount(), 0u);

    // The first reading arrives while the object has no port: recorded.
    watcher.handlePresenceChanged(presencePath, true);
    watcher.handleAvailabilityChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_FALSE(sensor->isRefreshRequested());
    EXPECT_EQ(watcher.eventsApplied, 0u);
    EXPECT_EQ(watcher.eventsIgnored, 1u);

    // pldmd binds the object, however much later.
    watcher.handleAssociationsChanged(presencePath, boundTo(portPath));
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Present);
    EXPECT_TRUE(sensor->isRefreshRequested());
    EXPECT_EQ(watcher.eventsApplied, 1u);

    // The same binding published again changes nothing.
    sensor->refreshRequested = false;
    watcher.handleAssociationsChanged(presencePath, boundTo(portPath));
    EXPECT_FALSE(sensor->isRefreshRequested());
    EXPECT_EQ(watcher.eventsApplied, 1u);
}

TEST_F(NsmModulePresenceWatcherTest, ReplacedBindingMovesTheReadingToTheNewPort)
{
    const auto otherPortPath = portPathOf("Port_Other_" + suffix);
    auto otherSensor = makeSensor(otherPortPath);
    watcher.registerSensor(otherPortPath, otherSensor);

    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, true, portPath));
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
    EXPECT_EQ(otherSensor->getPresence(), Presence::Unknown);

    // pldmd replaces the binding in place.
    watcher.handleAssociationsChanged(presencePath, boundTo(otherPortPath));
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(otherSensor->getPresence(), Presence::Absent);
    // The first port has no presence object any more.
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);

    // Later readings follow the new binding only.
    watcher.handlePresenceChanged(presencePath, true);
    EXPECT_EQ(otherSensor->getPresence(), Presence::Present);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest,
       ReplacedBindingKeepsThePresenceOfAPortAnotherObjectIsBoundTo)
{
    const auto otherPortPath = portPathOf("Port_Other_" + suffix);
    auto otherSensor = makeSensor(otherPortPath);
    watcher.registerSensor(otherPortPath, otherSensor);
    const std::string secondPath = presencePath + "_Second";

    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, true, portPath));
    watcher.handleInterfacesAdded(secondPath,
                                  presenceInterfaces(false, true, portPath));
    watcher.handleAssociationsChanged(presencePath, boundTo(otherPortPath));
    EXPECT_EQ(otherSensor->getPresence(), Presence::Absent);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
}

TEST_F(NsmModulePresenceWatcherTest, RemovedBindingMakesPresenceUnknown)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, true, portPath));
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);

    watcher.handleAssociationsChanged(presencePath, {});
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(watcher.boundObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest, OtherAssociationsDoNotBindTheObject)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, true));
    watcher.handleAssociationsChanged(presencePath,
                                      {{"chassis", "all_states", portPath}});
    EXPECT_EQ(watcher.boundObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest, AssociationsOfAnUnknownObjectAreIgnored)
{
    // Every state sensor object of pldmd carries associations.
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);
    watcher.handleAssociationsChanged("/xyz/openbmc_project/state/CX_0_Health",
                                      boundTo(portPath));
    EXPECT_EQ(watcher.knownObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest,
       SensorRegisteredAfterTheObjectGetsItsReading)
{
    const auto latePortPath = portPathOf("Port_Late_" + suffix);
    // pldmd published and bound the object before the port's sensor exists.
    watcher.handleInterfacesAdded(
        presencePath, presenceInterfaces(false, true, latePortPath));
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(watcher.eventsApplied, 0u);

    auto lateSensor = makeSensor(latePortPath);
    EXPECT_EQ(lateSensor->getPresence(), Presence::Unknown);
    watcher.registerSensor(latePortPath, lateSensor);
    EXPECT_EQ(lateSensor->getPresence(), Presence::Absent);
    EXPECT_EQ(watcher.eventsApplied, 1u);
    // The sensor of another port is not touched.
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

// ===========================================================================
// An object first seen through a Presence change: the blocking lookups
// ===========================================================================

TEST_F(NsmModulePresenceWatcherTest,
       PresenceChangeOfAnUnseenObjectLooksItUpOnce)
{
    // The signal says neither the port nor whether the reading is valid:
    // the mapper endpoint and Available are looked up, once.
    utils::MockDbusAsync::propertyMap(
        presencePath, availabilityInterface)["Available"] = true;
    EXPECT_CALL(mockDBus, getAssociatedObjects(presencePath, "associated_port"))
        .Times(1)
        .WillOnce(Return(bound()));
    watcher.handlePresenceChanged(presencePath, true);
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Present);

    commitIdentity();
    watcher.handlePresenceChanged(presencePath, false);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
    // One Present and one Not Present indication.
    EXPECT_EQ(sensor->getGeneration(), 2u);
    EXPECT_FALSE(sensor->baseIntf->present());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "");
    EXPECT_EQ(watcher.eventsReceived, 2u);
    EXPECT_EQ(watcher.eventsApplied, 2u);
}

TEST_F(NsmModulePresenceWatcherTest,
       PresenceChangeOfAnUnseenUnboundObjectWaitsForTheBinding)
{
    utils::MockDbusAsync::propertyMap(
        presencePath, availabilityInterface)["Available"] = true;
    EXPECT_CALL(mockDBus, getAssociatedObjects(presencePath, "associated_port"))
        .Times(1)
        .WillOnce(Return(unbound()));
    watcher.handlePresenceChanged(presencePath, true);
    // Recorded without a port; no retry, no further lookup.
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(watcher.boundObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_EQ(watcher.eventsIgnored, 1u);
    watcher.handlePresenceChanged(presencePath, false);
    watcher.handlePresenceChanged(presencePath, true);

    // pldmd's Associations signal completes the record.
    watcher.handleAssociationsChanged(presencePath, boundTo(portPath));
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Present);
}

TEST_F(NsmModulePresenceWatcherTest,
       PresenceChangeOfAnUnseenObjectWithoutAvailabilityIsNotApplied)
{
    // Available cannot be read: the value is not known to be valid.
    EXPECT_CALL(mockDBus, getAssociatedObjects(presencePath, "associated_port"))
        .WillOnce(Return(bound()));
    watcher.handlePresenceChanged(presencePath, false);
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_EQ(watcher.eventsApplied, 0u);

    // Its signal settles it.
    watcher.handleAvailabilityChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
    EXPECT_EQ(watcher.eventsApplied, 1u);
}

TEST_F(NsmModulePresenceWatcherTest, MapperExceptionLeavesTheObjectUnbound)
{
    utils::MockDbusAsync::propertyMap(
        presencePath, availabilityInterface)["Available"] = true;
    EXPECT_CALL(mockDBus, getAssociatedObjects(presencePath, "associated_port"))
        .WillOnce(Throw(std::runtime_error("no such association")));
    EXPECT_NO_THROW(watcher.handlePresenceChanged(presencePath, true));
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(watcher.boundObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

// ===========================================================================
// A Presence value counts only while the object is Available
// ===========================================================================

TEST_F(NsmModulePresenceWatcherTest,
       ObjectWithoutAValidReadingKeepsTheIdentityUntilItIsAvailable)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(true, true, portPath));
    commitIdentity();

    // The object is published again with Presence false before its first
    // reading.
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, false, portPath));
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    // The Present indication of the first object; losing the reading is
    // not counted.
    EXPECT_EQ(sensor->getGeneration(), 1u);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());

    // The first valid reading says Not Present: Presence does not change,
    // only Available does.
    watcher.handleAvailabilityChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
    EXPECT_EQ(sensor->getGeneration(), 2u);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "");
}

TEST_F(NsmModulePresenceWatcherTest,
       FirstValidPresentReadingIsAppliedOnceTheObjectIsAvailable)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, false, portPath));

    // pldmd sets Presence before Available.
    watcher.handlePresenceChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_FALSE(sensor->isRefreshRequested());
    EXPECT_EQ(watcher.eventsApplied, 0u);

    watcher.handleAvailabilityChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Present);
    EXPECT_TRUE(sensor->isRefreshRequested());
    EXPECT_EQ(watcher.eventsApplied, 1u);
}

TEST_F(NsmModulePresenceWatcherTest, LosingTheReadingMakesPresenceUnknown)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, true, portPath));
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);

    // Plug sensor not enabled, read failure or terminus offline.
    watcher.handleAvailabilityChanged(presencePath, false);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_EQ(sensor->getGeneration(), 1u);

    // The reading is valid again with the value it had.
    watcher.handleAvailabilityChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
}

TEST_F(NsmModulePresenceWatcherTest, AvailabilityOfAnUnknownObjectIsIgnored)
{
    // Every state sensor object of pldmd carries Availability.
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);
    watcher.handleAvailabilityChanged("/xyz/openbmc_project/state/CX_0_Health",
                                      true);
    EXPECT_EQ(watcher.knownObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest,
       InterfacesAddedWithoutTheValuesWaitsForTheirSignals)
{
    // Nothing is read for a value the payload does not carry.
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);
    utils::MockDbusAsync::propertyMap(
        presencePath, presenceStateInterface)["Presence"] = true;
    utils::MockDbusAsync::propertyMap(
        presencePath, availabilityInterface)["Available"] = true;
    watcher.handleInterfacesAdded(
        presencePath, presenceInterfaces(std::nullopt, std::nullopt, portPath));
    EXPECT_EQ(watcher.boundObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_FALSE(sensor->isRefreshRequested());

    watcher.handleAvailabilityChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    watcher.handlePresenceChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Present);
}

// ===========================================================================
// pldmd going away, removal and rename
// ===========================================================================

TEST_F(NsmModulePresenceWatcherTest,
       OwnerLossForgetsEveryObjectAndMakesPresenceUnknown)
{
    const auto otherPortPath = portPathOf("Port_Other_" + suffix);
    auto otherSensor = makeSensor(otherPortPath);
    watcher.registerSensor(otherPortPath, otherSensor);
    const auto expiredPortPath = portPathOf("Port_Expired_" + suffix);
    watcher.registerSensor(expiredPortPath, makeSensor(expiredPortPath));
    const std::string otherPath = presencePath + "_Other";

    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, true, portPath));
    watcher.handleInterfacesAdded(
        otherPath, presenceInterfaces(true, true, otherPortPath));
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
    EXPECT_EQ(otherSensor->getPresence(), Presence::Present);
    EXPECT_EQ(watcher.sensorsByPort.size(), 3u);
    // Support decided: the cage reported empty is on the slow cadence.
    sensor->publishIdentityInterfaces();
    EXPECT_TRUE(sensor->isOnSlowCadence());

    // pldmd stops or crashes: no InterfacesRemoved, its name loses the
    // owner.
    watcher.handleOwnerLost();
    EXPECT_EQ(watcher.knownObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_EQ(otherSensor->getPresence(), Presence::Unknown);
    // The port last reported Not Present is read by the round-robin again.
    EXPECT_FALSE(sensor->isOnSlowCadence());
    EXPECT_EQ(watcher.sensorsByPort.size(), 2u);

    // Nothing of the previous instance is followed any more.
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);
    watcher.handleAvailabilityChanged(presencePath, true);
    watcher.handleAssociationsChanged(presencePath, boundTo(portPath));
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);

    // The next instance announces its objects again.
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, false));
    watcher.handleAssociationsChanged(presencePath, boundTo(portPath));
    watcher.handleAvailabilityChanged(presencePath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);
}

TEST_F(NsmModulePresenceWatcherTest,
       OwnerLossDoesNotDiscardTheResponseOnTheWire)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(true, true, portPath));
    const auto generation = sensor->getGeneration();
    // The sensor issued the read the Present indication forced ...
    sensor->requestGeneration = generation;
    // ... and pldmd leaves the bus while the request is on the wire.
    // Presence unknown is not a lifecycle event of the identity.
    watcher.handleOwnerLost();
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
    EXPECT_EQ(sensor->getGeneration(), generation);

    // The answer is still a valid reading of the port and is committed.
    EXPECT_EQ(deliverIdentity(), NSM_SW_SUCCESS);
    ASSERT_TRUE(sensor->hasIdentityInterfaces());
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_TRUE(sensor->baseIntf->available());
}

TEST_F(NsmModulePresenceWatcherTest,
       InterfacesRemovedDropsTheRecordKeepsIdentity)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(true, true, portPath));
    commitIdentity();

    // Another interface going away does not touch the record.
    watcher.handleInterfacesRemoved(presencePath,
                                    {"xyz.openbmc_project.Other"});
    EXPECT_EQ(watcher.knownObjectCount(), 1u);

    watcher.handleInterfacesRemoved(presencePath, {presenceStateInterface});
    EXPECT_EQ(watcher.knownObjectCount(), 0u);
    EXPECT_EQ(sensor->identityIntf->serialNumber(), "MT2325FT01001");
    EXPECT_TRUE(sensor->baseIntf->present());
    EXPECT_TRUE(sensor->baseIntf->available());
    // No presence object is left for the port.
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest,
       RemovingTheOldNameOfARenamedObjectKeepsThePresence)
{
    const std::string renamedPath = presencePath + "_Renamed";
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(false, true, portPath));
    // pldmd publishes the new name before it removes the old one.
    watcher.handleInterfacesAdded(renamedPath,
                                  presenceInterfaces(false, true, portPath));
    watcher.handleInterfacesRemoved(presencePath, {presenceStateInterface});
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(sensor->getPresence(), Presence::Absent);

    // The renamed object is the one that is followed.
    watcher.handlePresenceChanged(renamedPath, true);
    EXPECT_EQ(sensor->getPresence(), Presence::Present);
}

TEST_F(NsmModulePresenceWatcherTest, RepublishedObjectReplacesItsRecord)
{
    const auto otherPortPath = portPathOf("Port_Other_" + suffix);
    auto otherSensor = makeSensor(otherPortPath);
    watcher.registerSensor(otherPortPath, otherSensor);

    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(true, true, portPath));
    EXPECT_EQ(sensor->getPresence(), Presence::Present);

    // The same path announced again with another binding and reading.
    watcher.handleInterfacesAdded(
        presencePath, presenceInterfaces(false, true, otherPortPath));
    EXPECT_EQ(watcher.knownObjectCount(), 1u);
    EXPECT_EQ(otherSensor->getPresence(), Presence::Absent);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest, UnrelatedInterfacesAreIgnored)
{
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);
    watcher.handleInterfacesAdded(presencePath,
                                  {{"xyz.openbmc_project.Other", {}}});
    watcher.handleInterfacesRemoved(presencePath,
                                    {"xyz.openbmc_project.Other"});
    watcher.handleInterfacesRemoved(presencePath, {presenceStateInterface});
    EXPECT_EQ(watcher.knownObjectCount(), 0u);
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}

TEST_F(NsmModulePresenceWatcherTest, ExpiredSensorIsDropped)
{
    watcher.handleInterfacesAdded(presencePath,
                                  presenceInterfaces(true, true, portPath));
    EXPECT_EQ(watcher.eventsApplied, 1u);

    sensor.reset();
    EXPECT_NO_THROW(watcher.handlePresenceChanged(presencePath, false));
    EXPECT_NO_THROW(watcher.handleAvailabilityChanged(presencePath, false));
    EXPECT_NO_THROW(watcher.handleInterfacesRemoved(presencePath,
                                                    {presenceStateInterface}));
    EXPECT_TRUE(watcher.sensorsByPort.empty());
    EXPECT_EQ(watcher.eventsApplied, 1u);
    EXPECT_EQ(watcher.eventsIgnored, 1u);
}

// ===========================================================================
// Match rules and message parsers
// ===========================================================================

TEST_F(NsmModulePresenceWatcherTest,
       SignalsOfAPresenceObjectReachTheSensorThroughTheBus)
{
    // Everything comes from the signals: no lookup.
    EXPECT_CALL(mockDBus, getAssociatedObjects).Times(0);

    // A connection of its own plays pldmd, so that only the presence object
    // has the watched sender. As in pldmd, the object manager of the state
    // namespace sends the ObjectManager signals.
    auto pldmd = sdbusplus::bus::new_bus();
    try
    {
        pldmd.request_name(NsmModulePresenceWatcher::pldmService);
    }
    catch (const std::exception& e)
    {
        GTEST_SKIP() << "cannot own " << NsmModulePresenceWatcher::pldmService
                     << " on this bus: " << e.what();
    }
    sdbusplus::server::manager_t objectManager(
        pldmd, NsmModulePresenceWatcher::presencePathNamespace);

    // Dispatch what the bus delivers to the watcher until done() holds.
    const auto processUntil = [this](const std::function<bool()>& done) {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::seconds(10);
        while (!done() && std::chrono::steady_clock::now() < deadline)
        {
            bus.process_discard();
            if (!done())
            {
                bus.wait(std::chrono::milliseconds(5));
            }
        }
        return done();
    };
    const auto presenceIs = [this](Presence presence) {
        return [this, presence]() { return sensor->getPresence() == presence; };
    };

    {
        // InterfacesAdded: created as pldmd does, unbound and without a
        // reading.
        PublishedPresenceObject object(pldmd, presencePath, false, false, {});
        pldmd.flush();
        ASSERT_TRUE(
            processUntil([this]() { return watcher.knownObjectCount() == 1; }));
        EXPECT_EQ(watcher.boundObjectCount(), 0u);

        // PropertiesChanged of Association.Definitions: the binding.
        object.associations.associations(boundTo(portPath));
        pldmd.flush();
        ASSERT_TRUE(
            processUntil([this]() { return watcher.boundObjectCount() == 1; }));
        EXPECT_EQ(sensor->getPresence(), Presence::Unknown);

        // PropertiesChanged of PresenceState, then of Availability.
        object.presence.presence(true);
        object.availability.available(true);
        pldmd.flush();
        ASSERT_TRUE(processUntil(presenceIs(Presence::Present)));
        EXPECT_TRUE(sensor->isRefreshRequested());

        object.presence.presence(false);
        pldmd.flush();
        ASSERT_TRUE(processUntil(presenceIs(Presence::Absent)));
    }
    // InterfacesRemoved.
    pldmd.flush();
    ASSERT_TRUE(
        processUntil([this]() { return watcher.knownObjectCount() == 0; }));
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);

    // InterfacesAdded with the binding and a valid reading in the payload.
    PublishedPresenceObject republished(pldmd, presencePath, false, true,
                                        boundTo(portPath));
    pldmd.flush();
    ASSERT_TRUE(processUntil(presenceIs(Presence::Absent)));
    EXPECT_EQ(watcher.boundObjectCount(), 1u);

    // NameOwnerChanged: pldmd leaves the bus without removing the object.
    pldmd.close();
    ASSERT_TRUE(
        processUntil([this]() { return watcher.knownObjectCount() == 0; }));
    EXPECT_EQ(sensor->getPresence(), Presence::Unknown);
}
