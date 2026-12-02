#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <EGL/egl.h>
#include <cstring>
#include <android/bitmap.h>
#ifdef PERSONA_OFFSCREEN_TEST
#include <android/imagedecoder.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#include <android/log.h>
#include <jni.h>
#include <android/choreographer.h>
#include "persona.hpp"
#include "volume_buttons.hpp"
#include "mock_playback.hpp"
#include "island_rail_geometry.hpp"
#include "imgui_impl_opengl3.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {
AChoreographer* rootClock=nullptr;
JNIEnv* rootClockEnv=nullptr;
jobject rootClockHost=nullptr;
jmethodID rootClockMethod=nullptr;
void rootVsync(int64_t timestamp,void*) {
    if(!rootClockHost)return;
    rootClockEnv->CallVoidMethod(rootClockHost,rootClockMethod,static_cast<jlong>(timestamp));
    if(rootClockEnv->ExceptionCheck()){rootClockEnv->ExceptionDescribe();rootClockEnv->ExceptionClear();return;}
    AChoreographer_postFrameCallback64(rootClock,rootVsync,nullptr);
}
}
extern "C" JNIEXPORT void JNICALL Java_dev_persona_overlay_RootHost_nativeStartClock(JNIEnv* env,jclass,jobject host){
    rootClockEnv=env;rootClockHost=env->NewGlobalRef(host);
    rootClockMethod=env->GetMethodID(env->GetObjectClass(host),"onVsync","(J)V");
    rootClock=AChoreographer_getInstance();AChoreographer_postFrameCallback64(rootClock,rootVsync,nullptr);
}
extern "C" JNIEXPORT void JNICALL Java_dev_persona_overlay_RootHost_nativeStopClock(JNIEnv* env,jclass){
    if(rootClockHost)env->DeleteGlobalRef(rootClockHost);rootClockHost=nullptr;
}

namespace {
using Clock=std::chrono::steady_clock;
using namespace persona;
const char* tag="PersonaMobile";
std::atomic<int> pss{-1}, gpu{-1}, thermal{-1};
std::atomic<float> cpu{-1};
double ms(Clock::duration t) {return std::chrono::duration<double,std::milli>(t).count();}

GLuint shader(GLenum type, const char* source) {
    GLuint id=glCreateShader(type);
    glShaderSource(id,1,&source,nullptr);
    glCompileShader(id);
    GLint ok=0; glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[1024]{};glGetShaderInfoLog(id,sizeof(log),nullptr,log);glDeleteShader(id);throw std::runtime_error(log);}
    return id;
}

struct Target {
    static inline unsigned allocations=0;
    GLuint image=0,fbo=0;
    int w=0,h=0;
    void scratch(int width,int height){
        // Scratch textures are read with integer coordinates. Keep a bounded
        // capacity and clip all passes to the active rectangle, including blur.
        if(w>=width&&h>=height)return;
        const int nw=std::max(w,(width+63)&~63),nh=std::max(h,(height+63)&~63);
        if(int64_t(nw)*nh>std::max<int64_t>(3*1024*1024,int64_t(width)*height*2))resize(width,height);
        else resize(nw,nh);
    }
    void resize(int width,int height){
        if(w==width&&h==height)return;
        ++allocations;
        if(!image)glGenTextures(1,&image);
        if(!fbo)glGenFramebuffers(1,&fbo);
        glBindTexture(GL_TEXTURE_2D,image);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,image,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("incomplete layer framebuffer");
        w=width;h=height;
    }
};

class Assets final : public preview::AssetLoader {
    JNIEnv* env_;
    jobject activity_;
    jmethodID bitmap_,audio_;
    std::map<std::pair<std::filesystem::path,bool>,preview::Image> textures_;
    Target source_,temporary_;
    std::deque<Target> outputs_;
    GLuint program_=0, vao_=0;
    std::map<std::pair<float,float>,GLuint> tiles_;
    GLuint tile(float inner,float outer){
        auto& id=tiles_[{inner,outer}];if(id)return id;
        constexpr int n=64;std::array<unsigned char,n*n*4> pixels;
        pixels.fill(255);
        for(int y=0;y<n;++y)for(int x=0;x<n;++x){
            float r=std::hypot((x+.5f)/n-.5f,(y+.5f)/n-.5f);
            pixels[(y*n+x)*4+3]=static_cast<unsigned char>(std::lround(255*std::clamp((outer-r)/(outer-inner),0.f,1.f)));
        }
        glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,n,n,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());glGenerateMipmap(GL_TEXTURE_2D);
        return id;
    }
    GLint direction_=-1,decode_=-1,weights_=-1,radius_=-1,tone_=-1,activeSize_=-1;
    void initFilter(){
        if(program_)return;
        constexpr const char* vert=R"glsl(#version 300 es
            void main() { gl_Position=vec4(gl_VertexID==1 ? 3. : -1., gl_VertexID==2 ? 3. : -1.,0.,1.); }
        )glsl";
        constexpr const char* frag=R"glsl(#version 300 es
            precision highp float;
            uniform highp sampler2D original;
            uniform ivec2 direction;
            uniform ivec2 activeSize;
            uniform bool finalPass;
            uniform int radius;
            uniform float weights[73];
            uniform vec2 tone;
            out vec4 color;
            vec4 readAt(ivec2 p,ivec2 bounds) {
                if(any(lessThan(p,ivec2(0))) || any(greaterThanEqual(p,bounds))) return vec4(0.);
                return texelFetch(original,p,0);
            }
            void main(){
                ivec2 size=activeSize, p=ivec2(gl_FragCoord.xy);
                if(finalPass) p.y=size.y-1-p.y;
                vec4 c=readAt(p,size)*weights[0];
                for(int i=1;i<=radius;++i) c+=weights[i]*(readAt(p+direction*i,size)+readAt(p-direction*i,size));
                if(finalPass && c.a>0.) {
                    c.rgb/=c.a;
                    if(tone.x!=1. || tone.y!=1.) c.rgb=clamp((clamp(c.rgb*tone.x,0.,1.)-.5)*tone.y+.5,0.,1.);
                }
                color=c;
            }
        )glsl";
        const GLuint vs=shader(GL_VERTEX_SHADER,vert),fs=shader(GL_FRAGMENT_SHADER,frag);
        program_=glCreateProgram();glAttachShader(program_,vs);glAttachShader(program_,fs);glLinkProgram(program_);
        glDeleteShader(vs);glDeleteShader(fs);
        GLint ok=0;glGetProgramiv(program_,GL_LINK_STATUS,&ok);
        if(!ok)throw std::runtime_error("layer shader link failed");
        glUseProgram(program_);glUniform1i(glGetUniformLocation(program_,"original"),0);
        direction_=glGetUniformLocation(program_,"direction");decode_=glGetUniformLocation(program_,"finalPass");
        activeSize_=glGetUniformLocation(program_,"activeSize");
        weights_=glGetUniformLocation(program_,"weights[0]");radius_=glGetUniformLocation(program_,"radius");
        tone_=glGetUniformLocation(program_,"tone");glGenVertexArrays(1,&vao_);
    }
    void filter(const Target& out,const Target& from,bool final,float sigma,float brightness,float contrast,int w,int h){
        const int radius=std::clamp(static_cast<int>(std::ceil(3*sigma)),0,72);
        float weights[73]{1};float total=1;
        for(int i=1;i<=radius;++i){weights[i]=std::exp(-.5f*i*i/(sigma*sigma));total+=2*weights[i];}
        for(int i=0;i<=radius;++i)weights[i]/=total;
        glBindFramebuffer(GL_FRAMEBUFFER,out.fbo);glViewport(0,0,w,h);
        glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
        glUseProgram(program_);glBindVertexArray(vao_);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,from.image);
        glUniform2i(direction_,final?0:1,final?1:0);glUniform1i(decode_,final);glUniform1i(radius_,radius);
        glUniform2i(activeSize_,w,h);
        glUniform1fv(weights_,radius+1,weights);glUniform2f(tone_,brightness,contrast);
        glDrawArrays(GL_TRIANGLES,0,3);
    }
    preview::Image load(const std::filesystem::path& file,bool mip){
        const auto key=std::make_pair(file,mip);
        if(auto it=textures_.find(key);it!=textures_.end())return it->second;
        AndroidBitmapInfo info{};void* bytes=nullptr;
        jobject bitmap=nullptr;
#ifdef PERSONA_OFFSCREEN_TEST
        std::vector<unsigned char> decoded;
        if(!env_){
            int fd=open(file.c_str(),O_RDONLY);AImageDecoder* decoder=nullptr;
            if(fd<0||AImageDecoder_createFromFd(fd,&decoder)!=0)throw std::runtime_error("decode "+file.string());
            auto hdr=AImageDecoder_getHeaderInfo(decoder);info.width=AImageDecoderHeaderInfo_getWidth(hdr);info.height=AImageDecoderHeaderInfo_getHeight(hdr);
            AImageDecoder_setAndroidBitmapFormat(decoder,ANDROID_BITMAP_FORMAT_RGBA_8888);
            AImageDecoder_setUnpremultipliedRequired(decoder,true);
            info.stride=info.width*4;decoded.resize(size_t(info.stride)*info.height);
            int rc=AImageDecoder_decodeImage(decoder,decoded.data(),info.stride,decoded.size());AImageDecoder_delete(decoder);close(fd);
            if(rc!=0)throw std::runtime_error("decode pixels "+file.string());bytes=decoded.data();
        }else
#endif
        {
        auto path=env_->NewStringUTF(file.c_str());
        bitmap=env_->CallObjectMethod(activity_,bitmap_,path);env_->DeleteLocalRef(path);
        if(!bitmap || AndroidBitmap_getInfo(env_,bitmap,&info)<0 || info.format!=ANDROID_BITMAP_FORMAT_RGBA_8888 ||
           AndroidBitmap_lockPixels(env_,bitmap,&bytes)<0)throw std::runtime_error("bitmap decode: "+file.filename().string());
        }
        GLuint id=0;glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,mip?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,info.stride/4);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,info.width,info.height,0,GL_RGBA,GL_UNSIGNED_BYTE,bytes);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        if(mip)glGenerateMipmap(GL_TEXTURE_2D);
        if(bitmap){AndroidBitmap_unlockPixels(env_,bitmap);env_->DeleteLocalRef(bitmap);}
        const preview::Image image{id,static_cast<int>(info.width),static_cast<int>(info.height)};
        textures_.emplace(key,image);return image;
    }
public:
    unsigned passes=0, layers=0;
    std::uint64_t layerPixels=0;
    Assets(JNIEnv* env,jobject activity):env_(env),activity_(env?env->NewGlobalRef(activity):nullptr){
        if(!env_)return;
        auto cls=env_->GetObjectClass(activity_);
        bitmap_=env_->GetMethodID(cls,"decodeBitmap","(Ljava/lang/String;)Landroid/graphics/Bitmap;");
        audio_=env_->GetMethodID(cls,"audio","(IIIZF)V");env_->DeleteLocalRef(cls);
    }
    ~Assets() override {if(activity_)env_->DeleteGlobalRef(activity_);}
    void audio(int op,int track,int at,bool resume,float gain){
        env_->CallVoidMethod(activity_,audio_,op,track,at,static_cast<jboolean>(resume),gain);
    }
    void warm(){initFilter();tile(.28f*.70710678f,.30f*.70710678f);tile(.25f*.70710678f,.27f*.70710678f);}
    void begin(){passes=layers=0;layerPixels=0;Target::allocations=0;}
    bool draw_radial_tiles(ImDrawList& list,std::span<const ImVec2> points,float period,float inner,float outer,ImU32 color) override {
#ifdef PERSONA_OFFSCREEN_TEST
        if(legacy)return false;
#endif
        list.PushTextureID(tile(inner/period,outer/period));
        int first=list.VtxBuffer.Size;list.AddConvexPolyFilled(points.data(),int(points.size()),color);
        for(int i=first;i<list.VtxBuffer.Size;++i){auto& v=list.VtxBuffer[i];v.uv={v.pos.x/period,v.pos.y/period};}
        list.PopTextureID();return true;
    }
    bool draw_radial_halftone(ImDrawList& list,std::span<const ImVec2> positions,std::span<const ImVec2> pattern,float period,float inner,float outer,ImU32 color) override {
#ifdef PERSONA_OFFSCREEN_TEST
        if(legacy)return false;
#endif
        list.PushTextureID(tile(inner*.70710678f,outer*.70710678f));
        int count=int(positions.size());list.PrimReserve(count,count);
        for(int i=0;i<count;++i)list.PrimVtx(positions[i],{pattern[i].x/period,pattern[i].y/period},color);
        list.PopTextureID();return true;
    }
    preview::Image image(const std::filesystem::path& file) override {return load(file,false);}
    preview::Image minified_image(const std::filesystem::path& file) override {return load(file,true);}
    preview::Image glyph_atlas(const std::filesystem::path& file) override {
        const auto atlas=load(file,true);ImGui_ImplOpenGL3_SetPersonaGlyphAtlas(atlas.texture);return atlas;
    }
    bool has_filtered_layers()const override{return true;}
#ifdef PERSONA_OFFSCREEN_TEST
    bool legacy=false,fixedScratch=false;
#endif
    preview::Image filtered_layer(ImDrawList& list,ImVec4 bounds,float sigma)override{return render(list,bounds,sigma,1,1);}
    preview::Image adjusted_layer(ImDrawList& list,ImVec4 bounds,float b,float c)override{return render(list,bounds,0,b,c);}
    preview::Image render(ImDrawList& list,ImVec4 bounds,float sigma,float b,float c){
        const int w=static_cast<int>(std::ceil(bounds.z-bounds.x)),h=static_cast<int>(std::ceil(bounds.w-bounds.y));
        if(w<1||h<1||w>4096||h>4096||layers>=96)return {};
        initFilter();
#ifdef PERSONA_OFFSCREEN_TEST
        if(fixedScratch) source_.resize(w,h);else
#endif
        source_.scratch(w,h);
        if(layers==outputs_.size())outputs_.emplace_back();
        auto& out=outputs_[layers++];out.resize(w,h);
        glBindFramebuffer(GL_FRAMEBUFFER,source_.fbo);glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
        ImDrawData data;data.Valid=true;data.DisplayPos={bounds.x,bounds.y};
        data.DisplaySize={static_cast<float>(w),static_cast<float>(h)};data.FramebufferScale={1,1};data.AddDrawList(&list);
        ImGui_ImplOpenGL3_RenderDrawData(&data);
        if(sigma>0){
#ifdef PERSONA_OFFSCREEN_TEST
            if(fixedScratch) temporary_.resize(w,h);else
#endif
            temporary_.scratch(w,h);filter(temporary_,source_,false,sigma,1,1,w,h);
        }
        filter(out,sigma>0?temporary_:source_,true,sigma,b,c,w,h);
        passes+=sigma>0?3:2;layerPixels+=static_cast<std::uint64_t>(w)*h*(sigma>0?3:2);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        return {out.image,w,h};
    }
};

std::vector<std::string> cells(const std::string& line){
    std::istringstream in(line);std::vector<std::string> values;std::string s;
    while(std::getline(in,s,'\t'))values.push_back(std::move(s));
    return values;
}

struct Demo {
    Assets assets;
    GLuint drawQuery=0; bool queryPending=false; unsigned queryTick=0;
    PFNGLGETQUERYOBJECTUI64VEXTPROC readNs=nullptr; double drawMs=-1;
    void initTimer(){
        GLint count=0;glGetIntegerv(GL_NUM_EXTENSIONS,&count);
        for(int i=0;i<count;++i)if(!std::strcmp(reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS,i)),"GL_EXT_disjoint_timer_query")){
            readNs=reinterpret_cast<PFNGLGETQUERYOBJECTUI64VEXTPROC>(eglGetProcAddress("glGetQueryObjectui64vEXT"));
            GLint bits=0;glGetQueryiv(GL_TIME_ELAPSED_EXT,GL_QUERY_COUNTER_BITS_EXT,&bits);
            if(bits>0&&readNs)glGenQueries(1,&drawQuery);break;
        }
    }
    ~Demo(){if(drawQuery)glDeleteQueries(1,&drawQuery);}
    bool sampleDraw(){
        if(!drawQuery)return false;
        if(queryPending){GLuint available=0;glGetQueryObjectuiv(drawQuery,GL_QUERY_RESULT_AVAILABLE,&available);
            if(!available)return false;
            GLuint64 ns=0;readNs(drawQuery,GL_QUERY_RESULT_EXT,&ns);GLint bad=0;glGetIntegerv(GL_GPU_DISJOINT_EXT,&bad);
            drawMs=bad||!ns?-1:double(ns)/1e6;queryPending=false;
        }
        if(queryTick++%30)return false;
        GLint discard=0;glGetIntegerv(GL_GPU_DISJOINT_EXT,&discard);
        glBeginQuery(GL_TIME_ELAPSED_EXT,drawQuery);return true;
    }
    UiState state=UiState::defaults();
    Controller controller{preview::PersonaLayout::Demo};
    VolumeButtons volume;
    double nextWakePoll=0;
    MockPlayback playback{state};
    std::unique_ptr<Painter> painter;
    struct Input {int kind;float x,y;double duration;float density;};
    struct Sample {double at,interval,submit;unsigned allocs,passes;std::uint64_t filterPixels;int vertices,phase;};
    std::array<Sample,8192> trace{};size_t written=0;
    void dump(const char* path){
        std::ofstream out(path);out<<"t_ms,render_interval_ms,cpu_submit_ms,target_allocs,layer_passes,layer_pixels,main_vertices,menu_phase\n";
        for(size_t i=written-std::min(written,trace.size());i<written;++i){const auto& r=trace[i%trace.size()];
            out<<r.at<<','<<r.interval<<','<<r.submit<<','<<r.allocs<<','<<r.passes<<','<<r.filterPixels<<','<<r.vertices<<','<<r.phase<<'\n';}
    }
    std::deque<Input> input;
    Clock::time_point begin=Clock::now(),last{},window=begin;
    std::vector<double> intervals, work;
    float width=0,height=0,gain=-1;
    ImVec2 pointer{},origin{};
    bool held=false, swiping=false, scrollCandidate=false;
    std::uint64_t passes=0, pixels=0;
    Demo(JNIEnv* env,jobject activity,const std::filesystem::path& path):assets(env,activity){
        ImGui_ImplOpenGL3_Init("#version 300 es");
        assets.warm();
        initTimer();
        painter=std::make_unique<Painter>(assets,path,false);
        std::ifstream catalogue(path/"tracks.tsv");std::string line;
        for(std::size_t i=0;i<state.tracks.size();++i){
            if(!std::getline(catalogue,line))throw std::runtime_error("missing track catalogue");
            const auto t=cells(line);
            if(t.size()!=5)throw std::runtime_error("invalid track catalogue");
            state.tracks[i]={t[0],t[1],std::stod(t[2]),std::stof(t[3]),std::stof(t[4])};
            std::ifstream lyrics(path/("song-"+std::to_string(i+1)+".tsv"));
            while(std::getline(lyrics,line)){const auto v=cells(line);if(v.size()>=2)state.lyrics[i].push_back({std::stod(v[0]),v[1],v.size()>2?v[2]:""});}
        }
        for(auto* m:{&state.main_monitor,&state.island_monitor}){
            *m={}; m->real=true;m->fps=0;m->cpu=-1;m->gpu=-1;m->memory=-1;m->ping=-1;m->history.fill(0);
        }
        __android_log_print(ANDROID_LOG_INFO,tag,"renderer=%s",reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
        intervals.reserve(150);work.reserve(150);
    }
    void apply(const UiAction& action){
        if(action.kind==ActionKind::Set){
            const auto value=std::get_if<bool>(&action.value);
            state.set(action.field,value?static_cast<int>(*value):std::get<int>(action.value));
        }else if(action.kind==ActionKind::Reset)state.options=UiState::defaults().options;
        else playback.accept(action);
    }
    void tickInput(double now){
        auto& sh=controller.shell;
        if(sh.hidden&&now>=nextWakePoll){nextWakePoll=now+33;if(volume.wake()){volume.closeAll();controller.wake_capsule(now);}}
        auto tick=[&](const Input* p){
            preview::Frame f; f.ms=now;f.size={width,height};f.pos=pointer;f.touch=true;
            const int k=p?p->kind:-1;
            const ImVec2 pos=p?ImVec2{p->x,p->y}:pointer;
            if(k==0)sh.consume=false;
            if(k==3||k==4)sh.candidate=HitKind::None;
            if(k==1||k==2)sh.moved(pos);
            if(sh.candidate!=HitKind::None&&(k==1?p->duration>=650:sh.progress(now)>=1)){
                const auto target=sh.candidate;sh.candidate=HitKind::None;sh.consume=true;
                held=swiping=scrollCandidate=false;f.cancel=true;f.hovered=false;
                for(const auto& a:controller.update(f,state))apply(a);
                if(target==HitKind::Island){if(volume.arm()){controller.dismiss_outside_tap(now);sh.show(false,now);}else sh.keyErrorUntil=now+2200;}
                else if(PERSONA_ALLOW_EXIT)sh.prompt(true,now);
            }
            if(sh.consume||sh.dialog||sh.sheet.value(now)>.001f){
                if(!sh.consume&&sh.dialog){
                    if(k==0){sh.start=pos;sh.button=sh.pick(f.size,pos,now);}
                    if(k==2&&std::hypot(pos.x-sh.start.x,pos.y-sh.start.y)>sh.slop)sh.button=0;
                    if(k==3)sh.button=0;
                    if(k==1){const int pick=sh.pick(f.size,pos,now);if(pick&&pick==sh.button){sh.quit=PERSONA_ALLOW_EXIT&&pick==2;sh.prompt(false,now);}sh.button=0;}
                    if(k==4)sh.prompt(false,now);
                }
                if(k==1||k==3)sh.consume=false;
                f.hovered=false;for(const auto& a:controller.update(f,state))apply(a);return;
            }
            if(p){
                f.pos={p->x,p->y};
                if(p->kind==4)controller.dismiss_outside_tap(now);
                f.contact_ms=p->duration;f.density=p->density;
                f.pressed=p->kind==0; f.released=p->kind==1; f.moved=p->kind==2; f.cancel=p->kind==3;
                if(f.pressed){origin=f.pos;held=true;swiping=false;
                    const auto layout=controller.layout({width,height},state);
                    const auto local=layout.local(layout.row_clip);
                    scrollCandidate=controller.visible()&&local.has(f.pos)&&f.pos.x<local.x+local.w-90*layout.panel_scale;
                }
                if(f.moved && held && scrollCandidate){
                    if(!swiping && std::abs(f.pos.y-origin.y)>10*f.density && std::abs(f.pos.y-origin.y)>std::abs(f.pos.x-origin.x)*1.5f){f.cancel=true;swiping=true;f.pan_pixels=f.pos.y-origin.y;}
                    else if(swiping)f.pan_pixels=f.pos.y-pointer.y;
                }
                if(f.released||p->kind==3){held=false;if(swiping)f.released=false;swiping=false;}
                pointer=f.pos;
            }
            f.held=held&&!swiping;f.hovered=(f.held||f.released)&&!f.cancel;
            for(const auto& action:controller.update(f,state))apply(action);
            if(f.pressed)sh.begin(controller.pressed.kind,pointer,f.density,now,PERSONA_ALLOW_EXIT&&!controller.visible());
            if(f.released||f.cancel)sh.candidate=HitKind::None;
            if(f.pressed){auto k=controller.pressed.kind;scrollCandidate=scrollCandidate&&(k==HitKind::ScrollBody||k==HitKind::Option||k==HitKind::Swatch);}
        };
        if(input.empty())tick(nullptr);
        else while(!input.empty()){const auto item=input.front();input.pop_front();tick(&item);}
    }
    void frame(float refresh,bool log){
        if(width<1||height<1)return;
        const auto start=Clock::now();
        double delta=last==Clock::time_point{}?1000./120:ms(start-last);last=start;
        if(delta>500){intervals.clear();work.clear();passes=pixels=0;window=start;}
        else intervals.push_back(delta);
        const double now=ms(start-begin);
        ImGui_ImplOpenGL3_NewFrame();
        auto* atlas=ImGui::GetIO().Fonts;
        if(atlas->TexID && (atlas->TexPixelsAlpha8||atlas->TexPixelsRGBA32)){
            __android_log_print(ANDROID_LOG_INFO,tag,"atlas_cpu_release_bytes=%lld",1LL*atlas->TexWidth*atlas->TexHeight*((atlas->TexPixelsAlpha8?1:0)+(atlas->TexPixelsRGBA32?4:0)));
            atlas->ClearTexData(); // Keep glyph tables, source fonts and the unchanged GPU texture.
        }
        auto& io=ImGui::GetIO();io.DisplaySize={width,height};io.DisplayFramebufferScale={1,1};io.DeltaTime=std::clamp(delta/1000.,.0001,.1);
        ImGui::NewFrame();assets.begin();
        playback.advance(now);tickInput(now);
        for(const auto& op:playback.take_commands())assets.audio(static_cast<int>(op.kind),op.track,static_cast<int>(1000*op.position),op.resume,op.gain);
        const float nextGain=playback.gain();
        if(std::abs(nextGain-gain)>.01f){gain=nextGain;assets.audio(4,0,0,false,gain);}
        controller.sync(state,painter->compact_lyric_advance(state));
        painter->draw(*ImGui::GetBackgroundDrawList(),{width,height},controller,state,ImGui::GetForegroundDrawList());
        ImGui::Render();
        // Each bounded system surface is presented separately from the same frame.
        work.push_back(ms(Clock::now()-start));passes+=assets.passes;pixels+=assets.layerPixels;
        if(log)trace[written++%trace.size()]={now,delta,work.back(),Target::allocations,assets.passes,assets.layerPixels,ImGui::GetDrawData()->TotalVtxCount,int(controller.phase)};
        const auto elapsed=ms(start-window);
        if(elapsed>=1000 && !intervals.empty()){
            std::sort(intervals.begin(),intervals.end());std::sort(work.begin(),work.end());
            const auto percentile=[](const auto& v,double p){return v[static_cast<std::size_t>(std::ceil(p*v.size()))-1];};
            const double fps=1000.*intervals.size()/elapsed, p95=percentile(intervals,.95), p99=percentile(intervals,.99);
            const double submit95=percentile(work,.95);
            const auto longFrames=std::count_if(intervals.begin(),intervals.end(),[&](double t){return t>1500./std::max(1.f,std::min(120.f,refresh));});
            const auto mem=pss.load();const auto cp=cpu.load();const auto gp=gpu.load();const auto heat=thermal.load();
            for(auto* m:{&state.main_monitor,&state.island_monitor}){
                m->fps=static_cast<int>(std::round(fps));m->cpu=static_cast<int>(std::round(cp));m->gpu=gp;
                m->memory=mem<0?-1:mem/1024.;m->frame_p95=p95;m->refresh=refresh;m->thermal=heat;
                m->gpu_draw_ms=drawMs;
                std::rotate(m->history.begin(),m->history.begin()+1,m->history.end());m->history.back()=std::min(100.,100*fps/120);
            }
            if(log)__android_log_print(ANDROID_LOG_INFO,tag,
                "sample scene=%s fps=%.1f refresh_hz=%.1f cpu_one_core_pct=%.1f gpu_final_ms=%.3f app_pss_mib=%.1f thermal=%d interval_p95_ms=%.2f interval_p99_ms=%.2f submit_p95_ms=%.2f late=%zu frames=%zu layer_passes_per_frame=%.1f layer_mpix_per_frame=%.2f",
                controller.expanded?"island":controller.visible()?"menu":"idle",fps,refresh,cp,drawMs,mem/1024.,heat,p95,p99,submit95,
                static_cast<std::size_t>(longFrames),intervals.size(),static_cast<double>(passes)/work.size(),pixels/(1e6*work.size()));
            intervals.clear();work.clear();passes=pixels=0;window=start;
        }
    }
};

std::unique_ptr<Demo> demo;
void fail(JNIEnv* env,const std::exception& e){
    __android_log_print(ANDROID_LOG_ERROR,tag,"%s",e.what());
    if(!env->ExceptionCheck())env->ThrowNew(env->FindClass("java/lang/IllegalStateException"),e.what());
}
}

#define JNI_DEMO(name) Java_dev_persona_overlay_RootHost_native##name
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Init)(JNIEnv* env,jclass,jobject activity,jstring path){
    try{
        if(demo){demo.reset();ImGui_ImplOpenGL3_Shutdown();ImGui::DestroyContext();}
        const char* text=env->GetStringUTFChars(path,nullptr);
        const std::filesystem::path folder(text);env->ReleaseStringUTFChars(path,text);
        ImGui::CreateContext();ImGui::GetIO().IniFilename=nullptr;ImGui::GetIO().LogFilename=nullptr;
        demo=std::make_unique<Demo>(env,activity,folder);
    }catch(const std::exception& e){fail(env,e);}
}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Resize)(JNIEnv*,jclass,jint w,jint h){if(demo){demo->width=w;demo->height=h;}}
extern "C" JNIEXPORT jboolean JNICALL JNI_DEMO(Frame)(JNIEnv* env,jclass,jfloat refresh,jboolean log){
    try{if(demo){demo->frame(refresh,log);auto& s=demo->controller.shell;return PERSONA_ALLOW_EXIT&&s.quit&&s.sheet.value(demo->controller.sample)<=.001f;}}catch(const std::exception& e){fail(env,e);}return false;
}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Dump)(JNIEnv* env,jclass,jstring path){
    if(!demo)return;const char* p=env->GetStringUTFChars(path,nullptr);if(p){demo->dump(p);env->ReleaseStringUTFChars(path,p);}
}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Input)(JNIEnv*,jclass,jint action,jfloat x,jfloat y,jlong heldMs,jfloat density){
    if(!demo)return;
    demo->input.push_back({action,x,y,static_cast<double>(heldMs),density});
}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(OutsideTap)(JNIEnv*,jclass){
    if(demo)demo->input.push_back({4,0,0,0,1});
}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Metrics)(JNIEnv*,jclass,jint memory,jfloat used,jint gpuUsed,jint heat){pss=memory;cpu=used;gpu=gpuUsed;thermal=heat;}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Rectangles)(JNIEnv* env,jclass,jintArray rects){
    if(!demo||env->GetArrayLength(rects)!=8)return;
    auto& c=demo->controller;auto l=c.layout({demo->width,demo->height},demo->state);
    Rect m=c.visible()?l.panel:l.fab, i=l.island;
    auto grow=[](Rect r,float left,float top,float right,float bottom){return Rect{r.x-left,r.y-top,r.w+left+right,r.h+top+bottom};};
    m=c.visible()?grow(m,8,8,10,12):grow(m,4,4,4,4);
    if(c.expanded){
        // Derive the touch envelope from the same live layout/rail pose used by
        // painting and hit testing. A guessed 540x276 rectangle drifted from
        // animation/layout state and could omit blank shell/rail pixels.
        i=island_rail::expanded_input_bounds(l,c.island_rail_pose());
    }else i=grow(i,16*l.island_scale,12*l.island_scale,84*l.island_scale,32*l.island_scale);
    jint out[8];int idx=0;for(auto r:{m,i}){
        int x=std::clamp(int(std::floor(r.x)),0,int(demo->width)-1),y=std::clamp(int(std::floor(r.y)),0,int(demo->height)-1);
        out[idx++]=x;out[idx++]=y;out[idx++]=std::clamp(int(std::ceil(r.x+r.w)),x+1,int(demo->width))-x;
        out[idx++]=std::clamp(int(std::ceil(r.y+r.h)),y+1,int(demo->height))-y;}
    if(c.shell.hidden)out[6]=out[7]=0;
    if(c.shell.dialog||c.shell.sheet.value(c.sample)>.001f){auto box=MobileShell::box({demo->width,demo->height});out[0]=int(std::floor(box.x));out[1]=int(std::floor(box.y));out[2]=int(std::ceil(box.w))+2;out[3]=int(std::ceil(box.h))+2;out[6]=out[7]=0;}
    env->SetIntArrayRegion(rects,0,8,out);
}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Present)(JNIEnv*,jclass,jint slot,jint x,jint y,jint w,jint h){
    if(!demo||w<1||h<1)return;
    const bool timed=demo->sampleDraw();
    glBindFramebuffer(GL_FRAMEBUFFER,0);glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
    ImDrawData data;data.Valid=true;data.DisplayPos={float(x),float(y)};data.DisplaySize={float(w),float(h)};data.FramebufferScale={1,1};
    if(slot<=0)data.AddDrawList(ImGui::GetBackgroundDrawList());
    if(slot!=0)data.AddDrawList(ImGui::GetForegroundDrawList());
    ImGui_ImplOpenGL3_RenderDrawData(&data);
    if(timed){glEndQuery(GL_TIME_ELAPSED_EXT);demo->queryPending=true;}
}
extern "C" JNIEXPORT void JNICALL JNI_DEMO(Release)(JNIEnv*,jclass){
    if(!demo)return;demo.reset();ImGui_ImplOpenGL3_Shutdown();ImGui::DestroyContext();
}
