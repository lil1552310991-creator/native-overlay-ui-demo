#pragma once
#include "page_motion.hpp"
#include <string_view>

namespace persona::shortcut_motion {
inline constexpr char id[]="control.shortcut";
inline constexpr std::array<std::string_view,6> presets{"[ VOL+ ]","[ VOL- ]","[ L1 ]","[ R1 ]","[ TRIPLE TAP ]","[ SHAKE ]"};
inline constexpr char waiting[]="PRESS ANY KEY\xE2\x80\xA6";
inline constexpr std::string_view waiting_prefix{waiting,sizeof(waiting)-4};
inline constexpr float font_size=18,em_unit=font_size/2048,ellipsis_advance=1450*em_unit;
// U+2026 in the locked Anton font. Draw the three rectangular contours
// here so the new glyph does not repack unaffected entries in the atlas.
inline constexpr std::array<float,3> ellipsis_left{55,546,1037};
inline constexpr float ellipsis_width=358,ellipsis_top=299,ellipsis_bottom=1;
inline constexpr std::array<ImVec2,4> paper{{{0,0},{100,12},{96,100},{4,88}}};
inline Rect button(Rect row){return {row.x+row.w-20-160,row.y+12,160,40};}
inline float blink(double age){
    // The CSS animation starts on each mount and applies ease to each half.
    const float half=static_cast<float>(std::fmod(std::max(0.,age),500.)/250.);
    return half<1?std::lerp(1.f,.3f,ease(half)):
                  std::lerp(.3f,1.f,ease(half-1));
}
}
