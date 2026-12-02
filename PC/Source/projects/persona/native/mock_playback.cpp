#include "mock_playback.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace persona {
namespace {
constexpr double switch_ms=450., seek_out_ms=80., seek_in_ms=180., envelope_s=3.;
constexpr auto forever=std::numeric_limits<double>::infinity();
double fraction(double age,double duration){return std::clamp(age/duration,0.,1.);}
using Command=SampleAudioCommand::Kind;
}

double MockPlayback::length() const { return state_.tracks.at(state_.player.track).seconds; }
double MockPlayback::source_gain() const {
    if(switch_)return switch_->gain*(1-fraction(now_-switch_->started_at,switch_ms));
    const auto duration=length();
    const auto envelope=std::clamp(std::min(time_/envelope_s,
        duration>0?(duration-time_)/envelope_s:1.),0.,1.);
    if(!seek_)return envelope;
    if(seek_->fading_out)return seek_->gain*(1-fraction(now_-seek_->started_at,seek_out_ms));
    return seeking_?0.:envelope*fraction(now_-seek_->started_at,seek_in_ms);
}
double MockPlayback::gain() const { return std::clamp(state_.get(Field::Volume)/100.*source_gain(),0.,1.); }
void MockPlayback::publish_time(){
    if(!dragging_&&!seeking_&&!(seek_&&seek_->fading_out))state_.player.position=time_;
}
void MockPlayback::command(Command kind){
    commands_.push_back({kind,state_.player.track,time_,!media_paused_,gain()});
}
void MockPlayback::notify(Notice notice){notice_=notice;++notice_id_;}
void MockPlayback::start(){
    auto& p=state_.player;
    p.wanted=wanted_=true;
    p.loading=true;p.error.clear();media_paused_=false;
    notify(Notice::Playing);command(Command::Play);
}
void MockPlayback::select(int track,int direction,bool remember){
    const auto n=static_cast<int>(state_.tracks.size());
    track=(track%n+n)%n;
    if(switch_){
        // `selectSong` replaces the destination, not the fade or its timer.
        switch_->track=track;switch_->direction=direction;switch_->remember=remember;
        return;
    }
    const Switch next{track,direction,remember,now_,source_gain()};
    cancel_seek();
    if(wanted_&&!media_paused_&&time_<length())switch_=next;
    else commit_track(next);
}
void MockPlayback::step_track(int direction){
    const auto n=static_cast<int>(state_.tracks.size());
    const auto from=switch_?switch_->track:state_.player.track;
    if(state_.player.mode!=PlaybackMode::Mix){select(from+direction,direction);return;}
    if(direction<0&&!history_.empty()){
        const int previous=history_.back();history_.pop_back();select(previous,direction,false);return;
    }
    const int pick=std::uniform_int_distribution<int>(0,n-2)(random_);
    select(pick>=from?pick+1:pick,direction);
}
void MockPlayback::commit_track(Switch target){
    auto& p=state_.player;
    cancel_seek();
    if(target.remember&&p.mode==PlaybackMode::Mix&&target.track!=p.track){
        history_.push_back(p.track);if(history_.size()>100)history_.pop_front();
    }
    ++generation_;notify(Notice::None);
    media_paused_=true;running_=dragging_=false;time_=0;
    p.track=target.track;state_.track_direction=target.direction;
    p.position=0;p.playing=false;p.loading=wanted_;p.error.clear();
    p.media_duration=0.;awaiting_metadata_=true;
    command(Command::Load);
    if(wanted_)start();
}
void MockPlayback::finish_switch(){
    const auto next=std::exchange(switch_,std::nullopt);
    if(next)commit_track(*next);
}
void MockPlayback::cancel_seek(){seek_.reset();seeking_=false;++seek_id_;}
void MockPlayback::change_media_time(double target){
    time_=target;state_.player.position=target;seeking_=true;++seek_id_;
    command(Command::Seek);
}
void MockPlayback::request_seek(double position){
    auto& p=state_.player;
    const double duration=p.seek_duration(length());
    if(!std::isfinite(position)||!std::isfinite(duration)||duration<=0.)return;
    const auto target=std::clamp(position,0.,duration);
    p.position=target;
    const auto before=source_gain();switch_.reset();
    if(wanted_&&!media_paused_){
        if(seek_&&seek_->fading_out)seek_->target=target;
        else {cancel_seek();seek_=Seek{true,target,now_,before};}
    }else {cancel_seek();change_media_time(target);}
}
void MockPlayback::finish_seek(){
    if(!seek_||!seek_->fading_out)return;
    const auto target=seek_->target;
    if(wanted_)seek_=Seek{false,target,now_,0.};else seek_.reset();
    change_media_time(target);
}
void MockPlayback::ended(){
    media_paused_=true;running_=false;state_.player.playing=false;
    publish_time();
    if(!wanted_)return;
    if(seek_&&seek_->fading_out&&seek_->target<length()){
        finish_seek();start();return;
    }
    cancel_seek();
    if(switch_){finish_switch();return;}
    if(state_.player.mode==PlaybackMode::One){
        time_=0;state_.player.position=0;start();return;
    }
    step_track(1);
}

void MockPlayback::advance(double ms){
    if(!std::isfinite(ms)||ms<now_)return;
    // Notices are observed on a subsequent transport poll, not synthesized
    // from the click or aligned to a measured browser-frame offset.
    const auto generation=generation_, notice_id=notice_id_, seek_id=seek_id_;
    const bool metadata=awaiting_metadata_, seeked=seeking_;
    while(now_<ms){
        const auto switch_at=switch_?switch_->started_at+switch_ms:forever;
        const auto seek_at=seek_&&seek_->fading_out?seek_->started_at+seek_out_ms:forever;
        const auto ended_at=running_&&length()>0?now_+1000.*std::max(0.,length()-time_):forever;
        const auto next=std::min({ms,switch_at,seek_at,ended_at});
        if(running_)time_+=(next-now_)/1000.;
        now_=next;
        if(ended_at<=next){time_=length();ended();}
        else if(switch_at<=next)finish_switch();
        else if(seek_at<=next)finish_seek();
    }
    auto& p=state_.player;
    if(generation_==generation&&metadata&&awaiting_metadata_){
        awaiting_metadata_=false;p.media_duration=length();
    }
    if(seeked&&seek_id_==seek_id&&seeking_){
        seeking_=false;
        if(seek_&&!seek_->fading_out)seek_->started_at=now_;
    }
    if(notice_id_==notice_id){
        const auto note=std::exchange(notice_,Notice::None);
        if(note==Notice::Playing&&wanted_){running_=true;p.playing=true;p.loading=false;}
        else if(note==Notice::Paused){p.playing=false;}
    }
    if(seek_&&!seek_->fading_out&&!seeking_&&now_>=seek_->started_at+seek_in_ms)seek_.reset();
    publish_time();
}

void MockPlayback::accept(const UiAction& e){
    auto& p=state_.player;
    switch(e.kind){
    case ActionKind::SeekBegin: dragging_=p.seek_duration(length())>0.;break;
    case ActionKind::SeekCommit: request_seek(std::get<double>(e.value));dragging_=false;break;
    case ActionKind::SeekCancel: if(std::exchange(dragging_,false))p.position=time_;break;
    case ActionKind::TrackSelect: {
        const auto picked=std::get<int>(e.value);
        if(picked>=0&&picked<static_cast<int>(state_.tracks.size()))select(picked,picked<p.track?-1:1);
        break;
    }
    case ActionKind::TrackStep: step_track(std::get<int>(e.value)<0?-1:1);break;
    case ActionKind::PlayToggle:
        if(std::get<bool>(e.value)){
            if(!wanted_)start();
        }else if(wanted_){
            p.wanted=wanted_=false;p.loading=false;media_paused_=true;running_=false;
            notify(Notice::Paused);command(Command::Pause);
        }
        break;
    case ActionKind::CycleMode:
        p.mode=static_cast<PlaybackMode>(std::get<int>(e.value));history_.clear();break;
    default:break;
    }
}
void MockPlayback::failed(std::string message){
    auto& p=state_.player;
    notify(Notice::None);cancel_seek();
    p.wanted=wanted_=false;p.loading=p.playing=false;
    media_paused_=true;running_=false;p.error=std::move(message);
}
preview::Fields MockPlayback::inspect() const {
    return {{"music.media.wanted",wanted_},{"music.media.loading",state_.player.loading},
        {"music.media.metadata",state_.player.seek_duration(length())},
        {"music.media.position",time_},{"music.media.display_position",state_.player.position},
        {"music.media.gain",gain()},{"music.media.generation",static_cast<int>(generation_)},
        {"music.media.switch_target",switch_?switch_->track:-1},
        {"music.media.switch_due_ms",switch_?switch_->started_at+switch_ms:-1.},
        {"music.media.seek_phase",seek_?(seek_->fading_out?1:2):0},
        {"music.media.seek_target",seek_?seek_->target:-1.}};
}
}
