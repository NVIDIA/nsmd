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

// D-Bus side of coGetAllCached; the tests link a mock instead
// (features/test/mockEmWatcherDbus.cpp).

#include "emWatcher.hpp"

#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>

namespace nsm::features
{

coGetAllCached::coGetAllCached(const std::string& service,
                               const std::string& objectPath,
                               const std::string& interface) :
    CachedProperties(), service(service), objectPath(objectPath),
    interface(interface)
{}

bool coGetAllCached::await_ready() noexcept
{
    return false;
}

bool coGetAllCached::await_suspend(std::coroutine_handle<> handle) noexcept
{
    auto& asioConnection = utils::DBusHandler::getAsioConnection();
    asioConnection->async_method_call(
        [resumeHandle = handle, this](boost::system::error_code ec,
                                      const CachedProperties& value) {
        success = !ec;
        if (ec)
        {
            lg2::error(
                "coGetAllCached: GetAll {IFACE} on {OBJECT_PATH} failed: {ERROR}",
                "IFACE", interface, "OBJECT_PATH", objectPath, "ERROR",
                ec.message());
        }
        else
        {
            static_cast<CachedProperties&>(*this) = value;
        }
        resumeHandle();
    },
        service.c_str(), objectPath.c_str(), "org.freedesktop.DBus.Properties",
        "GetAll", interface.c_str());
    return true;
}

} // namespace nsm::features
