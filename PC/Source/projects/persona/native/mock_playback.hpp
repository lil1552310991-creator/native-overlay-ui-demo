#pragma once
#include "persona.hpp"
#include <cstdint>
#include <deque>
#include <random>

namespace persona {
// The sample's media commands are not UI actions. The silent transport is a
// logical-clock fixture; an optional local audio adapter can consume commands.
struct SampleAudioCommand {
    enum class Kind { Load, Play, Pause, Seek } kind;
    int track;
    double position;
    bool resume;
    double gain;
};

class MockPlayback {
    struct Switch { int track, direction; bool remember; double started_at, gain; };
    struct Seek { bool fading_out; double target, started_at, gain; };
    enum class Notice { None, Playing, Paused };
    UiState& state_;
    std::optional<Switch> switch_;
    std::optional<Seek> seek_;
    std::deque<int> history_;
    std::mt19937 random_{0xc0ffee};
    std::vector<SampleAudioCommand> commands_;
    double now_=0, time_=0;
    bool wanted_=false, media_paused_=true, running_=false, dragging_=false;
    bool awaiting_metadata_=false, seeking_=false;
    Notice notice_=Notice::None;
    std::uint64_t generation_=0, notice_id_=0, seek_id_=0;

    double length() const;
    double source_gain() const;
    void publish_time();
    void command(SampleAudioCommand::Kind);
    void notify(Notice);
    void start();
    void select(int track,int direction,bool remember=true);
    void step_track(int direction);
    void commit_track(Switch);
    void finish_switch();
    void request_seek(double);
    void change_media_time(double);
    void finish_seek();
    void cancel_seek();
    void ended();
public:
    explicit MockPlayback(UiState& state) : state_(state) {}
    void advance(double ms);
    void accept(const UiAction&);
    double gain() const;
    void failed(std::string);
    std::vector<SampleAudioCommand> take_commands() { return std::exchange(commands_,{}); }
    preview::Fields inspect() const;
};
}
