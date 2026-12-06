#include <Geode/Geode.hpp>
#include <Geode/loader/Hook.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/PlayerButtonCommand.hpp>
#include <Geode/binding/CheckpointObject.hpp>
#include <chrono>
#include <cstdint>
#include <limits>
#include "native_snapshot.hpp"
#include "ghost_prediction.hpp"
#include "historical_replay.hpp"
#include "trajectory_audit.hpp"
#include "correction_popup.hpp"
#include "control_panel.hpp"
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/binding/UILayer.hpp>
#include <Geode/binding/RingObject.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/RingObject.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include "../core/live_timing.hpp"

using namespace geode::prelude;
namespace audit = zadkiel::audit;
namespace ghost = zadkiel::ghost;
namespace historical = zadkiel::historical;
namespace restoration = zadkiel::restore;
namespace trajectory = zadkiel::trajectory;
namespace feedback = zadkiel::feedback;
namespace {
    Hook* frameHook = nullptr;
    Hook* commandHook = nullptr;
    Hook* queueHook = nullptr;
    Hook* buttonHook = nullptr;
    Hook* resetHook = nullptr;
    Hook* exitHook = nullptr;
    Hook* deathHook = nullptr;
    Hook* pauseHook = nullptr;
    Hook* playerUpdateHook = nullptr;
    thread_local std::uint64_t dispatchSequence = 0, queueSequence = 0, frame = 0, sequence = 0;
    thread_local bool reported = false, inCommand = false, inQueue = false;
    thread_local bool eligible = false, injecting = false;
    thread_local unsigned shiftedDelay = 0;
    thread_local unsigned commandPopup = 0;
    thread_local unsigned framePopup = 0;
    thread_local bool restorationTested = false;
    thread_local bool playerUpdated = false;
    thread_local unsigned predictions = 0, corrections = 0, rawFallbacks = 0;
    thread_local int lastDelay = 0;
    constexpr int overlayTag = 0x5a444b;
    thread_local bool scriptArmed = false, scriptHeld = false;
    thread_local unsigned scriptOrigin = 0;
    thread_local zadkiel::CommandClock commandClock;
    thread_local zadkiel::DelayQueue pending;
    thread_local zadkiel::DelayQueue adaptivePending;
    thread_local std::uint64_t playerTick = 0;
    thread_local unsigned adaptiveShift = 0;
    thread_local float playerDt = 0.f;
    thread_local bool insidePlayerUpdate = false;
    thread_local char const* inputStatus = "waiting for input";
    thread_local unsigned intercepted = 0, deliveredCorrections = 0, largestCorrection = 0;
    thread_local std::uint64_t totalCorrectionTicks = 0;
    constexpr auto all = std::numeric_limits<std::uint64_t>::max();

    bool enabled(Hook* hook) { return hook && hook->isEnabled(); }
    bool inputsReady() { return enabled(queueHook) && enabled(buttonHook); }
    bool ready() {
        bool ok = enabled(frameHook) && enabled(commandHook);
        if (!reported) {
            reported = true;
            if (ok) log::info("[Zadkiel] hook self-check passed; tracing only");
            else log::error("[Zadkiel] disabled: required hook unavailable or inactive");
        }
        return ok;
    }
    bool lifecycleReady() {
        return enabled(resetHook) && enabled(exitHook) && enabled(deathHook) &&
            enabled(pauseHook) && enabled(audit::restoreHook);
    }
    std::uint64_t traceLimit() { return audit::enabled() ? 60000 : 20000; }
    bool traceEnabled() {
        return audit::enabled() || Mod::get()->getSettingValue<bool>("verbose-trace");
    }
    bool active(GJBaseGameLayer* layer) {
        return static_cast<GJBaseGameLayer*>(PlayLayer::get()) == layer;
    }
    bool canDeliver(GJBaseGameLayer& layer) {
        auto* play = PlayLayer::get();
        return play && active(&layer) && layer.m_player1 && !layer.m_player1->m_isDead &&
            !play->m_isPaused && !play->m_hasCompletedLevel && !layer.m_levelEndAnimationStarted &&
            (!layer.m_gameState.m_isDualMode || (layer.m_player2 && !layer.m_player2->m_isDead));
    }
    bool testLevel(GJBaseGameLayer& layer) {
        return canDeliver(layer) && lifecycleReady() && inputsReady() && ready() &&
            layer.m_isPracticeMode && !layer.m_isPlatformer &&
            (!layer.m_gameState.m_isDualMode || ghost::linkedDual(*PlayLayer::get()));
    }
    bool ordinaryPlayerDt(float dt) {
        return zadkiel::ordinaryNativePlayerDelta(dt);
    }
    bool adaptiveLevel(GJBaseGameLayer& layer) {
        return canDeliver(layer) && enabled(buttonHook) && enabled(playerUpdateHook) &&
            lifecycleReady() && !layer.m_isPlatformer &&
            (!layer.m_gameState.m_isDualMode || ghost::linkedDual(*PlayLayer::get()));
    }
    bool delayTest() { return Mod::get()->getSettingValue<bool>("delay-test"); }
    bool adaptive() { return Mod::get()->getSettingValue<bool>("adaptive-early"); }
    bool timingEnabled() { return delayTest() || adaptive(); }
    bool scriptTest() { return Mod::get()->getSettingValue<bool>("script-test"); }
    void deliver(GJBaseGameLayer& layer, int button, bool down, bool player1) {
        bool old = injecting;
        injecting = true;
        layer.handleButton(down, button, player1);
        injecting = old;
    }
    void drain(GJBaseGameLayer& layer, std::uint64_t due) {
        pending.drain(due, [&](auto const& event) {
            if (!canDeliver(layer)) {
                log::info("[Zadkiel] delay_cancel cmd={} due={}", sequence, event.due);
                pending.clear();
                return;
            }
            log::info("[Zadkiel] delay_deliver cmd={} due={} button={} down={}",
                sequence, event.due, event.button, static_cast<int>(event.down));
            auto epoch = audit::epoch;
            bool show = zadkiel::showCorrection(event.predicted, event.down, inCommand && eligible,
                due != all, event.raw, event.due, sequence);
            deliver(layer, event.button, event.down, event.player1);
            if (show && epoch == audit::epoch && canDeliver(layer) && eligible)
                commandPopup = static_cast<unsigned>(event.due - event.raw);
        });
    }
    void drainAdaptive(GJBaseGameLayer& layer, bool scheduled) {
        adaptivePending.drain(scheduled ? playerTick : all, [&](auto const& event) {
            if (!canDeliver(layer)) { adaptivePending.clear(); return; }
            auto epoch = audit::epoch;
            bool show = zadkiel::showCorrection(event.predicted, event.down, ordinaryPlayerDt(playerDt),
                scheduled, event.raw, event.due, playerTick);
            deliver(layer, event.button, event.down, event.player1);
            if (show && epoch == audit::epoch && canDeliver(layer)) {
                framePopup = static_cast<unsigned>(event.due - event.raw);
                ++deliveredCorrections;
                totalCorrectionTicks += framePopup;
                largestCorrection = std::max(largestCorrection, framePopup);
                log::info("[Zadkiel] adaptive_delivered tick={} offset={}", playerTick, framePopup);
            }
        });
    }
    bool interceptAdaptive(GJBaseGameLayer& layer, bool down, int button, bool p1) {
        if (button != 1 || !p1) return false;
        if (!adaptive() || delayTest() || scriptTest()) {
            if (!adaptivePending.empty()) drainAdaptive(layer, false);
            adaptiveShift = 0;
            return false;
        }
        ++intercepted;
        inputStatus = "unsupported level or inactive hook";
        if (!adaptiveLevel(layer) || insidePlayerUpdate || !ordinaryPlayerDt(playerDt) ||
            !std::isfinite(layer.m_gameState.m_timeWarp) ||
            std::abs(layer.m_gameState.m_timeWarp - 1.f) > 0.000001f) {
            if (!enabled(playerUpdateHook)) inputStatus = "player update hook inactive";
            else if (!lifecycleReady()) inputStatus = "lifecycle hook inactive";
            else if (!canDeliver(layer)) inputStatus = "player not active";
            else if (layer.m_isPlatformer) inputStatus = "platformer unsupported";
            else if (!adaptiveLevel(layer)) inputStatus = "dual input unsupported";
            else if (insidePlayerUpdate) inputStatus = "mid-step input";
            else if (playerDt == 0.f) inputStatus = "waiting for first native player update";
            else if (!ordinaryPlayerDt(playerDt)) inputStatus = "unsupported native player delta";
            else inputStatus = "time warp unsupported";
            if (!adaptivePending.empty()) drainAdaptive(layer, false);
            adaptiveShift = 0;
            log::info("[Zadkiel] adaptive bypass: {} native_dt={:.9f} player_tick={} warp={:.6f}",
                inputStatus, playerDt, playerTick, layer.m_gameState.m_timeWarp);
            return false;
        }
        auto raw = playerTick + 1;
        unsigned delay = 0;
        bool predicted = false;
        if (!adaptivePending.empty()) {
            delay = adaptiveShift;
            inputStatus = "paired queued input";
        } else if (!trajectory::allowsCorrection()) {
            inputStatus = "trajectory gate";
        } else if (!down && adaptiveShift &&
                   !layer.m_player1->m_isShip && !layer.m_player1->m_isDart &&
                   !layer.m_player1->m_isRobot && !layer.m_player1->m_isSwing) {
            delay = adaptiveShift;
            inputStatus = "paired release";
        } else {
            auto result = ghost::evaluate(*PlayLayer::get(), down, down ? 0u : adaptiveShift, playerDt);
            ++predictions;
            lastDelay = 0;
            inputStatus = ghost::reason;
            if (result.status == zadkiel::PredictionStatus::corrected) {
                delay = result.delay;
                predicted = true;
                lastDelay = static_cast<int>(delay);
                inputStatus = "correction scheduled";
            } else if (result.status == zadkiel::PredictionStatus::rawSafe) inputStatus = "raw input survived";
            else {
                ++rawFallbacks;
                if (result.status == zadkiel::PredictionStatus::noSurvivor) {
                    inputStatus = "no surviving candidate";
                    if (layer.m_isPracticeMode && inCommand && inQueue && eligible && !playerUpdated)
                        historical::evaluate(*PlayLayer::get(), down);
                } else if (result.status == zadkiel::PredictionStatus::budget) inputStatus = "prediction budget exhausted";
            }
            log::info("[Zadkiel] adaptive tick={} down={} result={} delay={} tried={} reason={}",
                playerTick, static_cast<int>(down), static_cast<int>(result.status), delay, result.tried, inputStatus);
        }
        if (delay && adaptivePending.push({raw+delay,button,down,p1,raw,predicted})) {
            if (predicted) ++corrections;
            if (down) adaptiveShift = delay;
            historical::clear();
            trajectory::check.invalidate();
            return true;
        }
        if (!adaptivePending.empty()) drainAdaptive(layer, false);
        adaptiveShift = 0;
        return false;
    }
    void cancel(GJBaseGameLayer& layer, bool flushInputs) {
        historical::clear();
        trajectory::check.reset();
        restorationTested = false;
        commandPopup = framePopup = 0;
        if (auto* play = PlayLayer::get(); play && active(&layer)) feedback::clear(*play);
        bool held = scriptHeld;
        eligible = scriptArmed = scriptHeld = false;
        shiftedDelay = 0;
        adaptiveShift = 0;
        playerDt = 0.f;
        commandClock.reset();
        if (flushInputs && canDeliver(layer)) {
            drain(layer, all);
            drainAdaptive(layer, false);
            if (held && canDeliver(layer)) deliver(layer, 1, false, true);
        }
        pending.clear();
        adaptivePending.clear();
    }
    void scripted(GJBaseGameLayer& layer, unsigned index) {
        if (!scriptArmed) return;
        if (index < scriptOrigin || (index-scriptOrigin)%2) {
            cancel(layer, true);
            return;
        }
        auto offset = (index-scriptOrigin)/2;
        if (offset >= 132) {
            if (scriptHeld) deliver(layer, 1, false, true);
            scriptArmed = scriptHeld = false;
        } else if (offset >= 120 && !scriptHeld) {
            if (offset != 120) {
                scriptArmed = false;
                log::info("[Zadkiel] script cancelled: missed command boundary");
                return;
            }
            scriptHeld = true;
            deliver(layer, 1, true, true);
        }
    }
}

zadkiel::panel::Stats zadkiel::panel::readStats() {
    return {intercepted,predictions,deliveredCorrections,rawFallbacks,
        trajectory::check.matched,trajectory::check.mismatched,largestCorrection,
        totalCorrectionTicks,playerDt,inputStatus};
}

class $modify(ZadkielPausePanel, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        zadkiel::panel::attach(this);
    }
};

class $modify(ZadkielMenuPanel, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        zadkiel::panel::attach(this);
        return true;
    }
};

class $modify(ZadkielTrace, GJBaseGameLayer) {
    static void onModify(auto& self) {
        auto f = self.getHook("GJBaseGameLayer::update");
        auto c = self.getHook("GJBaseGameLayer::processCommands");
        auto q = self.getHook("GJBaseGameLayer::processQueuedButtons");
        auto b = self.getHook("GJBaseGameLayer::handleButton");
        if (q) queueHook = q.unwrap();
        if (b) buttonHook = b.unwrap();
        if (!queueHook || !buttonHook)
            log::warn("[Zadkiel] input trace unavailable: required hook missing");
        (void)self.setHookPriority("GJBaseGameLayer::handleButton", -1000000);
        if (f) frameHook = f.unwrap();
        if (c) commandHook = c.unwrap();
        if (!frameHook || !commandHook) {
            if (frameHook) frameHook->setAutoEnable(false);
            if (commandHook) commandHook->setAutoEnable(false);
            log::error("[Zadkiel] disabled: required hook registration missing");
        } else log::info("[Zadkiel] both trace hooks registered; runtime check pending");
    }

    void update(float dt) {
        if (ghost::running) { ghost::unsupported = true; return; }
        if (active(this) && ready()) {
            ++frame;
            if (traceEnabled() && sequence < traceLimit() && frame <= 120000)
                log::info("[Zadkiel] frame={} dt={:.9f}", frame, dt);
        }
        GJBaseGameLayer::update(dt);
        if (active(this)) {
            auto* play = PlayLayer::get();
            if (!feedback::enabled()) feedback::clear(*play);
            else if (framePopup) feedback::show(*play, framePopup);
            framePopup = 0;
            auto* ui = play->m_uiLayer;
            if (ui) {
                auto* node = ui->getChildByTag(overlayTag);
                if (Mod::get()->getSettingValue<bool>("show-overlay")) {
                    auto* label = typeinfo_cast<cocos2d::CCLabelBMFont*>(node);
                    if (node && !label) return;
                    if (!label) {
                        label = cocos2d::CCLabelBMFont::create("", "bigFont.fnt");
                        if (label) {
                            label->setScale(0.35f);
                            label->setAnchorPoint({0.f, 1.f});
                            label->setPosition({5.f, cocos2d::CCDirector::sharedDirector()->getWinSize().height-5.f});
                            ui->addChild(label, 100, overlayTag);
                        }
                    }
                    if (label) {
                        auto value = fmt::format("Zadkiel | input {} | probes {} | saved {} | dt {:.4f} | {}",
                            intercepted, predictions, deliveredCorrections, playerDt, inputStatus);
                        label->setString(value.c_str());
                    }
                } else if (node) ui->removeChild(node, true);
            }
        }
    }

    void processQueuedButtons(float dt, bool clearInputQueue) {
        if (ghost::running) { ghost::unsupported = true; return; }
        bool ours = active(this) && inputsReady() && ready();
        if (ours && traceEnabled() && sequence < traceLimit()) {
            for (auto const& input : m_queuedButtons) {
                if (queueSequence >= traceLimit()) break;
                log::info("[Zadkiel] queued={} frame={} cmd={} button={} down={} p2={} native_step={} timestamp={:.17g}",
                    ++queueSequence, frame, sequence, static_cast<int>(input.m_button),
                    static_cast<int>(input.m_isPush), static_cast<int>(input.m_isPlayer2),
                    input.m_step, input.m_timestamp);
            }
        }
        bool prior = inQueue;
        inQueue = ours && inCommand;
        if (inQueue && eligible && !playerUpdated && testLevel(*this))
            drain(*this, sequence);
        GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
        inQueue = prior;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (ghost::running) { ghost::unsupported = true; return; }
        if (active(this) && enabled(buttonHook)) {
            trajectory::check.invalidate();
            if (!injecting) {
                if (scriptHeld || (scriptArmed && (inCommand || down))) {
                    log::info("[Zadkiel] script cancelled by native input");
                    cancel(*this, true);
                }
                if (interceptAdaptive(*this, down, button, isPlayer1)) return;
                bool canShift = inQueue && inCommand && eligible && !playerUpdated && testLevel(*this) &&
                    delayTest() && !scriptTest() && isPlayer1 && button == 1 && !m_gameState.m_isDualMode;
                unsigned delay = 0;
                bool predicted = false;
                if (canShift) {
                    if (!pending.empty()) {
                        if (!down) delay = shiftedDelay;
                    } else if (delayTest()) {
                        delay = down ? 1u : shiftedDelay;
                    }
                }
                if (delay && pending.push({sequence + delay, button, down, isPlayer1, sequence, predicted})) {
                    historical::clear();
                    shiftedDelay = down ? delay : 0;
                    log::info("[Zadkiel] delay_request cmd={} due={} button={} down={}",
                        sequence, sequence+delay, button, static_cast<int>(down));
                    return;
                }
                if (!pending.empty()) drain(*this, all);
                if (isPlayer1 && button == 1) shiftedDelay = 0;
            }
            historical::record(down, button, isPlayer1, inCommand && inQueue && !injecting && !playerUpdated);
            if (traceEnabled() && sequence <= traceLimit() && dispatchSequence < traceLimit()) {
                auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                log::info("[Zadkiel] dispatch={} frame={} cmd={} button={} down={} p2={} native_step={} observed_ns={}",
                    ++dispatchSequence, frame, sequence, button, static_cast<int>(down),
                    static_cast<int>(!isPlayer1), m_currentStep, ns);
                audit::writeEvent({3, audit::epoch, sequence, static_cast<std::uint64_t>(button),
                    down, !isPlayer1, static_cast<std::uint64_t>(m_currentStep), injecting, inCommand, inQueue});
            }
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (ghost::running) { ghost::unsupported = true; return; }
        if (!active(this) || !ready() || inCommand) {
            GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
            return;
        }
        ++sequence;
        auto seq = sequence;
        auto index = m_gameState.m_commandIndex;
        auto epoch = audit::epoch;
        commandPopup = 0;
        inCommand = true;
        playerUpdated = false;
        eligible = commandClock.begin(index, dt, isHalfTick, m_gameState.m_timeWarp);
        if (traceEnabled() && sequence <= traceLimit()) {
            log::info("[Zadkiel] cmd={} frame={} dt={:.9f} half={} last={} index={} step={} warp={:.6f}",
                sequence, frame, dt, static_cast<int>(isHalfTick),
                static_cast<int>(isLastTick), index, m_currentStep, m_gameState.m_timeWarp);
        }
        bool const level = testLevel(*this);
        if (level && eligible && !restorationTested && restoration::enabled() &&
            !timingEnabled() && !scriptTest() && pending.empty() && sequence % 16 == 0) {
            auto result = restoration::preview(*PlayLayer::get());
            if (result) {
                restorationTested = true;
                historical::clear();
                trajectory::check.reset();
            }
        }
        if (level && eligible && !m_gameState.m_isDualMode && historical::enabled() && !delayTest() && !scriptTest() && pending.empty())
            historical::capture(*PlayLayer::get(), index);
        else historical::clear();
        if (!level) {
            if (!pending.empty() || scriptArmed || scriptHeld || shiftedDelay)
                cancel(*this, canDeliver(*this));
        } else if (!eligible || !timingEnabled() || scriptTest()) {
            if (!pending.empty()) drain(*this, all);
            shiftedDelay = 0;
        }
        if (level && eligible && !scriptTest() && pending.empty() && !delayTest())
            trajectory::arm(*PlayLayer::get(), sequence);
        else if (!level || !eligible || scriptTest() || delayTest())
            trajectory::check.reset();
        if (level && !m_gameState.m_isDualMode && scriptTest() && audit::ready()) {
            if (eligible) scripted(*this, index);
            else if (scriptHeld) cancel(*this, true);
        } else if (scriptArmed || scriptHeld) cancel(*this, canDeliver(*this));
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        inCommand = false;
        if (!active(this) || epoch != audit::epoch) {
            commandPopup = framePopup = 0;
            trajectory::check.reset();
            commandClock.reset();
            eligible = false;
            return;
        }
        bool full = commandClock.end(m_gameState.m_commandIndex);
        trajectory::finish(*PlayLayer::get(), seq, full);
        eligible = false;
        if (pending.hasDue(sequence)) {
            log::warn("[Zadkiel] missed input delivery boundary; flushing pending inputs");
            cancel(*this, canDeliver(*this));
        }
        if (!full) {
            trajectory::check.reset();
            historical::clear();
            if (!pending.empty() || scriptHeld) cancel(*this, canDeliver(*this));
        }
        if (full && commandPopup && canDeliver(*this))
            framePopup = commandPopup;
        commandPopup = 0;
        if (seq <= traceLimit() && audit::ready())
            audit::record(*this, seq, index, isHalfTick, full);
    }
};

class $modify(ZadkielCheckpointAudit, PlayLayer) {
    static void onModify(auto& self) {
        auto c = self.getHook("PlayLayer::createCheckpoint");
        auto r = self.getHook("PlayLayer::loadFromCheckpoint");
        auto z = self.getHook("PlayLayer::resetLevel");
        auto e = self.getHook("PlayLayer::onExit");
        auto d = self.getHook("PlayLayer::destroyPlayer");
        auto p = self.getHook("PlayLayer::pauseGame");
        ghost::require(self, "PlayLayer::destroyPlayer");
        ghost::require(self, "PlayLayer::levelComplete");
        ghost::require(self, "PlayLayer::playEndAnimationToPos");
        if (c) audit::createHook = c.unwrap();
        if (r) audit::restoreHook = r.unwrap();
        if (z) resetHook = z.unwrap();
        if (e) exitHook = e.unwrap();
        if (d) deathHook = d.unwrap();
        if (p) pauseHook = p.unwrap();
        if (!c || !r || !z || !e || !d || !p)
            log::warn("[Zadkiel] checkpoint or lifecycle audit hook missing");
    }

    CheckpointObject* createCheckpoint() {
        if (ghost::running) { ghost::unsupported = true; return nullptr; }
        auto* checkpoint = PlayLayer::createCheckpoint();
        if (checkpoint && audit::ready()) {
            log::info("[Zadkiel] audit_checkpoint id={} command={}", checkpoint->m_uniqueID, checkpoint->m_commandIndex);
            audit::writeEvent({4, audit::epoch, static_cast<std::uint64_t>(checkpoint->m_uniqueID),
                static_cast<std::uint64_t>(checkpoint->m_commandIndex), checkpoint->m_player1Checkpoint != nullptr,
                checkpoint->m_player2Checkpoint != nullptr, checkpoint->m_vectorSavedObjectStateRef.size(),
                checkpoint->m_vectorActiveSaveObjectState.size(), checkpoint->m_vectorSpecialSaveObjectState.size()});
        }
        return checkpoint;
    }

    void loadFromCheckpoint(CheckpointObject* checkpoint) {
        if (ghost::running) { ghost::unsupported = true; return; }
        bool const recording = checkpoint && audit::ready();
        int id = recording ? checkpoint->m_uniqueID : 0;
        int command = recording ? checkpoint->m_commandIndex : 0;
        int attempts = recording ? m_attempts : 0;
        cancel(*this, false);
        ghost::drop();
        PlayLayer::loadFromCheckpoint(checkpoint);
        audit::boundary(2);
        if (recording) {
            log::info("[Zadkiel] audit_restore epoch={} id={} checkpoint_command={}", audit::epoch, id, command);
            audit::writeEvent({2, audit::epoch, static_cast<std::uint64_t>(id), static_cast<std::uint64_t>(command),
                static_cast<std::uint64_t>(attempts), static_cast<std::uint64_t>(m_attempts)});
            if (scriptTest() && lifecycleReady() && inputsReady() && m_isPracticeMode &&
                !m_isPlatformer && !m_gameState.m_isDualMode) {
                scriptOrigin = m_gameState.m_commandIndex;
                scriptArmed = true;
                log::info("[Zadkiel] script armed epoch={} origin={}", audit::epoch, scriptOrigin);
            }
        }
    }

    void resetLevel() {
        if (ghost::running) { ghost::unsupported = true; return; }
        cancel(*this, false);
        ghost::drop();
        audit::boundary(1);
        PlayLayer::resetLevel();
    }

    void onExit() {
        if (ghost::running) { ghost::unsupported = true; return; }
        cancel(*this, false);
        ghost::drop();
        audit::boundary(3);
        audit::flush();
        PlayLayer::onExit();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (ghost::running) {
            if (ghost::isGhost(player)) ghost::dead = true;
            else ghost::unsupported = true;
            return;
        }
        if (historical::enabled() && !historical::history.empty())
            log::info("[Zadkiel] death at command={} history={} (not intercepted)", sequence, historical::history.size());
        cancel(*this, false);
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        if (ghost::running) { ghost::unsupported = true; return; }
        PlayLayer::levelComplete();
    }
    void playEndAnimationToPos(cocos2d::CCPoint position) {
        if (ghost::running) { ghost::unsupported = true; return; }
        PlayLayer::playEndAnimationToPos(position);
    }
    void pauseGame(bool unfocused) {
        if (ghost::running) { ghost::unsupported = true; return; }
        cancel(*this, canDeliver(*this));
        PlayLayer::pauseGame(unfocused);
    }
};

class $modify(ZadkielGuardPlayerObject, PlayerObject) {
    static void onModify(auto& self) {
        auto updateHook = self.getHook("PlayerObject::update");
        if (updateHook) playerUpdateHook = updateHook.unwrap();
        (void)self.setHookPriority("PlayerObject::update", -1000000);
        ghost::require(self, "PlayerObject::update");
        ghost::require(self, "PlayerObject::incrementJumps");
        ghost::require(self, "PlayerObject::playDeathEffect");
        ghost::require(self, "PlayerObject::playerDestroyed");
        ghost::require(self, "PlayerObject::playCompleteEffect");
        ghost::require(self, "PlayerObject::ringJump");
        ghost::require(self, "PlayerObject::spawnCircle");
        ghost::require(self, "PlayerObject::spawnDualCircle");
        ghost::require(self, "PlayerObject::spawnPortalCircle");
        ghost::require(self, "PlayerObject::spawnScaleCircle");
        ghost::require(self, "PlayerObject::playBumpEffect");
        ghost::require(self, "PlayerObject::playSpawnEffect");
        ghost::require(self, "PlayerObject::activateStreak");
        ghost::require(self, "PlayerObject::playSpiderDashEffect");
        ghost::require(self, "PlayerObject::toggleGhostEffect");
        ghost::require(self, "PlayerObject::createFadeOutDartStreak");
        ghost::require(self, "PlayerObject::fadeOutStreak2");
    }
    void update(float dt) {
        if (ghost::running) {
            if (!ghost::isGhost(static_cast<PlayerObject*>(this))) {
                ghost::unsupported = true;
                return;
            }
            PlayerObject::update(dt);
            return;
        }
        auto* play = PlayLayer::get();
        bool first = play && static_cast<PlayerObject*>(this) == play->m_player1 && !play->m_isPaused;
        if (first) {
            ++playerTick;
            if (playerDt == 0.f || ordinaryPlayerDt(playerDt) != ordinaryPlayerDt(dt))
                log::info("[Zadkiel] native_player_step dt={:.9f} expected={:.9f} ordinary={}",
                    dt, zadkiel::nativePlayerDelta, ordinaryPlayerDt(dt));
            playerDt = dt;
            if (!adaptivePending.empty()) {
                bool scheduled = adaptive() && !delayTest() && !scriptTest() && adaptiveLevel(*play) &&
                    ordinaryPlayerDt(dt) && std::abs(play->m_gameState.m_timeWarp - 1.f) < 0.000001f;
                drainAdaptive(*play, scheduled);
                if (!scheduled) adaptiveShift = 0;
            }
            if (inCommand && !playerUpdated) {
                if (eligible && pending.hasDue(sequence) && testLevel(*play)) drain(*play, sequence);
                playerUpdated = true;
            }
        }
        bool prior = insidePlayerUpdate;
        if (first) insidePlayerUpdate = true;
        PlayerObject::update(dt);
        insidePlayerUpdate = prior;
    }
    void incrementJumps() {
        if (ghost::running) { return; }
        PlayerObject::incrementJumps();
    }
    void playDeathEffect() {
        if (ghost::running) { return; }
        PlayerObject::playDeathEffect();
    }
    void playerDestroyed(bool noEffects) {
        if (ghost::running) {
            if (ghost::isGhost(static_cast<PlayerObject*>(this))) ghost::dead = true;
            else ghost::unsupported = true;
            return;
        }
        PlayerObject::playerDestroyed(noEffects);
    }
    void playCompleteEffect(bool noEffects, bool instant) {
        if (ghost::running) { ghost::unsupported = true; return; }
        PlayerObject::playCompleteEffect(noEffects, instant);
    }
    void ringJump(RingObject* object, bool skipCheck) {
        if (ghost::running) {
            if (!ghost::interactions || !ghost::isGhost(static_cast<PlayerObject*>(this)) ||
                !ghost::interactionType(object) || !ghost::remember(object)) {
                ghost::unsupported = true;
                return;
            }
        }
        PlayerObject::ringJump(object, skipCheck);
    }
    void spawnCircle() {
        if (ghost::running) { return; }
        PlayerObject::spawnCircle();
    }
    void spawnDualCircle() {
        if (ghost::running) { return; }
        PlayerObject::spawnDualCircle();
    }
    void spawnPortalCircle(cocos2d::ccColor3B color, float radius) {
        if (ghost::running) { return; }
        PlayerObject::spawnPortalCircle(color, radius);
    }
    void spawnScaleCircle() {
        if (ghost::running) { return; }
        PlayerObject::spawnScaleCircle();
    }
    void playBumpEffect(int type, GameObject* object) {
        if (ghost::running) { return; }
        PlayerObject::playBumpEffect(type, object);
    }
    void playSpawnEffect() {
        if (ghost::running) { return; }
        PlayerObject::playSpawnEffect();
    }
    void activateStreak() {
        if (ghost::running) { return; }
        PlayerObject::activateStreak();
    }
    void playSpiderDashEffect(cocos2d::CCPoint from, cocos2d::CCPoint to) {
        if (ghost::running) { ghost::unsupported = true; return; }
        PlayerObject::playSpiderDashEffect(from, to);
    }
    void toggleGhostEffect(GhostType type) {
        if (ghost::running) { return; }
        PlayerObject::toggleGhostEffect(type);
    }
    void createFadeOutDartStreak() {
        if (ghost::running) { return; }
        PlayerObject::createFadeOutDartStreak();
    }
    void fadeOutStreak2(float duration) {
        if (ghost::running) { return; }
        PlayerObject::fadeOutStreak2(duration);
    }
};

class $modify(ZadkielGuardHardStreak, HardStreak) {
    static void onModify(auto& self) {
        ghost::require(self, "HardStreak::addPoint");
    }
    void addPoint(cocos2d::CCPoint point) {
        if (ghost::running) { return; }
        HardStreak::addPoint(point);
    }
};

class $modify(ZadkielGuardGameObject, GameObject) {
    static void onModify(auto& self) {
        ghost::require(self, "GameObject::playShineEffect");
    }
    void playShineEffect() {
        if (ghost::running) { return; }
        GameObject::playShineEffect();
    }
};

class $modify(ZadkielGuardRingObject, RingObject) {
    static void onModify(auto& self) {
        ghost::require(self, "RingObject::spawnCircle");
    }
    void spawnCircle() {
        if (ghost::running) return;
        RingObject::spawnCircle();
    }
};

class $modify(ZadkielGuardEffectGameObject, EffectGameObject) {
    static void onModify(auto& self) {
        ghost::require(self, "EffectGameObject::triggerObject");
    }
    void triggerObject(GJBaseGameLayer* gameLayer, int id, std::vector<int> const* keys) {
        if (ghost::running) { ghost::unsupported = true; return; }
        EffectGameObject::triggerObject(gameLayer, id, keys);
    }
};

class $modify(ZadkielGuardGJBaseGameLayer, GJBaseGameLayer) {
    static void onModify(auto& self) {
        ghost::require(self, "GJBaseGameLayer::playerTouchedRing");
        ghost::require(self, "GJBaseGameLayer::flipGravity");
        ghost::require(self, "GJBaseGameLayer::gameEventTriggered");
        ghost::require(self, "GJBaseGameLayer::playerWillSwitchMode");
        ghost::require(self, "GJBaseGameLayer::toggleGroupTriggered");
        ghost::require(self, "GJBaseGameLayer::spawnGroup");
        ghost::require(self, "GJBaseGameLayer::toggleGroup");
        ghost::require(self, "GJBaseGameLayer::pickupItem");
        ghost::require(self, "GJBaseGameLayer::updateCounters");
        ghost::require(self, "GJBaseGameLayer::activateItemEditTrigger");
        ghost::require(self, "GJBaseGameLayer::activateItemCompareTrigger");
        ghost::require(self, "GJBaseGameLayer::canBeActivatedByPlayer");
        ghost::require(self, "GJBaseGameLayer::collisionCheckObjects");
    }
    void playerTouchedRing(PlayerObject* p, RingObject* r) {
        if (ghost::running && (!ghost::interactions || !ghost::isGhost(p) ||
            !ghost::interactionType(r) || !ghost::remember(r))) {
            ghost::unsupported = true;
            return;
        }
        GJBaseGameLayer::playerTouchedRing(p, r);
    }
    void flipGravity(PlayerObject* p, bool flip, bool noEffects) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::flipGravity(p, flip, noEffects);
    }
    void gameEventTriggered(GJGameEvent event, int material, int playerID) {
        if (ghost::running) { return; }
        GJBaseGameLayer::gameEventTriggered(event, material, playerID);
    }
    void playerWillSwitchMode(PlayerObject* p, GameObject* o) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::playerWillSwitchMode(p, o);
    }
    void toggleGroupTriggered(int group, bool active, std::vector<int> const& keys, int trigger, int control) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::toggleGroupTriggered(group, active, keys, trigger, control);
    }
    void spawnGroup(int group, bool ordered, double delay, std::vector<int> const& keys, int trigger, int control) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::spawnGroup(group, ordered, delay, keys, trigger, control);
    }
    void toggleGroup(int group, bool active) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::toggleGroup(group, active);
    }
    void pickupItem(EffectGameObject* object) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::pickupItem(object);
    }
    void updateCounters(int id, int value) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::updateCounters(id, value);
    }
    void activateItemEditTrigger(ItemTriggerGameObject* object) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::activateItemEditTrigger(object);
    }
    void activateItemCompareTrigger(ItemTriggerGameObject* object, std::vector<int> const& keys) {
        if (ghost::running) { ghost::unsupported = true; return; }
        GJBaseGameLayer::activateItemCompareTrigger(object, keys);
    }
    bool canBeActivatedByPlayer(PlayerObject* p, EffectGameObject* o) {
        if (ghost::running && (!ghost::interactions || !ghost::isGhost(p) ||
            !ghost::interactionType(o) || !ghost::remember(o))) {
            ghost::unsupported = true;
            return false;
        }
        return GJBaseGameLayer::canBeActivatedByPlayer(p, o);
    }
    void collisionCheckObjects(PlayerObject* p, std::vector<GameObject*>* objects, int count, float dt) {
        if (!ghost::running) {
            GJBaseGameLayer::collisionCheckObjects(p, objects, count, dt);
            return;
        }
        if (!ghost::isGhost(p) || !objects || count < 0 ||
            static_cast<std::size_t>(count) > objects->size() || count > 2048) {
            ghost::unsupported = true;
            return;
        }
        std::vector<GameObject*> relevant;
        relevant.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) {
            auto* o = (*objects)[static_cast<std::size_t>(i)];
            if (!o) continue;
            if (ghost::portals && ghost::portalType(o)) {
                if (p->getObjectRect().intersectsRect(o->getObjectRect())) {
                    ghost::unsupported = true;
                    return;
                }
                continue;
            }
            if (o->m_objectType == GameObjectType::Decoration && !o->m_isTrigger) continue;
            if (!ghost::allowed(o)) {
                if (ghost::localCollision && !p->getObjectRect().intersectsRect(o->getObjectRect())) continue;
                ghost::reason = "unsupported nearby collision object";
                ghost::unsupported = true;
                return;
            }
            if (!ghost::remember(o)) {
                ghost::reason = "collision journal limit";
                ghost::unsupported = true;
                return;
            }
            relevant.push_back(o);
        }
        if (!relevant.empty())
            GJBaseGameLayer::collisionCheckObjects(p, &relevant, static_cast<int>(relevant.size()), dt);
    }
};

