#include "persona.hpp"
#include <algorithm>
#include <cmath>

namespace persona {
int lyric_at(std::span<const Lyric> lines,double position){
    return static_cast<int>(std::upper_bound(lines.begin(),lines.end(),position,
        [](double t,const Lyric& row){return t<row.at;})-lines.begin())-1;
}
void CompactLyrics::sync(double at,int track,int index){
    if(track==track_&&index==current_)return;
    previous_=track==track_?current_:-1;
    track_=track;current_=index;since_=at;
}
std::array<CompactLyricPose,2> CompactLyrics::rows(double at) const {
    const auto age=at-since_;
    const auto out=ease(float(age/480),.5f,0,.8f,.4f);
    const auto in=ease(float((age-90)/420),.2f,1.4f,.4f,1);
    return {{{age<520?previous_:-1,-26*out,1+.15f*out,-8*out,1-out,6*out},
             {current_,24*(1-in),1,-10*(1-in),std::clamp(in,0.f,1.f),std::max(0.f,5*(1-in))}}};
}
float LyricsMotion::Transition::progress(double at) const {
    if(duration<=0)return 1;
    const auto t=static_cast<float>((at-since)/duration);
    if(curve==Curve::Scroll)return ease(t,.2f,1.2f,.3f,1);
    if(curve==Curve::Paper)return ease(t,.3f,1.6f,.5f,1);
    if(curve==Curve::Segment)return ease(t,.4f,0,.2f,1);
    return ease(t);
}
float LyricsMotion::Transition::value(double at) const {
    return std::lerp(from,to,progress(at));
}
void LyricsMotion::Transition::snap(float goal){
    from=to=reverse_from=goal;duration=0;shortening=1;
}
void LyricsMotion::Transition::target(float goal,double at,double previous,double ms){
    if(goal==to)return;
    const float displayed=value(previous);
    const bool reverse=duration>0&&previous<since+duration&&goal==reverse_from;
    shortening=reverse?std::clamp(std::abs(progress(previous)*shortening+1-shortening),0.f,1.f):1.f;
    reverse_from=reverse?to:displayed;
    from=displayed;to=goal;since=at;duration=ms*shortening;
}
void LyricsMotion::Row::sync(int d,bool mount,double at,double previous){
    const int delta=std::abs(d);
    const auto assign=[&](Transition& a,float v,double ms,Transition::Curve curve=Transition::Curve::Ease){
        a.curve=curve;
        if(mount)a.snap(v);
        else a.target(v,at,previous,ms);
    };
    using C=Transition::Curve;
    // All transform channels share the same distance-path clock. Keep them
    // keyed to the whole transform even if one component would stay constant.
    const float target_y=float((d+1)*28);
    if(mount||target_y!=y.to){
        const float old_scale=scale.value(previous),old_skew=skew.value(previous);
        assign(y,target_y,480,C::Scroll);
        const float target_scale=delta==0?1.f:.82f,target_skew=d<0?-8.f:0.f;
        if(mount){scale.snap(target_scale);skew.snap(target_skew);}
        else{
            scale={old_scale,target_scale,scale.to,y.shortening,y.since,y.duration,C::Scroll};
            skew={old_skew,target_skew,skew.to,y.shortening,y.since,y.duration,C::Scroll};
        }
    }
    assign(blur,delta==0?0.f:delta==1?1.2f:6.f,420);
    assign(opacity,delta==0?1.f:delta==1?.45f:0.f,420);
    assign(paper_angle,delta==0?-1.5f:-4.f,380,C::Paper);
    assign(paper_scale,delta==0?1.f:.2f,380,C::Paper);
    assign(paper_alpha,delta==0?1.f:0.f,200);
}
void LyricsMotion::sync(double at,double previous,int track,std::span<const Lyric> lines,double position,double fallback_end){
    const int total=static_cast<int>(lines.size());
    const int cur=lyric_at(lines,position);
    const bool first=track_<0;
    // The initial React commit has no animation style. The first repaint
    // after the mount effect attaches the animation even on the same key.
    if(first)first_render_=at;
    else if(cur!=current_||(first_render_&&at>*first_render_)){
        jolt_at_=at;first_render_.reset();
    }
    auto old=rows_;
    rows_={};
    const bool track_change=track!=track_;
    for(int key=std::max(0,cur-2),i=0;key<=std::min(total-1,cur+2);++key,++i){
        auto& row=rows_[i];
        const auto kept=track_change?old.end():std::find_if(old.begin(),old.end(),[&](const Row& r){return r.key==key;});
        if(kept!=old.end())row=*kept;
        row.key=key;row.sync(key-cur,kept==old.end(),at,previous);
    }
    const double start=cur>=0?lines[cur].at:0;
    const double end=cur+1<total?lines[cur+1].at:fallback_end;
    const int lit=static_cast<int>(std::ceil(std::clamp((position-start)/std::max(.1,end-start),0.,1.)*segments_.size()));
    for(int i=0;i<static_cast<int>(segments_.size());++i){
        if(first){segments_[i].curve=Transition::Curve::Segment;segments_[i].snap(i<lit?1.f:0.f);}
        else segments_[i].target(i<lit?1.f:0.f,at,previous,200);
    }
    track_=track;current_=cur;total_=total;
}
std::array<LyricRowPose,5> LyricsMotion::rows(double at) const {
    std::array<LyricRowPose,max_rows> out{};
    for(size_t i=0;i<rows_.size();++i){
        const auto& r=rows_[i];if(r.key<0)continue;
        out[i]={r.key,r.y.value(at),r.scale.value(at),r.skew.value(at),
            std::clamp(r.opacity.value(at),0.f,1.f),std::max(0.f,r.blur.value(at)),
            r.paper_angle.value(at),r.paper_scale.value(at),std::clamp(r.paper_alpha.value(at),0.f,1.f),r.key==current_};
    }
    return out;
}
ImVec2 jolt_pose(double age,double duration,bool ease_out){
    const float t=static_cast<float>(age/duration);
    if(t<0||t>=1)return {1,0};
    constexpr float steps[]{0,.3f,.6f,1};
    constexpr ImVec2 pose[]{{1,0},{1.35f,-8},{.92f,3},{1,-4}};
    const int i=t<steps[1]?0:t<steps[2]?1:2;
    const float u=(t-steps[i])/(steps[i+1]-steps[i]);
    const float k=ease_out?ease(u,0,0,.58f,1):ease(u);
    return {std::lerp(pose[i].x,pose[i+1].x,k),std::lerp(pose[i].y,pose[i+1].y,k)};
}
ImVec2 LyricsMotion::counter_transform(double at) const {return jolt_pose(at-jolt_at_,300);}
std::array<float,6> LyricsMotion::segment_levels(double at) const {
    std::array<float,6> val{};
    for(size_t i=0;i<val.size();++i)val[i]=segments_[i].value(at);
    return val;
}
}
