#include <aaudio/AAudio.h>
#include <jni.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h" // dr_libs dfbebc36e7a17a0f9511798c1bd77d96f0e74413; license in header.

namespace {
struct Song {
    drmp3 mp3{};
    bool opened=false;
    AAudioStream *out=nullptr;
    int peak=0;
    ~Song(){if(out){AAudioStream_requestStop(out); AAudioStream_close(out);} if(opened)drmp3_uninit(&mp3);}
};
void check(aaudio_result_t r){if(r<0)throw std::runtime_error(AAudio_convertResultToText(r));}
void fail(JNIEnv *e,const char* msg){e->ThrowNew(e->FindClass("java/io/IOException"),msg);}
}
extern "C" JNIEXPORT jlong JNICALL Java_dev_persona_overlay_SongOutput_open(JNIEnv* e,jclass,jstring path,jint ms){
    try{
        auto s=std::make_unique<Song>();
        const char* name=e->GetStringUTFChars(path,nullptr); if(!name)return 0;
        s->opened=drmp3_init_file(&s->mp3,name,nullptr);e->ReleaseStringUTFChars(path,name);
        if(!s->opened||s->mp3.channels!=2)throw std::runtime_error("not a decodable stereo MP3");
        if(ms>0&&!drmp3_seek_to_pcm_frame(&s->mp3,uint64_t(ms)*s->mp3.sampleRate/1000))throw std::runtime_error("seek failed");
        AAudioStreamBuilder* b=nullptr;check(AAudio_createStreamBuilder(&b));
        AAudioStreamBuilder_setDirection(b,AAUDIO_DIRECTION_OUTPUT); AAudioStreamBuilder_setUsage(b,AAUDIO_USAGE_MEDIA);
        AAudioStreamBuilder_setContentType(b,AAUDIO_CONTENT_TYPE_MUSIC); AAudioStreamBuilder_setSharingMode(b,AAUDIO_SHARING_MODE_SHARED);
        AAudioStreamBuilder_setSampleRate(b,s->mp3.sampleRate); AAudioStreamBuilder_setChannelCount(b,2);
        AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_I16);
        auto r=AAudioStreamBuilder_openStream(b,&s->out);AAudioStreamBuilder_delete(b);check(r);
        check(AAudioStream_requestStart(s->out));return reinterpret_cast<jlong>(s.release());
    }catch(const std::exception& ex){fail(e,ex.what());return 0;}
}
extern "C" JNIEXPORT jint JNICALL Java_dev_persona_overlay_SongOutput_pump(JNIEnv* e,jclass,jlong ptr,jfloat gain,jboolean silent){
    auto& s=*reinterpret_cast<Song*>(ptr);std::array<drmp3_int16,2048> pcm;
    const int n=int(drmp3_read_pcm_frames_s16(&s.mp3,1024,pcm.data()));
    for(int i=0;i<2*n;i++){
        const int sample=int(std::lround(pcm[i]*std::clamp(gain,0.f,1.f)));
        s.peak=std::max(s.peak,std::abs(sample));pcm[i]=silent?0:sample;
    }
    for(int sent=0;sent<n;){const int w=AAudioStream_write(s.out,pcm.data()+2*sent,n-sent,150000000);
        if(w<=0){fail(e,w==0?"audio output stalled":AAudio_convertResultToText(w));return -1;}sent+=w;}
    return n;
}
extern "C" JNIEXPORT jlong JNICALL Java_dev_persona_overlay_SongOutput_frames(JNIEnv*,jclass,jlong ptr){return AAudioStream_getFramesRead(reinterpret_cast<Song*>(ptr)->out);}
extern "C" JNIEXPORT jint JNICALL Java_dev_persona_overlay_SongOutput_peak(JNIEnv*,jclass,jlong ptr){return reinterpret_cast<Song*>(ptr)->peak;}
extern "C" JNIEXPORT void JNICALL Java_dev_persona_overlay_SongOutput_close(JNIEnv*,jclass,jlong ptr){delete reinterpret_cast<Song*>(ptr);}
