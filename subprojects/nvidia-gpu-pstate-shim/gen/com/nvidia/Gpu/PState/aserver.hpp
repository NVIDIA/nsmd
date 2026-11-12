#pragma once
#include <com/nvidia/Gpu/PState/common.hpp>
#include <sdbusplus/async/server.hpp>
#include <sdbusplus/server/interface.hpp>
#include <sdbusplus/server/transaction.hpp>

#include <type_traits>

namespace sdbusplus::aserver::com::nvidia::gpu
{

namespace details
{
// forward declaration
template <typename Instance, typename Server>
class PState;
} // namespace details

template <typename Instance, typename Server = void>
struct PState :
    public std::conditional_t<
        std::is_void_v<Server>,
        sdbusplus::async::server_t<Instance, details::PState>,
        details::PState<Instance, Server>>
{
    using signal_action = sdbusplus::async::signal_action;

    template <typename... Args>
    PState(Args&&... args) :
        std::conditional_t<
            std::is_void_v<Server>,
            sdbusplus::async::server_t<Instance, details::PState>,
            details::PState<Instance, Server>>(std::forward<Args>(args)...)
    {}
};

namespace details
{

namespace server_details = sdbusplus::async::server::details;

template <typename Instance, typename Server>
class PState :
    public sdbusplus::common::com::nvidia::gpu::PState,
    protected server_details::server_context_friend
{
  public:
    using signal_action = sdbusplus::async::signal_action;

    explicit PState(const char* path,
                    signal_action act = signal_action::default_behavior) :
        _com_nvidia_gpu_PState_interface(_context(), path, interface, _vtable,
                                         this)
    {
        check_signal_action(act);
    }
    explicit PState(const sdbusplus::object_path& path,
                    signal_action act = signal_action::default_behavior) :
        PState(path.str.c_str(), act)
    {}

    PState(const char* path, [[maybe_unused]] PState::properties_t props,
           signal_action act = signal_action::default_behavior) :
        PState(path, act)
    {
        properties = props;
    }

    PState(const sdbusplus::object_path& path,
           [[maybe_unused]] PState::properties_t props,
           signal_action act = signal_action::default_behavior) :
        PState(path.str.c_str(), props, act)
    {}

    ~PState()
    {
        // Emit the counterpart of whichever 'added' signal was sent:
        // interfaces-removed if emit_added() ran, object-removed if
        // emit_object_added() ran, and nothing otherwise.
        emit_removed();
        if (sdbusplus_async_iface_signalstate_ ==
            signal_action::emit_object_added)
        {
            _context().emit_object_removed(
                _com_nvidia_gpu_PState_interface.path());
        }
    }

    /** Emit the 'object-added' signal, if not already sent.
     *
     *  Refused if this interface already sent 'interfaces-added', since
     *  sending both an object-level and an interface-level added signal
     *  for the same object is never correct.
     */
    void emit_object_added()
    {
        if (sdbusplus_async_iface_signalstate_ == signal_action::defer_emit &&
            !sdbusplus_async_iface_added_)
        {
            _context().emit_object_added(
                _com_nvidia_gpu_PState_interface.path());
            sdbusplus_async_iface_signalstate_ =
                signal_action::emit_object_added;
        }
    }

    /** Emit interface added. */
    void emit_added()
    {
        if (!sdbusplus_async_iface_added_ &&
            sdbusplus_async_iface_signalstate_ == signal_action::defer_emit)
        {
            _context().emit_interfaces_added(
                _com_nvidia_gpu_PState_interface.path(), {interface});
            sdbusplus_async_iface_added_ = true;
            sdbusplus_async_iface_signalstate_ = signal_action::emit_no_signals;
        }
    }

    /** Query if 'interfaces-added' already sent. */
    bool interfaces_added() const
    {
        return sdbusplus_async_iface_added_;
    }

    /** Emit interface removed. */
    void emit_removed()
    {
        if (sdbusplus_async_iface_added_)
        {
            _context().emit_interfaces_removed(
                _com_nvidia_gpu_PState_interface.path(), {interface});
            sdbusplus_async_iface_added_ = false;
        }
    }

    auto p_state() const
        requires server_details::has_get_property_nomsg<p_state_t, Instance>
    {
        return static_cast<const Instance*>(this)->get_property(p_state_t{});
    }
    auto p_state(sdbusplus::message_t& m) const
        requires server_details::has_get_property_msg<p_state_t, Instance>
    {
        return static_cast<const Instance*>(this)->get_property(p_state_t{}, m);
    }
    auto p_state() const noexcept
        requires(!server_details::has_get_property<p_state_t, Instance>)
    {
        static_assert(!server_details::has_get_property_missing_const<p_state_t,
                                                                      Instance>,
                      "Missing const on get_property(p_state_t)?");
        return properties.p_state;
    }

    template <bool EmitSignal = true, typename Arg = PStateType>
    void p_state(Arg&& new_value)
        requires server_details::has_set_property_nomsg<p_state_t, Instance,
                                                        PStateType>
    {
        bool changed = static_cast<Instance*>(this)->set_property(
            p_state_t{}, std::forward<Arg>(new_value));

        if (changed && EmitSignal)
        {
            _com_nvidia_gpu_PState_interface.property_changed("PState");
        }
    }

    template <bool EmitSignal = true, typename Arg = PStateType>
    void p_state(sdbusplus::message_t& m, Arg&& new_value)
        requires server_details::has_set_property_msg<p_state_t, Instance,
                                                      PStateType>
    {
        bool changed = static_cast<Instance*>(this)->set_property(
            p_state_t{}, m, std::forward<Arg>(new_value));

        if (changed && EmitSignal)
        {
            _com_nvidia_gpu_PState_interface.property_changed("PState");
        }
    }

    template <bool EmitSignal = true, typename Arg = PStateType>
    void p_state(Arg&& new_value)
        requires(
            !server_details::has_set_property<p_state_t, Instance, PStateType>)
    {
        static_assert(
            !server_details::has_get_property<p_state_t, Instance>,
            "Cannot create default set-property for 'p_state_t' with get-property overload.");

        bool changed = (new_value != properties.p_state);
        properties.p_state = std::forward<Arg>(new_value);

        if (changed && EmitSignal)
        {
            _com_nvidia_gpu_PState_interface.property_changed("PState");
        }
    }

  protected:
    properties_t properties{};

  private:
    /** @return the async context */
    sdbusplus::async::context& _context()
    {
        return server_details::server_context_friend::context<Server, PState>(
            this);
    }

    friend Server;

    // Long, unique member names to track signal state.
    sdbusplus::async::signal_action sdbusplus_async_iface_signalstate_ =
        sdbusplus::async::signal_action::defer_emit;
    bool sdbusplus_async_iface_added_ = false;

    /** Block manual emit_added().
     *
     *  Private: only the enclosing server may call this (friend Server
     *  above), after it sends 'object-added'.  The server owns the
     *  object-level emission (and its 'object-removed' pairing), so this
     *  silences the base entirely: a later manual emit_added() is refused
     *  and the destructor stays silent.
     */
    void block_emit_added()
    {
        if (sdbusplus_async_iface_signalstate_ == signal_action::defer_emit)
        {
            sdbusplus_async_iface_signalstate_ = signal_action::emit_no_signals;
        }
    }

    /** Check and run the action, mirroring sdbusplus::async::server. */
    void check_signal_action(signal_action act)
    {
        switch (act)
        {
            case signal_action::emit_object_added:
                if (!sdbusplus_async_iface_added_)
                {
                    _context().emit_object_added(
                        _com_nvidia_gpu_PState_interface.path());
                    sdbusplus_async_iface_signalstate_ =
                        signal_action::emit_object_added;
                }
                break;

            case signal_action::emit_interface_added:
                // Set up deferred state temporarily and then emit the
                // signal.  emit_added() transitions to emit_no_signals so
                // the destructor sends only 'interfaces-removed' (never
                // both removed signals).
                sdbusplus_async_iface_signalstate_ = signal_action::defer_emit;
                emit_added();
                break;

            case signal_action::defer_emit:
            case signal_action::default_behavior:
                // Resolve the placeholder default to the current behavior.
                sdbusplus_async_iface_signalstate_ = signal_action::defer_emit;
                break;

            case signal_action::emit_no_signals:
                sdbusplus_async_iface_signalstate_ =
                    signal_action::emit_no_signals;
                break;
        }
    }

    sdbusplus::server::interface_t _com_nvidia_gpu_PState_interface;

    static constexpr auto _property_typeid_p_state =
        utility::tuple_to_array(message::types::type_id<PStateType>());

    static int _callback_get_p_state(sd_bus*, const char*, const char*,
                                     const char*, sd_bus_message* reply,
                                     void* context,
                                     sd_bus_error* error [[maybe_unused]])
    {
        auto self = static_cast<PState*>(context);

        try
        {
            auto m = sdbusplus::message_t{reply};

            // Set up the transaction.
            sdbusplus::server::transaction::set_id(m);

            // Get property value and add to message.
            if constexpr (server_details::has_get_property_msg<p_state_t,
                                                               Instance>)
            {
                auto v = self->p_state(m);
                static_assert(std::is_convertible_v<decltype(v), PStateType>,
                              "Property doesn't convert to 'PStateType'.");
                m.append<PStateType>(std::move(v));
            }
            else
            {
                auto v = self->p_state();
                static_assert(std::is_convertible_v<decltype(v), PStateType>,
                              "Property doesn't convert to 'PStateType'.");
                m.append<PStateType>(std::move(v));
            }
        }
        catch (const std::exception&)
        {
            self->_context().get_bus().set_current_exception(
                std::current_exception());
            return -EINVAL;
        }

        return 1;
    }

    static int _callback_set_p_state(sd_bus*, const char*, const char*,
                                     const char*,
                                     sd_bus_message* value [[maybe_unused]],
                                     void* context [[maybe_unused]],
                                     sd_bus_error* error [[maybe_unused]])
    {
        auto self = static_cast<PState*>(context);

        try
        {
            auto m = sdbusplus::message_t{value};

            // Set up the transaction.
            sdbusplus::server::transaction::set_id(m);

            PStateType new_value;
            try
            {
                new_value = m.unpack<PStateType>();
            }
            catch (const sdbusplus::internal_exception_t& e)
            {
                return e.set_error(error);
            }

            // Get property value and add to message.
            if constexpr (server_details::has_set_property_msg<
                              p_state_t, Instance, PStateType>)
            {
                self->p_state(m, std::move(new_value));
            }
            else
            {
                self->p_state(std::move(new_value));
            }
        }
        catch (const std::exception&)
        {
            self->_context().get_bus().set_current_exception(
                std::current_exception());
            return -EINVAL;
        }

        return 1;
    }

    static constexpr sdbusplus::vtable_t _vtable[] = {
        vtable::start(),

        vtable::property("PState", _property_typeid_p_state.data(),
                         _callback_get_p_state, _callback_set_p_state,
                         vtable::property_::emits_change),

        vtable::end(),
    };
};

} // namespace details
} // namespace sdbusplus::aserver::com::nvidia::gpu
