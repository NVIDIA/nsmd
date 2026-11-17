#pragma once
#include <systemd/sd-bus.h>

#include <com/nvidia/Gpu/DriverState/common.hpp>
#include <sdbusplus/sdbus.hpp>
#include <sdbusplus/server.hpp>

#include <limits>
#include <map>
#include <string>

namespace sdbusplus::server::com::nvidia::gpu
{

class DriverState : public sdbusplus::common::com::nvidia::gpu::DriverState
{
  public:
    /* Define all of the basic class operations:
     *     Not allowed:
     *         - Default constructor to avoid nullptrs.
     *         - Copy operations due to internal unique_ptr.
     *         - Move operations due to 'this' being registered as the
     *           'context' with sdbus.
     *     Allowed:
     *         - Destructor.
     */
    DriverState() = delete;
    DriverState(const DriverState&) = delete;
    DriverState& operator=(const DriverState&) = delete;
    DriverState(DriverState&&) = delete;
    DriverState& operator=(DriverState&&) = delete;
    virtual ~DriverState() = default;

    /** @brief Constructor to put object onto bus at a dbus path.
     *  @param[in] bus - Bus to attach to.
     *  @param[in] path - Path to attach at.
     */
    DriverState(sdbusplus::bus_t& bus, const char* path) :
        _com_nvidia_gpu_DriverState_interface(bus, path, interface, _vtable,
                                              this),
        _sdbusplus_bus(bus)
    {}

    /* object_path ctor overload intentionally removed: nsmd only ever
     * constructs this type via the (bus, const char*) overload, and the
     * sdbusplus found on PATH for this build does not expose the
     * top-level `sdbusplus::object_path` alias used by newer sdbus++
     * code generators. */

    /** @brief Constructor to initialize the object from a map of
     *         properties.
     *
     *  @param[in] bus - Bus to attach to.
     *  @param[in] path - Path to attach at.
     *  @param[in] vals - Map of property name to value for initialization.
     */
    DriverState(sdbusplus::bus_t& bus, const char* path,
                const std::map<std::string, PropertiesVariant>& vals,
                bool skipSignal = false) : DriverState(bus, path)
    {
        for (const auto& v : vals)
        {
            setPropertyByName(v.first, v.second, skipSignal);
        }
    }

    /* Second object_path ctor overload intentionally removed — see note
     * above. */

    /** Get value of DriverState */
    virtual DriverStateType driverState() const;
    /** Set value of DriverState with option to skip sending signal */
    virtual DriverStateType driverState(DriverStateType value, bool skipSignal);
    /** Set value of DriverState */
    virtual DriverStateType driverState(DriverStateType value);

    /** @brief Sets a property by name.
     *  @param[in] _name - A string representation of the property name.
     *  @param[in] val - A variant containing the value to set.
     */
    void setPropertyByName(const std::string& _name,
                           const PropertiesVariant& val,
                           bool skipSignal = false);

    /** @brief Gets a property by name.
     *  @param[in] _name - A string representation of the property name.
     *  @return - A variant containing the value of the property.
     */
    PropertiesVariant getPropertyByName(const std::string& _name);

    /** @brief Emit interface added */
    void emit_added()
    {
        _com_nvidia_gpu_DriverState_interface.emit_added();
    }

    /** @brief Emit interface removed */
    void emit_removed()
    {
        _com_nvidia_gpu_DriverState_interface.emit_removed();
    }

    /** @return the bus instance */
    sdbusplus::bus_t& get_bus()
    {
        return _sdbusplus_bus;
    }

  private:
    /** @brief sd-bus callback for get-property 'DriverState' */
    static int _callback_get_DriverState(sd_bus*, const char*, const char*,
                                         const char*, sd_bus_message*, void*,
                                         sd_bus_error*);
    /** @brief sd-bus callback for set-property 'DriverState' */
    static int _callback_set_DriverState(sd_bus*, const char*, const char*,
                                         const char*, sd_bus_message*, void*,
                                         sd_bus_error*);

    static const vtable_t _vtable[];
    sdbusplus::server::interface_t _com_nvidia_gpu_DriverState_interface;
    sdbusplus::bus_t& _sdbusplus_bus;

    DriverStateType _driverState = DriverStateType::Unknown;
};

} // namespace sdbusplus::server::com::nvidia::gpu

#ifndef SDBUSPP_REMOVE_DEPRECATED_NAMESPACE
namespace sdbusplus::com::nvidia::Gpu::server
{

using sdbusplus::common::com::nvidia::gpu::convertForMessage;
using sdbusplus::server::com::nvidia::gpu::DriverState;

} // namespace sdbusplus::com::nvidia::Gpu::server
#endif
