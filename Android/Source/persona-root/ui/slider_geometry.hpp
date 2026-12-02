#pragma once

#include "panel_geometry.hpp"
#include <cmath>

namespace persona::slider_geometry {
// PSlider's 300 × 48 SVG has preserveAspectRatio="none". Positions stretch
// with the viewport; vector-effect="non-scaling-stroke" does not.
inline constexpr float rail_stroke=2.5f;
inline std::array<ImVec2,4> rail(Rect viewport){
    const float x=viewport.x,y=viewport.y,w=viewport.w,h=viewport.h/48;
    return {{{x,y+30*h},{x+w,y+18*h},{x+w,y+34*h},{x,y+40*h}}};
}
struct Tick {ImVec2 from,to;float stroke;};
inline Tick tick(Rect viewport,int i){
    const float x=viewport.x,y=viewport.y,w=viewport.w/300,h=viewport.h/48;
    return {{x+w*(i*30),y+h*((i%5?12:2)+(10-i)*1.1f)},
            {x+w*(i*30+4),y+h*(26-i*1.2f)},i%5?2.f:4.f};
}
// The visible child stroke can receive an SVG pointer event outside the
// layout box. Test the mitered rail and butt-capped ticks in screen space,
// not an enlarged rectangle. The pointer-events:none thumb is excluded.
inline bool hits(Rect viewport,ImVec2 point){
    if(viewport.w<=0||viewport.h<=0)return false;
    if(viewport.has(point))return true;
    const auto hull=rail(viewport);
    bool rail_hit=true;
    for(size_t i=0;i<hull.size();++i){
        const auto a=hull[i],b=hull[(i+1)%hull.size()];
        if(panel::side(a,b,point)<-.5f*rail_stroke*std::hypot(b.x-a.x,b.y-a.y)){
            rail_hit=false;break;
        }
    }
    if(rail_hit)return true;
    for(int i=0;i<=10;++i){
        const auto [a,b,stroke]=tick(viewport,i);
        const float x=b.x-a.x,y=b.y-a.y,dx=point.x-a.x,dy=point.y-a.y;
        const float dot=dx*x+dy*y;
        if(dot>=0&&dot<=x*x+y*y&&std::abs(x*dy-y*dx)<=.5f*stroke*std::hypot(x,y))return true;
    }
    return false;
}
}
