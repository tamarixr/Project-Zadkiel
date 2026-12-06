#pragma once
#include <Geode/binding/PlayerCheckpoint.hpp>
#include <Geode/utils/cocos.hpp>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include "ghost_prediction.hpp"
#include "../core/restore_transaction.hpp"

namespace zadkiel::restore {
using namespace geode::prelude;
using ghost::Clock;
inline bool failed = false;
inline bool running = false;
inline unsigned passed = 0, rejected = 0, rollbackFailures = 0;

inline bool enabled() {
    return !failed && Mod::get()->getSettingValue<bool>("transaction-restore-test");
}
struct PlayerState {
    Ref<PlayerCheckpoint> checkpoint;
    std::map<int, bool> held;
    std::vector<std::uint64_t> observed;
    double lastJump{};
    bool outOfBounds{}, stable{};
};
inline std::vector<std::uint64_t> observe(PlayerObject& p) {
    audit::Observation s;
    audit::player(s, &p);
    if (!s.bounded) throw std::runtime_error("unbounded player");
    s.point(p.getPosition());
    s.add(p.getScaleX()); s.add(p.getScaleY());
    s.add(p.m_isOutOfBounds);
    s.add(p.m_isLocked); s.add(p.m_controlsDisabled);
    s.add(p.m_stateOnGround); s.add(p.m_wasTouchingGround);
    s.add(p.m_prevCollisionBottom); s.add(p.m_prevCollisionTop);
    s.add(p.m_isRising); s.add(p.m_hasStartedFalling);
    for (auto* collision : {p.m_collisionLogTop, p.m_collisionLogBottom, p.m_collisionLogLeft, p.m_collisionLogRight}) {
        s.add(collision != nullptr);
        if (collision) s.add(collision->count());
    }
    s.add(p.m_touchingRings != nullptr);
    if (p.m_touchingRings) s.add(p.m_touchingRings->count());
    return std::move(s.words);
}
inline std::optional<PlayerState> save(PlayerObject& p) {
    auto before = observe(p);
    auto held = p.m_holdingButtons;
    auto lastJump = p.m_lastJumpTime;
    auto outOfBounds = p.m_isOutOfBounds;
    Ref<PlayerCheckpoint> checkpoint = PlayerCheckpoint::create();
    if (!checkpoint.data()) return std::nullopt;
    bool stable = true;
    if (ghost::running) {
        p.saveToCheckpoint(checkpoint.data());
        stable = !ghost::unsupported && !ghost::dead;
    } else {
        ghost::Scope scope;
        p.saveToCheckpoint(checkpoint.data());
        stable = !ghost::unsupported && !ghost::dead;
    }
    stable = stable && observe(p) == before;
    return PlayerState{std::move(checkpoint), std::move(held), std::move(before),
        lastJump, outOfBounds, stable};
}
struct ObjectFlags {
    GameObject* object;
    int id;
    bool active, disabled, disabled2, invisible, groupDisabled, groupDisabledTemp;
    int enabledGroups;
};
struct World {
    PlayLayer* owner{};
    PlayerObject* player{};
    PlayerObject* player2{};
    audit::Observation state;
    std::vector<std::uint64_t> objects, secondPlayer;
    std::vector<ObjectFlags> flags;
    std::uint64_t epoch{};
    std::uint64_t randomSeed{}, recordSeed{}, replaySeed{};
    int jumps{}, attempts{};
    bool effects{}, visible{};
};
inline bool supported(PlayLayer& play, Clock::time_point deadline) {
    if (ghost::running || ghost::failed || !ghost::guardsReady() ||
        !play.m_isPracticeMode || play.m_isPaused || play.m_hasCompletedLevel ||
        play.m_levelEndAnimationStarted || play.m_gameState.m_isDualMode ||
        play.m_isPlatformer || !play.m_player1 || play.m_player1->m_isDead ||
        play.m_player1->m_isShip || play.m_player1->m_isBall || play.m_player1->m_isBird ||
        play.m_player1->m_isDart || play.m_player1->m_isRobot || play.m_player1->m_isSpider ||
        play.m_player1->m_isSwing || !play.m_objects || play.m_objects->count() > 256)
        return false;
    ghost::configure(true);
    return ghost::supported(play, deadline);
}
inline World world(PlayLayer& play) {
    if (!play.m_player1 || !play.m_objects || play.m_objects->count() > 256)
        throw std::runtime_error("world capture limit");
    World w;
    w.owner = &play; w.player = play.m_player1; w.player2 = play.m_player2;
    w.epoch = audit::epoch;
    if (w.player2) w.secondPlayer = observe(*w.player2);
    w.state = audit::capture(play, 0, false, false);
    if (!w.state.bounded) throw std::runtime_error("unbounded world");
    w.randomSeed = play.m_randomSeed;
    w.recordSeed = play.m_recordSeed;
    w.replaySeed = play.m_replayRandSeed;
    w.jumps = play.m_jumps;
    w.attempts = play.m_attempts;
    w.effects = w.player->m_playEffects;
    w.visible = w.player->isVisible();
    audit::Observation objects;
    for (auto* object : CCArrayExt<GameObject*>(play.m_objects)) {
        if (!object || !ghost::staticType(object)) throw std::runtime_error("unsupported object");
        w.flags.push_back({object, object->m_uniqueID, object->m_isActivated, object->m_isDisabled,
            object->m_isDisabled2, object->m_isInvisible, object->m_isGroupDisabled,
            object->m_isGroupDisabledTemp, object->m_enabledGroupsCounter});
        objects.add(object->m_uniqueID); objects.add(object->m_objectID);
        objects.point(object->getPosition());
        objects.add(object->m_positionX); objects.add(object->m_positionY);
        objects.add(object->getRotation()); objects.add(object->m_scaleX); objects.add(object->m_scaleY);
        objects.add(object->m_isActivated); objects.add(object->m_isDisabled);
        objects.add(object->m_isDisabled2); objects.add(object->m_isInvisible);
        objects.add(object->m_isGroupDisabled); objects.add(object->m_isGroupDisabledTemp);
        objects.add(object->m_enabledGroupsCounter);
    }
    for (auto const& input : play.m_queuedButtons) objects.add(input.m_timestamp);
    w.objects = std::move(objects.words);
    return w;
}
inline bool sameOwner(PlayLayer& play, World const& saved) {
    if (PlayLayer::get() != &play || saved.owner != &play || saved.epoch != audit::epoch ||
        play.m_player1 != saved.player || play.m_player2 != saved.player2 ||
        !play.m_objects || play.m_objects->count() != saved.flags.size() ||
        play.m_gameState.m_commandIndex != saved.state.command ||
        play.m_currentStep != saved.state.step) return false;
    std::size_t index = 0;
    for (auto* object : CCArrayExt<GameObject*>(play.m_objects)) {
        auto const& entry = saved.flags[index++];
        if (!object || object != entry.object || object->m_uniqueID != entry.id) return false;
    }
    return true;
}
inline bool unchanged(PlayLayer& play, World const& saved) {
    if (!sameOwner(play, saved)) return false;
    auto now = world(play);
    return now.state.words == saved.state.words && now.objects == saved.objects &&
        now.secondPlayer == saved.secondPlayer &&
        now.randomSeed == saved.randomSeed && now.recordSeed == saved.recordSeed &&
        now.replaySeed == saved.replaySeed && now.jumps == saved.jumps &&
        now.attempts == saved.attempts && now.effects == saved.effects && now.visible == saved.visible;
}
inline bool restoreWorld(PlayLayer& play, World const& saved) {
    if (!sameOwner(play, saved)) return false;
    play.m_randomSeed = saved.randomSeed;
    play.m_recordSeed = saved.recordSeed;
    play.m_replayRandSeed = saved.replaySeed;
    play.m_jumps = saved.jumps;
    play.m_attempts = saved.attempts;
    for (auto const& entry : saved.flags) {
        auto* o = entry.object;
        o->m_isActivated = entry.active;
        o->m_isDisabled = entry.disabled;
        o->m_isDisabled2 = entry.disabled2;
        o->m_isInvisible = entry.invisible;
        o->m_isGroupDisabled = entry.groupDisabled;
        o->m_isGroupDisabledTemp = entry.groupDisabledTemp;
        o->m_enabledGroupsCounter = entry.enabledGroups;
    }
    return true;
}
inline bool load(PlayLayer& play, World const& saved, PlayerState const& target) {
    if (!target.checkpoint.data() || !sameOwner(play, saved)) return false;
    auto* p = play.m_player1;
    {
        ghost::Scope scope;
        p->loadFromCheckpoint(target.checkpoint.data());
        p->m_holdingButtons = target.held;
        p->m_lastJumpTime = target.lastJump;
        p->m_isOutOfBounds = target.outOfBounds;
        p->m_playEffects = saved.effects;
        p->setVisible(saved.visible);
    }
    return !ghost::dead && !ghost::unsupported && sameOwner(play, saved);
}
inline void disable(char const* reason) {
    failed = true;
    ghost::failed = true;
    log::error("[Zadkiel] native restoration disabled: {}", reason);
}
struct Running {
    Running() { running = true; }
    ~Running() { running = false; }
};
inline std::optional<RestoreResult> preview(PlayLayer& play, PlayerState const* candidate = nullptr) {
    if (!enabled() || running) return std::nullopt;
    auto deadline = Clock::now() + ghost::budget();
    try {
        if (!supported(play, deadline)) return std::nullopt;
        Running active;
        auto saved = world(play);
        auto backup = save(*play.m_player1);
        if (!backup) {
            disable("backup checkpoint could not be created");
            return std::nullopt;
        }
        bool stable = backup->stable && unchanged(play, saved);
        if (stable && Clock::now() >= deadline) return std::nullopt;
        auto const& target = candidate ? *candidate : *backup;
        auto result = restoreTransaction(false,
            [&] { return stable && target.stable && load(play, saved, target); },
            [&] { return Clock::now() < deadline && unchanged(play, saved) &&
                observe(*play.m_player1) == target.observed; },
            [&] {
                if (!sameOwner(play, saved)) return false;
                bool loaded = load(play, saved, *backup);
                bool restored = restoreWorld(play, saved);
                return loaded && restored;
            },
            [&] { return unchanged(play, saved) && observe(*play.m_player1) == backup->observed; });
        if (result == RestoreResult::previewRestored) ++passed;
        else if (result == RestoreResult::rejectedRestored) ++rejected;
        else { ++rollbackFailures; disable("rollback could not be verified"); }
        if (!stable && !failed) disable("backup capture changed observed state");
        log::info("[Zadkiel] restore_transaction command={} candidate={} result={} passed={} rejected={} rollback_failed={}",
            saved.state.command, candidate != nullptr, static_cast<int>(result), passed, rejected, rollbackFailures);
        return result;
    } catch (...) {
        disable("native transaction setup failed");
        return std::nullopt;
    }
}
}
