#include "GPUSWInventory.hpp"

#include "dBusAsyncUtils.hpp"
#include "nsmAssetIntf.hpp"
#ifdef NVIDIA_SHMEM
#include "nsmCommon/sharedMemCommon.hpp"
#endif
#include "features/associations.hpp"
#include "nsmFwSwInventoryFeatures.hpp"
#include "nst/nstRows.hpp"
#include "requester/mctp_endpoint_discovery.hpp"

#include <phosphor-logging/lg2.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>
namespace nsm
{
namespace
{
constexpr uint32_t maxPState = 15;

constexpr std::array<PStateType, maxPState + 1> pStateTable = {
    PStateType::P0,  PStateType::P1,  PStateType::P2,  PStateType::P3,
    PStateType::P4,  PStateType::P5,  PStateType::P6,  PStateType::P7,
    PStateType::P8,  PStateType::P9,  PStateType::P10, PStateType::P11,
    PStateType::P12, PStateType::P13, PStateType::P14, PStateType::P15};

DriverStateType toDriverStateType(enum8 driverState)
{
    switch (static_cast<DriverStateEnum>(driverState))
    {
        case DriverLoaded:
            return DriverStateType::Loaded;
        case DriverNotLoaded:
            return DriverStateType::NotLoaded;
        default:
            return DriverStateType::Unknown;
    }
}
} // namespace

// Derives the GPU processor object path from the sensor name
// (for example "HGX_Driver_GPU_1" with the "GPU_" token B40 vHMC
// configures yields "/xyz/openbmc_project/inventory/system/processors/GPU_1").
// The path cannot be taken from the entity-manager association (it points
// at a different inventory tree). The derivation anchor and base path come
// from the GPUSWInventory feature params; a platform that sets neither gets
// no processor object.
std::optional<std::string>
    NsmGPUSWInventoryDriverVersionAndStatus::getProcessorPath(
        const std::string& name) const
{
    // An empty token would match everywhere via rfind(), and an empty base
    // path would yield a relative object path that sdbusplus rejects.
    if (deviceNameToken.empty() || processorBasePath.empty())
    {
        return std::nullopt;
    }
    auto pos = name.rfind(deviceNameToken);
    if (pos == std::string::npos)
    {
        return std::nullopt;
    }
    auto instance = name.substr(pos);
    if (instance.size() == deviceNameToken.size())
    {
        return std::nullopt;
    }
    return processorBasePath + instance;
}

NsmGPUSWInventoryDriverVersionAndStatus::
    NsmGPUSWInventoryDriverVersionAndStatus(
        sdbusplus::bus_t& bus, const std::string& name,
        const std::vector<utils::Association>& associations,
        const std::string& type, const std::string& manufacturer,
        std::string_view deviceNameToken_,
        std::string_view processorBasePath_) :
    NsmObject(name, type), deviceNameToken(deviceNameToken_),
    processorBasePath(processorBasePath_)
{
    auto GPUFWInvBasePath = std::string(sotwareInventoryBasePath) + "/" + name;

    lg2::info("NsmGPUSWInventoryDriverVersionAndStatus: create sensor:{NAME}",
              "NAME", name.c_str());
    softwareVer = std::make_unique<SoftwareIntf>(bus, GPUFWInvBasePath.c_str());
    operationalStatus =
        std::make_unique<OperationalStatusIntf>(bus, GPUFWInvBasePath.c_str());
    // add all interfaces
    associationDef = std::make_unique<AssociationDefinitionsInft>(
        bus, GPUFWInvBasePath.c_str());
    // handle associations
    std::vector<std::tuple<std::string, std::string, std::string>>
        associations_list;
    for (const auto& association : associations)
    {
        associations_list.emplace_back(association.forward,
                                       association.backward,
                                       association.absolutePath);
    }
    associationDef->associations(associations_list);
    asset = std::make_unique<NsmAssetIntf>(bus, GPUFWInvBasePath.c_str());
    asset->manufacturer(manufacturer);
    objPath = GPUFWInvBasePath.c_str();

    // The DriverState and PState interfaces are published only on
    // platforms that opt in through DeviceNameToken and ProcessorBasePath;
    // elsewhere the sensor keeps its software inventory surface unchanged.
    auto processorPath = getProcessorPath(name);
    if (processorPath)
    {
        // Mirror of the DriverState interface hosted on the
        // software-inventory object path. This is the surface bmcweb reads
        // when projecting the 3-state driver signal onto Redfish
        // SoftwareInventory.Status.State (Enabled / Disabled /
        // UnavailableOffline) without a cross-path lookup into the
        // processor inventory. Intentionally scoped to DriverState only (no
        // PState) because PState is a GPU-runtime telemetry concept that
        // belongs on the processor inventory object.
        swDriverState =
            std::make_unique<SwDriverStateIntf>(bus, GPUFWInvBasePath.c_str());
        // Second object on the GPU processor path hosting the OEM
        // com.nvidia.Gpu.DriverState and com.nvidia.Gpu.PState interfaces;
        // its lifetime is parallel to the software inventory object.
        driverStateAndPState = std::make_unique<DriverStateAndPStateIntf>(
            bus, processorPath->c_str());
    }
    else if (!deviceNameToken.empty() || !processorBasePath.empty())
    {
        lg2::error(
            "NsmGPUSWInventoryDriverVersionAndStatus: cannot derive processor path from sensor name:{NAME}",
            "NAME", name.c_str());
    }
    updateValue(DriverStateUnknown, "");
    // Initialise the software-path DriverState mirror to Unknown so the
    // Redfish SoftwareInventory.Status.State surface reports
    // UnavailableOffline on first publish, before any Cmd 0x0E response
    // lands.
    publishDriverState(DriverStateType::Unknown);
}

void NsmGPUSWInventoryDriverVersionAndStatus::publishDriverState(
    DriverStateType state)
{
    if (driverStateAndPState)
    {
        driverStateAndPState->driverState(state);
    }
    // Mirror the same state on the software-inventory object path so
    // bmcweb's SoftwareInventory.Status.State projection reads the
    // 3-state signal directly from the same object it already walks for
    // Software.Version + OperationalStatus.functional.
    if (swDriverState)
    {
        swDriverState->driverState(state);
    }
}

void NsmGPUSWInventoryDriverVersionAndStatus::publishPState(PStateType state)
{
    if (driverStateAndPState)
    {
        driverStateAndPState->pState(state);
    }
}

void NsmGPUSWInventoryDriverVersionAndStatus::publishUnavailable()
{
    // Reset the published version string along with the state when the
    // sensor transitions to Unavailable. Previously this call passed the
    // cached `driverVersion` member, which left Software.Version pinned to
    // the last-known value even after we lost telemetry -- consumers saw
    // DriverState=Unknown paired with a stale version string that no
    // longer reflects reality. Passing "" forces the version to be
    // cleared in lock-step with the state. Addresses nsmd !4227
    // CodeRabbit Minor on publishUnavailable.
    updateValue(DriverStateUnknown, "");
    publishDriverState(DriverStateType::Unknown);
    publishPState(PStateType::Unknown);
}

void NsmGPUSWInventoryDriverVersionAndStatus::handleOfflineState()
{
    lg2::debug(
        "NsmGPUSWInventoryDriverVersionAndStatus: device offline, publishing Unknown");
    publishUnavailable();
}

void NsmGPUSWInventoryDriverVersionAndStatus::updateMetricOnSharedMemory()
{
#ifdef NVIDIA_SHMEM
    auto ifaceName = std::string(operationalStatus->interface);
    std::vector<uint8_t> rawSmbpbiData = {};
    std::string propName = "Functional";

    nv::sensor_aggregation::DbusVariantType variantFun{
        operationalStatus->functional()};
    nsm_shmem_utils::SharedMemoryManager::cacheTALData(
        objPath, ifaceName, propName, rawSmbpbiData, variantFun);
#endif
}

void NsmGPUSWInventoryDriverVersionAndStatus::updateValue(
    enum8 driverState, std::string driverVersion)
{
    softwareVer->version(driverVersion);
    switch (static_cast<DriverStateEnum>(driverState))
    {
        case DriverLoaded:
            operationalStatus->functional(true);
            break;
        default:
            operationalStatus->functional(false);
            break;
    }

    // to be consumed by unit tests
    this->driverState = driverState;
    this->driverVersion = driverVersion;
    updateMetricOnSharedMemory();
}

requester::Coroutine NsmGPUSWInventoryDriverVersionAndStatus::update(
    std::shared_ptr<NsmDevice> nsmDevice)
{
    // Cache the EID once at the top of the coroutine so the diagnostic log
    // sites below all share a single, immutable snapshot (the NsmDevice's
    // EID is stable for the lifetime of this call but accessing it via a
    // local keeps each lg2 call site concise and avoids repeated
    // nsmDevice->getEid() lookups). Required for the diagnostic log lines
    // in this function, which reference `eid` as a free name. Replaces the
    // pre-port release-branch convention where `update()` received `eid`
    // directly as a parameter.
    auto eid = nsmDevice->getEid();

    Request request(sizeof(nsm_msg_hdr) + sizeof(nsm_common_req));
    auto requestMsg = reinterpret_cast<struct nsm_msg*>(request.data());
    auto rc = encode_get_driver_info_req(0, requestMsg);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::debug(
            "encode_get_driverVersion_req failed for GPU eid={EID} rc={RC}",
            "EID", eid, "RC", rc);
        // coverity[missing_return]
        co_return rc;
    }

    std::shared_ptr<const nsm_msg> responseMsg;
    size_t responseLen = 0;
    rc = co_await nsmDevice->sensorIO(nsmDevice->getEid(), request, responseMsg,
                                      responseLen, false);
    if (rc)
    {
        // Transport failure: do not leave a stale cached driver state.
        if (shouldLog("driver_info_sendrecv", nsm_sw_codes(rc)))
        {
            lg2::error(
                "NsmGPUSWInventoryDriverVersionAndStatus: Cmd 0x0E failed eid={EID} rc={RC}",
                "EID", eid, "RC", rc);
        }
        publishUnavailable();
        // coverity[missing_return]
        co_return rc;
    }

    uint8_t cc = NSM_ERROR;
    uint16_t reasonCode = ERR_NULL;
    enum8 driverState = 0;
    std::string driverVersion(MAX_VERSION_STRING_SIZE, '\0');

    rc = decode_get_driver_info_resp(responseMsg.get(), responseLen, &cc,
                                     &reasonCode, &driverState,
                                     (char*)driverVersion.data());

    if (rc != NSM_SW_SUCCESS || cc != NSM_SUCCESS)
    {
        if (shouldLog("driver_info_decode", reasonCode, cc, rc))
        {
            LG2_ERROR_FLT(
                "decode_get_driver_info_resp failure | reasonCode: {REASONCODE}, cc: {CC}, rc: {RC}",
                "REASONCODE", reasonCode, "CC", cc, "RC", rc);
        }
        publishUnavailable();
        // Return the actual sw-error from decode_get_driver_info_resp when
        // present. The previous form `cc ? cc : rc` was wrong because `cc`
        // is initialised to NSM_ERROR (= 0x01, truthy); on an rc != SUCCESS
        // failure path cc was never updated by the decoder, so returning it
        // masked the real sw-error with a stale "error" completion code and
        // hid the actual cause. Addresses nsmd !4227 CodeRabbit Minor on
        // GPUSWInventory.cpp driver-info failure propagation.
        // coverity[missing_return]
        co_return static_cast<uint8_t>(rc != NSM_SW_SUCCESS ? rc : cc);
    }

    std::string version(driverVersion);
    // Check if the values have changed
    bool stateChanged = (this->driverState != driverState);
    updateValue(driverState, version);
    publishDriverState(toDriverStateType(driverState));
    if (stateChanged)
    {
        lg2::info(
            "NsmGPUSWInventoryDriverVersionAndStatus: state changed eid={EID}",
            "EID", eid);
        // Develop-branch API: NsmDevice owns both updateNsmDevice() and
        // refreshCapabilitySensor() directly, so there is no standalone
        // DeviceManager. The release-branch port erroneously carried the
        // old `DeviceManager::getInstance().updateNsmDevice(dev, eid)`
        // pattern forward; it fails to compile on develop because the
        // DeviceManager class no longer exists in this repo. Call the
        // equivalent NsmDevice member coroutines directly.
        co_await nsmDevice->updateNsmDevice();
        co_await nsmDevice->refreshCapabilitySensor();
    }

    switch (static_cast<DriverStateEnum>(driverState))
    {
        case DriverLoaded:
            break;
        default:
            // Driver NotLoaded or Unknown: consumers gate on DriverState, so
            // PState carries no value.
            publishPState(PStateType::Unknown);
            // coverity[missing_return]
            co_return NSM_SW_SUCCESS;
    }

    if (!driverStateAndPState)
    {
        // P-state publishing is not enabled on this platform.
        // coverity[missing_return]
        co_return NSM_SW_SUCCESS;
    }

    // Driver is Loaded: query the P-state. Cmd 0x0E has completed above, so
    // ordering is guaranteed within this coroutine.
    // Develop-branch API: NsmDevice's online status is exposed through the
    // isOnline() accessor; the isDeviceActive data member was moved to
    // private visibility on develop. We also drop the release-era
    // `nsmDeviceFound` local (which was a redundant cache of nsmDevice) in
    // favour of using the shared_ptr parameter directly.
    if (!nsmDevice || !nsmDevice->isOnline())
    {
        publishPState(PStateType::Unknown);
        // coverity[missing_return]
        co_return NSM_ERR_UNSUPPORTED_COMMAND_CODE;
    }

    Request pstateRequest(sizeof(nsm_msg_hdr) + sizeof(nsm_common_req));
    auto pstateRequestMsg =
        reinterpret_cast<struct nsm_msg*>(pstateRequest.data());
    rc = encode_get_pstate_req(0, pstateRequestMsg);
    if (rc != NSM_SW_SUCCESS)
    {
        lg2::error("encode_get_pstate_req failed for GPU eid={EID} rc={RC}",
                   "EID", eid, "RC", rc);
        publishPState(PStateType::Unknown);
        // coverity[missing_return]
        co_return rc;
    }

    std::shared_ptr<const nsm_msg> pstateResponseMsg;
    size_t pstateResponseLen = 0;
    // Phase-1 trade-off (b40-vhmc-pstate R1):
    // SADD 3.3.1.4 / OPEN-8(a) specifies an OR-gate for the Cmd 0x42 issue:
    //   capability_bit_set OR driverLoadedHint
    // On Core-25.05-1_br, NsmDevice::sensorIO does not expose the
    // driverLoadedHint parameter, so the intended OR-gate cannot be
    // expressed cleanly. We approximate it here by passing
    // bypassCommandCheck=true, which forces the Cmd 0x42 to be issued
    // whenever the preceding Cmd 0x0E reports Loaded, regardless of the
    // capability bit. Functionally equivalent for R1 because the
    // DriverLoaded hint already gates the call. The OR-gate design in
    // the SADD remains the Phase-2 target; refactor to it once the
    // driverLoadedHint parameter lands on NsmDevice::sensorIO (tracked
    // in a Phase-2 follow-up).
    // The driver is confirmed Loaded by Cmd 0x0E, but the capability matrix
    // may not list Cmd 0x42 on this branch, so the capability check is
    // bypassed for this call only (device-active is verified above).
    // Develop-branch API: issue Cmd 0x42 via the NsmDevice's own sensor-IO
    // coroutine (same path the Cmd 0x0E request above uses at line ~242),
    // not via a non-existent `manager` object. SensorManager has no
    // SendRecvNsmMsg on develop — that call site shape belongs to the
    // release-branch code and did not survive the forward port.
    rc = co_await nsmDevice->sensorIO(eid, pstateRequest, pstateResponseMsg,
                                      pstateResponseLen, true);
    if (rc)
    {
        if (shouldLog("pstate_sendrecv", nsm_sw_codes(rc)))
        {
            lg2::error(
                "NsmGPUSWInventoryDriverVersionAndStatus: Cmd 0x42 failed eid={EID} rc={RC}",
                "EID", eid, "RC", rc);
        }
        publishPState(PStateType::Unknown);
        // coverity[missing_return]
        co_return rc;
    }

    uint8_t pstateCc = NSM_ERROR;
    uint16_t pstateReasonCode = ERR_NULL;
    uint32_t pstate = 0;
    rc = decode_get_pstate_resp(pstateResponseMsg.get(), pstateResponseLen,
                                &pstateCc, &pstateReasonCode, &pstate);
    if (rc != NSM_SW_SUCCESS || pstateCc != NSM_SUCCESS)
    {
        publishPState(PStateType::Unknown);
        if (shouldLog("pstate_decode", pstateReasonCode, pstateCc, rc))
        {
            if (pstateCc == NSM_ERR_UNSUPPORTED_COMMAND_CODE)
            {
                lg2::info(
                    "NsmGPUSWInventoryDriverVersionAndStatus: P-state unavailable eid={EID} cc={CC}",
                    "EID", eid, "CC", pstateCc);
            }
            else
            {
                lg2::error(
                    "decode_get_pstate_resp failure | reasonCode: {REASONCODE}, cc: {CC}, rc: {RC}",
                    "REASONCODE", pstateReasonCode, "CC", pstateCc, "RC", rc);
            }
        }
        // Same propagation fix as the driver-info path above: prefer rc
        // when the sw-layer itself failed (pstateCc is initialised to
        // NSM_ERROR and stays that way on an rc != SUCCESS failure, so
        // `pstateCc ? pstateCc : rc` would mask the real sw-error).
        // coverity[missing_return]
        co_return static_cast<uint8_t>(rc != NSM_SW_SUCCESS ? rc : pstateCc);
    }

    if (pstate > maxPState)
    {
        publishPState(PStateType::Unknown);
        if (shouldLog("pstate_range", false))
        {
            lg2::error(
                "NsmGPUSWInventoryDriverVersionAndStatus: P-state out of range eid={EID} value={VALUE}",
                "EID", eid, "VALUE", pstate);
        }
        // coverity[missing_return]
        co_return NSM_SW_ERROR_DATA;
    }
    shouldLog("pstate_range", true); // clears the out-of-range logger
    publishPState(pStateTable[pstate]);
    // coverity[missing_return]
    co_return NSM_SW_SUCCESS;
}

} // namespace nsm

namespace nsm::features
{

requester::Coroutine
    createGPUSWInventoryFeature([[maybe_unused]] SensorManager& manager,
                                const DeviceContext& dev,
                                const dbus::PropertyMap& params)
{
    if (!dev.device)
    {
        lg2::error("GPUSWInventory feature of {NAME}: no NsmDevice", "NAME",
                   dev.name);
        co_return NSM_ERROR;
    }

    auto name = param<std::string>(params, "Name").value_or("");

    std::vector<utils::Association> associations{};
    addAssociations(associations, params, "ProcessorAssociationPaths",
                    "inventory", "software");
    if (param<bool>(params, "SoftwareVersionAssociationsEnabled")
            .value_or(false))
    {
        associations.push_back({"software_version", "updateable",
                                firmwareInventoryBasePath.string()});
    }

    auto sensor = std::make_shared<NsmGPUSWInventoryDriverVersionAndStatus>(
        utils::DBusHandler::getBus(), name, associations, "NSM_GPU_SWInventory",
        param<std::string>(params, "Manufacturer").value_or(""),
        param<std::string>(params, "DeviceNameToken").value_or(""),
        param<std::string>(params, "ProcessorBasePath").value_or(""));
    dev.device->addGpuDriverSensor(sensor);
    dev.device->addSensor(sensor, false);
    sensor->nsmDeviceFound = dev.device;
    // NST: whether the driver is loaded is a value of the GPU. From here on
    // the record of the driver software object carries its catalog row
    // (nst/nstRows.hpp) and the identity of the GPU. The path is the one
    // the sensor composed for its object.
    nst::bindGpuRows(std::string(sotwareInventoryBasePath) + "/" + name,
                     *dev.device, nst::RowSet::gpuDriver);
    co_return NSM_SUCCESS;
}

} // namespace nsm::features
