#pragma once

#include "persona.hpp"
#include "island_geometry.hpp"
#include "panel_geometry.hpp"
#include <cmath>
#include <numbers>

namespace persona::island_deck {
inline constexpr float height=46,origin_y=height*.5f,stroke=2.5f;
inline constexpr float rad=std::numbers::pi_v<float>/180;
inline std::array<ImVec2,17> outline(float width){
    auto vertices=island_geometry::silhouette(width,height);
    // The SVG formatter rounds every vertex before drawing and hit testing.
    for(auto& q:vertices){q.x=std::round(q.x*10)*.1f;q.y=std::round(q.y*10)*.1f;}
    return vertices;
}
inline ImVec2 to_card(ImVec2 point,IslandDeckPose::Transform t){
    const float c=std::cos(t.angle*rad),s=std::sin(t.angle*rad);
    const float x=(point.x-t.x)/t.scale,y=(point.y-t.y-origin_y)/t.scale;
    return {c*x+s*y,-s*x+c*y+origin_y};
}
inline bool contains(ImVec2 point,float width,IslandDeckPose::Transform t){
    const auto q=to_card(point,t);
    if(Rect{0,0,width,height}.has(q))return true;
    constexpr float radius=stroke*.5f,limit=radius*4;
    if(q.x < -limit||q.x > width+1+limit||q.y < -limit||q.y > height+limit)return false;
    // Overflow-visible SVG may own hits outside the button border box. Build
    // the outer stroke contour, using SVG's bevel fallback at the miter limit.
    const auto path=outline(width);
    std::array<ImVec2,2*path.size()> outer{};
    size_t count=0;
    const auto normal=[](ImVec2 a,ImVec2 b){
        const float x=b.x-a.x,y=b.y-a.y,n=std::hypot(x,y);return ImVec2{y/n,-x/n};
    };
    for(size_t i=0;i<path.size();++i){
        const auto v=path[i];
        const auto a=normal(path[(i+path.size()-1)%path.size()],v),b=normal(v,path[(i+1)%path.size()]);
        const float k=radius/(1+a.x*b.x+a.y*b.y);
        const ImVec2 m{(a.x+b.x)*k,(a.y+b.y)*k};
        if(std::hypot(m.x,m.y)<=limit)outer[count++]={v.x+m.x,v.y+m.y};
        else {
            outer[count++]={v.x+a.x*radius,v.y+a.y*radius};
            outer[count++]={v.x+b.x*radius,v.y+b.y*radius};
        }
    }
    return panel::contains(std::span<const ImVec2>{outer.data(),count},q);
}
}
