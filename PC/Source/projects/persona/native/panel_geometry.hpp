#pragma once

#include "persona.hpp"
#include <algorithm>
#include <cmath>

namespace persona::panel {
// Matches the local SVG viewport and the transparent gutter in asset preparation.
inline constexpr Rect shadow_texture{-96,-96,1180+192,590+192};
// CSS panel-local geometry from App.tsx (FRAME_IN, CONTENT) and index.css
// (swipeReveal). The same reveal blocks native pointer hits and drawing.
inline constexpr std::array<ImVec2,16> outline{{{233,3},{518,9},{535,-1},{922,5},{1171,0},{1178,118},
    {1166,129},{1173,420},{1161,580},{861,575},{842,586},{331,579},{215,569},{225,402},{210,391},{221,143}}};
// CSS .bg-breathe uses the default farthest-corner radial ellipse at 30% 40%,
// with transparent/black stops at 20%/90%. The equivalent x/y radii first use
// the farthest side on each axis, then scale together until the farthest corner
// lies on the ellipse (here both normalized corner components are exactly 1).
inline constexpr ImVec2 vignette_center{354,236};
inline constexpr ImVec2 vignette_farthest_side_radii{826,354};
inline constexpr float vignette_farthest_corner_scale=1.4142135623730951f;
inline float vignette_distance(ImVec2 point){
    const float dx=(point.x-vignette_center.x)/(vignette_farthest_side_radii.x*vignette_farthest_corner_scale);
    const float dy=(point.y-vignette_center.y)/(vignette_farthest_side_radii.y*vignette_farthest_corner_scale);
    return std::hypot(dx,dy);
}
inline float vignette_darkness(ImVec2 point){
    return std::clamp((vignette_distance(point)-.2f)/.7f,0.f,1.f);
}
// CSS .bg-dots is a 7px repeating radial gradient on an element inset by 40px.
// Its keyframes translate that element by (-24,+16) logical px over one leg.
inline constexpr float halftone_period=7.f;
inline constexpr float halftone_inner_stop=.28f;
inline constexpr float halftone_outer_stop=.30f;
inline constexpr float halftone_diagonal=1.4142135623730951f;
inline constexpr float halftone_fallback_radius=halftone_period*halftone_inner_stop/halftone_diagonal;
inline constexpr int halftone_segments=16;
inline ImVec2 halftone_origin(float amount){
    return {-40.f-24.f*amount,-40.f+16.f*amount};
}
inline ImVec2 halftone_center_origin(float amount){
    const auto origin=halftone_origin(amount);
    return {origin.x+halftone_period*.5f,origin.y+halftone_period*.5f};
}
inline float halftone_coverage(float dx,float dy){
    const float stop=std::hypot(dx,dy)*halftone_diagonal/halftone_period;
    return std::clamp((halftone_outer_stop-stop)/(halftone_outer_stop-halftone_inner_stop),0.f,1.f);
}
inline float first_periodic_center(float lower,float origin,float period=halftone_period){
    float offset=std::fmod(origin-lower,period);
    if(offset<0)offset+=period;
    return lower+offset;
}

inline float side(ImVec2 a, ImVec2 b, ImVec2 v) {
    return (b.x-a.x)*(v.y-a.y)-(b.y-a.y)*(v.x-a.x);
}

inline bool contains(std::span<const ImVec2> shape, ImVec2 v) {
    if(shape.empty())return false;
    bool in=false;
    for(size_t i=0,j=shape.size()-1;i<shape.size();j=i++){
        const auto a=shape[i],b=shape[j];
        if((a.y>v.y)!=(b.y>v.y)&&v.x<(b.x-a.x)*(v.y-a.y)/(b.y-a.y)+a.x)in=!in;
    }
    return in;
}

inline constexpr float clip_y0=96-40, clip_y1=96+(590-96-32)*1.10f;
inline constexpr float clip_top_left=330-700, clip_bottom_left=330-500, reveal_travel=2000;

inline float progress(double age,float duration_scale,float delay) {
    return ease(static_cast<float>(std::clamp((age/duration_scale-delay)/340.,0.,1.)),.55f,0,.35f,1);
}

struct Reveal {
    bool active=false;
    float amount=1;
    bool empty() const {return active&&amount<=0;}
    std::array<ImVec2,4> polygon() const {
        const float dx=reveal_travel*amount;
        return {{{clip_top_left,clip_y0},{clip_top_left+dx,clip_y0},
                 {clip_bottom_left+dx,clip_y1},{clip_bottom_left,clip_y1}}};
    }
    bool includes(ImVec2 point) const {return !active || (!empty()&&contains(polygon(),point));}
};

inline Reveal reveal(bool entering,double age,float speed) {
    return entering||age>=380*speed ? Reveal{} : Reveal{true,progress(age,speed,40)};
}
}
