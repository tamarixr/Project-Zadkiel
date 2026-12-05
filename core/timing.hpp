#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <unordered_set>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace zadkiel {
using Tick = std::int64_t;
struct Input {
    std::uint64_t id{};
    Tick tick{};
    int button{};
    bool player2{}, pressed{};
    double timestamp{}, subtick{};
    bool operator==(Input const&) const = default;
};
enum class Outcome { alive, dead, complete };
enum class Result { unchanged, corrected, noSurvivor, budgetAbort, unavailable };
struct Config {
    int early = 3, late = 3, horizon = 24, rewind = 32;
    bool allowLate = false, longestFallback = false;
    std::chrono::nanoseconds budget = std::chrono::microseconds(500);
};
struct Decision {
    Result result = Result::unavailable;
    Tick chosen{};
    int tried{}, survived{};
    std::vector<Input> inputs;
};

template<class State> class History {
    struct Entry { Tick tick; State state; };
    std::vector<std::optional<Entry>> entries;
    std::optional<Tick> newest;
public:
    explicit History(std::size_t capacity) : entries(capacity) {
        if (!capacity) throw std::invalid_argument("empty history");
    }
    void clear() { for (auto& e : entries) e.reset(); newest.reset(); }
    void put(Tick tick, State const& state) {
        if (tick < 0 || (newest && tick != *newest + 1))
            throw std::invalid_argument("nonconsecutive snapshot");
        entries[static_cast<std::size_t>(tick) % entries.size()] = Entry{tick, state};
        newest = tick;
    }
    State const* get(Tick tick) const {
        if (tick < 0) return nullptr;
        auto const& e = entries[static_cast<std::size_t>(tick) % entries.size()];
        return e && e->tick == tick ? &e->state : nullptr;
    }
};

inline bool ordered(Input const& a, Input const& b) {
    if (a.tick != b.tick) return a.tick < b.tick;
    if (a.subtick != b.subtick) return a.subtick < b.subtick;
    return a.id < b.id;
}

inline std::vector<Tick> candidates(Tick raw, Config const& c) {
    std::vector<Tick> out{raw};
    for (int d = 1; d <= std::max(c.early, c.allowLate ? c.late : 0); ++d) {
        if (d <= c.early && raw <= std::numeric_limits<Tick>::max() - d) out.push_back(raw + d);
        if (c.allowLate && d <= c.late && d <= raw) out.push_back(raw - d);
    }
    return out;
}

// State is an owned value; the adapter must not reference live game objects.
template<class State, class Step, class Clock = std::chrono::steady_clock>
Decision search(History<State> const& history, Tick now, std::span<Input const> recorded,
                std::uint64_t inputId, Config const& c, Step step) {
    Decision out;
    if (now < 0 || c.early < 0 || c.late < 0 || c.rewind < 0 || c.horizon < 1 ||
        c.early > 4096 || c.late > 4096 || c.rewind > 4096 || c.horizon > 4096 ||
        now > std::numeric_limits<Tick>::max() - 8192) return out;
    std::unordered_set<std::uint64_t> ids;
    for (auto const& e : recorded) {
        if (e.tick < 0 || e.tick > std::numeric_limits<Tick>::max() - 8192 ||
            !std::isfinite(e.timestamp) || !std::isfinite(e.subtick) ||
            e.subtick < 0 || e.subtick >= 1 || !ids.insert(e.id).second) return out;
    }
    auto target = std::find_if(recorded.begin(), recorded.end(), [&](auto const& e){ return e.id == inputId; });
    if (target == recorded.end() || target->tick < 0 || target->tick > now) return out;
    out.chosen = target->tick;
    out.inputs.assign(recorded.begin(), recorded.end());
    auto deadline = Clock::now() + c.budget;
    std::optional<Decision> best;
    auto abort = [&]{ out.result = Result::budgetAbort; return out; };
    auto pair = recorded.end();
    if (target->pressed) {
        for (auto it = recorded.begin(); it != recorded.end(); ++it) {
            if (it->player2 != target->player2 || it->button != target->button || !ordered(*target, *it)) continue;
            if (pair == recorded.end() || ordered(*it, *pair)) pair = it;
        }
        if (pair != recorded.end() && pair->pressed) pair = recorded.end();
    }
    for (auto chosen : candidates(target->tick, c)) {
        if (Clock::now() >= deadline) return abort();
        Tick start = std::min({now, target->tick, chosen});
        if (now - start > c.rewind) continue;
        auto saved = history.get(start);
        if (!saved) continue;
        auto events = out.inputs;
        auto& changed = events[static_cast<std::size_t>(target - recorded.begin())];
        changed.tick = chosen;
        if (pair != recorded.end()) {
            auto shifted = pair->tick + (chosen - target->tick);
            if (shifted < 0) continue;
            events[static_cast<std::size_t>(pair - recorded.begin())].tick = shifted;
        }
        auto movedTarget = changed;
        std::sort(events.begin(), events.end(), ordered);
        // Never reorder another event on the same button around the moved event.
        bool invalid = false;
        for (auto const& e : recorded) {
            if (e.id == target->id || e.player2 != target->player2 || e.button != target->button ||
                (pair != recorded.end() && e.id == pair->id)) continue;
            if (ordered(e, *target) != ordered(e, movedTarget)) { invalid = true; break; }
            if (pair != recorded.end()) {
                auto movedPair = *pair; movedPair.tick += chosen - target->tick;
                if (ordered(e, *pair) != ordered(e, movedPair)) { invalid = true; break; }
            }
        }
        if (invalid) continue;
        ++out.tried;
        State state = *saved;
        Tick end = std::max(chosen, now) + c.horizon;
        int survived = 0;
        bool success = true;
        auto first = std::lower_bound(events.begin(), events.end(), start,
            [](Input const& e, Tick t){ return e.tick < t; });
        for (Tick t = start; t < end; ++t) {
            if (Clock::now() >= deadline) return abort();
            auto last = first;
            while (last != events.end() && last->tick == t) ++last;
            auto status = step(state, t, std::span<Input const>{first, last});
            if (Clock::now() >= deadline) return abort();
            first = last;
            if (status == Outcome::dead) { success = false; break; }
            ++survived;
            if (status == Outcome::complete) break;
        }
        Decision d{chosen == target->tick ? Result::unchanged : Result::corrected,
                   chosen, out.tried, survived, std::move(events)};
        if (success) return d;
        if (!best || d.survived > best->survived) best = std::move(d);
    }
    if (!out.tried) return out;
    out.result = Result::noSurvivor;
    if (best && c.longestFallback) {
        best->result = Result::noSurvivor;
        best->tried = out.tried;
        return *best;
    }
    return out;
}
}
