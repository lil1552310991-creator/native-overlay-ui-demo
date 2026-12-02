#pragma once

#include "persona.hpp"
#include <algorithm>
#include <array>
#include <string>

namespace persona::enemy_geometry {
inline constexpr float pad_x=20,pad_top=14,pad_bottom=12,gap=8,header_margin=6;
inline constexpr float row_height=30,badge_width=30,status_width=50,status_height=22;
inline constexpr std::array<float,4> widths{34,34,34,52};
inline constexpr float grid_width=widths[0]+widths[1]+widths[2]+widths[3]+status_width+4*gap;
// Max/min-content widths for the locked Bangers 14px/Anton 11px styles,
// measured with the source font and strings, not with viewport positions.
inline constexpr float title_min=32.453125f,title_full=62.546875f;
inline constexpr float badge_padding=12,alive_min=33.890625f,alive_full=51.8125f;
inline constexpr float title_line=14,alive_line=16.5f;
struct Row {
    Rect status, badge, label;
    std::array<Rect,4> chips{};
};
struct Sheet {
    Rect title,alive;
    std::array<Rect,5> grid_head{};
    std::array<Row,5> rows{};
    float right=0,bottom=0;
};
inline Sheet layout(float w,float h){
    const float room=w-2*pad_x-grid_width-2*gap;
    const float reduce=std::max(0.f,title_full+alive_full-room);
    const float flex_basis=title_full+alive_full-badge_padding;
    const float shrunk_title=std::clamp(title_full-reduce*title_full/flex_basis,title_min,title_full);
    const float alive_w=std::clamp(room-shrunk_title,alive_min,alive_full);
    const float title_w=std::clamp(room-alive_w,title_min,title_full);
    const float title_h=title_w<title_full?2*title_line:title_line;
    const float alive_h=alive_w<alive_full?2*alive_line:alive_line;
    const float head_h=std::max(title_h,alive_h);
    const float head_grid_x=std::max(w-pad_x-grid_width,pad_x+title_w+alive_w+2*gap);
    const float first_grid_x=std::max(w-pad_x-grid_width,pad_x+badge_width+2*gap);
    const float row_start=pad_top+head_h+header_margin;
    constexpr size_t rows=5;
    const float free=std::max(0.f,h-pad_bottom-row_start-rows*row_height);
    const float stride=row_height+free/(rows-1);
    Sheet out;
    out.title={pad_x,pad_top+(head_h-title_h)*.5f,title_w,title_h};
    out.alive={pad_x+title_w+gap,pad_top+(head_h-alive_h)*.5f,alive_w,alive_h};
    out.right=std::max(head_grid_x,first_grid_x)+grid_width;
    out.bottom=row_start+rows*row_height+free;
    for(size_t i=0;i<rows;++i){
        const float y=row_start+i*stride;
        auto& r=out.rows[i];
        r.badge={pad_x,y,badge_width,row_height};
        const float label_x=pad_x+badge_width+gap;
        r.label={label_x,y,first_grid_x-gap-label_x,row_height};
        float x=first_grid_x;
        for(size_t j=0;j<widths.size();++j){
            r.chips[j]={x,y,widths[j],row_height};x+=widths[j]+gap;
        }
        r.status={x,y+(row_height-status_height)*.5f,status_width,status_height};
    }
    float x=head_grid_x;
    for(size_t i=0;i<out.grid_head.size();++i){
        const float gw=i<widths.size()?widths[i]:status_width;
        constexpr float line=13.5f;
        out.grid_head[i]={x,pad_top+(head_h-line)*.5f,gw,line}; x+=gw+gap;
    }
    return out;
}
inline std::string id(int row,int chip){return "enemy."+std::to_string(row)+".cooldown."+std::to_string(chip);}
}
