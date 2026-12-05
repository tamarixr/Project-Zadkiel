#pragma once
#include <chrono>
namespace zadkiel {
enum class Probe { survives, dies, unavailable };
enum class PredictionStatus { rawSafe, corrected, noSurvivor, unavailable, budget };
struct Prediction {
    PredictionStatus status = PredictionStatus::unavailable;
    unsigned delay = 0, tried = 0;
};
template<class Test, class Clock = std::chrono::steady_clock>
Prediction predict(unsigned maxDelay, unsigned horizon, std::chrono::nanoseconds budget, Test test, unsigned preferred = 0) {
    Prediction result;
    if (!horizon || horizon > 120 || maxDelay > 24 || budget.count() <= 0) return result;
    auto deadline = Clock::now() + budget;
    if (preferred > maxDelay) preferred = 0;
    for (unsigned i = 0; i <= maxDelay; ++i) {
        unsigned delay = i;
        if (preferred) {
            if (i == 0) delay = preferred;
            else if (i <= preferred) delay = i - 1;
        }
        if (Clock::now() >= deadline) { result.status = PredictionStatus::budget; return result; }
        ++result.tried;
        auto outcome = test(delay, horizon, deadline);
        if (Clock::now() >= deadline) { result.status = PredictionStatus::budget; return result; }
        if (outcome == Probe::unavailable) return result;
        if (outcome == Probe::survives) {
            result.status = delay ? PredictionStatus::corrected : PredictionStatus::rawSafe;
            result.delay = delay;
            return result;
        }
    }
    result.status = PredictionStatus::noSurvivor;
    return result;
}
}
