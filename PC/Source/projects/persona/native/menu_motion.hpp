#pragma once

#include "page_motion.hpp"
#include <array>

namespace persona::menu_motion {
using nav_motion::Affine;
using nav_motion::around;
using nav_motion::compose;
using nav_motion::shift;
using nav_motion::scale_rotate;
using page_motion::fraction;
inline constexpr float collapse_duration=600, close_timer=620, open_timer=875;
inline constexpr Rect close_box{1132,-32,72,72};

struct Sheet {Affine transform;float opacity=1,brightness=1,contrast=1;};
inline Affine skew_x(float deg){return {1,0,page_motion::tan_deg(deg),1,0,0};}
inline Affine stretch(float x,float y){return {x,0,0,y,0,0};}

// CSS uses component interpolation for the matching list prefix. Mismatched
// suffixes interpolate the translation/rotation/skew/scale decomposition.
struct Components {float x,y,sx,sy,angle,shear;};
inline Components decompose(Affine m){
    const float sx=std::hypot(m.a,m.b),sy=(m.a*m.d-m.b*m.c)/sx;
    return {m.x,m.y,sx,sy,std::atan2(m.b,m.a)/nav_motion::rad,(m.a*m.c+m.b*m.d)/(sx*sy)};
}
inline Affine between(Affine a,Affine b,float q){
    const auto x=decompose(a),y=decompose(b);
    const auto lerp=[&](float l,float r){return std::lerp(l,r,q);};
    return compose(shift(lerp(x.x,y.x),lerp(x.y,y.y)),compose(scale_rotate(1,1,lerp(x.angle,y.angle)),
        {lerp(x.sx,y.sx),0,lerp(x.shear,y.shear)*lerp(x.sy,y.sy),lerp(x.sy,y.sy),0,0}));
}
inline Sheet closing(double age,float speed,ImVec2 to){
    const auto t=fraction(age,collapse_duration*speed);
    const auto k=[t](float from,float until){return ease((t-from)/(until-from),.6f,0,.8f,.4f);};
    const auto tilt=scale_rotate(1,1,-4);
    const auto crumple=compose(skew_x(-18),tilt);
    Affine matrix;
    if(t<=.18f){
        const float q=k(0,.18f),z=std::lerp(1.f,1.04f,q);
        matrix=scale_rotate(z,z,1.5f*q);
    }else if(t<=.40f){
        const float q=k(.18f,.4f);
        matrix=compose(stretch(std::lerp(1.04f,.9f,q),std::lerp(1.04f,.6f,q)),
            between(scale_rotate(1,1,1.5f),crumple,q));
    }else{
        const auto from=compose(stretch(.9f,.6f),crumple);
        const auto end=compose(shift(to.x,to.y),compose(stretch(.06f,.06f),compose(skew_x(-30),scale_rotate(1,1,-30))));
        matrix=between(from,end,k(.4f,1));
    }
    const float brightness=t<=.18f?k(0,.18f):1-k(.18f,.4f);
    const float opacity=t<=.4f?std::lerp(1.f,.85f,k(0,.4f)):t<=.8f?std::lerp(.85f,.25f,k(.4f,.8f)):.25f*(1-k(.8f,1));
    return {matrix,opacity,1+.6f*brightness,1+.3f*brightness};
}
inline page_motion::TitlePose close_button(double age,float speed){return page_motion::pop(close_box,age-400*speed,320,speed,0);}

// CSS burst uses the default ease independently for the two keyframe
// intervals. --spd changes the duration, not the mount clock or black delay.
struct Burst {std::array<ImVec2,5> outline;float opacity;};
inline constexpr float burst_tile=7;
inline constexpr float burst_inner=.28f*.7071067811865475f*burst_tile;
inline constexpr float burst_outer=.30f*.7071067811865475f*burst_tile;
inline Burst burst(ImVec2 size,double age,float speed,bool black_layer){
    constexpr std::array<ImVec2,5> middle{{{-.10f,.20f},{.70f,-.20f},{1.20f,.40f},{.90f,1.20f},{-.20f,1.f}}};
    constexpr std::array<ImVec2,5> end{{{-.30f,0},{.90f,-.40f},{1.50f,.50f},{1.f,1.50f},{-.40f,1.20f}}};
    const float t=fraction(age-(black_layer?60:0),400*speed);
    const bool first=t<=.45f;
    const float q=ease(first?t/.45f:(t-.45f)/.55f);
    Burst result{{},first?std::lerp(1.f,.9f,q):std::lerp(.9f,0.f,q)};
    if(black_layer&&age<60)result.opacity=0;
    for(size_t i=0;i<result.outline.size();++i){
        const auto a=first?ImVec2{.5f,.5f}:middle[i];
        const auto b=first?middle[i]:end[i];
        result.outline[i]={size.x*std::lerp(a.x,b.x,q),size.y*std::lerp(a.y,b.y,q)};
    }
    return result;
}

inline constexpr Rect header_box{-10,-24,430,110};
inline constexpr float header_title_font=54,header_tag_font=30;
inline constexpr float header_tag_padding=8,header_tag_line_height=36;
struct HeaderBoxes {Rect title,tag;};
inline HeaderBoxes header_boxes(float title_advance,float tag_advance){
    return {{header_box.x+24,header_box.y+16,title_advance,header_title_font},
            {header_box.x+250,header_box.y+36,tag_advance+2*header_tag_padding,header_tag_line_height}};
}
inline page_motion::TitlePose header_title(double age,float speed){
    const float t=fraction(age-320*speed,360*speed);
    const bool first=t<=.6f;
    const float q=ease(first?t/.6f:(t-.6f)/.4f,.2f,1.4f,.4f,1);
    const float dx=first?std::lerp(-60.f,4.f,q):std::lerp(4.f,0.f,q);
    const float z=first?std::lerp(1.6f,.96f,q):std::lerp(.96f,1.f,q);
    const float angle=first?std::lerp(-12.f,-2.f,q):std::lerp(-2.f,-3.f,q);
    return {compose(shift(dx,0),scale_rotate(z,z,angle)),first?std::clamp(q,0.f,1.f):1.f};
}
inline page_motion::TitlePose header_tag(double age,float speed){return page_motion::pop({},age-400*speed,300,speed,6);}
inline constexpr float header_static_rotate(bool tag){return tag?6.f:-3.f;}
inline Affine header_matrix(Rect box,Affine css,bool tag){
    // The independent CSS rotate property is applied before transform.
    const auto base=scale_rotate(1,1,header_static_rotate(tag));
    return around(box.x+box.w/2,box.y+box.h/2,compose(base,css));
}

struct FabInk {float scale,angle;};
inline FabInk fab(double age,float speed,bool returning){
    const auto t=fraction(age-(returning?500*speed:0),460*speed);
    const auto k=[t](float from,float until){return ease((t-from)/(until-from),.3f,1.4f,.5f,1);};
    if(t<=.6f){const float q=k(0,.6f);return {1.2f*q,std::lerp(-180.f,12.f,q)};}
    if(t<=.8f){const float q=k(.6f,.8f);return {std::lerp(1.2f,.94f,q),std::lerp(12.f,-4.f,q)};}
    const float q=k(.8f,1);return {std::lerp(.94f,1.f,q),std::lerp(-4.f,0.f,q)};
}
inline Rect band_box(int index,ImVec2 size){
    constexpr float tops[]{.30f,.44f,.52f},heights[]{96,40,12};
    return {0,size.y*tops[index],size.x*1.6f,heights[index]};
}
inline Affine band(int index,ImVec2 size,double age,float speed){
    constexpr float delays[]{0,50,90};
    const auto r=band_box(index,size);
    const auto t=ease(fraction(age-delays[index],420*speed));
    return around(r.w/2,r.y+r.h/2,compose(shift(size.x*std::lerp(-1.7f,1.1f,t),0),scale_rotate(1,1,-14)));
}
}
