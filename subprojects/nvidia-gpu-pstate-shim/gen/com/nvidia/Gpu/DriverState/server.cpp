#include <com/nvidia/Gpu/DriverState/server.hpp>
#include <nlohmann/json.hpp>
#include <sdbusplus/exception.hpp>
#include <sdbusplus/sdbus.hpp>
#include <sdbusplus/sdbuspp_support/server.hpp>
#include <sdbusplus/server.hpp>

#include <exception>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>

namespace sdbusplus::server::com::nvidia::gpu
{

auto DriverState::driverState() const -> DriverStateType
{
    return _driverState;
}

int DriverState::_callback_get_DriverState(sd_bus* /*bus*/,
                                           const char* /*path*/,
                                           const char* /*interface*/,
                                           const char* /*property*/,
                                           sd_bus_message* reply, void* context,
                                           sd_bus_error* error)
{
    auto o = static_cast<DriverState*>(context);

    try
    {
        return sdbusplus::sdbuspp::property_callback(
            reply, o->get_bus().getInterface(), error,
            std::function([=]() { return o->driverState(); }));
    }
    catch (const std::exception&)
    {
        o->get_bus().set_current_exception(std::current_exception());
        return 1;
    }
}

auto DriverState::driverState(DriverStateType value, bool skipSignal)
    -> DriverStateType
{
    if (_driverState != value)
    {
        _driverState = value;
        if (!skipSignal)
        {
            _com_nvidia_gpu_DriverState_interface.property_changed(
                "DriverState");
        }
    }

    return _driverState;
}

auto DriverState::driverState(DriverStateType val) -> DriverStateType
{
    return driverState(val, false);
}

int DriverState::_callback_set_DriverState(sd_bus* /*bus*/,
                                           const char* /*path*/,
                                           const char* /*interface*/,
                                           const char* /*property*/,
                                           sd_bus_message* value, void* context,
                                           sd_bus_error* error)
{
    auto o = static_cast<DriverState*>(context);

    try
    {
        return sdbusplus::sdbuspp::property_callback(
            value, o->get_bus().getInterface(), error,
            std::function([=](DriverStateType&& arg) {
            o->driverState(std::move(arg));
        }));
    }
    catch (const std::exception&)
    {
        o->get_bus().set_current_exception(std::current_exception());
        return 1;
    }
}

namespace details
{
namespace DriverState
{
static const auto _property_DriverState = utility::tuple_to_array(
    message::types::type_id<
        ::sdbusplus::common::com::nvidia::gpu::DriverState::DriverStateType>());
}
} // namespace details

void DriverState::setPropertyByName(const std::string& _name,
                                    const PropertiesVariant& val,
                                    bool skipSignal)
{
    if (_name == "DriverState")
    {
        auto& v = std::get<DriverStateType>(val);
        driverState(v, skipSignal);
        return;
    }
}

auto DriverState::getPropertyByName(const std::string& _name)
    -> PropertiesVariant
{
    if (_name == "DriverState")
    {
        return driverState();
    }

    return PropertiesVariant();
}

const vtable_t DriverState::_vtable[] = {
    vtable::start(),

    vtable::property("DriverState",
                     details::DriverState::_property_DriverState.data(),
                     _callback_get_DriverState, _callback_set_DriverState,
                     vtable::property_::emits_change),

    vtable::end()};

} // namespace sdbusplus::server::com::nvidia::gpu

namespace sdbusplus::common::com::nvidia::gpu
{
void to_json(nlohmann::json& j, DriverState::DriverStateType e)
{
    j = sdbusplus::message::convert_to_string(e);
}

void from_json(const nlohmann::json& j, DriverState::DriverStateType& e)
{
    auto value =
        sdbusplus::message::convert_from_string<DriverState::DriverStateType>(
            j.get<std::string>());
    if (!value)
    {
        throw std::invalid_argument("InvalidEnumString: from_json");
    }
    e = *value;
}
} // namespace sdbusplus::common::com::nvidia::gpu

namespace sdbusplus::common::com::nvidia::gpu
{
void to_json(nlohmann::json& j, const DriverState::properties_t& v)
{
    j = nlohmann::json{
        {"DriverState", v.driver_state},
    };
}

void from_json(const nlohmann::json& j, DriverState::properties_t& v)
{
    if (j.contains("DriverState"))
    {
        j.at("DriverState").get_to(v.driver_state);
    }
}
} // namespace sdbusplus::common::com::nvidia::gpu

namespace sdbusplus::exception::details
{
template <typename T>
void extend(std::map<std::string, std::string>& extensions,
            std::string_view interface, const T& v)
    requires has_interface_type<T>
{
    extensions[std::string(interface)] = nlohmann::json(v).dump();
}

template void extend<common::com::nvidia::gpu::DriverState::properties_t>(
    std::map<std::string, std::string>&, std::string_view,
    const common::com::nvidia::gpu::DriverState::properties_t&);
} // namespace sdbusplus::exception::details
