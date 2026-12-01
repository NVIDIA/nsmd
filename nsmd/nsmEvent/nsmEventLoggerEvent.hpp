// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#pragma once

#include "nsmEvent.hpp"
#include "stateChangeLogger.hpp"

#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace nsm
{

class NsmDevice;

/** Receives complete GPU inline records. No subsequent device download occurs.
 */
class NsmEventLoggerEvent : public NsmEvent
{
  public:
    NsmEventLoggerEvent(const std::string& name, const std::string& type,
                        const std::string& staticDeviceKey,
                        const std::string& originOfCondition,
                        std::weak_ptr<NsmDevice> device);

    int handle(eid_t eid, NsmType type, NsmEventId eventId,
               const nsm_msg* event, size_t eventLen) final;

  private:
    struct Record
    {
        std::vector<uint8_t> wire;
        size_t sourceOffset = 0;
        size_t sourceLength = 0;
        uint8_t flags = 0;
        uint16_t sequence = 0;
        uint16_t recordCount = 0;
        eid_t eid = 0;
        std::string deviceUuid;
        std::string mctpUuid;
        uint64_t receiptRealtimeMs = 0;
        uint64_t receiptMonotonicUs = 0;
    };

    // Per-receiver context retained by outstanding D-Bus callbacks.
    struct ReceiverState : StateChangeLogger
    {
        std::string staticDeviceKey;
        std::string originOfCondition;
        uint64_t submissionFailures = 0;
        uint64_t receiverStartMonotonicUs = 0;
    };

    std::shared_ptr<ReceiverState> state;
    std::weak_ptr<NsmDevice> device;

    using Metadata = std::map<std::string, std::variant<std::string, uint64_t>>;

    static Metadata buildMetadata(const ReceiverState& state,
                                  const Record& record);

    // Each asynchronous D-Bus call owns its serialized bytes. The completion
    // callback keeps receiver state alive without retaining the device.
    static void submit(std::shared_ptr<ReceiverState> state, Record record);
    static void submissionResult(const std::shared_ptr<ReceiverState>& state,
                                 eid_t eid, bool accepted,
                                 const char* localFailure = nullptr);
};

} // namespace nsm
