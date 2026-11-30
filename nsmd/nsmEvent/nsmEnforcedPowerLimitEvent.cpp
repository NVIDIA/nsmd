// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

#include "nsmEnforcedPowerLimitEvent.hpp"

#include "platform-environmental.h"

#include "nsmDevice.hpp"
#include "nsmPowerLimit.hpp"

#ifdef NVIDIA_SHMEM
#include "sharedMemCommon.hpp"
#endif

#include <phosphor-logging/lg2.hpp>

#include <array>
#include <utility>

namespace nsm
{

NsmEnforcedPowerLimitEvent::NsmEnforcedPowerLimitEvent(
    const std::string& name, std::weak_ptr<NsmPersistentPowerLimit> baseLimit) :
    NsmEvent(name, "NSM_Event_Enforced_Power_Limit_Changed"),
    baseLimit(std::move(baseLimit))
{}

int NsmEnforcedPowerLimitEvent::handle(eid_t eid, NsmType /*type*/,
                                       NsmEventId /*eventId*/,
                                       const nsm_msg* event, size_t eventLen)
{
    uint16_t eventState = 0;
    uint16_t count = 0;
    std::array<nsm_enforced_power_limit_record,
               NSM_ENFORCED_POWER_LIMIT_CHANGED_MAX_RECORDS>
        records{};
    auto rc = decode_nsm_enforced_power_limit_changed_event(
        event, eventLen, &eventState, records.data(), records.size(), &count);
    if (rc != NSM_SW_SUCCESS)
    {
        if (shouldLog("EnforcedPowerLimitChanged decode " + getName(),
                      nsm_sw_codes(rc)))
        {
            lg2::error(
                "Enforced Power Limit Changed event from EID {EID} not decoded, rc={RC}",
                "EID", eid, "RC", rc);
        }
        return rc;
    }

    // The latest valid GPU Base Power record wins
    const nsm_enforced_power_limit_record* basePower = nullptr;
    for (size_t i = 0; i < count; ++i)
    {
        const auto& record = records[i];
        if (record.tag != NSM_ENFORCED_POWER_LIMIT_TAG_GPU_BASE_POWER ||
            !record.valid)
        {
            lg2::debug(
                "Enforced Power Limit Changed record skipped, EID {EID} tag {TAG} valid {VALID}",
                "EID", eid, "TAG", record.tag, "VALID", record.valid);
            continue;
        }
        basePower = &record;
    }
    if (basePower == nullptr)
    {
        return NSM_SW_SUCCESS;
    }

    auto limit = baseLimit.lock();
    if (!limit)
    {
        lg2::debug(
            "Enforced Power Limit Changed from EID {EID}: no base power limit object",
            "EID", eid);
        return NSM_SW_SUCCESS;
    }

    limit->onEnforcedLimitEvent(basePower->limit_mw);
    lg2::debug("GPU base power limit {MW} mW enforced, pushed by EID {EID}",
               "MW", basePower->limit_mw, "EID", eid);

#ifdef NVIDIA_SHMEM
    // Hand the record over now instead of at the next poll flush
    nsm_shmem_utils::SharedMemoryManager::updateAggregateTelemetryOnTAL();
#endif
    return NSM_SW_SUCCESS;
}

bool createNsmEnforcedPowerLimitEvent(
    const std::shared_ptr<NsmDevice>& nsmDevice, const std::string& name)
{
    // The GPU's base power limit control object, created before this from
    // GPUBasePowerLimitSupported; the copy limits are skipped
    std::shared_ptr<NsmPersistentPowerLimit> baseLimit;
    for (const auto& object : nsmDevice->deviceSensors)
    {
        auto limit = std::dynamic_pointer_cast<NsmPersistentPowerLimit>(object);
        if (limit && limit->getType() == "NSM_GPU_BASE_POWER_LIMIT")
        {
            baseLimit = std::move(limit);
            break;
        }
    }
    if (!baseLimit)
    {
        lg2::error(
            "Enforced Power Limit Changed Event not created, no GPU base power limit (GPUBasePowerLimitSupported) : Name={NAME}",
            "NAME", name);
        return false;
    }

    nsmDevice->addDeviceEvent(
        std::make_shared<NsmEnforcedPowerLimitEvent>(
            name + "_EnforcedPowerLimitChanged", baseLimit),
        NSM_TYPE_PLATFORM_ENVIRONMENTAL,
        NSM_ENFORCED_POWER_LIMIT_CHANGED_EVENT);
    lg2::info("Created NSM Enforced Power Limit Changed Event : Name={NAME}",
              "NAME", name);
    return true;
}

} // namespace nsm
