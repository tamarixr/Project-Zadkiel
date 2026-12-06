#pragma once
#include <algorithm>
#include <cmath>

namespace zadkiel {
struct PanelPosition {
    float x=.5f, y=.5f, scale=1.f;
};
struct PanelLayout {
    float x{}, y{}, scale{};
};
inline constexpr float panelWidth=424.f, panelHeight=276.f;
inline PanelPosition sanitizePanel(PanelPosition p) {
    if (!std::isfinite(p.x)) p.x=.5f;
    if (!std::isfinite(p.y)) p.y=.5f;
    if (!std::isfinite(p.scale)) p.scale=1.f;
    p.x=std::clamp(p.x,0.f,1.f);
    p.y=std::clamp(p.y,0.f,1.f);
    p.scale=std::clamp(p.scale,.65f,1.25f);
    return p;
}
inline PanelLayout fitPanel(float w,float h,PanelPosition position) {
    if (!std::isfinite(w) || !std::isfinite(h) || w<=0 || h<=0) return {};
    auto p=sanitizePanel(position);
    float margin=std::min({10.f,w*.05f,h*.05f});
    float scale=std::min({p.scale,(w-2*margin)/panelWidth,(h-2*margin)/panelHeight});
    float halfW=panelWidth*scale*.5f,halfH=panelHeight*scale*.5f;
    return {std::clamp(p.x*w,halfW+margin,std::max(halfW+margin,w-halfW-margin)),std::clamp(p.y*h,halfH+margin,std::max(halfH+margin,h-halfH-margin)),scale};
}
}
