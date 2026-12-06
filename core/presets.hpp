#pragma once
#include <array>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>

namespace zadkiel {
struct Profile {
    bool enabled{};
    int window{}, horizon{}, budget{}, features{};
    constexpr bool operator==(Profile const&) const = default;
};
struct Preset {
    std::string_view name;
    Profile values;
};
inline constexpr std::array presets{
    Preset{"Off", {false,0,24,2,0}},
    Preset{"Precision", {true,3,24,3,0}},
    Preset{"Balanced", {true,6,32,5,31}},
    Preset{"Strong", {true,12,48,8,31}},
    Preset{"Wide", {true,24,64,10,31}}
};
inline constexpr bool valid(Profile p) {
    return p.window >= 0 && p.window <= 24 && p.horizon >= 1 && p.horizon <= 120 &&
        p.budget >= 1 && p.budget <= 10 && p.features >= 0 && p.features <= 31;
}
inline constexpr int presetIndex(Profile p) {
    for (unsigned i=0; i<presets.size(); ++i)
        if (p == presets[i].values) return static_cast<int>(i);
    return -1;
}
inline std::string encodeProfile(Profile p) {
    return std::to_string(p.enabled) + ":" + std::to_string(p.window) + ":" +
        std::to_string(p.horizon) + ":" + std::to_string(p.budget) + ":" + std::to_string(p.features);
}
inline std::optional<Profile> decodeProfile(std::string_view raw) {
    std::array<int,5> values{};
    for (unsigned i=0; i<values.size(); ++i) {
        auto sep = raw.find(':');
        if ((i+1 == values.size()) != (sep == std::string_view::npos)) return std::nullopt;
        auto token = raw.substr(0,sep);
        if (token.empty()) return std::nullopt;
        auto end = token.data()+token.size();
        auto parsed = std::from_chars(token.data(), end, values[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
        if (sep != std::string_view::npos) raw.remove_prefix(sep+1);
    }
    Profile p{values[0] == 1,values[1],values[2],values[3],values[4]};
    if ((values[0] != 0 && values[0] != 1) || !valid(p)) return std::nullopt;
    return p;
}
}
