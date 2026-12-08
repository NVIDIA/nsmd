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

#include "features/feature.hpp"

/** @file Feature creators defined in nsmPort/ */

namespace nsm::features
{

// nsmRetimerPort.cpp
requester::Coroutine
    createMultiPCIeLinkFeature(SensorManager& manager, const DeviceContext& dev,
                               const dbus::PropertyMap& params);

// nsmZone.cpp
requester::Coroutine createFabricsZoneFeature(SensorManager& manager,
                                              const DeviceContext& dev,
                                              const dbus::PropertyMap& params);

// nsmFabric.cpp
/** @brief The fabric fabrics/<FabricName> of type FabricType with its zones
 *  and endpoints, from the EM topology record of the same name (NsmFabric);
 *  adds parent_chassis to each ParentChassisAssociationPaths entry
 */
requester::Coroutine createFabricsFeature(SensorManager& manager,
                                          const DeviceContext& dev,
                                          const dbus::PropertyMap& params);

// nsmEndpoint.cpp
/** @brief One endpoint on fabrics/<FabricName>/Endpoints/<name> per entity,
 *  named after the entity's last component, with entity_link to the entity,
 *  switch to fabrics/<FabricName>/Switches/<SwitchName> and zone to
 *  fabrics/<FabricName>/zones/0. The entities:
 *  accelerator/<ConnectedGpu> when given, then each non-empty
 *  entry of EntityLinkAssociationPaths
 */
requester::Coroutine
    createFabricsEndpointFeature(SensorManager& manager,
                                 const DeviceContext& dev,
                                 const dbus::PropertyMap& params);

// nsmGpuPciePort.cpp
requester::Coroutine createGpuPCIeFeature(SensorManager& manager,
                                          const DeviceContext& dev,
                                          const dbus::PropertyMap& params);
requester::Coroutine
    createGpuPCIePortInfoFeature(SensorManager& manager,
                                 const DeviceContext& dev,
                                 const dbus::PropertyMap& params);

// nsmPCIePort.cpp
/** @brief PCIe port on <ParentObjPath>/Ports/<Name>: Item.Port, Health,
 *  PortState, PortInfo/PortWidth (link speed and width polled), PCIeECC
 *  (error counters polled) and the ParentDeviceAssociationPaths links. An
 *  empty or missing value leaves out only what it feeds: Health -> the
 *  Health interface; LinkState / LinkStatus -> that PortState property (no
 *  PortState when both are empty); PortType / PortProtocol -> that PortInfo
 *  property. An invalid value fails the feature with nothing created
 */
requester::Coroutine createPCIePortFeature(SensorManager& manager,
                                           const DeviceContext& dev,
                                           const dbus::PropertyMap& params);

// nsmPort.cpp
requester::Coroutine createNVLinkFeature(SensorManager& manager,
                                         const DeviceContext& dev,
                                         const dbus::PropertyMap& params);

} // namespace nsm::features
