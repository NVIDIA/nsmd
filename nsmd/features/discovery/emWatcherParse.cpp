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

#include "emWatcherParse.hpp"

#include <systemd/sd-bus.h>

#include <cerrno>
#include <cstring>
#include <exception>
#include <string>

namespace nsm::features
{

int readInterfaces(sdbusplus::message_t& msg, std::string_view path,
                   const InterfaceFilter& filter, AddedInterfaces& out)
{
    sd_bus_message* m = msg.get();
    int rc = sd_bus_message_enter_container(m, SD_BUS_TYPE_ARRAY, "{sa{sv}}");
    if (rc < 0)
    {
        return rc;
    }
    while ((rc = sd_bus_message_enter_container(m, SD_BUS_TYPE_DICT_ENTRY,
                                                "sa{sv}")) > 0)
    {
        const char* name = nullptr;
        rc = sd_bus_message_read_basic(m, SD_BUS_TYPE_STRING, &name);
        if (rc < 0)
        {
            return rc;
        }
        std::string iface(name ? name : "");
        if (filter && filter(path, iface))
        {
            CachedProperties properties;
            msg.read(properties);
            out.insert_or_assign(std::move(iface), std::move(properties));
        }
        else
        {
            rc = sd_bus_message_skip(m, "a{sv}");
            if (rc < 0)
            {
                return rc;
            }
        }
        rc = sd_bus_message_exit_container(m);
        if (rc < 0)
        {
            return rc;
        }
    }
    if (rc < 0)
    {
        return rc;
    }
    rc = sd_bus_message_exit_container(m);
    return rc < 0 ? rc : 0;
}

void readManagedObjects(sdbusplus::message_t& reply,
                        const InterfaceFilter& filter, ManagedObjects& result)
{
    auto fail = [&result](int error, std::string name, std::string message) {
        result.error = error;
        result.errorName = std::move(name);
        result.errorMessage = std::move(message);
        result.kept.clear();
    };

    sd_bus_message* m = reply.get();
    try
    {
        int rc = sd_bus_message_enter_container(m, SD_BUS_TYPE_ARRAY,
                                                "{oa{sa{sv}}}");
        if (rc < 0)
        {
            fail(-rc, "decode", std::strerror(-rc));
            return;
        }
        while ((rc = sd_bus_message_enter_container(m, SD_BUS_TYPE_DICT_ENTRY,
                                                    "oa{sa{sv}}")) > 0)
        {
            const char* objectPath = nullptr;
            rc = sd_bus_message_read_basic(m, SD_BUS_TYPE_OBJECT_PATH,
                                           &objectPath);
            if (rc < 0)
            {
                fail(-rc, "decode", std::strerror(-rc));
                return;
            }
            ++result.objects;
            std::string path(objectPath ? objectPath : "");
            AddedInterfaces kept;
            rc = readInterfaces(reply, path, filter, kept);
            if (rc < 0)
            {
                fail(-rc, "decode", std::strerror(-rc));
                return;
            }
            if (!kept.empty())
            {
                result.kept.insert_or_assign(std::move(path), std::move(kept));
            }
            rc = sd_bus_message_exit_container(m);
            if (rc < 0)
            {
                fail(-rc, "decode", std::strerror(-rc));
                return;
            }
        }
        if (rc < 0)
        {
            fail(-rc, "decode", std::strerror(-rc));
            return;
        }
        rc = sd_bus_message_exit_container(m);
        if (rc < 0)
        {
            fail(-rc, "decode", std::strerror(-rc));
        }
    }
    catch (const std::exception& e)
    {
        fail(EBADMSG, "decode", e.what());
    }
}

} // namespace nsm::features
