#include "persona.hpp"
#include "nav_motion.hpp"
#include "page_motion.hpp"
#include "menu_motion.hpp"
#include "reset_dialog.hpp"
#include "dropdown_motion.hpp"
#include "shortcut_motion.hpp"
#include "toast_motion.hpp"
#include "panel_geometry.hpp"
#include "slider_geometry.hpp"
#include "island_content_geometry.hpp"
#include "enemy_geometry.hpp"
#include "perf_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace persona;
void check(bool b,const char* label){if(!b)throw std::runtime_error(label);}
void check_touch_fab_labels(){
    const auto state=UiState::defaults();Controller c;preview::Frame f;f.size={1568,715};
    f.pos={95,196};f.moved=true;
    auto at=[&](double ms){f.ms=ms;c.update(f,state);};
    at(0);at(500);check(c.fab_label_pose().scale==1,"touch has no idle hover");
    f.pressed=f.held=true;at(520);f.pressed=false;at(740);
    check(c.fab_label_pose().scale==.92f&&c.fab_label_pose().translate==2,"touch press settles");
    f.held=false;f.cancel=true;at(750);f.cancel=false;at(980);
    check(!c.visible()&&c.fab_label_pose().scale==1,"cancel restores idle without opening");
    f.pressed=f.held=true;at(1010);f.pressed=f.held=false;f.released=true;at(1030);
    check(c.visible(),"touch release opens menu");
}
void check_mobile_shell(){
    MobileShell m;const ImVec2 p{30,30},size{1080,2376};
    m.begin(HitKind::Island,p,2,100,false);check(m.progress(749)<1&&m.progress(750)==1,"650ms island hold deadline");
    m.moved({48,30});m.moved(p);check(m.progress(900)==0,"drag then return cannot hide");
    m.begin(HitKind::Fab,p,2,0,false);check(m.candidate==HitKind::None,"hide-only build has no FAB hold");
    m.begin(HitKind::Fab,p,2,0,true);check(m.progress(650)==1,"quit build stationary hold");
    m.moved({38,30});check(!m.progress(660),"FAB drag wins");
    for(auto k:{HitKind::Transport,HitKind::Seek,HitKind::Slider,HitKind::Header}){m.begin(k,p,2,0,true);check(!m.progress(800),"controls never count as shell hold");}
    m.prompt(true,0);auto b=m.choice(m.box(size),2);ImVec2 yes{b.x+b.w/2,b.y+b.h/2};check(!m.pick(size,yes,0)&&m.pick(size,yes,220)==2,"confirm hitbox after entry only");
    m.prompt(false,230);check(!m.pick(size,yes,240)&&m.sheet.value(420)==0,"closing sheet not actionable");
    Controller c;auto s=UiState::defaults();preview::Frame f;f.size={1568,715};f.pos={710,38};
    auto tick=[&](double t,bool press=false,bool release=false){f.ms=t;f.pressed=f.held=press;f.released=release;c.update(f,s);};
    tick(0);tick(100,true);tick(130,false,true);check(c.expanded,"setup expanded island");
    c.dismiss_outside_tap(220);c.shell.show(false,220);tick(450,true);tick(470,false,true);
    check(!c.expanded&&c.shell.hidden&&c.shell.visibility.value(470)==0,"hidden island is inert");
    c.wake_capsule(500);tick(520);auto l=c.layout(f.size,s);check(!c.shell.hidden&&!c.expanded&&std::abs(l.island.h/l.island_scale-46)<.001f,"wake snaps to capsule geometry");
    check(c.shell.visibility.value(520)>0&&c.shell.visibility.value(800)==1,"wake animates then settles");
    std::cout<<"Mobile shell: hold threshold, drag disarm, editions, child controls, modal hitboxes, hidden hits and capsule wake OK\n";
}
void check_nav_motion(){
    using namespace nav_motion;
    const auto near=[](float current,float expected,float tolerance=.0002f){return std::abs(current-expected)<tolerance;};
    const auto start=card(0,290),mid=card(165,290),end=card(330,290);
    check(near(start.paper.c,-.212557f)&&near(start.paper.d,.6f)&&start.paper.x==-6,"card starts with CSS skew, vertical squash and translation");
    check(near(mid.paper.b,-.0362955f)&&near(mid.paper.x,21.6f),"paper transform function order at 55 percent");
    check(near(paper(165.0001).x,mid.paper.x)&&near(paper(299.9999).x,12),"paper CSS segments join without a jump");
    check(near(end.paper.a,1.03984f)&&near(end.paper.x,12)&&end.labels[2].x==12,"paper and final label settle independently");
    const auto first=card(16.6,290),next=card(116.7,290);
    check(near(first.labels[0].opacity,.385848f)&&first.labels[1].opacity==0&&first.labels[2].opacity==0,"number alone on first intermediate frame");
    check(near(next.labels[1].opacity,.927983f)&&near(next.labels[2].opacity,.560935f),"English and Chinese use different keyed delays");
    check(card(139,290).glint_left==-80&&near(card(500,290).glint_left,319),"glint starts after 140 ms and departs face");
    check(card(399,290).wedge.x==0&&near(card(950,290).wedge.opacity,.55f)&&card(1500,290).wedge.x==0,"blink uses its own delayed cycle");
    const auto src=Tab::Settings,dst=Tab::Visual;
    const auto start_hop=hop(src,dst,0,1),mid_hop=hop(src,dst,231,1),last_hop=hop(src,dst,420,1);
    check(start_hop.dash==0&&start_hop.head.y==337&&start_hop.head_alpha==1,"new head starts at the last selected card");
    check(mid_hop.dash==1&&mid_hop.line_alpha==1&&mid_hop.head.y==43,"line reaches exact endpoint before fading");
    check(last_hop.line_alpha==0&&last_hop.head_alpha==0&&last_hop.head.a==.2f,"both hop layers stop after the last keyframe");
    check(near(hop(src,dst,283.3,1).head_alpha,.738484f)&&near(hop(src,dst,283.3,1).head.d,1.20387f),"head opacity ignores transform-only 70 percent key");
    check(near(hop(src,dst,123,1).dash,hop(src,dst,246,2).dash),"only the hop uses global animation speed");
    const auto full=wire(src,dst,1),piece=wire(src,dst,.37f);
    const auto length=[](const Path& path){float l=0;for(size_t i=1;i<path.count;++i)
        l+=std::hypot(path.points[i].x-path.points[i-1].x,path.points[i].y-path.points[i-1].y);return l;};
    check(full.count==10&&full.points[0].y==337&&full.points[9].y==43&&near(length(piece),length(full)*.37f),"upward wire reveals by SVG arc length across nonuniform segments");
    check(wire(src,dst,0).count==0&&wire(dst,dst,1).count==0,"no empty or self hop stroke");

    const auto state=UiState::defaults();Controller c;preview::Frame f;f.size={1568,715};
    const auto frame=[&](double t,ImVec2 pos,ImGuiKey key=ImGuiKey_None,int mouse=0){
        f.ms=t;f.pos=pos;f.keys.clear();if(key!=ImGuiKey_None)f.keys.push_back(key);
        f.held=f.pressed=mouse>0;f.released=mouse<0;return c.update(f,state);
    };
    const ImVec2 fab{96,196};
    frame(0,fab);frame(16.7,fab,ImGuiKey_None,1);frame(33.3,fab,ImGuiKey_None,-1);
    frame(1000,{0,0});check(c.phase==Phase::Open&&!c.nav_from(),"first open has no prior tab to connect");
    auto out=frame(1033.3,{0,0},ImGuiKey_E);
    check(out.size()==1&&out[0].kind==ActionKind::TabSelect&&c.tab==Tab::Control&&c.nav_from()==Tab::Visual&&c.page_at==1033.3,"forward mounts exactly at the key receipt");
    out=frame(1066.7,{0,0},ImGuiKey_Q);
    check(out.size()==1&&c.tab==Tab::Visual&&c.nav_from()==Tab::Control&&c.page_at==1066.7,"reverse replaces the in-flight card and hop");
    const ImVec2 selected{400,313};
    frame(1083.3,selected,ImGuiKey_None,1);
    check(frame(1100,selected,ImGuiKey_None,-1).empty()&&c.page_at==1066.7,"reselect does not interrupt or remount the active card");
    const auto layout=c.layout(f.size,state);
    const auto hits=c.hits(layout,state);
    const auto r=std::find_if(hits.begin(),hits.end(),[](const auto& h){return h.kind==HitKind::Close;})->rect;
    const ImVec2 close{r.x+r.w/2,r.y+r.h/2};
    frame(2000,close,ImGuiKey_None,1);frame(2016.7,close,ImGuiKey_None,-1);
    frame(2900,fab);check(c.phase==Phase::Minimized,"close unmounts navigation");
    frame(2916.7,fab,ImGuiKey_None,1);frame(2933.3,fab,ImGuiKey_None,-1);
    check(c.phase==Phase::Opening&&c.nav_from()==Tab::Control&&c.page_at==2933.3,"reopening remounts the last hop, matching retained navFrom");
}
void check_nav_outer_hit(){
    using namespace nav_motion;
    const auto approx=[](float a,float b){return std::abs(a-b)<.0002f;};
    const auto early=window_intro(0,1.25f),rising=window_intro(116.7,1.25f),cut=window_intro(216.7,1);
    check(early.opacity==0&&early.transform.x==-826&&approx(early.transform.c,-.1311f),"window respects real backwards fill and originless CSS matrix");
    check(approx(rising.transform.b,-.124611f)&&approx(cut.transform.a,.993041f),"window intro uses separate CSS segments and current speed after interruption");
    const auto tab_start=button_intro(1,0,1.25f),tab_enter=button_intro(1,500,1);
    check(tab_start.opacity==0&&tab_start.transform.x==-160&&approx(tab_enter.transform.a,.939802f)&&approx(tab_enter.transform.c,-.0304224f),"navIn animates skew and scale separately");
    const auto posed=button_matrix({28,218,300,86},{tab_enter,3,.96f});
    const auto same=inverse(posed,apply(posed,{107,18}));
    check(approx(same.x,107)&&approx(same.y,18),"input inverse uses the same pivoted matrix as draw");

    constexpr Rect edge{322.3376f,388,9.2991f,13.526f};
    check(!edge.has({322,395})&&intersects(edge,pixel({322,395},1))&&!intersects(edge,pixel({321,395},1)),
          "CSS border hit uses the transformed one-pixel footprint, not the painted edge or a tuned margin");

    const auto state=UiState::defaults();Controller c;preview::Frame f;f.size={1568,715};
    const auto update=[&](double at,ImVec2 point,int mouse=0,bool held=false){
        f.ms=at;f.pos=point;f.pressed=mouse==1;f.released=mouse==2;f.held=held||mouse==1;f.moved=true;return c.update(f,state);
    };
    update(0,{95,196},1);update(16.7,{95,196},2);update(1400,{158,255});
    const ImVec2 hot{575,390},extended{583,390},inside{562,390};
    update(1433.3,extended);check(c.hover.id!="menu.tab.1","near-right point starts outside untargeted Control tab");
    update(1450,hot);check(c.hover.id=="menu.tab.1"&&c.menu_nav_pose(1).translate_x==0,"mouseenter schedules but does not skip the first hover frame");
    update(1466.6,hot);check(approx(c.menu_nav_pose(1).translate_x,2.48849f),"first sample of CSS hover offset");
    update(1683.3,extended);check(c.hover.id=="menu.tab.1","hover adds the moving right-edge region");
    update(1700,extended,1);check(c.pressed.id=="menu.tab.1"&&c.menu_nav_pose(1).scale==.96f,"down uses pre-press geometry and active scale is immediate");
    check(update(1716.7,extended,2).empty()&&c.hover.id!="menu.tab.1"&&c.tab==Tab::Visual,"up outside the shrunk button cancels despite returning visually to hover");
    check(c.menu_nav_pose(1).translate_x==5,"post-release hover uses the new unpressed scale and CSS transition reversal");
    update(1733.3,extended,1);check(c.pressed.id=="menu.tab.1","edge can be pressed again after release");
    update(1820,inside,0,true);check(c.hover.id=="menu.tab.1","held pointer can reenter the tab before releasing");
    const auto out=update(1833.3,inside,2);
    check(out.size()==1&&out[0].kind==ActionKind::TabSelect&&c.tab==Tab::Control,"reentry activates exactly once on release, unlike edge cancel");
    update(2150,{562,390}); // present the settled selected/hovered pose first
    update(2183.3,{605,395});
    check(c.hover.id=="menu.tab.1","selected paper's clipped overflow is a DOM descendant hit");
}
void check_panel_vignette(){
    check(panel::vignette_distance(panel::vignette_center)==0,"CSS radial vignette begins at its 30%/40% center");
    check(std::abs(panel::vignette_distance({1180,590})-1.f)<.00001f,
        "farthest-corner ellipse reaches its 100% stop at the panel farthest corner");
    check(panel::vignette_darkness({panel::vignette_center.x+panel::vignette_farthest_side_radii.x*
        panel::vignette_farthest_corner_scale*.2f,panel::vignette_center.y})<.00001f,
        "transparent 20% radial stop remains clear");
    check(std::abs(panel::vignette_darkness({panel::vignette_center.x+panel::vignette_farthest_side_radii.x*
        panel::vignette_farthest_corner_scale*.9f,panel::vignette_center.y})-1.f)<.00001f,
        "black 90% radial stop reaches full vignette strength");
    const auto dots0=panel::halftone_origin(0.f);
    const auto centers0=panel::halftone_center_origin(0.f);
    check(dots0.x==-40.f&&dots0.y==-40.f&&centers0.x==-36.5f&&centers0.y==-36.5f,
        "panel halftone origin matches the CSS negative inset and 7px tile center");
    check(panel::first_periodic_center(206.f,centers0.x)==208.5f&&
          panel::first_periodic_center(0.f,centers0.y)==5.5f,
        "panel halftone starts on the CSS 7px grid rather than a renderer-specific phase");
    check(panel::halftone_coverage(0.f,0.f)==1.f&&
          std::abs(panel::halftone_coverage(1.f,1.f)-.7142857f)<.0001f&&
          panel::halftone_coverage(2.f,0.f)==0.f,
        "panel radial gradient reproduces CSS 28%-30% farthest-corner coverage");
    const auto dots_half=panel::halftone_origin(.5f);
    check(dots_half.x==-52.f&&dots_half.y==-32.f,
        "panel halftone phase follows the CSS keyframe translation");
}
void check_settings_scope(){
    const auto settings=rows(Tab::Settings);
    check(settings.size()==9,"browser-only fullscreen action is not a native settings row");
    check(std::none_of(settings.begin(),settings.end(),[](const Row& row){return row.en=="FULLSCREEN";}),
        "native settings omit browser fullscreen action");
    Controller c;c.tab=Tab::Settings;
    const auto layout=c.layout({1568,715},UiState::defaults());
    check(layout.rows.size()==9,"settings layout contains only in-scope rows");
    check(std::abs((layout.rows[6].y-layout.rows[5].y)-125.f)<.001f,
        "post-animation setting follows the prior slider without an empty fullscreen slot");
    check(std::abs(layout.scroll_max-630.f)<.001f,"settings scroll extent excludes browser fullscreen row");
    constexpr size_t expected[]{0,1,2,3,4,5,7,8,9};
    for(size_t i=0;i<std::size(expected);++i)
        check(page_motion::source_row_index(Tab::Settings,i)==expected[i],"compact settings rows retain source ordinals");
    check(page_motion::source_row_index(Tab::Visual,6)==6,"unfiltered page row ordinals stay unchanged");
    const auto delayed=page_motion::row(layout.rows[6],720,page_motion::source_row_index(Tab::Settings,6),true,1);
    const auto compact=page_motion::row(layout.rows[6],720,6,true,1);
    check(delayed.opacity==0&&compact.opacity>0,"post-fullscreen row entrance keeps original 50 ms stagger slot");
}
void check_background_cover(){
    const auto fixed=background_cover_rect({1568,715},2376,1080);
    check(fixed.x==-2 && fixed.y==0 && fixed.w==1573 && fixed.h==715,"cover snaps -2.5 px toward +infinity");
    const auto wide=background_cover_rect({1600,640},2376,1080);
    check(wide.x==0 && wide.y==-44 && wide.w==1600 && wide.h==728,"cover crops the tall axis in wide viewports");
    const auto same=background_cover_rect({2376,1080},2376,1080);
    check(same.x==0 && same.y==0 && same.w==2376 && same.h==1080,"1:1 cover is unmodified");
}
void check_drag_commit(){
    const auto s=UiState::defaults();
    Controller c;
    preview::Frame f;
    f.size={1568,715};
    const auto frame=[&](double at,ImVec2 xy,bool down=false,bool up=false,bool held=false,bool cancel=false){
        f.ms=at;f.pos=xy;f.pressed=down;f.released=up;f.held=held;f.cancel=cancel;return c.update(f,s);
    };
    const auto x=[&](const char* key){return std::get<double>(c.observe(s).at(key));};
    const auto is_move=[](const auto& out,ActionKind kind,double xy){
        return out.size()==1&&out[0].kind==kind&&std::get<double>(out[0].value)==xy;
    };
    check(frame(50,{94,198},true,false,true).empty(),"FAB drag start");
    check(frame(66.7,{100,199},false,false,true).empty()&&x("menu.fab.x")==40,"FAB under threshold");
    check(frame(83.3,{153,232},false,false,true).empty()&&x("menu.fab.x")==40,"FAB receive frame");
    check(is_move(frame(100,{205,254},false,false,true),ActionKind::FabMove,99)&&x("menu.fab.x")==99,"FAB first commit");
    check(is_move(frame(116.7,{205,254},false,true),ActionKind::FabMove,151)&&!c.visible(),"FAB final commit and no click");
    check(frame(133.3,{205,254}).empty(),"no duplicate position event");
    frame(150,{205,254},true,false,true);
    frame(166.7,{205,254},false,true);
    frame(1100,{378,206});
    check(c.phase==Phase::Open,"open from dragged anchor");
    frame(1150,{378,206},true,false,true);
    check(frame(1166.7,{310,206},false,false,true).empty()&&x("menu.panel.x")==304,"title receive frame");
    check(is_move(frame(1183.3,{262,206},false,false,true),ActionKind::PanelMove,236)&&x("menu.panel.x")==236,"title first commit");
    check(is_move(frame(1200,{262,206},false,false,false,true),ActionKind::PanelMove,188),"cancel after accepted move");
    check(frame(1216.7,{100,206},false,false,true).empty()&&x("menu.panel.x")==188,"cancel ends ownership");
}
void check_demo_layout(){
    auto state=UiState::defaults();
    Controller demo(preview::PersonaLayout::Demo),reference;
    auto old=state;
    old.set(Field::FabScale,140);old.set(Field::IslandScale,140);
    const auto same=[](float a,float b){return std::abs(a-b)<.025f;};
    check(state.get(Field::FabScale)==100&&state.get(Field::Scale)==100&&state.get(Field::IslandScale)==100,
        "rebased settings and reset still say 100 percent");
    for(auto viewport:std::array<ImVec2,4>{{{1568,715},{1622,1018},{3440,1440},{3840,2160}}}){
        const auto min_new=demo.layout(viewport,state),min_old=reference.layout(viewport,old);
        check(same(min_new.fab.w,min_old.fab.w)&&same(min_new.fab.w,156.8f),"100% FAB equals old 140%");
        check(same(min_new.island_scale,min_old.island_scale),"100% standalone island equals old 140%");
        demo.phase=reference.phase=Phase::Open;
        const auto now=demo.layout(viewport,state),prior=reference.layout(viewport,old);
        check(same(now.island_scale,prior.island_scale),"100% compact island equals old 140% with the menu open");
        const auto top=std::max(12.f,12*prior.island_scale)+90*prior.island_scale;
        const auto fit=std::min((viewport.x-16)/1236,(viewport.y-16-top)/670);
        check(same(now.panel_scale,std::min(std::min(1.1f,fit)*1.4f,fit)),"100% menu uses the old nominal 140% sizing and fit");
        auto adjusted=state;adjusted.set(Field::IslandScale,35);adjusted.set(Field::FabScale,110);
        const auto independent=demo.layout(viewport,adjusted);
        check(same(now.panel_scale,independent.panel_scale)&&same(now.panel.y,independent.panel.y),"live island size no longer reserves room for the menu");
        check(same(independent.fab.w,156.8f*1.1f)&&independent.island_scale<now.island_scale,"sliders change size around the rebased values");
        demo.phase=reference.phase=Phase::Minimized;
    }
    Controller c(preview::PersonaLayout::Demo);
    preview::Frame f;f.size={1568,715};f.hovered=true;
    const auto step=[&](double at,ImVec2 pos,bool press=false,bool release=false,bool held=false){
        f.ms=at;f.pos=pos;f.pressed=press;f.released=release;f.held=held;f.moved=!press&&!release&&held;
        return c.update(f,state);
    };
    const auto fab=c.layout(f.size,state).fab;
    const ImVec2 open{fab.x+fab.w*.5f,fab.y+fab.h*.5f};
    step(1,open,true,false,true);step(18,open,false,true);step(1500,open);
    check(c.phase==Phase::Open,"open rebased demo from its correctly scaled hitbox");
    const auto l=c.layout(f.size,state);
    const ImVec2 header{l.panel.x+36*l.panel_scale,l.panel.y+22*l.panel_scale};
    step(1517,header,true,false,true);
    check(c.pressed.kind==HitKind::Header,"neither existing nor future island position blocks a grab on the exposed title");
    step(1534,{header.x,15},false,false,true);
    const auto move=step(1551,{header.x,15},false,true);
    const auto overlap=c.layout(f.size,state);
    check(std::any_of(move.begin(),move.end(),[](const auto& a){return a.kind==ActionKind::PanelMove;}),"main window accepts upward drag");
    check(same(overlap.panel.y,8+40*overlap.panel_scale)&&overlap.panel.y<overlap.island.y+overlap.island.h,
        "window reaches viewport margin, not an island exclusion band");
    const ImVec2 island{overlap.island.x+overlap.island.w*.5f,overlap.island.y+overlap.island.h*.70f};
    check(overlap.panel.has(island),"hit test uses a real overlapping point");
    c.dropdown=true;
    step(1568,island,true,false,true);
    check(c.pressed.kind==HitKind::Island&&c.dropdown,"foreground island gets input even above the menu dropdown backdrop");
    step(1585,island,false,true);
    check(c.expanded,"clicking the island while overlapped opens it, not the menu beneath");
}
void check_pane_reveal(){
    check(panel::contains(panel::outline,{1160,540}),"inside near panel's sloping right edge");
    check(!panel::contains(panel::outline,{1168,540}),"right edge clips points within the AABB");
    const auto hidden=panel::reveal(false,40,1);
    check(hidden.empty()&&!hidden.includes({330,100}),"reveal delay has no width");
    check(!panel::reveal(false,166.6,1).includes({995,220}),"control still behind leading edge");
    check(panel::reveal(false,380,1).includes({995,220}),"settled page accepts the same point");
    check(panel::reveal(false,75,2).empty(),"reveal delay scales with animation setting");

    const auto s=UiState::defaults();Controller c;
    preview::Frame f;f.size={1568,715};
    const auto update=[&](double time,ImVec2 pos,bool down=false,bool up=false,ImGuiKey key=ImGuiKey_None,float wheel=0){
        f.ms=time;f.pos=pos;f.pressed=down;f.held=down;f.released=up;f.wheel_y=wheel;
        f.keys.clear();if(key!=ImGuiKey_None)f.keys.push_back(key);
        return c.update(f,s);
    };
    update(50,{95,196},true);update(66.7,{95,196},false,true);update(1500,{158,255});
    check(c.phase==Phase::Open,"open before testing a tab transition");
    auto out=update(1516.7,{158,255},false,false,ImGuiKey_E);
    check(c.tab==Tab::Control&&out.size()==1&&out[0].kind==ActionKind::TabSelect,"start control reveal");
    constexpr ImVec2 aim{1145,360};
    update(1633.3,aim,false,false,ImGuiKey_None,-1);
    check(c.scroll==0,"wheel cannot scroll a clipped-out body");
    check(update(1666.7,aim,true).empty()&&c.pressed.kind==HitKind::None,"clip rejects down");
    check(update(1683.3,aim,false,true).empty(),"clip rejects click");
    update(1716.7,aim,false,false,ImGuiKey_Q);update(1783.3,aim,false,false,ImGuiKey_E);
    check(c.tab==Tab::Control&&c.page_at==1783.3,"reversal and interruption restart the reveal");
    update(2316.7,aim); // The settled pose must have been presented before the press.
    check(update(2333.3,aim,true).empty()&&c.pressed.id=="control.aim","same point is active after reveal");
    out=update(2350,aim,false,true);
    check(out.size()==1&&out[0].kind==ActionKind::Set&&out[0].field==Field::Aim&&std::get<bool>(out[0].value),
        "one typed action after reveal");
}
static void check_outside_tap_dismiss(){
    Controller c; c.expanded=true; c.island=Island::Music;
    c.dismiss_outside_tap(1200);
    check(!c.expanded,"observed outside tap dismisses expanded island through normal close transition");
    c.dismiss_outside_tap(1300);
    check(!c.expanded,"outside tap remains idempotent after island closes");
}
static void check_expanded_island_blank_dismiss(){
    auto s=UiState::defaults();Controller c;preview::Frame f;f.size={1080,2376};f.hovered=true;
    c.expanded=true;c.phase=Phase::Minimized;c.island=Island::Music;c.sync(s);
    const auto l=c.layout(f.size,s);
    // This point lies on the island's rectangular surface but outside its
    // transport, seek, mode, track, and rail controls.
    const ImVec2 blank{l.island.x+l.island.w*.5f,l.island.y+l.island.h*.5f};
    const auto hits=c.hits(l,s);
    auto hit=std::find_if(hits.begin(),hits.end(),[&](const Hit& h){return h.kind==HitKind::Island&&h.rect.has(blank);});
    check(hit!=hits.end(),"expanded island blank point resolves to surface container");
    f.ms=10;f.pos=blank;f.pressed=true;f.held=true;
    check(c.update(f,s).empty()&&c.expanded,"blank tap does not interrupt expansion on DOWN");
    f.ms=20;f.pressed=false;f.held=false;f.released=true;
    const auto actions=c.update(f,s);
    check(!c.expanded&&std::any_of(actions.begin(),actions.end(),[](const UiAction& a){return a.kind==ActionKind::IslandVisibility&& !std::get<bool>(a.value);}),
          "expanded blank-area click dismisses the island instead of treating the surface as a control");
}
void check_menu_close_timers(){
    using persona::ActionKind;
    const UiState state=UiState::defaults(); Controller c;
    preview::Frame f;f.size={1568,715};
    const ImVec2 dock{95,196},close{1290,176};
    const auto run=[&](double t,ImVec2 point,int mouse=0,ImGuiKey key=ImGuiKey_None,bool shift=false){
        f.ms=t;f.pos=point;f.pressed=f.held=mouse>0;f.released=mouse<0;f.shift=shift;
        f.keys.clear();if(key!=ImGuiKey_None)f.keys.push_back(key);
        return c.update(f,state);
    };
    run(0,dock);run(16.7,dock,1);run(33.3,dock,-1);run(1500,close);
    run(1516.7,close,1);check(run(1533.3,close,-1).empty()&&c.phase==Phase::Closing,"close installs its animation without immediately changing visibility");
    check(c.focus.id=="menu.close"&&c.fab_mounted()&&c.fab_age()==0,"closing mounts FAB but retains close focus");
    run(1583.3,close,0,ImGuiKey_Tab,true);check(c.focus.id=="menu.open","closing FAB can get keyboard focus");
    check(run(1600,close,0,ImGuiKey_Enter).empty()&&c.phase==Phase::Opening&&!c.fab_mounted()&&c.focus.id.empty(),
        "Enter removes the FAB and replaces the animation on same mounted sheet");
    check(c.menu_mount_age(c.sample)>1000&&c.window_animation_age()==0,"same sheet keeps DOM mount but new winIn starts now");
    run(2300,dock);check(c.visible(),"original close timeout uses the speed before style changes");
    auto a=run(2316.7,dock);
    check(c.phase==Phase::Minimized&&c.fab_age()==0&&a.size()==1&&a[0].kind==ActionKind::MenuVisibility&&!std::get<bool>(a[0].value),
        "pending close unmounts the reversed opening and remounts the FAB");
    a=run(2483.3,dock);
    check(c.phase==Phase::Open&&!c.fab_mounted()&&c.menu_mount_age(c.sample)==0&&a.size()==1&&std::get<bool>(a[0].value),
        "later opening timer remounts content without a new input");
    run(3600,close);run(3616.7,close,1);run(3633.3,close,-1);run(4216.7,dock);
    run(4233.3,dock,1);run(4250,dock,-1);
    check(c.phase==Phase::Closing&&c.hover.kind!=HitKind::Fab,"visible returning FAB does not accept pointer during close");
    run(4266.7,dock,0,ImGuiKey_Tab,true);
    check(c.focus.id.empty(),"background reverse traversal does not wrap to the closing sheet rail");
    run(4416.7,dock);check(c.phase==Phase::Minimized&&c.fab_age()>700,"normal minimize retains the returning FAB animation clock");
    run(4433.3,dock,1);a=run(4450,dock,-1);
    check(c.phase==Phase::Opening&&a.size()==1&&std::get<bool>(a[0].value),"same pointer works after close completes");
}
void check_close_feedback(){
    Controller c;
    const UiState s=UiState::defaults();
    const ImVec2 dock{95,196},edge{1317,178},outside{1250,176};
    bool held=false;
    const auto run=[&](double t,ImVec2 pos,int button=0){
        if(button)held=button>0;
        preview::Frame f;f.ms=t;f.size={1568,715};f.pos=pos;f.pressed=button>0;f.released=button<0;f.held=held;
        return c.update(f,s);
    };
    run(0,dock);run(16.7,dock,1);run(33.3,dock,-1);run(1500,outside);
    run(1533.3,edge);
    auto pose=c.menu_close_feedback();
    check(pose.hovered&&!pose.active&&pose.angle==0&&pose.ring==0,"close hover holds its first frame");
    run(1550,edge);pose=c.menu_close_feedback();
    check(pose.angle<0&&pose.angle>-8&&pose.ring>0&&pose.ring<1,"close hover has transform and ring intermediate samples");
    run(1566.7,edge,1);
    check(c.menu_close_feedback().active&&c.menu_close_feedback().angle==pose.angle,"press interrupts from last painted hover");
    run(1583.3,outside);
    check(c.menu_close_feedback().active&&!c.menu_close_feedback().hovered&&c.menu_close_feedback().ring==0,
        "held close remains active after pointer leave, but hides the ring");
    check(run(1600,outside,-1).empty()&&c.phase==Phase::Open&&!c.menu_close_feedback().active,
        "released outside cancels the close");
    run(1616.7,edge);run(1640,edge);run(1666.7,edge,1);run(1750,edge);
    pose=c.menu_close_feedback();
    check(pose.active&&pose.hovered&&std::abs(pose.scale-.88f)<1e-5f&&std::abs(pose.x-1.76f)<1e-5f,
        "press settles on the CSS scale-and-translate pose without shrinking the hit box");
    run(1766.7,edge,-1);
    check(c.phase==Phase::Closing&&!c.menu_close_feedback().active,"same edge releases and closes");
}
void check_header_entrance(){
    const auto before=menu_motion::header_title(316.7,1.f);
    check(before.opacity==0&&before.transform.x==-60,"title keeps backwards fill until source delay");
    const auto p=menu_motion::header_title(366.7,1.f);
    check(std::abs(p.opacity-.883993f)<.00002f&&std::abs(p.transform.x+3.42447f)<.001f,
          "title follows the live delay after switching tabs without remounting");
    check(menu_motion::header_title(366.7,1.25f).opacity==0,"default entrance plays at slower speed");
    const auto tag=menu_motion::header_tag(416.7,1.f);
    check(std::abs(tag.opacity-.0739265f)<.00002f,"MENU has independent delayed pop and keeps intermediate frames");
    const auto boxes=menu_motion::header_boxes(193.46f,63.88f);
    const auto css=menu_motion::header_tag(710,1.f).transform;
    const auto full=menu_motion::header_matrix(boxes.tag,css,true);
    check(boxes.tag.y==12&&boxes.tag.h==36&&std::abs(full.b-std::sin(12*nav_motion::rad))<.00002f,
          "independent rotate and animated transform compose around the source tag box center");
}
void check_opening_burst(){
    constexpr ImVec2 size{1568,715};
    const auto middle=menu_motion::burst(size,225,1.25f,false);
    check(std::abs(middle.opacity-.9f)<.00001f&&std::abs(middle.outline[0].y-143.f)<.0001f,
          "burst includes a separate 45 percent posture");
    const auto red_start=menu_motion::burst(size,0,1.25f,false);
    for(auto q:red_start.outline)check(q.x==784&&q.y==357.5f,"burst starts as a point");
    check(menu_motion::burst(size,59.9,1.25f,true).opacity==0,"black layer has no backwards fill");
    const auto black_after_start=menu_motion::burst(size,66.7,1.25f,true);
    check(black_after_start.opacity>.99f&&black_after_start.outline[0].x<784,"black layer runs on its own offset");
    const auto original=menu_motion::burst(size,133.4,1.25f,false),interrupted=menu_motion::burst(size,133.4,1.f,false);
    check(interrupted.outline[0].x<original.outline[0].x&&interrupted.opacity<original.opacity,
          "changing speed resamples same mount clock, not the first frame");
    check(menu_motion::burst(size,500,1.25f,false).opacity==0&&menu_motion::burst(size,500,1.25f,true).opacity>0,
          "black outlives un-delayed layers by the fixed delay");
}
void check_page_layers(){
    using namespace page_motion;
    const auto near=[](float a,float b){return std::abs(a-b)<.00005f;};
    const auto incoming_start=incoming(119,false,1), incoming_partial=incoming(133.3,false,1);
    check(incoming_start.opacity==0&&incoming_start.blur==10&&near(incoming_start.transform.a,1.025f),"page transform has backwards fill during the delay");
    check(near(incoming_partial.opacity,.0217182f)&&near(incoming_partial.blur,9.78282f),"in-page intermediate CSS easing and blur");
    check(near(outgoing(66.6,1).opacity,.481334f)&&near(outgoing(66.6,1).blur,4.14932f),"outgoing parent and filter share the CSS interval");
    const auto w=Rect{338,196,762,66};
    const auto r=row(w,133.3,0,false,1);
    check(near(r.transform.c,-.227282f)&&r.opacity==1,"row clip/skew and early opacity follow independent keys");
    const auto overshoot=row(w,300,0,false,1);
    check(overshoot.opacity==1&&overshoot.transform.c>tan_deg(3),"row motion overshoots without reanimating opacity");
    check(row(w,250,1,false,2).opacity==0&&row(w,305,1,false,2).opacity>0,"stagger is an unscaled 50ms on top of a speed-scaled base");
    check(pop({0,8,73,88},0,380,1,-4,.9f).opacity==0&&near(pop({0,8,73,88},1000,380,1,-4,.9f).opacity,.9f),"old number mounts at zero then reaches stylesheet opacity");

    auto s=UiState::defaults();Controller c;preview::Frame f;f.size={1568,715};
    const auto run=[&](double t,ImGuiKey key=ImGuiKey_None){
        f.ms=t;f.keys.clear();if(key!=ImGuiKey_None)f.keys.push_back(key);c.update(f,s);
    };
    f.pos={95,196};f.pressed=f.held=true;run(16.7);
    f.pressed=f.held=false;f.released=true;run(33.3);f.released=false;
    run(1500);run(1566.7,ImGuiKey_E);
    check(c.outgoing_tab()==Tab::Visual&&c.outgoing_page_age()==0,"old title mounts on first successful switch");
    run(1633.3,ImGuiKey_Q);
    check(c.outgoing_tab()==Tab::Control&&near(float(c.outgoing_page_age()),66.6f),"reverse replaces outgoing text but retains its clock");
    run(1800);check(c.outgoing_tab()==Tab::Control,"first timeout uses pre-switch entrance speed (275ms)");
    run(1850);check(!c.outgoing_tab(),"first queued clear unmounts the old title");
    run(1851,ImGuiKey_E);check(c.outgoing_tab()==Tab::Visual&&c.outgoing_page_age()==0,"later switch remounts the title");
    run(1854);check(!c.outgoing_tab(),"second queued clear unmounts even a later title");
}
void check_scroll_and_unmount(){
    auto s=UiState::defaults();Controller c;
    preview::Frame f;f.size={1568,715};
    const auto update=[&](double ms,ImVec2 pos,bool held=false,bool down=false,bool up=false,float wheel=0,
                          ImGuiKey key=ImGuiKey_None,bool moved=false,bool cancel=false){
        f.ms=ms;f.pos=pos;f.held=held;f.pressed=down;f.released=up;f.wheel_y=wheel;f.moved=moved;f.cancel=cancel;
        f.keys.clear();if(key!=ImGuiKey_None)f.keys.push_back(key);
        const auto actions=c.update(f,s);
        for(const auto& a:actions)if(a.kind==ActionKind::Set&&a.field==Field::Distance)s.set(a.field,std::get<int>(a.value));
        return actions;
    };
    update(50,{95,196},true,true);update(66.7,{95,196},false,false,true);update(1500,{158,255});
    update(1533.3,{980,571},false,false,false,-2.5f);
    check(c.hover.kind==HitKind::ScrollBody&&c.scroll==147,"wheel scrolls blank body immediately");
    check(c.layout(f.size,s).rail_scroll==0,"thumb readout remains at pre-wheel position in receive frame");
    update(1550,{980,571});
    check(c.layout(f.size,s).rail_scroll==147,"thumb commits at next sample");
    update(1666.7,{625,550},true,true);
    check(c.pressed.kind==HitKind::Slider&&s.get(Field::Distance)<100,"slider has real pointer ownership");
    check(s.get(Field::Distance)==66,"press commits within its own batch");
    check(update(1683.3,{870,550},true,false,false,0,ImGuiKey_None,true).empty()&&s.get(Field::Distance)==66,
          "move records value without publishing in receive sample");
    auto actions=update(1700,{1016,550},true,false,false,0,ImGuiKey_None,true);
    check(actions.size()==1&&s.get(Field::Distance)==283,"consecutive move publishes the preceding value exactly once");
    actions=update(1716.7,{995,550},false,false,true);
    check(actions.size()==1&&s.get(Field::Distance)==412,"release publishes an accepted move and never uses pointerup x");
    check(update(1725,{995,550}).empty(),"idle emits no stale slider value");

    update(1740,{700,550},true,true);
    update(1756.7,{900,550},true,false,false,0,ImGuiKey_None,true);
    actions=update(1773.3,{900,550},true,false,false,0,ImGuiKey_E);
    const int value=s.get(Field::Distance);
    check(value==309&&actions.size()==2&&actions[0].field==Field::Distance&&actions[1].kind==ActionKind::TabSelect,
          "accepted move is retained and ordered before unmount action");
    check(c.tab==Tab::Control&&c.pressed.kind==HitKind::None&&c.focus.kind==HitKind::None,"old page releases slider and focus");
    check(update(1790,{1080,550},true,false,false,0,ImGuiKey_None,true).empty()&&s.get(Field::Distance)==value,
          "held device button does not drive unmounted slider");
    check(update(1816.7,{1080,550},false,false,true).empty(),"release does not retarget new page");
    update(2233.3,{1266,381});
    update(2250,{1266,381},true,true);
    check(c.pressed.kind==HitKind::Scroll,"new press captures Control rail");
    update(2270,{1266,407},true,false,false,0,ImGuiKey_None,true);
    check(c.scroll>c.layout(f.size,s).rail_scroll,"continuous rail motion separates rows and thumb commit");
    update(2286.7,{1266,407},true,false,false,0,ImGuiKey_Q);
    update(2300,{1266,605},true);
    check(c.scroll==0&&c.tab==Tab::Visual&&c.pressed.kind==HitKind::None,"unmounted rail cannot move destination scroll");
    update(2883.3,{980,571});
    update(2900,{980,571},false,false,false,-2.5f);
    update(2933.3,{625,550},true,true);
    update(2950,{870,550},true,false,false,0,ImGuiKey_None,true);
    actions=update(2966.7,{995,550},false,false,false,0,ImGuiKey_None,false,true);
    check(actions.size()==1&&s.get(Field::Distance)==283&&c.pressed.kind==HitKind::None,
          "focus cancel retains the last accepted move and ends native capture");
    check(update(2983.3,{1016,550},true,false,false,0,ImGuiKey_None,true).empty(),"post-cancel move cannot edit a slider");
}
void check_slider_resizes_its_track(){
    auto s=UiState::defaults();Controller c;
    preview::Frame f;f.size={1568,715};
    const auto update=[&](double ms,ImVec2 pos,bool held=false,bool down=false,bool moved=false,ImGuiKey key=ImGuiKey_None,bool up=false){
        f.ms=ms;f.pos=pos;f.held=held;f.pressed=down;f.moved=moved;f.released=up;
        f.keys.clear();if(key!=ImGuiKey_None)f.keys.push_back(key);
        const auto actions=c.update(f,s);
        for(const auto& a:actions)if(a.kind==ActionKind::Set&&a.field==Field::Scale)s.set(a.field,std::get<int>(a.value));
        return actions;
    };
    update(50,{95,196},true,true);update(66.7,{95,196},false,false,false,ImGuiKey_None,true);update(1500,{158,255});
    update(1516.7,{158,255},false,false,false,ImGuiKey_Q);
    update(2316.7,{770,405});
    update(2333.3,{770,405},true,true);
    check(s.get(Field::Scale)==86,"menu scale press commits and scales the panel");
    check(update(2350,{840,405},true,false,true).empty()&&s.get(Field::Scale)==86,"first move sees the scaled track");
    update(2366.7,{650,405},true,false,true);
    check(s.get(Field::Scale)==102,"first captured move is committed");
    update(2383.3,{760,405},true,false,true);
    check(s.get(Field::Scale)==74,"second move used the first move's committed track, not the press bounds");
    update(2400,{760,405},true);
    check(s.get(Field::Scale)==102,"third accepted move publishes during idle");
    check(update(2416.7,{760,405},true).empty()&&s.get(Field::Scale)==102,"a stationary held pointer cannot feed back on scale");
}
void check_slider_pose(){
    SliderMotion motion;
    motion.sync(0,0,240,false,false,false,{});
    check(motion.pose(0).angle==-6&&motion.pose(0).arrow_opacity==0,"initial slider pose");
    motion.sync(20,0,180,true,true,true,{});
    check(motion.pose(20).angle==-6&&motion.pose(20).arrow_direction==0,"discrete down starts transform and defers arrow");
    motion.sync(36,20,180,true,true,false,{});
    check(motion.pose(36).arrow_direction==-1&&motion.pose(36).arrow_opacity==0,"arrow fades in on the next sample");
    motion.sync(54,36,180,true,true,false,{});
    const auto partial=motion.pose(54);
    check(partial.angle<-6&&partial.angle>-18&&partial.hover>0,"press and hover intermediate poses");
    motion.sync(70,54,180,false,true,false,{});
    check(motion.pose(70).angle==partial.angle,"short release starts at last visible pose");
    motion.sync(86,70,180,false,true,false,{});
    const auto release=motion.pose(86);
    check(release.angle>partial.angle,"short release visibly unwinds");
    motion.sync(102,86,180,true,true,false,{});
    check(motion.pose(102).angle==release.angle,"re-grab continues from the visible release pose");
    motion.sync(205,102,180,true,true,false,{});
    check(motion.pose(205).angle==-18&&motion.pose(205).hover==1,"shortened re-grab has settled before a new full press would");
    motion.sync(220,205,180,false,false,false,{});
    check(motion.pose(220).angle==-18&&motion.pose(220).hover==1,"full release and hover-out start independently");
    motion.sync(280,220,180,false,false,false,{});
    check(motion.pose(280).arrow_direction==0&&motion.pose(280).arrow_opacity==1,"arrow returns to default chevron before fading out");
    check(motion.pose(380).angle>-6&&motion.pose(380).hover==0&&motion.pose(380).arrow_opacity==0,"full release overshoots; hover and arrow have settled");
    check(motion.pose(600).angle==-6,"full release settles");

    SliderMotion remounted;
    remounted.sync(600,590,180,false,false,false,{});
    check(remounted.pose(600).arrow_direction==0&&remounted.pose(600).arrow_opacity==0,"mounting the retained value does not flash direction");
    remounted.sync(630,600,179,false,false,false,600);
    check(remounted.pose(630).arrow_direction==-1,"continuous edit sets direction on its commit frame");
    remounted.sync(860,630,179,false,false,false,{});
    check(remounted.pose(860).arrow_direction==0,"continuous edit timeout uses its event receipt");
}
void check_slider_edge(){
    const Rect track{40,60,510,40};
    const auto tick=slider_geometry::tick(track,10);
    const ImVec2 detail{tick.from.x+1,tick.from.y+2};
    check(!track.has(detail)&&slider_geometry::hits(track,detail),"overflowing SVG tick extends the hit shape");
    check(!slider_geometry::hits(track,{detail.x,70}),"a gap at the same x does not extend the hit shape");
    check(slider_geometry::hits(track,{550.8f,82}),"non-scaling rail stroke is hittable outside the track");
    check(!slider_geometry::hits(track,{557,82}),"unpainted flex gap is not a slider hit");
    check(!slider_geometry::hits(track,{38,86}),"outside the left rail stroke does not hit");
}
void check_slider_wheel(){
    UiState s=UiState::defaults();Controller c;
    preview::Frame f;f.size={1568,715};
    auto at=[&](double ms,ImVec2 pos,float dy=0,bool shift=false,bool down=false,bool held=false,bool up=false){
        f.ms=ms;f.pos=pos;f.wheel_y=-dy/120;f.shift=shift;f.pressed=down;f.held=held;f.released=up;
        auto out=c.update(f,s);
        for(const auto& a:out)if(a.kind==ActionKind::Set)s.set(a.field,std::get<int>(a.value));
        c.sync(s);return out;
    };
    at(50,{95,196},0,false,true,true);at(67,{95,196},0,false,false,false,true);
    at(1500,{158,255});at(1600,{980,571},300);
    constexpr ImVec2 track{725,550};
    auto value=[&]{return s.get(Field::Distance);};
    check(at(1800,track,20).empty()&&value()==240,"slider threshold: one small delta does not commit");
    check(at(1833,track,20).empty()&&value()==240,"second small delta reaches threshold but does not publish on receipt");
    auto out=at(1850,track);
    check(out.size()==1&&out[0].field==Field::Distance&&value()==235,"continuous wheel commits one coarse step");
    at(1883,track,42);check(at(1900,track).empty(),"wheel within the slider-specific cooldown does not step");
    at(1933,track,42);at(1950,track);check(value()==230,"wheel after 80ms steps again");
    at(2050,track,-42,true);at(2067,track);check(value()==231,"Shift+wheel reverses by exactly one");
    at(2200,track,0,false,true,true);const int saved=value();
    at(2233,track,45,false,false,true);at(2250,track,0,false,false,false,true);
    at(2300,track,45);check(at(2317,track).empty()&&value()==saved,"drag consumes the wheel cooldown without editing the value");
    at(2383,track,45);out=at(2400,track);
    check(out.size()==1&&value()==saved-5,"slider resumes coarse wheel edit after the cooldown");
}
void check_island_effect_tick(){
    const auto s=UiState::defaults();
    // The first tick after changing open owns the new effect's clock, regardless
    // of cadence. A reclick must reuse the old curve's sample on the input tick.
    for(const double interval:{1000./60.,1000./120.,23.}){
        Controller c;
        preview::Frame f;f.size={1568,715};f.pos={710,38};
        auto tick=[&](double ms,bool down=false,bool up=false,ImGuiKey key=ImGuiKey_None){
            f.ms=ms;f.pressed=down;f.held=down;f.released=up;f.keys.clear();
            if(key!=ImGuiKey_None)f.keys.push_back(key);
            return c.update(f,s);
        };
        const auto size=[&]{const auto l=c.layout(f.size,s);return ImVec2(l.island.w/l.island_scale,l.island.h/l.island_scale);};
        const auto check_size=[&](float w,float h,const char* label){
            const auto v=size();check(std::abs(v.x-w)<.002f&&std::abs(v.y-h)<.002f,label);
        };
        const auto delta=[](double age){const double x=std::min(age/360.,1.)-1.;return 1+2.4*x*x*x+1.4*x*x;};
        const auto opening_size=[&](double age){const auto t=delta(age);return ImVec2(float(300+240*t),float(46+230*t));};
        const auto changed=[](const auto& actions,bool expanded){
            return actions.size()==1&&actions[0].kind==ActionKind::IslandVisibility&&std::get<bool>(actions[0].value)==expanded;
        };
        tick(0);tick(100-interval,true);
        check(changed(tick(100,false,true),true),"expand action stays on release sample");
        check_size(300,46,"opening from compact on the input tick");
        tick(100+interval);
        check_size(300,46,"new island size effect starts on the next actual tick");
        tick(100+2*interval);
        const auto started=opening_size(interval);
        check_size(started.x,started.y,"third tick samples the source back-out curve");
        const auto reverse=opening_size(2*interval);
        check(changed(tick(100+3*interval,false,false,ImGuiKey_Escape),false),"Escape collapse emits only one action on receipt");
        check_size(reverse.x,reverse.y,"reverse anchors at old curve's latest sample, not the previous presented frame");
        tick(100+4*interval);
        check_size(reverse.x,reverse.y,"reverse effect starts from the exact interruption size");
        tick(100+5*interval);
        const auto t=delta(interval);
        check_size(float(reverse.x+(300-reverse.x)*t),float(reverse.y+(46-reverse.y)*t),"reverse follows source curve before settling");
        tick(100+4*interval+361);
        check_size(300,46,"island resize reaches its compact target");
    }
}
void check_island_content_motion(){
    using Kind=IslandContentPose::Kind;
    auto s=UiState::defaults();
    s.tracks[0].seconds=278;
    const auto tick=[&](Controller& c,int i,ImVec2 pos,bool down=false,bool up=false,bool held=false,
                        ImGuiKey key=ImGuiKey_None,float dy=0){
        preview::Frame f;f.size={1568,715};f.ms=std::round(i*10000./60)/10;
        f.pos=pos;f.pressed=down;f.released=up;f.held=held||down;f.wheel_y=-dy/120;
        if(key!=ImGuiKey_None)f.keys.push_back(key);
        return c.update(f,s);
    };
    const auto near=[](float a,float b){return std::abs(a-b)<.00005f;};
    const auto before_return=[&](Controller& c){
        tick(c,4,{710,38});tick(c,5,{710,38},true);tick(c,6,{710,38},false,true);
        const auto entry=c.island_content_pose();
        check(entry.kind==Kind::Enter&&entry.age==0&&entry.opacity==0&&entry.blur==2&&entry.translate_y==6,
              "expanded group starts invisible at translateY(6) / blur(2)");
        tick(c,7,{878,138},true);
        check(near(c.island_content_pose().opacity,.123235f),"entry uses CSS ease-out, not generic CSS ease");
        tick(c,8,{878,138},false,true);
        check(c.island==Island::Enemy&&c.island_content_pose().kind==Kind::Enter&&c.island_content_pose().age==0,
              "first app mount presents appIn before the effect");
        tick(c,9,{878,138});
        auto pose=c.island_content_pose();
        check(pose.kind==Kind::FlipDown&&pose.angle==-75&&pose.age==0,"flip starts at the next tick, not the click");
        tick(c,10,{878,138});pose=c.island_content_pose();
        auto g=island_content::project(pose,421.358f,162.301f);
        check(near(g.cosine,.618456f)&&near(g.perspective_y,.0011226f)&&near(pose.opacity,.30938f),
              "first moving frame agrees with the DOM projection");
        const ImVec2 pt{49,144};const auto copy=g.unmap(g.map(pt));
        check(near(copy.x,pt.x)&&near(copy.y,pt.y),"paint and hit share mutually inverse projections");
        tick(c,35,{1137,59});tick(c,36,{1137,59},true);tick(c,37,{1137,59},false,true);
        pose=c.island_content_pose();
        check(c.island==Island::Music&&pose.kind==Kind::FlipUp&&pose.age==0&&pose.angle==75,
              "later return mounts the opposite flip in the click tick");
    };
    Controller a,b; before_return(a);before_return(b);
    auto out=tick(a,38,{751,364},true);
    check(out.size()==1&&out[0].kind==ActionKind::SeekBegin&&a.hover.kind==HitKind::Seek&&a.scrub,
          "dark flipped-in seek edge captures before this frame is painted");
    check(std::get<double>(out[0].value)>263,"seek uses projected bounding box range");
    out=tick(b,38,{751,369},true);
    check(out.empty()&&b.hover.kind==HitKind::Island&&!b.scrub,"adjacent point beyond projected edge belongs to shell");
    out=tick(a,39,{751,364},false,false,true,ImGuiKey_Escape);
    check(out.size()==2&&out[0].kind==ActionKind::SeekCancel&&out[1].kind==ActionKind::IslandVisibility&&
        !a.expanded&&a.island_content_pose().kind==Kind::Enter&&a.island_content_pose().duration==200,
        "Escape cancels seek then collapses into the compact mount");
    check(tick(a,40,{751,364},false,true).empty(),"release from unmounted child cannot toggle the compact shell");
    tick(a,70,{710,38},true);tick(a,71,{710,38},false,true);tick(a,72,{710,38});tick(a,102,{1137,193},true);
    tick(a,103,{1137,193},false,true);
    check(a.island==Island::Perf&&a.island_content_pose().kind==Kind::Enter,"reopen resets first-switch latch");
    tick(a,104,{1137,193},false,false,false,ImGuiKey_None,120);
    tick(a,105,{1137,193});
    check(a.island==Island::Music&&a.island_content_pose().kind==Kind::FlipDown&&a.island_content_pose().age==0,
        "positive wheel keeps its flip direction when wrapping Perf to Music");
}
void check_menu_keyboard_focus(){
    UiState s=UiState::defaults();Controller c;
    const auto at=[&](double t,ImVec2 xy={158,255},bool down=false,bool up=false,bool moved=false,
                      ImGuiKey key=ImGuiKey_None,ImGuiKey release=ImGuiKey_None,bool shift=false){
        preview::Frame f;f.ms=t;f.size={1568,715};f.pos=xy;f.pressed=down;f.released=up;f.held=down||moved;f.moved=moved;f.shift=shift;
        if(key!=ImGuiKey_None)f.keys.push_back(key);
        if(release!=ImGuiKey_None)f.released_keys.push_back(release);
        auto out=c.update(f,s);
        for(const auto& e:out)if(e.kind==ActionKind::Set){
            if(const auto* v=std::get_if<bool>(&e.value))s.set(e.field,*v);
            if(const auto* v=std::get_if<int>(&e.value))s.set(e.field,*v);
        }
        c.sync(s);return out;
    };
    const auto key=[&](double t,ImGuiKey k,bool shift=false){return at(t,{158,255},false,false,false,k,ImGuiKey_None,shift);};
    const auto release=[&](double t){return at(t,{158,255},false,false,false,ImGuiKey_None,ImGuiKey_Space);};
    const auto scroll=[&](){return std::get<int>(c.observe(s).at("menu.scroll"));};
    at(0);at(50,{95,196},true);at(66.7,{95,196},false,true);at(1500);
    check(c.visible()&&c.focus.id.empty(),"opening removes the button that previously focused the FAB");
    std::string_view nav[]{"menu.close","menu.tab.0","menu.tab.1"};
    for(int i=0;i<3;++i){key(1550+i*30,ImGuiKey_Tab);check(c.keyboard_focused(nav[i]),"Tab follows mounted DOM siblings, not z-order");}
    check(key(1640,ImGuiKey_Space).empty()&&c.tab==Tab::Visual&&c.keyboard_pressed("menu.tab.1"),"Space arms but does not activate");
    check(release(1700).size()==1&&c.tab==Tab::Control&&!c.keyboard_pressed("menu.tab.1"),"Space keyup produces exactly one action");
    key(1750,ImGuiKey_Q);check(c.tab==Tab::Visual&&c.keyboard_focused("menu.tab.1"),"navigation retains identity across page mounts");
    std::string_view items[]{"menu.tab.2","menu.tab.3","visual.esp","visual.box","visual.skeleton","visual.crosshair",
        "visual.color.0","visual.color.1","visual.color.2","visual.color.3","visual.color.4","visual.color.5","menu.scroll"};
    for(int i=0;i<13;++i){
        key(1800+i*50,ImGuiKey_Tab);check(c.keyboard_focused(items[i]),"Tab skips non-focusable slider and selects invisible/overflow buttons in order");
        if(i==6)check(c.layout(s).scroll==147&&scroll()==0,"Tab autoscroll in same paint; aria thumb later");
        if(i==7)check(scroll()==147,"scroll observation published by next tick");
    }
    key(2500,ImGuiKey_Home);check(scroll()==0,"rail Home is synchronous");
    key(2520,ImGuiKey_DownArrow);check(scroll()==32,"rail ArrowDown uses source 32 logical pixels");
    key(2540,ImGuiKey_End);check(scroll()==147,"rail End is synchronous");
    key(2570,ImGuiKey_Tab,true);check(c.keyboard_focused("visual.color.5"),"Shift Tab reverses sequential focus");
    check(key(2600,ImGuiKey_Enter).size()==1&&s.get(Field::Color)==5,"Enter activates the focused swatch on down");
    key(2630,ImGuiKey_Space);key(2640,ImGuiKey_Tab);
    check(release(2660).empty()&&c.keyboard_focused("menu.scroll"),"Space release does not click after blur");
    key(2700,ImGuiKey_Home);
    at(2740,{1162,430},true);at(2760,{1162,430},false,true);
    check(c.focus.id=="visual.box"&&s.get(Field::Box),"pointer clicking button focuses it without a keyboard outline");
    at(2800,{1266,450},true);at(2820,{1266,628},false,false,true);at(2840,{1266,628},false,true);
    check(c.focus.id=="visual.box"&&scroll()==147,"scrollbar preventDefault preserves offscreen focus through capture");
    check(key(2850,ImGuiKey_Enter).size()==1&&!s.get(Field::Box),"pressed Enter can activate retained offscreen DOM focus");
    key(2900,ImGuiKey_Space);key(2930,ImGuiKey_E);
    check(c.tab==Tab::Control&&c.focus.id.empty()&&release(2950).empty(),"page unmount invalidates old focus and armed release");
    key(3000,ImGuiKey_Tab);check(c.keyboard_focused("control.aim"),"next Tab resumes inside the replacement pane before reveal");
}

void check_perf_content(){
    auto state=UiState::defaults();auto& monitor=state.island_monitor;
    monitor.fps=66;monitor.ping=15;
    const auto short_page=perf_geometry::layout(300,46,monitor,true);
    const auto page=perf_geometry::layout(540,276,monitor,true);
    const auto compact=perf_geometry::layout(300,46,monitor,false);
    check(short_page.plot.h==0&&short_page.ping.y==88&&short_page.rows[2].label.y==58,
          "short flex layout only clamps graph: badge and rows overflow");
    check(page.plot.y==84&&page.plot.h==180&&page.plot.x==100.4375f&&page.rows[0].bar.w==335.5625f,
          "fixed line-height rows and intrinsic left column reserve the remaining graph");
    check(compact.plot.h==20&&compact.plot.w>140&&compact.fps.x==12&&compact.marks.x==278,
          "compact flex has an independent viewport with five items");
    auto high=monitor;high.fps=120;
    check(perf_geometry::layout(540,276,high,true).plot.x>page.plot.x,"external FPS width determines full intrinsic column");
    Controller c;
    const auto at=[&](double ms,ImVec2 xy,bool down=false,bool up=false,bool cancel=false){
        preview::Frame f;f.size={1568,715};f.ms=ms;f.pos=xy;f.pressed=down;f.released=up;f.held=down;f.cancel=cancel;
        auto out=c.update(f,state);c.sync(state);return out;
    };
    const auto is_close=[](const auto& out){return out.size()==1&&out[0].kind==ActionKind::IslandVisibility&&!std::get<bool>(out[0].value);};
    const auto near=[](float a,float b){return std::abs(a-b)<.001f;};
    at(0,{770,110});at(33.3,{770,110},true);at(50,{770,110},false,true);
    check(c.island==Island::Perf&&!c.expanded,"compact PERF deck uses real input");
    at(133.3,{710,38},true);at(150,{710,38},false,true);
    check(c.expanded&&near(c.perf_pose().fill[0],.42f)&&c.perf_pose().fps_scale==1,"mount fills from external state, without an artificial transition");
    check(at(166.7,{580,166}).empty()&&c.hover.kind==HitKind::None,"outside short PERF group does not receive input");
    check(at(183.3,{580,144},true).empty()&&c.pressed.kind==HitKind::Island&&c.expanded,"projected overflow badge captures without closing on down");
    check(is_close(at(200,{580,144},false,true))&&!c.expanded,"overflow press closes on the same native release");
    at(700,{710,38},true);at(716.7,{710,38},false,true);
    check(c.expanded,"reopen PERF after overflow transition");
    at(794.7,{0,500});
    check(near(c.perf_pose().fps_scale,1.35f)&&near(c.perf_pose().fps_angle,-8),"300 per mille CSS jolt keyframe on mount");
    at(980,{0,500});check(c.perf_pose().fps_angle==0,"no lingering CSS forwards fill");
    monitor.fps=40;monitor.cpu=62;monitor.gpu=78;
    check(at(1000,{0,500}).empty()&&near(c.perf_pose().fill[0],.42f)&&near(c.perf_pose().fps_scale,1),"FPS change restarts jolt; MiniBar starts from the old percent");
    at(1078,{0,500});check(near(c.perf_pose().fps_scale,1.35f),"keyed FPS data change reflashes");
    at(1100,{0,500});
    const float expected=std::lerp(.42f,.62f,ease(.2f,.4f,0,.2f,1));
    check(near(c.perf_pose().fill[0],expected),"bar value is eased independently of sampled graph and FPS");
    monitor.cpu=42;at(1100,{0,500});
    check(near(c.perf_pose().fill[0],expected),"reversing width is continuous");
    at(1300,{0,500});
    check(near(c.perf_pose().fill[0],.42f)&&c.perf_pose().fill[1]<.78f,"reversed CSS width settles faster; independent GPU width still animates");
    at(1500,{770,110},true);at(1516.7,{770,110},false,true);
    monitor.cpu=88;at(1800,{0,500});at(1983.3,{710,38},true);at(2000,{710,38},false,true);
    check(c.expanded&&near(c.perf_pose().fill[0],.88f)&&c.perf_pose().fps_scale==1,"reentry binds the latest external value without an old tween");
}

void check_enemy_content(){
    const auto small=enemy_geometry::layout(346.047f,90.125f), large=enemy_geometry::layout(540,276);
    check(small.rows[0].chips[0].y==53&&small.rows[4].chips[0].y==173&&small.bottom==203,
          "wrapped header leaves five full-height rows at narrow width");
    check(large.rows[0].chips[0].y==36.5f&&large.rows[4].chips[0].y==234&&large.rows[0].chips[0].x==284,
          "single-line header and space-between fill the settled sheet");
    check(large.rows[0].chips[3].x==410&&large.rows[0].status.x==470,"grid uses source chip widths and gaps");
    Controller c;UiState state=UiState::defaults();
    const auto at=[&](int n,ImVec2 xy,bool down=false,bool up=false,bool held=false,
                      ImGuiKey key=ImGuiKey_None,ImGuiKey release=ImGuiKey_None,bool moved=false){
        preview::Frame f;f.size={1568,715};f.ms=std::round(n*10000./60)/10;f.pos=xy;f.pressed=down;f.released=up;f.held=held||down;f.moved=moved;
        if(key!=ImGuiKey_None)f.keys.push_back(key);
        if(release!=ImGuiKey_None)f.released_keys.push_back(release);
        auto out=c.update(f,state);c.sync(state);return out;
    };
    const auto expect_cd=[](const auto& out,int row,int chip){
        return out.size()==1&&out[0].kind==ActionKind::Cooldown&&out[0].index==row&&std::get<int>(out[0].value)==chip
            &&out[0].id==enemy_geometry::id(row,chip);
    };
    at(4,{710,38});at(5,{710,38},true);at(6,{710,38},false,true);at(7,{878,138},true);at(8,{878,138},false,true);at(9,{878,138});
    check(at(10,{754,65},true).empty()&&c.hover.id=="enemy.4.cooldown.1","press projected last row before flip settles");
    check(expect_cd(at(11,{754,130},false,true),4,1),"moving chip keeps identity through release");
    for(int i=12;i<32;++i)at(i,{600,400});
    check(at(32,{752,75}).empty()&&c.hover.kind==HitKind::Island,"one pixel outside first chip");
    check(at(33,{753,75}).empty()&&c.hover.kind==HitKind::Cd,"one pixel inside first chip");
    at(41,{765,81},true);
    check(expect_cd(at(42,{765,81},false,true),0,0),"click emits one typed cooldown event");
    check(expect_cd(at(45,{765,81},false,false,false,ImGuiKey_Enter),0,0),"Enter activates on press");
    check(at(48,{765,81},false,false,false,ImGuiKey_Space).empty(),"Space arms without activating");
    at(49,{765,81});at(50,{765,81});
    check(expect_cd(at(51,{765,81},false,false,false,ImGuiKey_None,ImGuiKey_Space),0,0),"Space activates on release");
    check(state.foes[0].cooldown[0]==0,"controller does not mutate the external cooldown");
    state.foes[0].hp=40;state.foes[0].cooldown[0]=4;state.foes[0].respawn=2;at(52,{765,81});
    const auto row=c.enemy_row_pose(0);
    check(row.hp>.8f&&row.opacity==1&&std::abs(c.enemy_chip_pose(0,0).fill-1.f/3)<1e-4f,"external snapshot drives mounted animation targets");
    state.foes[0].cooldown[0]=3;at(53,{765,81});at(83,{765,81});
    check(std::abs(c.enemy_chip_pose(0,0).fill-5.f/12)<.001f,"cooldown bar moves linearly instead of jumping");
    check(std::abs(c.enemy_row_pose(0).hp-.4f)<.001f&&c.enemy_row_pose(0).opacity==.6f,"row opacity and health settle to external state");
    at(85,{765,81},true);at(86,{737,81},false,false,true,ImGuiKey_None,ImGuiKey_None,true);
    const auto cancelled=at(87,{737,81},false,true);
    check(cancelled.size()==1&&cancelled[0].kind==ActionKind::IslandVisibility&&!c.expanded,"chip to ancestor collapses without firing cooldown");
    check(at(88,{765,81},false,false,false,ImGuiKey_None,ImGuiKey_Space).empty(),"unmounted chip cannot receive a stale keyboard release");
}
void check_island_rail_inputs(){
    const auto s=UiState::defaults();
    Controller c;
    preview::Frame f;f.size={1568,715};
    const auto tick=[&](double ms,ImVec2 pos,bool down=false,bool up=false,bool held=false,float wheel=0,ImGuiKey key=ImGuiKey_None){
        f.ms=ms;f.pos=pos;f.pressed=down;f.held=held||down;f.released=up;f.wheel_y=wheel;f.keys.clear();
        if(key!=ImGuiKey_None)f.keys.push_back(key);
        return c.update(f,s);
    };
    const auto app_action=[](const auto& actions,int index){
        return actions.size()==1&&actions[0].kind==ActionKind::AppSelect&&std::get<int>(actions[0].value)==index;
    };
    tick(0,{710,38});tick(83.3,{710,38},true);tick(100,{710,38},false,true);
    check(tick(116.7,{878,138},true).empty()&&c.expanded,"transparent transformed rail does not dismiss on press");
    check(app_action(tick(133.3,{878,138},false,true),1),"rail target remains inside across resize ticks");
    tick(500,{1137,59},true);
    check(app_action(tick(516.7,{1137,59},false,true),0),"settled rail selects Music");
    tick(733.3,{1177,138});
    check(tick(750,{1177,138},true).empty()&&c.pressed.kind==HitKind::Rail,"inside unpressed boundary owns down");
    check(tick(766.7,{1177,138},false,true).empty()&&c.expanded&&c.island==Island::Music,"released outside active shrink is not a click");
    tick(833.3,{1181,138},true);
    check(tick(850,{1181,138},false,true).empty()&&c.expanded,"SVG shadow beyond button is inside the rail but not a button click");
    check(tick(900,{1181,138},false,false,false,-20.f/120).empty(),"small wheel over shadow accumulates");
    check(tick(916.7,{1181,138},false,false,false,-20.f/120).empty()&&c.island==Island::Music,"rail wheel does not publish on receipt");
    check(app_action(tick(925,{1181,138}),1),"rail surface wheel publishes on the next tick");
    check(tick(933.3,{1181,138},false,false,false,-1).empty(),"same-mount rail wheel cooldown");
    tick(950,{700,38},false,false,false,0,ImGuiKey_Escape);
    tick(966.7,{700,38},true);tick(983.3,{700,38},false,true);
    // At the next zero-opacity rail pose the width is still that of the
    // interrupted collapse. Test a clearly interior point of the real button.
    const auto l=c.layout(f.size,s);
    const float rail_x=l.island.x+l.island.w+l.island_scale*(8-80+32);
    const float rail_y=l.island.y+l.island_scale*(4+30);
    // A point at the unshifted button's left during a delayed rail may be
    // occluded by the island, so the shell owns it on DOWN.
    check(tick(1000,{rail_x,rail_y},true).empty()&&c.expanded,"topmost island owns overlap during re-entry");
    tick(1016.7,{rail_x,rail_y},false,false,false,0,ImGuiKey_Escape);
    check(!c.expanded,"Escape unmounts rail");
    Controller d;
    preview::Frame other;other.size={1568,715};
    const auto second=[&](double ms,ImVec2 pos,bool down,bool up,float wheel=0,ImGuiKey key=ImGuiKey_None){
        other.ms=ms;other.pos=pos;other.pressed=other.held=down;other.released=up;other.wheel_y=wheel;other.keys.clear();
        if(key!=ImGuiKey_None)other.keys.push_back(key);
        return d.update(other,s);
    };
    second(50,{710,38},true,false);second(100,{710,38},false,true);
    second(116.7,{878,138},false,false,-1);
    const auto ordered=second(133.3,{878,138},false,false,0,ImGuiKey_Escape);
    check(ordered.size()==2&&ordered[0].kind==ActionKind::AppSelect&&ordered[1].kind==ActionKind::IslandVisibility,
         "accepted rail wheel is published before later Escape closes the rail");
    second(150,{710,38},true,false);second(166.7,{710,38},false,true);
    check(d.rail_slot.value(166.7)==60,"new rail is initialized at the retained app");
}
static void check_island_deck_inputs(){
    const auto s=UiState::defaults();
    // Exact samples of the frozen browser trace; independent of the screenshot renderer.
    Controller c;
    preview::Frame f;f.size={1568,715};
    const auto tick=[&](Controller& target,int i,ImVec2 point,bool press=false,bool release=false,bool held=false,bool escape=false){
        f.ms=std::round(i*10000./60)/10;f.pos=point;f.pressed=press;f.released=release;f.held=held;
        f.keys.clear();if(escape)f.keys.push_back(ImGuiKey_Escape);
        return target.update(f,s);
    };
    for(int i=0;i<=59;++i){
        tick(c,i,{710,38},i==5||i==11||i==17,i==6||i==12||i==18,false,i==57);
        const auto card=c.deck_pose()[1];
        const auto near=[](float a,float b){return std::abs(a-b)<.003f;};
        if(i==6)check(c.expanded&&near(card.opacity,1)&&near(card.transform.x,60),"deck is still visible on expansion receipt");
        if(i==7)check(near(card.opacity,.928971f)&&near(card.transform.x,43.3699f),"independent CSS deck curves");
        if(i==12)check(!c.expanded&&near(card.opacity,.294613f)&&near(card.transform.x,2.149f),"reverse from last painted deck pose");
        if(i==13)check(near(card.opacity,.382824f)&&near(card.transform.x,18.7339f),"shortened reverse deck transition");
        if(i==18)check(c.expanded&&near(card.opacity,.914387f)&&near(card.transform.x,58.8737f),"interrupt a reversing deck");
        if(i==57)check(!c.expanded&&near(card.opacity,0)&&near(card.transform.x,0),"keyboard collapse restores pointer state before visible opacity");
        if(i==58)check(near(card.opacity,.0710291f)&&near(card.transform.x,16.6301f),"deck reappears after settled collapse");
    }
    Controller d;
    ImVec2 pointer{1005,51};
    for(int i=0;i<=44;++i){
        if(i==8)pointer={1005,86};
        if(i==17)pointer={1055,149};
        if(i==37)pointer={1005,103};
        const auto out=tick(d,i,pointer,i==4||i==13||i==42,i==5||i==19||i==43,
            (i>=13&&i<19)||i==4||i==42);
        if(i==5)check(out.empty()&&d.hover.kind==HitKind::None,"rotated deck corner is an actual miss");
        if(i==8)check(d.hover.kind==HitKind::Deck&&d.hover.a==2,"visible rotated upper edge hits PERF");
        if(i==17)check(d.hover.kind==HitKind::None&&d.deck_pose()[1].transform.scale<1,"active survives pointer leave");
        if(i==19)check(out.empty(),"release outside cancels deck click");
        if(i==43){
            check(out.size()==1&&out[0].kind==ActionKind::AppSelect&&std::get<int>(out[0].value)==2,"click emits one typed app-select action");
            const auto deck=d.deck_pose();
            check(deck[0].app==0&&deck[0].transform.x==0&&deck[1].app==1&&deck[1].transform.x==30,"only old front app mounts at identity");
        }
        if(i==44)check(d.deck_pose()[0].transform.x>6&&d.deck_pose()[0].transform.x<7&&
            d.deck_pose()[1].transform.x>38&&d.deck_pose()[1].transform.x<39,"retained and newly mounted cards use distinct clocks");
    }
}
void check_seek_inputs(){
    auto s=UiState::defaults();Controller c;
    s.player.position=22;s.tracks[0].seconds=277.88;
    preview::Frame f;f.size={1568,715};
    const auto tick=[&](double at,ImVec2 pos,bool down=false,bool held=false,bool moved=false,bool up=false,
                        ImGuiKey key=ImGuiKey_None,float wheel=0,bool shift=false,bool cancel=false){
        f.ms=at;f.pos=pos;f.pressed=down;f.held=held;f.moved=moved;f.released=up;f.wheel_y=wheel;f.shift=shift;f.cancel=cancel;
        f.keys.clear();if(key!=ImGuiKey_None)f.keys.push_back(key);
        auto out=c.update(f,s);
        for(const auto& action:out)if(action.kind==ActionKind::SeekCommit)s.player.position=std::get<double>(action.value);
        c.sync(s);
        return out;
    };
    const auto one=[](const auto& out,ActionKind kind){return out.size()==1&&out[0].kind==kind;};
    constexpr ImVec2 surface{710,38}, a{509,325}, b{687,326}, outside{1105,400}, release{716,326};
    tick(16.7,surface,true,true);tick(33.3,surface,false,false,false,true);tick(50,surface);tick(550,a);
    auto out=tick(566.7,a,true,true);
    check(one(out,ActionKind::SeekBegin)&&std::abs(std::get<double>(out[0].value)-39.56)<.02&&c.scrub,"seek down previews immediately once");
    check(s.player.position==22&&tick(583.3,a,false,true).empty(),"seek preview is local; idle held does not repeat");
    check(tick(600,b,false,true,true).empty()&&c.preview_seek<40,"seek move not painted on receipt");
    out=tick(616.7,outside,false,true,true);
    check(one(out,ActionKind::SeekPreview)&&c.preview_seek>206&&c.preview_seek<207,"consecutive seek moves commit in order");
    out=tick(633.3,outside,false,true);
    check(one(out,ActionKind::SeekPreview)&&c.preview_seek==s.tracks[0].seconds,"captured motion outside clamps to duration");
    out=tick(650,release,false,false,false,true);
    check(one(out,ActionKind::SeekCommit)&&!c.scrub&&s.player.position>233&&s.player.position<234,"seek up commits actual release coordinate");
    check(tick(666.7,release).empty(),"release emits no trailing preview");
    check(tick(700,release,false,false,false,false,ImGuiKey_None,-1).empty(),"seek wheel receipt does not commit");
    out=tick(716.7,release,false,false,false,false,ImGuiKey_RightArrow);
    check(out.size()==2&&out[0].kind==ActionKind::SeekCommit&&out[1].kind==ActionKind::SeekCommit&&
        std::abs(std::get<double>(out[0].value)+5-s.player.position)<.001,"keyboard uses the preceding wheel commit");
    check(tick(750,release,false,false,false,false,ImGuiKey_None,1,true).empty()&&tick(766.7,release).empty(),"wheel honors cooldown on receipt");
    const double old=s.player.position;
    tick(833.3,release,false,false,false,false,ImGuiKey_None,1,true);
    out=tick(850,release);
    check(one(out,ActionKind::SeekCommit)&&s.player.position==old+1,"fine wheel commits one second on next sample");
    tick(900,a,true,true);tick(916.7,b,false,true,true);tick(933.3,b,false,true);
    out=tick(950,b,false,true,false,false,ImGuiKey_Escape);
    check(out.size()==2&&out[0].kind==ActionKind::SeekCancel&&out[1].kind==ActionKind::IslandVisibility&&
        !c.scrub&&c.pressed.kind==HitKind::None&&c.focus.kind==HitKind::None,"Escape cancels seek and unmounts capture/focus");
    check(tick(966.7,release,false,false,false,true).empty()&&s.player.position==old+1,"stale up cannot commit after Escape");
    tick(1216.7,surface,true,true);tick(1233.3,surface,false,false,false,true);tick(1250,surface);tick(1733.3,a,true,true);
    out=tick(1750,a,false,false,false,false,ImGuiKey_None,0,false,true);
    check(one(out,ActionKind::SeekCancel)&&!c.scrub&&c.expanded,"focus loss cancels once but leaves the panel open");
    check(tick(1766.7,release,false,false,false,true).empty(),"focus loss suppresses stale up");
    check(one(tick(1783.3,a,true,true),ActionKind::SeekBegin)&&one(tick(1800,release,false,false,false,true),ActionKind::SeekCommit),"new capture succeeds after cancel");
}
void check_seek_motion(){
    SeekMotion m;
    const auto close=[](float a,float b){return std::abs(a-b)<.016f;};
    m.sync(650,633.3,true,true,false);
    auto v=m.pose(650);
    check(v.track_height==10&&v.knob_width==8&&v.angle==0&&v.hovered,"seek down keeps the prior pose in the receipt frame");
    v=m.pose(666.7);
    check(close(v.track_height,10.65625f)&&close(v.knob_width,8.640625f)&&close(v.angle,-1.9644f),"seek press has separate track and knob curves");
    m.sync(750,733.3,false,true,false);
    v=m.pose(750);
    check(close(v.track_height,12.8125f)&&close(v.knob_width,11.75f)&&close(v.angle,-11.2577f),"early release keeps the displayed pose");
    m.sync(800,783.3,true,true,false);
    v=m.pose(816.7);
    check(close(v.track_height,12.234375f)&&close(v.knob_width,10.09375f)&&close(v.angle,-6.2998f),"repress starts at present pose with shortened duration");
    m.sync(833.3,816.7,false,true,false);
    v=m.pose(883.3);
    check(v.knob_width<8&&v.angle>1,"interrupted release overshoots resting geometry");
    v=m.pose(1140);
    check(v.knob_width==8&&v.angle==0&&v.track_height==10,"seek motion settles without drift");
    m.sync(1200,1183.3,false,false,true);
    const auto old=m.pose(1233.3).track_alpha;
    m.sync(1250,1233.3,false,true,true);
    check(m.pose(1250).track_alpha==old&&m.pose(1266.7).track_alpha>old,"hover fade reverses from the last painted tint");
    check(m.pose(1266.7).focus_visible,"focus outline is independent of pointer transitions");
}
void check_seek_overflow(){
    auto s=UiState::defaults();Controller c;
    s.tracks[0].seconds=277.88;s.tracks[0].title="BENEATH THE MASK";
    preview::Frame f;f.size={1568,715};
    const auto tick=[&](double ms,ImVec2 pos,bool down=false,bool up=false){
        f.ms=ms;f.pos=pos;f.pressed=down;f.held=down;f.released=up;
        return c.update(f,s);
    };
    tick(17,{710,38},true);tick(34,{710,38},false,true);tick(50,{710,38});
    tick(600,{461,325});check(c.hover.kind!=HitKind::Seek,"outside transformed knob is a miss");
    const auto began=tick(617,{464,325},true);
    check(began.size()==1&&began[0].kind==ActionKind::SeekBegin&&std::get<double>(began[0].value)==0,
          "knob overflow routes a real pointer down and clamps the seek value");
    const auto ended=tick(634,{464,325},false,true);
    check(ended.size()==1&&ended[0].kind==ActionKind::SeekCommit&&c.expanded,"overflow seek does not collapse the island");
    tick(700,{600,306});check(c.hover.kind!=HitKind::Seek,"above the seek box is a miss");
    tick(717,{600,307});check(c.hover.kind==HitKind::Seek,"upper pixel of the seek box is a hit");
    tick(734,{600,344});check(c.hover.kind==HitKind::Seek,"lower pixel of the seek box is a hit");
    tick(750,{600,345});check(c.hover.kind!=HitKind::Seek,"below the seek box is a miss");
    s.player.position=40;
    tick(767,{464,325});check(c.hover.kind!=HitKind::Seek,"stable coordinate misses when the knob moved away");
    s.player.position=s.tracks[0].seconds;
    tick(784,{767,325});check(c.hover.kind==HitKind::Seek,"right overflow follows the knob to the endpoint");
    tick(800,{769,325});check(c.hover.kind!=HitKind::Seek,"right point outside both transformed children is still a miss");
}
void check_lyrics_motion(){
    LyricsMotion m;
    std::vector<Lyric> lines;
    for(int i=0;i<12;++i)lines.push_back({1.+2*i,"test",{}});
    const auto row=[&](int key,double time){
        for(const auto& r:m.rows(time))if(r.key==key)return r;
        return LyricRowPose{};
    };
    m.sync(0,0,0,lines,0,26);
    check(m.current()==-1&&m.total()==12&&row(0,0).y==56&&row(0,0).opacity==.45f,"pre-roll retains first lyric below center");
    m.sync(17,0,0,lines,0,26);
    check(m.counter_transform(17).x==1&&m.counter_transform(34).x>1,"first post-mount update enables jolt on same key");
    m.sync(100,83,0,lines,9,26);
    check(m.current()==4&&row(4,100).active&&row(4,100).y==28&&row(0,100).key<0,"new keys mount at their target");
    check(m.counter_transform(100).x==1&&m.counter_transform(135).x>1,"counter pulses without shifting its start");
    m.sync(200,183,0,lines,11,26);
    check(row(4,200).y==28&&!row(4,200).active&&row(5,200).active,"kept keys retain pose on the first change frame");
    auto outgoing=row(4,250);
    check(outgoing.y<28&&outgoing.y>0&&outgoing.blur>0&&outgoing.paper_alpha<1,"outgoing row visibly animates");
    m.sync(267,250,0,lines,9,26);
    check(row(4,267).y==outgoing.y&&row(4,267).paper_alpha==outgoing.paper_alpha,"reverse starts at previous presented pose");
    check(row(4,284).y>outgoing.y&&row(4,284).y<28&&row(4,550).y==28,"reverse travels toward target on a shortened clock");
    m.sync(567,550,0,lines,23,26);
    check(row(4,567).key<0&&row(11,567).y==28&&row(11,567).opacity==1,"disjoint jump discards incompatible row keys");
    m.sync(584,567,1,lines,23,26);
    check(row(11,584).y==28&&row(11,584).blur==0,"replaced track does not inherit row transitions");
    m.sync(601,584,1,{},0,26);
    check(m.current()==-1&&m.total()==0&&m.rows(601).front().key<0,"empty external lyrics are safe");

    LyricsMotion color;
    color.sync(0,0,0,lines,1,26);
    color.sync(100,83,0,lines,1.25,26);
    const float brightness=color.segment_levels(116.7)[0];
    check(brightness>.017f&&brightness<.019f,"segment uses default transition-colors bezier, not ease");
    color.sync(133.4,116.7,0,lines,1,26);
    check(color.segment_levels(133.4)[0]==brightness&&color.segment_levels(150)[0]==0,"segment reverses from its previous level on shortened clock");

    UiState s=UiState::defaults();s.lyrics[0]=lines;
    Controller c;c.expanded=true;c.sample=10;c.sync(s);
    check(c.lyrics_motion().current()==-1,"expanded music consumes external initial playback time");
    s.player.position=9;c.sample=30;c.sync(s);
    check(c.lyrics_motion().current()==4&&s.player.position==9,"external playback drives the view without being mutated");
    c.expanded=false;c.sync(s);
    check(c.lyrics_motion().total()==0,"unmount clears old motion");
    c.expanded=true;c.sample=60;c.sync(s);
    check(c.lyrics_motion().current()==4&&c.lyrics_motion().counter_transform(60).x==1,"remount does not replay stale jolt");
}
static void check_compact_music(){
    std::vector<Lyric> lines{{1,"First",{}},{2,"Second",{}},{3,"終わらない day",{}}};
    check(lyric_at(lines,0)==-1&&lyric_at(lines,1)==0&&lyric_at(lines,2.99)==1&&lyric_at(lines,3)==2,
          "one active lyric, inclusive timestamps and no pre-roll lyric");
    CompactLyrics m;
    m.sync(0,0,0);
    check(m.rows(89)[1].opacity==0&&m.rows(130)[1].opacity>0&&m.rows(130)[1].blur>0,
          "compact lyric has delayed entry and sampled blur, not a static text swap");
    m.sync(800,0,1);
    auto stack=m.rows(920);
    check(stack[0].index==0&&stack[0].y<0&&stack[0].blur>0&&stack[1].index==1&&stack[1].opacity>0,
          "only current and outgoing lines coexist during a real transition");
    m.sync(925,0,0);
    check(m.rows(925)[0].index==1&&m.rows(925)[1].index==0&&m.rows(925)[1].opacity==0,
          "reverse restarts keyed enter and exit, not an arbitrary stack of recent text");
    m.sync(940,1,2);
    check(m.rows(940)[0].index==-1&&m.rows(940)[1].index==2&&m.rows(940)[1].opacity==0,
          "track remount discards prior song's outgoing row");
    m.sync(1600,1,1);
    check(m.rows(2119)[0].index==2&&m.rows(2120)[0].index==-1&&m.rows(2120)[1].opacity==1,
          "outgoing key cleaned at 520ms");
    UiState state=UiState::defaults();state.lyrics[0]=lines;state.player.position=3;
    Controller c;c.sample=100;c.sync(state,205);c.sample=200;
    const float width=c.layout({1568,715},state).island.w;
    c.sync(state,0);
    check(c.compact_music_width()==300&&c.layout({1568,715},state).island.w==width,
          "compact width reverses from the displayed width and uses the shared hit layout");
    c.expanded=true;c.sync(state);
    c.sample=240;check(c.mode_jolt().x>1,"svg jolt begins on mount");
    state.player.mode=PlaybackMode::One;c.sync(state);
    check(c.mode_jolt().x==1,"external mode update remounts the icon without mutating playback state");
    c.sample=318;check(std::abs(c.mode_jolt().x-1.35f)<.001f,"mode jolt reaches the source 30 percent keyframe");
}
static void check_music_header_motion(){
    auto s=UiState::defaults();Controller c;
    const auto near=[](float a,float b){return std::abs(a-b)<.0002f;};
    c.sync(s);
    check(c.music_title_pose().opacity==1&&c.equalizer_pose(0).scale_y==.25f,"initial title snaps; paused EQ is quarter-height");
    c.sample=100;s.player.track=1;s.track_direction=1;c.sync(s);
    check(c.music_title_pose().x==40&&c.music_title_pose().opacity==0&&c.music_cover_pose().angle==10,
          "forward track commit mounts both groups at their source start poses");
    c.sample=116.7;
    check(near(c.music_title_pose().scale,.48187f)&&near(c.music_cover_pose().opacity,.25458f),"forward sampled easing matches DOM keyframes");
    c.sample=200;s.player.track=0;s.track_direction=-1;c.sync(s);
    check(c.music_title_pose().x==-40&&c.music_cover_pose().angle==-20,"reverse remount replaces—not blends from—the interrupted title and cover");
    c.sample=700;
    check(c.music_title_pose().x==0&&c.music_cover_pose().scale==1,"final fill settles after both durations");
    s.player.playing=true;c.sync(s);
    check(c.equalizer_pose(0).scale_y==.2f&&c.equalizer_pose(1).skew==0&&c.equalizer_pose(1).scale_y==1,
          "delayed equalizer columns without backwards fill are full height and unskewed");
    c.sample=850;check(c.cover_drift()>0&&near(c.cover_star_angle(),13.5f)&&c.equalizer_pose(1).skew==-12,"playing samples independent cover, star and EQ clocks");
    c.sample=6700;check(c.cover_drift()==1,"six-second cover drift reaches the far endpoint");
    c.sample=12700;check(c.cover_drift()==0,"cover drift alternates back to base");
    c.expanded=true;c.sync(s);
    check(c.cover_star_angle()==0&&c.equalizer_pose(0).scale_y==.2f&&c.music_title_pose().opacity==0,
          "expanding mounts new playback animations and replays the current song key");
    c.sample=12800;s.player.playing=false;c.sync(s);
    check(c.cover_drift()==0&&c.equalizer_pose(0).scale_y==.25f,"pause removes playback animations");
}
static void check_reset_dialog(){
    namespace reset=reset_dialog;
    using K=HitKind;
    const auto r=reset::layout({1568,715});
    check(r.w==560&&r.h==306.1875f&&r.y==204.40625f,"reset layout follows source line boxes");
    check(reset::layout({16,24}).w>0,"small viewport still gives an invertible modal transform");
    const auto hit=[&](double t,ImVec2 p){
        return reset::hit(reset::plane(r,t,1).transform,{},p,nav_motion::pixel(p,1));
    };
    const auto a=reset::plane(r,66.7,1);
    check(a.opacity>.47f&&a.opacity<.48f,"slashIn retains the intermediate opacity");
    check(hit(66.7,{200,350})==K::ModalPaper&&hit(340,{200,350})==K::Backdrop,"moving paper receives events at presented position");
    check(hit(116.7,{800,475})==K::ModalYes&&hit(340,{800,475})!=K::ModalYes,"moving YES has its own position");
    check(hit(340,{877,450})==K::ModalPaper&&hit(340,{880,450})==K::ModalYes,"rotated YES adjacent edge");
    check(hit(340,{1066,334})==K::ModalPaper&&hit(340,{1120,334})==K::Backdrop,"red wing is an interactive descendant");
    check(!reset::backdrop_click(K::ModalYes,K::ModalPaper)&&reset::backdrop_click(K::ModalPaper,K::Backdrop)
        &&reset::backdrop_click(K::Backdrop,K::ModalNo),"click dispatch uses both endpoint branches");

    // RESET stays focused on mount. A redundant Enter must not commit any
    // setting or restart the DOM-equivalent entrance clock.
    const auto state=UiState::defaults();Controller c;preview::Frame f;f.size={1568,715};
    c.phase=Phase::Open;c.tab=Tab::Settings;c.modal=true;c.modal_at=100;
    c.focus={K::Option,static_cast<int>(Field::Count),0,{},"settings.reset"};
    f.ms=170;f.keys={ImGuiKey_Enter};
    check(c.update(f,state).empty()&&c.modal&&c.modal_at==100,"redundant keyboard RESET preserves a single mounted dialog");
}
static void check_toast(){
    using namespace toast_motion;
    State toast;
    toast.flash(Message::ThemeChanged,833.3);toast.flash(Message::ThemeChanged,966.7);
    toast.flash(Message::AllReset,1200);
    check(toast.age(1200)>366.6&&toast.message()==Message::AllReset,"label replacement preserves toast mount");
    toast.advance(2133.3);
    check(toast.message()==Message::AllReset,"badge is present on the exact deadline frame");
    toast.advance(2150);
    check(toast.message()==Message::None,"earliest of independent clears dismisses current message");
    toast.flash(Message::ThemeChanged,2166.7);toast.advance(2283.3);
    check(toast.message()==Message::None,"stale timer clears a remounted badge");
    toast.flash(Message::AllReset,2600);
    check(toast.message()==Message::AllReset&&toast.age(2600)==0,"fresh mount restarts pop");
    const auto r=layout({1568,715},Message::AllReset);
    const auto th=layout({1568,715},Message::ThemeChanged);
    check(r.w==298.03125f&&th.w==440.40625f&&r.h==84&&r.y==128.6875f,"toast uses locked CSS metrics");
    const auto m=pose(r,300);
    check(std::abs(m.transform.b-std::sin(-12*nav_motion::rad))<.0001f&&m.opacity==1,"individual rotate adds to pop's final rotate");
    check(pose(r,0).opacity==0&&pose(r,16.7).opacity>.07f&&pose(r,16.7).opacity<.08f,"retain real intermediate opacity");
}
static void check_target_portal(){
    namespace dm=dropdown_motion;
    using K=HitKind;
    const auto host=dm::portal({1068,458,149,34});
    const Rect second=dm::item(host,1);
    const ImVec2 edge{970,562};
    const auto hit=[&](double t){return nav_motion::intersects(second,nav_motion::inverse(dm::pose(second,1,t,1,0).transform,nav_motion::pixel(edge,1)));};
    check(dm::pose(second,1,33.333,1,0).opacity==0&&hit(33.333)&&!hit(240),"delayed transparent option owns its transformed left edge");
    check(dm::pose(second,1,70,1,0).opacity>0&&dm::pose(second,1,70,1,0).opacity<1,"keep intermediate option frames");
    check(dm::pose(second,1,240,1,0).transform.c==0,"forwards fill supersedes inline rotate");

    auto s=UiState::defaults();Controller c;preview::Frame f;f.size={1568,715};
    c.phase=Phase::Open;c.tab=Tab::Control;c.scroll=200;
    const auto step=[&](double at,ImVec2 xy,bool down=false,bool up=false,bool held=false){
        f.ms=at;f.pos=xy;f.pressed=down;f.released=up;f.held=held;return c.update(f,s);
    };
    const ImVec2 trigger{1110,460};
    step(1200,trigger);step(1216.667,trigger,true,false,true);step(1233.333,trigger,false,true);
    check(c.dropdown&&c.dropdown_arrow()==0,"portal mounts with its initial visual pose");
    const Rect r=c.dropdown_item(1);
    const ImVec2 p{r.x-54,r.y+20};
    step(1250,p);step(1266.667,p,true,false,true);
    check(c.dropdown&&c.pressed.kind==K::DropdownItem&&c.pressed.a==1,"transparent staggered option receives the press");
    const auto choose=step(1283.333,p,false,true);
    check(!c.dropdown&&choose.size()==1&&choose[0].kind==ActionKind::Set&&choose[0].field==Field::Target&&
        std::get<int>(choose[0].value)==1&&s.get(Field::Target)==0,"target mode action on matching release, no direct state mutation");
    check(c.focus.kind!=K::DropdownItem,"unmounted item no longer owns keyboard focus");
    step(1460,trigger);step(1480,trigger,true,false,true);step(1500,trigger,false,true);
    check(c.dropdown,"can reopen after a selection");
    const auto a=c.dropdown_item(0);
    const ImVec2 gap{a.x+100,a.y+42};
    step(1890,gap);step(1900,gap,true,false,true);
    check(c.dropdown&&c.pressed.kind==K::DropdownSurface&&step(1920,gap,false,true).empty(),"portal gap is not the backdrop");
    const ImVec2 outside{1158,319};
    check(step(1940,outside,true,false,true).empty()&&!c.dropdown,"backdrop dismisses on down");
    check(step(1960,outside,false,true).empty(),"dismissal does not click through");
    step(1980,trigger);step(2000,trigger,true,false,true);step(2020,trigger,false,true);
    check(c.dropdown,"fresh press opens again");
    f.size={1569,715};step(2040,trigger);
    check(!c.dropdown,"viewport resize unmounts portal");

    f.size={1568,715};step(2060,trigger);step(2080,trigger,true,false,true);step(2100,trigger,false,true);
    check(c.dropdown,"reopen before keyboard interruption");
    const auto first=c.dropdown_item(0);
    const ImVec2 inside{first.x+100,first.y+20};
    const ImVec2 gap_after{inside.x,first.y+42};
    step(2510,inside);step(2530,inside,true,false,true);step(2550,gap_after,false,true);
    check(c.dropdown&&c.focus.id==dm::id(0),"releasing in the gap retains the option focus without selection");
    f.keys={ImGuiKey_Tab};step(2570,gap_after);
    check(c.focus.id==dm::id(1),"Tab stays within the mounted portal");
    f.keys={ImGuiKey_Space};step(2590,gap_after);
    check(c.keyboard_pressed(dm::id(1)),"Space arms the focused option");
    f.keys={ImGuiKey_Q};const auto page=step(2610,gap_after);
    check(c.tab==Tab::Visual&&!c.dropdown&&c.focus.id.empty()&&!c.keyboard_pressed(dm::id(1))&&
        page.size()==1&&page.front().kind==ActionKind::TabSelect,"switching page removes the focused portal without selecting");
    f.keys.clear();f.released_keys={ImGuiKey_Space};
    check(step(2630,gap_after).empty(),"a released key cannot select a removed option");
    f.released_keys.clear();f.keys={ImGuiKey_Tab};step(2650,gap_after);
    check(c.focus.id=="island.app.2","Tab after portal removal wraps to the island instead of the replacement rows");
}
static void check_shortcut(){
    namespace sm=shortcut_motion;
    auto s=UiState::defaults();Controller c;preview::Frame f;f.size={1568,715};
    c.phase=Phase::Open;c.tab=Tab::Control;c.scroll=200;
    const auto step=[&](double at,ImVec2 xy,bool down=false,bool up=false,bool held=false){
        f.ms=at;f.pos=xy;f.pressed=down;f.released=up;f.held=held;return c.update(f,s);
    };
    const ImVec2 center{1105,604},edge{1105,588};
    step(1200,edge);check(c.hover.id!=sm::id,"cold shortcut excludes the upper edge");
    step(1220,center);step(1420,center);
    check(c.shortcut_hover(1420).y==-2,"shortcut hover lifts the hitbox");
    step(1430,edge,true,false,true);check(c.pressed.id==sm::id&&!c.shortcut,"lifted edge accepts down without acting");
    step(1460,center,false,false,true);
    check(step(1480,center,false,true).empty()&&c.shortcut&&c.shortcut_opacity()==1,"release mounts the blink without publishing a preset");
    f.keys={ImGuiKey_A};check(step(1500,center).empty()&&c.shortcut&&c.keyboard_focused(sm::id),
        "ordinary keys update focus modality without binding a preset");
    f.keys.clear();step(1605,center);check(c.shortcut_opacity()>.3f&&c.shortcut_opacity()<1,"blink exposes intermediate opacity");
    step(1730,center);check(std::abs(c.shortcut_opacity()-.3f)<1e-5f,"blink halfway point");
    step(1980,center);check(c.shortcut_opacity()==1,"blink returns to full opacity at cycle boundary");
    f.keys={ImGuiKey_Enter};auto a=step(2000,center);
    check(!c.shortcut&&a.size()==1&&a[0].field==Field::Shortcut&&std::get<int>(a[0].value)==1&&
          s.get(Field::Shortcut)==0,"Enter emits a typed preset change without touching external state");
    s.set(Field::Shortcut,5);
    f.keys={ImGuiKey_Space};check(step(2020,center).empty()&&!c.shortcut,"Space down does not activate shortcut");
    f.keys.clear();f.released_keys={ImGuiKey_Space};step(2040,center);
    check(c.shortcut&&c.shortcut_opacity()==1,"Space release restarts the blink");
    f.released_keys.clear();f.keys={ImGuiKey_Enter};a=step(2060,center);
    check(!c.shortcut&&a.size()==1&&std::get<int>(a[0].value)==0,"last external preset wraps to first");
    step(2080,center);f.keys={ImGuiKey_Space};step(2100,center);
    f.keys={ImGuiKey_Q};step(2120,center);
    check(c.tab==Tab::Visual&&!c.shortcut&&!c.keyboard_pressed(sm::id),"page unmount clears the armed key and blink");
    f.keys.clear();f.released_keys={ImGuiKey_Space};check(step(2140,center).empty(),"stale Space release cannot publish");
}
int main(){
    try{
        check_toast();
        check_target_portal();
        check_shortcut();
        check_reset_dialog();
        check_seek_motion();
        check_lyrics_motion();
        check_compact_music();
        check_music_header_motion();
        check_seek_overflow();
        check_seek_inputs();
        check_island_effect_tick();
        check_island_content_motion();
        check_enemy_content();
        check_perf_content();
        check_menu_keyboard_focus();
        check_island_rail_inputs();
        check_island_deck_inputs();
        check_drag_commit();
        check_demo_layout();
        check_nav_motion();
        check_touch_fab_labels();
        check_mobile_shell();
        check_nav_outer_hit();
        check_pane_reveal();
        check_expanded_island_blank_dismiss();
        check_outside_tap_dismiss();
        check_menu_close_timers();
        check_close_feedback();
        check_opening_burst();
        check_header_entrance();
        check_page_layers();
        check_scroll_and_unmount();
        check_slider_resizes_its_track();
        check_slider_pose();
        check_slider_wheel();
        check_slider_edge();
        check_background_cover();
        check_panel_vignette();
        check_settings_scope();
        UiState s=UiState::defaults();Controller c;
        preview::Frame f;f.size={1568,715};f.pos={96,196};
        auto frame=[&](double at,ImVec2 xy,bool down=false,bool up=false,bool held=false){
            f.ms=at;f.pos=xy;f.pressed=down;f.released=up;f.held=held;return c.update(f,s);};
        frame(0,{96,196});frame(50,{96,196},true,false,true);
        auto opened=frame(66.7,{96,196},false,true);check(opened.size()==1&&opened[0].id=="menu.visible","FAB action");
        frame(1500,{0,0});check(c.phase==Phase::Open,"phase");
        auto hits=c.hits(c.layout(f.size,s),s);
        auto sw=*std::find_if(hits.begin(),hits.end(),[](const Hit& h){return h.id=="visual.box";});
        const ImVec2 a{sw.rect.x+.5f,sw.rect.y+sw.rect.h/2},b{sw.rect.x-.5f,a.y};
        frame(1530,b,true,false,true);check(frame(1547,b,false,true).empty(),"outside edge");
        frame(1563,a,true,false,true);frame(1580,b,false,false,true);check(frame(1597,b,false,true).empty(),"cancel on release outside");
        frame(1613,a,true,false,true);auto action=frame(1630,a,false,true);
        check(action.size()==1&&action[0].kind==ActionKind::Set&&action[0].field==Field::Box&&std::get<bool>(action[0].value),"typed action at inside edge");
        check(!s.get(Field::Box),"controller must not mutate externally owned state");
        s.set(Field::Box,1);c.sync(s);check(std::get<bool>(c.observe(s).at("visual.box")),"external state reflected");
        frame(1647,a,true,false,true);auto back=frame(1664,a,false,true);
        check(back.size()==1&&!std::get<bool>(back[0].value),"rapid reversal");
        const auto& tr=c.springs[static_cast<size_t>(Field::Box)];const auto before=tr.value(f.ms,.5f,1.8f,.5f,1);
        s.set(Field::Box,0);c.sync(s);check(c.springs[static_cast<size_t>(Field::Box)].from==before,"reversal uses current value");
        s.set(Field::Scale,999);check(s.get(Field::Scale)==120,"external validation");
        std::cout<<"background cover, drag commit, pane mask/reveal, edge, cancellation, typed UI actions, external state, slider pose/wheel and tween reversal OK\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
