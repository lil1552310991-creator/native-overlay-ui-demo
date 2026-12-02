#pragma once

#include "nav_motion.hpp"

namespace persona::page_motion {
using nav_motion::Affine;
using nav_motion::around;
using nav_motion::compose;
using nav_motion::shift;
using nav_motion::scale_rotate;
inline constexpr Rect content{330,96,1180-330-32,590-96-32};
inline constexpr float row_duration=420, exit_duration=220;
// The native settings layout omits the browser-only FULLSCREEN row but keeps
// the source order for labels, paper alternation, entrance delays and hit poses.
inline constexpr size_t source_row_index(Tab tab,size_t visible_index){
    return tab==Tab::Settings&&visible_index>=6?visible_index+1:visible_index;
}
inline constexpr float delay(bool entering,float speed){return (entering?400.f:120.f)*speed;}
inline float fraction(double age,float duration){return static_cast<float>(std::clamp(age/duration,0.,1.));}
inline float tan_deg(float degrees){return std::tan(degrees*nav_motion::rad);}

struct Pose { Affine transform; float opacity=1, blur=0; };
inline Affine center(Affine css){return around(content.x+content.w/2,content.y+content.h/2,css);}
inline Pose incoming(double age,bool entering,float speed){
    const auto t=ease(fraction(age-delay(entering,speed),360*speed));
    const auto z=std::lerp(1.025f,1.f,t);
    return {center({z,0,0,z,0,14*(1-t)}),t,10*(1-t)};
}
inline Pose outgoing(double age,float speed){
    const auto t=ease(fraction(age,exit_duration*speed));
    const auto z=std::lerp(1.f,.965f,t);
    // CSS interpolates to scale(.965) translateY(-6px): the translate is scaled.
    return {center({z,0,0,z,0,-6*t*z}),1-t,8*t};
}

struct RowPose { Affine transform; float opacity; std::array<ImVec2,4> clip; };
inline RowPose row(Rect r,double age,size_t index,bool entering,float speed){
    const auto t=fraction(age-delay(entering,speed)-index*50,row_duration*speed);
    const auto interval=[](float q){return ease(q,.2f,1.2f,.4f,1.f);};
    const auto k=t<=.7f?interval(t/.7f):interval((t-.7f)/.3f);
    // Transform, opacity and clip each interpolate over their own keyframes.
    const auto segment=[&](float a,float b,float c){return t<=.7f?std::lerp(a,b,k):std::lerp(b,c,k);};
    const float dx=segment(60,-6,0),skew=segment(-18,3,0);
    RowPose pose{around(r.x+r.w/2,r.y+r.h/2,{1,0,tan_deg(skew),1,dx,0}),std::clamp(interval(t/.06f),0.f,1.f),{{
        {segment(1,-.30f,-.60f),segment(0,-.60f,-2)},
        {segment(1,1.10f,1.60f),segment(0,-.60f,-2)},
        {segment(.96f,1.10f,1.60f),segment(1,1.60f,3)},
        {segment(.96f,-.34f,-.60f),segment(1,1.60f,3)}}}};
    for(auto& pt:pose.clip)pt={r.x+pt.x*r.w,r.y+pt.y*r.h};
    return pose;
}

struct TitlePose { Affine transform; float opacity; };
inline TitlePose pop(Rect box,double age,float duration,float speed,float angle,float resting_opacity=1){
    const auto t=fraction(age,duration*speed);
    const auto k=t<=.65f?ease(t/.65f):ease((t-.65f)/.35f);
    const float s=t<=.65f?1.18f*k:std::lerp(1.18f,1.f,k);
    const float rotation=t<=.65f?std::lerp(-25.f,4.f,k):std::lerp(4.f,angle,k);
    return {around(box.x+box.w/2,box.y+box.h/2,scale_rotate(s,s,rotation)),t<=.65f?k:std::lerp(1.f,resting_opacity,k)};
}
inline TitlePose slash(Rect box,double age,float speed,float duration=360){
    const auto t=fraction(age,duration*speed);
    const auto k=t<=.7f?ease(t/.7f):ease((t-.7f)/.3f);
    const auto seg=[&](float a,float b){return t<=.7f?std::lerp(a,b,k):std::lerp(b,0.f,k);};
    const Affine x_skew{1,0,tan_deg(seg(-20,4)),1,0,0};
    const auto css=compose(shift(box.w*seg(-1.20f,.03f),box.h*seg(.4f,-.01f)),
        compose(x_skew,scale_rotate(1,1,seg(-8,1))));
    return {around(box.x+box.w/2,box.y+box.h/2,css),t<=.7f?k:1.f};
}
}
