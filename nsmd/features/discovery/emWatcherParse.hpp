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

#include "features/discovery/emWatcher.hpp"

#include <sdbusplus/message.hpp>

#include <string_view>

namespace nsm::features
{

/** @brief Read an a{sa{sv}} (interface -> properties) at the message's
 *  current position
 *
 *  Interfaces the filter rejects are skipped without decoding their values,
 *  so a property type nsmd cannot decode in an unwatched interface does not
 *  fail the read.
 *
 *  @param[in] msg - message positioned at the a{sa{sv}}
 *  @param[in] path - object path, passed to the filter
 *  @param[in] filter - keeps an interface when true
 *  @param[out] out - the kept interfaces, appended
 *  @return 0 on success, a negative errno from sd-bus otherwise. A value of a
 *          kept interface that cannot be decoded throws (sdbusplus).
 */
int readInterfaces(sdbusplus::message_t& msg, std::string_view path,
                   const InterfaceFilter& filter, AddedInterfaces& out);

/** @brief Read a GetManagedObjects reply (a{oa{sa{sv}}}) into result
 *
 *  Sets result.objects and result.kept. On a parse error sets result.error
 *  (EBADMSG for a decode exception), errorName and errorMessage.
 */
void readManagedObjects(sdbusplus::message_t& reply,
                        const InterfaceFilter& filter, ManagedObjects& result);

} // namespace nsm::features
