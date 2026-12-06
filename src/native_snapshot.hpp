#pragma once
#include <Geode/Geode.hpp>
#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/PlayerButtonCommand.hpp>
#include <bit>
#include <cstdint>
#include <deque>
#include <Geode/loader/Hook.hpp>
#include <initializer_list>
#include <filesystem>
#include "../core/audit_binary.hpp"
#include <type_traits>
#include <vector>

namespace zadkiel::audit {
using namespace geode::prelude;
constexpr std::size_t objectLimit = 64;
constexpr std::size_t inputLimit = 64;
constexpr std::size_t historyLimit = 32;
struct Observation {
    std::uint64_t sequence{};
    int step{};
    unsigned command{};
    bool half{};
    bool bounded = true;
    std::vector<std::uint64_t> words;
    template<class T> void add(T value) {
        if constexpr (std::is_same_v<T, float>) words.push_back(std::bit_cast<std::uint32_t>(value));
        else if constexpr (std::is_same_v<T, double>) words.push_back(std::bit_cast<std::uint64_t>(value));
        else words.push_back(static_cast<std::uint64_t>(value));
    }
    void point(cocos2d::CCPoint const& p) { add(p.x); add(p.y); }
};
inline thread_local std::deque<Observation> history;
inline thread_local std::uint64_t epoch = 0;
inline thread_local bool failed = false;
inline thread_local AuditWriter writer;
inline Hook* createHook = nullptr;
inline Hook* restoreHook = nullptr;

inline bool enabled() {
    return !failed && Mod::get()->getSettingValue<bool>("snapshot-audit");
}
inline bool ready() {
    return enabled() && createHook && restoreHook &&
        createHook->isEnabled() && restoreHook->isEnabled();
}
inline void disable() {
    failed = true;
    history.clear();
    log::error("[Zadkiel] audit disabled: capture or file writing failed");
}
inline void ensureWriter() {
    if (writer.opened()) return;
    auto path = Mod::get()->getSaveDir() / "native-audit.bin";
    writer.open(std::filesystem::path(path.native()));
    log::info("[Zadkiel] binary audit: {}", path.string());
}
inline void writeEvent(std::initializer_list<std::uint64_t> values) {
    if (!ready()) return;
    try {
        ensureWriter();
        writer.write(std::span<std::uint64_t const>{values.begin(), values.size()}, true);
    } catch (...) { disable(); }
}
inline void flush() {
    if (!writer.opened() || failed) return;
    try { writer.flush(); } catch (...) { disable(); }
}
inline void boundary(unsigned reason) {
    history.clear();
    ++epoch;
    writeEvent({5, epoch, reason});
}
inline void player(Observation& s, PlayerObject* p) {
    s.add(p != nullptr);
    if (!p) return;
    s.point(p->m_position);
    s.add(p->getRotation());
    s.add(p->m_yVelocity);
    s.add(p->m_platformerXVelocity);
    s.add(p->m_speedMultiplier);
    s.add(p->m_gravity);
    s.add(p->m_vehicleSize);
    s.add(p->m_playerSpeed);
    s.add(p->m_isUpsideDown);
    s.add(p->m_isGoingLeft);
    s.add(p->m_isShip); s.add(p->m_isBird); s.add(p->m_isBall);
    s.add(p->m_isDart); s.add(p->m_isRobot); s.add(p->m_isSpider); s.add(p->m_isSwing);
    s.add(p->m_isDead); s.add(p->m_isOnGround); s.add(p->m_touchingGround);
    s.add(p->m_isPlatformer); s.add(p->m_isDashing);
    s.add(p->m_jumpBuffered); s.add(p->m_statePreJump);
    s.add(p->m_holdingLeft); s.add(p->m_holdingRight);
    s.add(p->m_lastCollisionBottom); s.add(p->m_lastCollisionTop);
    s.add(p->m_lastCollisionLeft); s.add(p->m_lastCollisionRight);
    s.add(p->m_totalTime); s.add(p->m_lastJumpTime); s.add(p->m_lastFlipTime);
    s.add(p->m_rotationSpeed); s.add(p->m_groundYVelocity);
    s.add(p->m_holdingButtons.size());
    if (p->m_holdingButtons.size() > inputLimit) { s.bounded = false; return; }
    for (auto const& [button, down] : p->m_holdingButtons) { s.add(button); s.add(down); }
}

inline Observation capture(GJBaseGameLayer& layer, std::uint64_t seq, bool half, bool includePlayers = true, std::size_t maxObjects = objectLimit) {
    Observation s;
    s.sequence = seq;
    s.step = layer.m_currentStep;
    auto const& game = layer.m_gameState;
    s.command = game.m_commandIndex;
    s.half = half;
    s.add(game.m_stepCommandIndex);
    s.add(game.m_isDualMode); s.add(game.m_isFlipped);
    s.add(game.m_timeWarp); s.add(game.m_queuedTimeWarp);
    s.add(game.m_totalTime); s.add(game.m_levelTime);
    s.point(game.m_cameraPosition);
    s.add(game.m_cameraZoom); s.add(game.m_cameraAngle);
    s.add(game.m_areaEffectCounter); s.add(game.m_positionHistoryIndex);
    s.add(game.m_moveEffectInstances.size()); s.add(game.m_rotateEffectInstances.size());
    s.add(game.m_scaleEffectInstances.size()); s.add(game.m_fadeEffectInstances.size());
    s.add(game.m_tintEffectInstances.size()); s.add(game.m_sfxTriggerStates.size());
    s.add(layer.m_randomSeed); s.add(layer.m_replayRandSeed);
    s.add(layer.m_isPlatformer); s.add(layer.m_levelEndAnimationStarted);
    if (includePlayers) { player(s, layer.m_player1); player(s, layer.m_player2); }
    s.add(layer.m_queuedButtons.size());
    if (layer.m_queuedButtons.size() > inputLimit) s.bounded = false;
    else for (auto const& q : layer.m_queuedButtons) {
        s.add(q.m_step); s.add(q.m_button); s.add(q.m_isPush); s.add(q.m_isPlayer2);
    }
    s.add(layer.m_activeObjectsCount);
    s.add(layer.m_activeObjectsIndex);
    auto count = layer.m_activeObjectsCount;
    if (count < 0 || static_cast<std::size_t>(count) > maxObjects ||
        static_cast<std::size_t>(count) > layer.m_activeObjects.size()) {
        s.bounded = false;
    } else {
        for (int i = 0; i < count; ++i) {
            auto* object = layer.m_activeObjects[static_cast<std::size_t>(i)];
            s.add(object != nullptr);
            if (!object) continue;
            s.add(object->m_uniqueID); s.add(object->m_objectID);
            s.add(object->m_positionX); s.add(object->m_positionY);
            s.add(object->getRotation()); s.add(object->m_scaleX); s.add(object->m_scaleY);
            s.add(object->m_isDisabled); s.add(object->m_isInvisible);
            s.add(object->m_isGroupDisabled); s.add(object->m_isGroupDisabledTemp);
            s.add(object->m_enabledGroupsCounter);
        }
    }
    return s;
}
inline void record(GJBaseGameLayer& layer, std::uint64_t seq, unsigned before, bool half, bool full) {
    try {
        auto s = capture(layer, seq, half);
        ensureWriter();
        std::vector<std::uint64_t> record{1, epoch, seq, static_cast<std::uint64_t>(s.step),
            before, s.command, half, s.bounded, full,
            static_cast<std::uint64_t>(layer.m_attempts), layer.m_recordSeed};
        record.insert(record.end(), s.words.begin(), s.words.end());
        writer.write(record);
        if (history.size() == historyLimit) history.pop_front();
        history.push_back(std::move(s));
    } catch (...) { disable(); }
}
}
