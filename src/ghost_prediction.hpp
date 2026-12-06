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
#include <Geode/binding/RingObject.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <cstdint>
#include <string_view>
#include "native_snapshot.hpp"
#include "../core/prediction.hpp"
#include "../core/live_timing.hpp"

namespace zadkiel::ghost {
using namespace geode::prelude;
using Clock = std::chrono::steady_clock;
inline thread_local PlayerObject* player = nullptr;
inline thread_local PlayerObject* player2 = nullptr;
inline thread_local bool dual = false;
inline bool isGhost(PlayerObject* p) { return p && (p == player || p == player2); }
inline thread_local cocos2d::CCLayer* layer = nullptr;
inline thread_local PlayLayer* owner = nullptr;
inline thread_local bool running = false, dead = false, unsupported = false, failed = false;
struct ObjectState {
    GameObject* object;
    EffectGameObject* effect;
    bool activated, effectActivated, p1, p2, animation;
};
static std::vector<ObjectState> journal;
inline thread_local bool interactions = false;
inline thread_local bool slopes = false, portals = false;
inline thread_local bool localCollision = false;
inline thread_local float tickDt = nativePlayerDelta;
inline thread_local char const* reason = "not evaluated";
static std::vector<GameObject*> boundaries;
inline thread_local unsigned ghostChildren = 0;
inline unsigned setting(char const* key, unsigned lo, unsigned hi) {
    auto value = Mod::get()->getSettingValue<std::int64_t>(key);
    return static_cast<unsigned>(std::clamp(value, static_cast<std::int64_t>(lo), static_cast<std::int64_t>(hi)));
}
inline unsigned earlyWindow() { return setting("early-window", 0, 24); }
inline unsigned horizon() { return setting("survival-horizon", 1, 120); }
inline std::chrono::milliseconds budget() { return std::chrono::milliseconds(setting("prediction-budget", 1, 10)); }
inline std::vector<std::pair<Hook*, char const*>> guards;
inline bool guardMissing = false;

template<class M> void require(M& self, char const* name) {
    auto hook = self.getHook(name);
    if (!hook) { guardMissing = true; log::warn("[Zadkiel] prediction guard unavailable: {}", name); }
    else guards.emplace_back(hook.unwrap(), name);
}
inline bool guardsReady() {
    return !guardMissing && !guards.empty() && std::all_of(guards.begin(), guards.end(),
        [](auto const& entry){ return entry.first && entry.first->isEnabled(); });
}
inline bool linkedDual(PlayLayer& play) {
    return play.m_gameState.m_isDualMode && play.m_levelSettings &&
        !play.m_levelSettings->m_twoPlayerMode && play.m_player2 &&
        Mod::get()->getSettingValue<bool>("linked-dual");
}
inline bool portalType(GameObject* o) {
    if (!o) return false;
    switch (o->m_objectType) {
        case GameObjectType::InverseGravityPortal:
        case GameObjectType::NormalGravityPortal:
        case GameObjectType::ShipPortal:
        case GameObjectType::CubePortal:
        case GameObjectType::InverseMirrorPortal:
        case GameObjectType::NormalMirrorPortal:
        case GameObjectType::BallPortal:
        case GameObjectType::RegularSizePortal:
        case GameObjectType::MiniSizePortal:
        case GameObjectType::UfoPortal:
        case GameObjectType::DualPortal:
        case GameObjectType::SoloPortal:
        case GameObjectType::WavePortal:
        case GameObjectType::RobotPortal:
        case GameObjectType::TeleportPortal:
        case GameObjectType::SpiderPortal:
        case GameObjectType::SwingPortal:
        case GameObjectType::GravityTogglePortal:
            return true;
        default: return false;
    }
}
inline bool staticType(GameObject* o) {
    return o && !o->m_isTrigger &&
        (o->m_objectType == GameObjectType::Solid || o->m_objectType == GameObjectType::Hazard ||
         o->m_objectType == GameObjectType::Decoration ||
         (slopes && o->m_objectType == GameObjectType::Slope));
}
inline bool interactionType(GameObject* o) {
    if (!o) return false;
    switch (o->m_objectType) {
        case GameObjectType::YellowJumpPad:
        case GameObjectType::PinkJumpPad:
        case GameObjectType::RedJumpPad:
        case GameObjectType::YellowJumpRing:
        case GameObjectType::PinkJumpRing:
        case GameObjectType::RedJumpRing:
            return true;
        default: return false;
    }
}
inline bool allowed(GameObject* o) {
    return staticType(o) || (interactions && interactionType(o));
}
inline bool supportedPlayer(PlayerObject* p, bool extended) {
    return p && !p->m_isDead && (extended || !(p->m_isShip || p->m_isBird || p->m_isBall ||
        p->m_isDart || p->m_isRobot || p->m_isSpider || p->m_isSwing)) && !p->m_isDashing &&
        (slopes || !p->m_isOnSlope) && !p->m_isSideways && !p->m_isGoingLeft && !p->m_affectedByForces &&
        !p->m_isLocked && !p->m_controlsDisabled &&
        (interactions || !p->m_touchingRings || !p->m_touchingRings->count());
}
inline void configure(bool staticOnly = false) {
    localCollision = false;
    tickDt = nativePlayerDelta;
    interactions = !staticOnly && Mod::get()->getSettingValue<bool>("basic-interactions");
    slopes = !staticOnly && Mod::get()->getSettingValue<bool>("static-slopes");
    portals = !staticOnly && Mod::get()->getSettingValue<bool>("portal-boundaries");
}
inline bool supported(PlayLayer& play, Clock::time_point deadline) {
    boundaries.clear();
    dual = play.m_gameState.m_isDualMode;
    bool extended = Mod::get()->getSettingValue<bool>("extended-modes");
    if (play.m_isPlatformer || !supportedPlayer(play.m_player1, extended) ||
        (dual && (!linkedDual(play) || !supportedPlayer(play.m_player2, extended)))) {
        reason = "unsupported player state"; return false;
    }
    if (!play.m_objects) { reason = "no level objects"; return false; }
    if (!play.m_gameState.m_moveEffectInstances.empty() || !play.m_gameState.m_rotateEffectInstances.empty() ||
        !play.m_gameState.m_scaleEffectInstances.empty()) {
        reason = "active dynamic effects"; return false;
    }
    if (localCollision) return true;
    if (play.m_objects->count() > 2048) { reason = "static audit object limit"; return false; }
    for (auto* object : CCArrayExt<GameObject*>(play.m_objects)) {
        if (Clock::now() >= deadline || !object) { reason = "static audit scan failed"; return false; }
        if (portals && portalType(object)) {
            if (boundaries.size() >= 128) return false;
            boundaries.push_back(object);
        } else if (!allowed(object)) { reason = "unsupported static audit object"; return false; }
    }
    return true;
}
inline bool portalContact(PlayerObject* p) {
    if (!p) return false;
    auto rect = p->getObjectRect();
    for (auto* object : boundaries) {
        if (rect.intersectsRect(object->getObjectRect())) return true;
    }
    return false;
}
inline void restoreObjects() {
    for (auto const& entry : journal) {
        entry.object->m_isActivated = entry.activated;
        if (entry.effect) {
            entry.effect->m_activated = entry.effectActivated;
            entry.effect->m_activatedByPlayer1 = entry.p1;
            entry.effect->m_activatedByPlayer2 = entry.p2;
            entry.effect->m_animationTriggered = entry.animation;
        }
    }
    journal.clear();
}
inline bool remember(GameObject* object) {
    if (!object) { unsupported = true; return false; }
    if (std::any_of(journal.begin(), journal.end(), [&](auto const& e){return e.object == object;})) return true;
    if (journal.size() >= 512) { unsupported = true; return false; }
    auto* effect = interactionType(object) ? typeinfo_cast<EffectGameObject*>(object) : nullptr;
    if (interactionType(object) && !effect) { unsupported = true; return false; }
    journal.push_back({object, effect, object->m_isActivated,
        effect && effect->m_activated, effect && effect->m_activatedByPlayer1,
        effect && effect->m_activatedByPlayer2, effect && effect->m_animationTriggered});
    return true;
}
struct Scope {
    Scope() { running = true; dead = unsupported = false; journal.clear(); }
    ~Scope() {
        restoreObjects();
        if (player) player->stopAllActions();
        if (player2) player2->stopAllActions();
        if (layer && player) {
            auto* children = layer->getChildren();
            while (children && children->count() > ghostChildren) {
                auto* node = static_cast<cocos2d::CCNode*>(children->lastObject());
                if (isGhost(typeinfo_cast<PlayerObject*>(node))) break;
                layer->removeChild(node, true);
            }
        }
        running = false;
    }
};
inline void releaseGhost(PlayerObject*& p) {
    if (!p) return;
    p->removeFromParentAndCleanup(true);
    p->release();
    p = nullptr;
}
inline void drop() {
    releaseGhost(player);
    releaseGhost(player2);
    boundaries.clear();
    if (layer) {
        layer->removeAllChildrenWithCleanup(true);
        layer->release();
        layer = nullptr;
    }
    owner = nullptr;
    ghostChildren = 0;
}
inline PlayerObject* createGhost(PlayLayer& play) {
    auto* p = PlayerObject::create(1, 1, &play, layer, true);
    if (!p) return nullptr;
    p->retain();
    p->setVisible(false);
    p->m_playEffects = false;
    p->unscheduleUpdate();
    p->stopAllActions();
    layer->addChild(p);
    return p;
}
inline bool prepare(PlayLayer& play) {
    if (owner && owner != &play) return false;
    if (!layer) {
        layer = cocos2d::CCLayer::create();
        if (!layer) return false;
        layer->retain();
        owner = &play;
    }
    if (!player) player = createGhost(play);
    if (!player) { drop(); return false; }
    if (dual && !player2) player2 = createGhost(play);
    if (dual && !player2) { drop(); return false; }
    ghostChildren = layer->getChildrenCount();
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
    dst.m_prevCollisionBottom = src.m_prevCollisionBottom;
    dst.m_prevCollisionTop = src.m_prevCollisionTop;
    dst.m_isBallRotating = src.m_isBallRotating;
    dst.m_rotationSpeed = src.m_rotationSpeed;
    dst.m_rotateSpeed = src.m_rotateSpeed;
    dst.m_ballSpinning = src.m_ballSpinning;
    dst.m_gameModeChangedTime = src.m_gameModeChangedTime;
    dst.m_ringJumpedSincePress = src.m_ringJumpedSincePress;
    dst.m_hasStartedFalling = src.m_hasStartedFalling;
    dst.m_landedSinceFlip = src.m_landedSinceFlip;
    dst.m_usedRingThisStep = src.m_usedRingThisStep;
    dst.m_lastSlopeSnapY = src.m_lastSlopeSnapY;
    dst.m_statePreJump = src.m_statePreJump;
    dst.m_slopeResnapped = src.m_slopeResnapped;
    dst.m_reverseSyncStep = src.m_reverseSyncStep;
    dst.m_dashX = src.m_dashX;
    dst.m_dashY = src.m_dashY;
    dst.m_dashAngle = src.m_dashAngle;
    dst.m_dashStartTime = src.m_dashStartTime;
    dst.m_dashRing = src.m_dashRing;
    dst.m_dashFireFrame = src.m_dashFireFrame;
    dst.m_shipRotation = src.m_shipRotation;
    dst.m_lastPortalPos = src.m_lastPortalPos;
    dst.m_touchingGround = src.m_touchingGround;
    dst.m_isRising = src.m_isRising;
    dst.m_lastGroundXDeltaTime = src.m_lastGroundXDeltaTime;
    dst.m_isLocked = src.m_isLocked;
    dst.m_controlsDisabled = src.m_controlsDisabled;
    dst.m_lastActivatedPortal = src.m_lastActivatedPortal;
    dst.m_isSecondPlayer = src.m_isSecondPlayer;
    dst.m_diagonalYStep = src.m_diagonalYStep;
    dst.m_forcedSlopeSlide = src.m_forcedSlopeSlide;
    dst.m_isSliding = src.m_isSliding;
    dst.m_isOnIce = src.m_isOnIce;
    dst.m_wasTouchingGround = src.m_wasTouchingGround;
    dst.m_isMoving = src.m_isMoving;
    dst.m_fallStartY = src.m_fallStartY;
    dst.m_currentSlope = src.m_currentSlope;
    dst.m_currentSlope2 = src.m_currentSlope2;
    dst.m_currentPotentialSlope = src.m_currentPotentialSlope;
    dst.m_isCollidingWithSlope = src.m_isCollidingWithSlope;
    dst.m_collidingWithSlopeId = src.m_collidingWithSlopeId;
    dst.m_slopeAngle = src.m_slopeAngle;
    dst.m_slopeAngleRadians = src.m_slopeAngleRadians;
    dst.m_slopeRotation = src.m_slopeRotation;
    dst.m_currentSlopeYVelocity = src.m_currentSlopeYVelocity;
    dst.m_isCurrentSlopeTop = src.m_isCurrentSlopeTop;
    dst.m_slopeStartTime = src.m_slopeStartTime;
    dst.m_slopeEndTime = src.m_slopeEndTime;
    dst.m_slopeSlidingMaybeRotated = src.m_slopeSlidingMaybeRotated;
    dst.m_stateDartSlide = src.m_stateDartSlide;
    dst.m_lastSlopeSnapOffset = src.m_lastSlopeSnapOffset;
    dst.m_lastSlopeSnapAtFarEdge = src.m_lastSlopeSnapAtFarEdge;
    dst.m_lastSlopeSnapAtNearEdge = src.m_lastSlopeSnapAtNearEdge;
    dst.m_noPotentialSlope = src.m_noPotentialSlope;
    dst.m_slopeCenterOffset = src.m_slopeCenterOffset;
    dst.m_slopeIsDownhill = src.m_slopeIsDownhill;
    dst.m_collidingBetweenSteps = src.m_collidingBetweenSteps;
    dst.m_width = src.m_width;
    dst.m_height = src.m_height;
    dst.m_lastPosition = src.m_lastPosition;
    dst.m_platformerXVelocity = src.m_platformerXVelocity;
    dst.m_holdingLeft = src.m_holdingLeft;
    dst.m_holdingRight = src.m_holdingRight;
    dst.m_isOutOfBounds = src.m_isOutOfBounds;
    if (interactions && src.m_touchingRings && src.m_touchingRings->count()) {
        if (!dst.m_touchingRings || dst.m_touchingRings == src.m_touchingRings) {
            unsupported = true;
            return;
        }
        dst.m_touchingRings->removeAllObjects();
        for (auto* ring : CCArrayExt<RingObject*>(src.m_touchingRings)) {
            if (!interactionType(ring) || !remember(ring)) { unsupported = true; return; }
            dst.m_touchingRings->addObject(ring);
        }
    }
    dst.stopAllActions();
}
inline void clearCollisions(PlayerObject& p) {
    for (auto* log : {p.m_collisionLogTop, p.m_collisionLogBottom, p.m_collisionLogLeft, p.m_collisionLogRight})
        if (log) log->removeAllObjects();
}
inline Probe step(PlayLayer& play) {
    const float dt = tickDt;
    if (!player || (dual && !player2)) return Probe::unavailable;
    for (auto* p : {player, dual ? player2 : nullptr}) {
        if (!p) continue;
        if (portalContact(p)) return Probe::unavailable;
        p->update(dt);
        if (!dead && !unsupported) p->updateRotation(dt);
        if (dead || unsupported) break;
    }
    if (!dead && !unsupported) {
        for (auto* p : {player, dual ? player2 : nullptr}) {
            if (!p) continue;
            if (portalContact(p)) return Probe::unavailable;
            clearCollisions(*p);
            play.checkCollisions(p, dt, false);
            if (dead || unsupported) break;
        }
    }
    if (unsupported) { if (reason == std::string_view("candidate simulation")) reason = "unsupported simulation callback"; return Probe::unavailable; }
    if (dead || player->m_isDead || player->m_isOutOfBounds ||
        (dual && (player2->m_isDead || player2->m_isOutOfBounds))) return Probe::dies;
    return Probe::survives;
}
inline bool copyPlayers(PlayLayer& play) {
    if (!prepare(play) || unsupported || dead) return false;
    copy(*player, *play.m_player1);
    if (dual) copy(*player2, *play.m_player2);
    return !unsupported && !dead;
}
inline Probe run(PlayLayer& play, bool down, unsigned delay, unsigned horizon, Clock::time_point deadline) {
    Scope scope;
    if (!copyPlayers(play)) { reason = "ghost creation or state copy failed"; return Probe::unavailable; }
    for (unsigned tick = 0; tick < delay+horizon; ++tick) {
        if (Clock::now() >= deadline) { reason = "simulation budget"; return Probe::unavailable; }
        if (tick == delay) {
            for (auto* p : {player, dual ? player2 : nullptr}) {
                if (!p) continue;
                if (down) p->pushButton(PlayerButton::Jump);
                else p->releaseButton(PlayerButton::Jump);
                if (dead || unsupported) break;
            }
        }
        if (unsupported) return Probe::unavailable;
        if (dead) return Probe::dies;
        auto outcome = step(play);
        if (outcome != Probe::survives) return outcome;
    }
    return Probe::survives;
}
inline Prediction evaluate(PlayLayer& play, bool down, unsigned preferred = 0, float dt = nativePlayerDelta) {
    Prediction result;
    reason = "prediction disabled";
    if (failed || running) return result;
    if (!guardsReady()) {
        reason = "missing or inactive simulation guard";
        for (auto const& entry : guards) {
            if (!entry.first || !entry.first->isEnabled()) { reason = entry.second; break; }
        }
        return result;
    }
    if (!ordinaryNativePlayerDelta(dt)) { reason = "unsupported native player delta"; return result; }
    auto deadline = Clock::now() + budget();
    configure();
    localCollision = true;
    tickDt = dt;
    try {
        if (!supported(play, deadline)) return result;
        auto before = audit::capture(play, 0, false, true, 2048);
        auto jumps = play.m_jumps;
        auto attempts = play.m_attempts;
        auto recordSeed = play.m_recordSeed;
        if (!before.bounded) { reason = "world observation limit"; return result; }
        if (Clock::now() >= deadline) { reason = "initial capture budget"; result.status = PredictionStatus::budget; return result; }
        reason = "candidate simulation";
        result = predict(earlyWindow(), horizon(), deadline - Clock::now(), [&](unsigned delay, unsigned horizon, auto limit) {
            auto outcome = run(play, down, delay, horizon, limit);
            if (player) player->stopAllActions();
            auto after = audit::capture(play, 0, false, true, 2048);
            if (!after.bounded || after.words != before.words || after.command != before.command ||
                after.step != before.step || play.m_jumps != jumps || play.m_attempts != attempts || play.m_recordSeed != recordSeed) {
                failed = true;
                reason = "live state changed";
                log::error("[Zadkiel] prediction disabled: live observation changed during ghost simulation");
                return Probe::unavailable;
            }
            return outcome;
        }, preferred);
    } catch (...) {
        failed = true;
        reason = "native simulation exception";
        log::error("[Zadkiel] prediction disabled: ghost simulation failed");
        return {};
    }
    if (Clock::now() >= deadline) { result.status = PredictionStatus::budget; result.delay = 0; }
    return result;
}
}
