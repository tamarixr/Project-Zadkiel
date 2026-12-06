#include "../core/trajectory.hpp"
#include <cstdlib>
#include <iostream>
using namespace zadkiel;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)
int main() {
    TrajectoryCheck c;
    CHECK(!c.pending());
    c.arm(16,{1,2,3});
    CHECK(c.pending() && !c.compare(16,{1,2,3}));
    CHECK(c.matched==1 && c.consecutive==1 && !c.pending());
    c.arm(32,{1,2,3});
    CHECK(c.compare(32,{1,9,3})==1);
    CHECK(c.mismatched==1 && c.consecutive==0);
    c.arm(48,{1,2});
    CHECK(c.compare(48,{1,2,3})==2);
    c.arm(64,{1});
    c.invalidate();
    CHECK(c.skipped==1 && !c.pending());
    c.arm(80,{1});
    CHECK(!c.compare(81,{1}) && c.skipped==2);
    for (unsigned i=0;i<8;++i) {
        c.arm(100+i,{1});
        CHECK(!c.compare(100+i,{1}));
    }
    CHECK(c.consecutive==8);
    c.reset();
    CHECK(c.consecutive==0);
}
