#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace zadkiel {
inline constexpr float commandDeltaSeconds = 1.f / 240.f;
inline constexpr float nativePlayerDelta = 60.f * commandDeltaSeconds;

inline bool ordinaryNativePlayerDelta(float dt) {
    return std::isfinite(dt) && std::abs(dt - nativePlayerDelta) <= nativePlayerDelta * 0.02f;
}
class CommandClock {
    unsigned expected{};
    unsigned start{};
    unsigned consecutive{};
    bool open{};
    bool normal{};
public:
    void reset() { expected = start = consecutive = 0; open = normal = false; }
    bool begin(unsigned index, float dt, bool half, float warp) {
        if (open || index != expected) consecutive = 0;
        start = index;
        open = true;
        normal = !half && std::isfinite(dt) && std::abs(dt - 1.f / 240.f) < 0.000001f &&
            std::abs(warp - 1.f) < 0.000001f && index <= std::numeric_limits<unsigned>::max() - 2;
        if (!normal) consecutive = 0;
        return normal && consecutive >= 3;
    }
    bool end(unsigned index) {
        bool full = open && normal && index == start + 2;
        expected = index;
        if (full) { if (consecutive < 3) ++consecutive; }
        else consecutive = 0;
        open = normal = false;
        return full;
    }
};
struct DeferredButton {
    std::uint64_t due{};
    int button{};
    bool down{}, player1{};
    std::uint64_t raw{};
    bool predicted{};
};
class DelayQueue {
    std::array<DeferredButton, 64> events{};
    std::size_t count{};
public:
    bool push(DeferredButton event) {
        if (count == events.size() || (count && event.due < events[count-1].due)) return false;
        events[count++] = event;
        return true;
    }
    bool empty() const { return count == 0; }
    bool hasDue(std::uint64_t tick) const { return count && events[0].due <= tick; }
    void clear() { count = 0; }
    template<class F> void drain(std::uint64_t tick, F deliver) {
        while (count && events[0].due <= tick) {
            auto event = events[0];
            for (std::size_t i = 1; i < count; ++i) events[i-1] = events[i];
            --count;
            deliver(event);
        }
    }
};
}
