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

#include "nsmModulePresenceWatcher.hpp"

#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <exception>
#include <utility>

namespace nsm
{

namespace
{

// The value of a bool property in an InterfacesAdded payload, if it is there.
std::optional<bool> boolProperty(const dbus::InterfaceMap& interfaces,
                                 const char* interface, const char* property)
{
    auto properties = interfaces.find(interface);
    if (properties == interfaces.end())
    {
        return std::nullopt;
    }
    auto value = properties->second.find(property);
    if (value == properties->second.end())
    {
        return std::nullopt;
    }
    if (const bool* flag = std::get_if<bool>(&value->second))
    {
        return *flag;
    }
    return std::nullopt;
}

// The port a presence object is bound to: the path of its associated_port
// entry, empty while pldmd has not bound the object. One port per presence
// object: of several associated_port entries the first is followed, and the
// sensors of the other ports keep their round-robin reads.
std::string portOf(const NsmModulePresenceWatcher::Associations& associations)
{
    const auto binding = std::ranges::find(
        associations, NsmModulePresenceWatcher::portAssociation,
        [](const auto& association) -> const std::string& {
        return std::get<0>(association);
    });
    return binding == associations.end() ? std::string{}
                                         : std::get<2>(*binding);
}

std::string portOf(const dbus::InterfaceMap& interfaces)
{
    auto properties =
        interfaces.find(NsmModulePresenceWatcher::associationInterface);
    if (properties == interfaces.end())
    {
        return {};
    }
    auto value = properties->second.find("Associations");
    if (value == properties->second.end())
    {
        return {};
    }
    const auto* associations =
        std::get_if<NsmModulePresenceWatcher::Associations>(&value->second);
    return associations == nullptr ? std::string{} : portOf(*associations);
}

std::optional<bool> readBoolProperty(const std::string& objPath,
                                     const char* interface,
                                     const char* property)
{
    try
    {
        return utils::DBusHandler().getDbusProperty<bool>(objPath.c_str(),
                                                          property, interface);
    }
    catch (const std::exception& e)
    {
        lg2::debug(
            "NsmModulePresenceWatcher: cannot read {PROPERTY} of {PATH}: {ERROR}",
            "PROPERTY", property, "PATH", objPath, "ERROR", e.what());
        return std::nullopt;
    }
}

} // namespace

NsmModulePresenceWatcher& NsmModulePresenceWatcher::getInstance()
{
    static NsmModulePresenceWatcher instance(utils::DBusHandler::getBus());
    return instance;
}

NsmModulePresenceWatcher::NsmModulePresenceWatcher(sdbusplus::bus_t& bus)
{
    using namespace sdbusplus::bus::match::rules;

    // type='signal',sender='xyz.openbmc_project.PLDM',
    // interface='org.freedesktop.DBus.Properties',member='PropertiesChanged',
    // path_namespace='/xyz/openbmc_project/state',arg0=<interface>, once for
    // each of PresenceState (the value), State.Decorator.Availability
    // (whether the value is backed by a valid reading) and
    // Association.Definitions (the port binding).
    const auto propertiesChanged = [](const char* changedInterface) {
        return type::signal() + sender(pldmService) +
               interface("org.freedesktop.DBus.Properties") +
               member("PropertiesChanged") +
               path_namespace(presencePathNamespace) +
               argN(0, changedInterface);
    };
    const auto onChanged = [this](sdbusplus::message_t& msg) {
        onPropertiesChanged(msg);
    };
    presenceChangedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus, propertiesChanged(presenceStateInterface), onChanged);
    availabilityChangedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus, propertiesChanged(availabilityInterface), onChanged);
    associationsChangedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus, propertiesChanged(associationInterface), onChanged);

    // The added/removed object path is arg0 of the ObjectManager signals.
    const std::string presencePathPrefix = std::string(presencePathNamespace) +
                                           "/";
    interfacesAddedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus,
        interfacesAdded() + sender(pldmService) +
            argNpath(0, presencePathPrefix),
        [this](sdbusplus::message_t& msg) { onInterfacesAdded(msg); });
    interfacesRemovedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus,
        interfacesRemoved() + sender(pldmService) +
            argNpath(0, presencePathPrefix),
        [this](sdbusplus::message_t& msg) { onInterfacesRemoved(msg); });

    // pldmd stops without InterfacesRemoved; the bus tells that it is gone.
    nameOwnerChangedMatch = std::make_unique<sdbusplus::bus::match_t>(
        bus, nameOwnerChanged(pldmService),
        [this](sdbusplus::message_t& msg) { onNameOwnerChanged(msg); });
}

void NsmModulePresenceWatcher::registerSensor(
    const std::string& portObjPath,
    const std::shared_ptr<NsmOpticalModuleInventory>& sensor)
{
    sensorsByPort[portObjPath] = sensor;
    lg2::debug(
        "NsmModulePresenceWatcher: watching presence objects bound to {PORT}",
        "PORT", portObjPath);
    // pldmd may have published and bound the object of this port before
    // the sensor existed.
    for (const auto& [presenceObjPath, object] : presenceObjects)
    {
        if (object.port == portObjPath)
        {
            applyReading(presenceObjPath, object);
        }
    }
}

size_t NsmModulePresenceWatcher::boundObjectCount() const
{
    return static_cast<size_t>(
        std::ranges::count_if(presenceObjects, [](const auto& entry) {
        return !entry.second.port.empty();
    }));
}

void NsmModulePresenceWatcher::onPropertiesChanged(sdbusplus::message_t& msg)
{
    std::string interface;
    dbus::PropertyMap changed;
    // Every match callback catches: an exception leaving it would terminate
    // the event loop, and a malformed signal is only worth a debug line.
    try
    {
        msg.read(interface, changed);
    }
    catch (const std::exception& e)
    {
        lg2::debug(
            "NsmModulePresenceWatcher: cannot read PropertiesChanged from {PATH}: {ERROR}",
            "PATH", msg.get_path(), "ERROR", e.what());
        return;
    }
    if (interface == presenceStateInterface)
    {
        auto value = changed.find("Presence");
        if (value == changed.end())
        {
            return;
        }
        if (const bool* present = std::get_if<bool>(&value->second))
        {
            handlePresenceChanged(msg.get_path(), *present);
        }
    }
    else if (interface == availabilityInterface)
    {
        auto value = changed.find("Available");
        if (value == changed.end())
        {
            return;
        }
        if (const bool* available = std::get_if<bool>(&value->second))
        {
            handleAvailabilityChanged(msg.get_path(), *available);
        }
    }
    else if (interface == associationInterface)
    {
        auto value = changed.find("Associations");
        if (value == changed.end())
        {
            return;
        }
        if (const auto* associations =
                std::get_if<Associations>(&value->second))
        {
            handleAssociationsChanged(msg.get_path(), *associations);
        }
    }
}

void NsmModulePresenceWatcher::onInterfacesAdded(sdbusplus::message_t& msg)
{
    sdbusplus::object_path objPath;
    dbus::InterfaceMap interfaces;
    try
    {
        msg.read(objPath, interfaces);
    }
    catch (const std::exception& e)
    {
        lg2::debug(
            "NsmModulePresenceWatcher: cannot read InterfacesAdded: {ERROR}",
            "ERROR", e.what());
        return;
    }
    handleInterfacesAdded(objPath.str, interfaces);
}

void NsmModulePresenceWatcher::onInterfacesRemoved(sdbusplus::message_t& msg)
{
    sdbusplus::object_path objPath;
    std::vector<std::string> interfaces;
    try
    {
        msg.read(objPath, interfaces);
    }
    catch (const std::exception& e)
    {
        lg2::debug(
            "NsmModulePresenceWatcher: cannot read InterfacesRemoved: {ERROR}",
            "ERROR", e.what());
        return;
    }
    handleInterfacesRemoved(objPath.str, interfaces);
}

void NsmModulePresenceWatcher::onNameOwnerChanged(sdbusplus::message_t& msg)
{
    std::string name;
    std::string oldOwner;
    std::string newOwner;
    try
    {
        msg.read(name, oldOwner, newOwner);
    }
    catch (const std::exception& e)
    {
        lg2::debug(
            "NsmModulePresenceWatcher: cannot read NameOwnerChanged: {ERROR}",
            "ERROR", e.what());
        return;
    }
    // The objects of the previous owner are gone with it, whether or not
    // another owner took the name over.
    if (name == pldmService && !oldOwner.empty())
    {
        handleOwnerLost();
    }
}

void NsmModulePresenceWatcher::handlePresenceChanged(
    const std::string& presenceObjPath, bool present)
{
    ++eventsReceived;

    auto known = presenceObjects.find(presenceObjPath);
    if (known == presenceObjects.end())
    {
        // pldmd published this object before nsmd watched it, so no
        // InterfacesAdded told its port and whether its reading is valid.
        known = presenceObjects
                    .emplace(presenceObjPath, lookUp(presenceObjPath))
                    .first;
    }
    auto& object = known->second;
    object.present = present;

    if (sensorOf(object.port) == nullptr)
    {
        ++eventsIgnored;
        lg2::debug(
            "NsmModulePresenceWatcher: presence event for {PATH} not forwarded, no watched port (received {RX}, applied {APPLIED}, ignored {IGNORED})",
            "PATH", presenceObjPath, "RX", eventsReceived, "APPLIED",
            eventsApplied, "IGNORED", eventsIgnored);
        return;
    }
    applyReading(presenceObjPath, object);
}

void NsmModulePresenceWatcher::handleAvailabilityChanged(
    const std::string& presenceObjPath, bool available)
{
    // Every state sensor object of pldmd carries Availability. Only an
    // object already known through its PresenceState interface is followed;
    // nothing is looked up from this signal.
    auto known = presenceObjects.find(presenceObjPath);
    if (known == presenceObjects.end())
    {
        return;
    }
    known->second.available = available;
    applyReading(presenceObjPath, known->second);
}

void NsmModulePresenceWatcher::handleAssociationsChanged(
    const std::string& presenceObjPath, const Associations& associations)
{
    // As for Availability: only known presence objects are followed.
    auto known = presenceObjects.find(presenceObjPath);
    if (known == presenceObjects.end())
    {
        return;
    }
    auto& object = known->second;
    auto port = portOf(associations);
    if (port == object.port)
    {
        return;
    }
    const auto previousPort = std::exchange(object.port, std::move(port));
    if (object.port.empty())
    {
        lg2::info(
            "NsmModulePresenceWatcher: presence object {PATH} is no longer bound to {PORT}",
            "PATH", presenceObjPath, "PORT", previousPort);
    }
    else
    {
        lg2::info(
            "NsmModulePresenceWatcher: presence object {PATH} bound to {PORT}",
            "PATH", presenceObjPath, "PORT", object.port);
    }
    releasePort(previousPort);
    applyReading(presenceObjPath, object);
}

void NsmModulePresenceWatcher::handleInterfacesAdded(
    const std::string& presenceObjPath, const dbus::InterfaceMap& interfaces)
{
    if (!interfaces.contains(presenceStateInterface))
    {
        return;
    }

    // The payload is all that is known of a created, renamed or
    // re-published object; a value it does not carry waits for its signal.
    auto& object = presenceObjects[presenceObjPath];
    const auto previousPort = std::exchange(object.port, portOf(interfaces));
    object.present = boolProperty(interfaces, presenceStateInterface,
                                  "Presence");
    object.available = boolProperty(interfaces, availabilityInterface,
                                    "Available");
    if (!object.port.empty())
    {
        lg2::info(
            "NsmModulePresenceWatcher: presence object {PATH} bound to {PORT}",
            "PATH", presenceObjPath, "PORT", object.port);
    }
    if (previousPort != object.port)
    {
        releasePort(previousPort);
    }
    applyReading(presenceObjPath, object);
}

void NsmModulePresenceWatcher::handleInterfacesRemoved(
    const std::string& presenceObjPath,
    const std::vector<std::string>& interfaces)
{
    const bool presenceRemoved = std::ranges::find(interfaces,
                                                   presenceStateInterface) !=
                                 interfaces.end();
    if (!presenceRemoved)
    {
        return;
    }
    auto known = presenceObjects.find(presenceObjPath);
    if (known == presenceObjects.end())
    {
        return;
    }
    const auto port = std::move(known->second.port);
    presenceObjects.erase(known);
    lg2::debug("NsmModulePresenceWatcher: presence object {PATH} removed",
               "PATH", presenceObjPath);
    // A rename publishes the new object before it removes the old one, so
    // the port keeps its reading then.
    releasePort(port);
}

void NsmModulePresenceWatcher::handleOwnerLost()
{
    lg2::info(
        "NsmModulePresenceWatcher: {SERVICE} left the bus; {COUNT} presence objects forgotten, the round-robin reads take over",
        "SERVICE", pldmService, "COUNT", presenceObjects.size());
    presenceObjects.clear();
    for (auto registered = sensorsByPort.begin();
         registered != sensorsByPort.end();)
    {
        auto sensor = registered->second.lock();
        if (!sensor)
        {
            registered = sensorsByPort.erase(registered);
            continue;
        }
        sensor->onPresenceUnknown();
        ++registered;
    }
}

NsmModulePresenceWatcher::PresenceObject
    NsmModulePresenceWatcher::lookUp(const std::string& presenceObjPath)
{
    PresenceObject object;
    try
    {
        auto response = utils::DBusHandler().getAssociatedObjects(
            presenceObjPath, portAssociation);
        const auto& endpoints = std::get<std::vector<std::string>>(response);
        if (!endpoints.empty())
        {
            object.port = endpoints.front();
            lg2::info(
                "NsmModulePresenceWatcher: presence object {PATH} bound to {PORT}",
                "PATH", presenceObjPath, "PORT", object.port);
        }
    }
    catch (const std::exception& e)
    {
        // Not bound yet: the port follows with pldmd's Associations signal.
        lg2::debug(
            "NsmModulePresenceWatcher: {PATH}/{ASSOC} not resolvable: {ERROR}",
            "PATH", presenceObjPath, "ASSOC", portAssociation, "ERROR",
            e.what());
    }
    object.available = readBoolProperty(presenceObjPath, availabilityInterface,
                                        "Available");
    return object;
}

std::shared_ptr<NsmOpticalModuleInventory>
    NsmModulePresenceWatcher::sensorOf(const std::string& portObjPath)
{
    auto registered = sensorsByPort.find(portObjPath);
    if (registered == sensorsByPort.end())
    {
        return nullptr;
    }
    auto sensor = registered->second.lock();
    if (!sensor)
    {
        sensorsByPort.erase(registered);
    }
    return sensor;
}

void NsmModulePresenceWatcher::applyReading(const std::string& presenceObjPath,
                                            const PresenceObject& object)
{
    auto sensor = sensorOf(object.port);
    if (!sensor)
    {
        return;
    }
    if (!object.available.value_or(false) || !object.present.has_value())
    {
        lg2::debug(
            "NsmModulePresenceWatcher: {PATH} holds no valid reading -> {PORT} presence unknown",
            "PATH", presenceObjPath, "PORT", object.port);
        sensor->onPresenceUnknown();
        return;
    }
    ++eventsApplied;
    lg2::debug("NsmModulePresenceWatcher: {PATH} Presence={PRESENT} -> {PORT}",
               "PATH", presenceObjPath, "PRESENT", *object.present, "PORT",
               object.port);
    sensor->onPresenceChanged(*object.present);
}

void NsmModulePresenceWatcher::releasePort(const std::string& portObjPath)
{
    const auto boundToPort = [&portObjPath](const auto& entry) {
        return entry.second.port == portObjPath;
    };
    if (portObjPath.empty() ||
        std::ranges::any_of(presenceObjects, boundToPort))
    {
        return;
    }
    if (auto sensor = sensorOf(portObjPath))
    {
        sensor->onPresenceUnknown();
    }
}

} // namespace nsm
