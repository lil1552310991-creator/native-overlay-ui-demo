#include "dx11.hpp"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <thread>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
using namespace preview;
using Clock=std::chrono::steady_clock;
static double wall_ms(){return std::chrono::duration<double,std::milli>(Clock::now().time_since_epoch()).count();}

static void json(std::ostream& out,const std::string& s) {
    out << '"';
    for(unsigned char c : s) {
        if(c=='"'||c=='\\') out << '\\' << static_cast<char>(c);
        else if(c=='\n') out << "\\n";
        else if(c<32) out << "\\u00" << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(c) << std::dec;
        else out << static_cast<char>(c);
    }
    out << '"';
}
static void json(std::ostream& out,const Value& v){
    std::visit([&](const auto& x){ using T=std::decay_t<decltype(x)>;
        if constexpr(std::is_same_v<T,std::string>) json(out,x);
        else if constexpr(std::is_same_v<T,bool>) out << (x?"true":"false");
        else out << x;
    },v);
}
static void json(std::ostream& out,const Fields& v){
    out << '{'; bool first=true;
    for(const auto& [key,x]:v){ if(!first) out << ','; first=false; json(out,key); out << ':'; json(out,x); }
    out << '}';
}

static const ImGuiKey keyboard[]={ImGuiKey_Escape,ImGuiKey_Enter,ImGuiKey_Space,ImGuiKey_Tab,
    ImGuiKey_LeftArrow,ImGuiKey_RightArrow,ImGuiKey_UpArrow,ImGuiKey_DownArrow,ImGuiKey_Home,ImGuiKey_End,
    ImGuiKey_PageUp,ImGuiKey_PageDown};
static ImGuiKey key(const std::string& name) {
    static const std::map<std::string,ImGuiKey> keys={{"Escape",ImGuiKey_Escape},{"Enter",ImGuiKey_Enter},{"Space",ImGuiKey_Space},
        {"Tab",ImGuiKey_Tab},{"ArrowLeft",ImGuiKey_LeftArrow},{"ArrowRight",ImGuiKey_RightArrow},
        {"ArrowUp",ImGuiKey_UpArrow},{"ArrowDown",ImGuiKey_DownArrow},{"Home",ImGuiKey_Home},{"End",ImGuiKey_End},
        {"PageUp",ImGuiKey_PageUp},{"PageDown",ImGuiKey_PageDown},{"Shift",ImGuiMod_Shift},{"Control",ImGuiMod_Ctrl},
        {"Alt",ImGuiMod_Alt},{"Meta",ImGuiMod_Super},{"Backspace",ImGuiKey_Backspace}};
    if(auto it=keys.find(name);it!=keys.end()) return it->second;
    if(name.size()==1 && name[0]>='A' && name[0]<='Z') return static_cast<ImGuiKey>(ImGuiKey_A+name[0]-'A');
    if(name.size()==1 && name[0]>='a' && name[0]<='z') return static_cast<ImGuiKey>(ImGuiKey_A+name[0]-'a');
    if(name.size()==1 && name[0]>='0' && name[0]<='9') return static_cast<ImGuiKey>(ImGuiKey_0+name[0]-'0');
    throw std::runtime_error("unrecognized input key");
}

static Frame frame_from_io(double ms,bool cancel) {
    auto& io=ImGui::GetIO();
    Frame f; f.ms=ms; f.size=io.DisplaySize; f.pos=io.MousePos; f.hovered=ImGui::IsMousePosValid();
    f.pressed=ImGui::IsMouseClicked(ImGuiMouseButton_Left,false); f.released=ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    f.held=ImGui::IsMouseDown(ImGuiMouseButton_Left); f.cancel=cancel;
    f.wheel_x=io.MouseWheelH; f.wheel_y=io.MouseWheel;
    f.shift=io.KeyShift; f.control=io.KeyCtrl; f.alt=io.KeyAlt; f.super=io.KeySuper;
    const auto collect_key=[&](ImGuiKey k){
        if(ImGui::IsKeyPressed(k,false))f.keys.push_back(k);
        if(ImGui::IsKeyReleased(k))f.released_keys.push_back(k);
    };
    for(auto k:keyboard)collect_key(k);
    // The command adapter accepts digits and letters; preserve them through
    // collection even when the active control only uses them for focus modality.
    for(int k=ImGuiKey_0;k<=ImGuiKey_Z;++k)collect_key(static_cast<ImGuiKey>(k));
    return f;
}

static bool focus_lost=false;
static LRESULT CALLBACK window_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==WM_KILLFOCUS || msg==WM_CANCELMODE) focus_lost=true;
    if (ImGui_ImplWin32_WndProcHandler(hwnd,msg,wp,lp)) return 1;
    if (msg==WM_DESTROY) {PostQuitMessage(0);return 0;}
    return DefWindowProcW(hwnd,msg,wp,lp);
}

struct Options {
    bool pipe=false,audible=true,hide_background=false,demo_layout=false;
    bool glyph_coverage=true;
#ifdef PREVIEW_HIGH_REFRESH
    static constexpr bool high_refresh=true;
#else
    static constexpr bool high_refresh=false;
#endif
    std::wstring design=L"persona";
    std::filesystem::path assets,capture;
    int width=1568,height=715;
    unsigned samples=0;
    float dpr=1;
};

static std::filesystem::path adjacent_assets() {
    // Explorer and shortcuts can start us with an unrelated working directory.
    std::wstring module(32768,L'\0');
    const DWORD n=GetModuleFileNameW(nullptr,module.data(),static_cast<DWORD>(module.size()));
    if(!n||n>=module.size())throw std::runtime_error("Cannot locate the preview executable.");
    module.resize(n);
    return std::filesystem::path(module).parent_path()/L"assets";
}

static Options options(int argc,wchar_t** argv) {
    Options o;
    // Interactive previews are audible on Play; automated replay stays silent.
    for(int i=1;i<argc;++i){
        const std::wstring k=argv[i];
        if(k==L"--pipe") {o.pipe=true;o.audible=false;continue;}
        if(k==L"--silent") {o.audible=false;continue;}
        if(k==L"--hide-background") {o.hide_background=true;continue;}
        if(k==L"--demo-layout") {o.demo_layout=true;continue;}
        if(k==L"--legacy-text") {o.glyph_coverage=false;continue;}
        if(++i==argc) throw std::runtime_error("missing option value");
        const std::wstring v=argv[i];
        if(k==L"--design") o.design=v;
        else if(k==L"--assets") o.assets=v;
        else if(k==L"--capture-dir") o.capture=std::filesystem::canonical(v);
        else if(k==L"--width") o.width=std::stoi(v);
        else if(k==L"--height") o.height=std::stoi(v);
        else if(k==L"--dpr") o.dpr=std::stof(v);
        else if(k==L"--samples") {
            if(v!=L"1"&&v!=L"4")throw std::runtime_error("--samples must be 1 or 4");
            o.samples=v==L"1"?1u:4u;
        }
        else throw std::runtime_error("unrecognized option");
    }
    if(o.width<64||o.width>3840||o.height<64||o.height>2160||!std::isfinite(o.dpr)||o.dpr<1||o.dpr>3) throw std::runtime_error("invalid viewport");
#ifdef PREVIEW_REPLAY_ONLY
    if(!o.pipe)throw std::runtime_error("This test runner only accepts --pipe.");
#else
    if(o.hide_background)throw std::runtime_error("--hide-background is restricted to the replay-only test runner.");
#endif
    if(o.pipe&&o.capture.empty()) throw std::runtime_error("--pipe requires --capture-dir");
    if(o.design!=L"persona"&&o.design!=L"signal") throw std::runtime_error("unknown design");
    if(o.design==L"persona"&&o.assets.empty()){
        o.assets=adjacent_assets();
        std::error_code error;
        if(!std::filesystem::is_regular_file(o.assets/L"tracks.tsv",error))
            throw std::runtime_error("Persona assets were not found. Keep the full assets folder next to ui_preview.exe, or launch with --assets PATH.");
    }
    // Persona has non-axis-aligned clipped meshes. Keep the Signal fixture pixel-exact.
    if(!o.samples)o.samples=o.design==L"persona"?4u:1u;
    return o;
}

static int run(const Options& o) {
    ImGui_ImplWin32_EnableDpiAwareness();
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.LogFilename=nullptr; io.ConfigInputTrickleEventQueue=false;
    const auto physical=[&](float n){return static_cast<int>(std::lround(n*o.dpr));};
    HWND hwnd=nullptr;
    const auto instance=GetModuleHandleW(nullptr);
    if(!o.pipe){
        WNDCLASSEXW wc{}; wc.cbSize=sizeof(wc);wc.style=CS_CLASSDC;wc.lpfnWndProc=window_proc;wc.hInstance=instance;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.lpszClassName=L"UiWorkbenchPreview";
        if(!RegisterClassExW(&wc)) throw std::runtime_error("register preview window");
        RECT r{0,0,physical(static_cast<float>(o.width)),physical(static_cast<float>(o.height))};
        AdjustWindowRectEx(&r,WS_OVERLAPPEDWINDOW,FALSE,0);
        hwnd=CreateWindowExW(0,wc.lpszClassName,L"Dear ImGui | local Mock preview",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr);
        if(!hwnd || !ImGui_ImplWin32_Init(hwnd)) throw std::runtime_error("create Win32 preview");
    }
    {
        const bool glyph_coverage=o.glyph_coverage&&o.design==L"persona";
        Dx11 dx(hwnd,physical(static_cast<float>(o.width)),physical(static_cast<float>(o.height)),o.samples,o.high_refresh,glyph_coverage);
        const auto layout=!o.pipe||o.demo_layout?PersonaLayout::Demo:PersonaLayout::Reference;
        auto create=[&]{return o.design==L"signal"?create_signal():create_persona(dx,o.assets,o.audible,!o.hide_background,layout);};
        if(glyph_coverage)io.Fonts->TexGlyphPadding=8;
        auto view=create();
        double prev=-16.7;
        auto draw=[&](double now,bool cancel,bool scripted_move=false,std::optional<ImVec2> precise_pointer=std::nullopt){
            ImGui_ImplDX11_NewFrame();
            if(hwnd){
                ImGui_ImplWin32_NewFrame();
                dx.resize(static_cast<unsigned>(io.DisplaySize.x),static_cast<unsigned>(io.DisplaySize.y));
                if(o.dpr!=1.0f) {
                    io.DisplaySize.x/=o.dpr; io.DisplaySize.y/=o.dpr;
                }
            } else io.DisplaySize={static_cast<float>(o.width),static_cast<float>(o.height)};
            io.DisplayFramebufferScale={o.dpr,o.dpr};
            io.DeltaTime=static_cast<float>(std::max(.001,now-prev)/1000); prev=now;
            ImGui::NewFrame();
            auto f=frame_from_io(now,cancel);
            if(precise_pointer){
                f.pos=*precise_pointer;
                f.hovered=precise_pointer->x>=0&&precise_pointer->y>=0&&
                    precise_pointer->x<io.DisplaySize.x&&precise_pointer->y<io.DisplaySize.y;
            }
            f.moved=hwnd?(io.MouseDelta.x!=0||io.MouseDelta.y!=0):scripted_move;
            if(hwnd&&f.hovered) {f.pos.x/=o.dpr;f.pos.y/=o.dpr;}
            auto& list=*ImGui::GetBackgroundDrawList();
            dx.begin_owned_draw_list(list);
            view->frame(f,list);
            ImGui::Render(); dx.render(ImGui::GetDrawData());
        };
        if(o.pipe){
            std::cout << "{\"ready\":true,\"backend\":\"D3D11 WARP\",\"imgui\":\"" << IMGUI_VERSION << "\",\"samples\":" << o.samples
                << ",\"glyph_coverage\":" << (glyph_coverage?"true":"false")
                << ",\"minification_filter\":" << (dx.minification_filter()?"true":"false")
                << ",\"background_hidden\":" << (o.hide_background?"true":"false") << '}' << std::endl;
            std::string line;
            int last=-1;
            std::optional<ImVec2> precise_pointer;
            while(std::getline(std::cin,line)){
                std::istringstream in(line); std::string cmd; in>>cmd;
                if(cmd=="quit") break;
                if(cmd=="observe"||cmd=="inspect") {
                    std::cout << std::setprecision(15);
                    json(std::cout,cmd=="observe"?view->observe():view->inspect());std::cout<<std::endl;continue;
                }
                int index=-1,snap=0;
                double now=0;std::string typ;
                if(cmd!="frame" || !(in>>index>>now>>snap>>typ) || index!=last+1 || !std::isfinite(now) || now<=prev)
                    throw std::runtime_error("out-of-order/invalid frame command");
                last=index;
                const auto received=wall_ms();
                if(typ=="move"||typ=="down"||typ=="up"||typ=="wheel"){
                    float px,py;
                    if(!(in>>px>>py) || !std::isfinite(px)||!std::isfinite(py)||px<0||py<0||px>=o.width*o.dpr||py>=o.height*o.dpr)
                        throw std::runtime_error("pointer outside owned framebuffer");
                    const ImVec2 logical_pointer{px/o.dpr,py/o.dpr};
                    io.AddMousePosEvent(logical_pointer.x,logical_pointer.y);
                    precise_pointer=logical_pointer;
                    if(typ=="down"||typ=="up"){
                        int b=0;if(!(in>>b)||b<0||b>2) throw std::runtime_error("mouse button");
                        io.AddMouseButtonEvent(b,typ=="down");
                    }
                    if(typ=="wheel"){
                        float x,y;if(!(in>>x>>y)||!std::isfinite(x)||!std::isfinite(y)) throw std::runtime_error("wheel pixels");
                        io.AddMouseWheelEvent(-x/120,-y/120);
                    }
                } else if(typ=="key_down"||typ=="key_up") {
                    std::string k; if(!(in>>k)) throw std::runtime_error("missing key");
                    io.AddKeyEvent(key(k),typ=="key_down");
                } else if(typ=="cancel") io.AddFocusEvent(false);
                else if(typ!="none") throw std::runtime_error("unknown input primitive");
                if(typ!="cancel") io.AddFocusEvent(true);
                draw(now,typ=="cancel",typ=="move",precise_pointer);
                const auto sampled=wall_ms();
                if(snap) {
                    std::wostringstream filename;filename<<std::setw(6)<<std::setfill(L'0')<<index<<L".png";
                    dx.capture(o.capture/filename.str());
                }
                std::cout << std::setprecision(15) << "{\"frame\":" << index << ",\"time_ms\":" << now << ",\"received_wall_ms\":" << received
                    << ",\"sample_wall_ms\":" << sampled << ",\"state\":";
                json(std::cout,view->observe());
                std::cout << ",\"events\":[";
                bool first=true;
                for(auto& e:view->take_events()){
                    if(!first) std::cout<<',';
                    first=false;
                    std::cout<<"{\"type\":";json(std::cout,e.type);std::cout<<",\"id\":";json(std::cout,e.id);
                    std::cout<<",\"value\":";json(std::cout,e.value);std::cout<<'}';
                }
                std::cout << "]}" << std::endl;
            }
        } else {
            const HANDLE ready=dx.frame_ready();
            std::wstring live_title;
            if(o.high_refresh){
                live_title=L"Persona | High refresh | "+dx.renderer()+(ready?L" | DXGI flip":L" | Legacy present")+
                    (glyph_coverage?L" | Text AA":L"");
                SetWindowTextW(hwnd,live_title.c_str());
            }
            ShowWindow(hwnd,SW_SHOWDEFAULT); UpdateWindow(hwnd);
            const auto start=wall_ms();
            auto stats_start=start;
            unsigned rendered=0;
            bool done=false,frame_slot=false;
            const auto dispatch=[&]{
                MSG msg{};
                while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){
                    if(msg.message==WM_QUIT){done=true;break;}
                    TranslateMessage(&msg);DispatchMessage(&msg);
                }
            };
            while(!done){
                dispatch();
                if(done) break;
                if(IsIconic(hwnd)){
                    if(o.high_refresh){
                        rendered=0;stats_start=wall_ms();
                        MsgWaitForMultipleObjectsEx(0,nullptr,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                    }else std::this_thread::sleep_for(std::chrono::milliseconds(30));
                    continue;
                }
                if(ready&&!frame_slot){
                    const DWORD wake=MsgWaitForMultipleObjectsEx(1,&ready,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                    if(wake==WAIT_OBJECT_0+1)continue; // dispatch input before testing the render slot again
                    if(wake!=WAIT_OBJECT_0)throw std::runtime_error("wait for DXGI frame slot");
                    frame_slot=true;
                    // A message can arrive at the same time as the render slot.
                    // Sample input after waiting, and keep the slot if minimized meanwhile.
                    dispatch();
                    if(done)break;
                    if(IsIconic(hwnd))continue;
                }
                draw(wall_ms()-start,std::exchange(focus_lost,false));
                frame_slot=false;
                if(o.high_refresh){
                    ++rendered;
                    const auto stamp=wall_ms(),elapsed=stamp-stats_start;
                    if(elapsed>=1000){
                        std::wostringstream title;
                        title<<live_title<<L" | App "<<std::fixed<<std::setprecision(1)<<rendered*1000.0/elapsed<<L" fps";
                        SetWindowTextW(hwnd,title.str().c_str());
                        rendered=0;stats_start=stamp;
                    }
                }
                for(auto& e:view->take_events()){
                    json(std::cout,e.id);std::cout << ' ';json(std::cout,e.value);std::cout << std::endl;
                }
            }
            ImGui_ImplWin32_Shutdown();
        }
    }
    ImGui::DestroyContext();
    return 0;
}

int wmain(int argc,wchar_t** argv){
    try {
        const auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        if(FAILED(hr)) throw std::runtime_error("COM initialization");
        const auto rc=run(options(argc,argv));
        CoUninitialize();return rc;
    }catch(const std::exception& e){
        std::cerr<<e.what()<<std::endl;
        // A no-argument Explorer launch has no readable console on exit.
        // Never show a modal dialog to a scripted runner.
#ifndef PREVIEW_REPLAY_ONLY
        if(argc==1)MessageBoxA(nullptr,e.what(),"Persona Preview - Startup error",MB_OK|MB_ICONERROR);
#endif
        return 1;
    }
}
