#include "../core/presets.hpp"
#include <cstdlib>
#include <iostream>
using namespace zadkiel;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while(false)
static_assert(presetIndex(presets[2].values)==2);
static_assert(!presets[0].values.enabled);
static_assert(valid(presets[4].values));
int main() {
    for (auto const& preset : presets) {
        auto restored=decodeProfile(encodeProfile(preset.values));
        CHECK(restored && *restored==preset.values);
    }
    Profile custom{true,7,37,6,13};
    CHECK(presetIndex(custom)==-1);
    CHECK(decodeProfile(encodeProfile(custom))==custom);
    for (auto raw : {"","1:3:24:2","1:3:24:2:0:1","2:3:24:2:0","1:25:24:2:0",
                     "1:3:0:2:0","1:3:121:2:0","1:3:24:11:0","1:3:24:2:32",
                     "1:-1:24:2:0","1:3:24:2:x","1:3:24:2:0x","1:3:24::0"})
        CHECK(!decodeProfile(raw));
    CHECK(decodeProfile("0:0:1:1:0").has_value());
}
