#include "mock_playback.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace persona;
using A=ActionKind;
using K=SampleAudioCommand::Kind;
void check(bool ok,const char* description){if(!ok)throw std::runtime_error(description);}
bool near(double a,double b){return std::abs(a-b)<1e-8;}

struct Test {
    UiState state=UiState::defaults();
    MockPlayback playback{state};
    Test(){for(auto& track:state.tracks)track.seconds=60.;}
    const Player& player() const{return state.player;}
    void send(A a,preview::Value value=false){playback.accept({a,"test",value});}
    void at(double ms){playback.advance(ms);}
    void start(){send(A::PlayToggle,true);at(10.);check(player().playing,"transport Playing notice starts playback");}
    double actual() const{return std::get<double>(playback.inspect().at("music.media.position"));}
};

void requests_are_not_notices(){
    Test t;
    t.send(A::PlayToggle,true);
    check(t.player().wants_playback()&&t.player().loading&&!t.player().playing,"request is loading, not Playing");
    t.send(A::PlayToggle,false);
    t.at(8);
    check(!t.player().loading&&!t.player().playing&&!t.player().wants_playback(),"rapid reverse invalidates stale Playing");
    t.send(A::PlayToggle,true);t.at(22);t.at(42);
    check(t.player().playing&&near(t.player().position,.02),"time advances from the Playing notice, not click");
    t.send(A::PlayToggle,false);
    check(t.player().playing&&!t.player().wants_playback(),"pause request is immediate but notified state has not changed");
    t.at(58);
    check(!t.player().playing&&near(t.player().position,.02),"pause stops the physical clock before UI notice");
}

void switch_retargets_and_reverses(){
    Test t;t.start();t.at(5010);
    t.send(A::TrackStep,1);
    t.at(5110);t.send(A::TrackStep,1);
    t.at(5210);t.send(A::TrackStep,-1);
    check(t.player().track==0&&t.player().playing&&near(t.playback.gain(),1.-200./450.),"three clicks share one fade with no early commit");
    t.at(5459.99);check(t.player().track==0,"track stays committed until the first deadline");
    t.at(5460.);
    check(t.player().track==1&&t.state.track_direction==-1&&t.player().loading&&!t.player().playing
        &&near(t.player().position,0.)&&near(t.playback.gain(),0.)&&t.player().seek_duration(60.)==0.,"last direction and target commit under one timer");
    const auto ops=t.playback.take_commands();
    check(ops.size()==3&&ops[1].kind==K::Load&&ops[2].kind==K::Play&&ops[2].track==1,"handoff emits one Load and one Play");
    t.send(A::SeekCommit,20.);
    check(t.player().position==0.,"seeking is blocked until metadata changes");
    t.at(5480);
    check(t.player().playing&&t.player().seek_duration(0.)==60.,"metadata and actual playback acknowledged separately from commit");
    t.send(A::TrackStep,1);t.at(5580);t.send(A::PlayToggle,false);t.at(5930);
    check(t.player().track==2&&!t.player().playing&&!t.player().loading,"pause does not cancel the armed switch or resume the new track");
}

void seek_coalesces_and_cancels_switch(){
    Test t;t.start();t.at(5010);t.send(A::TrackStep,1);
    t.at(5060);t.send(A::SeekBegin,11.);t.at(5070);
    check(near(t.player().position,5.05)&&near(t.actual(),5.06),"drag freezes published time, not the media clock");
    t.send(A::SeekCancel);
    check(near(t.player().position,5.06),"cancel restores the actual media position");
    t.send(A::SeekCommit,27.);t.at(5100);t.send(A::SeekCommit,33.);
    check(t.player().position==33.&&t.actual()<6&&t.player().track==0,"rapid seek publishes the latest preview and cancels queued switch");
    t.at(5149.99);check(t.actual()<6,"coalesced seek still fades from original segment");
    t.at(5150);check(near(t.actual(),33.)&&near(t.playback.gain(),0.),"first 80ms deadline jumps to last requested position");
    t.at(5160);check(near(t.playback.gain(),0.),"seek-in begins at seeked acknowledgement");
    t.at(5250);check(near(t.playback.gain(),.5),"seek-in reaches half gain after 90ms");
    t.at(5340);check(near(t.playback.gain(),1.)&&t.player().track==0,"gain completes in 180ms, old switch does not reappear");
    t.send(A::PlayToggle,false);t.at(5350);t.send(A::SeekCommit,-3.);
    check(t.player().position==0.&&t.actual()==0.,"paused seeks clamp and commit immediately");
}

void modes_and_resume(){
    Test t;
    t.send(A::CycleMode,1);t.send(A::TrackStep,1);
    check(t.player().mode==PlaybackMode::One&&t.player().track==1,"single repeats on end, not transport next");
    t.state.tracks[1].seconds=.01;t.start();t.at(20);
    check(t.player().track==1&&near(t.player().position,0.)&&t.player().loading,"natural end reloads the same audio position in single mode");
    t.at(21);check(t.player().playing,"single-mode restart waits for media notification");
    t.send(A::PlayToggle,false);t.at(22);t.send(A::CycleMode,2);
    t.send(A::TrackSelect,4);t.send(A::TrackStep,1);
    check(t.player().track!=4,"shuffle excludes the current track");
    t.send(A::TrackStep,-1);
    check(t.player().track==4&&t.state.track_direction==-1,"shuffle previous takes history rather than order");
    t.send(A::CycleMode,0);t.send(A::TrackStep,1);
    check(t.player().track==0,"sequence wraps last to first");
    t.send(A::PlayToggle,true);t.playback.failed("SAMPLE ERROR");t.at(100);
    check(t.player().error=="SAMPLE ERROR"&&!t.player().playing&&!t.player().wants_playback(),"media failure invalidates pending start");
}
}

int main(){
    try{requests_are_not_notices();switch_retargets_and_reverses();seek_coalesces_and_cancels_switch();modes_and_resume();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"mock media requests, queue/reversal, seek and playback modes passed\n";
}
