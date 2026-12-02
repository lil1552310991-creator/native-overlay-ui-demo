#include "persona.hpp"
#include "panel_geometry.hpp"
#include "island_rail_geometry.hpp"
#include "island_geometry.hpp"
#include "island_content_geometry.hpp"
#include "enemy_geometry.hpp"
#include "perf_geometry.hpp"
#include "island_deck_geometry.hpp"
#include "slider_geometry.hpp"
#include "seek_geometry.hpp"
#include "nav_motion.hpp"
#include "page_motion.hpp"
#include "menu_motion.hpp"
#include "reset_dialog.hpp"
#include "dropdown_motion.hpp"
#include "shortcut_motion.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>

namespace persona {
using K=HitKind;
using F=Field;
using A=ActionKind;
using S=Row::Style;
static constexpr float cap(float v,float hi,float lo=0){return std::clamp(v,lo,std::max(lo,hi));}
static constexpr int ti(Tab t){return static_cast<int>(t);}
static constexpr int ai(Island t){return static_cast<int>(t);}
static constexpr auto fi(Field t){return static_cast<size_t>(t);}
static constexpr bool pane_hit_kind(K kind){
    return kind==K::Option||kind==K::Slider||kind==K::Swatch||kind==K::Scroll||kind==K::ScrollBody;
}
static constexpr bool rail_hit_kind(K kind){return kind==K::Rail||kind==K::RailSurface;}
static constexpr bool content_hit_kind(K k){
    return k==K::Transport||k==K::Mode||k==K::Track||k==K::Seek||k==K::Cd;
}
static constexpr bool island_hit_kind(K kind){
    return rail_hit_kind(kind)||kind==K::Island||kind==K::Deck||kind==K::Track||kind==K::Transport||
        kind==K::Mode||kind==K::Seek||kind==K::Cd;
}
static constexpr bool page_owned(K kind){
    return pane_hit_kind(kind)||kind==K::DropdownItem||kind==K::DropdownSurface||kind==K::DropdownBackdrop;
}

static constexpr FieldSpec fields[] = {
    {"visual.esp",0,1,1,true,""},{"visual.box",0,1,0,true,""},{"visual.skeleton",0,1,1,true,""},
    {"visual.crosshair",0,1,1,true,""},{"visual.distance",50,500,240,false,"M"},{"visual.color",0,5,0,false,""},
    {"control.aim",0,1,0,true,""},{"control.radius",5,180,45,false,"PX"},{"control.sensitivity",1,100,62,false,""},
    {"control.target",0,3,0,false,""},{"control.auto",0,1,0,true,""},{"control.shortcut",0,5,0,false,""},
    {"settings.scale",70,120,100,false,"%"},{"settings.opacity",40,100,100,false,"%"},{"settings.animation",50,200,100,false,"%"},
    {"settings.island",20,140,100,false,"%"},{"settings.fab",50,150,100,false,"%"},{"settings.volume",0,100,100,false,"%"},
    {"settings.sound",0,1,0,true,""},{"settings.theme",0,3,0,false,""}
};
const FieldSpec& spec(F f){
    if(fi(f)>=std::size(fields))throw std::out_of_range("Persona field");
    return fields[fi(f)];
}
UiState UiState::defaults(){
    UiState s;
    for (size_t i=0;i<s.options.size();++i) s.options[i]=fields[i].init;
    s.main_monitor.history.fill(55); s.island_monitor.history.fill(55);
    s.foes={Foe{"KAGE","ASSASSIN","FLASH",12,82,0,{0,4,38,0},{6,10,70,120}},
        Foe{"RYUKO","FIGHTER","IGNITE",11,64,0,{2,0,0,46},{8,12,60,90}},
        Foe{"VEXIA","MAGE","FLASH",13,0,14,{0,0,22,88},{5,9,55,120}},
        Foe{"MORI","TANK","HEAL",10,91,0,{0,7,0,0},{10,14,80,100}},
        Foe{"SABLE","MARKSMAN","PURIFY",12,38,0,{3,0,51,12},{7,11,65,105}}};
    return s;
}
void UiState::set(F k,int v){const auto& e=spec(k); options.at(fi(k))=std::clamp(v,e.min,e.max);}

std::span<const Row> rows(Tab tab){
    static constexpr Row visual[]={ {"ESP HIGHLIGHT","高亮显示",F::Esp,S::Switch},{"BOX DISPLAY","方框显示",F::Box,S::Switch},
        {"SKELETON","骨骼显示",F::Skeleton,S::Switch},{"CROSSHAIR","准星",F::Crosshair,S::Switch},
        {"DISPLAY DISTANCE","显示距离",F::Distance,S::Slider},{"HIGHLIGHT COLOR","高亮颜色",F::Color,S::Swatches}};
    static constexpr Row control[]={ {"AIM ASSIST","辅助瞄准",F::Aim,S::Switch},{"AIM RADIUS","瞄准半径",F::Radius,S::Slider},
        {"SENSITIVITY","灵敏度",F::Sensitivity,S::Slider},{"TARGET MODE","目标模式",F::Target,S::Dropdown},
        {"AUTO ACTION","自动动作",F::Auto,S::Switch},{"SHORTCUT","快捷键",F::Shortcut,S::Shortcut}};
    static constexpr Row monitor[]={ {"FPS","帧率",F::Count,S::Metric},{"CPU USAGE","处理器",F::Count,S::Metric},
        {"GPU USAGE","显卡",F::Count,S::Metric},{"MEMORY","内存",F::Count,S::Metric},{"FRAME TIME P95","帧间隔",F::Count,S::Metric},
        {"PERFORMANCE","性能曲线",F::Count,S::Metric}};
    static constexpr Row settings[]={ {"MENU SCALE","菜单缩放",F::Scale,S::Slider},{"ISLAND SCALE","灵动岛缩放",F::IslandScale,S::Slider},
        {"MINIMIZED SIZE","最小化悬浮窗大小",F::FabScale,S::Slider},{"MUSIC VOLUME","音乐音量",F::Volume,S::Slider},
        {"OPACITY","透明度",F::Opacity,S::Slider},{"ANIM SPEED","动画速度",F::Animation,S::Slider},
        {"SOUND FEEDBACK","声音反馈",F::Sound,S::Switch},{"THEME","主题设置",F::Theme,S::Theme},
        {"RESET SETTINGS","重置设置",F::Count,S::Reset}};
    switch(tab){case Tab::Visual:return visual;case Tab::Control:return control;case Tab::Monitor:return monitor;case Tab::Settings:return settings;}
    return {};
}
float ease(float x,float x1,float y1,float x2,float y2){
    if(x<=0)return 0;
    if(x>=1)return 1;
    auto cubic=[](float a,float b,float t){const auto q=1-t;return ((3*a*q+3*b*t)*q+t*t)*t;};
    float lo=0,hi=1;
    for(int i=0;i<18;++i){float m=(lo+hi)*.5f;if(cubic(x1,x2,m)<x)lo=m;else hi=m;}
    return cubic(y1,y2,(lo+hi)*.5f);
}
float Tween::value(double now,float a,float b,float c,float d) const {
    if(duration<=0)return to;
    return std::lerp(from,to,ease(static_cast<float>((now-since)/duration),a,b,c,d));
}
void Tween::target(float desired,double now,double ms,float a,float b,float c,float d){
    if(desired==to)return;
    from=value(now,a,b,c,d);to=desired;since=now;duration=ms;
}
float SliderMotion::Progress::eased(double now) const {
    if(tween.duration<=0)return 1;
    const float t=static_cast<float>((now-tween.since)/tween.duration);
    using C=Curve;
    switch(curve){
    case C::Release:return ease(t,.3f,2.2f,.5f,1);
    case C::Hover:return ease(t,0,0,.58f,1);
    case C::Opacity:return ease(t,.4f,0,.2f,1);
    default:return ease(t);
    }
}
float SliderMotion::Progress::value(double now) const {
    return std::lerp(tween.from,tween.to,eased(now));
}
void SliderMotion::Progress::retarget(bool on,double now,double last_frame,double duration,Curve timing){
    const float goal=on?1.f:0.f;
    if(tween.to==goal)return;
    const float previous=value(last_frame);
    // CSS reversing shortening factor. The probe shows the browser uses the
    // last styled presentation when a changed transition is generated.
    shortening=tween.duration>0&&last_frame<tween.since+tween.duration
        ?std::clamp(std::abs(eased(last_frame)*shortening+1-shortening),0.f,1.f):1.f;
    tween={previous,goal,now,duration*shortening};curve=timing;
}
void SliderMotion::sync(double now,double last_frame,int value,bool held,bool hover,bool discrete,std::optional<double> received){
    using C=Progress::Curve;
    if(!mounted_){mounted_=true;last_value_=value;}
    drag_.retarget(held,now,last_frame,held?120:380,held?C::Ease:C::Release);
    hover_.retarget(hover,now,last_frame,160,C::Hover);
    auto flag=[&](int direction,double at){direction_=direction;expires_=at+260;};
    if(deferred_direction_&&now>deferred_at_){flag(deferred_direction_,deferred_at_);deferred_direction_=0;}
    if(value!=last_value_){
        const int dir=value>last_value_?1:-1;
        last_value_=value;
        if(discrete){deferred_direction_=dir;deferred_at_=now;}
        else flag(dir,received.value_or(now));
    }
    if(now>=expires_&&!deferred_direction_)direction_=0;
    arrow_.retarget(direction_!=0,now,now,100,C::Opacity);
}
SliderPose SliderMotion::pose(double now) const {
    const auto d=drag_.value(now);
    return {-6-12*d,1+.25f*d,hover_.value(now),arrow_.value(now),direction_};
}
Rect Layout::local(Rect r) const {return {panel.x+r.x*panel_scale,panel.y+r.y*panel_scale,r.w*panel_scale,r.h*panel_scale};}
Rect Layout::island_local(Rect r) const {return {island.x+r.x*island_scale,island.y+r.y*island_scale,r.w*island_scale,r.h*island_scale};}

Rect background_cover_rect(ImVec2 viewport,int image_width,int image_height){
    if(viewport.x<=0||viewport.y<=0||image_width<=0||image_height<=0)return {};
    // Preserve the reference's centered cover before snapping the raster rectangle.
    // Logical geometry is in 1/64 CSS px; snap both edges, not just the extent.
    constexpr std::int64_t units=64;
    const auto w=static_cast<std::int64_t>(viewport.x*units),h=static_cast<std::int64_t>(viewport.y*units);
    std::int64_t iw=w,ih=w*image_height/image_width;
    if(ih<h){iw=h*image_width/image_height;ih=h;}
    const auto x=(w-iw)/2,y=(h-ih)/2;
    const auto snap=[](std::int64_t v){return static_cast<float>(std::floor(static_cast<double>(v)/units+.5));};
    const float l=snap(x),t=snap(y);
    return {l,t,snap(x+iw)-l,snap(y+ih)-t};
}

float SeekMotion::Channel::eased(double at) const {
    if(tween.duration<=0)return 1;
    const float t=static_cast<float>((at-tween.since)/tween.duration);
    if(curve==Curve::Rebound)return ease(t,.3f,2.f,.5f,1);
    if(curve==Curve::EaseOut)return ease(t,0,0,.58f,1);
    return ease(t);
}
float SeekMotion::Channel::value(double at) const {
    return std::lerp(tween.from,tween.to,eased(at));
}
void SeekMotion::Channel::target(bool on,double at,double previous,double duration,Curve next){
    const float target=on?1.f:0.f;
    if(tween.to==target)return;
    const float old_value=value(previous);
    // Reversing starts from the last presented style. Shorten an interrupted
    // transition using its old timing function, not the new rebound curve.
    shortening=tween.duration>0&&previous<tween.since+tween.duration
        ?std::clamp(std::abs(eased(previous)*shortening+1-shortening),0.f,1.f):1.f;
    tween={old_value,target,at,duration*shortening};curve=next;
}
void SeekMotion::sync(double at,double previous,bool held,bool hovered,bool focus_visible){
    using C=Channel::Curve;
    track_.target(held,at,previous,160,C::EaseOut);
    knob_.target(held,at,previous,held?120:300,held?C::Ease:C::Rebound);
    tint_.target(hovered,at,previous,160,C::EaseOut);
    hovered_=hovered;focus_visible_=focus_visible;
}
SeekPose SeekMotion::pose(double at) const {
    const auto k=knob_.value(at);
    return {10+4*track_.value(at),8+4*k,20+6*k,-12*k,
        std::lerp(.15f,.25f,tint_.value(at)),hovered_,focus_visible_};
}
static float row_height(const Row& r,int i){
    if(r.style==S::Slider) return 113;
    if(r.style==S::Metric){constexpr float h[]{104,56,56,64,60,182};return h[i];}
    if(r.style==S::Theme||r.style==S::Reset)return 68;
    if(r.style==S::Swatches)return 56;
    if(r.style==S::Dropdown||r.style==S::Shortcut)return 64;
    return 66;
}
static float island_value(const Tween& t,double now){
    if(t.duration<=0)return t.to;
    const float x=static_cast<float>(std::clamp((now-t.since)/t.duration,0.,1.)-1);
    return std::lerp(t.from,t.to,1+2.4f*x*x*x+1.4f*x*x);
}
static ImVec2 fab_position(ImVec2 p,ImVec2 size,float width){
    return {cap(p.x,size.x-width-8),cap(p.y,size.y-width-8)};
}
static float css_layout_origin(float value){
    // Chromium stores layout coordinates in 1/64 CSS-pixel units. Positions
    // are rounded down at the root box before its CSS scale is applied.
    return std::floor(value*64.f)/64.f;
}
static ImVec2 panel_position(ImVec2 p,ImVec2 size,float z,float menu_top){
    return {cap(p.x,size.x-8-1220*z,8+16*z),cap(p.y,size.y-8-630*z,menu_top+8+40*z)};
}
static float compact_island_scale(ImVec2 size,float value){
    return std::max(.01f,std::min({value*.013f,(size.x-24)/400,(size.y*.24f-12)/100}));
}
static float panel_top(float compact,bool shown){return shown?std::max(12.f,12*compact)+90*compact:0;}
static float panel_fit(ImVec2 size,float top){
    return std::max(.01f,std::min((size.x-16)/1236,(size.y-top-16)/670));
}
static float legacy_panel_scale(float available,float percent){
    return std::min(std::min(1.1f,available)*percent/100.f,available);
}
constexpr float demo_base_percent=140.f;
Layout Controller::layout(ImVec2 size,const UiState& s) const {
    return layout_options(size,s.get(F::FabScale),s.get(F::Scale),s.get(F::IslandScale),s.tracks.at(s.player.track).title);
}
Layout Controller::layout_options(ImVec2 size,int fab_scale,int menu_scale,int island_scale,std::string_view song_title) const {
    Layout l;
    const float multiplier=demo_layout()?demo_base_percent/100.f:1.f;
    const float fw=112*(fab_scale*multiplier)/100.f;
    const auto fpos=fab_position(fab_anchor,size,fw);
    l.fab={css_layout_origin(fpos.x),css_layout_origin(fpos.y),fw,fw};
    const float island_percent=island_scale*multiplier;
    const float compact=compact_island_scale(size,island_percent);
    const float menu_top=demo_layout()?0.f:panel_top(compact,visible());
    const float avail=panel_fit(size,menu_top);
    if(demo_layout()){
        // Calibrate the new 100% against the old visible 140% composition.
        // The reference inset only defines that baseline, not the drag area
        // or the fit limit; the island's live size no longer affects either.
        const float reference_top=panel_top(compact_island_scale(size,demo_base_percent),true);
        const float baseline=legacy_panel_scale(panel_fit(size,reference_top),demo_base_percent);
        l.panel_scale=std::min(baseline*menu_scale/100.f,avail);
    }else l.panel_scale=legacy_panel_scale(avail,float(menu_scale));
    const float z=l.panel_scale;
    const auto ppos=panel_position(panel_anchor,size,z,menu_top);
    l.panel={css_layout_origin(ppos.x),css_layout_origin(ppos.y),1180*z,590*z};
    const float w=std::max(300.f,island_value(island_width_,sample));
    const float h=std::max(30.f,island_value(island_height_,sample));
    l.island_scale=std::max(.01f,std::min({expanded||!visible()?island_percent*.013f:compact,(size.x-24)/(w+100),(size.y-24)/(expanded?300:110)}));
    const float iz=l.island_scale;
    l.island={size.x*.5f-w*iz*.5f-38*iz,std::max(12.f,12*iz),w*iz,h*iz};
    l.music_mode={w-190,h-122,88,44};
    const auto footer=seek_geometry::footer(w,h,song_title);
    l.music_seek=footer.bar;l.music_transport=footer.buttons;
    l.music_lyrics=footer.lyrics;l.music_lyric_meta=footer.meta;
    l.music_directory={w-132,76,88,28};
    for(int i=0;i<3;++i)l.music_slots[i]={w-127+i*28,83,22,14};
    // ScrollPane expands the page with -ml-6/-mr-4/-mt-4.
    l.row_clip={306,180,858,378};
    constexpr float navx[]{16,28,10,22};
    for(int i=0;i<4;++i)l.nav[i]={navx[i],120+98.f*i,300,86};
    l.rail_width=std::max(32.f,44/z);
    float total=32;
    auto list=rows(tab);
    for(size_t i=0;i<list.size();++i)total+=row_height(list[i],static_cast<int>(i))+(i?12:0);
    l.scroll_max=std::max(0.f,total-l.row_clip.h);
    l.scroll=cap(scroll,l.scroll_max);
    l.rail_scroll=cap(prior_rail_scroll_.value_or(l.scroll),l.scroll_max);
    float y=l.row_clip.y+16-l.scroll;
    for(size_t i=0;i<list.size();++i){
        const float h_=row_height(list[i],static_cast<int>(i));
        l.rows.push_back({338,y,814-l.rail_width,h_});y+=h_+12;
    }
    l.rail={1164-l.rail_width,l.row_clip.y+8,l.rail_width,l.row_clip.h-16};
    l.thumb=std::min(l.rail.h,std::max(44/z,l.rail.h*l.row_clip.h/total));
    l.travel=l.rail.h-l.thumb;
    l.dialog=reset_dialog::layout(size);
    return l;
}

IslandRailPose Controller::island_rail_pose() const {
    // dropIn uses the independent mount clock, including its backwards fill.
    const float t=ease(static_cast<float>((sample-island_rail_at_-100)/240));
    IslandRailPose pose;
    pose.slide_x=-80*(1-t);
    pose.shear=std::tan(-(std::numbers::pi_v<float>/6)*(1-t));
    pose.opacity=t;
    for(int i=0;i<3;++i){
        auto& button=pose.buttons[i];
        button.y=island_rail_hover_[i].value(sample,.2f,1.2f,.4f,1);
        button.selected=island_rail_icon_[i].value(sample,.2f,1.8f,.4f,1);
        // :active sets the independent `scale` property, not a transitioned property.
        button.scale=down_&&pressed.kind==K::Rail&&pressed.a==i?.9f:1.f;
    }
    return pose;
}

void Controller::sync_island_rail_hover(int hovered_button){
    for(int i=0;i<3;++i){
        auto& t=island_rail_hover_[i];
        const float to=i==hovered_button?-2.f:0.f;
        if(to==t.to)continue;
        auto& shortening=island_rail_hover_shortening_[i];
        const auto prev=t.value(previous_sample_,.2f,1.2f,.4f,1);
        shortening=t.duration>0&&previous_sample_<t.since+t.duration
            ?std::clamp(std::abs(ease(static_cast<float>((previous_sample_-t.since)/t.duration),.2f,1.2f,.4f,1)*shortening+1-shortening),0.f,1.f):1.f;
        t={prev,to,sample,160*shortening};
    }
}

namespace {
using DeckTransform=IslandDeckPose::Transform;
DeckTransform deck_target(int slot,bool open,bool hovered,bool active){
    if(open)return {};
    return {slot*30.f+(active?2.f:hovered?10.f:0.f),slot*6.f+(active?2.f:0.f),slot*3.5f,active?.98f:1.f};
}
DeckTransform blend(DeckTransform a,DeckTransform b,float t){
    return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.angle,b.angle,t),std::lerp(a.scale,b.scale,t)};
}
float deck_progress(double elapsed,double duration){
    return duration<=0?1.f:ease(static_cast<float>(elapsed/duration),.3f,1.6f,.5f,1);
}
float reversing_factor(float progress,float old_factor){
    return std::clamp(std::abs(progress*old_factor+1-old_factor),0.f,1.f);
}
}
IslandDeckPose::Transform Controller::DeckNode::transform(double now) const {
    if(now<mount+360){
        const auto progress=ease(float((now-mount)/360),.3f,1.5f,.5f,1);
        return blend({},deck_target(slot,false,false,false),progress);
    }
    return blend(from,to,deck_progress(now-since,duration));
}
std::array<IslandDeckPose,2> Controller::deck_pose() const {
    std::array<IslandDeckPose,2> result{};
    for(int slot=1;slot<=2;++slot){
        const int app=(ai(island)+slot)%3;
        const auto& node=deck_[app];
        result[slot-1]={node.slot?node.transform(sample):deck_target(slot,expanded,false,false),
            app,slot,node.slot?node.opacity.value(sample):expanded?0.f:1.f};
    }
    return result;
}
void Controller::sync_deck(int hovered_app){
    // React keys are app IDs: one node survives a switch and one is mounted.
    deck_[ai(island)]=DeckNode{};
    for(int slot=1;slot<=2;++slot){
        const int app=(ai(island)+slot)%3;
        auto& node=deck_[app];
        // A desktop button's :active survives pointer leave until release.
        const auto desired=deck_target(slot,expanded,hovered_app==app,down_&&pressed.kind==K::Deck&&pressed.a==app);
        const float opacity=expanded?0.f:1.f;
        if(!node.slot){
            node.slot=slot;
            node.from=node.to=node.reversing_from=deck_initialized_?desired:deck_target(slot,expanded,false,false);
            node.opacity={opacity,opacity};
            if(deck_initialized_)node.mount=sample;
        }
        if(node.to!=desired){
            const auto visual=node.transform(previous_sample_);
            const bool reverse=node.duration>0&&previous_sample_<node.since+node.duration&&desired==node.reversing_from;
            const float factor=reverse?reversing_factor(deck_progress(previous_sample_-node.since,node.duration),node.shortening):1.f;
            node.reversing_from=reverse?node.to:visual;
            node.from=visual;node.to=desired;node.since=sample;node.duration=300*factor;node.shortening=factor;
        }
        if(node.opacity.to!=opacity){
            const auto old=node.opacity;
            const float factor=old.duration>0&&previous_sample_<old.since+old.duration
                ?reversing_factor(ease(float((previous_sample_-old.since)/old.duration)),node.opacity_shortening):1.f;
            node.opacity={old.value(previous_sample_),opacity,sample,200*factor};node.opacity_shortening=factor;
        }
        node.slot=slot;
    }
    deck_initialized_=true;
}

template<size_t N> std::array<float,N> Controller::NavTransition<N>::value(double at) const{
    if(duration<=0)return to;
    const float t=nav_motion::interval(at,since,since+duration,.2f,1.2f,.4f,1);
    std::array<float,N> result{};
    for(size_t i=0;i<N;++i)result[i]=std::lerp(from[i],to[i],t);
    return result;
}
template<size_t N> void Controller::NavTransition<N>::target(std::array<float,N> next,double at,double previous){
    if(to==next)return;
    const auto current=value(previous);
    const float factor=duration>0&&previous<since+duration&&next==reverse
        ?reversing_factor(nav_motion::interval(previous,since,since+duration,.2f,1.2f,.4f,1),shortening):1;
    reverse=to;from=current;to=next;since=at;shortening=factor;duration=160*factor;
}
CloseFeedbackPose Controller::CloseFeedback::pose(double at) const{
    CloseFeedbackPose end;
    if(to==Target::Hover){end.angle=-8;end.scale=1.06f;}
    if(to==Target::Press){end.scale=.88f;end.x=end.y=2*end.scale;}
    if(duration>0&&at<since+duration){
        const float t=nav_motion::interval(at,since,since+duration,.2f,1.6f,.4f,1);
        const float z=std::lerp(from.scale,end.scale,t);
        end.angle=std::lerp(from.angle,end.angle,t);
        // scale() translate() interpolates as a function list against none.
        // Against rotate() scale(), CSS instead decomposes the matrices.
        end.x=scale_translate?z*std::lerp(from.x/from.scale,end.x/end.scale,t):std::lerp(from.x,end.x,t);
        end.y=scale_translate?z*std::lerp(from.y/from.scale,end.y/end.scale,t):std::lerp(from.y,end.y,t);
        end.scale=z;
    }
    end.ring=ring.value(at);
    end.hovered=hovered;
    end.active=to==Target::Press;
    return end;
}
void Controller::CloseFeedback::sync(bool hot,bool active,double at,double previous){
    if(hot!=hovered){
        // The transition declaration exists only in the hover rule.
        ring=hot?Tween{0,1,at,160}:Tween{};
        hovered=hot;
    }
    const auto goal=active?Target::Press:hot?Target::Hover:Target::Idle;
    if(goal==to)return;
    const auto old=to;
    const bool running=duration>0&&previous<since+duration;
    const bool reversing=running&&reverse==goal;
    const float factor=reversing?reversing_factor(nav_motion::interval(previous,since,since+duration,.2f,1.6f,.4f,1),shortening):1.f;
    from=pose(previous);
    scale_translate=goal!=Target::Hover&&old!=Target::Hover&&(!running||scale_translate);
    reverse=(!running||reversing)?std::optional{old}:std::nullopt;
    to=goal;since=at;shortening=factor;duration=(active?70.:160.)*factor;
}
FabLabelPose Controller::FabLabelMotion::pose(double at) const{
    const FabLabelPose end=to==Target::Press?FabLabelPose{.92f,2}:
        to==Target::Hover?FabLabelPose{1.06f,0}:FabLabelPose{};
    if(duration<=0||at>=since+duration)return end;
    const float t=nav_motion::interval(at,since,since+duration,.3f,2,.5f,1);
    return {std::lerp(from.scale,end.scale,t),std::lerp(from.translate,end.translate,t)};
}
void Controller::FabLabelMotion::sync(bool hot,bool active,double at,double previous){
    const auto goal=active?Target::Press:hot?Target::Hover:Target::Idle;
    if(goal==to)return;
    const bool running=duration>0&&previous<since+duration;
    const bool reversing=running&&reverse==goal;
    const float factor=reversing?reversing_factor(nav_motion::interval(previous,since,since+duration,.3f,2,.5f,1),shortening):1.f;
    from=pose(previous);
    reverse=(!running||reversing)?std::optional{to}:std::nullopt;
    to=goal;since=at;shortening=factor;duration=220*factor;
}
bool Controller::nav_active(int i) const{
    return (down_&&pressed.kind==K::Nav&&pressed.a==i)||(space_armed_.kind==K::Nav&&space_armed_.a==i);
}
nav_motion::ButtonPose Controller::nav_pose_at(int i,double at) const{
    const auto& state=nav_buttons_[i];
    const auto f=state.shadow.value(at);
    const auto alpha=std::clamp(f[1],0.f,1.f);
    const auto channel=[](float t){return static_cast<int>(std::lround(std::clamp(t,0.f,1.f)*255));};
    const ImU32 color=alpha>0?IM_COL32(channel(f[2]/alpha),channel(f[3]/alpha),channel(f[4]/alpha),channel(alpha)):0;
    return {nav_motion::button_intro(i,at-menu_mounted_at_,menu_speed_),state.translate.value(at)[0],nav_active(i)?.96f:1.f,f[0],color};
}
nav_motion::ButtonPose Controller::menu_nav_pose(int i) const{return nav_pose_at(i,sample);}
nav_motion::Pose Controller::menu_window_pose() const{return nav_motion::window_intro(window_animation_age(),menu_speed_);}
menu_motion::Sheet Controller::menu_sheet_at(const Layout& l,double at) const {
    const auto age=at-menu_animation_at_;
    if(phase!=Phase::Closing){
        const auto ink=nav_motion::window_intro(age,menu_speed_);
        return {ink.transform,ink.opacity};
    }
    // The CSS collapse vector is derived from unquantized inline style values;
    // only the rendered root boxes use Chromium's 1/64 px layout positions.
    const ImVec2 destination{(fab_anchor.x+l.fab.w*.5f-panel_anchor.x)/l.panel_scale-590,
                             (fab_anchor.y+l.fab.h*.5f-panel_anchor.y)/l.panel_scale-295};
    return menu_motion::closing(age,menu_speed_,destination);
}
menu_motion::FabInk Controller::fab_ink() const{return menu_motion::fab(fab_age(),menu_speed_,returning_fab_);}
ImVec2 Controller::menu_local_at(const Layout& l,ImVec2 point,double at) const{
    const ImVec2 p{(point.x-l.panel.x)/l.panel_scale,(point.y-l.panel.y)/l.panel_scale};
    return nav_motion::inverse(nav_motion::around(590,295,menu_sheet_at(l,at).transform),p);
}
int Controller::nav_at(const Layout& l,ImVec2 point,double at) const{
    const ImVec2 panel_px{(point.x-l.panel.x)/l.panel_scale,(point.y-l.panel.y)/l.panel_scale};
    const auto frame=nav_motion::around(590,295,menu_sheet_at(l,at).transform);
    const auto projected=nav_motion::inverse(frame,nav_motion::pixel(panel_px,1/l.panel_scale));
    const auto card=nav_motion::card(at-page_at,290);
    for(int i=3;i>=0;--i)
        if(nav_motion::button_contains(i,l.nav[i],nav_pose_at(i,at),i==ti(tab)?&card:nullptr,projected))return i;
    return -1;
}
void Controller::sync_nav_buttons(const preview::Frame& f,const UiState& s,const Layout& l){
    if(!visible())return;
    int hot=hover.kind==K::Nav?hover.a:-1;
    // Mouseup is routed using the held geometry. Its painted hover is
    // resolved *after* the immediate :active scale is cleared.
    if(f.released&&!island_hit_kind(hover.kind)&&hover.kind!=K::Close&&hover.kind!=K::Header)
        hot=nav_at(l,f.pos,previous_sample_);
    if(!f.hovered||f.cancel||modal||dropdown)hot=-1;
    for(int i=0;i<4;++i){
        auto& b=nav_buttons_[i];const bool hovered=i==hot&&!nav_active(i);
        b.translate.target({hovered?5.f:0.f},sample,previous_sample_);
        const auto color=i==ti(tab)?IM_COL32_WHITE:nav_motion::themes[s.get(F::Theme)];
        const auto channel=[&](unsigned bits){return float((color>>bits)&255u)/255;};
        const std::array<float,5> shadow=hovered?std::array{3.f,1.f,channel(IM_COL32_R_SHIFT),channel(IM_COL32_G_SHIFT),channel(IM_COL32_B_SHIFT)}:std::array<float,5>{};
        b.shadow.target(shadow,sample,previous_sample_);
    }
}
reset_dialog::ButtonPose Controller::reset_button_pose(int i,double at) const {
    const auto& state=reset_buttons_[i];
    const auto move=state.translate.value(at);
    const auto f=state.shadow.value(at);
    const auto a=std::clamp(f[1],0.f,1.f);
    const auto channel=[](float v){return static_cast<int>(std::lround(std::clamp(v,0.f,1.f)*255));};
    const ImU32 color=a>0?IM_COL32(channel(f[2]/a),channel(f[3]/a),channel(f[4]/a),channel(a)):0;
    return {{move[0],move[1]},state.active?.96f:1.f,f[0],color};
}
void Controller::sync_reset_buttons(const preview::Frame& f,const UiState& s,const Layout& l){
    if(!modal)return;
    auto hot=f.hovered&&!f.cancel?hover.kind:K::None;
    // Mouseup targets the held pose; hover styling resumes on the normal-size
    // box once the individual CSS scale is removed.
    if(f.released&&reset_dialog::hit_kind(hot)){
        auto a=reset_button_pose(0,previous_sample_),b=reset_button_pose(1,previous_sample_);
        a.scale=b.scale=1;
        const auto root=reset_dialog::plane(l.dialog,previous_sample_-modal_at,menu_speed_).transform;
        hot=reset_dialog::hit(root,{a,b},f.pos,nav_motion::pixel(f.pos,1));
    }
    const ImU32 red=nav_motion::themes[s.get(F::Theme)];
    const auto ch=[&](unsigned bits){return float((red>>bits)&255u)/255;};
    for(int i=0;i<2;++i){
        auto& m=reset_buttons_[i];const auto k=i?K::ModalYes:K::ModalNo;
        m.active=(down_&&pressed.kind==k)||space_armed_.kind==k;
        const bool hovered=hot==k&&!m.active;
        m.translate.target(m.active?std::array{2.f,2.f}:hovered?std::array{0.f,-2.f}:std::array{0.f,0.f},sample,previous_sample_);
        m.shadow.target(hovered?std::array{3.f,1.f,ch(IM_COL32_R_SHIFT),ch(IM_COL32_G_SHIFT),ch(IM_COL32_B_SHIFT)}:std::array<float,5>{},sample,previous_sample_);
    }
}
void Controller::close_reset_dialog(){
    modal=false;
    if(reset_dialog::button_kind(focus.kind))set_focus({},false);
}
float Controller::dropdown_arrow() const{return dropdown_arrow_.value(sample,.4f,0,.2f,1);}
DesktopButtonPose Controller::desktop_hit_pose(const NavButtonMotion& state,double at){
    const auto f=state.shadow.value(at);const auto a=std::clamp(f[1],0.f,1.f);
    const auto channel=[](float v){return static_cast<int>(std::lround(std::clamp(v,0.f,1.f)*255));};
    return {state.translate.value(at)[0],f[0],a>0?IM_COL32(channel(f[2]/a),channel(f[3]/a),channel(f[4]/a),channel(a)):0};
}
DesktopButtonPose Controller::dropdown_hover(int slot,double at)const{return desktop_hit_pose(dropdown_hover_[slot],at);}
DesktopButtonPose Controller::shortcut_hover(double at)const{return desktop_hit_pose(shortcut_hover_,at);}
float Controller::shortcut_opacity()const{return shortcut?shortcut_motion::blink(sample-shortcut_at_):1.f;}
void Controller::clear_shortcut(){shortcut=false;shortcut_at_=0;shortcut_hover_={};}
Rect Controller::dropdown_item(int i)const{return dropdown_motion::item(dropdown_rect_,i);}
dropdown_motion::Pose Controller::dropdown_pose(int i,double at)const{
    return dropdown_motion::pose(dropdown_item(i),i,at-dropdown_at_,menu_speed_,dropdown_hover(i+1,at).y);
}
void Controller::toggle_dropdown(bool open,double at,Rect anchor){
    if(open==dropdown)return;
    dropdown=open;
    const float angle=open?180.f:0.f;
    const auto& old=dropdown_arrow_;
    const float factor=old.duration>0&&previous_sample_<old.since+old.duration&&angle==dropdown_arrow_reverse_
        ?reversing_factor(nav_motion::interval(previous_sample_,old.since,old.since+old.duration,.4f,0,.2f,1),dropdown_arrow_shortening_):1.f;
    dropdown_arrow_reverse_=old.to;
    dropdown_arrow_={old.value(previous_sample_,.4f,0,.2f,1),angle,at,150*factor};
    dropdown_arrow_shortening_=factor;
    if(open){
        dropdown_at_=at;dropdown_rect_=dropdown_motion::portal(anchor);
        for(size_t i=1;i<dropdown_hover_.size();++i)dropdown_hover_[i]={};
    }else{
        if(focus.kind==K::DropdownItem)set_focus({},false,FocusStart::AfterMenu);
        if(pressed.kind==K::DropdownItem)pressed={};
    }
}
void Controller::clear_dropdown(){
    toggle_dropdown(false,sample);
    dropdown_arrow_={};dropdown_arrow_shortening_=1;dropdown_arrow_reverse_=0;dropdown_hover_={};
}
void Controller::sync_desktop_hit(NavButtonMotion& state,bool hot,ImU32 red){
    const auto ch=[&](int bits){return float((red>>bits)&255u)/255;};
    state.translate.target({hot?-2.f:0.f},sample,previous_sample_);
    state.shadow.target(hot?std::array{3.f,1.f,ch(IM_COL32_R_SHIFT),ch(IM_COL32_G_SHIFT),ch(IM_COL32_B_SHIFT)}:std::array<float,5>{},sample,previous_sample_);
}
void Controller::DirectoryHover::sync(bool hot,double at,double previous){
    const float goal=hot?1.f:0.f;
    if(motion.to==goal)return;
    const bool reverse=motion.duration>0&&previous<motion.since+motion.duration;
    shortening=reverse?reversing_factor(ease(float((previous-motion.since)/motion.duration)),shortening):1.f;
    motion={motion.value(previous),goal,at,160*shortening};
}
DirectorySlotPose Controller::directory_slot(int index,int track,double at) const{
    if(index==1)return {};
    if(track+index-1<0||track+index-1>=5)return {0,0,.15f};
    const float hot=directory_hover_.at(index).motion.value(at);
    return {-hot,1-hot,std::lerp(.55f,1.f,hot)};
}
float Controller::song_motion_progress() const {
    return song_direction_==0?1.f:ease(static_cast<float>((sample-song_since_)/320),.2f,1,.3f,1);
}
HeaderPose Controller::music_cover_pose() const {
    if(!song_direction_)return {};
    const float v=ease(float((sample-song_since_)/420),.2f,1.4f,.4f,1);
    return {30*song_direction_*(1-v),std::lerp(.6f,1.f,v),(song_direction_>0?10.f:-20.f)*(1-v),std::min(1.f,v)};
}
HeaderPose Controller::music_title_pose() const {
    if(!song_direction_)return {};
    const float v=ease(float((sample-song_since_)/380),.2f,1.3f,.4f,1);
    return {40*song_direction_*(1-v),std::lerp(.3f,1.f,v),0,std::min(1.f,v)};
}
ImVec2 Controller::compact_title_pose() const {
    return song_direction_?jolt_pose(sample-song_since_,300):ImVec2{1,0};
}
static float music_alternate(double age,double duration){
    const float f=static_cast<float>(std::fmod(std::max(0.,age),duration*2)/duration);
    return ease(f>1?2-f:f,.42f,0,.58f,1);
}
float Controller::cover_drift() const {
    return header_playing_?music_alternate(sample-cover_play_since_,6000):0.f;
}
float Controller::cover_star_angle() const {
    return header_playing_?static_cast<float>(std::fmod(std::max(0.,sample-cover_play_since_),4000)*.09):0.f;
}
EqualizerPose Controller::equalizer_pose(int i) const {
    if(!header_playing_)return {.25f,-12};
    const double age=sample-eq_play_since_-70*i;
    // The source animation has no backwards fill during each positive delay.
    if(age<0)return {};
    return {std::lerp(.2f,1.f,music_alternate(age,450+130*(i%4))),-12};
}
void Controller::sync_control_buttons(const preview::Frame& f,const UiState& s){
    if(!visible()||tab!=Tab::Control)return;
    const auto red=nav_motion::themes[s.get(F::Theme)];
    const bool pointer=f.hovered&&!f.cancel;
    const auto at_shortcut=[](const Hit& hit){return hit.kind==K::Option&&hit.a==static_cast<int>(F::Shortcut);};
    sync_desktop_hit(shortcut_hover_,pointer&&!dropdown&&at_shortcut(hover)&&
                     !(down_&&at_shortcut(pressed))&&!at_shortcut(space_armed_),red);
    for(size_t i=0;i<dropdown_hover_.size();++i){
        if(i>0&&!dropdown)break;
        const auto matches=[&](const Hit& h){return i==0?h.kind==K::Option&&h.a==static_cast<int>(F::Target):
            h.kind==K::DropdownItem&&h.a==static_cast<int>(i)-1;};
        const bool mounted_hot=pointer&&matches(hover)&&(i!=0||!dropdown);
        const bool hot=mounted_hot&&!(down_&&matches(pressed))&&!matches(space_armed_);
        sync_desktop_hit(dropdown_hover_[i],hot,red);
    }
}
std::vector<Hit> Controller::hits(const Layout& l,const UiState& s,bool keyboard) const {
    std::vector<Hit> h;
    auto put=[&](K kind,Rect r,std::string id,int a=0,int b=0){if(r.w>0&&r.h>0)h.push_back({kind,a,b,r,std::move(id)});};
    const auto put_dropdown=[&]{
        // A later sibling can overlap an earlier option during staggered motion.
        for(int i=dropdown_motion::count-1;i>=0;--i)put(K::DropdownItem,dropdown_item(i),dropdown_motion::id(i),i);
        if(!keyboard){
            put(K::DropdownSurface,dropdown_rect_,"control.target.surface");
            put(K::DropdownBackdrop,{-1e4f,-1e4f,2e4f,2e4f},"control.target.dismiss");
        }
    };
    if(dropdown&&(!demo_layout()||keyboard)){
        put_dropdown();
        if(!keyboard)return h;
    }
    auto island_box=[&](float x,float y,float w,float hh){return l.island_local({x,y,w,hh});};
    const float iw_=l.island.w/l.island_scale,ih_=l.island.h/l.island_scale;
    if(expanded){
        if(island==Island::Music){
            constexpr const char* transport_ids[]{"music.prev","music.play","music.next"};
            for(int i=0;i<3;++i)put(K::Transport,l.island_local(l.music_transport[i]),transport_ids[i],i-1);
            put(K::Mode,l.island_local(l.music_mode),"music.mode");
            put(K::Seek,l.island_local(l.music_seek),"music.seek");
            for(int i=0;i<3;++i){
                const int j=s.player.track+i-1;
                auto slot=l.music_slots[i];
                if(i==1){slot.x-=1.65f;slot.y-=1.05f;slot.w*=1.15f;slot.h*=1.15f;}
                // A skewed slot does not own the corners of its bounding box;
                // test it in local coordinates below, before the group fallback.
                put(K::Track,l.island_local(slot),"music.track."+std::to_string(j),j,i+1);
            }
            put(K::Track,l.island_local(l.music_directory),"music.track.list",s.player.track);
        } else if(island==Island::Enemy) {
            const auto sheet=enemy_geometry::layout(iw_,ih_);
            for(int i=0;i<5;++i)for(int j=0;j<4;++j){
                const auto offset=enemy_rows_[i].chips[j].translate.value(previous_sample_);
                put(K::Cd,l.island_local(sheet.rows[i].chips[j].move(offset.x,offset.y)),enemy_geometry::id(i,j),i,j);
            }
        }
    }
    // The surface is z-10 while the sibling rail is z-0, even mid-skew.
    put(K::Island,l.island,"island.surface");
    if(expanded){
        const auto pose=island_rail_pose();
        for(int i=0;i<3;++i)put(K::Rail,island_rail::screen_bounds(l,pose,island_rail::button_rect(i,pose.buttons[i])),
            "island.app."+std::to_string(i),i);
        put(K::RailSurface,island_rail::screen_bounds(l,pose,{0,0,island_rail::width,island_rail::height}),"island.rail");
    }
    if(!expanded)for(const auto& card:deck_pose()){
        // Store the layout box; hit testing below uses the actual transform.
        put(K::Deck,island_box(0,0,iw_,island_deck::height),"island.app."+std::to_string(card.app),card.app,card.slot-1);
    }
    // The demo island is in front of the whole menu, including its dropdown.
    if(dropdown&&demo_layout()&&!keyboard){put_dropdown();return h;}
    // Island (z60) is above the stage modal (z50); only the window is covered.
    if(modal){
        const auto plane=reset_dialog::plane(l.dialog,sample-modal_at,menu_speed_).transform;
        const auto paper=nav_motion::compose(plane,reset_dialog::paper_matrix());
        for(int i=0;i<2;++i){
            const auto transform=nav_motion::compose(paper,reset_dialog::button_matrix(i,reset_button_pose(i,sample)));
            put(i?K::ModalYes:K::ModalNo,reset_dialog::bounds(transform,reset_dialog::button(i)),i?"reset.confirm":"reset.cancel");
        }
        if(!keyboard){
            put(K::ModalPaper,l.dialog,"reset.paper");
            put(K::Backdrop,{-1e4f,-1e4f,2e4f,2e4f},"reset.backdrop");
            return h;
        }
    }
    if(phase==Phase::Minimized){put(K::Fab,l.fab,"menu.open");return h;}
    if(phase==Phase::Closing&&keyboard)put(K::Fab,l.fab,"menu.open");
    put(K::Close,l.local(menu_motion::close_box),"menu.close");
    put(K::Header,l.local({-10,-24,430,110}),"menu.drag");
    for(int i=3;i>=0;--i)put(K::Nav,l.local(l.nav[i]),"menu.tab."+std::to_string(i),i);
    const auto list=rows(tab);
    for(size_t i=0;i<list.size();++i){
        const auto& row=list[i];const auto r=l.rows[i];const float right=r.x+r.w-20;
        const auto inside=[&](Rect x){return l.local(x);};
        const std::string id=row.field==F::Count?"settings.reset":spec(row.field).id;
        if(row.style==S::Switch)put(K::Option,inside({right-124,r.y+12,124,42}),id,static_cast<int>(row.field),static_cast<int>(i));
        if(!keyboard&&row.style==S::Slider){
            // Keep the full SVG viewport; its visible child strokes can spill
            // outside it. The scroll/shape/reveal masks are applied at hit time.
            const auto track=l.local(slider_track(r));
            if(track.w>0&&track.h>0)put(K::Slider,track,id,static_cast<int>(row.field),static_cast<int>(i));
        }
        if(row.style==S::Swatches)for(int j=0;j<6;++j){
            const Rect box{right-232+j*40,r.y+12,32,32};
            put(K::Swatch,inside(keyboard?box:Rect{box.x-5,box.y-6,42,44}),id+"."+std::to_string(j),j,static_cast<int>(i));
        }
        if(row.style==S::Dropdown)put(K::Option,inside(dropdown_motion::trigger(r)),id,static_cast<int>(row.field),static_cast<int>(i));
        else if(row.style==S::Shortcut)put(K::Option,inside(shortcut_motion::button(r)),id,static_cast<int>(row.field),static_cast<int>(i));
        else if(row.style>S::Dropdown && row.style!=S::Metric){
            const float w=row.style==S::Theme?141:115;
            put(K::Option,inside({right-w,r.y+12,w,44}),id,static_cast<int>(row.field),static_cast<int>(i));
        }
    }
    if(l.scroll_max>0)put(K::Scroll,l.local(l.rail),"menu.scroll");
    put(K::ScrollBody,l.local(l.row_clip),"menu.content");
    return h;
}

static bool button_focus(const Hit& hit){
    switch(hit.kind){
    case K::Fab:case K::Close:case K::Nav:case K::Option:case K::Swatch:
    case K::DropdownItem:case K::ModalNo:case K::ModalYes:case K::Deck:
    case K::Rail:case K::Transport:case K::Mode:case K::Cd:return true;
    case K::Track:return hit.b>0&&hit.a>=0&&hit.a<5;
    default:return false;
    }
}
// Sequential focus is DOM order, not paint/hit-test z-order. Rank group
// boundaries are also used when a focused node was removed, as with a keyed page.
static int focus_rank(const Hit& h){
    switch(h.kind){
    case K::Deck:return 2-h.b;  // farther deck card is the earlier DOM sibling
    case K::Mode:return 3;
    case K::Track:return 3+h.b;
    case K::Seek:return 7;
    case K::Transport:return 9+h.a;
    case K::Cd:return 11;
    case K::Rail:return 12+h.a;
    case K::Fab:return 16;
    case K::Close:return 17;
    case K::Nav:return 18+h.a;
    case K::Option:case K::Swatch:case K::ScrollBody:return 23;
    case K::Scroll:return 24;
    case K::ModalNo:return 26;
    case K::ModalYes:return 27;
    case K::DropdownItem:return 28+h.a;
    default:return 0;
    }
}
std::vector<Hit> Controller::keyboard_targets(const Layout& l,const UiState& s)const{
    auto v=hits(l,s,true);
    std::erase_if(v,[&](const Hit& h){return !button_focus(h)&&h.kind!=K::Scroll&&h.kind!=K::Seek&&
        !(h.kind==K::ScrollBody&&tab==Tab::Monitor&&l.scroll_max>0);});
    std::stable_sort(v.begin(),v.end(),[](const Hit& a,const Hit& b){return focus_rank(a)<focus_rank(b);});
    return v;
}
bool Controller::same_focus(const Hit& a,const Hit& b){
    // Track buttons retain their DOM identity by relative slot when songs change.
    return a.kind==b.kind&&(a.kind==K::Track?a.b==b.b:a.id==b.id);
}
void Controller::set_focus(Hit h,bool keyboard,FocusStart start){
    if(!same_focus(h,focus)||!keyboard)space_armed_={};
    keyboard_focus_visible_=keyboard&&h.kind!=K::None;
    focus=std::move(h);focus_start_=start;
}
void Controller::set(F field,int v){
    auto& a=spec(field);v=std::clamp(v,a.min,a.max);
    outs_.push_back({A::Set,a.id,a.flag?preview::Value(v!=0):preview::Value(v),field});
}
page_motion::Pose Controller::incoming_page(double at) const {
    return page_motion::incoming(at-page_at,entrance_,menu_speed_);
}
void Controller::tab_to(Tab next,double at,const UiState&){
    if(next==tab)return;
    // Unmount the body-level portal before relocating focus from keyed rows.
    // Its options are after the menu in the Tab order, not part of the row list.
    clear_dropdown();
    // The keyed page unmounts its captured controls. Keep the device button
    // down until its real up arrives, but do not route it to another page.
    if(page_owned(pressed.kind))pressed={};
    if(page_owned(focus.kind))set_focus({},false,FocusStart::BeforeRows);
    prior_rail_scroll_.reset();
    outgoing_clear_.push_back(at+page_motion::exit_duration*motion);
    if(!outgoing_tab_)outgoing_at_=at;
    outgoing_tab_=tab;
    nav_from_=tab;tab=next;page_at=at;entrance_=false;scroll=0;clear_shortcut();
    outs_.push_back({A::TabSelect,"menu.tab",ti(tab)});
}
void Controller::cancel_seek(){
    seek_intent_.reset();
    if(pressed.kind==K::Seek)pressed={};
    if(focus.kind==K::Seek)set_focus({},false);
    seek_focus_visible_=false;
    scrub_track_=-1;
    if(std::exchange(scrub,false))outs_.push_back({A::SeekCancel,"music.seek.cancel"});
}
IslandContentPose Controller::content_pose_at(double at) const {
    using Kind=IslandContentPose::Kind;
    const double age=std::max(0.,at-island_content_since_);
    if(!island_content_flip_){
        const double duration=expanded?220.:200.;
        const float t=ease(static_cast<float>(age/duration),0,0,.58f,1);
        return {Kind::Enter,age,duration,t,6*(1-t),2*(1-t),0};
    }
    const float t=ease(static_cast<float>(age/300),.2f,1.2f,.3f,1);
    const bool down=island_content_flip_>0;
    return {down?Kind::FlipDown:Kind::FlipUp,age,300,std::clamp(t,0.f,1.f),0,0,
        (down?-1.f:1.f)*island_content::start_angle*(1-t)};
}
ImVec2 Controller::ChipTransition::value(double at)const{
    const float t=duration>0?ease(static_cast<float>((at-since)/duration),.2f,1.2f,.4f,1):1;
    return {std::lerp(from.x,to.x,t),std::lerp(from.y,to.y,t)};
}
void Controller::ChipTransition::target(ImVec2 goal,double at,double previous){
    const auto eq=[](ImVec2 a,ImVec2 b){return a.x==b.x&&a.y==b.y;};
    if(eq(to,goal))return;
    const auto current=value(previous);
    const bool reversing=duration>0&&previous<since+duration&&eq(goal,reversing_from);
    shortening=reversing?reversing_factor(ease(static_cast<float>((previous-since)/duration),.2f,1.2f,.4f,1),shortening):1.f;
    reversing_from=to;from=current;to=goal;since=at;duration=160*shortening;
}
void Controller::clear_enemy(){
    enemy_rows_={};enemy_focus_visible_=enemy_data_mounted_=false;
}
void Controller::sync_enemy_buttons(bool valid){
    for(int i=0;i<5;++i)for(int j=0;j<4;++j){
        auto& node=enemy_rows_[i].chips[j];
        const bool held=(down_&&pressed.kind==K::Cd&&pressed.a==i&&pressed.b==j)||keyboard_pressed(enemy_geometry::id(i,j));
        const bool hot=valid&&!held&&hover.kind==K::Cd&&hover.a==i&&hover.b==j;
        node.translate.target(held?ImVec2{1,1}:hot?ImVec2{0,-2}:ImVec2{},sample,previous_sample_);
        node.shadow.target({hot?1.f:0.f,0},sample,previous_sample_);
    }
}
static float cd_fill(const Foe& f,int chip){
    return std::clamp(1-f.cooldown[chip]/static_cast<float>(std::max(1,f.limit[chip])),0.f,1.f);
}
void Controller::sync_enemy_data(const UiState& s){
    for(size_t i=0;i<enemy_rows_.size();++i){
        auto& row=enemy_rows_[i];const auto& f=s.foes[i];
        const float hp=std::clamp(f.hp/100.f,0.f,1.f),opacity=f.respawn>0?.6f:1.f;
        if(!enemy_data_mounted_){row.hp={hp,hp};row.opacity={opacity,opacity};}
        else{
            row.hp.target(hp,sample,500,.4f,0,.2f,1);
            row.opacity.target(opacity,sample,150,.4f,0,.2f,1);
        }
        for(int j=0;j<4;++j){
            auto& chip=row.chips[j];const bool has_bar=f.cooldown[j]!=0;
            const float fill=cd_fill(f,j);
            if(has_bar&&chip.cooldown&&enemy_data_mounted_)chip.fill.target(fill,sample,1000,0,0,1,1);
            else chip.fill={fill,fill};
            chip.cooldown=has_bar;
        }
    }
    enemy_data_mounted_=true;
}
EnemyChipPose Controller::enemy_chip_pose(int row,int chip)const{
    const auto& node=enemy_rows_.at(row).chips.at(chip);
    const auto p=node.translate.value(sample);
    return {p.x,p.y,std::clamp(node.shadow.value(sample).x,0.f,1.f),node.fill.value(sample,0,0,1,1),
        enemy_focus_visible_&&focus.kind==K::Cd&&focus.a==row&&focus.b==chip};
}
EnemyRowPose Controller::enemy_row_pose(int row)const{
    const auto& r=enemy_rows_.at(row);
    return {r.hp.value(sample,.4f,0,.2f,1),r.opacity.value(sample,.4f,0,.2f,1)};
}
void Controller::sync_perf(const Performance& m){
    if(!expanded||island!=Island::Perf){perf_mounted_=false;perf_snapshot_=m;return;}
    if(!perf_mounted_||!perf_snapshot_||m.fps!=perf_snapshot_->fps)perf_fps_at_=sample;
    const auto values=perf_geometry::values(m);
    for(size_t i=0;i<values.size();++i){
        auto& meter=perf_meters_[i];const float desired=values[i]/100.f;
        if(!perf_mounted_)meter={{desired,desired},desired,1};
        else if(meter.width.to!=desired){
            const auto old=meter.width;
            const float value=old.value(sample,.4f,0,.2f,1);
            const bool running=old.duration>0&&sample<old.since+old.duration;
            const bool reversing=running&&meter.reversing_from==desired;
            const float factor=reversing?reversing_factor(ease(float((sample-old.since)/old.duration),.4f,0,.2f,1),meter.shortening):1;
            meter={value==desired?Tween{desired,desired}:Tween{value,desired,sample,500*factor},reversing?old.to:value,factor};
        }
    }
    perf_snapshot_=m;perf_mounted_=true;
}
PerfPose Controller::perf_pose_at(double at)const{
    PerfPose result;
    for(size_t i=0;i<result.fill.size();++i)result.fill[i]=perf_meters_[i].width.value(at,.4f,0,.2f,1);
    if(!perf_mounted_||at>=perf_fps_at_+260)return result; // CSS no forwards fill
    constexpr std::array<float,4> times{0,.3f,.6f,1}, zoom{1,1.35f,.92f,1}, angle{0,-8,3,-4};
    const float age=std::max(0.f,float((at-perf_fps_at_)/260));
    size_t i=1;while(i+1<times.size()&&age>times[i])++i;
    const float progress=ease((age-times[i-1])/(times[i]-times[i-1]));
    result.fps_scale=std::lerp(zoom[i-1],zoom[i],progress);
    result.fps_angle=std::lerp(angle[i-1],angle[i],progress);
    return result;
}
void Controller::island_to(Island next,double at,int direction){
    if(next==island)return;
    if(island==Island::Enemy||next==Island::Enemy)clear_enemy();
    if(island==Island::Perf||next==Island::Perf)perf_mounted_=false;
    island=next;island_content_since_=at;
    // The reference clears songK on an app change, not on expand/collapse.
    song_direction_=0;music_content_mounted_=false;
    // The first keyed child mounts with appIn; the post-commit effect then
    // changes the animation name. Subsequent keyed mounts already have osk.
    if(expanded){
        island_rail_selection_at_=at;
        if(island_content_has_flipped_)island_content_flip_=direction;
        else pending_content_flip_=direction;
        rail_slot.target(ai(next)*island_rail::slot_height,at,320,.3f,1.7f,.5f,1);
        for(int i=0;i<3;++i)island_rail_icon_[i].target(i==ai(next)?1.f:0.f,at,300,.2f,1.8f,.4f,1);
    }
    cancel_seek();
    if(content_hit_kind(pressed.kind))pressed={};
    if(content_hit_kind(focus.kind)||(focus.kind==K::Deck&&focus.a==ai(next)))set_focus({},false);
    wheels_.erase("music.seek");seek_motion_={};
    outs_.push_back({A::AppSelect,"island.app",ai(next)});
}
void Controller::expand(bool on,double at){
    if(on==expanded)return;
    if(island==Island::Enemy)clear_enemy();
    if(island==Island::Perf)perf_mounted_=false;
    if(on&&focus.kind==K::Deck)set_focus({},false);
    expanded=on;island_content_since_=at;
    island_content_flip_=pending_content_flip_=0;
    island_content_has_flipped_=false;
    island_rail_wheel_step_=0;
    if(on){
        island_rail_at_=island_rail_selection_at_=at;
        island_rail_hover_={};island_rail_hover_shortening_={1,1,1};
        for(int i=0;i<3;++i){const float initial=i==ai(island)?1.f:0.f;island_rail_icon_[i]={initial,initial};}
        const float y=ai(island)*island_rail::slot_height;
        rail_slot={y,y};
        wheels_.erase("island.rail.wheel");
    }else{
        // Unmount removes the button. Reopening cannot synthesize a click
        // by delivering an old release to the new instance of the same ID.
        if(rail_hit_kind(pressed.kind))pressed={};
        if(rail_hit_kind(focus.kind))set_focus({},false);
    }
    // useIslandSize snapshots cur.current after the previous spring samples
    // the input tick. Only the geometry effect is deferred; open/actions are not.
    constexpr double resize_ms=360;
    island_width_={std::max(300.f,island_value(island_width_,at)),on?540.f:
        island==Island::Music?compact_music_width_:300.f,at,resize_ms};
    island_height_={std::max(30.f,island_value(island_height_,at)),on?276.f:46.f,at,resize_ms};
    island_effect_pending_=true;
    if(!on){
        cancel_seek();
        if(content_hit_kind(pressed.kind))pressed={};
        if(content_hit_kind(focus.kind))set_focus({},false);
        wheels_.erase("music.seek");seek_motion_={};
    }
    outs_.push_back({A::IslandVisibility,"island.expanded",on});
}
void Controller::menu_phase(Phase next,double at){
    if(next==phase)return;
    const bool had_window=visible(),had_fab=fab_mounted();
    const bool animation_changed=(next==Phase::Closing)!=(phase==Phase::Closing);
    phase=next;
    if(visible()&&!had_window){
        menu_mounted_at_=page_at=at;
        nav_buttons_={};
        close_feedback_={};
        if(outgoing_tab_)outgoing_at_=at;
    }
    if(visible()&&(!had_window||animation_changed))menu_animation_at_=at;
    if(fab_mounted()&&!had_fab){fab_mounted_at_=at;fab_labels_={};}
    if(!visible()&&had_window){
        scroll=0;clear_dropdown();clear_shortcut();
        if(focus.kind==K::Close||focus.kind==K::Nav||focus.kind==K::Header||page_owned(focus.kind))
            set_focus({},false,FocusStart::AfterMenu);
        if(pressed.kind==K::Close||pressed.kind==K::Nav||pressed.kind==K::Header||page_owned(pressed.kind))pressed={};
    }
    if(!fab_mounted()&&had_fab){
        if(focus.kind==K::Fab)set_focus({},false,FocusStart::BeforeMenu);
        if(pressed.kind==K::Fab)pressed={};
    }
    if(visible()!=had_window)outs_.push_back({A::MenuVisibility,"menu.visible",visible()});
}
void Controller::fire(const Hit& hit,const preview::Frame& f,const UiState& s){
    switch(hit.kind){
    case K::Fab:
        if(fab_mounted()){
            entrance_=true;entrance_motion=125.f/s.get(F::Animation);
            phase_at=page_at=f.ms;scroll=0;clear_dropdown();clear_shortcut();
            // The DOM exposes the closing FAB to keyboard but not pointer.
            // Queued callbacks belong to the original click, not this phase.
            phase_timers_.push_back({f.ms+menu_motion::open_timer*100/s.get(F::Animation),Phase::Open});
            menu_phase(Phase::Opening,f.ms);
            set_focus({},false,FocusStart::BeforeMenu);
        }break;
    case K::Close:
        if(phase==Phase::Open){
            phase_timers_.push_back({f.ms+menu_motion::close_timer*motion,Phase::Minimized});
            returning_fab_=true;phase_at=f.ms;
            menu_phase(Phase::Closing,f.ms);clear_dropdown();
        }
        break;
    case K::Nav:tab_to(static_cast<Tab>(hit.a),f.ms,s);break;
    case K::Option: {
        const auto field=static_cast<F>(hit.a);
        if(field==F::Count){
            if(!modal){modal=true;modal_at=f.ms;reset_buttons_={};}
        }
        else if(field==F::Theme){set(field,(s.get(field)+1)%4);toast_.flash(toast_motion::State::Message::ThemeChanged,sample);}
        else if(field==F::Target)toggle_dropdown(!dropdown,f.ms,hit.rect);
        else if(field==F::Shortcut){
            if(shortcut)set(field,(s.get(field)+1)%static_cast<int>(shortcut_motion::presets.size()));
            else shortcut_at_=f.ms;
            shortcut=!shortcut;
        }
        else if(spec(field).flag)set(field,!s.get(field));
        break;
    }
    case K::Swatch:set(F::Color,hit.a);break;
    case K::DropdownItem:if(s.get(F::Target)!=hit.a)set(F::Target,hit.a);toggle_dropdown(false,f.ms);break;
    case K::ModalYes:close_reset_dialog();toast_.flash(toast_motion::State::Message::AllReset,sample);outs_.push_back({A::Reset,"settings.reset"});break;
    case K::ModalNo:case K::Backdrop:close_reset_dialog();break;
    case K::Island:expand(!expanded,f.ms);break;
    case K::Deck: case K::Rail:
        island_to(static_cast<Island>(hit.a),f.ms,hit.kind==K::Deck||hit.a>ai(island)?1:-1);break;
    case K::Track: if(hit.a>=0&&hit.a<5&&s.player.track!=hit.a)outs_.push_back({A::TrackSelect,"music.track",hit.a});break;
    case K::Transport:outs_.push_back({hit.a?A::TrackStep:A::PlayToggle,hit.a?"music.track.step":"music.playing",hit.a?preview::Value(hit.a):preview::Value(!s.player.wants_playback())});break;
    case K::Mode:outs_.push_back({A::CycleMode,"music.mode",(static_cast<int>(s.player.mode)+1)%3});break;
    case K::Cd:outs_.push_back({A::Cooldown,hit.id,hit.b,F::Count,0,hit.a});break;
    default:break;
    }
}

std::vector<UiAction> Controller::update(const preview::Frame& f,const UiState& s){
    previous_sample_=sample;
    sample=f.ms;
    toast_.advance(sample);
    if(std::erase_if(outgoing_clear_,[&](double due){return due<=sample;}))outgoing_tab_.reset();
    // Pointer receipts use the current React layout, and generally the CSS
    // pose from the preceding presentation. The newly installed animation
    // name is the exception: its backwards fill is already hit-testable.
    auto input_content=content_pose_at(previous_sample_);
    if(const int direction=std::exchange(pending_content_flip_,0)){
        island_content_flip_=direction;island_content_has_flipped_=true;island_content_since_=sample;
        input_content=island_content_pose();
    }
    if(std::exchange(island_effect_pending_,false)){
        // The effect starts on the next sampling tick, even at a different FPS.
        island_width_.since=island_height_.since=sample;
    }
    slider_press_=slider_hover_=F::Count;
    prior_rail_scroll_.reset();
    if(f.size.x!=last_size_.x||f.size.y!=last_size_.y)toggle_dropdown(false,sample);
    last_size_=f.size;
    if(!initialized_){panel_anchor={std::round(f.size.x*304/1568),std::round(f.size.y*127/715)};initialized_=true;
        for(size_t i=0;i<springs.size();++i){springs[i].from=springs[i].to=float(s.options[i]);changed[i]=-1e6;}}
    sync_values(s);
    // Both timer callbacks are unconditional React setters. Run due timers
    // in deadline/registration order even when input has reversed the phase.
    while(!phase_timers_.empty()){
        const auto next=std::min_element(phase_timers_.begin(),phase_timers_.end(),
            [](const PhaseTimer& a,const PhaseTimer& b){return a.due<b.due;});
        if(next->due>sample)break;
        menu_phase(next->next,sample);
        phase_timers_.erase(next);
    }
    motion=(100.f/s.get(F::Animation))*(entrance_&&visible()&&phase!=Phase::Closing?1.25f:1.f);
    menu_speed_=motion;
    // The reference receives pointermove before paint and commits the drag pose after it.
    if(drag_commit_){
        const auto [kind,p]=*drag_commit_;
        const bool fab=kind==K::Fab;
        (fab?fab_anchor:panel_anchor)=p;
        outs_.push_back({fab?A::FabMove:A::PanelMove,fab?"menu.fab.position":"menu.panel.position",double(p.x),F::Count,p.y});
        drag_commit_.reset();
    }
    // Publish the preceding continuous event before actions from this batch.
    // Only captured slider motion below needs to see that committed geometry
    // before the adapter has applied the returned UiActions.
    const auto slider_commit=std::exchange(slider_commit_,std::nullopt);
    slider_published_=slider_commit;
    const auto current_value=[&](F field){return slider_commit&&slider_commit->field==field?slider_commit->value:s.get(field);};
    if(slider_commit&&s.get(slider_commit->field)!=slider_commit->value)set(slider_commit->field,slider_commit->value);
    // The rail's continuous input commits before the next discrete input,
    // but cooldown belongs to the original receipt (below), not this tick.
    const int rail_step=std::exchange(island_rail_wheel_step_,0);
    if(expanded&&rail_step){
        island_to(static_cast<Island>((ai(island)+rail_step+3)%3),sample,rail_step);
        input_content=island_content_pose();
    }
    const auto l=layout(f.size,s);
    const auto content=island_content::project(input_content,l.island.w/l.island_scale,l.island.h/l.island_scale);
    // The DOM maps captured seeks from clientX using the projected bounding
    // box, while the actual hit shape uses the inverse of the parent transform.
    const auto seek_rect=l.island_local(content.bounds(l.music_seek));
    const auto catalogue_length=s.tracks.at(s.player.track).seconds;
    const double seek_length=s.player.seek_duration(catalogue_length);
    const double display_length=s.player.display_duration(catalogue_length);
    const bool can_seek=expanded&&island==Island::Music&&seek_rect.w>0&&std::isfinite(seek_length)&&seek_length>0;
    const auto seek_at=[&](float x){return std::clamp((double(x)-seek_rect.x)/seek_rect.w,0.,1.)*seek_length;};
    const float seek_hit_fraction=display_length>0?static_cast<float>(
        std::clamp((scrub?preview_seek:s.player.position)/display_length,0.,1.)):0;
    double seek_position=s.player.position;
    const auto commit_seek=[&](double seconds){
        seek_position=std::clamp(seconds,0.,seek_length);
        outs_.push_back({A::SeekCommit,"music.seek.commit",seek_position});
    };
    if(f.cancel||(!f.hovered&&f.released)||(scrub&&(!can_seek||scrub_track_!=s.player.track)))cancel_seek();
    if(const auto intent=std::exchange(seek_intent_,std::nullopt);can_seek&&intent&&intent->track==s.player.track){
        if(intent->kind==A::SeekPreview&&scrub){
            preview_seek=std::clamp(intent->seconds,0.,seek_length);
            outs_.push_back({A::SeekPreview,"music.seek.preview",preview_seek});
        }else if(intent->kind==A::SeekCommit&&!scrub)commit_seek(intent->seconds);
    }
    const auto move_scroll=[&](float desired,bool continuous){
        const float next=cap(desired,l.scroll_max);
        // ScrollTop moves the rows in this frame. ScrollPane's metrics state
        // (thumb placement and aria-valuenow) commits after this continuous event.
        if(next!=scroll){
            toggle_dropdown(false,sample);
            if(continuous&&!prior_rail_scroll_)prior_rail_scroll_=scroll;
        }
        scroll=next;
    };
    if(f.touch&&f.pan_pixels!=0&&!modal&&!dropdown)move_scroll(scroll-f.pan_pixels/l.panel_scale,true);
    const auto all=hits(l,s);
    const auto deck_before=deck_pose();
    const auto app_before=island;
    const ImVec2 deck_point{(f.pos.x-l.island.x)/l.island_scale,(f.pos.y-l.island.y)/l.island_scale};
    const ImVec2 content_point=content.unmap(deck_point);
    const auto card_hit=[&](const IslandDeckPose& card){
        return island_deck::contains(deck_point,l.island.w/l.island_scale,card.transform);
    };
    // A clipped-out page must not own pointer down, release, or wheel events.
    const auto page_sample=std::max(page_at,previous_sample_);
    const auto reveal=panel::reveal(entrance_,page_sample-page_at,menu_speed_);
    const auto panel_to_screen=nav_motion::compose({l.panel_scale,0,0,l.panel_scale,l.panel.x,l.panel.y},
        nav_motion::around(590,295,menu_sheet_at(l,previous_sample_).transform));
    const auto page_to_screen=nav_motion::compose(panel_to_screen,incoming_page(page_sample).transform);
    const auto panel_point=nav_motion::inverse(panel_to_screen,f.pos);
    const auto page_point=nav_motion::inverse(page_to_screen,f.pos);
    const auto pointer_area=nav_motion::pixel(f.pos,1);
    const bool pane_hit=panel::contains(panel::outline,panel_point)&&reveal.includes(panel_point);
    const auto row_transform=[&](size_t i){return page_motion::row(l.rows[i],page_sample-page_at,page_motion::source_row_index(tab,i),entrance_,menu_speed_);};
    const auto project_rect=[](nav_motion::Affine map,Rect r){
        auto corners=nav_motion::Footprint{{{r.x,r.y},{r.x+r.w,r.y},{r.x+r.w,r.y+r.h},{r.x,r.y+r.h}}};
        for(auto& p:corners)p=nav_motion::apply(map,p);
        float x0=corners[0].x,x1=x0,y0=corners[0].y,y1=y0;
        for(auto p:corners){x0=std::min(x0,p.x);x1=std::max(x1,p.x);y0=std::min(y0,p.y);y1=std::max(y1,p.y);}
        return Rect{x0,y0,x1-x0,y1-y0};
    };
    const auto target_trigger=[&](Hit hit){
        if(hit.kind==K::Option&&hit.a==static_cast<int>(F::Target)){
            const auto r=dropdown_motion::trigger(l.rows.at(hit.b));
            const auto row=nav_motion::compose(page_to_screen,row_transform(hit.b).transform);
            hit.rect=project_rect(row,r.move(0,dropdown_hover(0,previous_sample_).y));
        }
        return hit;
    };
    const Rect rail_bounds=project_rect(page_to_screen,l.rail);
    const float rail_pixels_per_unit=rail_bounds.h/l.rail.h;
    hover={};
    const auto rail_pose=island_rail_pose();
    const auto rail_point=island_rail::to_local(l,rail_pose,f.pos);
    const auto rail_button_at=[&](const IslandRailPose& pose){
        // Later sibling buttons paint on top during their small hover overlaps.
        for(int i=2;i>=0;--i)if(island_rail::button_rect(i,pose.buttons[i]).has(rail_point))return i;
        return -1;
    };
    const int rail_button=f.hovered&&expanded?rail_button_at(rail_pose):-1;
    bool music_content_hit=true;
    if(expanded&&island==Island::Music){
        const auto vertices=island_geometry::music_clip(l.island.w/l.island_scale,l.island.h/l.island_scale);
        music_content_hit=panel::contains(vertices,deck_point);
    }
    // Visible Perf children may extend past the early spring shell. CSS hit
    // tests the installed DOM/animation, not a padded approximation.
    bool perf_overflow=false;
    if(f.hovered&&island==Island::Perf&&!l.island.has(f.pos)){
        const float w=l.island.w/l.island_scale,h=l.island.h/l.island_scale;
        const auto g=perf_geometry::layout(w,h,perf_snapshot_.value_or(s.island_monitor),expanded);
        perf_overflow=perf_geometry::overflow_hit(w,h,expanded,g,perf_pose_at(previous_sample_),content_point);
    }
    const int nav_choice=f.hovered&&visible()&&!modal&&!dropdown
        ?nav_at(l,f.pos,previous_sample_):-1;
    const K modal_choice=f.hovered&&modal?reset_dialog::hit(
        reset_dialog::plane(l.dialog,previous_sample_-modal_at,menu_speed_).transform,
        {reset_button_pose(0,previous_sample_),reset_button_pose(1,previous_sample_)},f.pos,pointer_area):K::None;
    if(f.hovered)for(auto hit:all){
        if(shell.hidden&&(rail_hit_kind(hit.kind)||content_hit_kind(hit.kind)||hit.kind==K::Island||hit.kind==K::Deck))continue;
        if(hit.kind==K::DropdownItem){
            const auto pose=dropdown_pose(hit.a,previous_sample_);
            // Backwards fill moves an item before it becomes visible. Do not
            // reject opacity=0; CSS alpha never gates this button's hitbox.
            if(nav_motion::intersects(hit.rect,nav_motion::inverse(pose.transform,pointer_area))){hover=std::move(hit);break;}
            continue;
        }
        if(reset_dialog::hit_kind(hit.kind)){
            if(hit.kind==modal_choice){hover=std::move(hit);break;}
            continue;
        }
        if(hit.kind==K::Nav){if(hit.a==nav_choice){hover=std::move(hit);break;}continue;}
        if(hit.kind==K::Close||hit.kind==K::Header){
            const auto footprint=nav_motion::inverse(panel_to_screen,pointer_area);
            bool inside=false;
            if(hit.kind==K::Close){
                const auto close=menu_motion::close_button(menu_mount_age(previous_sample_),menu_speed_);
                if(close.opacity>0)inside=nav_motion::intersects(menu_motion::close_box,nav_motion::inverse(close.transform,footprint));
            }else inside=nav_motion::intersects({-10,-24,430,110},footprint);
            if(inside){hover=std::move(hit);break;}
            continue;
        }
        if(!pane_hit&&pane_hit_kind(hit.kind))continue;
        if(!music_content_hit&&content_hit_kind(hit.kind))continue;
        if(rail_hit_kind(hit.kind)){
            if(hit.kind==K::Rail?hit.a==rail_button:island_rail::surface_contains(rail_point)){
                hover=std::move(hit);break;
            }
            continue;
        }
        if(hit.kind==K::Deck){
            if(card_hit(deck_before[hit.b])){hover=std::move(hit);break;}
            continue;
        }
        auto pos=content_hit_kind(hit.kind)?ImVec2{l.island.x+content_point.x*l.island_scale,l.island.y+content_point.y*l.island_scale}:f.pos;
        if(hit.kind==K::Mode){
            const auto pose=mode_feedback(previous_sample_);
            const float cx=l.music_mode.x+l.music_mode.w*.5f,cy=l.music_mode.y+l.music_mode.h*.5f;
            auto area=pointer_area;
            for(auto& pt:area){
                pt=content.unmap({(pt.x-l.island.x)/l.island_scale,(pt.y-l.island.y)/l.island_scale});
                pt={cx+(pt.x-cx)/mode_scale(),cy+(pt.y-cy-pose.y)/mode_scale()};
            }
            if(nav_motion::intersects(l.music_mode,area)){hover=std::move(hit);break;}
            continue;
        }
        if(hit.kind==K::Track&&hit.b!=0){
            if(!l.island_local(l.music_directory).has(pos))continue;
            pos.y-=directory_slot(hit.b-1,s.player.track,previous_sample_).translate_y*l.island_scale;
            const float center_y=hit.rect.y+hit.rect.h*.5f;
            pos.x+=(pos.y-center_y)*.363970234f;
        }
        if(pane_hit_kind(hit.kind)){
            bool within=false;
            if(hit.kind==K::Scroll)
                within=nav_motion::intersects(l.rail,nav_motion::inverse(page_to_screen,pointer_area));
            else if(hit.kind==K::ScrollBody)within=l.row_clip.has(page_point);
            else if(l.row_clip.has(page_point)){
                const auto row=row_transform(hit.b);
                const auto point=nav_motion::inverse(row.transform,page_point);
                if(panel::contains(row.clip,point)){
                    const auto unposed=l.local({point.x,point.y,1,1});
                    if(hit.kind==K::Option&&hit.a==static_cast<int>(F::Target)){
                        const auto r=dropdown_motion::trigger(l.rows.at(hit.b)).move(0,dropdown_hover(0,previous_sample_).y);
                        within=nav_motion::intersects(r,nav_motion::inverse(nav_motion::compose(page_to_screen,row.transform),pointer_area));
                    }else if(hit.kind==K::Option&&hit.a==static_cast<int>(F::Shortcut)){
                        const auto r=shortcut_motion::button(l.rows.at(hit.b)).move(0,shortcut_hover(previous_sample_).y);
                        within=nav_motion::intersects(r,nav_motion::inverse(nav_motion::compose(page_to_screen,row.transform),pointer_area));
                    }else within=hit.kind==K::Slider?slider_geometry::hits(hit.rect,{unposed.x,unposed.y}):hit.rect.has({unposed.x,unposed.y});
                }
            }
            if(within){hover=std::move(hit);break;}
            continue;
        }
        const bool includes=hit.kind==K::Seek
            ? seek_geometry::hits(l.music_seek,seek_motion_.pose(previous_sample_),seek_hit_fraction,content_point)
            : (hit.kind==K::Island&&perf_overflow)||hit.rect.has(pos);
        if(includes){hover=std::move(hit);break;}
    }
    if(f.hovered&&!f.cancel&&pane_hit&&!modal&&!dropdown&&pane_hit_kind(hover.kind)){
        // CSS hover belongs to the whole slider (including tag and gap), not
        // just the pointer-capturing track. It never alters the hit list.
        const auto list=rows(tab);
        for(size_t i=0;i<list.size();++i)if(list[i].style==S::Slider){
            const auto track=slider_track(l.rows[i]); const auto tag=slider_tag(track);
            const Rect wrapper{track.x,track.y,tag.x+tag.w-track.x,track.h};
            const auto row=row_transform(i);
            const auto point=nav_motion::inverse(row.transform,page_point);
            if((l.row_clip.has(page_point)&&wrapper.has(point)&&panel::contains(row.clip,point))
                || (hover.kind==K::Slider&&hover.a==static_cast<int>(list[i].field)))
                slider_hover_=list[i].field;
        }
    }
    if(f.cancel){
        jelly.release(sample);
        if(pressed.kind==K::Scroll)rail_release=sample;
        pressed={};down_=false;set_focus({},false);
    }
    if(f.pressed&&!f.cancel){
        space_armed_={};
        down_=true;pressed=hover;
        if(f.touch&&!expanded&&pressed.kind==K::Island)jelly.press(sample);
        // The scrollbar's pointer handler prevents the browser's default
        // focus change. A thumb drag is not a keyboard focus action.
        if(hover.kind!=K::Scroll){
            enemy_focus_visible_=false;seek_focus_visible_=false;
            if(button_focus(hover)||hover.kind==K::Seek||(hover.kind==K::ScrollBody&&tab==Tab::Monitor))set_focus(hover,false);
            else set_focus({},false,pane_hit_kind(hover.kind)?FocusStart::BeforeRows:
                hover.kind==K::None?FocusStart::Background:FocusStart::Document);
        }
        pointer_moved_=false;drag_start_=f.pos;
        // The demo starts from the visible, clamped menu anchor, so a grab
        // at a viewport edge does not have to travel past the hidden anchor.
        if(demo_layout()&&pressed.kind==K::Header)drag_anchor_={l.panel.x,l.panel.y};
        else drag_anchor_=pressed.kind==K::Fab?fab_anchor:panel_anchor;
        if(pressed.kind==K::DropdownBackdrop){toggle_dropdown(false,sample);pressed={};}
        if(pressed.kind==K::Scroll){
            const float y=f.pos.y-rail_bounds.y;
            const float thumb_y=(l.scroll_max>0?l.scroll/l.scroll_max*l.travel:0)*rail_pixels_per_unit;
            const float thumb_h=l.thumb*rail_pixels_per_unit;
            scroll_offset_px_=y>=thumb_y&&y<=thumb_y+thumb_h?y-thumb_y:thumb_h*.5f;
        }
        if(pressed.kind==K::Seek&&can_seek){
            scrub=true;scrub_track_=s.player.track;preview_seek=seek_at(f.pos.x);
            outs_.push_back({A::SeekBegin,"music.seek.begin",preview_seek});
        }
    }
    if(down_&&(f.held||f.released)&&f.hovered&&!f.cancel){
        const float dx=f.pos.x-drag_start_.x,dy=f.pos.y-drag_start_.y;
        const auto kind=pressed.kind;
        const float density=f.touch?std::max(.1f,f.density):1.f;
        if(f.touch&&kind==K::Island){
            if(f.moved){
                if(std::hypot(dx,dy)>10*density)pointer_moved_=true;
                jelly.move(sample,dx/density,dy/density,dx,l.island_scale,l.island.w/l.island_scale);
            }
            if(f.released&&!expanded&&f.contact_ms>=350)pointer_moved_=true;
        }else if((kind!=K::Island||f.moved)&&std::hypot(dx,dy)>=(kind==K::Fab||kind==K::Header?8.f:10.f))pointer_moved_=true;
        if(f.held&&pointer_moved_&&(kind==K::Fab||kind==K::Header)){
            const ImVec2 p{drag_anchor_.x+dx,drag_anchor_.y+dy};
            const auto prior=kind==K::Fab?fab_anchor:panel_anchor;
            const auto next=kind==K::Fab?fab_position(p,f.size,l.fab.w)
                :panel_position(p,f.size,l.panel_scale,demo_layout()?0.f:
                    panel_top(compact_island_scale(f.size,s.get(F::IslandScale)),visible()));
            if(next.x!=prior.x||next.y!=prior.y)drag_commit_=DragCommit{kind,next};
        }
        if(kind==K::Slider&&f.held&&!f.released&&(f.pressed||f.moved)){
            const auto field=static_cast<F>(pressed.a);const auto& v=spec(field);
            const auto list=rows(tab);
            for(size_t i=0;i<list.size();++i)if(list[i].field==field){
                // Overflow clips the press hit, not captured pointermove or
                // the full getBoundingClientRect used for the value mapping.
                const auto row=row_transform(i);
                const auto local=slider_track(l.rows[i]);
                auto r=project_rect(nav_motion::compose(page_to_screen,row.transform),local);
                if(!f.pressed&&slider_commit&&(slider_commit->field==F::Scale||slider_commit->field==F::IslandScale)){
                    // Consecutive moves on a self-resizing slider measure the
                    // previous move's committed bounds, not the press bounds.
                    const auto committed=layout_options(f.size,current_value(F::FabScale),current_value(F::Scale),
                        current_value(F::IslandScale),s.tracks.at(s.player.track).title);
                    r=committed.local(slider_track(committed.rows[i]));
                }
                const auto val=static_cast<int>(std::lround(v.min+cap((f.pos.x-r.x)/r.w,1)*(v.max-v.min)));
                if(current_value(field)!=val){
                    if(f.pressed){slider_press_=field;set(field,val);}
                    else slider_commit_=SliderCommit{field,val,sample};
                }
                break;
            }
        }
        if(kind==K::Scroll && l.travel>0 && rail_pixels_per_unit>0 && (f.pressed||f.moved||f.released)){
            const float ratio=cap((f.pos.y-rail_bounds.y-scroll_offset_px_)/(rail_pixels_per_unit*l.travel),1);
            move_scroll(std::round(ratio*l.scroll_max),!f.pressed&&!f.released);
        }
        if(kind==K::Seek&&scrub){
            if(f.released){
                // The release coordinate wins over the last captured move.
                commit_seek(seek_at(f.pos.x));scrub=false;scrub_track_=-1;
            }else if(f.moved&&!f.pressed){
                seek_intent_=SeekIntent{A::SeekPreview,seek_at(f.pos.x),s.player.track};
            }
        }
        if(f.released){
            if(kind==K::Scroll)rail_release=sample;
            jelly.release(sample);
            const bool horizontal=std::abs(dx)>40*density && std::abs(dx)>std::abs(dy)*1.2f;
            if(kind==K::Island && horizontal)island_to(static_cast<Island>((ai(island)+(dx>0?1:2))%3),sample,dx>0?1:-1);
            else if(kind==K::Track && pointer_moved_ && std::abs(dx)>8){const int next=s.player.track+(dx<0?1:-1);if(next>=0&&next<5)outs_.push_back({A::TrackSelect,"music.track",next});}
            else if(kind==K::Cd&&pressed.id!=hover.id&&(hover.kind==K::Island||hover.kind==K::Cd)){
                // Native HTML click targets the chips' nearest common
                // ancestor. A row or island descendant is not data-ctl.
                expand(false,sample);
            }else if(modal&&reset_dialog::backdrop_click(kind,hover.kind)){
                // Browser click bubbles from the endpoints' nearest common
                // ancestor. A press/release split by the backdrop boundary
                // bubbles to the flex overlay, not to either button.
                close_reset_dialog();
            }else if((pressed.id==hover.id||kind==K::Fab||kind==K::Island)&&!((kind==K::Fab||kind==K::Island||kind==K::Track)&&pointer_moved_))fire(target_trigger(pressed),f,s);
            pressed={};down_=false;
        }
    } else if(f.released){pressed={};down_=false;}
    if(expanded){
        int hot=hover.kind==K::Rail?hover.a:-1;
        // Mouseup is dispatched against the held pose. The post-event visual
        // hover can return to the unpressed button even when no click fired.
        if(f.released&&(hover.kind==K::None||rail_hit_kind(hover.kind))&&f.hovered)
            hot=rail_button_at(island_rail_pose());
        if(down_&&pressed.kind==K::Rail&&pressed.a==hot)hot=-1;
        sync_island_rail_hover(f.cancel?-1:hot);
    }
    if(!f.touch&&!f.control&&!f.super&&(f.wheel_x||f.wheel_y)){
        const float raw=-120*(std::abs(f.wheel_x)>std::abs(f.wheel_y)?f.wheel_x:f.wheel_y);
        const auto inside_nav=phase==Phase::Open&&!modal&&!dropdown&&!island_hit_kind(hover.kind)&&
            (hover.kind==K::Nav||Rect{0,120,320,392}.has(menu_local_at(l,f.pos,previous_sample_)));
        const int dir=raw>0?1:-1;
        const auto target=hover.kind==K::Option?static_cast<F>(hover.a):F::Count;
        const auto kind=hover.kind;
        const bool compact=kind==K::Island&&!expanded;
        const bool over_rail=rail_hit_kind(kind);
        const bool specialized=inside_nav||kind==K::Slider||target==F::Target||compact||over_rail||kind==K::Track||kind==K::Seek;
        const auto step=[&](std::string id,double cooldown){
            auto& wheel=wheels_[id];
            if(sample-wheel.at>180||raw*wheel.sum<0)wheel.sum=0;
            wheel.at=sample;
            if(sample-wheel.step<cooldown){wheel.sum=0;return false;}
            wheel.sum+=raw;
            if(std::abs(wheel.sum)<40)return false;
            wheel.sum=0;wheel.step=sample;return true;
        };
        if(!specialized&&!modal&&!dropdown&&pane_hit_kind(kind))move_scroll(scroll-120*f.wheel_y,true);
        if(specialized){
            const std::string id=inside_nav?"menu.nav.wheel":kind==K::Track?"music.directory.wheel":over_rail?"island.rail.wheel":hover.id;
            const int cooldown=inside_nav||compact||kind==K::Track?360:over_rail?320:kind==K::Seek?100:kind==K::Slider?80:220;
            if(step(id,cooldown)){
            if(inside_nav)tab_to(static_cast<Tab>(std::clamp(ti(tab)+dir,0,3)),sample,s);
            else if(hover.kind==K::Slider){
                if(pressed.kind!=K::Slider||pressed.a!=hover.a){
                    const auto field=static_cast<F>(hover.a);const auto& a=spec(field);
                    const int value=current_value(field);
                    const int next=std::clamp(value-dir*(f.shift?1:std::max(1,int(std::lround((a.max-a.min)/100.f)))),a.min,a.max);
                    if(value!=next)slider_commit_=SliderCommit{field,next,sample};
                }
            }
            else if(target==F::Target)set(F::Target,s.get(F::Target)+dir);
            else if(hover.kind==K::Track){const int next=s.player.track+dir;if(next>=0&&next<5)outs_.push_back({A::TrackSelect,"music.track",next});}
            else if(kind==K::Seek&&can_seek&&!scrub)
                seek_intent_=SeekIntent{A::SeekCommit,seek_position-dir*(f.shift?1.:5.),s.player.track};
            else if(compact&&island==Island::Music)outs_.push_back({A::TrackStep,"music.track.step",dir});
            else if(over_rail)island_rail_wheel_step_=dir;
            else if(compact)island_to(static_cast<Island>((ai(island)+dir+3)%3),sample,dir);
            }
        }
    }
    if(f.key(ImGuiKey_Escape)&&expanded)expand(false,sample);
    int hot_card=!f.cancel&&hover.kind==K::Deck?hover.a:-1;
    if(island!=app_before&&!expanded){
        // Re-evaluate hover when the selected button is replaced in place.
        // The retained button has not moved yet; the new one mounts at identity.
        hot_card=-1;
        if(f.hovered&&!f.cancel&&!l.island.has(f.pos))for(const auto& card:deck_pose()){
            if(deck_[card.app].slot&&card_hit(card)){hot_card=card.app;break;}
        }
    }
    sync_deck(hot_card);
    if(!modal&&visible()&&phase!=Phase::Closing&&!f.control&&!f.super&&!f.alt){
        if(f.key(ImGuiKey_Q))tab_to(static_cast<Tab>((ti(tab)+3)%4),sample,s);
        if(f.key(ImGuiKey_E))tab_to(static_cast<Tab>((ti(tab)+1)%4),sample,s);
    }
    const bool keyboard=!f.touch&&!f.cancel&&!f.control&&!f.super&&!f.alt;
    const bool tab_key=keyboard&&f.key(ImGuiKey_Tab);
    const bool space_up=f.key_released(ImGuiKey_Space);
    if(tab_key||(keyboard&&(f.key(ImGuiKey_Enter)||f.key(ImGuiKey_Space)||space_up))){
        const auto kl=layout(f.size,s);
        const auto targets=keyboard_targets(kl,s);
        const auto current=std::find_if(targets.begin(),targets.end(),[&](const Hit& h){return same_focus(h,focus);});
        if(tab_key&&f.shift&&current==targets.end()&&focus_start_==FocusStart::Background){
            // A click on the page background starts before the managed
            // controls. Reverse Tab can leave the preview; it must not arm
            // an unrelated last control or synthesize browser chrome.
            set_focus({},false,FocusStart::Background);
        }else if(tab_key&&!targets.empty()){
            const int boundary=focus_start_==FocusStart::BeforeMenu?17:focus_start_==FocusStart::BeforeRows?23:
                focus_start_==FocusStart::AfterMenu?25:f.shift?100:0;
            const auto insertion=std::lower_bound(targets.begin(),targets.end(),boundary,
                [](const Hit& h,int rank){return focus_rank(h)<rank;});
            const auto next=f.shift?(current==targets.end()?insertion:current):
                (current==targets.end()?insertion:current+1);
            set_focus(f.shift?(next==targets.begin()?targets.back():*(next-1)):
                (next==targets.end()?targets.front():*next),true);
            if(focus.kind==K::Option||focus.kind==K::Swatch){
                const auto clip=kl.local(kl.row_clip);
                if(focus.rect.y<clip.y||focus.rect.y+focus.rect.h>clip.y+clip.h){
                    // DOM focusing an out-of-view button centers it if possible.
                    // ScrollTop is committed now; ScrollPane's onScroll publishes next frame.
                    const float off=(focus.rect.y+focus.rect.h*.5f-clip.y-clip.h*.5f)/kl.panel_scale;
                    const float desired=cap(std::round(kl.scroll+off),kl.scroll_max);
                    if(desired!=kl.scroll){toggle_dropdown(false,sample);prior_rail_scroll_=kl.rail_scroll;scroll=desired;}
                }
            }
        }else if(current!=targets.end()&&button_focus(*current)){
            const Hit target=*current;
            if(f.key(ImGuiKey_Space))space_armed_=target;
            if(f.key(ImGuiKey_Enter)||(space_up&&same_focus(space_armed_,target)))fire(target_trigger(target),f,s);
        }
    }
    if(space_up||f.cancel)space_armed_={};
    if(keyboard&&!f.keys.empty()&&focus.kind!=K::None)keyboard_focus_visible_=true;
    if(expanded&&island==Island::Enemy){
        enemy_focus_visible_=focus.kind==K::Cd&&keyboard_focus_visible_;
        sync_enemy_buttons(f.hovered&&!f.cancel);
    }
    if(keyboard&&focus.kind==K::Scroll){
        const float scroll_before=scroll;
        if(f.key(ImGuiKey_Home))scroll=0;
        if(f.key(ImGuiKey_End))scroll=l.scroll_max;
        if(f.key(ImGuiKey_DownArrow))scroll=cap(scroll+32,l.scroll_max);
        if(f.key(ImGuiKey_UpArrow))scroll=cap(scroll-32,l.scroll_max);
        if(f.key(ImGuiKey_PageDown))scroll=cap(scroll+l.row_clip.h*.9f,l.scroll_max);
        if(f.key(ImGuiKey_PageUp))scroll=cap(scroll-l.row_clip.h*.9f,l.scroll_max);
        if(scroll!=scroll_before)toggle_dropdown(false,sample);
    }
    if(keyboard&&focus.kind==K::Seek&&can_seek&&expanded&&island==Island::Music){
        double t=seek_position;
        if(f.key(ImGuiKey_Home))t=0;
        if(f.key(ImGuiKey_End))t=seek_length;
        if(f.key(ImGuiKey_LeftArrow))t-=5;
        if(f.key(ImGuiKey_RightArrow))t+=5;
        if(t!=seek_position)commit_seek(t);
    }
    if(focus.kind!=K::Seek)seek_focus_visible_=false;
    else if(!f.keys.empty()&&!f.control&&!f.super&&!f.alt)seek_focus_visible_=true;
    if(expanded&&island==Island::Music)
        seek_motion_.sync(sample,previous_sample_,scrub,!f.cancel&&(scrub||hover.kind==K::Seek),seek_focus_visible_);
    sync_nav_buttons(f,s,l);
    sync_reset_buttons(f,s,l);
    sync_control_buttons(f,s);
    if(expanded&&island==Island::Music){
        const bool hot=!f.cancel&&f.hovered&&hover.kind==K::Mode;
        // CSS :active belongs to the original press target until release,
        // even while it is no longer under the pointer. Click still requires up inside.
        mode_held_=!f.cancel&&(keyboard_pressed("music.mode")||(down_&&pressed.kind==K::Mode));
        if(mode_held_){
            mode_feedback_.translate.target({2},sample,previous_sample_);
            mode_feedback_.shadow.target({},sample,previous_sample_);
        }else sync_desktop_hit(mode_feedback_,hot,nav_motion::themes[s.get(F::Theme)]);
        for(int i : {0,2}){
            const bool hot_slot=!f.cancel&&hover.kind==K::Track&&hover.b==i+1&&hover.a>=0&&hover.a<5;
            directory_hover_[i].sync(hot_slot,sample,previous_sample_);
        }
    }else{mode_feedback_={};mode_held_=false;directory_hover_={};}
    if(fab_mounted())fab_labels_.sync(false,!f.cancel&&down_&&pressed.kind==K::Fab,sample,previous_sample_);
    if(visible())close_feedback_.sync(f.hovered&&!f.cancel&&hover.kind==K::Close,
        !f.cancel&&((down_&&pressed.kind==K::Close)||space_armed_.kind==K::Close),sample,previous_sample_);
    menu_speed_=(entrance_&&visible()&&phase!=Phase::Closing?125.f:100.f)/s.get(F::Animation);
    return std::exchange(outs_,{});
}
void Controller::sync(const UiState& s,float compact_lyric_advance){
    menu_speed_=(entrance_&&visible()&&phase!=Phase::Closing?125.f:100.f)/s.get(F::Animation);
    sync_values(s);
    if(expanded&&island==Island::Enemy)sync_enemy_data(s);
    sync_perf(s.island_monitor);
    // offsetWidth is the untransformed 14px inline measure, rounded to CSS px.
    compact_music_width_=std::max(300.f,std::round(compact_lyric_advance)+144);
    const float width=expanded?540.f:island==Island::Music?compact_music_width_:300.f;
    if(width!=island_width_.to){
        const float shown=std::max(300.f,island_value(island_width_,sample));
        island_width_={shown,width,sample,360};
        // The target came from a layout measurement, after the current pose.
        // Do not restart the independent height animation on a lyric change.
    }
    const auto i=s.player.track;
    const bool music=island==Island::Music;
    const bool remount=music&&(!music_content_mounted_||music_content_expanded_!=expanded);
    const bool new_track=i!=directory_track_;
    if(remount&&song_direction_)song_since_=sample;
    if(music&&s.player.playing){
        if(remount||!header_playing_)eq_play_since_=sample;
        if(remount||!header_playing_||new_track)cover_play_since_=sample;
    }
    music_content_mounted_=music;music_content_expanded_=expanded;
    header_playing_=music&&s.player.playing;
    if(new_track){
        if(directory_track_>=0){
            song_direction_=s.track_direction==0?(i>directory_track_?1:-1):(s.track_direction>0?1:-1);
            song_since_=sample;
            // Classes with no blur/translate cannot carry a hover transition
            // into an empty slot or the active tile.
            for(int j : {0,2})if(i+j-1<0||i+j-1>=5)directory_hover_[j]={};
        }
        directory_track_=i;
    }
    if(expanded&&island==Island::Music){
        const int mode=static_cast<int>(s.player.mode);
        if(mode_key_!=mode){mode_key_=mode;mode_since_=sample;}
        lyrics_motion_.sync(sample,previous_sample_,i,s.lyrics.at(i),scrub?preview_seek:s.player.position,s.player.display_duration(s.tracks.at(i).seconds));
    }else{lyrics_motion_={};mode_key_=-1;}
    if(!expanded&&island==Island::Music)
        compact_lyrics_.sync(sample,i,lyric_at(s.lyrics.at(i),s.player.position));
    else compact_lyrics_={};
    if(sliders_visible_!=visible()||slider_page_!=page_at){
        slider_motion_={};slider_page_=page_at;sliders_visible_=visible();
        if(sample==page_at&&phase!=Phase::Opening)slider_hover_=F::Count;
    }
    if(!visible())return;
    for(const auto& row:rows(tab))if(row.style==S::Slider){
        const auto field=row.field;
        const auto received=slider_published_&&slider_published_->field==field
            ?std::optional<double>{slider_published_->received}:std::nullopt;
        slider_motion_[fi(field)].sync(sample,previous_sample_,s.get(field),pressed.kind==K::Slider&&pressed.a==static_cast<int>(field),
                                      slider_hover_==field,slider_press_==field,received);
    }
}
void Controller::sync_values(const UiState& s){
    for(size_t i=0;i<springs.size();++i){
        auto& a=springs[i];const float next=static_cast<float>(s.options[i]);
        if(a.to!=next){changed[i]=sample;
            a.target(next,sample,fields[i].flag?220:200,.5f,1.8f,.5f,1);}
    }
}
preview::Fields Controller::observe(const UiState& s) const {
    const auto l=layout(last_size_,s);
    const auto coord=[](float n){return std::round(double(n)*100.)/100.;};
    const bool fab=fab_mounted();
    preview::Fields out{{"menu.visible",visible()},{"menu.fab.visible",fab},
                        {"settings.theme",s.get(F::Theme)},{"reset.open",modal},
                        {"island.expanded",expanded},{"island.app",ai(island)}};
    if(fab){out["menu.fab.x"]=coord(fab_anchor.x);out["menu.fab.y"]=coord(fab_anchor.y);}
    if(visible()){
        out["menu.panel.x"]=coord(l.panel.x);out["menu.panel.y"]=coord(l.panel.y);
        out["menu.tab"]=ti(tab);out["menu.scroll"]=static_cast<int>(std::lround(l.rail_scroll));
        if(tab==Tab::Control){out["control.target.open"]=dropdown;out["control.shortcut.armed"]=shortcut;}
        for(const auto& r:rows(tab))if(r.field!=F::Count&&(r.field!=F::Shortcut||!shortcut)){
            const auto& d=spec(r.field);out[d.id]=d.flag?preview::Value(s.get(r.field)!=0):preview::Value(s.get(r.field));
        }
    }
    if(island==Island::Music){
        out["music.track"]=s.player.track;
        if(expanded){out["music.mode"]=static_cast<int>(s.player.mode);out["music.playing"]=s.player.playing;
            out["music.position_s"]=static_cast<int>(std::floor(scrub?preview_seek:s.player.position));}
    }
    return out;
}
}
