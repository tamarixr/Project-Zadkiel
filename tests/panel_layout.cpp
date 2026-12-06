#include "../core/panel_layout.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace zadkiel;
#define CHECK(x) do { if(!(x)) {std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);} } while(false)
int main() {
    for(float w : {180.f,320.f,480.f,900.f})
        for(float h : {100.f,240.f,600.f})
            for(float x : {-1.f,0.f,.5f,1.f,2.f})
                for(float y : {0.f,.5f,1.f})
                    for(float scale : {.1f,.65f,1.f,1.25f,10.f}) {
                        auto l=fitPanel(w,h,{x,y,scale});
                        CHECK(l.scale>0.f);
                        CHECK(l.x-panelWidth*l.scale*.5f>=-.001f);
                        CHECK(l.y-panelHeight*l.scale*.5f>=-.001f);
                        CHECK(l.x+panelWidth*l.scale*.5f<=w+.001f);
                        CHECK(l.y+panelHeight*l.scale*.5f<=h+.001f);
                    }
    auto edge=fitPanel(900,600,{0,0,1});
    CHECK(edge.x>=panelWidth*.5f+10.f && edge.y>=panelHeight*.5f+10.f);
    auto l=fitPanel(900,600,{});
    CHECK(l.x==450 && l.y==300 && l.scale==1);
    auto nan=std::numeric_limits<float>::quiet_NaN();
    auto clean=sanitizePanel({nan,nan,nan});
    CHECK(clean.x==.5f && clean.y==.5f && clean.scale==1.f);
    CHECK(fitPanel(0,600,{}).scale==0);
    CHECK(fitPanel(nan,600,{}).scale==0);
}
