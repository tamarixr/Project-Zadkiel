#pragma once
#include <cstdint>

namespace zadkiel {
enum class CorrectionColor { green, yellow, orange, red };
constexpr CorrectionColor correctionColor(unsigned ticks) {
    if (ticks <= 1) return CorrectionColor::green;
    if (ticks == 2) return CorrectionColor::yellow;
    if (ticks == 3) return CorrectionColor::orange;
    return CorrectionColor::red;
}
constexpr bool showCorrection(bool predicted, bool press, bool ordinary, bool scheduled,
                              std::uint64_t raw, std::uint64_t due, std::uint64_t delivered) {
    return predicted && press && ordinary && scheduled && due > raw &&
        due - raw <= 24 && delivered == due;
}
}
