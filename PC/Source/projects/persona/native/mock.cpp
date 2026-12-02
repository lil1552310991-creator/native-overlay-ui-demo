#include "nav_motion.hpp"
#include "page_motion.hpp"
#include "menu_motion.hpp"
#include "reset_dialog.hpp"
#include "dropdown_motion.hpp"
#include "shortcut_motion.hpp"
#include "toast_motion.hpp"
#include "persona.hpp"
#include "mock_playback.hpp"
#include "island_content_geometry.hpp"
#include "enemy_geometry.hpp"
#include "perf_geometry.hpp"
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

namespace persona {
namespace {
using F=Field;
using A=ActionKind;
int integer(preview::Value v){return std::holds_alternative<bool>(v)?std::get<bool>(v):std::get<int>(v);}
std::vector<std::string> cells(const std::string& line){
    std::istringstream in(line);std::vector<std::string> out;std::string s;
    while(std::getline(in,s,'\t'))out.push_back(std::move(s));
    return out;
}
// Optional local-file output retained by the independent example. Silent replay
// runs the same MockPlayback but does not open any media device.
class Audio {
    static constexpr auto alias=L"persona_mock_audio";
    bool active_=false,opened_=false;
    int track_=-1,volume_=-1;
    std::filesystem::path assets_;
    MCIERROR send(const std::wstring& s) const {return mciSendStringW(s.c_str(),nullptr,0,nullptr);}
    void close(){if(opened_)send(std::wstring(L"close ")+alias);opened_=false;track_=volume_=-1;}
    bool open(int track){
        if(opened_&&track==track_)return true;
        close();
        const auto path=(assets_/("song-"+std::to_string(track+1)+".mp3")).wstring();
        if(send(L"open \""+path+L"\" type mpegvideo alias "+alias))return false;
        opened_=true;track_=track;
        send(std::wstring(L"set ")+alias+L" time format milliseconds");return true;
    }
    void set_gain(double gain){
        const int value=static_cast<int>(std::lround(gain*1000));
        if(opened_&&value!=volume_){
            send(std::wstring(L"setaudio ")+alias+L" volume to "+std::to_wstring(value));volume_=value;
        }
    }
public:
    Audio(const std::filesystem::path& p,bool on):active_(on),assets_(p){}
    ~Audio(){close();}
    std::string apply(std::span<const SampleAudioCommand> commands,double gain){
        if(!active_)return {};
        using K=SampleAudioCommand::Kind;
        for(const auto& op:commands){
            if(op.kind==K::Load){close();continue;}
            if(op.kind==K::Pause){if(opened_)send(std::wstring(L"pause ")+alias);continue;}
            if(op.kind==K::Seek&&!op.resume&&!opened_)continue;
            if(!open(op.track))return "AUDIO UNAVAILABLE";
            set_gain(op.gain);
            const bool play=op.kind==K::Play||op.resume;
            const std::wstring cmd=std::wstring(play?L"play ":L"seek ")+alias+
                (play?L" from ":L" to ")+std::to_wstring(std::llround(op.position*1000));
            if(send(cmd)){close();return "PLAYBACK ERROR";}
        }
        set_gain(gain);
        return {};
    }
};

class Mock final : public preview::View {
    Controller controller_;
    UiState state_=UiState::defaults();
    MockPlayback playback_{state_};
    Painter painter_;
    Audio audio_;
    std::vector<preview::Event> events_;
    std::mt19937 rng_{0xc0ffee};
    double perf_=500,main_perf_=500,foes_=1000;
    bool audible_=false;

    double random(){return std::generate_canonical<double,32>(rng_);}
    void metrics(Performance& m){
        auto drift=[&](int v,int span,int lo,int hi){return std::clamp(v+static_cast<int>(std::lround((random()-.5)*span)),lo,hi);};
        m.fps=drift(m.fps,14,28,120);m.cpu=drift(m.cpu,12,10,97);m.gpu=drift(m.gpu,10,10,99);m.ping=drift(m.ping,30,8,220);
        m.memory=std::round(std::clamp(m.memory+(random()-.5)*.08,1.2,3.8)*100)/100;
        std::rotate(m.history.begin(),m.history.begin()+1,m.history.end());m.history.back()=std::min(95.f,.75f*m.fps);
    }
    void tick(const preview::Frame& f){
        if(f.ms>=perf_){metrics(state_.island_monitor);perf_=f.ms+500;}
        if(controller_.tab==Tab::Monitor&&controller_.visible()){
            if(f.ms>=main_perf_){metrics(state_.main_monitor);main_perf_=f.ms+500;}}
        else main_perf_=f.ms+500;
        if(f.ms>=foes_){
            for(auto& e:state_.foes){
                for(auto& x:e.cooldown)x=std::max(0,x-1);
                if(e.respawn>0){if(--e.respawn==0)e.hp=100;continue;}
                if(random()<.18){auto k=std::min(2,int(random()*3));if(!e.cooldown[k])e.cooldown[k]=e.limit[k];}
                e.hp=std::clamp(e.hp+int(std::lround((random()-.55)*10)),0,100);
                if(!e.hp)e.respawn=20+e.level;
            }
            foes_=f.ms+1000;
        }
        playback_.advance(f.ms);
    }
    void apply(const UiAction& e){
        switch(e.kind){
        case A::Set: state_.set(e.field,integer(e.value));break;
        case A::Reset: state_.options=UiState::defaults().options;break;
        case A::Cooldown:{auto& r=state_.foes.at(e.index);const auto index=std::get<int>(e.value);
            auto& t=r.cooldown.at(index);t=t?0:r.limit.at(index);break;}
        default:playback_.accept(e);break;
        }
        if(audible_&&state_.get(F::Sound)&&((e.kind==A::Set&&spec(e.field).flag)||e.kind==A::TabSelect))
            MessageBeep(MB_OK);
        events_.push_back({"ui_action",e.id,e.value});
        if(e.kind==A::PanelMove||e.kind==A::FabMove)events_.push_back({"ui_action",e.id+".y",e.second});
    }
public:
    Mock(preview::AssetLoader& loader,const std::filesystem::path& assets,bool audible,bool draw_background,preview::PersonaLayout mode):
        controller_(mode),painter_(loader,assets,draw_background),audio_(assets,audible),audible_(audible){
        std::ifstream f(assets/"tracks.tsv",std::ios::binary);std::string line;
        for(int i=0;i<5;++i){
            if(!std::getline(f,line))throw std::runtime_error("local track catalogue missing/incomplete");
            const auto t=cells(line);if(t.size()!=5)throw std::runtime_error("invalid track catalogue");
            state_.tracks[i]={t[0],t[1],std::stod(t[2]),std::stof(t[3]),std::stof(t[4])};
            std::ifstream l(assets/("song-"+std::to_string(i+1)+".tsv"),std::ios::binary);
            while(std::getline(l,line)){const auto v=cells(line);if(v.size()>=2)state_.lyrics[i].push_back({std::stod(v[0]),v[1],v.size()>2?v[2]:""});}
        }
    }
    void frame(const preview::Frame& f,ImDrawList& list) override {
        tick(f);
        for(const auto& e:controller_.update(f,state_))apply(e);
        if(auto error=audio_.apply(playback_.take_commands(),playback_.gain());!error.empty())
            playback_.failed(std::move(error));
        controller_.sync(state_,painter_.compact_lyric_advance(state_));
        painter_.draw(list,f.size,controller_,state_);
    }
    preview::Fields observe() const override {return controller_.observe(state_);}
    preview::Fields inspect() const override {
        const auto layout=controller_.layout(state_);
        preview::Fields result{
            {"island.size.width",double(layout.island.w)/layout.island_scale},
            {"island.size.height",double(layout.island.h)/layout.island_scale},
            {"island.size.scale",double(layout.island_scale)},
        };
        if(controller_.island==Island::Music)result.merge(playback_.inspect());
        result.emplace("menu.phase",static_cast<int>(controller_.phase));
        if(controller_.visible()){
            result.emplace("menu.layout.panel_scale",double(layout.panel_scale));
            result.emplace("menu.layout.panel_x",double(layout.panel.x));
            result.emplace("menu.layout.panel_y",double(layout.panel.y));
            result.emplace("menu.layout.row_scroll",double(layout.scroll));
            for(size_t i=0;i<layout.rows.size();++i){
                const auto& box=layout.rows[i];
                const auto index=page_motion::source_row_index(controller_.tab,i);
                const auto pose=page_motion::row(box,controller_.sample-controller_.page_at,index,
                    controller_.entering(),controller_.menu_speed());
                const auto id="menu.layout.row."+std::to_string(i);
                result.emplace(id+".source_index",static_cast<int>(index));
                result.emplace(id+".x",double(box.x));result.emplace(id+".y",double(box.y));
                result.emplace(id+".w",double(box.w));result.emplace(id+".h",double(box.h));
                result.emplace(id+".motion.a",double(pose.transform.a));
                result.emplace(id+".motion.b",double(pose.transform.b));
                result.emplace(id+".motion.c",double(pose.transform.c));
                result.emplace(id+".motion.d",double(pose.transform.d));
                result.emplace(id+".motion.x",double(pose.transform.x));
                result.emplace(id+".motion.y",double(pose.transform.y));
                result.emplace(id+".opacity",double(pose.opacity));
            }
        }
        if(controller_.fab_mounted()){
            const auto ink=controller_.fab_ink();
            result.emplace("menu.fab.age",controller_.fab_age());
            result.emplace("menu.fab.ink.scale",double(ink.scale));
            result.emplace("menu.fab.ink.angle",double(ink.angle));
            result.emplace("menu.fab.pointer",controller_.phase==Phase::Minimized);
        }
        if(controller_.visible()){
            const auto age=controller_.sample-controller_.page_at;
            const auto card=nav_motion::card(age,290);
            const auto affine=[&](const std::string& id,const nav_motion::Affine& m){
                result.emplace(id+".a",double(m.a));result.emplace(id+".b",double(m.b));
                result.emplace(id+".c",double(m.c));result.emplace(id+".d",double(m.d));
                result.emplace(id+".x",double(m.x));result.emplace(id+".y",double(m.y));
            };
            const auto sheet=controller_.menu_sheet_at(layout,controller_.sample);
            affine("menu.sheet",sheet.transform);
            result.emplace("menu.sheet.age",controller_.window_animation_age());
            result.emplace("menu.sheet.opacity",double(sheet.opacity));
            result.emplace("menu.sheet.brightness",double(sheet.brightness));
            result.emplace("menu.sheet.contrast",double(sheet.contrast));
            result.emplace("menu.sheet.mount_age",controller_.menu_mount_age(controller_.sample));
            const auto feedback=controller_.menu_close_feedback();
            affine("menu.close.feedback",nav_motion::compose(nav_motion::shift(feedback.x,feedback.y),
                nav_motion::scale_rotate(feedback.scale,feedback.scale,feedback.angle)));
            result.emplace("menu.close.feedback.ring",double(feedback.ring));
            result.emplace("menu.close.feedback.hover",feedback.hovered);
            result.emplace("menu.close.feedback.active",feedback.active);
            {
                const auto age=controller_.menu_mount_age(controller_.sample);
                const auto speed=controller_.menu_speed();
                const auto boxes=painter_.menu_header_boxes();
                for(const bool tag:{false,true}){
                    const auto id=std::string(tag?"menu.header.tag":"menu.header.title");
                    const auto pose=tag?menu_motion::header_tag(age,speed):menu_motion::header_title(age,speed);
                    const auto box=tag?boxes.tag:boxes.title;
                    affine(id+".css",pose.transform);
                    affine(id+".pose",menu_motion::header_matrix(box,pose.transform,tag));
                    result.emplace(id+".width",double(box.w));
                    result.emplace(id+".height",double(box.h));
                    result.emplace(id+".opacity",double(pose.opacity));
                }
            }
            if(controller_.phase==Phase::Opening){
                const auto age=controller_.sample-controller_.phase_at;
                result.emplace("menu.burst.age",age);
                result.emplace("menu.burst.speed",double(controller_.menu_speed()));
                const auto size=ImGui::GetIO().DisplaySize;
                for(int i=0;i<3;++i){
                    const auto pose=menu_motion::burst(size,age,controller_.menu_speed(),i==1);
                    const auto id="menu.burst."+std::to_string(i);
                    result.emplace(id+".opacity",double(pose.opacity));
                    for(size_t j=0;j<pose.outline.size();++j){
                        const auto key=id+".point."+std::to_string(j);
                        result.emplace(key+".x",double(pose.outline[j].x));
                        result.emplace(key+".y",double(pose.outline[j].y));
                    }
                }
            }
            if(controller_.phase==Phase::Closing)for(int i=0;i<3;++i){
                affine("menu.close.band."+std::to_string(i),menu_motion::band(i,ImGui::GetIO().DisplaySize,
                    controller_.window_animation_age(),controller_.menu_speed()));
            }
            if(controller_.phase!=Phase::Closing){
                const auto win=controller_.menu_window_pose();
                affine("menu.window.intro",win.transform);
                result.emplace("menu.window.intro.opacity",double(win.opacity));
            }
            for(int i=0;i<4;++i){
                const auto pose=controller_.menu_nav_pose(i);
                const auto id="menu.nav.button."+std::to_string(i);
                affine(id+".intro",pose.intro.transform);
                result.emplace(id+".intro.opacity",double(pose.intro.opacity));
                result.emplace(id+".translate_x",double(pose.translate_x));
                result.emplace(id+".scale",double(pose.scale));
                result.emplace(id+".shadow.offset",double(pose.shadow_offset));
                result.emplace(id+".shadow.a",static_cast<int>((pose.shadow>>IM_COL32_A_SHIFT)&255u));
                result.emplace(id+".shadow.rgb",static_cast<int>(pose.shadow&0x00ffffffu));
            }
            const auto incoming=controller_.incoming_page(controller_.sample);
            affine("menu.page.in.pose",incoming.transform);
            result.emplace("menu.page.in.opacity",double(incoming.opacity));
            result.emplace("menu.page.in.blur",double(incoming.blur));
            const auto outgoing=controller_.outgoing_tab();
            result.emplace("menu.page.out.tab",outgoing?static_cast<int>(*outgoing):-1);
            if(outgoing){
                const auto age_out=controller_.outgoing_page_age();
                const auto old=page_motion::outgoing(age_out,controller_.menu_speed());
                affine("menu.page.out.pose",old.transform);
                result.emplace("menu.page.out.age",age_out);
                result.emplace("menu.page.out.opacity",double(old.opacity));
                result.emplace("menu.page.out.blur",double(old.blur));
            }
            result.emplace("menu.page.rail.capture",controller_.pressed.kind==HitKind::Scroll);
            for(size_t i=0;i<std::min(size_t{2},layout.rows.size());++i){
                const auto r=layout.rows[i];
                const auto pose=page_motion::row(r,age,page_motion::source_row_index(controller_.tab,i),controller_.entering(),controller_.menu_speed());
                const auto id="menu.page.row."+std::to_string(i);
                result.emplace(id+".opacity",double(pose.opacity));
                result.emplace(id+".skew",double(pose.transform.c));
                result.emplace(id+".translate_x",double(pose.transform.x)+double(pose.transform.c)*(r.y+r.h/2));
            }
            result.emplace("menu.nav.mount_age",age);
            affine("menu.nav.paper",card.paper);
            for(size_t i=0;i<card.labels.size();++i){
                const auto id="menu.nav.label."+std::to_string(i);
                result.emplace(id+".x",double(card.labels[i].x));
                result.emplace(id+".opacity",double(card.labels[i].opacity));
            }
            result.emplace("menu.nav.glint.left",double(card.glint_left));
            result.emplace("menu.nav.wedge.x",double(card.wedge.x));
            result.emplace("menu.nav.wedge.opacity",double(card.wedge.opacity));
            const auto from=controller_.nav_from();
            if(from&&*from!=controller_.tab){
                const auto hop=nav_motion::hop(*from,controller_.tab,age,controller_.menu_speed());
                result.emplace("menu.nav.hop.from",static_cast<int>(*from));
                result.emplace("menu.nav.hop.dash",double(hop.dash));
                result.emplace("menu.nav.hop.line_alpha",double(hop.line_alpha));
                result.emplace("menu.nav.hop.head_alpha",double(hop.head_alpha));
                affine("menu.nav.hop.head",hop.head);
            }
        }
        const auto content=controller_.island_content_pose();
        const auto content_projection=island_content::project(content,layout.island.w/layout.island_scale,layout.island.h/layout.island_scale);
        constexpr const char* names[]={"appIn","isFlipD","isFlipU"};
        result.emplace("island.content.animation",std::string(names[static_cast<int>(content.kind)]));
        result.emplace("island.content.age",std::min(content.age,content.duration));
        result.emplace("island.content.duration",content.duration);
        result.emplace("island.content.opacity",double(content.opacity));
        result.emplace("island.content.blur",double(content.blur));
        result.emplace("island.content.translate_y",double(content.translate_y));
        result.emplace("island.content.cos",double(content_projection.cosine));
        result.emplace("island.content.perspective_y",double(content_projection.perspective_y));
        if(controller_.expanded){
            const auto rail=controller_.island_rail_pose();
            result.emplace("island.rail.opacity",double(rail.opacity));
            result.emplace("island.rail.slide_x",double(rail.slide_x));
            result.emplace("island.rail.shear",double(rail.shear));
            for(size_t i=0;i<rail.buttons.size();++i){
                const auto id="island.rail.button."+std::to_string(i);
                result.emplace(id+".scale",double(rail.buttons[i].scale));
                result.emplace(id+".translate_y",double(rail.buttons[i].y));
            }
        }
        for(const auto& card:controller_.deck_pose()){
            const auto id="island.deck."+std::to_string(card.app);
            result.emplace(id+".slot",card.slot);
            result.emplace(id+".x",double(card.transform.x));
            result.emplace(id+".y",double(card.transform.y));
            result.emplace(id+".angle",double(card.transform.angle));
            result.emplace(id+".scale",double(card.transform.scale));
            result.emplace(id+".opacity",double(card.opacity));
        }
        if(controller_.modal){
            namespace reset=reset_dialog;
            const double age=controller_.sample-controller_.modal_at;
            const auto plane=reset::plane(layout.dialog,age,controller_.menu_speed());
            const auto paper=nav_motion::compose(plane.transform,reset::paper_matrix());
            const auto emit=[&](const std::string& id,Rect r){
                result.emplace(id+".x",double(r.x));result.emplace(id+".y",double(r.y));
                result.emplace(id+".w",double(r.w));result.emplace(id+".h",double(r.h));
            };
            emit("reset.plane",reset::bounds(plane.transform,reset::box));
            result.emplace("reset.plane.age",age);
            result.emplace("reset.plane.opacity",double(plane.opacity));
            for(int i=0;i<2;++i){
                const std::string id=i?"reset.confirm":"reset.cancel";
                const auto pose=controller_.reset_button_pose(i,controller_.sample);
                const auto a=nav_motion::compose(paper,reset::button_matrix(i,pose));
                emit(id,reset::bounds(a,reset::button(i)));
                result.emplace(id+".scale",double(pose.scale));
                result.emplace(id+".translate.x",double(pose.offset.x));result.emplace(id+".translate.y",double(pose.offset.y));
            }
        }
        const auto message=controller_.toast().message();
        result.emplace("toast.message",std::string(toast_motion::text(message)));
        if(message!=toast_motion::Message::None){
            const auto box=toast_motion::layout(controller_.viewport_size(),message);
            const double age=controller_.toast().age(controller_.sample);
            const auto pose=toast_motion::pose(box,age);
            const auto r=reset_dialog::bounds(pose.transform,box);
            result.emplace("toast.age",age);
            result.emplace("toast.opacity",double(pose.opacity));
            result.emplace("toast.x",double(r.x)); result.emplace("toast.y",double(r.y));
            result.emplace("toast.w",double(r.w)); result.emplace("toast.h",double(r.h));
            result.emplace("toast.layout.width",double(box.w));
        }
        if(controller_.tab==Tab::Control&&controller_.visible()){
            result.emplace("control.target.arrow",double(controller_.dropdown_arrow()));
            result.emplace("control.shortcut.label",std::string(controller_.shortcut?shortcut_motion::waiting:
                shortcut_motion::presets.at(state_.get(F::Shortcut))));
            result.emplace("control.shortcut.opacity",double(controller_.shortcut_opacity()));
            result.emplace("control.shortcut.y",double(controller_.shortcut_hover(controller_.sample).y));
            if(controller_.dropdown)for(int i=0;i<dropdown_motion::count;++i){
                const auto r=controller_.dropdown_item(i);
                const auto pose=controller_.dropdown_pose(i,controller_.sample);
                const auto bounds=reset_dialog::bounds(pose.transform,r);
                const auto prefix=dropdown_motion::id(i)+".";
                result.emplace(prefix+"x",double(bounds.x));result.emplace(prefix+"y",double(bounds.y));
                result.emplace(prefix+"width",double(bounds.w));result.emplace(prefix+"height",double(bounds.h));
                result.emplace(prefix+"opacity",double(pose.opacity));
            }
        }
        result.emplace("pointer.target",controller_.hover.id);
        result.emplace("keyboard.target",controller_.focus.id);
        result.emplace("keyboard.visible",controller_.keyboard_focused(controller_.focus.id));
        result.emplace("focus.active",controller_.keyboard_pressed(controller_.focus.id)||
            (!controller_.focus.id.empty()&&controller_.pressed.id==controller_.focus.id));
        result.emplace("menu.list.scroll_top",double(layout.scroll));
        if(controller_.island==Island::Perf){
            const auto pose=controller_.perf_pose();
            const auto& m=state_.island_monitor;
            const auto sheet=perf_geometry::layout(layout.island.w/layout.island_scale,layout.island.h/layout.island_scale,m,controller_.expanded);
            const auto emit=[&](std::string id,Rect r){
                const auto b=layout.island_local(content_projection.bounds(r));
                result.emplace(id+".x",double(b.x));result.emplace(id+".y",double(b.y));
                result.emplace(id+".w",double(b.w));result.emplace(id+".h",double(b.h));
            };
            emit("perf.plot",sheet.plot);emit("perf.ping",sheet.ping);
            result.emplace("perf.fps",m.fps);result.emplace("perf.fps.scale",double(pose.fps_scale));
            result.emplace("perf.fps.angle",double(pose.fps_angle));
            result.emplace("perf.history.tail",double(m.history.back()));
            if(controller_.expanded)for(size_t i=0;i<sheet.rows.size();++i){
                const auto id="perf.bar."+std::to_string(i);
                emit(id,sheet.rows[i].bar);result.emplace(id+".fill",double(pose.fill[i]));
            }
        }
        if(controller_.expanded&&controller_.island==Island::Enemy){
            const auto sheet=enemy_geometry::layout(layout.island.w/layout.island_scale,layout.island.h/layout.island_scale);
            for(int i=0;i<5;++i)for(int j=0;j<4;++j){
                const auto id=enemy_geometry::id(i,j)+".";
                const auto pose=controller_.enemy_chip_pose(i,j);
                const auto b=layout.island_local(content_projection.bounds(sheet.rows[i].chips[j].move(pose.x,pose.y)));
                result.emplace(id+"x",double(b.x));result.emplace(id+"y",double(b.y));
                result.emplace(id+"w",double(b.w));result.emplace(id+"h",double(b.h));
                result.emplace(id+"translate_x",double(pose.x));result.emplace(id+"translate_y",double(pose.y));
                result.emplace(id+"sec",state_.foes[i].cooldown[j]);result.emplace(id+"fill",double(pose.fill));
                result.emplace(id+"focus",controller_.focus.kind==HitKind::Cd&&controller_.focus.a==i&&controller_.focus.b==j);
            }
        }
        if(controller_.island==Island::Music){
            const auto inspect_pose=[&](std::string id,HeaderPose p){
                result.emplace(id+".x",double(p.x));result.emplace(id+".scale",double(p.scale));
                result.emplace(id+".angle",double(p.angle));result.emplace(id+".opacity",double(p.opacity));
            };
            inspect_pose("music.header.cover",controller_.music_cover_pose());
            inspect_pose("music.header.title",controller_.music_title_pose());
            result.emplace("music.header.cover.drift",double(controller_.cover_drift()));
            result.emplace("music.header.cover.star",double(controller_.cover_star_angle()));
            for(int i=0;i<(controller_.expanded?6:5);++i){
                const auto p=controller_.equalizer_pose(i);const auto id="music.header.eq."+std::to_string(i);
                result.emplace(id+".scale",double(p.scale_y));result.emplace(id+".skew",double(p.skew));
            }
        }
        if(!controller_.expanded&&controller_.island==Island::Music){
            const auto rows=controller_.compact_lyrics().rows(controller_.sample);
            result.emplace("music.compact.target_width",double(controller_.compact_music_width()));
            for(size_t i=0;i<rows.size();++i){
                const auto id="music.compact."+std::to_string(i)+".";
                result.emplace(id+"index",rows[i].index);
                result.emplace(id+"opacity",double(rows[i].opacity));
                result.emplace(id+"y",double(rows[i].y));
                result.emplace(id+"blur",double(rows[i].blur));
            }
        }
        if(controller_.expanded&&controller_.island==Island::Music){
            result.emplace("music.directory.roll",double(controller_.song_motion_progress()));
            result.emplace("music.directory.direction",controller_.song_motion_direction());
            for(int i=0;i<3;++i){
                const auto pose=controller_.directory_slot(i,state_.player.track,controller_.sample);
                const auto id="music.directory.slot."+std::to_string(i)+".";
                result.emplace(id+"y",double(pose.translate_y));
                result.emplace(id+"blur",double(pose.blur));
                result.emplace(id+"opacity",double(pose.opacity));
            }
            const auto mode=controller_.mode_jolt();
            result.emplace("music.mode.jolt.scale",double(mode.x));
            result.emplace("music.mode.jolt.angle",double(mode.y));
            result.emplace("music.mode.press.scale",double(controller_.mode_scale()));
            result.emplace("music.mode.translate_y",double(controller_.mode_feedback(controller_.sample).y));
            const auto pose=controller_.seek_pose();const auto box=layout.island_local(content_projection.bounds(layout.music_seek));
            result.emplace("music.seek.x",double(box.x));result.emplace("music.seek.y",double(box.y));
            result.emplace("music.seek.width",double(box.w));result.emplace("music.seek.height",double(box.h));
            result.emplace("music.seek.track_height",double(pose.track_height));
            result.emplace("music.seek.knob_width",double(pose.knob_width));
            result.emplace("music.seek.knob_height",double(pose.knob_height));
            result.emplace("music.seek.knob_angle",double(pose.angle));
            result.emplace("music.seek.track_alpha",double(pose.track_alpha));
            result.emplace("music.seek.hovered",pose.hovered);
            result.emplace("music.seek.focus_visible",pose.focus_visible);
            result.emplace("music.seek.badge",controller_.scrub);
            const auto& lyrics=controller_.lyrics_motion();const auto at=controller_.sample;
            const auto scroll=layout.island_local(layout.music_lyrics);
            result.emplace("music.lyrics.x",double(scroll.x));result.emplace("music.lyrics.y",double(scroll.y));
            result.emplace("music.lyrics.width",double(scroll.w));result.emplace("music.lyrics.height",double(scroll.h));
            result.emplace("music.lyrics.count",lyrics.current()+1);result.emplace("music.lyrics.total",lyrics.total());
            const auto jolt=lyrics.counter_transform(at);
            result.emplace("music.lyrics.jolt.scale",double(jolt.x));result.emplace("music.lyrics.jolt.angle",double(jolt.y));
            const auto segs=lyrics.segment_levels(at);
            for(size_t i=0;i<segs.size();++i)result.emplace("music.lyrics.segment."+std::to_string(i),double(segs[i]));
            for(const auto& row:lyrics.rows(at))if(row.key>=0){
                const auto id="music.lyrics.row."+std::to_string(row.key)+".";
                result.emplace(id+"y",double(row.y));result.emplace(id+"scale",double(row.scale));
                result.emplace(id+"skew",double(row.skew));result.emplace(id+"blur",double(row.blur));
                result.emplace(id+"opacity",double(row.opacity));result.emplace(id+"active",row.active);
                result.emplace(id+"paper_angle",double(row.paper_angle));result.emplace(id+"paper_scale",double(row.paper_scale));
                result.emplace(id+"paper_alpha",double(row.paper_alpha));
            }
        }
        if(controller_.visible())for(const auto& row:rows(controller_.tab))if(row.style==Row::Style::Slider){
            const auto pose=controller_.slider_pose(row.field);
            const std::string id=spec(row.field).id;
            result.emplace(id+".thumb.angle",double(pose.angle));
            result.emplace(id+".thumb.scale",double(pose.scale));
            result.emplace(id+".hover.progress",double(pose.hover));
            result.emplace(id+".arrow.opacity",double(pose.arrow_opacity));
            result.emplace(id+".arrow.direction",pose.arrow_direction);
        }
        return result;
    }
    std::vector<preview::Event> take_events() override {return std::exchange(events_,{});}
};
}
}
namespace preview {
std::unique_ptr<View> create_persona(AssetLoader& asset,const std::filesystem::path& path,bool audible,bool draw_background,PersonaLayout mode){
    return std::make_unique<persona::Mock>(asset,path,audible,draw_background,mode);
}
}
