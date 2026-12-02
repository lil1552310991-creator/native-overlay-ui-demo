#pragma once

#include "persona.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace persona::seek_geometry {
inline constexpr float skew_degrees=-25.f;
inline constexpr float rad=std::numbers::pi_v<float>/180;

inline float title_size(std::string_view title){
    // The source tests JavaScript string.length (UTF-16 code units).
    size_t units=0;
    for(unsigned char c:title)if((c&0xc0u)!=0x80u)units+=c>=0xf0u?2:1;
    return units>24?20.f:30.f;
}
inline constexpr float pad_x=20,pad_top=14,pad_bottom=12;
inline constexpr float cover=84,status_h=14,title_margin=4,line_descent=5,mode_margin=6,mode_height=44;
struct Header {Rect cover,status,title,artist,eq;float height;};
inline Header header(float width,std::string_view title){
    constexpr float gap=16,eq_w=6*4+5*3;
    const float eq_x=width-pad_x-eq_w,left=pad_x+cover+gap,col=std::max(0.f,eq_x-gap-left);
    const float title_y=pad_top+status_h+title_margin;
    const float title_h=1.05f*title_size(title);
    const float row_y=title_y+title_h+line_descent+mode_margin;
    constexpr float artist_h=16.5f;
    return {{pad_x,pad_top,cover,cover},{left,pad_top,col,status_h},{left,title_y,col,title_h},
        {left,row_y+(mode_height-artist_h)*.5f,std::max(0.f,col-88),artist_h},
        {eq_x,pad_top+4,eq_w,30},std::max(cover,row_y+mode_height-pad_top)};
}
struct Footer {Rect bar;std::array<Rect,3> buttons;Rect lyrics,meta;};
inline Footer footer(float width,float height,std::string_view title){
    constexpr float gap=12;
    // Header and footer share the overflow-hidden inline title's line strut.
    const float heading=header(width,title).height;
    constexpr float lyric_min=8+3*28; // pt-2 + the two 84px lyric children
    constexpr float footer_h=56,seek_h=28,time_w=32;
    constexpr float side_w=48,main_w=64,transport_gap=6;
    constexpr float transport_w=2*side_w+main_w+2*transport_gap;
    const float top=std::max(height-pad_bottom-footer_h,pad_top+heading+lyric_min);
    const float x=pad_x+time_w+gap, transport_x=width-pad_x-transport_w;
    constexpr float lyric_height=3*28,meta_width=72,lyric_padding=8;
    const float lyric_top=pad_top+heading+lyric_padding
        +(top-(pad_top+heading+lyric_padding)-lyric_height)*.5f;
    const float meta_x=width-pad_x-meta_width;
    return {{x,top+(footer_h-seek_h)*.5f,std::max(0.f,transport_x-x-time_w-2*gap),seek_h},
        {{{transport_x,top+2,side_w,52},{transport_x+side_w+transport_gap,top,main_w,footer_h},
           {transport_x+side_w+main_w+2*transport_gap,top+2,side_w,52}}},
        {pad_x,lyric_top,std::max(0.f,meta_x-gap-pad_x),lyric_height},{meta_x,lyric_top,meta_width,lyric_height}};
}
struct Parts {ImVec2 center; Rect track,knob;};
inline Parts parts(Rect box,const SeekPose& style,float fraction){
    const ImVec2 mid{box.x+box.w*fraction,box.y+box.h*.5f};
    return {mid,{box.x,mid.y-style.track_height*.5f,box.w,style.track_height},
        {mid.x-style.knob_width*.5f,mid.y-style.knob_height*.5f,style.knob_width,style.knob_height}};
}
inline bool hits(Rect box,const SeekPose& style,float fraction,ImVec2 local){
    if(box.w<=0||box.h<=0)return false;
    // The DOM's local hit rectangle encloses its fractional layout bounds.
    // Apply it only to the layout box; transformed children use their own pose.
    const float left=std::floor(box.x),top=std::floor(box.y);
    if(Rect{left,top,std::ceil(box.x+box.w)-left,std::ceil(box.y+box.h)-top}.has(local))return true;
    const auto g=parts(box,style,fraction);
    local.x-=(local.y-g.center.y)*std::tan(skew_degrees*rad);
    if(g.track.has(local))return true;
    const float angle=-style.angle*rad,dx=local.x-g.center.x,dy=local.y-g.center.y;
    const ImVec2 unrotated{g.center.x+std::cos(angle)*dx-std::sin(angle)*dy,
        g.center.y+std::sin(angle)*dx+std::cos(angle)*dy};
    return g.knob.has(unrotated);
}
}
