/*
 * SPDX-FileCopyrightText: Copyright (c) 2023-2024 NVIDIA CORPORATION &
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

#include "config.h"

#include "common/event.hpp"
#include "eventManager.hpp"
#include "eventTypeHandlers.hpp"
#include "instance_id.hpp"
#include "nsmDbusIfaceOverride/nsmLogDumpOnDemand.hpp"
#include "nsmDevice.hpp"
#include "nsmMsghandler.hpp"
#include "nsmRawCommandHandler.hpp"
#include "nsmServiceReadyInterface.hpp"
#include "requester/mctp_endpoint_discovery.hpp"
#include "sensorManager.hpp"
#include "socket_handler.hpp"
#include "socket_manager.hpp"
#ifdef ENABLE_NST
#include "nst/nstKnobBridge.hpp"
#include "nst/nstParticipant.hpp"
#include "nst/nstReadout.hpp"
#endif

#include <err.h>
#include <getopt.h>

#include <phosphor-logging/lg2.hpp>
#include <phosphor-logging/log.hpp>
#include <sdbusplus/asio/connection.hpp>
#include <sdbusplus/asio/object_server.hpp>
#include <sdbusplus/bus.hpp>
#include <sdbusplus/server.hpp>
#include <sharedMemCommon.hpp>
#ifdef NVIDIA_SHMEM
#include <tal.hpp>
#endif

#include <iostream>

using namespace phosphor::logging;

void optionUsage(void)
{
    std::cerr << "Usage: nsmd [options]\n";
    std::cerr << "Options:\n";
    std::cerr << " [--verbose] - would enable verbosity\n";
}

int main(int argc, char** argv)
{
    bool verbose = false;
    int argflag;
    static struct option long_options[] = {{"verbose", no_argument, 0, 'v'},
                                           {"help", no_argument, 0, 'h'},
                                           {0, 0, 0, 0}};

    while ((argflag = getopt_long(argc, argv, "hvr", long_options, nullptr)) >=
           0)
    {
        switch (argflag)
        {
            case 'h':
                optionUsage();
                exit(EXIT_FAILURE);
                break;
            case 'v':
                verbose = true;
                break;
            default:
                exit(EXIT_FAILURE);
        }
    }

    if (verbose)
    {
        lg2::info("start nsmd\n");
    }

    try
    {
        boost::asio::io_context io;
        auto systemBus = std::make_shared<sdbusplus::asio::connection>(io);
        sdbusplus::asio::object_server objServer(systemBus);

        auto bus = sdbusplus::bus::new_default();
        common::Event event;
        event.set_watchdog(true);
        bus.attach_event(static_cast<sdeventplus::Event&>(event).get(),
                         SD_EVENT_PRIORITY_NORMAL);
        sdbusplus::server::manager::manager rootObjManager(bus, "/");
        sdbusplus::server::manager::manager inventoryObjManager(
            bus, "/xyz/openbmc_project/inventory");

        bus.request_name("xyz.openbmc_project.NSM");
#ifdef ENABLE_NST
        // The NST participant object (com.nvidia.Telemetry.Nst.Participant)
        // is on the bus from here on, before the TAL namespace init creates
        // the module: Stopped, Reason LibraryNotReady. A participant is
        // never invisible to the object mapper (owner rule, 19 Nov 2026).
        // readout() first: it owns the ObjectManager that covers the path.
        nsm::nst::readout();
        nsm::nst::participant();
#endif
        nsm::InstanceIdDb instanceIdDb;
        mctp_socket::Manager sockManager;
        nsm::EventManager eventManager;
        // corresponding to a UUID there could be multiple occurance of same eid
        // with different medium types.
        std::multimap<uuid_t, std::tuple<eid_t, MctpMedium, MctpBinding>>
            eidTable;

        requester::Handler<requester::Request> reqHandler(event, instanceIdDb,
                                                          sockManager, verbose);

#ifdef MCTP_IN_KERNEL
        mctp_socket::InKernelHandler sockHandler(
            event, reqHandler, eventManager, sockManager, verbose);
#else
        mctp_socket::DaemonHandler sockHandler(event, reqHandler, eventManager,
                                               sockManager, verbose);
#endif

        reqHandler.setSocketHandler(&sockHandler);

        nsm::NsmDeviceTable nsmDevices;

        // Initialize the singleton instance
        nsm::NsmServiceReadyIntf::initialize(bus, "/xyz/openbmc_project/NSM",
                                             nsmDevices);

        // Initialize the singleton instance for on demand logging of critical
        // logs
        nsm::NsmLogDumpTracker::initialize(bus, "/xyz/openbmc_project/NSM");
        sdbusplus::server::manager::manager sensorsObjManager(
            bus, "/xyz/openbmc_project/sensors");

        nsm::NsmMessageHandler::initialize(reqHandler);
        auto nsmMsgHandler = nsm::NsmMessageHandler::getSharedInstance();

        mctp::MctpDiscovery::initialize(bus, sockHandler, nsmMsgHandler,
                                        eidTable, nsmDevices, objServer);

        // Initialize the SensorManager before getting its instance
        nsm::SensorManagerImpl::initialize(bus, event, reqHandler, instanceIdDb,
                                           objServer, eidTable, nsmDevices,
                                           sockManager, verbose);

        nsm::NsmRawCommandHandler::initialize(bus,
                                              "/xyz/openbmc_project/NSM/Raw");

        std::unique_ptr<nsm::EventHandler> eventHandlers[] = {
            std::make_unique<nsm::EventType0Handler>(),
            std::make_unique<nsm::EventType1Handler>(),
            std::make_unique<nsm::EventType3Handler>(),
            std::make_unique<nsm::EventType4Handler>(),
            std::make_unique<nsm::EventType5Handler>(),
        };
        for (auto& handler : eventHandlers)
        {
            auto type = handler->nsmType();
            eventManager.registerHandler(type, std::move(handler));
        }

#ifdef NVIDIA_SHMEM
        // Initialize TAL
        nsm_shmem_utils::SharedMemoryManager::initTALNamespace();
        /*    if
           (tal::TelemetryAggregator::namespaceInit(tal::ProcessType::Producer,
                                                        "nsmd"))
            {
                lg2::info("Initialized tal from nsmd.");
            }*/
#endif
#ifdef ENABLE_NST
        // Device read-out: subscribe once to the NST module's
        // device changes, delivered on this loop through the poster, and
        // publish Telemetry.Nst.Device objects under
        // /xyz/openbmc_project/telemetry/nst/devices. After the TAL
        // namespace init above; the module replays the devices it holds.
        // A failure here (the D-Bus manager or the poster could not be
        // created) leaves nsmd running without the read-out objects: no
        // streaming, nsmd itself unaffected.
        try
        {
            nsm::nst::readout().start(nsm::nst::loopPost());
            // Participant object (published above): from here it follows
            // the module's lifecycle read-out, Role Producer.
            nsm::nst::participant().start(nsm::nst::loopPost());
        }
        catch (const std::exception& e)
        {
            lg2::error("NST: device read-out not started: {ERR}", "ERR",
                       e.what());
        }
#endif

        return event.loop();
    }
    catch (const std::exception& e)
    {
        lg2::error("Exception: {HANDLER_EXCEPTION}", "HANDLER_EXCEPTION",
                   e.what());
        exit(EXIT_FAILURE);
    }
    catch (const std::error_condition& e)
    {
        lg2::error("Exception: {HANDLER_EXCEPTION}", "HANDLER_EXCEPTION",
                   e.message());
        exit(EXIT_FAILURE);
    }
    exit(EXIT_SUCCESS);
}
