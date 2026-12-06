#include "../core/correction_feedback.hpp"
using namespace zadkiel;
static_assert(correctionColor(1) == CorrectionColor::green);
static_assert(correctionColor(2) == CorrectionColor::yellow);
static_assert(correctionColor(3) == CorrectionColor::orange);
static_assert(correctionColor(4) == CorrectionColor::red);
static_assert(correctionColor(24) == CorrectionColor::red);
static_assert(showCorrection(true,true,true,true,10,13,13));
static_assert(!showCorrection(false,true,true,true,10,13,13));
static_assert(!showCorrection(true,false,true,true,10,13,13));
static_assert(!showCorrection(true,true,false,true,10,13,13));
static_assert(!showCorrection(true,true,true,false,10,13,13));
static_assert(!showCorrection(true,true,true,true,10,13,12));
static_assert(!showCorrection(true,true,true,true,10,13,14));
static_assert(!showCorrection(true,true,true,true,10,10,10));
static_assert(!showCorrection(true,true,true,true,10,35,35));
static_assert(!showCorrection(true,true,true,true,10,9,9));
int main() {}
