#pragma once
#include "ghost_prediction.hpp"
#include "../core/trajectory.hpp"

namespace zadkiel::trajectory {
using namespace geode::prelude;
static TrajectoryCheck check;
inline thread_local unsigned signature = 0;
inline unsigned mode(PlayerObject* p) {
    if (!p) return 0;
    return 1u | (p->m_isShip << 1) | (p->m_isBall << 2) | (p->m_isBird << 3) |
        (p->m_isDart << 4) | (p->m_isRobot << 5) | (p->m_isSpider << 6) |
        (p->m_isSwing << 7) | (p->m_isUpsideDown << 8);
}
inline bool enabled() {
    return Mod::get()->getSettingValue<bool>("trajectory-audit") ||
        Mod::get()->getSettingValue<bool>("require-trajectory");
}
inline std::vector<std::uint64_t> observe(PlayerObject* first, PlayerObject* second) {
    audit::Observation s;
    audit::player(s, first);
    audit::player(s, second);
    if (!s.bounded) throw std::runtime_error("unbounded trajectory");
    return std::move(s.words);
}
inline bool allowsCorrection() {
    return !Mod::get()->getSettingValue<bool>("require-trajectory") || check.consecutive >= 8;
}
inline void arm(PlayLayer& play, std::uint64_t sequence) {
    if (!enabled() || ghost::failed || !ghost::guardsReady()) { check.reset(); return; }
    unsigned current = mode(play.m_player1) |
        (mode(play.m_gameState.m_isDualMode ? play.m_player2 : nullptr) << 9) |
        (Mod::get()->getSettingValue<bool>("basic-interactions") << 18) |
        (Mod::get()->getSettingValue<bool>("static-slopes") << 19) |
        (Mod::get()->getSettingValue<bool>("portal-boundaries") << 20) |
        (Mod::get()->getSettingValue<bool>("extended-modes") << 21);
    if (signature != current) { check.reset(); signature = current; }
    if (sequence % 16 != 0) return;
    auto deadline = ghost::Clock::now() + ghost::budget();
    ghost::configure();
    try {
        if (!ghost::supported(play, deadline)) { check.reset(); return; }
        auto before = audit::capture(play, 0, false);
        auto jumps = play.m_jumps;
        auto attempts = play.m_attempts;
        auto seed = play.m_recordSeed;
        if (!before.bounded || ghost::Clock::now() >= deadline) return;
        std::optional<std::vector<std::uint64_t>> predicted;
        {
            ghost::Scope scope;
            if (ghost::copyPlayers(play) && ghost::step(play) == Probe::survives)
                predicted = observe(ghost::player, ghost::dual ? ghost::player2 : nullptr);
        }
        auto after = audit::capture(play, 0, false);
        if (!after.bounded || before.words != after.words || before.command != after.command ||
            before.step != after.step || play.m_jumps != jumps || play.m_attempts != attempts ||
            play.m_recordSeed != seed) {
            ghost::failed = true;
            check.reset();
            log::error("[Zadkiel] prediction disabled: trajectory probe changed live observation");
            return;
        }
        if (predicted && ghost::Clock::now() < deadline)
            check.arm(sequence, std::move(*predicted));
        else check.reset();
    } catch (...) {
        ghost::failed = true;
        check.reset();
        log::error("[Zadkiel] prediction disabled: trajectory probe failed");
    }
}
inline void finish(PlayLayer& play, std::uint64_t sequence, bool full) {
    if (!check.pending()) return;
    if (!full || !enabled()) { check.invalidate(); return; }
    try {
        auto actual = observe(play.m_player1, play.m_gameState.m_isDualMode ? play.m_player2 : nullptr);
        auto mismatch = check.compare(sequence, actual);
        if (mismatch)
            log::info("[Zadkiel] trajectory mismatch cmd={} word={} matched={} mismatched={}",
                sequence, *mismatch, check.matched, check.mismatched);
        else
            log::info("[Zadkiel] trajectory match cmd={} consecutive={}", sequence, check.consecutive);
    } catch (...) { check.reset(); }
}
}
