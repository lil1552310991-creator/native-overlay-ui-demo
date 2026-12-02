#pragma once
#include "preview.hpp"
#include "row_type.hpp"
#include "toast_state.hpp"
#include "touch_island.hpp"
#include <array>
#include <optional>
#include <span>
#include <string_view>

namespace persona {
namespace nav_motion {struct Pose;struct ButtonPose;}
namespace page_motion {struct Pose;}
namespace dropdown_motion {struct Pose;struct Hover;}
namespace menu_motion {struct Sheet;struct FabInk;struct HeaderBoxes;}
enum class Tab { Visual, Control, Monitor, Settings };
enum class Island { Music, Enemy, Perf };
enum class Phase { Minimized, Opening, Open, Closing };
enum class PlaybackMode { Loop, One, Mix };
enum class Field { Esp, Box, Skeleton, Crosshair, Distance, Color, Aim, Radius, Sensitivity,
    Target, Auto, Shortcut, Scale, Opacity, Animation, IslandScale, FabScale, Volume, Sound, Theme, Count };
enum class ActionKind { Set, Reset, MenuVisibility, TabSelect, PanelMove, FabMove, IslandVisibility,
    AppSelect, SeekBegin, SeekPreview, SeekCommit, SeekCancel, TrackSelect, TrackStep, PlayToggle, CycleMode, Cooldown };

struct UiAction {
    ActionKind kind;
    std::string id;
    preview::Value value=false;
    Field field=Field::Count;
    double second=0;
    int index=0;
};
struct Track { std::string title, artist; double seconds=0; float focus_x=.5f, focus_y=.5f; };
struct Lyric { double at=0; std::string text, translation; };
struct Performance {
    int fps=60,cpu=42,gpu=58,ping=38;
    double memory=2.31;
    std::array<float,40> history{};
    bool real=false;
    double frame_p95=0, refresh=0;
    double gpu_draw_ms=-1;
    int thermal=-1;
};
struct Foe {
    std::string name, role, spell;
    int level=0,hp=100,respawn=0;
    std::array<int,4> cooldown{},limit{};
};
struct Player {
    int track=0;
    bool playing=false, loading=false;
    double position=0;
    PlaybackMode mode=PlaybackMode::Loop;
    std::string error;
    // Optional for snapshot adapters: request may differ from the notified state.
    std::optional<bool> wanted;
    // Unset uses the catalogue; zero is metadata pending (seek disabled).
    std::optional<double> media_duration;
    bool wants_playback() const { return wanted.value_or(playing); }
    double seek_duration(double catalogue) const { return media_duration.value_or(catalogue); }
    double display_duration(double catalogue) const {
        const auto seconds=seek_duration(catalogue);
        return seconds>0.?seconds:catalogue;
    }
};
struct UiState {
    std::array<int,static_cast<size_t>(Field::Count)> options{};
    Player player;
    int track_direction=0; // optional signed direction of the published track change
    Performance main_monitor, island_monitor;
    std::array<Foe,5> foes;
    std::array<Track,5> tracks;
    std::array<std::vector<Lyric>,5> lyrics;
    static UiState defaults();
    int get(Field k) const { return options.at(static_cast<size_t>(k)); }
    void set(Field k,int v);
};

struct Rect {
    float x=0,y=0,w=0,h=0;
    bool has(ImVec2 xy) const { return xy.x>=x && xy.x<x+w && xy.y>=y && xy.y<y+h; }
    Rect move(float dx,float dy) const { return {x+dx,y+dy,w,h}; }
};
Rect background_cover_rect(ImVec2 viewport,int image_width,int image_height);
struct Row { std::string_view en, zh; Field field; enum Style { Switch, Slider, Swatches, Dropdown, Shortcut, Metric, Theme, Reset } style; };
inline Rect slider_track(Rect row){return {row.x+20,row.y+53,row.w-160,48};}
inline Rect slider_tag(Rect track){return {track.x+track.w+16,track.y,104,track.h};}
std::span<const Row> rows(Tab tab);
struct FieldSpec { const char* id; int min,max,init; bool flag; const char* unit; };
const FieldSpec& spec(Field);
float ease(float x,float x1=.25f,float y1=.1f,float x2=.25f,float y2=1.f);
struct Tween {
    float from=0,to=0;
    double since=-1000,duration=0;
    float value(double now,float x1=.25f,float y1=.1f,float x2=.25f,float y2=1.f) const;
    void target(float to_,double now,double ms,float x1=.25f,float y1=.1f,float x2=.25f,float y2=1.f);
};
struct CloseFeedbackPose {
    float angle=0,scale=1,x=0,y=0,ring=0;
    bool hovered=false,active=false;
};
struct SliderPose {
    float angle=-6, scale=1, hover=0, arrow_opacity=0;
    int arrow_direction=0;
};
// PSlider has independent CSS progress channels, each able to reverse mid-flight.
class SliderMotion {
    struct Progress {
        enum class Curve { Ease, Release, Hover, Opacity };
        Tween tween;
        Curve curve=Curve::Ease;
        float shortening=1;
        float eased(double now) const;
        float value(double now) const;
        void retarget(bool on,double now,double last_frame,double duration,Curve timing);
    } drag_,hover_,arrow_;
    int last_value_=0, direction_=0, deferred_direction_=0;
    double deferred_at_=0, expires_=-1;
    bool mounted_=false;
public:
    void sync(double now,double last_frame,int value,bool held,bool hover,bool discrete,std::optional<double> received);
    SliderPose pose(double now) const;
};
struct SeekPose {
    float track_height=10,knob_width=8,knob_height=20,angle=0,track_alpha=.15f;
    bool hovered=false,focus_visible=false;
};
class SeekMotion {
    struct Channel {
        enum class Curve { Ease, EaseOut, Rebound };
        Tween tween;
        float shortening=1;
        Curve curve=Curve::Ease;
        float eased(double at) const;
        float value(double at) const;
        void target(bool on,double at,double previous,double duration,Curve next);
    } track_,knob_,tint_;
    bool hovered_=false,focus_visible_=false;
public:
    void sync(double at,double previous,bool held,bool hovered,bool focus_visible);
    SeekPose pose(double at) const;
};
struct LyricRowPose {
    int key=-1;
    float y=0,scale=1,skew=0,opacity=0,blur=0;
    float paper_angle=0,paper_scale=1,paper_alpha=0;
    bool active=false;
};
class LyricsMotion {
    struct Transition {
        enum class Curve { Ease, Scroll, Paper, Segment };
        float from=0,to=0,reverse_from=0,shortening=1;
        double since=0,duration=0;
        Curve curve=Curve::Ease;
        float value(double at) const;
        float progress(double at) const;
        void snap(float goal);
        void target(float goal,double at,double previous,double ms);
    };
    struct Row {
        int key=-1;
        Transition y,scale,skew,opacity,blur,paper_angle,paper_scale,paper_alpha;
        void sync(int distance,bool mount,double at,double previous);
    };
    static constexpr int max_rows=5;
    std::array<Row,max_rows> rows_{};
    int track_=-1,current_=-1,total_=0;
    double jolt_at_=-1e6;
    std::optional<double> first_render_;
    std::array<Transition,6> segments_{};
public:
    void sync(double at,double previous,int track,std::span<const Lyric> lines,double position,double fallback_end);
    int current() const {return current_;}
    int total() const {return total_;}
    std::array<LyricRowPose,max_rows> rows(double at) const;
    ImVec2 counter_transform(double at) const; // scale and angle
    static constexpr float inactive_segment_alpha=.15f;
    std::array<float,6> segment_levels(double at) const; // premultiplied intensity
};
struct Layout {
    Rect fab, panel, island, row_clip;
    float panel_scale=1,island_scale=1,scroll=0,rail_scroll=0,scroll_max=0,rail_width=0,thumb=0,travel=0;
    std::array<Rect,4> nav;
    std::vector<Rect> rows;
    Rect rail, settings, dialog;
    Rect music_mode, music_seek, music_directory, music_lyrics, music_lyric_meta;
    std::array<Rect,3> music_slots, music_transport;
    Rect local(Rect r) const;
    Rect island_local(Rect r) const;
};
struct IslandDeckPose {
    struct Transform {
        float x=0,y=0,angle=0,scale=1;
        bool operator==(const Transform&) const = default;
    };
    Transform transform;
    int app=0,slot=0;
    float opacity=1;
};
struct IslandRailPose {
    struct Button { float y=0, scale=1, selected=0; };
    std::array<Button,3> buttons{};
    float slide_x=0, shear=0, opacity=0;
};
enum class HitKind { None, Fab, Header, Close, Nav, Option, Slider, Swatch, DropdownItem, Scroll,
    Backdrop, ModalPaper, ModalNo, ModalYes, Island, Deck, Rail, RailSurface, Track, Transport, Mode, Seek, Cd, ScrollBody, DropdownSurface, DropdownBackdrop };
struct Hit { HitKind kind=HitKind::None; int a=0,b=0; Rect rect; std::string id; };

struct MobileShell {
    bool hidden=false,dialog=false,quit=false,consume=false;
    HitKind candidate=HitKind::None;
    ImVec2 start{}; float slop=8; double began=0,keyErrorUntil=-1;
    int button=0; Tween visibility{1,1},sheet{0,0};
    void begin(HitKind kind,ImVec2 p,float density,double at,bool allowQuit){
        candidate=kind==HitKind::Island||(allowQuit&&kind==HitKind::Fab)?kind:HitKind::None;
        start=p;began=at;slop=kind==HitKind::Fab?8.f:8.f*std::max(1.f,density);
    }
    void moved(ImVec2 p){if(std::hypot(p.x-start.x,p.y-start.y)>=slop)candidate=HitKind::None;}
    float progress(double at)const{return candidate==HitKind::None?0.f:std::clamp(float((at-began)/650),0.f,1.f);}
    void show(bool on,double at){hidden=!on;visibility.target(on?1:0,at,on?235:185);}
    void prompt(bool on,double at){dialog=on;sheet.target(on?1:0,at,on?195:150);button=0;}
    static Rect box(ImVec2 size){const float w=std::min(size.x*.84f,std::min(size.y*1.4f,670.f));return {(size.x-w)/2,(size.y-w*.43f)/2,w,w*.43f};}
    static Rect choice(Rect r,int n){return {r.x+r.w*(n==1?.075f:.525f),r.y+r.h*.61f,r.w*.4f,r.h*.27f};}
    int pick(ImVec2 size,ImVec2 p,double at)const{if(!dialog||sheet.value(at)<.99f)return 0;const auto r=box(size);return choice(r,1).has(p)?1:choice(r,2).has(p)?2:0;}
};

struct IslandContentPose {
    enum class Kind { Enter, FlipDown, FlipUp };
    Kind kind=Kind::Enter;
    double age=0, duration=0;
    float opacity=1,translate_y=0,blur=0,angle=0;
    bool animating() const {return age<duration;}
};

struct EnemyChipPose {float x=0,y=0,shadow=0,fill=0;bool focus=false;};
struct EnemyRowPose {float hp=0,opacity=1;};
namespace reset_dialog {struct ButtonPose;}
struct PerfPose {
    float fps_scale=1,fps_angle=0;
    std::array<float,3> fill{};
};
struct DesktopButtonPose {float y=0,shadow_offset=0;ImU32 shadow=0;};
int lyric_at(std::span<const Lyric>,double position);
ImVec2 jolt_pose(double age,double duration,bool ease_out=false);
struct CompactLyricPose {
    int index=-1;
    float y=0,scale_y=1,skew=0,opacity=0,blur=0;
};
class CompactLyrics {
    int track_=-1,current_=-1,previous_=-1;
    double since_=0;
public:
    void sync(double at,int track,int index);
    int current() const {return current_;}
    std::array<CompactLyricPose,2> rows(double at) const;
};

struct DirectorySlotPose {float translate_y=0,blur=0,opacity=1;};
struct HeaderPose {float x=0,scale=1,angle=0,opacity=1;};
struct EqualizerPose {float scale_y=1,skew=0;};
struct FabLabelPose {float scale=1,translate=0;};
class Controller {
    preview::PersonaLayout layout_mode_;
    bool initialized_=false, pointer_moved_=false, down_=false;
    bool entrance_=true;
    std::optional<Tab> nav_from_;
    double menu_mounted_at_=0,menu_animation_at_=0,fab_mounted_at_=0;
    bool returning_fab_=false;
    struct PhaseTimer {double due;Phase next;};
    std::vector<PhaseTimer> phase_timers_;
    toast_motion::State toast_;
    void menu_phase(Phase next,double at);
    std::optional<Tab> outgoing_tab_;
    double outgoing_at_=0;
    // React queues an independent clear for every successful switch. A clear
    // may unmount a later outgoing title, even after an intervening remount.
    std::vector<double> outgoing_clear_;
    float menu_speed_=1.25f;
    template<size_t N> struct NavTransition {
        std::array<float,N> from{},to{},reverse{};
        double since=0,duration=0;
        float shortening=1;
        std::array<float,N> value(double) const;
        void target(std::array<float,N>,double,double);
    };
    struct NavButtonMotion {NavTransition<1> translate;NavTransition<5> shadow;};
    std::array<NavButtonMotion,4> nav_buttons_{};
    struct CloseFeedback {
        enum class Target { Idle, Hover, Press };
        Target to=Target::Idle;
        std::optional<Target> reverse;
        CloseFeedbackPose from;
        double since=0,duration=0;
        float shortening=1;
        bool scale_translate=false,hovered=false;
        Tween ring;
        CloseFeedbackPose pose(double at) const;
        void sync(bool hot,bool active,double at,double previous);
    } close_feedback_;
    struct FabLabelMotion {
        enum class Target {Idle, Hover, Press};
        Target to=Target::Idle;
        std::optional<Target> reverse;
        FabLabelPose from;
        double since=0,duration=0;
        float shortening=1;
        FabLabelPose pose(double at) const;
        void sync(bool hot,bool active,double at,double previous);
    } fab_labels_;
    struct ResetButtonMotion {NavTransition<2> translate;NavTransition<5> shadow;bool active=false;};
    std::array<ResetButtonMotion,2> reset_buttons_{};
    void sync_reset_buttons(const preview::Frame&,const UiState&,const Layout&);
    void close_reset_dialog();
    // Slot zero is the trigger; the other slots belong to mounted portal buttons.
    std::array<NavButtonMotion,5> dropdown_hover_{};
    NavButtonMotion shortcut_hover_{};
    double shortcut_at_=0;
    static DesktopButtonPose desktop_hit_pose(const NavButtonMotion&,double);
    void sync_desktop_hit(NavButtonMotion&,bool,ImU32);
    Tween dropdown_arrow_{};
    float dropdown_arrow_shortening_=1,dropdown_arrow_reverse_=0;
    double dropdown_at_=0;
    Rect dropdown_rect_{};
    void toggle_dropdown(bool,double,Rect={});
    void clear_dropdown();
    void sync_control_buttons(const preview::Frame&,const UiState&);
    void clear_shortcut();
    bool nav_active(int) const;
    nav_motion::ButtonPose nav_pose_at(int,double) const;
    ImVec2 menu_local_at(const Layout&,ImVec2,double) const;
    int nav_at(const Layout&,ImVec2,double) const;
    void sync_nav_buttons(const preview::Frame&,const UiState&,const Layout&);
    float scroll_offset_px_=0;
    std::optional<float> prior_rail_scroll_;
    ImVec2 last_size_{1568,715};
    ImVec2 drag_start_{}, drag_anchor_{};
    struct DragCommit { HitKind kind; ImVec2 anchor; };
    std::optional<DragCommit> drag_commit_;
    struct SliderCommit { Field field; int value; double received; };
    std::optional<SliderCommit> slider_commit_, slider_published_;
    std::array<SliderMotion,static_cast<size_t>(Field::Count)> slider_motion_{};
    Field slider_hover_=Field::Count, slider_press_=Field::Count;
    double previous_sample_=0, slider_page_=-1;
    bool sliders_visible_=false;
    Tween island_width_{300,300},island_height_{46,46};
    bool island_effect_pending_=false;
    double island_content_since_=0;
    int island_content_flip_=0,pending_content_flip_=0;
    bool island_content_has_flipped_=false;
    IslandContentPose content_pose_at(double) const;
    // One CSS property transition (with shortening on actual reversal).
    struct ChipTransition {
        ImVec2 from{},to{},reversing_from{};
        double since=0,duration=0;
        float shortening=1;
        ImVec2 value(double)const;
        void target(ImVec2,double at,double previous);
    };
    struct EnemyChipMotion {ChipTransition translate,shadow;Tween fill;bool cooldown=false;};
    struct EnemyRowMotion {std::array<EnemyChipMotion,4> chips;Tween hp,opacity;};
    std::array<EnemyRowMotion,5> enemy_rows_{};
    bool enemy_data_mounted_=false,enemy_focus_visible_=false;
    enum class FocusStart { Document, Background, BeforeMenu, BeforeRows, AfterMenu };
    FocusStart focus_start_=FocusStart::Document;
    bool keyboard_focus_visible_=false;
    Hit space_armed_{};
    static bool same_focus(const Hit&,const Hit&);
    void set_focus(Hit,bool keyboard,FocusStart start=FocusStart::Document);
    std::vector<Hit> keyboard_targets(const Layout&,const UiState&) const;
    void sync_enemy_buttons(bool valid);
    void sync_enemy_data(const UiState&);
    void clear_enemy();
    struct PerfMeter {Tween width; float reversing_from=0,shortening=1;};
    std::array<PerfMeter,3> perf_meters_{};
    std::optional<Performance> perf_snapshot_;
    bool perf_mounted_=false;
    double perf_fps_at_=0;
    void sync_perf(const Performance&);
    PerfPose perf_pose_at(double) const;
    // Continuous seek input commits on the next real update. Track identity
    // prevents a queued seek from being applied to a new external selection.
    struct SeekIntent { ActionKind kind; double seconds; int track; };
    std::optional<SeekIntent> seek_intent_;
    int scrub_track_=-1;
    SeekMotion seek_motion_;
    LyricsMotion lyrics_motion_;
    CompactLyrics compact_lyrics_;
    float compact_music_width_=300;
    NavButtonMotion mode_feedback_;
    bool mode_held_=false;
    int mode_key_=-1;
    double mode_since_=0;
    struct DirectoryHover {
        Tween motion;
        float shortening=1;
        void sync(bool hot,double at,double previous);
    };
    std::array<DirectoryHover,3> directory_hover_{};
    int directory_track_=-1,song_direction_=0;
    double song_since_=0;
    bool music_content_mounted_=false,music_content_expanded_=false,header_playing_=false;
    double cover_play_since_=0,eq_play_since_=0;
    bool seek_focus_visible_=false;
    double island_rail_at_=0,island_rail_selection_at_=0;
    int island_rail_wheel_step_=0;
    std::array<Tween,3> island_rail_hover_{},island_rail_icon_{};
    std::array<float,3> island_rail_hover_shortening_{1,1,1};
    void sync_island_rail_hover(int hovered_button);
    struct DeckNode {
        IslandDeckPose::Transform from,to,reversing_from;
        double since=0,duration=0,mount=-1e6;
        float shortening=1;
        int slot=0;
        Tween opacity{1,1};
        float opacity_shortening=1;
        IslandDeckPose::Transform transform(double now) const;
    };
    std::array<DeckNode,3> deck_{};
    bool deck_initialized_=false;
    void sync_deck(int hovered_app);
    struct Wheel { double at=-1e6, step=-1e6; float sum=0; };
    std::map<std::string, Wheel> wheels_;
    int prev_theme_=0;
    std::vector<UiAction> outs_;
    Layout layout_options(ImVec2,int fab_scale,int menu_scale,int island_scale,std::string_view song_title) const;
    void sync_values(const UiState&);
    void set(Field,int);
    void tab_to(Tab,double,const UiState&);
    void cancel_seek();
    void island_to(Island,double,int direction);
    void expand(bool,double);
    void fire(const Hit&,const preview::Frame&,const UiState&);
public:
    Phase phase=Phase::Minimized;
    MobileShell shell;
    void wake_capsule(double at){if(!shell.hidden)return;dismiss_outside_tap(at);island_effect_pending_=false;
        const float w=island==Island::Music?compact_music_width_:300.f;island_width_={w,w};island_height_={46,46};shell.show(true,at);}
    Tab tab=Tab::Visual;
    Island island=Island::Music;
    ImVec2 panel_anchor{},fab_anchor{40,140};
    bool expanded=false,modal=false,dropdown=false,shortcut=false,scrub=false;
    double sample=0, phase_at=0, page_at=0, modal_at=0, rail_release=-1e6;
    double preview_seek=0;
    const toast_motion::State& toast() const {return toast_;}
    float motion=1;
    float entrance_motion=1.25f;
    Tween rail_slot{};
    std::array<Tween,static_cast<size_t>(Field::Count)> springs{};
    std::array<double,static_cast<size_t>(Field::Count)> changed{};
    Hit hover, pressed, focus;
    float dropdown_arrow() const;
    DesktopButtonPose dropdown_hover(int slot,double at) const;
    dropdown_motion::Pose dropdown_pose(int i,double at) const;
    Rect dropdown_item(int i) const;
    DesktopButtonPose shortcut_hover(double at) const;
    float shortcut_opacity() const;
    float scroll=0;
    explicit Controller(preview::PersonaLayout mode=preview::PersonaLayout::Reference):layout_mode_(mode){}
    void dismiss_outside_tap(double at) { if(expanded) expand(false,at); }
    bool demo_layout() const { return layout_mode_==preview::PersonaLayout::Demo; }
    bool visible() const { return phase!=Phase::Minimized; }
    bool entering() const { return entrance_; }
    std::optional<Tab> nav_from() const {return nav_from_;}
    nav_motion::Pose menu_window_pose() const;
    menu_motion::Sheet menu_sheet_at(const Layout&,double at) const;
    menu_motion::FabInk fab_ink() const;
    FabLabelPose fab_label_pose() const {return fab_labels_.pose(sample);}
    double menu_mount_age(double at) const{return at-menu_mounted_at_;}
    double window_animation_age() const{return sample-menu_animation_at_;}
    double fab_age() const{return sample-fab_mounted_at_;}
    bool returning_fab() const{return returning_fab_;}
    bool fab_mounted() const{return phase==Phase::Minimized||phase==Phase::Closing;}
    nav_motion::ButtonPose menu_nav_pose(int index) const;
    CloseFeedbackPose menu_close_feedback() const {return close_feedback_.pose(sample);}
    reset_dialog::ButtonPose reset_button_pose(int index,double at) const;
    float menu_speed() const {return menu_speed_;}
    page_motion::Pose incoming_page(double at) const;
    std::optional<Tab> outgoing_tab() const{return visible()?outgoing_tab_:std::nullopt;}
    double outgoing_page_age() const{return sample-outgoing_at_;}
    Layout layout(ImVec2,const UiState&) const;
    Layout layout(const UiState& state) const { return layout(last_size_,state); }
    ImVec2 viewport_size() const {return last_size_;}
    IslandRailPose island_rail_pose() const;
    double island_rail_selection_at() const {return island_rail_selection_at_;}
    IslandContentPose island_content_pose() const {return content_pose_at(sample);}
    EnemyChipPose enemy_chip_pose(int row,int chip) const;
    EnemyRowPose enemy_row_pose(int row) const;
    PerfPose perf_pose() const {return perf_pose_at(sample);}
    std::array<IslandDeckPose,2> deck_pose() const;
    SliderPose slider_pose(Field f) const {return slider_motion_.at(static_cast<size_t>(f)).pose(sample);}
    SeekPose seek_pose() const {return seek_motion_.pose(sample);}
    const LyricsMotion& lyrics_motion() const {return lyrics_motion_;}
    const CompactLyrics& compact_lyrics() const {return compact_lyrics_;}
    float compact_music_width() const {return compact_music_width_;}
    DesktopButtonPose mode_feedback(double at) const {return desktop_hit_pose(mode_feedback_,at);}
    DirectorySlotPose directory_slot(int slot,int track,double at) const;
    float song_motion_progress() const;
    HeaderPose music_cover_pose() const;
    HeaderPose music_title_pose() const;
    ImVec2 compact_title_pose() const;
    float cover_drift() const;
    float cover_star_angle() const;
    EqualizerPose equalizer_pose(int column) const;
    int song_motion_direction() const {return song_direction_;}
    float mode_scale() const {return mode_held_?.96f:1.f;}
    ImVec2 mode_jolt() const {return jolt_pose(sample-mode_since_,260,true);}
    std::vector<Hit> hits(const Layout&,const UiState&,bool keyboard=false) const;
    bool keyboard_focused(std::string_view id) const {return keyboard_focus_visible_&&focus.id==id;}
    bool keyboard_pressed(std::string_view id) const {return space_armed_.kind!=HitKind::None&&space_armed_.id==id;}
    std::vector<UiAction> update(const preview::Frame&,const UiState&);
    touch::Jelly jelly;
    void sync(const UiState&,float compact_lyric_advance=0);
    preview::Fields observe(const UiState&) const;
};

class Painter {
    preview::AssetLoader& assets_;
    ImFont *anton_=nullptr,*bangers_=nullptr,*cjk_=nullptr,*lyric_cjk_=nullptr,*music_symbol_=nullptr,*nav_lettering_=nullptr,*rail_black_=nullptr;
    preview::Image background_;
    bool draw_background_=true;
    preview::Image panel_shadow_;
    row_type::Atlas row_type_;
    std::array<preview::Image,5> covers_{};
public:
    Painter(preview::AssetLoader&,const std::filesystem::path&,bool draw_background=true);
    menu_motion::HeaderBoxes menu_header_boxes() const;
    float compact_lyric_advance(const UiState&) const;
    void draw(ImDrawList&, ImVec2, const Controller&, const UiState&, ImDrawList* island_layer=nullptr) const;
};
}
