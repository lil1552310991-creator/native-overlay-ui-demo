#pragma once
#include "persona.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace persona::nav_motion {
// CSS matrix(a,b,c,d,x,y), before transform-origin is applied by the view.
struct Affine { float a=1,b=0,c=0,d=1,x=0,y=0; };
inline ImVec2 apply(Affine m,ImVec2 p){return {m.x+m.a*p.x+m.c*p.y,m.y+m.b*p.x+m.d*p.y};}
inline ImVec2 inverse(Affine m,ImVec2 p){
    const float x=p.x-m.x,y=p.y-m.y,det=m.a*m.d-m.b*m.c;
    return {(m.d*x-m.c*y)/det,(-m.b*x+m.a*y)/det};
}
// Blink transforms the hit-test location's point and its 1 CSS px
// bounding box independently. Unclipped layout boxes intersect the latter;
// a clip-path uses the point, not a padded polygon.
using Footprint=std::array<ImVec2,4>;
inline Footprint inverse(Affine m,Footprint area){for(auto& point:area)point=inverse(m,point);return area;}
inline Footprint pixel(ImVec2 corner,float size){
    return {{corner,{corner.x+size,corner.y},{corner.x+size,corner.y+size},{corner.x,corner.y+size}}};
}
inline bool intersects(Rect box,const Footprint& area){
    const auto separated=[&](ImVec2 axis){
        const auto dot=[&](ImVec2 q){return axis.x*q.x+axis.y*q.y;};
        float lo=dot(area[0]),hi=lo;
        for(const auto p:area){lo=std::min(lo,dot(p));hi=std::max(hi,dot(p));}
        const float u=dot({box.x,box.y}),x=axis.x*box.w,y=axis.y*box.h;
        return hi<=u+std::min(0.f,x)+std::min(0.f,y)||lo>=u+std::max(0.f,x)+std::max(0.f,y);
    };
    return !separated({1,0})&&!separated({0,1})&&
        !separated({area[0].y-area[1].y,area[1].x-area[0].x})&&
        !separated({area[1].y-area[2].y,area[2].x-area[1].x});
}
inline Affine compose(Affine l,Affine r){
    const auto origin=apply(l,{r.x,r.y});
    return {l.a*r.a+l.c*r.b,l.b*r.a+l.d*r.b,l.a*r.c+l.c*r.d,l.b*r.c+l.d*r.d,origin.x,origin.y};
}
inline Affine shift(float x,float y){return {1,0,0,1,x,y};}
inline Affine around(float x,float y,Affine m){return compose(compose(shift(x,y),m),shift(-x,-y));}
struct Pose { Affine transform; float opacity=1; };
struct ButtonPose {Pose intro; float translate_x=0,scale=1,shadow_offset=0; ImU32 shadow=0;};
inline constexpr std::array<ImU32,4> themes{{IM_COL32(229,0,28,255),IM_COL32(31,107,255,255),IM_COL32(255,204,0,255),IM_COL32(0,196,122,255)}};
inline constexpr std::array<std::array<ImVec2,4>,4> cards{{{{{2,8},{100,0},{96,100},{0,92}}},{{{0,0},{98,10},{100,90},{3,100}}},{{{3,4},{97,0},{100,96},{0,100}}},{{{0,10},{100,2},{95,92},{2,100}}}}};
inline constexpr Rect paper_box{0,0,296,74};
inline constexpr Rect number_box{10,18,46,50};
inline constexpr Rect wedge_box{-10,35,11,16};
struct Label { float x,opacity; };
struct Card { Affine paper; std::array<Label,3> labels; float glint_left; Label wedge; };
struct Hop { float dash,line_alpha; Affine head; float head_alpha; };
struct Path { std::array<ImVec2,10> points; size_t count=0; };

inline constexpr float rad=std::numbers::pi_v<float>/180;
inline float interval(double age,double first,double last,float x1,float y1,float x2,float y2){
    return ease(static_cast<float>((age-first)/(last-first)),x1,y1,x2,y2);
}
inline Affine scale_rotate(float sx,float sy,float degrees){
    const float co=std::cos(degrees*rad),si=std::sin(degrees*rad);
    return {sx*co,sy*si,-sx*si,sy*co};
}

inline Pose window_intro(double age,float speed){
    const double t=(age/speed-80)/620;
    const bool first=t<=.52;
    const float u=first?interval(t,0,.52,.2f,1,.3f,1):interval(t,.52,1,.2f,1,.3f,1);
    const auto interp=[&](float a,float b,float c){return first?std::lerp(a,b,u):std::lerp(b,c,u);};
    const float x=interp(-826,17.7f,0),y=interp(265.5f,-5.9f,0),z=interp(.7f,1.01f,1);
    const float rot=interp(-12,1,0)*rad,skew=std::tan(interp(-22,3,0)*rad),co=std::cos(rot),si=std::sin(rot);
    // Keyframes use translate → rotate → skewX → uniform scale; opacity
    // samples its own 0–20% segment, not either transform interval.
    return {{z*co,z*si,z*(co*skew-si),z*(si*skew+co),x,y},interval(t,0,.2,.2f,1,.3f,1)};
}
inline Pose button_intro(int index,double age,float speed){
    const double t=(age/speed-(400+50*index))/420;
    const bool first=t<=.65;
    const float u=first?interval(t,0,.65,.2f,1.3f,.4f,1):interval(t,.65,1,.2f,1.3f,.4f,1);
    const auto interp=[&](float a,float b,float c){return first?std::lerp(a,b,u):std::lerp(b,c,u);};
    return {{interp(.6f,1.04f,1),0,std::tan(interp(-28,6,0)*rad),1,interp(-160,12,0),0},
        std::min(1.f,interval(t,0,.06,.2f,1.3f,.4f,1))};
}
inline Affine window_matrix(Pose p){return around(590,295,p.transform);}
inline Affine button_matrix(Rect r,ButtonPose p){
    const auto pressed=Affine{p.scale,0,0,p.scale,0,0};
    return compose(shift(r.x+p.translate_x,r.y),around(r.w*.5f,r.h*.5f,compose(pressed,p.intro.transform)));
}
inline Affine paper(double age){
    if(age<=165){
        const float t=interval(age,0,165,.2f,1.4f,.4f,1);
        const float sx=std::lerp(1.f,1.08f,t),sy=std::lerp(.6f,1.04f,t);
        auto m=scale_rotate(sx,sy,-2*t);
        // Scale and translation are shared prefixes. Only the skew/rotate
        // suffix is decomposed; the translation is still in scaled space.
        const float shear=std::tan(-12*rad)*(1-t);
        m.c+=shear*m.a;m.d+=shear*m.b;m.x=sx*std::lerp(-6.f,20.f,t);
        return m;
    }
    const float t=interval(age,165,300,.2f,1.4f,.4f,1);
    struct Parts { float sx,sy,angle,shear; };
    const auto split=[](Affine m){
        const float sx=std::hypot(m.a,m.b),sy=(m.a*m.d-m.b*m.c)/sx;
        return Parts{sx,sy,std::atan2(m.b,m.a),(m.a*m.c+m.b*m.d)/(sx*sy)};
    };
    // The function order changes at 55%; CSS decomposes the entire suffix.
    const auto from=split(scale_rotate(1.08f,1.04f,-2)),to=split(scale_rotate(1.04f,1.04f,-1));
    const float sx=std::lerp(from.sx,to.sx,t),sy=std::lerp(from.sy,to.sy,t);
    const float angle=std::lerp(from.angle,to.angle,t),shear=std::lerp(from.shear,to.shear,t);
    const float co=std::cos(angle),si=std::sin(angle);
    return {sx*co,sx*si,sy*(co*shear-si),sy*(si*shear+co),std::lerp(21.6f,12.f,t),0};
}
inline Card card(double age,float inset_width){
    Card result{};result.paper=paper(age);
    constexpr double delays[]{0,50,90};
    for(size_t i=0;i<result.labels.size();++i){
        const auto t=interval(age,delays[i],delays[i]+240,.2f,1.3f,.4f,1);
        result.labels[i]={std::lerp(-18.f,12.f,t),std::min(1.f,t)};
    }
    result.glint_left=std::lerp(-80.f,1.1f*inset_width,interval(age,140,500,.5f,0,.3f,1));
    const double blink=std::fmod(std::max(0.,age-400),1100.);
    const float b=blink<=550?interval(blink,0,550,.42f,0,.58f,1):1-interval(blink,550,1100,.42f,0,.58f,1);
    result.wedge={4*b,std::lerp(1.f,.55f,b)};
    return result;
}
inline Affine paper_matrix(const Card& pose){return compose(shift(2,8),around(0,paper_box.h*.5f,pose.paper));}
inline Affine number_matrix(const Card& pose){
    return around(33,43,compose(scale_rotate(1,1,-6),shift(pose.labels[0].x,0)));
}
inline bool within_paper(Rect box,std::span<const ImVec2> clip,ImVec2 p){
    if(!box.has(p))return false;
    for(size_t i=0;i<clip.size();++i){
        const auto a=clip[i],b=clip[(i+1)%clip.size()];
        const float px=(p.x-box.x)*100/box.w,py=(p.y-box.y)*100/box.h;
        if((b.x-a.x)*(py-a.y)-(b.y-a.y)*(px-a.x)<0)return false;
    }
    return true;
}
inline constexpr std::array<ImVec2,4> number_clip{{{8,0},{100,6},{92,100},{0,94}}};
inline bool button_contains(int index,Rect box,ButtonPose pose,const Card* selected,const Footprint& p){
    const auto local=inverse(button_matrix(box,pose),p);
    if(intersects({0,0,box.w,box.h},local))return true;
    if(!selected)return false;
    // overflow:visible: the paper wrapper itself and its offset clipped
    // children are DOM targets. Drop-shadow, unlike a paper child, is not.
    const auto q=inverse(paper_matrix(*selected),local);
    return intersects(paper_box,q)||within_paper(paper_box.move(11,9),cards[index],q[0])||within_paper(paper_box.move(5,4),cards[index],q[0])||
        intersects(wedge_box.move(selected->wedge.x,0),local)||within_paper(number_box,number_clip,inverse(number_matrix(*selected),local[0]));
}
inline float center(Tab tab){return static_cast<int>(tab)*98.f+43;}
inline Hop hop(Tab from,Tab to,double age,float speed){
    const double ms=age/speed;
    const auto step=[&](double first,double last){return interval(ms,first,last,.6f,0,.2f,1);};
    Hop result{step(0,231),1-step(231,420),{},1-step(210,420)};
    if(ms<=210){
        const float p=step(0,210),a=(-10+10*p)*rad,s=std::lerp(.6f,1.6f,p),co=std::cos(a),si=std::sin(a);
        result.head={co,s*si,-si,s*co,0,std::lerp(center(from),center(to),p)};
    }else{
        const float p=step(210,294),settle=std::lerp(1.2f,.2f,step(294,420));
        result.head={ms<=294?std::lerp(1.f,1.2f,p):settle,0,0,ms<=294?std::lerp(1.6f,1.2f,p):settle,0,center(to)};
    }
    return result;
}
inline Path wire(Tab from,Tab to,float dash){
    Path full{},out{};
    if(from==to||dash<=0)return out;
    const int steps=std::max(2,std::abs(static_cast<int>(to)-static_cast<int>(from))*3);
    float length=0;std::array<float,9> segments{};
    full.count=static_cast<size_t>(steps+1);
    for(int i=0;i<=steps;++i){
        auto& q=full.points[i];
        q={i==0||i==steps?6.f:i%2?-8.f:14.f,std::lerp(center(from),center(to),float(i)/steps)};
        if(i){const auto p=full.points[i-1];length+=segments[i-1]=std::hypot(q.x-p.x,q.y-p.y);}
    }
    if(dash>=1)return full;
    float remaining=length*dash;
    out.points[out.count++]=full.points[0];
    for(int i=0;i<steps&&remaining>0;++i){
        const auto p=full.points[i],q=full.points[i+1];
        const float t=std::min(1.f,remaining/segments[i]);
        out.points[out.count++]={std::lerp(p.x,q.x,t),std::lerp(p.y,q.y,t)};
        remaining-=segments[i];
    }
    return out;
}
}
