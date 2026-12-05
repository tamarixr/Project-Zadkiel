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
#include "../core/live_timing.hpp"

using namespace geode::prelude;
namespace audit = zadkiel::audit;
namespace {
    Hook* frameHook = nullptr;
    Hook* commandHook = nullptr;
    Hook* queueHook = nullptr;
    Hook* buttonHook = nullptr;
    Hook* resetHook = nullptr;
    Hook* exitHook = nullptr;
    Hook* deathHook = nullptr;
    Hook* pauseHook = nullptr;
    thread_local std::uint64_t dispatchSequence = 0, queueSequence = 0, frame = 0, sequence = 0;
    thread_local bool reported = false, inCommand = false, inQueue = false;
    thread_local bool eligible = false, injecting = false, shiftedPress = false;
    thread_local bool scriptArmed = false, scriptHeld = false;
    thread_local unsigned scriptOrigin = 0;
    thread_local zadkiel::CommandClock commandClock;
    thread_local zadkiel::DelayQueue pending;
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
    bool active(GJBaseGameLayer* layer) {
        return static_cast<GJBaseGameLayer*>(PlayLayer::get()) == layer;
    }
    bool canDeliver(GJBaseGameLayer& layer) {
        auto* play = PlayLayer::get();
        return play && active(&layer) && layer.m_player1 && !layer.m_player1->m_isDead &&
            !play->m_isPaused && !play->m_hasCompletedLevel && !layer.m_levelEndAnimationStarted;
    }
    bool testLevel(GJBaseGameLayer& layer) {
        return canDeliver(layer) && lifecycleReady() && inputsReady() && ready() &&
            layer.m_isPracticeMode && !layer.m_isPlatformer && !layer.m_gameState.m_isDualMode;
    }
    bool delayTest() { return Mod::get()->getSettingValue<bool>("delay-test"); }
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
            deliver(layer, event.button, event.down, event.player1);
        });
    }
    void cancel(GJBaseGameLayer& layer, bool flushInputs) {
        bool held = scriptHeld;
        eligible = shiftedPress = scriptArmed = scriptHeld = false;
        commandClock.reset();
        if (flushInputs && canDeliver(layer)) {
            drain(layer, all);
            if (held && canDeliver(layer)) deliver(layer, 1, false, true);
        }
        pending.clear();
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

class $modify(ZadkielTrace, GJBaseGameLayer) {
    static void onModify(auto& self) {
        auto f = self.getHook("GJBaseGameLayer::update");
        auto c = self.getHook("GJBaseGameLayer::processCommands");
        auto q = self.getHook("GJBaseGameLayer::processQueuedButtons");
        auto b = self.getHook("GJBaseGameLayer::handleButton");
        if (q) queueHook = q.unwrap();
        if (b) buttonHook = b.unwrap();
        if (!queueHook || !buttonHook) {
            if (queueHook) queueHook->setAutoEnable(false);
            if (buttonHook) buttonHook->setAutoEnable(false);
            log::warn("[Zadkiel] input trace unavailable: required hook missing");
        }
        if (f) frameHook = f.unwrap();
        if (c) commandHook = c.unwrap();
        if (!frameHook || !commandHook) {
            if (frameHook) frameHook->setAutoEnable(false);
            if (commandHook) commandHook->setAutoEnable(false);
            log::error("[Zadkiel] disabled: required hook registration missing");
        } else log::info("[Zadkiel] both trace hooks registered; runtime check pending");
    }

    void update(float dt) {
        if (active(this) && ready()) {
            ++frame;
            if (sequence < traceLimit() && frame <= 120000)
                log::info("[Zadkiel] frame={} dt={:.9f}", frame, dt);
        }
        GJBaseGameLayer::update(dt);
    }

    void processQueuedButtons(float dt, bool clearInputQueue) {
        bool ours = active(this) && inputsReady() && ready();
        if (ours && sequence < traceLimit()) {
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
        GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
        inQueue = prior;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (active(this) && inputsReady() && ready()) {
            if (!injecting) {
                if (scriptHeld || (scriptArmed && (inCommand || down))) {
                    log::info("[Zadkiel] script cancelled by native input");
                    cancel(*this, true);
                }
                bool shift = inQueue && inCommand && eligible && testLevel(*this) && delayTest() &&
                    !scriptTest() && isPlayer1 && button == 1 && (down || shiftedPress);
                if (shift && pending.push({sequence + 1, button, down, isPlayer1})) {
                    shiftedPress = down;
                    log::info("[Zadkiel] delay_request cmd={} due={} button={} down={}",
                        sequence, sequence+1, button, static_cast<int>(down));
                    return;
                }
                if (!pending.empty()) drain(*this, all);
                if (isPlayer1 && button == 1) shiftedPress = false;
            }
            if (sequence <= traceLimit() && dispatchSequence < traceLimit()) {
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
        if (!active(this) || !ready() || inCommand) {
            GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
            return;
        }
        ++sequence;
        auto seq = sequence;
        auto index = m_gameState.m_commandIndex;
        auto epoch = audit::epoch;
        inCommand = true;
        eligible = commandClock.begin(index, dt, isHalfTick, m_gameState.m_timeWarp);
        if (sequence <= traceLimit()) {
            log::info("[Zadkiel] cmd={} frame={} dt={:.9f} half={} last={} index={} step={} warp={:.6f}",
                sequence, frame, dt, static_cast<int>(isHalfTick),
                static_cast<int>(isLastTick), index, m_currentStep, m_gameState.m_timeWarp);
        }
        bool const level = testLevel(*this);
        if (!level) {
            if (!pending.empty() || scriptArmed || scriptHeld || shiftedPress)
                cancel(*this, canDeliver(*this));
        } else if (!eligible || !delayTest() || scriptTest()) {
            if (!pending.empty()) drain(*this, all);
            shiftedPress = false;
        } else drain(*this, sequence);
        if (level && scriptTest() && audit::ready()) {
            if (eligible) scripted(*this, index);
            else if (scriptHeld) cancel(*this, true);
        } else if (scriptArmed || scriptHeld) cancel(*this, canDeliver(*this));
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        inCommand = false;
        if (!active(this) || epoch != audit::epoch) {
            commandClock.reset();
            eligible = false;
            return;
        }
        bool full = commandClock.end(m_gameState.m_commandIndex);
        eligible = false;
        if (!full && (!pending.empty() || scriptHeld)) cancel(*this, canDeliver(*this));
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
        bool const recording = checkpoint && audit::ready();
        int id = recording ? checkpoint->m_uniqueID : 0;
        int command = recording ? checkpoint->m_commandIndex : 0;
        int attempts = recording ? m_attempts : 0;
        cancel(*this, false);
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
        cancel(*this, false);
        audit::boundary(1);
        PlayLayer::resetLevel();
    }

    void onExit() {
        cancel(*this, false);
        audit::boundary(3);
        audit::flush();
        PlayLayer::onExit();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        cancel(*this, false);
        PlayLayer::destroyPlayer(player, object);
    }

    void pauseGame(bool unfocused) {
        cancel(*this, canDeliver(*this));
        PlayLayer::pauseGame(unfocused);
    }
};
