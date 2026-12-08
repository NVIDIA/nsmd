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

#include "common/coroutine.hpp"
#include "common/coroutineSemaphore.hpp"
#include "nsmEndpoint.hpp"
#include "nsmZone.hpp"
#include "utils.hpp"

#include <xyz/openbmc_project/Inventory/Item/Fabric/server.hpp>

#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace nsm
{

using FabricItemIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Inventory::Item::server::Fabric>;

/** @brief One fabric (fabrics/<name>) with its zones and endpoints, from the
 *  EM topology record of the same name; one object per fabric name.
 *
 *  The first getOrCreate() loads the record's zones and creates the fabric,
 *  zones/<N> per Zones<N> element and Endpoints/<name> per zone endpoint, with
 *  entity_link to its entity, zone to every zone that lists it, and switch
 *  and connected_port to the peers in the record's entry of the same name.
 *  Callers that come while it loads wait for it. A fabric with no topology
 *  record gets no object. The load runs once: a fabric, zone or endpoint that
 *  cannot be created is logged and skipped. The registry owns the objects for
 *  the life of nsmd.
 */
class NsmFabric
{
  public:
    NsmFabric(const NsmFabric&) = delete;
    NsmFabric& operator=(const NsmFabric&) = delete;

    /** @brief The fabric name, loaded; fabricType is an
     *  Inventory.Item.Fabric FabricType string
     */
    static requester::Coroutine getOrCreate(const std::string& name,
                                            const std::string& fabricType,
                                            std::shared_ptr<NsmFabric>& fabric);

    /** @brief Drop every fabric (tests) */
    static void reset();

    /** @brief Add fabric associations not set yet */
    void addAssociations(const std::vector<utils::Association>& associations);

    /** @brief Whether the fabric object exists (a topology record was found)
     */
    bool created() const
    {
        return fabricIntf != nullptr;
    }

    /** @brief Endpoint of entity (absolute path), nullptr if none */
    std::shared_ptr<NsmEndpoint> endpoint(const std::string& entity) const;

  private:
    explicit NsmFabric(const std::string& name);

    /** @brief The registry entry of name, created without D-Bus objects */
    static std::shared_ptr<NsmFabric>& entry(const std::string& name);

    requester::Coroutine load(const std::string& fabricType);

    /** @brief Add the switches and switch ports of the endpoint's entry */
    requester::Coroutine addSwitchLinks(const std::string& endpointName,
                                        std::vector<utils::Association>& links);

    std::string name;
    std::string objPath;
    std::unique_ptr<FabricItemIntf> fabricIntf = nullptr;
    std::unique_ptr<AssociationDefIntf> associationDefIntf = nullptr;
    std::vector<std::tuple<std::string, std::string, std::string>> associations;
    std::vector<std::shared_ptr<NsmZone>> zones;
    // Endpoints by entity path
    std::map<std::string, std::shared_ptr<NsmEndpoint>> endpoints;
    common::CoroutineSemaphore loadSemaphore;
    bool ready = false;
};

} // namespace nsm
