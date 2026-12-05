#pragma once
#include <Geode/Geode.hpp>
#include <Geode/loader/Hook.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/EffectGameObject.hpp>
#include <algorithm>
#include <chrono>
#include <vector>
#include <utility>
#include "native_snapshot.hpp"
#include "../core/prediction.hpp"

namespace zadkiel::ghost {
using namespace geode::prelude;
using Clock = std::chrono::steady_clock;
inline thread_local PlayerObject* player = nullptr;
inline thread_local cocos2d::CCLayer* layer = nullptr;
inline thread_local PlayLayer* owner = nullptr;
inline thread_local bool running = false, dead = false, unsupported = false, failed = false;
inline thread_local std::vector<std::pair<GameObject*, bool>> journal;
inline std::vector<Hook*> guards;
inline bool guardMissing = false;

template<class M> void require(M& self, char const* name) {
    auto hook = self.getHook(name);
    if (!hook) { guardMissing = true; log::warn("[Zadkiel] prediction guard unavailable: {}", name); }
    else guards.push_back(hook.unwrap());
}
inline bool guardsReady() {
    return !guardMissing && !guards.empty() && std::all_of(guards.begin(), guards.end(),
        [](Hook* hook){ return hook && hook->isEnabled(); });
}
inline bool staticType(GameObject* o) {
    return o && !o->m_isTrigger &&
        (o->m_objectType == GameObjectType::Solid || o->m_objectType == GameObjectType::Hazard ||
         o->m_objectType == GameObjectType::Decoration);
}
inline bool supported(PlayLayer& play, Clock::time_point deadline) {
    auto* p = play.m_player1;
    if (!p || p->m_isDead || p->m_isShip || p->m_isBird || p->m_isBall || p->m_isDart ||
        p->m_isRobot || p->m_isSpider || p->m_isSwing || p->m_isDashing ||
        p->m_isOnSlope || p->m_isSideways || p->m_isGoingLeft || p->m_affectedByForces ||
        (p->m_touchingRings && p->m_touchingRings->count()) || !play.m_objects ||
        play.m_objects->count() > 2048) return false;
    for (auto* object : CCArrayExt<GameObject*>(play.m_objects)) {
        if (Clock::now() >= deadline || !staticType(object)) return false;
    }
    return true;
}
inline void restoreObjects() {
    for (auto const& [object, activated] : journal) object->m_isActivated = activated;
    journal.clear();
}
inline bool remember(GameObject* object) {
    if (std::any_of(journal.begin(), journal.end(), [&](auto const& e){return e.first == object;})) return true;
    if (journal.size() >= 512) { unsupported = true; return false; }
    journal.emplace_back(object, object->m_isActivated);
    return true;
}
struct Scope {
    Scope() { running = true; dead = unsupported = false; journal.clear(); }
    ~Scope() { restoreObjects(); running = false; }
};
inline void drop() {
    if (player) {
        player->removeFromParentAndCleanup(true);
        player->release();
        player = nullptr;
    }
    if (layer) {
        layer->removeAllChildrenWithCleanup(true);
        layer->release();
        layer = nullptr;
    }
    owner = nullptr;
}
inline bool prepare(PlayLayer& play) {
    if (player && owner == &play) return true;
    if (owner && owner != &play) return false;
    layer = cocos2d::CCLayer::create();
    if (!layer) return false;
    layer->retain();
    owner = &play;
    player = PlayerObject::create(1, 1, &play, layer, true);
    if (!player) { drop(); return false; }
    player->retain();
    player->setVisible(false);
    player->m_playEffects = false;
    player->unscheduleUpdate();
    player->stopAllActions();
    layer->addChild(player);
    return true;
}
inline void copy(PlayerObject& dst, PlayerObject& src) {
    dst.resetTouchedRings(true);
    dst.copyAttributes(&src);
    dst.m_playEffects = false;
    dst.setVisible(false);
    dst.setScale(src.getScale());
    dst.setContentSize(src.getContentSize());
    dst.setPosition(src.getPosition());
    dst.setRotation(src.getRotation());
    dst.m_position = src.m_position;
    dst.m_isDead = false;
    dst.m_gravityMod = src.m_gravityMod;
    dst.m_isOnGround = src.m_isOnGround;
    dst.m_isUpsideDown = src.m_isUpsideDown;
    dst.m_vehicleSize = src.m_vehicleSize;
    dst.m_playerSpeed = src.m_playerSpeed;
    dst.m_holdingButtons = src.m_holdingButtons;
    dst.m_jumpBuffered = src.m_jumpBuffered;
    dst.m_wasJumpBuffered = src.m_wasJumpBuffered;
    dst.m_stateJumpBuffered = src.m_stateJumpBuffered;
    dst.m_stateRingJump = src.m_stateRingJump;
    dst.m_wasRobotJump = src.m_wasRobotJump;
    dst.m_touchedRing = src.m_touchedRing;
    dst.m_touchedPad = src.m_touchedPad;
    dst.m_touchedGravityPortal = src.m_touchedGravityPortal;
    dst.m_usedRings = src.m_usedRings;
    dst.m_touchedRings = src.m_touchedRings;
    dst.m_hasEverHitRing = src.m_hasEverHitRing;
    dst.m_hasEverJumped = src.m_hasEverJumped;
    dst.m_touchedCustomRing = src.m_touchedCustomRing;
    dst.m_isShip = src.m_isShip;
    dst.m_isBird = src.m_isBird;
    dst.m_isBall = src.m_isBall;
    dst.m_isDart = src.m_isDart;
    dst.m_isRobot = src.m_isRobot;
    dst.m_isSpider = src.m_isSpider;
    dst.m_isSwing = src.m_isSwing;
    dst.m_isGoingLeft = src.m_isGoingLeft;
    dst.m_isSideways = src.m_isSideways;
    dst.m_reverseSync = src.m_reverseSync;
    dst.m_maybeReverseSpeed = src.m_maybeReverseSpeed;
    dst.m_speedMultiplier = src.m_speedMultiplier;
    dst.m_gravity = src.m_gravity;
    dst.m_yStart = src.m_yStart;
    dst.m_fixGravityBug = src.m_fixGravityBug;
    dst.m_fixRobotJump = src.m_fixRobotJump;
    dst.m_enable22Changes = src.m_enable22Changes;
    dst.m_enableImpulseFix = src.m_enableImpulseFix;
    dst.m_totalTime = src.m_totalTime;
    dst.m_yVelocity = src.m_yVelocity;
    dst.m_fallSpeed = src.m_fallSpeed;
    dst.m_yVelocityBeforeSlope = src.m_yVelocityBeforeSlope;
    dst.m_yVelocityRelated = src.m_yVelocityRelated;
    dst.m_groundYVelocity = src.m_groundYVelocity;
    dst.m_accelerationOrSpeed = src.m_accelerationOrSpeed;
    dst.m_isAccelerating = src.m_isAccelerating;
    dst.m_stateOnGround = src.m_stateOnGround;
    dst.m_lastLandTime = src.m_lastLandTime;
    dst.m_lastJumpTime = src.m_lastJumpTime;
    dst.m_lastFlipTime = src.m_lastFlipTime;
    dst.m_lastSpiderFlipTime = src.m_lastSpiderFlipTime;
    dst.m_lastGroundedPos = src.m_lastGroundedPos;
    dst.m_isOnSlope = src.m_isOnSlope;
    dst.m_wasOnSlope = src.m_wasOnSlope;
    dst.m_slopeVelocity = src.m_slopeVelocity;
    dst.m_lastGroundObject = src.m_lastGroundObject;
    dst.m_preLastGroundObject = src.m_preLastGroundObject;
    dst.m_maybeLastGroundObject = src.m_maybeLastGroundObject;
    dst.m_collidedObject = src.m_collidedObject;
    dst.m_objectSnappedTo = src.m_objectSnappedTo;
    dst.m_snapDistance = src.m_snapDistance;
    dst.m_lastCollisionBottom = src.m_lastCollisionBottom;
    dst.m_lastCollisionTop = src.m_lastCollisionTop;
    dst.m_lastCollisionLeft = src.m_lastCollisionLeft;
    dst.m_lastCollisionRight = src.m_lastCollisionRight;
    dst.m_collidedTopMinY = src.m_collidedTopMinY;
    dst.m_collidedBottomMaxY = src.m_collidedBottomMaxY;
    dst.m_collidedLeftMaxX = src.m_collidedLeftMaxX;
    dst.m_collidedRightMinX = src.m_collidedRightMinX;
    dst.m_stateForce = src.m_stateForce;
    dst.m_stateForceVector = src.m_stateForceVector;
    dst.m_affectedByForces = src.m_affectedByForces;
    dst.m_stateBoostX = src.m_stateBoostX;
    dst.m_stateBoostY = src.m_stateBoostY;
    dst.m_stateHitHead = src.m_stateHitHead;
    dst.m_stateFlipGravity = src.m_stateFlipGravity;
    dst.m_stateNoAutoJump = src.m_stateNoAutoJump;
    dst.m_stateScale = src.m_stateScale;
    dst.stopAllActions();
}
inline void clearCollisions(PlayerObject& p) {
    for (auto* log : {p.m_collisionLogTop, p.m_collisionLogBottom, p.m_collisionLogLeft, p.m_collisionLogRight})
        if (log) log->removeAllObjects();
}
inline Probe run(PlayLayer& play, bool down, unsigned delay, unsigned horizon, Clock::time_point deadline) {
    Scope scope;
    if (!prepare(play) || unsupported || dead) return Probe::unavailable;
    copy(*player, *play.m_player1);
    if (unsupported || dead) return Probe::unavailable;
    constexpr float dt = 1.f / 240.f;
    for (unsigned tick = 0; tick < delay+horizon; ++tick) {
        if (Clock::now() >= deadline) return Probe::unavailable;
        if (tick == delay) {
            if (down) player->pushButton(PlayerButton::Jump);
            else player->releaseButton(PlayerButton::Jump);
        }
        player->update(dt);
        player->updateRotation(dt);
        if (!dead && !unsupported) {
            clearCollisions(*player);
            play.checkCollisions(player, dt, false);
        }
        if (unsupported) return Probe::unavailable;
        if (dead || player->m_isDead || player->m_isOutOfBounds) return Probe::dies;
    }
    return Probe::survives;
}
inline Prediction evaluate(PlayLayer& play, bool down) {
    Prediction result;
    if (failed || running || !guardsReady()) return result;
    auto deadline = Clock::now() + std::chrono::milliseconds(2);
    try {
        if (!supported(play, deadline)) return result;
        auto before = audit::capture(play, 0, false);
        auto jumps = play.m_jumps;
        auto attempts = play.m_attempts;
        if (!before.bounded || Clock::now() >= deadline) return result;
        result = predict(3, 24, deadline - Clock::now(), [&](unsigned delay, unsigned horizon, auto limit) {
            auto outcome = run(play, down, delay, horizon, limit);
            if (player) player->stopAllActions();
            auto after = audit::capture(play, 0, false);
            if (!after.bounded || after.words != before.words || after.command != before.command ||
                after.step != before.step || play.m_jumps != jumps || play.m_attempts != attempts) {
                failed = true;
                log::error("[Zadkiel] prediction disabled: live observation changed during ghost simulation");
                return Probe::unavailable;
            }
            return outcome;
        });
    } catch (...) {
        failed = true;
        log::error("[Zadkiel] prediction disabled: ghost simulation failed");
        return {};
    }
    if (Clock::now() >= deadline) { result.status = PredictionStatus::budget; result.delay = 0; }
    return result;
}
}
