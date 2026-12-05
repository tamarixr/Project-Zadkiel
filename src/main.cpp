#include <Geode/Geode.hpp>
#include <Geode/loader/Hook.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerButtonCommand.hpp>
#include <chrono>
#include <cstdint>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/CheckpointObject.hpp>
#include "native_snapshot.hpp"

using namespace geode::prelude;

namespace {
    Hook* frameHook = nullptr;
    Hook* commandHook = nullptr;
    Hook* queueHook = nullptr;
    Hook* buttonHook = nullptr;
    thread_local std::uint64_t dispatchSequence = 0;
    thread_local std::uint64_t queueSequence = 0;
    thread_local std::uint64_t frame = 0;
    thread_local std::uint64_t sequence = 0;
    thread_local bool reported = false;
    std::uint64_t traceLimit() { return zadkiel::audit::enabled() ? 60000 : 20000; }

    bool inputsReady() {
        return queueHook && buttonHook && queueHook->isEnabled() && buttonHook->isEnabled();
    }

    bool ready() {
        const bool ok = frameHook && commandHook &&
                        frameHook->isEnabled() && commandHook->isEnabled();
        if (!reported) {
            reported = true;
            if (ok) log::info("[Zadkiel] hook self-check passed; tracing only");
            else log::error("[Zadkiel] disabled: required hook unavailable or inactive");
        }
        return ok;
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
        } else {
            log::info("[Zadkiel] both trace hooks registered; runtime check pending");
        }
    }

    void update(float dt) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && ready() && sequence < traceLimit()) {
            ++frame;
            log::info("[Zadkiel] frame={} dt={:.9f}", frame, dt);
        }
        GJBaseGameLayer::update(dt);
    }

    void processQueuedButtons(float dt, bool clearInputQueue) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && inputsReady() && ready() && sequence < traceLimit()) {
            // A queue sample can contain events seen in an earlier sample.
            for (auto const& input : m_queuedButtons) {
                if (queueSequence >= traceLimit()) break;
                log::info("[Zadkiel] queued={} frame={} cmd={} button={} down={} p2={} native_step={} timestamp={:.17g}",
                          ++queueSequence, frame, sequence, static_cast<int>(input.m_button),
                          static_cast<int>(input.m_isPush), static_cast<int>(input.m_isPlayer2),
                          input.m_step, input.m_timestamp);
            }
        }
        GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && inputsReady() && ready() && sequence < traceLimit() && dispatchSequence < traceLimit()) {
            auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            log::info("[Zadkiel] dispatch={} frame={} cmd={} button={} down={} p2={} native_step={} observed_ns={}",
                      ++dispatchSequence, frame, sequence, button, static_cast<int>(down),
                      static_cast<int>(!isPlayer1), m_currentStep, ns);
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && ready() && sequence < traceLimit()) {
            ++sequence;
            log::info("[Zadkiel] cmd={} frame={} dt={:.9f} half={} last={} index={} step={} warp={:.6f}",
                      sequence, frame, dt, static_cast<int>(isHalfTick),
                      static_cast<int>(isLastTick), m_gameState.m_commandIndex,
                      m_currentStep, m_gameState.m_timeWarp);
            if (sequence == traceLimit()) log::info("[Zadkiel] trace cap reached; restart to trace again");
        }
        auto const before = sequence;
        auto const epoch = zadkiel::audit::epoch;
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) &&
            ready() && sequence == before && sequence < traceLimit() && zadkiel::audit::ready() &&
            epoch == zadkiel::audit::epoch) {
            zadkiel::audit::record(*this, sequence, isHalfTick);
        }
    }
};

class $modify(ZadkielCheckpointAudit, PlayLayer) {
    static void onModify(auto& self) {
        auto c = self.getHook("PlayLayer::createCheckpoint");
        auto r = self.getHook("PlayLayer::loadFromCheckpoint");
        if (c) zadkiel::audit::createHook = c.unwrap();
        if (r) zadkiel::audit::restoreHook = r.unwrap();
        if (!c || !r) log::warn("[Zadkiel] checkpoint audit unavailable: hook missing");
    }

    CheckpointObject* createCheckpoint() {
        auto* checkpoint = PlayLayer::createCheckpoint();
        if (checkpoint && zadkiel::audit::ready()) {
            log::info("[Zadkiel] audit_checkpoint id={} command={} p1={} p2={} dynamic={} active={} special={}",
                checkpoint->m_uniqueID, checkpoint->m_commandIndex,
                static_cast<int>(checkpoint->m_player1Checkpoint != nullptr),
                static_cast<int>(checkpoint->m_player2Checkpoint != nullptr),
                checkpoint->m_vectorSavedObjectStateRef.size(),
                checkpoint->m_vectorActiveSaveObjectState.size(),
                checkpoint->m_vectorSpecialSaveObjectState.size());
        }
        return checkpoint;
    }

    void loadFromCheckpoint(CheckpointObject* checkpoint) {
        bool const audit = checkpoint && zadkiel::audit::ready();
        int const id = audit ? checkpoint->m_uniqueID : 0;
        int const command = audit ? checkpoint->m_commandIndex : 0;
        int const attempts = audit ? m_attempts : 0;
        PlayLayer::loadFromCheckpoint(checkpoint);
        if (audit) {
            zadkiel::audit::history.clear();
            ++zadkiel::audit::epoch;
            log::info("[Zadkiel] audit_restore epoch={} id={} checkpoint_command={} attempts_before={} attempts_after={}",
                zadkiel::audit::epoch, id, command, attempts, m_attempts);
        }
    }
};
