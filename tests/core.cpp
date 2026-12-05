#include "../core/timing.hpp"
#include <iostream>
#include <cstdlib>
using namespace zadkiel;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)
struct State {
    bool held[2]{};
    int pressTick = -1;
    std::uint64_t rng = 1;
    bool operator==(State const&) const = default;
};
struct Fixture {
    int safe = 5, barrier = 9;
    Outcome operator()(State& s, Tick t, std::span<Input const> events) const {
        for (auto const& e : events) {
            s.held[e.player2] = e.pressed;
            if (e.pressed && !e.player2) s.pressTick = static_cast<int>(t);
        }
        s.rng = s.rng * 6364136223846793005ULL + 1;
        if (t == barrier && s.pressTick != safe) return Outcome::dead;
        return Outcome::alive;
    }
};
Input press(Tick t, std::uint64_t id = 1) { return {id,t,1,false,true,0,0}; }
struct FakeClock {
    using duration = std::chrono::nanoseconds;
    using time_point = std::chrono::time_point<FakeClock>;
    static inline duration value{};
    static time_point now() { value += std::chrono::microseconds(100); return time_point(value); }
};
int main() {
    Config c; c.budget = std::chrono::seconds(2);
    History<State> h(32); State s;
    for (Tick t=0;t<=10;++t) { h.put(t,s); Fixture{5,99}(s,t,{}); }
    CHECK(candidates(4,c) == (std::vector<Tick>{4,5,6,7}));
    c.allowLate=true;
    CHECK(candidates(4,c) == (std::vector<Tick>{4,5,3,6,2,7,1}));
    std::vector<Input> events{press(4)};
    auto a = search(h,4,events,1,c,Fixture{});
    CHECK(a.result == Result::corrected && a.chosen == 5 && a.tried == 2);
    CHECK(events[0].tick == 4);
    events={press(6)};
    auto b = search(h,6,events,1,c,Fixture{});
    CHECK(b.result == Result::corrected && b.chosen == 5 && b.tried == 3);
    c.allowLate=false;
    CHECK(search(h,6,events,1,c,Fixture{}).result == Result::noSurvivor);
    events={press(5)};
    CHECK(search(h,5,events,1,c,Fixture{}).result == Result::unchanged);
    events={press(4),Input{2,7,1,false,false,0,0}};
    auto paired = search(h,4,events,1,c,Fixture{});
    CHECK(paired.chosen == 5 && paired.inputs[1].tick == 8);
    CHECK(search(h,4,events,1,c,Fixture{20,9}).result == Result::noSurvivor);
    CHECK(search(h,4,events,1,c,[](State&,Tick,std::span<Input const>){return Outcome::complete;}).result == Result::unchanged);
    c.budget=std::chrono::microseconds(500);
    FakeClock::value={};
    auto timeout=search<State,Fixture,FakeClock>(h,4,events,1,c,Fixture{});
    CHECK(timeout.result == Result::budgetAbort && timeout.chosen==4 && timeout.inputs==events);
    History<State> tiny(2); tiny.put(0,{}); tiny.put(1,{}); tiny.put(2,{});
    CHECK(!tiny.get(0) && tiny.get(1) && tiny.get(2));
    tiny.clear(); CHECK(!tiny.get(2));
    // Fixture replay tests ownership and restoration; it does not exercise GD physics.
    History<State> replay(10001); State baseline;
    for(Tick t=0;t<=10000;++t){replay.put(t,baseline); Fixture{5,-1}(baseline,t,{});}
    State restored=*replay.get(0);
    for(Tick t=0;t<=10000;++t){CHECK(restored==*replay.get(t));Fixture{5,-1}(restored,t,{});}
    std::cout << "All core checks passed; fixture replay matched 10001 states\n";
}
