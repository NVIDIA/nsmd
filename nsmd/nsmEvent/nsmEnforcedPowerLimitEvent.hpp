// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

#pragma once

#include "nsmEvent.hpp"
#include "stateChangeLogger.hpp"

#include <memory>
#include <string>

namespace nsm
{

class NsmDevice;
class NsmPersistentPowerLimit;

/**
 * @brief Enforced Power Limit Changed event (NSM Type 3, ID 0x03): puts the
 * GPU Base Power limit the GPU pushes on the base power limit control object
 * (PowerCap) and hands its record over at once (to NST when it is built).
 */
class NsmEnforcedPowerLimitEvent : public NsmEvent, public StateChangeLogger
{
  public:
    NsmEnforcedPowerLimitEvent(
        const std::string& name,
        std::weak_ptr<NsmPersistentPowerLimit> baseLimit);

    int handle(eid_t eid, NsmType type, NsmEventId eventId,
               const nsm_msg* event, size_t eventLen) final;

  private:
    std::weak_ptr<NsmPersistentPowerLimit> baseLimit;
};

/**
 * @brief Registers the Enforced Power Limit Changed event of a GPU on its
 * base power limit control object (createGPUPowerLimit). Enabled by
 * EnforcedPowerLimitEventSupported in the GPU's ProcessorAttributes, as
 * CPEREventSupported enables the CPER event.
 *
 * @param nsmDevice The GPU
 * @param name Name of the GPU's processor configuration
 * @return true when registered; false when the GPU has no base power limit
 * control object (GPUBasePowerLimitSupported), nothing is registered then
 */
bool createNsmEnforcedPowerLimitEvent(
    const std::shared_ptr<NsmDevice>& nsmDevice, const std::string& name);

} // namespace nsm
