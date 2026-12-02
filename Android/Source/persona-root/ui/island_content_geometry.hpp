#pragma once

#include "persona.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace persona::island_content {
inline constexpr float perspective=700;
inline constexpr float start_angle=75;

struct Projection {
    ImVec2 origin{};
    float dy=0,cosine=1,perspective_y=0;

    ImVec2 map(ImVec2 p)const{
        const float y=p.y-origin.y, w=1+perspective_y*y;
        return {origin.x+(p.x-origin.x)/w,origin.y+dy+y*cosine/w};
    }
    ImVec2 unmap(ImVec2 p)const{
        const float py=p.y-origin.y-dy;
        const float y=py/(cosine-perspective_y*py),w=1+perspective_y*y;
        return {origin.x+(p.x-origin.x)*w,origin.y+y};
    }
    Rect bounds(Rect r)const{
        const auto a=map({r.x,r.y}), b=map({r.x+r.w,r.y});
        const auto c=map({r.x,r.y+r.h}), d=map({r.x+r.w,r.y+r.h});
        const float x=std::min(a.x,c.x),x2=std::max(b.x,d.x);
        return {x,a.y,x2-x,c.y-a.y};
    }
};
inline Projection project(const IslandContentPose& p,float w,float h){
    const float a=p.angle*std::numbers::pi_v<float>/180;
    return {{w*.5f,p.kind==IslandContentPose::Kind::FlipUp?h:0.f},p.translate_y,std::cos(a),-std::sin(a)/perspective};
}
}
