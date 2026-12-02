#pragma once

#include "persona.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace persona::perf_geometry {
inline constexpr float pad=20,top=14,bottom=12,gap=20,row_line=16,row_gap=6;
inline constexpr float label_width=32,value_width=36,bar_gap=8,bar_height=10;
// Source Bangers 14px / 12px, including .04em tracking and font kerning.
inline constexpr float frame_title_width=60.4375f, fps_title_width=15.25f;
inline constexpr float ping_angle=-3;
inline constexpr std::array<std::string_view,3> labels{"CPU","GPU","MEM"};

inline int percent(double value){
    return std::isfinite(value)?static_cast<int>(std::round(std::clamp(value,0.,100.))):0;
}
inline std::array<int,3> values(const Performance& m){return {percent(m.cpu),m.real?percent(m.gpu_draw_ms*m.refresh/10.):percent(m.gpu),m.real?0:percent(m.memory/8*100)};}
inline std::string ping_label(const Performance& m,bool expanded){
    if(m.real)return m.refresh>0?std::to_string(static_cast<int>(std::round(m.refresh)))+" HZ":"-- HZ";
    return (expanded?"PING ":"")+std::to_string(m.ping)+"MS";
}

// Locked Anton asset, hmtx units (em=2048). No screenshot coordinates.
inline float anton_width(std::string_view text,float size){
    int units=0;
    for(const char ch:text){
        if(ch>='0'&&ch<='9')units+=ch=='1'?677:1012;
        else switch(ch){
            case 'P':units+=967;break;
            case 'I':units+=464;break;
            case 'N':units+=1020;break;
            case 'G':units+=993;break;
            case 'M':units+=1528;break;
            case 'S':units+=945;break;
            case 'H':case 'Z':units+=1050;break;
            case '%':units+=2164;break;
            case '-':units+=637;break;
            case ' ':units+=480;break;
        }
    }
    return std::round(64*size*units/2048)/64;
}
struct Row {Rect line,label,bar,value;};
struct Sheet {
    Rect title,fps,ping,plot,marks;
    std::array<Row,3> rows{};
};
inline Sheet layout(float w,float h,const Performance& m,bool expanded){
    const auto fps=std::to_string(m.fps),ping=ping_label(m,expanded);
    Sheet g;
    if(!expanded){
        constexpr float x=12,pr=16,cgap=12;
        const float fw=anton_width(fps,24),pw=anton_width(ping,12);
        g.fps={x,(h-24)*.5f,fw,24};
        g.title={x+fw+cgap,(h-16)*.5f,fps_title_width,16};
        g.marks={w-pr-6,(h-24)*.5f,6,24};
        g.ping={g.marks.x-4-cgap-pw,(h-16)*.5f,pw,16};
        const float from=g.title.x+g.title.w+cgap;
        g.plot={from,(h-20)*.5f,std::max(0.f,g.ping.x-cgap-from),20};
        return g;
    }
    const float fw=anton_width(fps,60),pw=anton_width(ping,11)+12;
    const float column=std::max({fw,pw,frame_title_width});
    g.title={pad,top,frame_title_width,14};g.fps={pad,top+14,fw,60};g.ping={pad,top+14+60,pw,16.5f};
    const float x=pad+column+gap,right=std::max(0.f,w-pad-x);
    for(size_t i=0;i<g.rows.size();++i){
        const float y=top+i*(row_line+row_gap);
        const float bw=std::max(0.f,right-label_width-value_width-2*bar_gap);
        const float bx=x+label_width+bar_gap;
        g.rows[i]={{x,y,right,row_line},{x,y,label_width,row_line},
                   {bx,y+(row_line-bar_height)*.5f,bw,bar_height},{bx+bw+bar_gap,y,value_width,row_line}};
    }
    const float y=top+g.rows.size()*(row_line+row_gap)+4;
    g.plot={x,y,right,std::max(0.f,h-y-bottom)};
    return g;
}
inline bool posed_hit(Rect r,ImVec2 p,float zoom,float angle){
    const ImVec2 center{r.x+r.w*.5f,r.y+r.h*.5f};
    const float a=angle*std::numbers::pi_v<float>/180;
    const float x=p.x-center.x,y=p.y-center.y,co=std::cos(a),si=std::sin(a);
    return r.has({center.x+(x*co+y*si)/zoom,center.y+(-x*si+y*co)/zoom});
}
inline Rect enclosing(Rect r,float zoom,float angle){
    const float a=angle*std::numbers::pi_v<float>/180;
    const float co=std::abs(std::cos(a)),si=std::abs(std::sin(a));
    const float w=zoom*(co*r.w+si*r.h),h=zoom*(co*r.h+si*r.w);
    return {r.x+(r.w-w)*.5f,r.y+(r.h-h)*.5f,w,h};
}
inline bool overflow_hit(float w,float h,bool expanded,const Sheet& g,const PerfPose& pose,ImVec2 p){
    // The relatively positioned child participates in hit testing even if its
    // opacity is zero. Its own transformed border box can extend beyond the shell.
    if(Rect{0,0,w,h}.has(p))return true;
    if(!expanded)return g.fps.has(p)||g.title.has(p)||g.ping.has(p)||g.plot.has(p)||g.marks.has(p);
    if(g.title.has(p)||posed_hit(g.fps,p,pose.fps_scale,pose.fps_angle)||posed_hit(g.ping,p,1,ping_angle)||g.plot.has(p))return true;
    for(const auto& r:g.rows)if(r.line.has(p)||r.value.has(p)||
        r.bar.has({p.x+std::tan(25.f*std::numbers::pi_v<float>/180)*(p.y-r.bar.y-r.bar.h*.5f),p.y}))return true;
    return false;
}
}
