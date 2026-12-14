// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors

#include "nsmSubComponentInfo.hpp"

#include "globals.hpp"
#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <set>
#include <tuple>
#include <utility>

namespace nsm
{

namespace
{

// Forward name of the association a RoT slot has to its firmware inventory
// object (NSM_RoT_Slot Associations)
constexpr auto softwareAssociation = "software";

static std::string toLowerHex(const std::vector<uint8_t>& bytes)
{
    std::string hex;
    hex.reserve(bytes.size() * 2);
    for (const auto byte : bytes)
    {
        hex += std::format("{:02x}", byte);
    }
    return hex;
}

// Last element of an object path: the name of a firmware inventory object
std::string lastPathElement(const std::string& path)
{
    const auto separator = path.find_last_of('/');
    return separator == std::string::npos ? path : path.substr(separator + 1);
}

} // namespace

NsmSubComponentInfo::NsmSubComponentInfo(const std::string& name,
                                         const std::string& type,
                                         std::shared_ptr<NsmDevice> device,
                                         const ParentComponent& parent,
                                         const std::string& componentName) :
    NsmObject(name, type), device(device), parent(parent),
    componentName(componentName),
    objectPath(
        (firmwareInventoryBasePath / utils::makeDBusNameValid(componentName))
            .string())
{
    lg2::debug(
        "NsmSubComponentInfo: {NAME} for {COMPONENT} (classification {CLASS}, identifier {ID}, index {INDEX}) on {DEVICE}",
        "NAME", name, "COMPONENT", componentName, "CLASS",
        parent.classification, "ID", lg2::hex, parent.identifier, "INDEX",
        parent.index, "DEVICE", device ? device->getEid() : 0);
}

requester::Coroutine
    NsmSubComponentInfo::update(std::shared_ptr<NsmDevice> nsmDevice)
{
    const size_t offlineCount = nsmDevice->getOfflineCount();
    queryOfflineCount = offlineCount;
    QueryResult result = QueryResult::Invalid;
    std::vector<SubComponentRecord> records;
    uint16_t duplicateIdentifier = 0;
    co_await querySubComponents(nsmDevice, offlineCount, result, records,
                                duplicateIdentifier);
    if (offlineCount != nsmDevice->getOfflineCount())
    {
        // The endpoint went offline while the query waited for a reply: the
        // answer may describe the image from before a reset. The object
        // stays queued and the static poll queries it again once the device
        // is online (needsUpdate()).
        lg2::debug(
            "NsmSubComponentInfo: query for {COMPONENT} interrupted by an offline transition",
            "COMPONENT", componentName);
        // coverity[missing_return]
        co_return NSM_SW_ERROR;
    }

    switch (result)
    {
        case QueryResult::CommandsUnknown:
            // Nothing was sent and nothing is logged: the polling task
            // retrieves the supported commands of the device, and the
            // object stays queued until they are known
            // coverity[missing_return]
            co_return NSM_SW_ERROR;
        case QueryResult::Valid:
        case QueryResult::Empty:
            // Subcomponent Count 0 is a complete, valid answer: records is
            // empty and the inventory is published as an empty array
            publishSubComponents(records);
            break;
        case QueryResult::Unsupported:
            removeSubComponents();
            lg2::debug(
                "NsmSubComponentInfo: no subcomponent data for {COMPONENT} (command not supported)",
                "COMPONENT", componentName);
            break;
        case QueryResult::Duplicate:
            // A complete answer the device repeats for this image: not
            // retried before the next online transition
            removeSubComponents();
            lg2::error(
                "NsmSubComponentInfo: duplicate subcomponent identifier/index pair {ID} reported for {COMPONENT}",
                "ID", lg2::hex, duplicateIdentifier, "COMPONENT",
                componentName);
            break;
        case QueryResult::Invalid:
            // The last valid inventory, if any, stays published. The object
            // stays in the static queue, which retries it on a later pass.
            lastQueryInvalid = true;
            // coverity[missing_return]
            co_return NSM_SW_ERROR;
    }
    lastQueryInvalid = false;
    // Takes the object off the static queue
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

bool NsmSubComponentInfo::needsUpdate(
    const uint64_t& currentTimestampInUsec) const
{
    // The device has gone offline since the last query started: the query
    // after the online transition is due at once, also when the transition
    // interrupted that query and the polling task stamped it afterwards
    if (auto nsmDevice = device.lock();
        nsmDevice && nsmDevice->isOnline() &&
        nsmDevice->getOfflineCount() != queryOfflineCount)
    {
        return true;
    }
    return NsmObject::needsUpdate(currentTimestampInUsec);
}

void NsmSubComponentInfo::onDeviceOnline()
{
    auto nsmDevice = device.lock();
    if (!nsmDevice)
    {
        return;
    }
    // NsmDevice::setOnline() calls this hook before it marks the device
    // active, and sensorIO() refuses every request of an inactive device:
    // a query started here would fail. Queue the object for the static
    // poll again, which runs it once the device is active (needsUpdate()
    // makes it due at once). An object still queued, because its first
    // query has not run or has not succeeded yet, is not queued twice.
    const std::shared_ptr<NsmObject> self = shared_from_this();
    if (std::ranges::find(nsmDevice->staticSensors, self) ==
        nsmDevice->staticSensors.end())
    {
        nsmDevice->staticSensors.push(self);
    }
}

requester::Coroutine
    NsmSubComponentInfo::queryPage(std::shared_ptr<NsmDevice> nsmDevice,
                                   uint32_t sequenceToken, uint8_t& cc,
                                   nsm_issu_subcomponent_info_page& page)
{
    const nsm_firmware_issu_subcomponent_info_req fwReq{
        .sequence_token = sequenceToken,
        .component_classification = parent.classification,
        .component_identifier = parent.identifier,
        .component_classification_index = parent.index};

    Request request(sizeof(nsm_msg_hdr) +
                    sizeof(nsm_firmware_query_issu_subcomponent_info_req));
    auto requestMsg = reinterpret_cast<nsm_msg*>(request.data());
    auto rc = encode_nsm_query_issu_subcomponent_info_req(0, &fwReq,
                                                          requestMsg);
    if (rc != NSM_SW_SUCCESS)
    {
        if (!lastQueryInvalid)
        {
            lg2::error(
                "NsmSubComponentInfo: encode_nsm_query_issu_subcomponent_info_req failed for {COMPONENT}, rc={RC}",
                "COMPONENT", componentName, "RC", rc);
        }
        // coverity[missing_return]
        co_return rc;
    }

    std::shared_ptr<const nsm_msg> responseMsg;
    size_t responseLen = 0;
    const auto eid = nsmDevice->getEid();
    rc = co_await nsmDevice->sensorIO(eid, request, responseMsg, responseLen);
    if (rc != NSM_SW_SUCCESS)
    {
        if (!lastQueryInvalid)
        {
            lg2::warning(
                "NsmSubComponentInfo: no reply to Query ISSU Subcomponent Information for {COMPONENT}, eid={EID} token={TOKEN} rc={RC}",
                "COMPONENT", componentName, "EID", eid, "TOKEN", lg2::hex,
                sequenceToken, "RC", rc);
        }
        // coverity[missing_return]
        co_return rc;
    }

    uint16_t reasonCode = ERR_NULL;
    rc = decode_nsm_query_issu_subcomponent_info_resp(
        responseMsg.get(), responseLen, sequenceToken == 0, &cc, &reasonCode,
        &page);
    if (rc != NSM_SW_SUCCESS)
    {
        if (!lastQueryInvalid)
        {
            lg2::warning(
                "NsmSubComponentInfo: decode of Query ISSU Subcomponent Information page failed for {COMPONENT}, eid={EID} token={TOKEN} rc={RC} cc={CC}",
                "COMPONENT", componentName, "EID", eid, "TOKEN", lg2::hex,
                sequenceToken, "RC", rc, "CC", cc);
        }
        // coverity[missing_return]
        co_return rc;
    }
    // An unsupported command on the first page is the normal answer of a
    // component without subcomponent data (querySubComponents())
    const bool noSubComponentData = cc == NSM_ERR_UNSUPPORTED_COMMAND_CODE &&
                                    sequenceToken == 0;
    if (cc != NSM_SUCCESS && !noSubComponentData && !lastQueryInvalid)
    {
        lg2::warning(
            "NsmSubComponentInfo: Query ISSU Subcomponent Information for {COMPONENT} returned cc={CC} reasonCode={REASON}, eid={EID} token={TOKEN}",
            "COMPONENT", componentName, "CC", cc, "REASON", reasonCode, "EID",
            eid, "TOKEN", lg2::hex, sequenceToken);
    }
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

requester::Coroutine NsmSubComponentInfo::querySubComponents(
    std::shared_ptr<NsmDevice> nsmDevice, size_t offlineCount,
    QueryResult& result, std::vector<SubComponentRecord>& records,
    uint16_t& duplicateIdentifier)
{
    result = QueryResult::Invalid;
    records.clear();

    // Supported-command gate: an unadvertised command is "no data", once
    // the supported commands of the device are known. Until then (a Get
    // Supported Command Codes request failed) the gate reads false for
    // every command, and the polling task retrieves them again.
    if (!nsmDevice->isCommandSupported(
            NSM_TYPE_FIRMWARE, NSM_FW_QUERY_ISSU_SUBCOMPONENT_INFORMATION))
    {
        result = nsmDevice->allCommandCodesAreRetrieved()
                     ? QueryResult::Unsupported
                     : QueryResult::CommandsUnknown;
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }

    auto page = std::make_unique<nsm_issu_subcomponent_info_page>();
    uint32_t token = 0;
    size_t pages = 0;
    uint8_t count = 0;

    while (true)
    {
        uint8_t cc = NSM_SUCCESS;
        auto rc = co_await queryPage(nsmDevice, token, cc, *page);
        pages++;
        if (offlineCount != nsmDevice->getOfflineCount())
        {
            // The endpoint went offline while the page was outstanding: no
            // further page is requested for a result that is discarded
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }
        if (rc != NSM_SW_SUCCESS)
        {
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }
        if (cc == NSM_ERR_UNSUPPORTED_COMMAND_CODE && pages == 1)
        {
            // Valid: the device has no subcomponent data
            result = QueryResult::Unsupported;
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }
        if (cc != NSM_SUCCESS)
        {
            // Not ready, unsupported argument, any other failure
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }

        // The decoder accepts the count record on the page of token 0
        // only, and that page never without it
        if (page->has_count)
        {
            count = page->subcomponent_count;
        }

        for (uint8_t i = 0; i < page->group_count; i++)
        {
            const auto& group = page->groups[i];
            if (records.size() >= count ||
                group.digest_size > group.digest_field_length)
            {
                if (!lastQueryInvalid)
                {
                    lg2::warning(
                        "NsmSubComponentInfo: malformed group {ID} on page {PAGE} for {COMPONENT} (groups {GROUPS}, count {COUNT})",
                        "ID", lg2::hex, group.identifier, "PAGE", pages,
                        "COMPONENT", componentName, "GROUPS",
                        records.size() + 1, "COUNT", count);
                }
                // coverity[missing_return]
                co_return NSM_SW_SUCCESS;
            }
            records.push_back(SubComponentRecord{
                .identifier = group.identifier,
                .index = group.identifier_index,
                .issuCapable = group.issu_capability == NSM_ISSU_CAPABLE,
                .compatibilityVersion = group.issu_compatibility_version,
                .digest = std::vector<uint8_t>(
                    group.digest, group.digest + group.digest_size)});
        }

        if (page->sequence_token == 0)
        {
            break; // final page
        }
        if (page->sequence_token == token ||
            (page->group_count == 0 && !page->has_count))
        {
            // Bounds the loop: a token that does not advance, or a page
            // without data records before the final page
            if (!lastQueryInvalid)
            {
                lg2::warning(
                    "NsmSubComponentInfo: page {PAGE} for {COMPONENT} has token {TOKEN} and {GROUPS} groups, aborting",
                    "PAGE", pages, "COMPONENT", componentName, "TOKEN",
                    lg2::hex, page->sequence_token, "GROUPS",
                    page->group_count);
            }
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }
        token = page->sequence_token;
    }

    if (records.size() != count)
    {
        if (!lastQueryInvalid)
        {
            lg2::warning(
                "NsmSubComponentInfo: {GROUPS} groups but Subcomponent Count {COUNT} for {COMPONENT}",
                "GROUPS", records.size(), "COUNT", count, "COMPONENT",
                componentName);
        }
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }

    std::set<std::pair<uint16_t, uint8_t>> pairs;
    for (const auto& record : records)
    {
        if (!pairs.emplace(record.identifier, record.index).second)
        {
            duplicateIdentifier = record.identifier;
            result = QueryResult::Duplicate;
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
        }
    }

    result = count == 0 ? QueryResult::Empty : QueryResult::Valid;
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

void NsmSubComponentInfo::publishSubComponents(
    const std::vector<SubComponentRecord>& records)
{
    std::vector<std::tuple<std::string, uint8_t, bool, uint8_t, std::string>>
        subComponents;
    subComponents.reserve(records.size());
    for (const auto& record : records)
    {
        // The index tells apart the instances of one identifier (Vera SBIOS
        // reports up to 32 per subcomponent); identifier and index together
        // are unique, which querySubComponents() has checked.
        subComponents.emplace_back(std::format("0x{:04X}", record.identifier),
                                   record.index, record.issuCapable,
                                   record.compatibilityVersion,
                                   toLowerHex(record.digest));
    }

    // An empty inventory (Subcomponent Count 0) keeps the interface with
    // an empty array: a client tells a component without subcomponents
    // from one whose inventory is unavailable
    if (!dbusObject)
    {
        // The firmware inventory object path is shared: other daemons and
        // other nsmd objects (write protection, GPU software inventory)
        // implement their interfaces on it. The object-level signals of
        // sdbusplus name every interface this process has on the path, so
        // none is used: InterfacesAdded is emitted for this interface
        // alone, once the property holds the inventory
        auto& bus = utils::DBusHandler::getBus();
        dbusObject = std::make_unique<SubComponentsObject>(
            bus, objectPath.c_str(),
            SubComponentsObject::action::emit_no_signals);
        dbusObject->subComponents(std::move(subComponents), true);
        dbusObject->emit_added();
    }
    else
    {
        // Replacement of a complete inventory emits PropertiesChanged
        dbusObject->subComponents(std::move(subComponents));
    }

    lg2::debug(
        "NsmSubComponentInfo: published {PATH} with {COUNT} subcomponents for {COMPONENT}",
        "PATH", objectPath, "COUNT", records.size(), "COMPONENT",
        componentName);
}

void NsmSubComponentInfo::removeSubComponents()
{
    // The interface emits InterfacesRemoved for itself when it goes; the
    // other interfaces on the path are not touched
    dbusObject.reset();
}

void addIssuComponentFromSlot(
    std::vector<IssuComponent>& components, uint64_t classification,
    uint64_t identifier, uint64_t index,
    const std::vector<utils::Association>& slotAssociations)
{
    const auto software = std::ranges::find_if(
        slotAssociations, [](const utils::Association& association) {
        return association.forward == softwareAssociation;
    });
    if (software == slotAssociations.end())
    {
        // Without its firmware inventory object the component has no name
        // to publish the subcomponents under
        return;
    }
    const std::string name = lastPathElement(software->absolutePath);
    if (name.empty())
    {
        return;
    }
    if (classification > UINT16_MAX || identifier > UINT16_MAX ||
        index > UINT8_MAX)
    {
        // A truncated identity would query another component
        lg2::error(
            "addIssuComponentFromSlot: component of {NAME} out of range (classification {CLASS}, identifier {ID}, index {INDEX}); no subcomponent inventory for it",
            "NAME", name, "CLASS", classification, "ID", identifier, "INDEX",
            index);
        return;
    }
    const NsmSubComponentInfo::ParentComponent parent{
        .classification = static_cast<uint16_t>(classification),
        .identifier = static_cast<uint16_t>(identifier),
        .index = static_cast<uint8_t>(index)};
    // The active and the inactive slot of a component name it twice
    const bool known = std::ranges::any_of(components,
                                           [&](const IssuComponent& component) {
        return component.name == name ||
               (component.parent.classification == parent.classification &&
                component.parent.identifier == parent.identifier &&
                component.parent.index == parent.index);
    });
    if (!known)
    {
        components.push_back({name, parent});
    }
}

std::vector<std::shared_ptr<NsmSubComponentInfo>> createSubComponentInfos(
    std::shared_ptr<NsmDevice> device, const std::string& chassisName,
    const std::string& type, const std::vector<IssuComponent>& components)
{
    std::vector<std::shared_ptr<NsmSubComponentInfo>> subComponents;
    if (!device)
    {
        lg2::error("createSubComponentInfos: no NsmDevice for {NAME}", "NAME",
                   chassisName);
        return subComponents;
    }
    if (components.empty())
    {
        // ISSUEnabled asks for the subcomponent inventory of the firmware
        // components of the chassis: an entry without one is a
        // configuration error, so nothing is published.
        lg2::error(
            "createSubComponentInfos: {NAME} has ISSUEnabled but no AP slot with a software association; no subcomponent inventory is published",
            "NAME", chassisName);
        return subComponents;
    }

    subComponents.reserve(components.size());
    for (const auto& component : components)
    {
        auto subComponentInfo = std::make_shared<NsmSubComponentInfo>(
            chassisName + "_" + component.name, type, device, component.parent,
            component.name);
        // Static: queried at discovery and after every online transition,
        // and retried by the static poll until the query gets a complete
        // answer
        device->addSensor(subComponentInfo, PollingType::Static);
        subComponents.push_back(std::move(subComponentInfo));
    }
    return subComponents;
}

} // namespace nsm
