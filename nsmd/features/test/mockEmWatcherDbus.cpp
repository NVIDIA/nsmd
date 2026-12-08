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

// coGetAllCached for the tests: reads the mock D-Bus data synchronously.

#include "features/discovery/emWatcher.hpp"
#include "test/mockDBusHandler.hpp"

#include <phosphor-logging/lg2.hpp>

#include <type_traits>

namespace nsm::features
{

coGetAllCached::coGetAllCached(const std::string& service,
                               const std::string& objectPath,
                               const std::string& interface) :
    CachedProperties(), service(service), objectPath(objectPath),
    interface(interface)
{
    const auto* properties =
        utils::MockDbusAsync::findPropertyMap(objectPath, interface);
    if (!properties)
    {
        lg2::error("Property map not found in mock data: {PATH}:{IFACE}",
                   "PATH", objectPath, "IFACE", interface);
        return;
    }
    for (const auto& [name, value] : *properties)
    {
        emplace(name, std::visit([](const auto& v) {
            return AddedValue(std::in_place_type<std::decay_t<decltype(v)>>,
                              v);
        }, value));
    }
    success = true;
}

bool coGetAllCached::await_ready() noexcept
{
    return true;
}

bool coGetAllCached::await_suspend(std::coroutine_handle<> /*handle*/) noexcept
{
    return false;
}

} // namespace nsm::features
