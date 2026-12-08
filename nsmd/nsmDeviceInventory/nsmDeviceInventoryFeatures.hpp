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
#include "utils.hpp"

#include <string>

/** @file Feature creators defined in nsmDeviceInventory/ */

namespace nsm::features
{

// nsmNetworkAdapter.cpp
requester::Coroutine
    createNetworkAdapterFeature(SensorManager& manager,
                                const DeviceContext& dev,
                                const dbus::PropertyMap& params);

// nsmSwitch.cpp
requester::Coroutine createNVSwitchFeature(SensorManager& manager,
                                           const DeviceContext& dev,
                                           const dbus::PropertyMap& params);
requester::Coroutine
    createNVSwitchAssociationsFeature(SensorManager& manager,
                                      const DeviceContext& dev,
                                      const dbus::PropertyMap& params);
requester::Coroutine
    createNVSwitchAssetFeature(SensorManager& manager, const DeviceContext& dev,
                               const dbus::PropertyMap& params);
requester::Coroutine
    createFabricManagerFeature(SensorManager& manager, const DeviceContext& dev,
                               const dbus::PropertyMap& params);
// nsmPCIeRetimerFabricsDI.cpp
requester::Coroutine
    createPCIeRetimerFabricsFeature(SensorManager& manager,
                                    const DeviceContext& dev,
                                    const dbus::PropertyMap& params);
requester::Coroutine
    createEWTrafficFabricFeature(SensorManager& manager,
                                 const DeviceContext& dev,
                                 const dbus::PropertyMap& params);

// nsmPCIeRetimerSwitchDI.cpp
requester::Coroutine
    createMultiPortPCIeSwitchDeviceFeature(SensorManager& manager,
                                           const DeviceContext& dev,
                                           const dbus::PropertyMap& params);

} // namespace nsm::features
