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

#include "common/event.hpp"
#include "features/discovery/telemetryDiscovery.hpp"
#include "features/feature.hpp"
#include "features/policy/policyStore.hpp"

#include <coroutine>
#include <functional>
#include <memory>
#include <string>

namespace nsm::features
{

class YieldBudget;

/** @brief Creates device features in readiness rounds
 *
 *  Every readiness event from the EM watcher (TopologyReadiness, after the
 *  snapshot step) asks for a round. Rounds run one at a time in one runner
 *  coroutine; events during a round make one more round. A round loads the
 *  new NSM_Policy records, then creates the devices whose Name was not
 *  handled before: defaults < NSM_Telemetry < matching NSM_Policy entries.
 *  A round reads only the EM cache.
 */
class DeviceCoordinator
{
  public:
    /** @param[in] onDeviceCreated - called after each device's features are
     *  created
     */
    DeviceCoordinator(SensorManager& manager, const common::Event& event,
                      std::function<void()> onDeviceCreated);

    DeviceCoordinator(const DeviceCoordinator&) = delete;
    DeviceCoordinator& operator=(const DeviceCoordinator&) = delete;

  private:
    void onReadiness(const std::string& path);
    requester::Coroutine runRounds();
    requester::Coroutine resolveAndCreate(DiscoveredDevice device,
                                          YieldBudget& budget);

    SensorManager& manager;
    const common::Event& event;
    std::function<void()> onDeviceCreated;

    PolicyStore policy;
    TelemetryDiscovery discovery;

    /** @brief A round was asked for and has not started yet */
    bool runAgain = false;
    /** @brief Rounds started so far */
    unsigned round = 0;
    /** @brief Path of the last TopologyReadiness, for the logs */
    std::string markerPath;
    std::coroutine_handle<> taskHandle;
    std::unique_ptr<EmWatcher::Subscription> readiness;
};

} // namespace nsm::features
