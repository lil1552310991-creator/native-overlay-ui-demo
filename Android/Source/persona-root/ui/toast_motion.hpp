#pragma once

#include "page_motion.hpp"
#include "toast_state.hpp"

namespace persona::toast_motion {
using Message=State::Message;
constexpr std::string_view text(Message message){
    switch(message){
        case Message::ThemeChanged:return "THEME CHANGED!";
        case Message::AllReset:return "ALL RESET!";
        default:return {};
    }
}
inline constexpr float font_size=60,pad_x=32,pad_y=12,angle=-6;
inline constexpr std::array<ImVec2,4> paper{{{0,10},{100,0},{96,100},{3,90}}};
inline constexpr int em=2048;
// Intrinsic advances in the locked Anton font's hmtx table. The English
// runs have no GPOS adjustment; fit the enclosing CSS box in LayoutUnits.
inline constexpr int advance(Message message){
    return message==Message::ThemeChanged
        ?810+1022+843+1528+843+480+971+1022+994+1020+993+843+1010+469
        :994+814+814+480+976+843+945+843+810+469;
}
inline Rect layout(ImVec2 viewport,Message message){
    const float width=pad_x*2+std::ceil(advance(message)*font_size/em*64)/64;
    return {viewport.x*.5f-width*.5f,std::floor(viewport.y*.18f*64)/64,width,font_size+pad_y*2};
}
inline page_motion::TitlePose pose(Rect r,double age){
    using namespace nav_motion;
    // Tailwind rotate is an individual CSS transform. It composes with,
    // rather than replacing, pop's own animated transform (including at rest).
    auto out=page_motion::pop(r,age,300,1,angle);
    out.transform=compose(around(r.x+r.w/2,r.y+r.h/2,scale_rotate(1,1,angle)),out.transform);
    return out;
}
}
