#pragma once
#include <Geode/binding/PlayerCheckpoint.hpp>
#include <Geode/utils/cocos.hpp>
#include <deque>
#include <map>
#include <vector>
#include "ghost_prediction.hpp"
#include "native_restore.hpp"

namespace zadkiel::historical {
using namespace geode::prelude;
using ghost::Clock;
struct Snapshot {
    unsigned index;
    Ref<PlayerCheckpoint> checkpoint;
    std::map<int, bool> held;
    std::vector<std::uint64_t> observed;
    std::vector<bool> events;
};
static std::deque<Snapshot> history;
inline thread_local bool failed = false;
inline bool enabled() {
    return !failed && Mod::get()->getSettingValue<bool>("late-replay-audit");
}
inline void clear() { history.clear(); }
inline std::vector<std::uint64_t> observe(PlayerObject* p) {
    audit::Observation s;
    audit::player(s, p);
    if (!s.bounded) throw std::runtime_error("unbounded player state");
    return std::move(s.words);
}
inline void capture(PlayLayer& play, unsigned index) {
    if (!enabled() || ghost::failed || !ghost::guardsReady()) { clear(); return; }
    try {
        ghost::configure(true);
        auto deadline = Clock::now() + ghost::budget();
        if (play.m_gameState.m_isDualMode || !ghost::supported(play, deadline) || Mod::get()->getSettingValue<bool>("extended-modes")) {
            clear(); return;
        }
        if (!history.empty() && index != history.back().index + 2) clear();
        auto before = audit::capture(play, 0, false);
        auto attempts = play.m_attempts;
        auto jumps = play.m_jumps;
        auto seed = play.m_recordSeed;
        if (!before.bounded) { clear(); return; }
        Ref<PlayerCheckpoint> saved = PlayerCheckpoint::create();
        if (!saved.data()) { clear(); return; }
        play.m_player1->saveToCheckpoint(saved.data());
        auto after = audit::capture(play, 0, false);
        if (!after.bounded || after.words != before.words || after.command != before.command ||
            attempts != play.m_attempts || jumps != play.m_jumps || seed != play.m_recordSeed) {
            failed = true; clear();
            log::error("[Zadkiel] historical audit disabled: native save changed live state");
            return;
        }
        if (history.size() >= 9) history.pop_front();
        history.push_back({index, std::move(saved), play.m_player1->m_holdingButtons,
            observe(play.m_player1), {}});
    } catch (...) {
        failed = true; clear();
        log::error("[Zadkiel] historical audit disabled: checkpoint capture failed");
    }
}
inline void record(bool down, int button, bool p1, bool samePhase) {
    if (history.empty()) return;
    if (!samePhase || button != 1 || !p1 || history.back().events.size() >= 8) { clear(); return; }
    history.back().events.push_back(down);
}
inline bool load(PlayLayer& play, Snapshot const& saved) {
    if (!ghost::prepare(play) || ghost::unsupported || ghost::dead) return false;
    ghost::copy(*ghost::player, *play.m_player1);
    ghost::player->loadFromCheckpoint(saved.checkpoint.data());
    ghost::player->m_holdingButtons = saved.held;
    ghost::player->m_playEffects = false;
    ghost::player->setVisible(false);
    ghost::player->stopAllActions();
    return !ghost::unsupported && !ghost::dead && observe(ghost::player) == saved.observed;
}
inline void apply(bool down) {
    if (down) ghost::player->pushButton(PlayerButton::Jump);
    else ghost::player->releaseButton(PlayerButton::Jump);
}
inline Probe replay(PlayLayer& play, std::size_t start, bool down, bool moved, Clock::time_point deadline,
                    std::optional<restore::PlayerState>* candidateState = nullptr) {
    ghost::Scope scope;
    if (!load(play, history[start])) return Probe::unavailable;
    auto last = history.size()-1;
    for (std::size_t i = start; i < last; ++i) {
        if (Clock::now() >= deadline) return Probe::unavailable;
        if (moved && i == start) apply(down);
        for (bool event : history[i].events) apply(event);
        if (ghost::unsupported) return Probe::unavailable;
        if (ghost::dead) return Probe::dies;
        auto outcome = ghost::step(play);
        if (outcome != Probe::survives) return outcome;
        if (!moved && observe(ghost::player) != history[i+1].observed) return Probe::unavailable;
    }
    if (!moved) {
        if (observe(ghost::player) != observe(play.m_player1)) return Probe::unavailable;
        return Probe::survives;
    }
    if (candidateState) {
        *candidateState = restore::save(*ghost::player);
        if (!*candidateState || !(*candidateState)->stable || ghost::unsupported || ghost::dead) return Probe::unavailable;
    }
    auto horizon = ghost::horizon();
    for (unsigned i = 0; i < horizon; ++i) {
        if (Clock::now() >= deadline) return Probe::unavailable;
        auto outcome = ghost::step(play);
        if (outcome != Probe::survives) return outcome;
    }
    return Probe::survives;
}
inline void evaluate(PlayLayer& play, bool down) {
    if (!enabled() || ghost::failed || !ghost::guardsReady() || history.size() < 2 || !history.back().events.empty()) return;
    auto deadline = Clock::now() + ghost::budget();
    try {
        ghost::configure(true);
        if (play.m_gameState.m_isDualMode || !ghost::supported(play, deadline)) return;
        auto before = audit::capture(play, 0, false);
        auto jumps = play.m_jumps;
        auto attempts = play.m_attempts;
        auto seed = play.m_recordSeed;
        if (!before.bounded || observe(play.m_player1) != history.back().observed) return;
        auto unchanged = [&] {
            auto after = audit::capture(play, 0, false);
            return after.bounded && after.words == before.words && after.command == before.command &&
                play.m_jumps == jumps && play.m_attempts == attempts && play.m_recordSeed == seed;
        };
        auto max = std::min<std::size_t>(ghost::setting("late-window", 1, 8), history.size()-1);
        for (std::size_t depth=1; depth<=max; ++depth) {
            if (Clock::now() >= deadline) break;
            auto start = history.size()-1-depth;
            if (!history[start].events.empty()) break;
            auto held = history[start].held.find(static_cast<int>(PlayerButton::Jump));
            bool wasHeld = held != history[start].held.end() && held->second;
            if (wasHeld == down) break;
            auto baseline = replay(play, start, down, false, deadline);
            if (!unchanged()) { failed = ghost::failed = true; break; }
            if (baseline != Probe::survives) {
                log::info("[Zadkiel] historical_baseline mismatch depth={}", depth);
                break;
            }
            std::optional<restore::PlayerState> target;
            auto candidate = replay(play, start, down, true, deadline, restore::enabled() ? &target : nullptr);
            if (!unchanged()) { failed = ghost::failed = true; break; }
            if (Clock::now() >= deadline || candidate == Probe::unavailable) break;
            if (candidate == Probe::survives) {
                log::info("[Zadkiel] historical_candidate offset=-{} down={} (audit only)", depth, static_cast<int>(down));
                if (target && restore::enabled()) restore::preview(play, &*target);
                clear();
                return;
            }
        }
        if (failed) {
            clear();
            log::error("[Zadkiel] historical audit disabled: live observation changed");
        }
    } catch (...) {
        failed = ghost::failed = true; clear();
        log::error("[Zadkiel] historical audit disabled: replay failed");
    }
}
}
