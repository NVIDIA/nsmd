#include <com/nvidia/Gpu/PState/server.hpp>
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

auto PState::pState() const -> PStateType
{
    return _pState;
}

int PState::_callback_get_PState(sd_bus* /*bus*/, const char* /*path*/,
                                 const char* /*interface*/,
                                 const char* /*property*/,
                                 sd_bus_message* reply, void* context,
                                 sd_bus_error* error)
{
    auto o = static_cast<PState*>(context);

    try
    {
        return sdbusplus::sdbuspp::property_callback(
            reply, o->get_bus().getInterface(), error,
            std::function([=]() { return o->pState(); }));
    }
    catch (const std::exception&)
    {
        o->get_bus().set_current_exception(std::current_exception());
        return 1;
    }
}

auto PState::pState(PStateType value, bool skipSignal) -> PStateType
{
    if (_pState != value)
    {
        _pState = value;
        if (!skipSignal)
        {
            _com_nvidia_gpu_PState_interface.property_changed("PState");
        }
    }

    return _pState;
}

auto PState::pState(PStateType val) -> PStateType
{
    return pState(val, false);
}

int PState::_callback_set_PState(sd_bus* /*bus*/, const char* /*path*/,
                                 const char* /*interface*/,
                                 const char* /*property*/,
                                 sd_bus_message* value, void* context,
                                 sd_bus_error* error)
{
    auto o = static_cast<PState*>(context);

    try
    {
        return sdbusplus::sdbuspp::property_callback(
            value, o->get_bus().getInterface(), error,
            std::function(
                [=](PStateType&& arg) { o->pState(std::move(arg)); }));
    }
    catch (const std::exception&)
    {
        o->get_bus().set_current_exception(std::current_exception());
        return 1;
    }
}

namespace details
{
namespace PState
{
static const auto _property_PState = utility::tuple_to_array(
    message::types::type_id<
        ::sdbusplus::common::com::nvidia::gpu::PState::PStateType>());
}
} // namespace details

void PState::setPropertyByName(const std::string& _name,
                               const PropertiesVariant& val, bool skipSignal)
{
    if (_name == "PState")
    {
        auto& v = std::get<PStateType>(val);
        pState(v, skipSignal);
        return;
    }
}

auto PState::getPropertyByName(const std::string& _name) -> PropertiesVariant
{
    if (_name == "PState")
    {
        return pState();
    }

    return PropertiesVariant();
}

const vtable_t PState::_vtable[] = {
    vtable::start(),

    vtable::property("PState", details::PState::_property_PState.data(),
                     _callback_get_PState, _callback_set_PState,
                     vtable::property_::emits_change),

    vtable::end()};

} // namespace sdbusplus::server::com::nvidia::gpu

namespace sdbusplus::common::com::nvidia::gpu
{
void to_json(nlohmann::json& j, PState::PStateType e)
{
    j = sdbusplus::message::convert_to_string(e);
}

void from_json(const nlohmann::json& j, PState::PStateType& e)
{
    auto value = sdbusplus::message::convert_from_string<PState::PStateType>(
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
void to_json(nlohmann::json& j, const PState::properties_t& v)
{
    j = nlohmann::json{
        {"PState", v.p_state},
    };
}

void from_json(const nlohmann::json& j, PState::properties_t& v)
{
    if (j.contains("PState"))
    {
        j.at("PState").get_to(v.p_state);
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

template void extend<common::com::nvidia::gpu::PState::properties_t>(
    std::map<std::string, std::string>&, std::string_view,
    const common::com::nvidia::gpu::PState::properties_t&);
} // namespace sdbusplus::exception::details
