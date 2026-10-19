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

#pragma once

#include "nsmOpticalModuleInventory.hpp"
#include "types.hpp"

#include <sdbusplus/bus/match.hpp>

#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace nsm
{

/** @class NsmModulePresenceWatcher
 *
 *  Forwards the readings of the presence objects pldmd derives from the PLDM
 *  plug sensors (PresenceState under /xyz/openbmc_project/state) to the
 *  module inventory sensor of the bound port. The port is the path of the
 *  object's associated_port entry. A Presence value counts only while
 *  Available of the same object is true; a port without such a reading has
 *  unknown presence and keeps its round-robin reads. pldmd sends no
 *  InterfacesRemoved when it stops, so NameOwnerChanged drops every record.
 */
class NsmModulePresenceWatcher
{
  public:
    using Associations =
        std::vector<std::tuple<std::string, std::string, std::string>>;

    static constexpr auto pldmService = "xyz.openbmc_project.PLDM";
    static constexpr auto presenceStateInterface =
        "xyz.openbmc_project.State.PresenceState";
    static constexpr auto availabilityInterface =
        "xyz.openbmc_project.State.Decorator.Availability";
    static constexpr auto associationInterface =
        "xyz.openbmc_project.Association.Definitions";
    static constexpr auto presencePathNamespace = "/xyz/openbmc_project/state";
    static constexpr auto portAssociation = "associated_port";

    /** @brief Watch the presence objects on the given bus. */
    explicit NsmModulePresenceWatcher(sdbusplus::bus_t& bus);

    /** @brief The daemon's watcher on the default bus. */
    static NsmModulePresenceWatcher& getInstance();

    NsmModulePresenceWatcher(const NsmModulePresenceWatcher&) = delete;
    NsmModulePresenceWatcher&
        operator=(const NsmModulePresenceWatcher&) = delete;

    /** @brief Forward the presence readings of a port to its sensor. */
    void registerSensor(
        const std::string& portObjPath,
        const std::shared_ptr<NsmOpticalModuleInventory>& sensor);

    /** @brief Presence property of a presence object changed. */
    void handlePresenceChanged(const std::string& presenceObjPath,
                               bool present);
    /** @brief Available property of a known presence object changed. */
    void handleAvailabilityChanged(const std::string& presenceObjPath,
                                   bool available);
    /** @brief Associations property of a known presence object changed. */
    void handleAssociationsChanged(const std::string& presenceObjPath,
                                   const Associations& associations);
    /** @brief InterfacesAdded on a pldmd object (creation or rename). */
    void handleInterfacesAdded(const std::string& presenceObjPath,
                               const dbus::InterfaceMap& interfaces);
    /** @brief InterfacesRemoved on a pldmd object (rename). */
    void handleInterfacesRemoved(const std::string& presenceObjPath,
                                 const std::vector<std::string>& interfaces);
    /** @brief pldmd lost its bus name: its objects are gone with it. */
    void handleOwnerLost();

    /** @brief Presence objects with a record. */
    size_t knownObjectCount() const
    {
        return presenceObjects.size();
    }
    /** @brief Presence objects pldmd has bound to a port. */
    size_t boundObjectCount() const;

  private:
    void onPropertiesChanged(sdbusplus::message_t& msg);
    void onInterfacesAdded(sdbusplus::message_t& msg);
    void onInterfacesRemoved(sdbusplus::message_t& msg);
    void onNameOwnerChanged(sdbusplus::message_t& msg);

    // What pldmd last published on a presence object.
    struct PresenceObject
    {
        // Empty until pldmd binds the object to a port.
        std::string port;
        std::optional<bool> present;
        std::optional<bool> available;
    };

    // Blocking lookup of an object first seen through a Presence change.
    PresenceObject lookUp(const std::string& presenceObjPath);
    // The registered sensor of a port, if it still exists.
    std::shared_ptr<NsmOpticalModuleInventory>
        sensorOf(const std::string& portObjPath);
    // Hand the reading of an object to the sensor of its port.
    void applyReading(const std::string& presenceObjPath,
                      const PresenceObject& object);
    // An object left this port.
    void releasePort(const std::string& portObjPath);

    std::unordered_map<std::string, std::weak_ptr<NsmOpticalModuleInventory>>
        sensorsByPort;
    std::unordered_map<std::string, PresenceObject> presenceObjects;

    std::unique_ptr<sdbusplus::bus::match_t> presenceChangedMatch;
    std::unique_ptr<sdbusplus::bus::match_t> availabilityChangedMatch;
    std::unique_ptr<sdbusplus::bus::match_t> associationsChangedMatch;
    std::unique_ptr<sdbusplus::bus::match_t> interfacesAddedMatch;
    std::unique_ptr<sdbusplus::bus::match_t> interfacesRemovedMatch;
    std::unique_ptr<sdbusplus::bus::match_t> nameOwnerChangedMatch;

    // Debug counters (cable flap storms).
    size_t eventsReceived = 0;
    size_t eventsApplied = 0;
    size_t eventsIgnored = 0;
};

} // namespace nsm
