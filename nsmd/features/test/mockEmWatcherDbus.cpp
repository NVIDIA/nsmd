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

// coGetManagedObjects for the tests: returns the mock D-Bus tree
// synchronously, or the next queued error.

#include "mockEmWatcherDbus.hpp"

#include "features/discovery/emWatcher.hpp"
#include "test/mockDBusHandler.hpp"

#include <type_traits>
#include <utility>

namespace nsm::features
{

namespace test
{

std::deque<ManagedObjectsError>& managedObjectsErrors()
{
    static std::deque<ManagedObjectsError> errors;
    return errors;
}

unsigned& managedObjectsCalls()
{
    static unsigned calls = 0;
    return calls;
}

} // namespace test

coGetManagedObjects::coGetManagedObjects(InterfaceFilter filter) :
    filter(std::move(filter))
{
    ++test::managedObjectsCalls();
    auto& errors = test::managedObjectsErrors();
    if (!errors.empty())
    {
        auto error = std::move(errors.front());
        errors.pop_front();
        result.error = error.error;
        result.errorName = std::move(error.name);
        result.errorMessage = std::move(error.message);
        return;
    }
    for (const auto& [objPath, interfaces] : utils::MockDbusAsync::dbus())
    {
        ++result.objects;
        AddedInterfaces kept;
        for (const auto& [iface, properties] : interfaces)
        {
            if (!this->filter || !this->filter(objPath.str, iface))
            {
                continue;
            }
            auto& out = kept[iface];
            for (const auto& [name, value] : properties)
            {
                out.emplace(name, std::visit([](const auto& v) {
                    return AddedValue(
                        std::in_place_type<std::decay_t<decltype(v)>>, v);
                }, value));
            }
        }
        if (!kept.empty())
        {
            result.kept.emplace(objPath.str, std::move(kept));
        }
    }
}

bool coGetManagedObjects::await_ready() noexcept
{
    return true;
}

bool coGetManagedObjects::await_suspend(
    std::coroutine_handle<> /*handle*/) noexcept
{
    return false;
}

} // namespace nsm::features
