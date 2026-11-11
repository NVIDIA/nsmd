#pragma once
#include "platform-environmental.h"
#ifdef NVIDIA_SHMEM
#include "../nsmCommon/sharedMemCommon.hpp"

#include <telemetry_mrd_producer.hpp>
#endif
#include "../nsmDbusIfaceOverride/nsmAssetIntf.hpp"
#include "globals.hpp"
#include "nsmDevice.hpp"
#include "nsmObjectFactory.hpp"
#include "nsmSensor.hpp"
#include "utils.hpp"

#include <com/nvidia/Gpu/DriverState/server.hpp>
#include <com/nvidia/Gpu/PState/server.hpp>
#include <sdbusplus/asio/object_server.hpp>
#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/Asset/server.hpp>
#include <xyz/openbmc_project/Software/Version/server.hpp>
#include <xyz/openbmc_project/State/Decorator/OperationalStatus/server.hpp>

#include <iostream>
#include <optional>
#include <string>
#include <string_view>

namespace nsm
{
typedef uint8_t enum8;
using namespace sdbusplus::xyz::openbmc_project;
using namespace sdbusplus::server;
using AssociationDefinitionsInft = object_t<Association::server::Definitions>;
using OperationalStatusIntf =
    object_t<State::Decorator::server::OperationalStatus>;
using SoftwareIntf = object_t<Software::server::Version>;
using DriverStateType =
    sdbusplus::com::nvidia::Gpu::server::DriverState::DriverStateType;
using PStateType = sdbusplus::com::nvidia::Gpu::server::PState::PStateType;
// Hosted on the GPU processor inventory path, separate from the
// software inventory object.
using DriverStateAndPStateIntf =
    object_t<sdbusplus::com::nvidia::Gpu::server::DriverState,
             sdbusplus::com::nvidia::Gpu::server::PState>;
// Co-hosted on the GPU driver software inventory object path so bmcweb can
// read the 3-state driver signal while mapping the existing Redfish
// `SoftwareInventory.Status.State` surface (Enabled / Disabled /
// UnavailableOffline) without a cross-path lookup against the processor
// inventory. Matches the per-platform reuse convention Linda requested on
// redfish !1705 (DGXOPENBMC-30415).
using SwDriverStateIntf =
    object_t<sdbusplus::com::nvidia::Gpu::server::DriverState>;

/**
 * @brief Publishes GPU driver software inventory and status.
 *
 * Responsibilities (extended, see DEC-3 in the b40-vhmc-pstate SADD): one
 * update() cycle issues NSM Cmd 0x0E (driver info) and, only when the driver
 * is Loaded, NSM Cmd 0x42 (GetPStateInformation). It publishes
 * SoftwareInventory + OperationalStatus on the software object and the
 * OEM com.nvidia.Gpu.DriverState + com.nvidia.Gpu.PState interfaces on
 * a second object at the GPU processor path.
 * Folding the P-state read into this sensor keeps Cmd 0x0E strictly ordered
 * before Cmd 0x42; split into a dedicated sensor if more driver-dependent
 * metrics are added.
 *
 * Portability: the device name token used to derive the per-GPU instance
 * from the sensor's Name field, and the processor inventory base path on
 * which the DriverState and PState interfaces are hosted, are both passed
 * in at construction time. Callers read them from the entity-manager
 * NSM_GPU_SWInventory stanza (optional fields DeviceNameToken and
 * ProcessorBasePath), with fallbacks to the B40 vHMC defaults
 * ("GPU_" and "/xyz/openbmc_project/inventory/system/processors/").
 * This lets non-B40 platforms (for example strata, which uses
 * "/xyz/openbmc_project/inventory/system/accelerator/") reuse the sensor
 * by providing the stanza fields.
 */
class NsmGPUSWInventoryDriverVersionAndStatus : public NsmObject
{
  public:
    static constexpr std::string_view kDefaultDeviceNameToken = "GPU_";
    static constexpr std::string_view kDefaultProcessorBasePath =
        "/xyz/openbmc_project/inventory/system/processors/";

    NsmGPUSWInventoryDriverVersionAndStatus(
        sdbusplus::bus_t& bus, const std::string& name,
        const std::vector<utils::Association>& associations,
        const std::string& type, const std::string& manufacturer,
        std::string_view deviceNameToken = kDefaultDeviceNameToken,
        std::string_view processorBasePath = kDefaultProcessorBasePath);

    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;
    std::shared_ptr<NsmDevice> nsmDeviceFound = nullptr;
    enum8 driverState = 0;
    std::string driverVersion = "";
    void updateMetricOnSharedMemory() override;
    void handleOfflineState() override;

  private:
    void updateValue(enum8 driverState, std::string driverVersion);
    void publishDriverState(DriverStateType state);
    void publishPState(PStateType state);
    /** @brief Marks all published values unavailable (Unknown/false). */
    void publishUnavailable();
    /** @brief Derives the processor inventory object path from the sensor
     *         name using the configured device-name token and base path.
     *         Returns std::nullopt when the sensor name does not contain
     *         the token or contains only the token with no instance suffix.
     */
    std::optional<std::string> getProcessorPath(const std::string& name) const;
    std::string deviceNameToken;
    std::string processorBasePath;
    std::unique_ptr<SoftwareIntf> softwareVer = nullptr;
    std::unique_ptr<OperationalStatusIntf> operationalStatus = nullptr;
    std::unique_ptr<AssociationDefinitionsInft> associationDef = nullptr;
    std::unique_ptr<NsmAssetIntf> asset = nullptr;
    std::unique_ptr<DriverStateAndPStateIntf> driverStateAndPState = nullptr;
    // DriverState mirror on the software-inventory object path so bmcweb
    // can project the 3-state signal directly onto SoftwareInventory.
    // Status.State without needing a cross-path lookup to the processor
    // inventory.
    std::unique_ptr<SwDriverStateIntf> swDriverState = nullptr;
    std::string objPath = "";
};
} // namespace nsm
