#include "../core/prediction.hpp"
#include <iostream>
#include <cstdlib>
#include <vector>
using namespace zadkiel;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)
struct FakeClock {
    using duration = std::chrono::nanoseconds;
    using time_point = std::chrono::time_point<FakeClock>;
    static inline duration value{};
    static time_point now() { value += std::chrono::microseconds(10); return time_point(value); }
};
int main() {
    auto budget = std::chrono::seconds(1);
    std::vector<unsigned> seen;
    auto r = predict(3,24,budget,[&](unsigned d,unsigned h,auto){
        CHECK(h==24); seen.push_back(d); return d==2 ? Probe::survives : Probe::dies;
    });
    CHECK(r.status==PredictionStatus::corrected && r.delay==2 && r.tried==3);
    CHECK((seen==std::vector<unsigned>{0,1,2}));
    r = predict(3,24,budget,[](auto,auto,auto){return Probe::survives;});
    CHECK(r.status==PredictionStatus::rawSafe && r.delay==0 && r.tried==1);
    r = predict(3,24,budget,[](auto,auto,auto){return Probe::dies;});
    CHECK(r.status==PredictionStatus::noSurvivor && r.delay==0 && r.tried==4);
    r = predict(3,24,budget,[](unsigned d,auto,auto){return d==1?Probe::unavailable:Probe::dies;});
    CHECK(r.status==PredictionStatus::unavailable && r.delay==0);
    auto probe=[](auto,auto,auto){FakeClock::value += std::chrono::milliseconds(1);return Probe::survives;};
    r = predict<decltype(probe),FakeClock>(3,24,std::chrono::microseconds(50),probe);
    CHECK(r.status==PredictionStatus::budget && r.delay==0);
    seen.clear();
    r = predict(3,24,budget,[&](unsigned d,auto,auto) {
        seen.push_back(d);
        return d==1 ? Probe::survives : Probe::dies;
    },2);
    CHECK(r.status==PredictionStatus::corrected && r.delay==1);
    CHECK((seen==std::vector<unsigned>{2,0,1}));
    seen.clear();
    r = predict(3,24,budget,[&](unsigned d,auto,auto) {
        seen.push_back(d);
        return Probe::survives;
    },2);
    CHECK(r.delay==2 && (seen==std::vector<unsigned>{2}));
    r = predict(100,24,budget,[](auto,auto,auto){return Probe::survives;});
    CHECK(r.status==PredictionStatus::unavailable && r.tried==0);
}
