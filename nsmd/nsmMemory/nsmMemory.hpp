#pragma once
#include "base.h"
#include "platform-environmental.h"

#include "nsmCommon/nsmCommon.hpp"
#ifdef NVIDIA_SHMEM
#include "nsmCommon/sharedMemCommon.hpp"
#endif
#include "nsmSensor.hpp"

#include <com/nvidia/MemoryRowRemapping/server.hpp>
#include <xyz/openbmc_project/Association/Definitions/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/Location/server.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/LocationCode/server.hpp>
#include <xyz/openbmc_project/Inventory/Item/Dimm/server.hpp>
#include <xyz/openbmc_project/Memory/MemoryECC/server.hpp>
#include <xyz/openbmc_project/State/Decorator/Health/server.hpp>

namespace nsm
{
using DimmIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Inventory::Item::server::Dimm>;
using EccType =
    sdbusplus::xyz::openbmc_project::Inventory::Item::server::Dimm::Ecc;
class NsmMemoryErrorCorrection : public NsmObject
{
  public:
    NsmMemoryErrorCorrection(std::string& name, std::string& type,
                             std::shared_ptr<DimmIntf> dimmIntf,
                             std::string& correctionType,
                             std::string& inventoryObjPath);
    void updateMetricOnSharedMemory() override;

  private:
    std::shared_ptr<DimmIntf> dimmIntf;
    std::string inventoryObjPath;
};

using MemoryDeviceType =
    sdbusplus::xyz::openbmc_project::Inventory::Item::server::Dimm::DeviceType;
class NsmMemoryDeviceType : public NsmObject
{
  public:
    NsmMemoryDeviceType(std::string& name, std::string& type,
                        std::shared_ptr<DimmIntf> dimmIntf,
                        std::string& memoryType, std::string& inventoryObjPath);
    void updateMetricOnSharedMemory() override;

  private:
    std::shared_ptr<DimmIntf> dimmIntf;
    std::string inventoryObjPath;
};

using MemoryHealthIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::State::Decorator::server::Health>;
using MemoryHealthType = sdbusplus::xyz::openbmc_project::State::Decorator::
    server::Health::HealthType;
class NsmMemoryHealth : public NsmObject
{
  public:
    NsmMemoryHealth(sdbusplus::bus_t& bus, std::string& name, std::string& type,
                    std::string& inventoryObjPath);

  private:
    std::shared_ptr<MemoryHealthIntf> healthIntf;
};

using LocationTypesMemory = sdbusplus::xyz::openbmc_project::Inventory::
    Decorator::server::Location::LocationTypes;
using LocationIntfMemory = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Inventory::Decorator::server::Location>;
class NsmLocationIntfMemory : public NsmObject
{
  public:
    NsmLocationIntfMemory(sdbusplus::bus_t& bus, std::string& name,
                          std::string& type, std::string& inventoryObjPath);

  private:
    std::unique_ptr<LocationIntfMemory> locationIntf;
    std::string inventoryObjPath;
};

using AssociationDefinitionsIntf = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Association::server::Definitions>;

class NsmMemoryAssociation : public NsmObject
{
  public:
    NsmMemoryAssociation(sdbusplus::bus_t& bus, const std::string& name,
                         const std::string& type,
                         const std::string& inventoryObjPath,
                         const std::vector<utils::Association>& associations);

  private:
    std::unique_ptr<AssociationDefinitionsIntf> associationDef = nullptr;
};

using MemoryRowRemappingIntf = sdbusplus::server::object_t<
    sdbusplus::com::nvidia::server::MemoryRowRemapping>;

class NsmRowRemapState : public NsmSensor
{
  public:
    NsmRowRemapState(
        std::string& name, std::string& type,
        std::shared_ptr<MemoryRowRemappingIntf> memoryRowRemappingIntf,
        std::string& inventoryObjPath);
    NsmRowRemapState() = default;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;
    void updateMetricOnSharedMemory() override;

  private:
    void updateReading(bitfield8_t flags);

    std::shared_ptr<MemoryRowRemappingIntf> memoryRowRemappingStateIntf =
        nullptr;
    std::string inventoryObjPath;
};

class NsmRowRemappingCounts : public NsmSensor
{
  public:
    NsmRowRemappingCounts(
        std::string& name, std::string& type,
        std::shared_ptr<MemoryRowRemappingIntf> memoryRowRemappingIntf,
        std::string& inventoryObjPath);
    NsmRowRemappingCounts() = default;
    void updateMetricOnSharedMemory() override;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;

  private:
    void updateReading(uint32_t correctable_error,
                       uint32_t uncorrectabale_error);
    /** @brief Publish the no-reading marker on both counts (D-Bus + shmem). */
    void publishTelemetryUnavailable();

    std::shared_ptr<MemoryRowRemappingIntf> memoryRowRemappingCountsIntf =
        nullptr;
    std::string inventoryObjPath;
};

class NsmRemappingAvailabilityBankCount : public NsmSensor
{
  public:
    NsmRemappingAvailabilityBankCount(
        const std::string& name, const std::string& type,
        std::shared_ptr<MemoryRowRemappingIntf> rowRemapIntf,
        const std::string& inventoryObjPath);
    NsmRemappingAvailabilityBankCount() = default;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;
    void updateMetricOnSharedMemory() override;

  private:
    void updateReading(const nsm_row_remap_availability& data);
    /** @brief Publish the no-reading marker on all bank counts (D-Bus + shmem).
     */
    void publishTelemetryUnavailable();

    std::shared_ptr<MemoryRowRemappingIntf> rowRemapIntf = nullptr;
    std::string inventoryObjPath;
};

using EccModeIntfDram = sdbusplus::server::object_t<
    sdbusplus::xyz::openbmc_project::Memory::server::MemoryECC>;

class NsmEccErrorCountsDram : public NsmSensor
{
  public:
    NsmEccErrorCountsDram(std::string& name, std::string& type,
                          std::shared_ptr<EccModeIntfDram> eccIntf,
                          std::string& inventoryObjPath);
    NsmEccErrorCountsDram() = default;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;

    void updateMetricOnSharedMemory() override;

  private:
    void updateReading(struct nsm_ECC_error_counts);
    /** @brief Publish the no-reading marker on both counts (D-Bus + shmem). */
    void publishTelemetryUnavailable();
    std::shared_ptr<EccModeIntfDram> eccIntf = nullptr;
    std::string inventoryObjPath;
};

class NsmMemCurrClockFreq : public NsmSensor
{
  public:
    NsmMemCurrClockFreq(const std::string& name, const std::string& type,
                        std::shared_ptr<DimmIntf> dimmIntf,
                        std::string inventoryObjPath,
                        NsmDevice* device = nullptr, bool priority = false);
    NsmMemCurrClockFreq() = default;

    std::optional<std::vector<uint8_t>>
        genRequestMsg(eid_t eid, uint8_t instanceId) override;
    uint8_t handleResponseMsg(const struct nsm_msg* responseMsg,
                              size_t responseLen) override;
    void updateMetricOnSharedMemory() override;

  private:
    void updateReading(const uint32_t& clockFreq);

    std::shared_ptr<DimmIntf> dimmIntf;
    std::string inventoryObjPath;
    // NST streaming: the GPU the frequency belongs to, which owns this
    // sensor and so outlives it; nullptr (no device given, or not a GPU):
    // the frequency is not streamed.
    const NsmDevice* nstDevice = nullptr;
    // NST streaming: how often this sensor is polled, in milliseconds
    // (nsm::nst::periodMs()), stated on the hertz record; 0: not stated.
    uint32_t nstPeriodMs = 0;
};

class NsmMemCapacity : public NsmMemoryCapacity
{
  public:
    NsmMemCapacity(const std::string& name, const std::string& type,
                   std::shared_ptr<DimmIntf> dimmIntf);
    NsmMemCapacity() = default;

  private:
    void updateReading(std::optional<uint32_t> maximumMemoryCapacity);
    std::shared_ptr<DimmIntf> dimmIntf;
};

class NsmMinMemoryClockLimit : public NsmObject
{
  public:
    NsmMinMemoryClockLimit(std::string& name, std::string& type,
                           std::shared_ptr<DimmIntf> dimmIntf);
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;

  private:
    std::shared_ptr<DimmIntf> dimmIntf;
};

class NsmMaxMemoryClockLimit : public NsmObject
{
  public:
    NsmMaxMemoryClockLimit(std::string& name, std::string& type,
                           std::shared_ptr<DimmIntf> dimmIntf);
    requester::Coroutine update(std::shared_ptr<NsmDevice> nsmDevice) override;

  private:
    std::shared_ptr<DimmIntf> dimmIntf;
};

} // namespace nsm
