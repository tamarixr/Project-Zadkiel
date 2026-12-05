#include <Geode/Geode.hpp>
#include <Geode/loader/Hook.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerButtonCommand.hpp>
#include <chrono>
#include <cstdint>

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
    constexpr std::uint64_t traceLimit = 20000;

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
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && ready() && sequence < traceLimit) {
            ++frame;
            log::info("[Zadkiel] frame={} dt={:.9f}", frame, dt);
        }
        GJBaseGameLayer::update(dt);
    }

    void processQueuedButtons(float dt, bool clearInputQueue) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && inputsReady() && ready() && sequence < traceLimit) {
            // A queue sample can contain events seen in an earlier sample.
            for (auto const& input : m_queuedButtons) {
                if (queueSequence >= traceLimit) break;
                log::info("[Zadkiel] queued={} frame={} cmd={} button={} down={} p2={} native_step={} timestamp={:.17g}",
                          ++queueSequence, frame, sequence, static_cast<int>(input.m_button),
                          static_cast<int>(input.m_isPush), static_cast<int>(input.m_isPlayer2),
                          input.m_step, input.m_timestamp);
            }
        }
        GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && inputsReady() && ready() && sequence < traceLimit && dispatchSequence < traceLimit) {
            auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            log::info("[Zadkiel] dispatch={} frame={} cmd={} button={} down={} p2={} native_step={} observed_ns={}",
                      ++dispatchSequence, frame, sequence, button, static_cast<int>(down),
                      static_cast<int>(!isPlayer1), m_currentStep, ns);
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == static_cast<GJBaseGameLayer*>(this) && ready() && sequence < traceLimit) {
            ++sequence;
            log::info("[Zadkiel] cmd={} frame={} dt={:.9f} half={} last={} index={} step={} warp={:.6f}",
                      sequence, frame, dt, static_cast<int>(isHalfTick),
                      static_cast<int>(isLastTick), m_gameState.m_commandIndex,
                      m_currentStep, m_gameState.m_timeWarp);
            if (sequence == traceLimit) log::info("[Zadkiel] trace cap reached; restart to trace again");
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};
