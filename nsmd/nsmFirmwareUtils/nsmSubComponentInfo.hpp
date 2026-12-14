// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

#pragma once

#include "firmware-utils.h"

#include "nsmDevice.hpp"
#include "nsmObject.hpp"
#include "utils.hpp"

#include <com/nvidia/Software/SubComponents/server.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace nsm
{

/** @brief com.nvidia.Software.SubComponents on the firmware inventory
 *  object of the component, /xyz/openbmc_project/software/<ComponentName>.
 *  Other daemons, and other nsmd objects, implement further interfaces on
 *  that path, so only this interface is announced and withdrawn
 *  (InterfacesAdded and InterfacesRemoved for the interface, never for
 *  the object).
 */
using SubComponentsObject = sdbusplus::server::object_t<
    sdbusplus::server::com::nvidia::software::SubComponents>;

/**
 * @brief In-service software update (ISSU) subcomponent inventory of one
 * firmware component.
 *
 * A static sensor: the static poll runs NSM Type 6 command 0xA (Query ISSU
 * Subcomponent Information v1) as a paginated query at discovery and again
 * after every online transition, and publishes the validated inventory as
 * com.nvidia.Software.SubComponents on the firmware inventory object path
 * of the component. An empty inventory (Subcomponent Count 0) is
 * published as an empty array, so that a client reading the property
 * tells "valid and empty" from "unavailable". A query that fails or is
 * invalid keeps the object in the static queue, which retries it on a
 * later pass; meanwhile the last valid inventory, if any, stays
 * published. The interface is removed when the device does not support
 * the command or reports duplicate identifier/index pairs. It stays when
 * the endpoint goes offline, as the RoT state objects keep their values,
 * and is replaced by the query after the online transition.
 */
class NsmSubComponentInfo :
    public NsmObject,
    public std::enable_shared_from_this<NsmSubComponentInfo>
{
  public:
    /** @brief Parent firmware component tuple of the query request */
    struct ParentComponent
    {
        uint16_t classification;
        uint16_t identifier;
        uint8_t index;
    };

    /** @brief One validated subcomponent group */
    struct SubComponentRecord
    {
        uint16_t identifier;
        uint8_t index;
        bool issuCapable;
        uint8_t compatibilityVersion;
        std::vector<uint8_t> digest;
    };

    /** @brief Outcome of one complete paginated query. Valid and Empty
     *  (Subcomponent Count 0) are published, Unsupported and Duplicate
     *  remove the interface, Invalid keeps the last valid inventory.
     *  CommandsUnknown: the supported commands of the device are not
     *  known yet, nothing was sent. */
    enum class QueryResult
    {
        Valid,
        Empty,
        Unsupported,
        Duplicate,
        Invalid,
        CommandsUnknown,
    };

    NsmSubComponentInfo(const std::string& name, const std::string& type,
                        std::shared_ptr<NsmDevice> device,
                        const ParentComponent& parent,
                        const std::string& componentName);

    /** @brief Static poll entry: runs the query and publishes or removes
     *  the interface.
     *
     *  @return NSM_SW_SUCCESS for a complete answer (valid, empty,
     *  unsupported or duplicate), which takes the object off the static
     *  queue; an error for a failed or invalid query, one that the
     *  endpoint going offline interrupted, or one that waits for the
     *  supported commands of the device, which keeps it queued for a
     *  later pass. */
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;

    /** @brief Due at once when the device is online and has gone offline
     *  since the last query started; otherwise paced by the refresh limit
     *  like any other sensor. */
    bool needsUpdate(const uint64_t& currentTimestampInUsec) const override;

    /** @brief Re-queries when the device returns online: queues this
     *  object for the static poll again, which runs it once the device is
     *  active. NsmDevice::setOnline() calls this hook before the device is
     *  marked active, when a request would still be refused. */
    void onDeviceOnline() override;

    const std::string& getObjectPath() const
    {
        return objectPath;
    }

    const ParentComponent& getParent() const
    {
        return parent;
    }

    const std::string& getComponentName() const
    {
        return componentName;
    }

    /** @brief True while the D-Bus interface exists, which includes a
     *  valid empty inventory. */
    bool isPublished() const
    {
        return dbusObject != nullptr;
    }

  private:
    /** @brief Loops over the pages, assembles and validates the
     *  inventory. Stops with an invalid result once the endpoint went
     *  offline (the offline count of the device is no longer the given
     *  one). */
    requester::Coroutine
        querySubComponents(std::shared_ptr<NsmDevice> nsmDevice,
                           size_t offlineCount, QueryResult& result,
                           std::vector<SubComponentRecord>& records,
                           uint16_t& duplicateIdentifier);

    /** @brief Sends one request with the given token and decodes the page.
     *  Returns NSM_SW_SUCCESS with cc set, or an NSM error code when there
     *  is no usable reply. */
    requester::Coroutine queryPage(std::shared_ptr<NsmDevice> nsmDevice,
                                   uint32_t sequenceToken, uint8_t& cc,
                                   nsm_issu_subcomponent_info_page& page);

    /** @brief Adds the interface to the firmware inventory object path
     *  or updates its property in place; an empty inventory is published
     *  as an empty array. */
    void publishSubComponents(const std::vector<SubComponentRecord>& records);
    /** @brief Withdraws the interface: InterfacesRemoved names this
     *  interface only, whatever else is implemented on the path. */
    void removeSubComponents();

    std::weak_ptr<NsmDevice> device;
    ParentComponent parent;
    std::string componentName;
    /** @brief Firmware inventory object path of the component */
    std::string objectPath;

    /** @brief Offline count of the device when the last query started
     *  (NsmDevice::getOfflineCount()): an answer that arrives after it
     *  changed is discarded */
    size_t queryOfflineCount{0};
    /** @brief The last query was invalid: the warnings of a query that
     *  fails again are not repeated until a query gets a complete answer */
    bool lastQueryInvalid{false};

    std::unique_ptr<SubComponentsObject> dbusObject;
};

/** @brief A firmware component of a RoT chassis that takes part in live
 *  firmware activation: the name of its firmware inventory object
 *  (/xyz/openbmc_project/software/<name>) and its NSM component identity. */
struct IssuComponent
{
    std::string name;
    NsmSubComponentInfo::ParentComponent parent;
};

/** @brief Add the firmware component of one AP slot of a RoT chassis to
 *  the live-activation components, named after the last element of the
 *  slot's "software" association target. An identity or a name that is
 *  already listed (the other slot of the component) is not added again;
 *  a slot without that association, or whose identity does not fit the
 *  NSM request fields (classification and identifier 16 bits, index 8
 *  bits), is skipped.
 *
 *  @param[in,out] components - components collected so far
 *  @param[in] classification - ComponentClassification of the slot
 *  @param[in] identifier - ComponentIdentifier of the slot
 *  @param[in] index - ComponentIndex of the slot
 *  @param[in] slotAssociations - Associations of the slot entry
 */
void addIssuComponentFromSlot(
    std::vector<IssuComponent>& components, uint64_t classification,
    uint64_t identifier, uint64_t index,
    const std::vector<utils::Association>& slotAssociations);

/** @brief Create the subcomponent inventories of a RoT chassis whose entry
 *  sets ISSUEnabled: one NsmSubComponentInfo per component, added to the
 *  device as a static sensor.
 *
 *  @param[in] device - NSM device of the chassis
 *  @param[in] chassisName - Name of the chassis entry
 *  @param[in] type - Type of the chassis entry
 *  @param[in] components - firmware components (addIssuComponentFromSlot())
 *  @return the created objects; none without a device or a component
 */
std::vector<std::shared_ptr<NsmSubComponentInfo>> createSubComponentInfos(
    std::shared_ptr<NsmDevice> device, const std::string& chassisName,
    const std::string& type, const std::vector<IssuComponent>& components);

} // namespace nsm
