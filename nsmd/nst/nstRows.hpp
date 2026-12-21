/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION &
 * AFFILIATES. All rights reserved. SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "nsmCommon/sharedMemCommon.hpp"
#include "nsmDevice.hpp"

#include <nst/definitions.hpp>

#include <span>
#include <string>

/**
 * NST catalog rows of the GPU values that are not numeric sensors (those
 * are named by definitionFor, nstDefinitions.hpp). A value object of such a
 * value hands its record to nvidia-tal keyed on a D-Bus interface and
 * property; a table here names the catalog row of that interface and
 * property, and the function that creates the object binds the table to the
 * object path and the device (bindGpuRows). The value classes are not
 * changed and hold no device. The record is the one shared memory gets,
 * in the unit of its D-Bus property; no record is made for the stream.
 *
 * Adding a value: one line in the table of its object, or a new table and
 * one bindGpuRows call at the end of the function that creates the object.
 * The names on the right are the catalog's generated constants: a name the
 * catalog does not define does not build.
 *
 * Needs a build with NST and shared memory (ENABLE_NST, NVIDIA_SHMEM).
 */
namespace nsm::nst
{

using Row = nsm_shmem_utils::NstRow;

/** Bind a table of GPU rows to an object of a device; no-op for a device
 *  that is not a GPU. identitySuffix names a part of the GPU that is a
 *  device of its own in the stream (a port): "_" and the port name. */
inline void bindGpuRows(const std::string& objPath, NsmDevice& device,
                        std::span<const Row> rows,
                        std::string_view identitySuffix = {})
{
    if (device.getDeviceType() == NSM_DEV_ID_GPU)
    {
        nsm_shmem_utils::SharedMemoryManager::bindNstRows(objPath, &device,
                                                          rows, identitySuffix);
    }
}

} // namespace nsm::nst
