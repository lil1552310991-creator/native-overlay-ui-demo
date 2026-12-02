#pragma once
#include <algorithm>
#include <cmath>

namespace persona::touch {
inline float curve(float t,float x1,float y1,float x2,float y2){
    if(t<=0||t>=1)return std::clamp(t,0.f,1.f);
    auto cubic=[](float u,float a,float b){float v=1-u;return 3*v*v*u*a+3*v*u*u*b+u*u*u;};
    float lo=0,hi=1;
    for(int i=0;i<16;++i){float mid=(lo+hi)*.5f;if(cubic(mid,x1,x2)<t)lo=mid;else hi=mid;}
    return cubic((lo+hi)*.5f,y1,y2);
}
struct Pose {float x=1,y=1,anchor=.5f,cue=0,offset=0;};
struct Jelly {
    bool held=false;
    double began=0,changed=0,cueAt=0;
    float fromX=1,fromY=1,toX=1,toY=1,anchor=.5f,fromCue=0,duration=0;
    Pose pose(double now)const{
        float t=duration?float((now-changed)/duration):1.f;
        float k=held?curve(t,0,0,.58f,1):curve(t,.2f,1.65f,.35f,1);
        float fade=curve(float((now-cueAt)/120),0,0,.58f,1);
        float cycle=held?float(std::fmod(std::max(0.,now-began),1500.)/750.):0;
        return {std::lerp(fromX,toX,k),std::lerp(fromY,toY,k),anchor,std::lerp(fromCue,held?1.f:0.f,fade),1.5f*curve(cycle>1?2-cycle:cycle,.42f,0,.58f,1)};
    }
    void press(double t){auto p=pose(t);held=true;began=changed=cueAt=t;fromCue=p.cue;fromX=p.x;fromY=p.y;anchor=.5f;toX=.98f;toY=.92f;duration=70;}
    void move(double t,float dxCss,float dyCss,float dxScreen,float scale,float width){
        if(!held||std::abs(dxCss)<=std::abs(dyCss))return;
        float pull=48*(1-std::exp(-std::abs(dxScreen)/(110*scale)));
        float x=std::abs(dxCss)>4?1+pull/width:.98f,y=std::abs(dxCss)>4?1-pull/600:.92f;
        anchor=dxCss>0?0:1;
        if(x==toX&&y==toY)return;
        auto p=pose(t);fromX=p.x;fromY=p.y;toX=x;toY=y;changed=t;duration=std::abs(dxCss)>10?0:70;
    }
    void release(double t){if(!held)return;auto p=pose(t);held=false;fromCue=p.cue;fromX=p.x;fromY=p.y;changed=cueAt=t;toX=toY=1;duration=440;}
};
}
