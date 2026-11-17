#pragma once
#include <sdbusplus/exception.hpp>
#include <sdbusplus/message.hpp>
#include <sdbusplus/utility/dedup_variant.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace sdbusplus::common::com::nvidia::gpu
{

struct DriverState
{
    static constexpr auto interface = "com.nvidia.Gpu.DriverState";

    enum class DriverStateType
    {
        Unknown,
        NotLoaded,
        Loaded,
    };

    struct properties_t
    {
        DriverStateType driver_state = DriverStateType::Unknown;

        /** Unpack properties from a map-like (name to PropertiesVariant). */
        template <typename M>
        static properties_t unpack(const M&);

        /** The interface class type which owns this properties_t. */
        using interface_type = DriverState;
        /** True if this properties_t can be used as a JSON-serializable
         *  "plain data" extension on an event. */
        static constexpr bool is_extension = true;
    };

    using PropertiesVariant =
        sdbusplus::utility::dedup_variant_t<DriverStateType>;

    struct driver_state_t
    {
        static constexpr auto name = "DriverState";
        using value_type = DriverStateType;
        driver_state_t() = default;
        explicit driver_state_t(value_type) {}
    };

    struct property_names
    {
        static constexpr auto driver_state = driver_state_t::name;
    };

    /** @brief Convert a string to an appropriate enum value.
     *  @param[in] s - The string to convert in the form of
     *                 "com.nvidia.Gpu.DriverState.<value name>"
     *  @return - The enum value.
     *
     *  @note Throws if string is not a valid mapping.
     */
    static DriverStateType
        convertDriverStateTypeFromString(const std::string& s);

    /** @brief Convert a string to an appropriate enum value.
     *  @param[in] s - The string to convert in the form of
     *                 "com.nvidia.Gpu.DriverState.<value name>"
     *  @return - The enum value or std::nullopt
     */
    static std::optional<DriverStateType>
        convertStringToDriverStateType(const std::string& s) noexcept;

    /** @brief Convert an enum value to a string.
     *  @param[in] e - The enum to convert to a string.
     *  @return - The string conversion in the form of
     *            "com.nvidia.Gpu.DriverState.<value name>"
     */
    static std::string convertDriverStateTypeToString(DriverStateType e);
};

/** JSON serialization for DriverState::properties_t. */
void to_json(nlohmann::json& j, const DriverState::properties_t& v);
void from_json(const nlohmann::json& j, DriverState::properties_t& v);

/* Specialization of sdbusplus::common::convertForMessage
 * for enum-type DriverState::DriverStateType.
 *
 * This converts from the enum to a constant string representing the enum.
 *
 * @param[in] e - Enum value to convert.
 * @return string representing the name for the enum value.
 */
inline std::string convertForMessage(DriverState::DriverStateType e)
{
    return DriverState::convertDriverStateTypeToString(e);
}

/** JSON serialization for enum-type DriverState::DriverStateType */
void to_json(nlohmann::json& j, DriverState::DriverStateType e);
void from_json(const nlohmann::json& j, DriverState::DriverStateType& e);

namespace details
{
using namespace std::literals::string_view_literals;

/** String to enum mapping for DriverState::DriverStateType */
inline constexpr std::array mappingDriverStateDriverStateType = {
    std::make_tuple("com.nvidia.Gpu.DriverState.DriverStateType.Unknown"sv,
                    DriverState::DriverStateType::Unknown),
    std::make_tuple("com.nvidia.Gpu.DriverState.DriverStateType.NotLoaded"sv,
                    DriverState::DriverStateType::NotLoaded),
    std::make_tuple("com.nvidia.Gpu.DriverState.DriverStateType.Loaded"sv,
                    DriverState::DriverStateType::Loaded),
};
} //  namespace details

inline auto
    DriverState::convertStringToDriverStateType(const std::string& s) noexcept
    -> std::optional<DriverStateType>
{
    auto i =
        std::find_if(std::begin(details::mappingDriverStateDriverStateType),
                     std::end(details::mappingDriverStateDriverStateType),
                     [&s](auto& e) { return s == std::get<0>(e); });

    if (std::end(details::mappingDriverStateDriverStateType) == i)
    {
        return std::nullopt;
    }
    else
    {
        return std::get<1>(*i);
    }
}

inline auto DriverState::convertDriverStateTypeFromString(const std::string& s)
    -> DriverStateType
{
    auto r = convertStringToDriverStateType(s);

    if (!r)
    {
        throw std::invalid_argument("InvalidEnumString: " + s);
    }
    else
    {
        return *r;
    }
}

inline std::string
    DriverState::convertDriverStateTypeToString(DriverState::DriverStateType v)
{
    auto i =
        std::find_if(std::begin(details::mappingDriverStateDriverStateType),
                     std::end(details::mappingDriverStateDriverStateType),
                     [v](auto& e) { return v == std::get<1>(e); });

    if (i == std::end(details::mappingDriverStateDriverStateType))
    {
        /* C++17-compatible equivalent of `std::to_underlying(v)` (C++23)
         * so the shim stays compilable under any cpp_std from c++17 up,
         * matching the oldest sdbusplus this static library may link
         * against in the openbmc-build-scripts docker image. */
        throw std::invalid_argument(std::to_string(
            static_cast<std::underlying_type_t<DriverState::DriverStateType>>(
                v)));
    }
    return std::string(std::get<0>(*i));
}

template <typename M>
inline auto DriverState::properties_t::unpack(const M& m)
    -> DriverState::properties_t
{
    properties_t result;
    for (const auto& [property, value] : m)
    {
        std::visit([&](auto v) {
            if (property == "DriverState")
            {
                if constexpr (std::is_same_v<std::decay_t<decltype(v)>,
                                             DriverStateType>)
                {
                    result.driver_state = v;
                    return;
                }
                else
                {
                    throw std::runtime_error("UnpackPropertyError wrongType: " +
                                             std::string(property));
                }
            }
        }, value);
    }
    return result;
}

} // namespace sdbusplus::common::com::nvidia::gpu

namespace sdbusplus::message::details
{
template <>
struct convert_from_string<
    common::com::nvidia::gpu::DriverState::DriverStateType>
{
    static auto op(const std::string& value) noexcept
    {
        return common::com::nvidia::gpu::DriverState::
            convertStringToDriverStateType(value);
    }
};

template <>
struct convert_to_string<common::com::nvidia::gpu::DriverState::DriverStateType>
{
    static std::string
        op(common::com::nvidia::gpu::DriverState::DriverStateType value)
    {
        return common::com::nvidia::gpu::DriverState::
            convertDriverStateTypeToString(value);
    }
};
} // namespace sdbusplus::message::details
