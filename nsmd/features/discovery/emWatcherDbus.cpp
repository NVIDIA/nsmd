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

// D-Bus side of coGetManagedObjects; the tests link a mock instead
// (features/test/mockEmWatcherDbus.cpp).

#include "emWatcher.hpp"
#include "emWatcherParse.hpp"
#include "utils.hpp"

#include <systemd/sd-bus.h>

#include <chrono>
#include <cstring>
#include <utility>

namespace nsm::features
{

coGetManagedObjects::coGetManagedObjects(InterfaceFilter filter) :
    filter(std::move(filter))
{}

bool coGetManagedObjects::await_ready() noexcept
{
    return false;
}

bool coGetManagedObjects::await_suspend(std::coroutine_handle<> handle) noexcept
{
    auto& asioConnection = utils::DBusHandler::getAsioConnection();
    try
    {
        auto method = asioConnection->new_method_call(
            EmWatcher::entityManagerService, EmWatcher::inventoryRoot,
            "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
        asioConnection->async_send(method,
                                   [this, handle](boost::system::error_code ec,
                                                  sdbusplus::message_t& reply) {
            // Parsed here, before the coroutine resumes: the snapshot is
            // complete when the awaiting code continues.
            if (ec)
            {
                result.error = ec.value();
                result.errorMessage = ec.message();
                if (const sd_bus_error* error = reply.get_error();
                    error && error->name)
                {
                    result.errorName = error->name;
                    if (error->message)
                    {
                        result.errorMessage = error->message;
                    }
                }
            }
            else
            {
                const auto begin = std::chrono::steady_clock::now();
                readManagedObjects(reply, filter, result);
                result.parseMs =
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - begin)
                        .count();
            }
            handle.resume();
        });
    }
    catch (const std::exception& e)
    {
        result.error = EIO;
        result.errorName = "send";
        result.errorMessage = e.what();
        return false;
    }
    return true;
}

} // namespace nsm::features
