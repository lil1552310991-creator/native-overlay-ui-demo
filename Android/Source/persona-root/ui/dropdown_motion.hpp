#pragma once
#include "page_motion.hpp"

namespace persona::dropdown_motion {
using namespace nav_motion;
inline constexpr float width=192,height=40,gap=4;
inline constexpr int count=4;
inline constexpr std::array<ImVec2,4> trigger_paper{{{0,10},{100,0},{94,100},{3,92}}};
inline constexpr std::array<ImVec2,4> item_paper{{{4,0},{100,8},{96,100},{0,90}}};
inline Rect trigger(Rect row){return {row.x+row.w-20-176,row.y+12,176,40};}
inline constexpr float trigger_text_size=18,trigger_line_height=28,trigger_padding=16;
inline constexpr float arrow_advance=trigger_text_size;
inline Rect arrow_box(Rect button){
    return {button.x+button.w-trigger_padding-arrow_advance,
            button.y+(button.h-trigger_line_height)*.5f,arrow_advance,trigger_line_height};
}
inline std::array<ImVec2,3> arrow_outline(Rect box){
    // U+25BC in Noto Sans SC v41, CSS fallback weight 500, 1000 units/em.
    // The line box strut uses the primary Anton ascent and descent.
    constexpr float baseline=(trigger_line_height+(2409-674)*trigger_text_size/2048)*.5f;
    constexpr float unit=trigger_text_size/1000;
    return {{{box.x+30*unit,box.y+baseline-748*unit},
             {box.x+970*unit,box.y+baseline-748*unit},
             {box.x+500*unit,box.y+baseline+66*unit}}};
}
inline Rect portal(Rect trigger_bounds){
    return {trigger_bounds.x+trigger_bounds.w-width,trigger_bounds.y+trigger_bounds.h+6,width,count*height+(count-1)*gap};
}
inline Rect item(Rect host,int i){return {host.x,host.y+i*(height+gap),width,height};}
struct Pose {Affine transform;float opacity;};
inline Pose pose(Rect r,int i,double age,float speed,float hover_y){
    // dropIn overrides the inline rotate for the lifetime of its fill-both
    // animation, including during the 40ms stagger and after the last key.
    const float t=ease(page_motion::fraction(age-i*40,200*speed));
    const auto matrix=Affine{1,0,std::tan(-30*(1-t)*rad),1,-80*(1-t),hover_y};
    return {around(r.x+r.w*.5f,r.y+r.h*.5f,matrix),t};
}
inline std::string id(int i){return "control.target."+std::to_string(i);}
}
