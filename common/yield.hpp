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

#include "common/sleep.hpp"

namespace common
{

/** @struct Yield
 *
 * Suspends the current coroutine and resumes it once no event of a higher
 * sd-event priority is pending, letting pending events (D-Bus messages and
 * signals, MCTP responses, timers) run first.
 * e.g. co_await Yield(event);
 *
 * Priority NSM_FEATURE_YIELD_PRIORITY (meson feature-yield-priority, default
 * 1: just below normal). Every other nsmd event source is normal (0), so
 * while creating features nsmd keeps answering D-Bus calls. Trade-off: on a
 * CPU-starved system, polling of devices already created keeps normal events
 * pending and slows feature creation down; 0 restores the old behavior.
 */
#ifndef NSM_FEATURE_YIELD_PRIORITY
#define NSM_FEATURE_YIELD_PRIORITY 1
#endif

struct Yield : Sleep
{
    explicit Yield(const common::Event& event) :
        Sleep(event, 0, NonPriority, int64_t{NSM_FEATURE_YIELD_PRIORITY})
    {}
};

} // namespace common
