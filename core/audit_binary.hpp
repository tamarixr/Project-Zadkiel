#pragma once
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string_view>

namespace zadkiel {
class AuditWriter {
    std::ofstream out;
    std::uint64_t bytes{};
    unsigned pending{};
public:
    static constexpr std::string_view magic{"ZDKAUD2\0", 8};
    static constexpr std::uint64_t limit = 256ull * 1024 * 1024;
    static constexpr std::uint64_t maxWords = 2048;
    bool opened() const { return out.is_open(); }
    void open(std::filesystem::path const& path) {
        static_assert(std::endian::native == std::endian::little);
        if (out.is_open()) throw std::runtime_error("audit already open");
        std::filesystem::create_directories(path.parent_path());
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.open(path, std::ios::binary | std::ios::trunc);
        out.write(magic.data(), static_cast<std::streamsize>(magic.size()));
        bytes = magic.size();
        pending = 0;
    }
    void flush() { if (out.is_open()) out.flush(); pending = 0; }
    void write(std::span<std::uint64_t const> words, bool immediate = false) {
        auto n = static_cast<std::uint64_t>(words.size());
        if (!n || n > maxWords || bytes + (n+1)*8 > limit)
            throw std::runtime_error("audit record or file limit exceeded");
        out.write(reinterpret_cast<char const*>(&n), sizeof(n));
        out.write(reinterpret_cast<char const*>(words.data()), static_cast<std::streamsize>(n*8));
        bytes += (n+1)*8;
        if (++pending >= 128 || immediate) flush();
    }
};
}
