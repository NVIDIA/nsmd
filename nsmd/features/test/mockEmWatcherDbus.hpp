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

#include <deque>
#include <string>

namespace nsm::features::test
{

/** @brief An error the next mock GetManagedObjects call returns */
struct ManagedObjectsError
{
    int error;
    std::string name;
    std::string message;
};

/** @brief Errors returned by the next mock GetManagedObjects calls, in order;
 *  once empty, calls return the mock D-Bus tree. Tests clear it.
 */
std::deque<ManagedObjectsError>& managedObjectsErrors();

/** @brief Mock GetManagedObjects calls made so far */
unsigned& managedObjectsCalls();

} // namespace nsm::features::test
