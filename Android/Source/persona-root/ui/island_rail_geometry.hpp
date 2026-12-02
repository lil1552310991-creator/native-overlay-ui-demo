#pragma once

#include "persona.hpp"
#include "panel_geometry.hpp"
#include <cmath>

namespace persona::island_rail {
// App.tsx: the rail SVG overflows its 64x180 viewport. The SVG cut shadow is
// hit-testable, but the separate active red slash has pointer-events:none.
inline constexpr float width=64,height=180,slot_height=60,left=8,top=4;
inline constexpr float stroke_width=2.5f,shadow_offset=4;
inline constexpr std::array<ImVec2,9> outline{{{6,0},{60,4},{56,58},{64,64},{58,120},{62,176},{2,180},{8,118},{0,60}}};
inline constexpr std::array<ImVec2,4> slash{{{10,8},{84,2},{76,54},{0,60}}};

inline ImVec2 to_local(const Layout& l,const IslandRailPose& pose,ImVec2 screen){
    const float y=(screen.y-l.island.y)/l.island_scale-top;
    const float x=(screen.x-l.island.x-l.island.w)/l.island_scale-left;
    return {x-pose.slide_x-pose.shear*(y-height*.5f),y};
}

inline Rect button_rect(int i,IslandRailPose::Button pose){
    const float dx=(1-pose.scale)*width*.5f,dy=(1-pose.scale)*slot_height*.5f;
    return {dx,i*slot_height+pose.y+dy,width*pose.scale,slot_height*pose.scale};
}

inline Rect screen_bounds(const Layout& l,const IslandRailPose& pose,Rect rect){
    const float a=pose.slide_x+pose.shear*(rect.y-height*.5f);
    const float b=pose.slide_x+pose.shear*(rect.y+rect.h-height*.5f);
    return {l.island.x+l.island.w+(left+rect.x+std::min(a,b))*l.island_scale,
        l.island.y+(top+rect.y)*l.island_scale,
        (rect.w+std::abs(b-a))*l.island_scale,rect.h*l.island_scale};
}

// Conservative input envelope for the expanded island and its transformed rail.
// Keep the whole visible blank shell dismissible while never claiming the rest
// of the display. The rail's selected paper/slash and shadow extend beyond its
// nominal 64x180 SVG viewport.
inline Rect expanded_input_bounds(const Layout& l,const IslandRailPose& pose){
    const Rect island=l.island;
    const Rect rail=screen_bounds(l,pose,{-12,-12,108,204});
    const float x0=std::min(island.x,rail.x),y0=std::min(island.y,rail.y);
    const float x1=std::max(island.x+island.w,rail.x+rail.w);
    const float y1=std::max(island.y+island.h,rail.y+rail.h);
    return {x0,y0,x1-x0,y1-y0};
}

// Rail-local SVG viewport coordinates. These path vertices have clockwise
// winding and all of their convex miter joins are below the SVG limit of 4.
inline std::array<ImVec2,outline.size()> stroke_outline(float distance){
    std::array<ImVec2,outline.size()> stroke{};
    const auto normal=[](ImVec2 a,ImVec2 b){
        const float x=b.x-a.x,y=b.y-a.y,l=std::hypot(x,y);return ImVec2{y/l,-x/l};
    };
    for(size_t i=0;i<stroke.size();++i){
        const auto v=outline[i];
        const auto a=normal(outline[(i+stroke.size()-1)%stroke.size()],v),b=normal(v,outline[(i+1)%stroke.size()]);
        const float k=distance/(1+a.x*b.x+a.y*b.y);
        stroke[i]={v.x+k*(a.x+b.x),v.y+k*(a.y+b.y)};
    }
    return stroke;
}

inline bool surface_contains(ImVec2 point){
    static const auto outer=stroke_outline(stroke_width*.5f);
    return Rect{0,0,width,height}.has(point)||panel::contains(outer,point)||
         panel::contains(outline,{point.x-shadow_offset,point.y-shadow_offset});
}
}
