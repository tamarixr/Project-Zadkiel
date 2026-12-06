#pragma once
#include <cstdint>
#include <optional>
#include <vector>
#include <utility>
#include <cstddef>

namespace zadkiel {
class TrajectoryCheck {
    struct Expected {
        std::uint64_t command;
        std::vector<std::uint64_t> words;
    };
    std::optional<Expected> expected;
public:
    unsigned matched{}, mismatched{}, skipped{}, consecutive{};
    void arm(std::uint64_t command, std::vector<std::uint64_t> words) {
        expected = Expected{command, std::move(words)};
    }
    bool pending() const { return expected.has_value(); }
    void invalidate() {
        if (expected) ++skipped;
        expected.reset();
    }
    void reset() { invalidate(); consecutive = 0; }
    std::optional<std::size_t> compare(std::uint64_t command, std::vector<std::uint64_t> const& actual) {
        if (!expected) return std::nullopt;
        if (expected->command != command) { invalidate(); consecutive = 0; return std::nullopt; }
        auto words = std::move(expected->words);
        expected.reset();
        std::size_t i = 0;
        while (i < words.size() && i < actual.size() && words[i] == actual[i]) ++i;
        if (i == words.size() && i == actual.size()) { ++matched; ++consecutive; return std::nullopt; }
        ++mismatched;
        consecutive = 0;
        return i;
    }
};
}
