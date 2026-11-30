// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.
#include "stel-config.h"

#include "stel_worker.hpp"

#include <linux/capability.h>
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include <com/nvidia/STEL/Archive/common.hpp>
#include <com/nvidia/STEL/common.hpp>
#include <com/nvidia/STEL/error.hpp>
#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/message.hpp>
#include <xyz/openbmc_project/Collection/DeleteAll/common.hpp>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace nsm::stel
{
namespace
{
using STEL = sdbusplus::common::com::nvidia::STEL;
using Archive = sdbusplus::common::com::nvidia::stel::Archive;
using DeleteAll =
    sdbusplus::common::xyz::openbmc_project::collection::DeleteAll;
using Message = std::shared_ptr<sdbusplus::message_t>;
using Json = nlohmann::json;

constexpr uint64_t snapshotMetadataBytes = 64 * 1024;
constexpr uint64_t retryUsec = 5'000'000;
const std::string collectorPath = std::string(STEL::namespace_path::value) +
                                  "/" + STEL::namespace_path::collector;

static void check(int status, const char* operation)
{
    if (status < 0)
    {
        throw std::system_error(-status, std::generic_category(), operation);
    }
}

static void logFailure(const char* operation, const char* detail) noexcept
{
    lg2::warning("STEL {OPERATION}: {DETAIL}", "OPERATION", operation, "DETAIL",
                 detail);
}

static void replyError(sd_bus_message* request,
                       const Worker::Result& result) noexcept
{
    const char* name = "xyz.openbmc_project.Common.Error.Unavailable";
    if (result.error == "InvalidArgument")
    {
        name = "xyz.openbmc_project.Common.Error.InvalidArgument";
    }
    else if (result.error == "QuotaExceeded" || result.error == "ReclaimExport")
    {
        name = sdbusplus::error::com::nvidia::stel::QuotaExceeded::errName;
    }
    int rc = sd_bus_reply_method_errorf(request, name, "%s",
                                        result.detail.c_str());
    if (rc < 0)
    {
        logFailure("error reply", std::strerror(-rc));
    }
}

class Recorder
{
  public:
    Recorder(sd_bus* bus, sd_event* event, Config config) :
        bus(bus), storage(event, std::move(config))
    {
        check(sd_event_add_time_relative(event, &retryTimer, CLOCK_MONOTONIC,
                                         retryUsec, 0, retry, this),
              "STEL retry timer");
        check(sd_event_source_set_enabled(retryTimer, SD_EVENT_OFF),
              "STEL disable retry");
        storage.ready = [this] { reportedUnavailable = false; };
        storage.stopped = [this] {
            snapshot.reset();
            scheduleRetry();
        };
        storage.failed = [this](const std::string& detail) {
            if (!reportedUnavailable)
            {
                logFailure("storage unavailable", detail.c_str());
                reportedUnavailable = true;
            }
            scheduleRetry();
        };
    }

    ~Recorder()
    {
        sd_event_source_unref(retryTimer);
    }

    void start()
    {
        static const sd_bus_vtable recordVtable[] = {
            SD_BUS_VTABLE_START(0),
            SD_BUS_METHOD("AppendRecord", "oaya{sv}", "", append, 0),
            SD_BUS_PROPERTY("UnconfirmedWrites", "t", getUnconfirmedWrites, 0,
                            SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
            SD_BUS_VTABLE_END};
        static const sd_bus_vtable clearVtable[] = {
            SD_BUS_VTABLE_START(0),
            SD_BUS_METHOD("DeleteAll", "", "", clear, 0), SD_BUS_VTABLE_END};
        static const sd_bus_vtable archiveVtable[] = {
            SD_BUS_VTABLE_START(0),
            SD_BUS_METHOD("OpenSnapshot", "u", "h", openSnapshot, 0),
            SD_BUS_VTABLE_END};

        check(sd_bus_add_object_manager(bus, nullptr,
                                        STEL::namespace_path::value),
              "STEL object manager");
        check(sd_bus_add_object_vtable(bus, nullptr, collectorPath.c_str(),
                                       STEL::interface, recordVtable, this),
              "STEL append interface");
        check(sd_bus_add_object_vtable(bus, nullptr, collectorPath.c_str(),
                                       DeleteAll::interface, clearVtable, this),
              "STEL clear interface");
        check(sd_bus_add_object_vtable(bus, nullptr, collectorPath.c_str(),
                                       Archive::interface, archiveVtable, this),
              "STEL archive interface");
        check(sd_bus_match_signal(bus, nullptr, "org.freedesktop.DBus",
                                  "/org/freedesktop/DBus",
                                  "org.freedesktop.DBus", "NameOwnerChanged",
                                  ownerChanged, this),
              "STEL snapshot owner watch");
        check(sd_bus_request_name(bus, STEL::default_service, 0),
              "STEL service name");
        check(sd_bus_emit_object_added(bus, collectorPath.c_str()),
              "STEL announce interfaces");
        storage.start();
    }

  private:
    struct Export
    {
        std::string owner;
        uint32_t id;
        bool pending = true;
        bool abandoned = false;
        bool finishing = false;
    };

    static int append(sd_bus_message* message, void* context,
                      sd_bus_error* error)
    {
        if (sd_bus_query_sender_privilege(message, CAP_SYS_ADMIN) <= 0)
        {
            return sd_bus_error_set_const(error, SD_BUS_ERROR_ACCESS_DENIED,
                                          "STEL append requires privilege");
        }
        auto& self = *static_cast<Recorder*>(context);
        try
        {
            sdbusplus::message_t request(message);
            sdbusplus::message::object_path source;
            std::vector<uint8_t> wire;
            Metadata metadata;
            request.read(source, wire, metadata);
            if (source.str == "/" ||
                !metadata
                     .try_emplace("GPU_INVENTORY_PATH", std::move(source.str))
                     .second)
            {
                throw std::invalid_argument("Invalid or duplicate STEL source");
            }
            Store::validateRecord(wire, metadata);
            if (!self.storage.submit("Append",
                                     {{"Wire", Json::binary(std::move(wire))},
                                      {"Metadata", encodeMetadata(metadata)}},
                                     [&self](Worker::Result result) {
                if (!result)
                {
                    self.recordUnconfirmedWrite(result.detail.c_str());
                    return;
                }
                const auto* storageId = result.value.get_ptr<const uint64_t*>();
                if (storageId == nullptr || *storageId == 0)
                {
                    self.recordUnconfirmedWrite(
                        "STEL worker returned an invalid storage ID");
                }
            }))
            {
                replyError(message, {{}, "Unavailable", "STEL storage busy"});
                return 1;
            }
            const int rc = sd_bus_reply_method_return(message, nullptr);
            if (rc < 0)
            {
                logFailure("append acceptance reply", std::strerror(-rc));
            }
        }
        catch (const std::invalid_argument& failure)
        {
            replyError(message, {{}, "InvalidArgument", failure.what()});
        }
        catch (const std::exception& failure)
        {
            replyError(message, {{}, "Unavailable", failure.what()});
        }
        return 1;
    }

    static int getUnconfirmedWrites(sd_bus*, const char*, const char*,
                                    const char*, sd_bus_message* reply,
                                    void* context, sd_bus_error*)
    {
        const auto& self = *static_cast<Recorder*>(context);
        return sd_bus_message_append(reply, "t", self.unconfirmedWrites);
    }

    void recordUnconfirmedWrite(const char* detail) noexcept
    {
        logFailure("accepted record write unconfirmed", detail);
        if (unconfirmedWrites != std::numeric_limits<uint64_t>::max())
        {
            ++unconfirmedWrites;
            const int rc = sd_bus_emit_properties_changed(
                bus, collectorPath.c_str(), STEL::interface,
                "UnconfirmedWrites", nullptr);
            if (rc < 0)
            {
                logFailure("notify unconfirmed writes", std::strerror(-rc));
            }
        }
    }

    static int clear(sd_bus_message* message, void* context,
                     sd_bus_error* error)
    {
        if (sd_bus_query_sender_privilege(message, CAP_SYS_ADMIN) <= 0)
        {
            return sd_bus_error_set_const(error, SD_BUS_ERROR_ACCESS_DENIED,
                                          "STEL clear requires privilege");
        }
        auto& self = *static_cast<Recorder*>(context);
        try
        {
            auto request = std::make_shared<sdbusplus::message_t>(message);
            if (!self.storage.submit("ClearHistory", Json::object(),
                                     [request](Worker::Result result) {
                if (!result)
                {
                    replyError(request->get(), result);
                    return;
                }
                const int rc = sd_bus_reply_method_return(request->get(),
                                                          nullptr);
                if (rc < 0)
                {
                    logFailure("clear reply", std::strerror(-rc));
                }
            }))
            {
                replyError(message, {{}, "Unavailable", "STEL storage busy"});
            }
        }
        catch (const std::exception& failure)
        {
            replyError(message, {{}, "Unavailable", failure.what()});
        }
        return 1;
    }

    static int openSnapshot(sd_bus_message* message, void* context,
                            sd_bus_error* error)
    {
        if (sd_bus_query_sender_privilege(message, CAP_SYS_ADMIN) <= 0)
        {
            return sd_bus_error_set_const(error, SD_BUS_ERROR_ACCESS_DENIED,
                                          "STEL export requires privilege");
        }
        auto& self = *static_cast<Recorder*>(context);
        if (self.snapshot || !self.storage.available())
        {
            replyError(message, {{}, "Unavailable", "STEL export busy"});
            return 1;
        }
        try
        {
            uint32_t id = 0;
            check(sd_bus_message_read(message, "u", &id),
                  "STEL export arguments");
            const auto* owner = sd_bus_message_get_sender(message);
            if (owner == nullptr || id == 0)
            {
                throw std::invalid_argument("Invalid STEL export arguments");
            }
            auto request = std::make_shared<sdbusplus::message_t>(message);
            self.snapshot = Export{owner, id};
            if (!self.storage.submit("Snapshot", {{"Id", id}},
                                     [&self, request](Worker::Result result) {
                if (!result)
                {
                    self.snapshot.reset();
                    replyError(request->get(), result);
                    return;
                }
                self.snapshot->pending = false;
                if (self.snapshot->abandoned ||
                    sd_bus_reply_method_return(request->get(), "h",
                                               result.snapshotFd) < 0)
                {
                    self.snapshot->abandoned = true;
                    self.scheduleRetry();
                }
            }))
            {
                self.snapshot.reset();
                replyError(message, {{}, "Unavailable", "STEL storage busy"});
            }
        }
        catch (const std::invalid_argument& failure)
        {
            self.snapshot.reset();
            replyError(message, {{}, "InvalidArgument", failure.what()});
        }
        catch (const std::exception& failure)
        {
            self.snapshot.reset();
            replyError(message, {{}, "Unavailable", failure.what()});
        }
        return 1;
    }

    void finish()
    {
        if (!snapshot || snapshot->pending || snapshot->finishing)
        {
            return;
        }
        snapshot->finishing = true;
        try
        {
            if (storage.submit("Finish", {{"Id", snapshot->id}},
                               [this](Worker::Result result) {
                if (result)
                {
                    snapshot.reset();
                }
                else
                {
                    snapshot->finishing = false;
                    scheduleRetry();
                }
            }))
            {
                return;
            }
        }
        catch (...)
        {
            snapshot->finishing = false;
            throw;
        }
        snapshot->finishing = false;
        scheduleRetry();
    }

    static int ownerChanged(sd_bus_message* message, void* context,
                            sd_bus_error*)
    {
        auto& self = *static_cast<Recorder*>(context);
        if (!self.snapshot)
        {
            return 0;
        }
        const char* name = nullptr;
        const char* previous = nullptr;
        const char* next = nullptr;
        if (sd_bus_message_read(message, "sss", &name, &previous, &next) > 0 &&
            self.snapshot->owner == name && next[0] == '\0')
        {
            self.snapshot->abandoned = true;
            try
            {
                self.finish();
            }
            catch (const std::system_error& error)
            {
                logFailure("finish snapshot on caller exit", error.what());
                self.scheduleRetry();
            }
            catch (...)
            {
                std::terminate();
            }
        }
        return 0;
    }

    static int retry(sd_event_source*, uint64_t, void* context)
    {
        auto& self = *static_cast<Recorder*>(context);
        try
        {
            if (!self.storage.available())
            {
                self.storage.start();
            }
            if (self.snapshot && self.snapshot->abandoned)
            {
                self.finish();
            }
        }
        catch (const std::system_error& error)
        {
            logFailure("storage retry", error.what());
        }
        catch (...)
        {
            std::terminate();
        }
        if (!self.storage.available() ||
            (self.snapshot && self.snapshot->abandoned))
        {
            self.scheduleRetry();
        }
        return 0;
    }

    void scheduleRetry() noexcept
    {
        int enabled = 0;
        int rc = sd_event_source_get_enabled(retryTimer, &enabled);
        if (rc >= 0 && enabled == SD_EVENT_OFF)
        {
            rc = sd_event_source_set_time_relative(retryTimer, retryUsec);
            if (rc >= 0)
            {
                rc = sd_event_source_set_enabled(retryTimer, SD_EVENT_ONESHOT);
            }
        }
        if (rc < 0)
        {
            logFailure("schedule storage retry", std::strerror(-rc));
        }
    }

    sd_bus* bus;
    sd_event_source* retryTimer = nullptr;
    bool reportedUnavailable = false;
    uint64_t unconfirmedWrites = 0;
    std::optional<Export> snapshot;
    Worker storage;
};
} // namespace
} // namespace nsm::stel

int main(int argc, char** argv)
{
    using namespace nsm::stel;
    try
    {
        sigset_t signals;
        sigemptyset(&signals);
        sigaddset(&signals, SIGCHLD);
        check(sigprocmask(SIG_BLOCK, &signals, nullptr) < 0 ? -errno : 0,
              "STEL block SIGCHLD");
        sd_event* rawEvent = nullptr;
        check(sd_event_default(&rawEvent), "STEL event loop");
        const std::unique_ptr<sd_event, decltype(&sd_event_unref)> event(
            rawEvent, sd_event_unref);
        check(sd_event_set_signal_exit(event.get(), true), "STEL signal exit");
        sd_bus* rawBus = nullptr;
        check(sd_bus_default_system(&rawBus), "STEL system bus");
        const std::unique_ptr<sd_bus, decltype(&sd_bus_unref)> bus(
            rawBus, sd_bus_unref);
        check(sd_bus_attach_event(bus.get(), event.get(), 0),
              "STEL attach bus to event loop");
#ifdef STEL_RECORDER_TEST_CONFIG
        const std::filesystem::path fixtureRoot = "/dev/shm";
        const std::filesystem::path path = argc == 2 ? argv[1] : "";
        const auto relativePath = path.lexically_relative(fixtureRoot);
        const auto first = relativePath.empty()
                               ? std::string{}
                               : relativePath.begin()->string();
        const auto canonicalParent =
            std::filesystem::weakly_canonical(path.parent_path());
        if (path != path.lexically_normal() ||
            canonicalParent != path.parent_path() ||
            (first != "stel-split-smoke" &&
             !first.starts_with("fdr-export-test-")))
        {
            throw std::invalid_argument(
                "Expected one private /dev/shm fixture path");
        }
        Config config{.path = path,
                      .requiredMount = fixtureRoot,
                      .historyBytes = 262144,
                      .highWaterBytes = 245760,
                      .exportBytes = 0,
                      .totalBytes = 262144 + 32768 + snapshotMetadataBytes,
                      .segmentBytes = 32768,
                      .filesystemReserveBytes = 65536,
                      .externalExports = true};
#else
        (void)argv;
        if (argc != 1)
        {
            throw std::invalid_argument(
                "STEL service does not accept arguments");
        }
        Config config{
            .path = STEL_STORE_PATH,
            .requiredMount = STEL_REQUIRED_MOUNT,
            .historyBytes = STEL_HISTORY_BYTES,
            .highWaterBytes = STEL_HIGH_WATER_BYTES,
            .exportBytes = 0,
            .totalBytes = uint64_t{STEL_HISTORY_BYTES} + STEL_SEGMENT_BYTES +
                          snapshotMetadataBytes,
            .segmentBytes = STEL_SEGMENT_BYTES,
            .filesystemReserveBytes = STEL_FILESYSTEM_RESERVE_BYTES,
            .fdrTelemetryReclaimHelper = STEL_FDR_TELEMETRY_RECLAIM_HELPER,
            .externalExports = true};
#endif
        Recorder recorder(bus.get(), event.get(), std::move(config));
        recorder.start();
        const int status = sd_event_loop(event.get());
        check(status, "STEL event loop");
        return status;
    }
    catch (const std::exception& error)
    {
        logFailure("startup failed", error.what());
        return 1;
    }
}
