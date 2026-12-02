#include "preview.hpp"
#include <algorithm>
#include <cmath>

namespace preview {
namespace {
class Signal final : public View {
    bool enabled_=false, held_=false, dragging_=false, focus_level_=false;
    bool keyboard_focus_=false;
    int from_=0,to_=0,x_=0,progress_=12,level_=50;
    std::vector<Event> events_;
    void level(int value) {
        value=std::clamp(value,0,100);
        if (value!=level_) events_.push_back({"change","signal.level",value});
        level_=value;
    }
public:
    void frame(const Frame& f, ImDrawList& d) override {
        bool button=f.pos.x>=42 && f.pos.x<158 && f.pos.y>=66 && f.pos.y<108;
        bool slider=f.pos.x>=42 && f.pos.x<278 && f.pos.y>=202 && f.pos.y<218;
        auto pull=[&]{level(static_cast<int>(std::lround((f.pos.x-42)*100/236)));};
        if (f.cancel) { held_=dragging_=false; keyboard_focus_=false; }
        if (f.pressed) { held_=button; dragging_=focus_level_=slider; keyboard_focus_=false; }
        if (dragging_ && (f.held||f.released)) pull();
        if (f.released) {
            if (held_ && button) {
                enabled_=!enabled_; from_=x_; to_=enabled_?218:0; progress_=0;
                events_.push_back({"change","signal.enabled",enabled_});
            }
            held_=dragging_=false;
        }
        if (slider && f.wheel_y) level(level_+(f.wheel_y>0?1:-1));
        if (focus_level_) {
            keyboard_focus_ |= f.key(ImGuiKey_RightArrow)||f.key(ImGuiKey_LeftArrow)||
                               f.key(ImGuiKey_Home)||f.key(ImGuiKey_End);
            if (f.key(ImGuiKey_RightArrow)) level(level_+1);
            if (f.key(ImGuiKey_LeftArrow)) level(level_-1);
            if (f.key(ImGuiKey_Home)) level(0);
            if (f.key(ImGuiKey_End)) level(100);
        }
        if (progress_<12) {
            const double t=++progress_/12.0;
            x_=static_cast<int>(std::lround(from_+(to_-from_)*(1-(1-t)*(1-t))));
        }
        auto rect=[&](float x,float y,float w,float h,ImU32 c){d.AddRectFilled({x,y},{x+w,y+h},c);};
        const auto bg=IM_COL32(23,35,51,255), ink=IM_COL32(52,75,96,255), mint=IM_COL32(100,230,186,255), gold=IM_COL32(232,153,56,255);
        rect(0,0,f.size.x,f.size.y,bg);
        rect(16,16,288,208,IM_COL32(130,158,178,255)); rect(18,18,284,204,IM_COL32(37,57,75,255));
        rect(32,34,96,8,IM_COL32(165,191,208,255)); rect(136,34,56,8,IM_COL32(74,101,124,255)); rect(240,34,48,8,gold);
        rect(42,66,116,42,ink); rect(52,74,26,26,enabled_?mint:IM_COL32(173,202,217,255));
        rect(88,79,59,4,IM_COL32(109,139,159,255)); rect(88,91,59,4,IM_COL32(81,111,132,255));
        rect(42,140,236,20,bg); rect(static_cast<float>(44+x_),143,12,14,mint);
        rect(42,202,236,16,ink); rect(42,202,static_cast<float>(std::lround(236*level_/100.0)),16,gold);
        if (focus_level_ && keyboard_focus_) {
            constexpr auto focus=IM_COL32(16,16,16,255), light=IM_COL32_WHITE;
            d.AddRect({40,200},{280,220},light,4);
            d.AddRect({41,201},{279,219},focus,3,0,2);
        }
    }
    Fields observe() const override {return {{"signal.enabled",enabled_},{"signal.level",level_}};}
    std::vector<Event> take_events() override { return std::exchange(events_,{}); }
};
}
std::unique_ptr<View> create_signal(){return std::make_unique<Signal>();}
}
