#pragma once

#include "page_motion.hpp"

namespace persona::reset_dialog {
using namespace nav_motion;
// Modal in App.tsx: 560px flex item, p-8, warning (28px), two
// 58px × .95 lines (Blink's line boxes are 1/64 px), then mt-3/20px,
// mt-6 and h-12. Button widths are intrinsic Anton 24px advances plus 64px
// horizontal padding, measured from the locked font's CSS boxes, not pixels.
inline constexpr float width=560,pad=32,warning_h=28,title_line=55.09375f;
inline constexpr float warning_y=pad,title_y=warning_y+warning_h,copy_y=title_y+2*title_line+12;
inline constexpr float button_y=copy_y+20+24,height=button_y+48+pad;
inline constexpr Rect box{0,0,width,height};
inline constexpr Rect wing{-24,-24,width+48,height+48};
inline constexpr Rect yes{width-pad-156.53125f,button_y,156.53125f,48};
inline constexpr Rect no{yes.x-20-87.625f,button_y,87.625f,48};
inline constexpr std::array<ImVec2,4> red_wing{{{3,0},{100,10},{96,100},{0,86}}};
inline constexpr std::array<ImVec2,4> white_paper{{{0,4},{100,0},{98,100},{2,95}}};
inline constexpr std::array<ImVec2,4> yes_paper{{{4,0},{100,8},{96,100},{0,90}}};
inline constexpr std::array<ImVec2,4> no_paper{{{0,10},{100,0},{94,100},{4,92}}};

inline Rect layout(ImVec2 size){
    const float z=std::max(.01f,std::min({1.f,(size.x-32)/608,(size.y-32)/400}));
    return {(size.x-width*z)*.5f,(size.y-height*z)*.5f,width*z,height*z};
}
inline Pose plane(Rect r,double age,float speed){
    const auto entrance=page_motion::slash(box,age,speed,340);
    const float z=r.w/width;
    return {compose({z,0,0,z,r.x,r.y},entrance.transform),entrance.opacity};
}
inline Affine paper_matrix(){return around(width*.5f,height*.5f,scale_rotate(1,1,-2));}
inline Affine wing_matrix(){return around(width*.5f,height*.5f,scale_rotate(1,1,3));}
inline Rect button(int i){return i==0?no:yes;}
struct ButtonPose {ImVec2 offset{}; float scale=1,shadow_offset=0; ImU32 shadow=0;};
inline Affine button_matrix(int i,ButtonPose pose){
    const Rect r=button(i);
    return compose(shift(pose.offset.x,pose.offset.y),around(r.x+r.w*.5f,r.y+r.h*.5f,scale_rotate(pose.scale,pose.scale,0)));
}
inline Rect bounds(Affine a,Rect r){
    const auto p=apply(a,{r.x,r.y}),q=apply(a,{r.x+r.w,r.y}),v=apply(a,{r.x,r.y+r.h}),w=apply(a,{r.x+r.w,r.y+r.h});
    const float x=std::min({p.x,q.x,v.x,w.x}),y=std::min({p.y,q.y,v.y,w.y});
    return {x,y,std::max({p.x,q.x,v.x,w.x})-x,std::max({p.y,q.y,v.y,w.y})-y};
}
inline bool wing_contains(ImVec2 p){
    const ImVec2 percent{(p.x-wing.x)*100/wing.w,(p.y-wing.y)*100/wing.h};
    for(size_t i=0;i<red_wing.size();++i){
        const auto a=red_wing[i],b=red_wing[(i+1)%red_wing.size()];
        if((b.x-a.x)*(percent.y-a.y)-(b.y-a.y)*(percent.x-a.x)<0)return false;
    }
    return true;
}
// The buttons themselves are rectangular hitboxes even when the ink is clipped.
// Decorative descendants can stop propagation outside the untransformed wrapper.
inline HitKind hit(Affine plane,const std::array<ButtonPose,2>& buttons,ImVec2 p,const Footprint& area){
    const auto wrapper=inverse(plane,area);
    const auto paper=inverse(paper_matrix(),wrapper);
    if(intersects(yes,inverse(button_matrix(1,buttons[1]),paper)))return HitKind::ModalYes;
    if(intersects(no,inverse(button_matrix(0,buttons[0]),paper)))return HitKind::ModalNo;
    if(intersects(box,paper)||intersects(box,wrapper)||wing_contains(inverse(wing_matrix(),inverse(plane,p))))
        return HitKind::ModalPaper;
    return HitKind::Backdrop;
}
inline bool hit_kind(HitKind k){return k==HitKind::ModalYes||k==HitKind::ModalNo||k==HitKind::ModalPaper||k==HitKind::Backdrop;}
inline bool button_kind(HitKind k){return k==HitKind::ModalYes||k==HitKind::ModalNo;}
inline bool backdrop_click(HitKind press,HitKind release){
    return hit_kind(press)&&hit_kind(release)&&(press==HitKind::Backdrop||release==HitKind::Backdrop);
}
inline page_motion::TitlePose title(Rect r,double age,float speed){
    const auto t=ease(page_motion::fraction(age-180,300*speed));
    return {around(r.x+r.w*.5f,r.y+r.h*.5f,{1,std::tan(6*(1-t)*rad),0,1,0,16*(1-t)}),t};
}
}
