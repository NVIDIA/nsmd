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

struct PState
{
    static constexpr auto interface = "com.nvidia.Gpu.PState";

    enum class PStateType
    {
        Unknown,
        NotApplicable,
        P0,
        P1,
        P2,
        P3,
        P4,
        P5,
        P6,
        P7,
        P8,
        P9,
        P10,
        P11,
        P12,
        P13,
        P14,
        P15,
    };

    struct properties_t
    {
        PStateType p_state = PStateType::Unknown;

        /** Unpack properties from a map-like (name to PropertiesVariant). */
        template <typename M>
        static properties_t unpack(const M&);

        /** The interface class type which owns this properties_t. */
        using interface_type = PState;
        /** True if this properties_t can be used as a JSON-serializable
         *  "plain data" extension on an event. */
        static constexpr bool is_extension = true;
    };

    using PropertiesVariant = sdbusplus::utility::dedup_variant_t<PStateType>;

    struct p_state_t
    {
        static constexpr auto name = "PState";
        using value_type = PStateType;
        p_state_t() = default;
        explicit p_state_t(value_type) {}
    };

    struct property_names
    {
        static constexpr auto p_state = p_state_t::name;
    };

    /** @brief Convert a string to an appropriate enum value.
     *  @param[in] s - The string to convert in the form of
     *                 "com.nvidia.Gpu.PState.<value name>"
     *  @return - The enum value.
     *
     *  @note Throws if string is not a valid mapping.
     */
    static PStateType convertPStateTypeFromString(const std::string& s);

    /** @brief Convert a string to an appropriate enum value.
     *  @param[in] s - The string to convert in the form of
     *                 "com.nvidia.Gpu.PState.<value name>"
     *  @return - The enum value or std::nullopt
     */
    static std::optional<PStateType>
        convertStringToPStateType(const std::string& s) noexcept;

    /** @brief Convert an enum value to a string.
     *  @param[in] e - The enum to convert to a string.
     *  @return - The string conversion in the form of
     *            "com.nvidia.Gpu.PState.<value name>"
     */
    static std::string convertPStateTypeToString(PStateType e);
};

/** JSON serialization for PState::properties_t. */
void to_json(nlohmann::json& j, const PState::properties_t& v);
void from_json(const nlohmann::json& j, PState::properties_t& v);

/* Specialization of sdbusplus::common::convertForMessage
 * for enum-type PState::PStateType.
 *
 * This converts from the enum to a constant string representing the enum.
 *
 * @param[in] e - Enum value to convert.
 * @return string representing the name for the enum value.
 */
inline std::string convertForMessage(PState::PStateType e)
{
    return PState::convertPStateTypeToString(e);
}

/** JSON serialization for enum-type PState::PStateType */
void to_json(nlohmann::json& j, PState::PStateType e);
void from_json(const nlohmann::json& j, PState::PStateType& e);

namespace details
{
using namespace std::literals::string_view_literals;

/** String to enum mapping for PState::PStateType */
inline constexpr std::array mappingPStatePStateType = {
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.Unknown"sv,
                    PState::PStateType::Unknown),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.NotApplicable"sv,
                    PState::PStateType::NotApplicable),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P0"sv,
                    PState::PStateType::P0),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P1"sv,
                    PState::PStateType::P1),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P2"sv,
                    PState::PStateType::P2),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P3"sv,
                    PState::PStateType::P3),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P4"sv,
                    PState::PStateType::P4),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P5"sv,
                    PState::PStateType::P5),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P6"sv,
                    PState::PStateType::P6),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P7"sv,
                    PState::PStateType::P7),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P8"sv,
                    PState::PStateType::P8),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P9"sv,
                    PState::PStateType::P9),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P10"sv,
                    PState::PStateType::P10),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P11"sv,
                    PState::PStateType::P11),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P12"sv,
                    PState::PStateType::P12),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P13"sv,
                    PState::PStateType::P13),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P14"sv,
                    PState::PStateType::P14),
    std::make_tuple("com.nvidia.Gpu.PState.PStateType.P15"sv,
                    PState::PStateType::P15),
};
} //  namespace details

inline auto PState::convertStringToPStateType(const std::string& s) noexcept
    -> std::optional<PStateType>
{
    auto i = std::find_if(std::begin(details::mappingPStatePStateType),
                          std::end(details::mappingPStatePStateType),
                          [&s](auto& e) { return s == std::get<0>(e); });

    if (std::end(details::mappingPStatePStateType) == i)
    {
        return std::nullopt;
    }
    else
    {
        return std::get<1>(*i);
    }
}

inline auto PState::convertPStateTypeFromString(const std::string& s)
    -> PStateType
{
    auto r = convertStringToPStateType(s);

    if (!r)
    {
        throw std::invalid_argument("InvalidEnumString: " + s);
    }
    else
    {
        return *r;
    }
}

inline std::string PState::convertPStateTypeToString(PState::PStateType v)
{
    auto i = std::find_if(std::begin(details::mappingPStatePStateType),
                          std::end(details::mappingPStatePStateType),
                          [v](auto& e) { return v == std::get<1>(e); });

    if (i == std::end(details::mappingPStatePStateType))
    {
        /* C++17-compatible equivalent of `std::to_underlying(v)` (C++23)
         * so the shim stays compilable under any cpp_std from c++17 up,
         * matching the oldest sdbusplus this static library may link
         * against in the openbmc-build-scripts docker image. */
        throw std::invalid_argument(std::to_string(
            static_cast<std::underlying_type_t<PState::PStateType>>(v)));
    }
    return std::string(std::get<0>(*i));
}

template <typename M>
inline auto PState::properties_t::unpack(const M& m) -> PState::properties_t
{
    properties_t result;
    for (const auto& [property, value] : m)
    {
        std::visit([&](auto v) {
            if (property == "PState")
            {
                if constexpr (std::is_same_v<std::decay_t<decltype(v)>,
                                             PStateType>)
                {
                    result.p_state = v;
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
struct convert_from_string<common::com::nvidia::gpu::PState::PStateType>
{
    static auto op(const std::string& value) noexcept
    {
        return common::com::nvidia::gpu::PState::convertStringToPStateType(
            value);
    }
};

template <>
struct convert_to_string<common::com::nvidia::gpu::PState::PStateType>
{
    static std::string op(common::com::nvidia::gpu::PState::PStateType value)
    {
        return common::com::nvidia::gpu::PState::convertPStateTypeToString(
            value);
    }
};
} // namespace sdbusplus::message::details
