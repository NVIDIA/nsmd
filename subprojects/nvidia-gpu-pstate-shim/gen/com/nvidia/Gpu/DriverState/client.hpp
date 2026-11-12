#pragma once
#include <com/nvidia/Gpu/DriverState/common.hpp>
#include <sdbusplus/async/client.hpp>
#include <sdbusplus/async/execution.hpp>

#include <type_traits>
#include <variant>

namespace sdbusplus::client::com::nvidia::gpu
{

namespace details
{
// forward declaration
template <typename Client, typename Proxy>
class DriverState;
} // namespace details

/** Alias class so we can use the client in both a client_t aggregation
 *  and individually.
 *
 *  sdbusplus::async::client_t<DriverState>() or
 *  DriverState() both construct an equivalent instance.
 */
template <typename Client = void, typename Proxy = void>
struct DriverState :
    public std::conditional_t<std::is_void_v<Client>,
                              sdbusplus::async::client_t<details::DriverState>,
                              details::DriverState<Client, Proxy>>
{
    template <typename... Args>
    DriverState(Args&&... args) :
        std::conditional_t<std::is_void_v<Client>,
                           sdbusplus::async::client_t<details::DriverState>,
                           details::DriverState<Client, Proxy>>(
            std::forward<Args>(args)...)
    {}
};

namespace details
{

template <typename Client, typename Proxy>
class DriverState :
    public sdbusplus::common::com::nvidia::gpu::DriverState,
    private sdbusplus::async::client::details::client_context_friend
{
  public:
    friend Client;
    template <typename, typename>
    friend struct sdbusplus::client::com::nvidia::gpu::DriverState;

    // Delete default constructor as these should only be constructed
    // indirectly through sdbusplus::async::client_t.
    DriverState() = delete;

    /** Get value of DriverState
     *  The currently-known driver-loaded state of the GPU. The consumer
     * publishing this property is responsible for keeping it fresh; stale
     * values must be replaced with `Unknown` once the last-known reading falls
     * outside the publisher's freshness window.
     */
    auto driver_state()
    {
        return proxy.template get_property<DriverStateType>(context(),
                                                            "DriverState");
    }

    /** Set value of DriverState
     *  The currently-known driver-loaded state of the GPU. The consumer
     * publishing this property is responsible for keeping it fresh; stale
     * values must be replaced with `Unknown` once the last-known reading falls
     * outside the publisher's freshness window.
     */
    auto driver_state(auto value)
    {
        return proxy.template set_property<DriverStateType>(
            context(), "DriverState", std::forward<decltype(value)>(value));
    }

    auto properties()
    {
        return proxy.template get_all_properties<PropertiesVariant>(context()) |
               sdbusplus::async::execution::then(
                   [](auto&& v) { return properties_t::unpack(v); });
    }

  private:
    // Conversion constructor from proxy used by client_t.
    explicit constexpr DriverState(Proxy p) : proxy(p.interface(interface)) {}

    sdbusplus::async::context& context()
    {
        return sdbusplus::async::client::details::client_context_friend::
            context<Client, DriverState>(this);
    }

    decltype(std::declval<Proxy>().interface(interface)) proxy = {};
};

} // namespace details

} // namespace sdbusplus::client::com::nvidia::gpu
