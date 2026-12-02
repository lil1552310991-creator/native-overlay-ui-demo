#include "dx11.hpp"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "imgui_impl_dx11.h"
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace preview {
static void checked(HRESULT hr, const char* call) {
    if (FAILED(hr)) {
        std::ostringstream message;
        message << call << " failed (0x" << std::hex << static_cast<unsigned>(hr) << ')';
        throw std::runtime_error(message.str());
    }
}

static DXGI_SWAP_CHAIN_DESC legacy_swap_desc(HWND window) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count=1;
    sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount=2;
    sd.OutputWindow=window;
    sd.Windowed=TRUE;
    sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    return sd;
}

void Dx11::create_refresh_window(HWND window) {
    const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_1};
    const auto create_device=[&](D3D_DRIVER_TYPE type){
        return D3D11CreateDevice(nullptr,type,nullptr,0,levels,2,D3D11_SDK_VERSION,
                                 device_.ReleaseAndGetAddressOf(),nullptr,context_.ReleaseAndGetAddressOf());
    };
    bool hardware=SUCCEEDED(create_device(D3D_DRIVER_TYPE_HARDWARE));
    if(hardware&&samples_>1){
        UINT quality=0;
        hardware=SUCCEEDED(device_->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM,samples_,&quality))&&quality>0;
    }
    if(!hardware)checked(create_device(D3D_DRIVER_TYPE_WARP),"D3D11 WARP fallback");
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    checked(device_.As(&dxgi),"DXGI device");
    checked(dxgi->GetAdapter(&adapter),"DXGI adapter");
    checked(adapter->GetParent(IID_PPV_ARGS(&factory)),"DXGI factory");
    DXGI_ADAPTER_DESC info{};
    if(hardware){
        renderer_=L"D3D11 GPU";
        if(SUCCEEDED(adapter->GetDesc(&info)))renderer_=info.Description;
    }else renderer_=L"D3D11 WARP (CPU fallback)";

    ComPtr<IDXGIFactory2> modern;
    if(SUCCEEDED(factory.As(&modern))){
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.SampleDesc.Count=1;
        sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount=2;
        sd.Scaling=DXGI_SCALING_STRETCH;
        sd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
        sd.Flags=DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        ComPtr<IDXGISwapChain1> chain;
        if(FAILED(modern->CreateSwapChainForHwnd(device_.Get(),window,&sd,nullptr,nullptr,&chain))){
            sd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            modern->CreateSwapChainForHwnd(device_.Get(),window,&sd,nullptr,nullptr,chain.ReleaseAndGetAddressOf());
        }
        ComPtr<IDXGISwapChain2> paced;
        if(chain&&SUCCEEDED(chain.As(&paced))&&SUCCEEDED(paced->SetMaximumFrameLatency(1))){
            if(HANDLE ready=paced->GetFrameLatencyWaitableObject();ready){
                frame_ready_.value=ready;
                swap_flags_=sd.Flags;
                swap_=chain;
            }
        }
        if(!swap_&&chain){
            paced.Reset();chain.Reset();
            context_->ClearState();context_->Flush();
        }
    }
    if(!swap_){
        auto sd=legacy_swap_desc(window);
        checked(factory->CreateSwapChain(device_.Get(),&sd,&swap_),"DXGI legacy window fallback");
    }
    factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER);
}

Dx11::Dx11(HWND window, unsigned width, unsigned height, unsigned samples, bool high_refresh,bool glyph_coverage)
    : samples_(samples),glyph_coverage_(glyph_coverage) {
    checked(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic_)),"WIC factory");
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_1};
    if(window&&high_refresh) {
        create_refresh_window(window);
    } else if(window) {
        auto sd=legacy_swap_desc(window);
        checked(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,levels,2,D3D11_SDK_VERSION,
                 &sd,&swap_,&device_,nullptr,&context_),"D3D11 WARP window");
    } else {
        checked(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,levels,2,D3D11_SDK_VERSION,
                                 &device_,nullptr,&context_),"D3D11 WARP");
    }
    if (samples_ > 1) {
        UINT quality=0;
        checked(device_->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM,samples_,&quality),"MSAA support");
        if (!quality) throw std::runtime_error("Requested MSAA sample count is not supported");
    }
    resize(width,height);
    if (!ImGui_ImplDX11_Init(device_.Get(),context_.Get())) throw std::runtime_error("ImGui DX11 init");
}

Dx11::~Dx11() { ImGui_ImplDX11_Shutdown(); }

void Dx11::resize(unsigned w, unsigned h) {
    if (!w || !h || (w==width_ && h==height_)) return;
    context_->OMSetRenderTargets(0,nullptr,nullptr);
    rtv_.Reset(); target_.Reset(); multisample_.Reset(); staging_.Reset();
    width_=w; height_=h;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=w; desc.Height=h; desc.MipLevels=1; desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count=1;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    if (swap_) {
        checked(swap_->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,swap_flags_),"ResizeBuffers");
        checked(swap_->GetBuffer(0,IID_PPV_ARGS(&target_)),"GetBuffer");
    } else {
        checked(device_->CreateTexture2D(&desc,nullptr,&target_),"render target");
    }
    if (samples_ > 1) {
        auto coverage=desc;
        coverage.SampleDesc.Count=samples_;
        checked(device_->CreateTexture2D(&coverage,nullptr,&multisample_),"MSAA render target");
    }
    checked(device_->CreateRenderTargetView(multisample_ ? multisample_.Get() : target_.Get(),nullptr,&rtv_),"render target view");
    desc.BindFlags=0; desc.Usage=D3D11_USAGE_STAGING; desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    checked(device_->CreateTexture2D(&desc,nullptr,&staging_),"readback texture");
}

void Dx11::render(ImDrawData* data) {
    const float rgba[]{0,0,0,1};
    auto* view=rtv_.Get();
    context_->OMSetRenderTargets(1,&view,nullptr);
    context_->ClearRenderTargetView(view,rgba);
    draw_data(data);
    // Both the window and frame-capture paths consume the same resolved pixels.
    if (multisample_) {
        context_->OMSetRenderTargets(0,nullptr,nullptr);
        context_->ResolveSubresource(target_.Get(),0,multisample_.Get(),0,DXGI_FORMAT_R8G8B8A8_UNORM);
    }
    if (swap_) checked(swap_->Present(1,0),"swap-chain present");
}

void Dx11::capture(const std::filesystem::path& path) {
    if (swap_) throw std::logic_error("capture is only available on the owned off-screen render target");
    if (std::filesystem::exists(path)) throw std::runtime_error("refusing to overwrite capture");
    context_->CopyResource(staging_.Get(),target_.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    checked(context_->Map(staging_.Get(),0,D3D11_MAP_READ,0,&mapped),"readback map");
    try {
        ComPtr<IWICStream> stream; ComPtr<IWICBitmapEncoder> enc; ComPtr<IWICBitmapFrameEncode> frame;
        checked(wic_->CreateStream(&stream),"WIC stream");
        checked(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE),"open PNG");
        checked(wic_->CreateEncoder(GUID_ContainerFormatPng,nullptr,&enc),"WIC PNG encoder");
        checked(enc->Initialize(stream.Get(),WICBitmapEncoderNoCache),"PNG init");
        checked(enc->CreateNewFrame(&frame,nullptr),"PNG frame");
        checked(frame->Initialize(nullptr),"PNG frame init");
        checked(frame->SetSize(width_,height_),"PNG size");
        WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
        checked(frame->SetPixelFormat(&format),"PNG pixel format");
        if (format!=GUID_WICPixelFormat32bppBGRA) throw std::runtime_error("PNG did not accept BGRA");
        const auto* pixels=static_cast<const BYTE*>(mapped.pData);
        std::vector<BYTE> bgra(width_*height_*4);
        for(unsigned y=0;y<height_;++y)for(unsigned x=0;x<width_;++x){
            const auto* p=pixels+y*mapped.RowPitch+4*x;
            auto* q=bgra.data()+4*(y*width_+x);
            q[0]=p[2];q[1]=p[1];q[2]=p[0];q[3]=p[3];
        }
        checked(frame->WritePixels(height_,width_*4,static_cast<UINT>(bgra.size()),bgra.data()),"PNG pixels");
        checked(frame->Commit(),"PNG frame commit");
        checked(enc->Commit(),"PNG commit");
    } catch (...) {
        context_->Unmap(staging_.Get(),0);
        throw;
    }
    context_->Unmap(staging_.Get(),0);
}

void Dx11::bind_image_sampler(const ImDrawList*, const ImDrawCmd* cmd) {
    const auto* state=static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
    auto* sampler=static_cast<ID3D11SamplerState*>(cmd->UserCallbackData);
    state->DeviceContext->PSSetSamplers(0,1,&sampler);
}

void Dx11::init_glyph_coverage(ImTextureID atlas){
    if(!glyph_ps_){
        static constexpr char shader[]=R"hlsl(
            Texture2D atlas : register(t0);
            SamplerState textureSampler : register(s0);
            float4 main(float4 position : SV_POSITION, float4 color : COLOR0, float2 uv : TEXCOORD0) : SV_Target {
                float2 dx=ddx(uv),dy=ddy(uv);
                // Untextured fills and baked AA lines share this atlas, but
                // do not have a two-dimensional footprint in its UV space.
                if(abs(dx.x*dy.y-dx.y*dy.x)<=.0001*sqrt(dot(dx,dx)*dot(dy,dy)))
                    return color*atlas.SampleLevel(textureSampler,uv,0);
                float2 a=.375*dx+.125*dy,b=.375*dy-.125*dx;
                float coverage=atlas.SampleGrad(textureSampler,uv+a,dx*.5,dy*.5).a
                              +atlas.SampleGrad(textureSampler,uv-a,dx*.5,dy*.5).a
                              +atlas.SampleGrad(textureSampler,uv+b,dx*.5,dy*.5).a
                              +atlas.SampleGrad(textureSampler,uv-b,dx*.5,dy*.5).a;
                return float4(color.rgb,color.a*.25*coverage);
            }
        )hlsl";
        ComPtr<ID3DBlob> bytecode,errors;
        const auto hr=D3DCompile(shader,sizeof(shader)-1,"glyph coverage",nullptr,nullptr,"main","ps_4_0",
            D3DCOMPILE_ENABLE_STRICTNESS,0,&bytecode,&errors);
        if(FAILED(hr)&&errors)throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));
        checked(hr,"compile glyph coverage");
        checked(device_->CreatePixelShader(bytecode->GetBufferPointer(),bytecode->GetBufferSize(),nullptr,&glyph_ps_),"glyph coverage shader");
    }
    if(atlas==source_atlas_)return;
    auto* view=reinterpret_cast<ID3D11ShaderResourceView*>(atlas);
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> original;
    view->GetResource(&resource);
    checked(resource.As(&original),"font atlas texture");
    D3D11_TEXTURE2D_DESC desc{};
    original->GetDesc(&desc);
    desc.MipLevels=4; // Limited by the eight-texel glyph padding.
    desc.BindFlags|=D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags|=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> texture;
    checked(device_->CreateTexture2D(&desc,nullptr,&texture),"coverage atlas texture");
    checked(device_->CreateShaderResourceView(texture.Get(),nullptr,glyph_atlas_.ReleaseAndGetAddressOf()),"coverage atlas view");
    context_->CopySubresourceRegion(texture.Get(),0,0,0,0,original.Get(),0,nullptr);
    context_->GenerateMips(glyph_atlas_.Get());
    source_atlas_=atlas;
}

void Dx11::begin_glyphs(const ImDrawList*,const ImDrawCmd* cmd){
    auto& dx=*static_cast<Dx11*>(cmd->UserCallbackData);
    dx.context_->PSGetShader(dx.saved_glyph_ps_.ReleaseAndGetAddressOf(),nullptr,nullptr);
    dx.context_->PSGetSamplers(0,1,dx.saved_glyph_sampler_.ReleaseAndGetAddressOf());
    dx.context_->PSSetShader(dx.glyph_ps_.Get(),nullptr,0);
    auto* sampler=dx.mip_sampler_.Get();
    dx.context_->PSSetSamplers(0,1,&sampler);
}
void Dx11::end_glyphs(const ImDrawList*,const ImDrawCmd* cmd){
    auto& dx=*static_cast<Dx11*>(cmd->UserCallbackData);
    dx.context_->PSSetShader(dx.saved_glyph_ps_.Get(),nullptr,0);
    auto* sampler=dx.saved_glyph_sampler_.Get();
    dx.context_->PSSetSamplers(0,1,&sampler);
    dx.saved_glyph_ps_.Reset();dx.saved_glyph_sampler_.Reset();
}

void Dx11::draw_data(ImDrawData* data){
    const auto font=ImGui::GetIO().Fonts->TexID;
    if(!glyph_coverage_||!font||!mip_sampler_){ImGui_ImplDX11_RenderDrawData(data);return;}
    init_glyph_coverage(font);
    // Keep the upstream backend and meshes intact. Insert real render
    // callbacks only at atlas batch boundaries, never inside a custom pass.
    glyph_commands_.resize(data->CmdListsCount);
    for(int i=0;i<data->CmdListsCount;++i){
        auto& input=data->CmdLists[i]->CmdBuffer;
        auto& output=glyph_commands_[i];
        output.resize(0);
        bool active=false,custom_pass=false;
        const auto bind=[&](bool on){
            ImDrawCmd command;
            command.UserCallback=on?begin_glyphs:end_glyphs;
            command.UserCallbackData=this;
            output.push_back(command);active=on;
        };
        for(const auto& cmd:input){
            if(cmd.UserCallback==ImDrawCallback_ResetRenderState)custom_pass=false;
            else if(cmd.UserCallback&&cmd.UserCallback!=bind_image_sampler)custom_pass=true;
            const auto id=cmd.GetTexID();
            const bool glyph=!custom_pass&&!cmd.UserCallback&&cmd.ElemCount&&(id==font||id==row_atlas_);
            if(glyph!=active)bind(glyph);
            auto copy=cmd;
            if(glyph&&id==font)copy.TextureId=reinterpret_cast<ImTextureID>(glyph_atlas_.Get());
            output.push_back(copy);
        }
        if(active)bind(false);
    }
    for(int i=0;i<data->CmdListsCount;++i)data->CmdLists[i]->CmdBuffer.swap(glyph_commands_[i]);
    ImGui_ImplDX11_RenderDrawData(data);
    for(int i=0;i<data->CmdListsCount;++i)data->CmdLists[i]->CmdBuffer.swap(glyph_commands_[i]);
}

void Dx11::begin_owned_draw_list(ImDrawList& list) {
    layer_count_=0;
    if(mip_sampler_) list.AddCallback(bind_image_sampler,mip_sampler_.Get());
}

void Dx11::init_bilinear16(){
    if(bilinear16_ps_)return;
    // A full-coverage asset paint, not a window-sized screenshot. Compute
    // texel positions at framebuffer pixel centers, independent of the
    // triangle's interpolated UV precision or the geometry MSAA setting.
    constexpr char source[]=R"hlsl(
        Texture2D<float4> image : register(t0);
        cbuffer Mapping : register(b0) { int2 origin; int2 extent; }
        uint3 texel(int2 p) { return (uint3)(image.Load(int3(p,0)).rgb*255.0+0.5); }
        float4 main(float4 pos:SV_Position):SV_Target {
            uint w,h;
            image.GetDimensions(w,h);
            int2 size=int2(w,h);
            int2 dst=clamp((int2)floor(pos.xy)-origin,0,extent-1);
            // Source center coordinate minus half a texel, in sixteenths.
            int2 coord=clamp(((dst*2+1)*size*8)/extent-8,0,(size-1)*16);
            int2 a=coord/16, b=min(a+1,size-1);
            int2 f=coord%16;
            uint3 sum=(texel(a)*(16-f.x)+texel(int2(b.x,a.y))*f.x)*(16-f.y)
                     +(texel(int2(a.x,b.y))*(16-f.x)+texel(b)*f.x)*f.y;
            return float4((sum >> 8u)/255.0,1);
        }
    )hlsl";
    ComPtr<ID3DBlob> code,error;
    const auto hr=D3DCompile(source,sizeof(source)-1,"opaque asset sampling",nullptr,nullptr,"main","ps_4_0",
        D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error);
    if(FAILED(hr)&&error)throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    checked(hr,"compile opaque sampling PS");
    checked(device_->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&bilinear16_ps_),"opaque sampling PS");
    D3D11_BUFFER_DESC b{};b.ByteWidth=16;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    checked(device_->CreateBuffer(&b,nullptr,&bilinear16_cb_),"opaque sampling constant buffer");
}
namespace {
struct Bilinear16Draw { Dx11* dx; int mapping[4]; };
}
void Dx11::bind_bilinear16(const ImDrawList*,const ImDrawCmd* cmd){
    Bilinear16Draw params;
    // ImGui's copied callback buffer is byte-aligned, not aligned for a pointer.
    std::memcpy(&params,cmd->UserCallbackData,sizeof(params));
    auto& dx=*params.dx;
    const auto* state=static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
    auto* ctx=state->DeviceContext;
    ctx->UpdateSubresource(dx.bilinear16_cb_.Get(),0,nullptr,params.mapping,0,0);
    auto* cb=dx.bilinear16_cb_.Get();
    ctx->PSSetConstantBuffers(0,1,&cb);
    ctx->PSSetShader(dx.bilinear16_ps_.Get(),nullptr,0);
}
bool Dx11::draw_opaque_bilinear16(ImDrawList& list,const Image& image,ImVec4 bounds){
    if(!image.texture)return false;
    const auto dpi=ImGui::GetIO().DisplayFramebufferScale;
    const auto px=[](float axis,float scale){return static_cast<int>(std::floor(axis*scale+.5f));};
    const int x=px(bounds.x,dpi.x),y=px(bounds.y,dpi.y),w=px(bounds.z,dpi.x)-x,h=px(bounds.w,dpi.y)-y;
    if(w<=0||h<=0||w>16384||h>16384)return false;
    init_bilinear16();
    Bilinear16Draw params{this,{x,y,w,h}};
    list.AddCallback(bind_bilinear16,&params,sizeof(params));
    list.AddImage(image.texture,{bounds.x,bounds.y},{bounds.z,bounds.w});
    list.AddCallback(ImDrawCallback_ResetRenderState,nullptr);
    if(mip_sampler_)list.AddCallback(bind_image_sampler,mip_sampler_.Get());
    return true;
}

void Dx11::init_radial_tiles(){
    if(radial_tiles_ps_)return;
    constexpr char source[]=R"hlsl(
        cbuffer Pattern : register(b0) { float2 frequency; float edge; float inv_feather; }
        float4 main(float4 pos:SV_Position,float4 ink:COLOR0):SV_Target {
            float distance=length(frac(pos.xy*frequency)-0.5);
            ink.a*=saturate((edge-distance)*inv_feather);
            return ink;
        }
    )hlsl";
    ComPtr<ID3DBlob> code,error;
    const auto hr=D3DCompile(source,sizeof(source)-1,"radial tiles",nullptr,nullptr,"main","ps_4_0",
        D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error);
    if(FAILED(hr)&&error)throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    checked(hr,"compile radial tiles PS");
    checked(device_->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&radial_tiles_ps_),"radial tiles PS");
    D3D11_BUFFER_DESC b{};b.ByteWidth=16;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    checked(device_->CreateBuffer(&b,nullptr,&radial_tiles_cb_),"radial tiles constant buffer");
}
namespace {
struct RadialTilesDraw { Dx11* dx; float params[4]; };
}
void Dx11::bind_radial_tiles(const ImDrawList*,const ImDrawCmd* cmd){
    RadialTilesDraw draw;
    std::memcpy(&draw,cmd->UserCallbackData,sizeof(draw));
    auto& dx=*draw.dx;
    const auto* state=static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
    auto* ctx=state->DeviceContext;
    ctx->UpdateSubresource(dx.radial_tiles_cb_.Get(),0,nullptr,draw.params,0,0);
    auto* cb=dx.radial_tiles_cb_.Get();
    ctx->PSSetConstantBuffers(0,1,&cb);
    ctx->PSSetShader(dx.radial_tiles_ps_.Get(),nullptr,0);
}
bool Dx11::draw_radial_tiles(ImDrawList& list,std::span<const ImVec2> outline,float period,float inner,float outer,ImU32 color){
    if(outline.size()<3||period<=0||inner<0||outer<=inner)return false;
    const auto dpi=ImGui::GetIO().DisplayFramebufferScale;
    init_radial_tiles();
    RadialTilesDraw draw{this,{1/(period*dpi.x),1/(period*dpi.y),outer/period,period/(outer-inner)}};
    list.AddCallback(bind_radial_tiles,&draw,sizeof(draw));
    list.AddConvexPolyFilled(outline.data(),static_cast<int>(outline.size()),color);
    list.AddCallback(ImDrawCallback_ResetRenderState,nullptr);
    if(mip_sampler_)list.AddCallback(bind_image_sampler,mip_sampler_.Get());
    return true;
}
void Dx11::init_radial_halftone(){
    if(radial_halftone_ps_)return;
    constexpr char source[]=R"hlsl(
        cbuffer Pattern : register(b0) { float inv_period; float outer_stop; float inv_feather; float diagonal; }
        float4 main(float4 pos:SV_Position,float4 ink:COLOR0,float2 uv:TEXCOORD0):SV_Target {
            float distance=length(frac(uv*inv_period)-0.5)*diagonal;
            ink.a*=saturate((outer_stop-distance)*inv_feather);
            return ink;
        }
    )hlsl";
    ComPtr<ID3DBlob> code,error;
    const auto hr=D3DCompile(source,sizeof(source)-1,"radial halftone",nullptr,nullptr,"main","ps_4_0",
        D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error);
    if(FAILED(hr)&&error)throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    checked(hr,"compile radial halftone PS");
    checked(device_->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&radial_halftone_ps_),"radial halftone PS");
    D3D11_BUFFER_DESC b{};b.ByteWidth=16;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    checked(device_->CreateBuffer(&b,nullptr,&radial_halftone_cb_),"radial halftone constant buffer");
}
namespace {
struct RadialHalftoneDraw { Dx11* dx; float params[4]; };
}
void Dx11::bind_radial_halftone(const ImDrawList*,const ImDrawCmd* cmd){
    RadialHalftoneDraw draw;
    std::memcpy(&draw,cmd->UserCallbackData,sizeof(draw));
    auto& dx=*draw.dx;
    const auto* state=static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
    auto* ctx=state->DeviceContext;
    ctx->UpdateSubresource(dx.radial_halftone_cb_.Get(),0,nullptr,draw.params,0,0);
    auto* cb=dx.radial_halftone_cb_.Get();
    ctx->PSSetConstantBuffers(0,1,&cb);
    ctx->PSSetShader(dx.radial_halftone_ps_.Get(),nullptr,0);
}
bool Dx11::draw_radial_halftone(ImDrawList& list,std::span<const ImVec2> positions,
    std::span<const ImVec2> pattern,float period,float inner,float outer,ImU32 color){
    if(positions.empty()||positions.size()%3||positions.size()!=pattern.size()||
       period<=0||inner<0||outer<=inner)return false;
    init_radial_halftone();
    RadialHalftoneDraw draw{this,{1/period,outer,1/(outer-inner),1.4142135623730951f}};
    list.AddCallback(bind_radial_halftone,&draw,sizeof(draw));
    for(size_t i=0;i<positions.size();i+=3){
        list.PrimReserve(3,3);
        const auto base=list._VtxCurrentIdx;
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base));
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base+1));
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base+2));
        for(size_t j=0;j<3;++j)list.PrimWriteVtx(positions[i+j],pattern[i+j],color);
    }
    list.AddCallback(ImDrawCallback_ResetRenderState,nullptr);
    if(mip_sampler_)list.AddCallback(bind_image_sampler,mip_sampler_.Get());
    return true;
}
void Dx11::init_radial_vignette(){
    if(radial_vignette_ps_)return;
    constexpr char source[]=R"hlsl(
        cbuffer Pattern : register(b0) {
            float2 center; float2 inverse_radius;
            float inner_stop; float inverse_range; float darken; float padding;
        }
        float4 main(float4 pos:SV_Position,float4 ink:COLOR0,float2 uv:TEXCOORD0):SV_Target {
            float distance=length((uv-center)*inverse_radius);
            float shade=saturate((distance-inner_stop)*inverse_range)*darken;
            ink.rgb*=1.0-shade;
            return ink;
        }
    )hlsl";
    ComPtr<ID3DBlob> code,error;
    const auto hr=D3DCompile(source,sizeof(source)-1,"radial vignette",nullptr,nullptr,"main","ps_4_0",
        D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error);
    if(FAILED(hr)&&error)throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    checked(hr,"compile radial vignette PS");
    checked(device_->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&radial_vignette_ps_),"radial vignette PS");
    D3D11_BUFFER_DESC b{};b.ByteWidth=32;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    checked(device_->CreateBuffer(&b,nullptr,&radial_vignette_cb_),"radial vignette constant buffer");
}
namespace {
struct RadialVignetteDraw { Dx11* dx; float params[8]; };
}
void Dx11::bind_radial_vignette(const ImDrawList*,const ImDrawCmd* cmd){
    RadialVignetteDraw draw;
    std::memcpy(&draw,cmd->UserCallbackData,sizeof(draw));
    auto& dx=*draw.dx;
    const auto* state=static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
    auto* ctx=state->DeviceContext;
    ctx->UpdateSubresource(dx.radial_vignette_cb_.Get(),0,nullptr,draw.params,0,0);
    auto* cb=dx.radial_vignette_cb_.Get();
    ctx->PSSetConstantBuffers(0,1,&cb);
    ctx->PSSetShader(dx.radial_vignette_ps_.Get(),nullptr,0);
}
bool Dx11::draw_radial_vignette(ImDrawList& list,std::span<const ImVec2> positions,
    std::span<const ImVec2> pattern,ImVec2 center,ImVec2 radius,float inner,float outer,float darken,ImU32 color){
    if(positions.empty()||positions.size()%3||positions.size()!=pattern.size()||radius.x<=0||radius.y<=0||
       inner<0||outer<=inner||darken<0||darken>1)return false;
    init_radial_vignette();
    RadialVignetteDraw draw{this,{center.x,center.y,1/radius.x,1/radius.y,inner,1/(outer-inner),darken,0}};
    list.AddCallback(bind_radial_vignette,&draw,sizeof(draw));
    for(size_t i=0;i<positions.size();i+=3){
        list.PrimReserve(3,3);
        const auto base=list._VtxCurrentIdx;
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base));
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base+1));
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base+2));
        for(size_t j=0;j<3;++j)list.PrimWriteVtx(positions[i+j],pattern[i+j],color);
    }
    list.AddCallback(ImDrawCallback_ResetRenderState,nullptr);
    if(mip_sampler_)list.AddCallback(bind_image_sampler,mip_sampler_.Get());
    return true;
}
void Dx11::init_repeating_conic(){
    if(repeating_conic_ps_)return;
    constexpr char source[]=R"hlsl(
        cbuffer Pattern : register(b0) { float2 center; float rotation; float ray_width; float period; float inv_period; float2 padding; }
        float4 main(float4 pos:SV_Position,float4 ink:COLOR0,float2 uv:TEXCOORD0):SV_Target {
            const float to_degrees=57.29577951308232;
            float2 delta=uv-center;
            float distance=max(length(delta),1e-4);
            float theta=atan2(delta.y,delta.x)*to_degrees+90.0-rotation;
            float phase=frac(theta*inv_period)*period;
            float footprint=to_degrees*max(length(ddx(uv)),length(ddy(uv)))/distance;
            float coverage;
            if(footprint>=period){
                coverage=ray_width*inv_period;
            }else{
                float aa=clamp(footprint*.5,1e-4,period*.5);
                float start=1.0-smoothstep(period-aa,period+aa,phase);
                float end=1.0-smoothstep(ray_width-aa,ray_width+aa,phase);
                coverage=start*end;
            }
            ink.a*=coverage;
            return ink;
        }
    )hlsl";
    ComPtr<ID3DBlob> code,error;
    const auto hr=D3DCompile(source,sizeof(source)-1,"repeating conic",nullptr,nullptr,"main","ps_4_0",
        D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error);
    if(FAILED(hr)&&error)throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    checked(hr,"compile repeating conic PS");
    checked(device_->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&repeating_conic_ps_),"repeating conic PS");
    D3D11_BUFFER_DESC b{};b.ByteWidth=32;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    checked(device_->CreateBuffer(&b,nullptr,&repeating_conic_cb_),"repeating conic constant buffer");
}
namespace {
struct RepeatingConicDraw { Dx11* dx; float params[8]; };
}
void Dx11::bind_repeating_conic(const ImDrawList*,const ImDrawCmd* cmd){
    RepeatingConicDraw draw;
    std::memcpy(&draw,cmd->UserCallbackData,sizeof(draw));
    auto& dx=*draw.dx;
    const auto* state=static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
    auto* ctx=state->DeviceContext;
    ctx->UpdateSubresource(dx.repeating_conic_cb_.Get(),0,nullptr,draw.params,0,0);
    auto* cb=dx.repeating_conic_cb_.Get();
    ctx->PSSetConstantBuffers(0,1,&cb);
    ctx->PSSetShader(dx.repeating_conic_ps_.Get(),nullptr,0);
}
bool Dx11::draw_repeating_conic(ImDrawList& list,std::span<const ImVec2> positions,
    std::span<const ImVec2> pattern,ImVec2 center,float rotation,float period,float ray_width,ImU32 color){
    if(positions.empty()||positions.size()%3||positions.size()!=pattern.size()||
       period<=0||ray_width<=0||ray_width>=period)return false;
    init_repeating_conic();
    RepeatingConicDraw draw{this,{center.x,center.y,rotation,ray_width,period,1/period,0,0}};
    list.AddCallback(bind_repeating_conic,&draw,sizeof(draw));
    for(size_t i=0;i<positions.size();i+=3){
        list.PrimReserve(3,3);
        const auto base=list._VtxCurrentIdx;
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base));
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base+1));
        list.PrimWriteIdx(static_cast<ImDrawIdx>(base+2));
        for(size_t j=0;j<3;++j)list.PrimWriteVtx(positions[i+j],pattern[i+j],color);
    }
    list.AddCallback(ImDrawCallback_ResetRenderState,nullptr);
    if(mip_sampler_)list.AddCallback(bind_image_sampler,mip_sampler_.Get());
    return true;
}

void Dx11::LayerSurface::resize(ID3D11Device* device,unsigned width,unsigned height){
    if(w==width&&h==height)return;
    texture.Reset();srv.Reset();target.Reset();
    D3D11_TEXTURE2D_DESC spec{};
    spec.Width=width;spec.Height=height;spec.MipLevels=1;spec.ArraySize=1;
    spec.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;spec.SampleDesc.Count=1;
    spec.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    checked(device->CreateTexture2D(&spec,nullptr,&texture),"filter texture");
    checked(device->CreateRenderTargetView(texture.Get(),nullptr,&target),"filter target");
    checked(device->CreateShaderResourceView(texture.Get(),nullptr,&srv),"filter view");
    w=width;h=height;
}
void Dx11::init_filter(){
    if(filter_vs_)return;
    constexpr char source[]=R"hlsl(
        Texture2D<float4> sourceImage : register(t0);
        cbuffer Kernel : register(b0) { float sigma; int vertical; int radius; float brightness; float contrast; }
        float4 vs(uint i : SV_VertexID) : SV_Position {
            return float4(i==2 ? 3.0 : -1.0, i==1 ? -3.0 : 1.0, 0, 1);
        }
        float4 ps(float4 position : SV_Position) : SV_Target {
            int2 p = int2(position.xy);
            int2 dir = vertical ? int2(0,1) : int2(1,0);
            float4 color = sourceImage.Load(int3(p,0));
            float weights = 1.0;
            [loop] for (int i=1;i<=radius;++i) {
                float weight = exp(-0.5 * i*i / (sigma*sigma));
                color += weight*(sourceImage.Load(int3(p+i*dir,0)) + sourceImage.Load(int3(p-i*dir,0)));
                weights += 2.0*weight;
            }
            color /= weights;
            if (vertical && color.a>0.0) {
                color.rgb /= color.a;
                if(brightness!=1.0 || contrast!=1.0)
                    color.rgb=saturate((saturate(color.rgb*brightness)-0.5)*contrast+0.5);
            }
            return color;
        }
    )hlsl";
    const auto compile=[&](const char* entry,const char* profile){
        ComPtr<ID3DBlob> code,error;
        const auto hr=D3DCompile(source,sizeof(source)-1,"draw layer",nullptr,nullptr,entry,profile,
            D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error);
        if(FAILED(hr)&&error)throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
        checked(hr,"compile layer shader");return code;
    };
    const auto vs=compile("vs","vs_4_0"),ps=compile("ps","ps_4_0");
    checked(device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&filter_vs_),"filter VS");
    checked(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&filter_ps_),"filter PS");
    D3D11_BUFFER_DESC b{};b.ByteWidth=32;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    checked(device_->CreateBuffer(&b,nullptr,&filter_cb_),"filter constant buffer");
    D3D11_RASTERIZER_DESC r{};r.FillMode=D3D11_FILL_SOLID;r.CullMode=D3D11_CULL_NONE;r.DepthClipEnable=TRUE;
    checked(device_->CreateRasterizerState(&r,&filter_raster_),"filter rasterizer");
}
void Dx11::filter(LayerSurface& to,const LayerSurface& from,float sigma,bool vertical,float brightness,float contrast){
    struct Params {float sigma;int vertical,radius;float brightness,contrast,padding[3];};
    const Params params{sigma,vertical?1:0,static_cast<int>(std::ceil(3*sigma)),brightness,contrast,{}};
    context_->UpdateSubresource(filter_cb_.Get(),0,nullptr,&params,0,0);
    auto* target=to.target.Get();context_->OMSetRenderTargets(1,&target,nullptr);
    context_->OMSetBlendState(nullptr,nullptr,0xffffffff);
    context_->OMSetDepthStencilState(nullptr,0);
    context_->RSSetState(filter_raster_.Get());
    const D3D11_VIEWPORT viewport{0,0,static_cast<float>(to.w),static_cast<float>(to.h),0,1};
    context_->RSSetViewports(1,&viewport);
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(filter_vs_.Get(),nullptr,0);
    context_->PSSetShader(filter_ps_.Get(),nullptr,0);
    auto* constants=filter_cb_.Get();context_->PSSetConstantBuffers(0,1,&constants);
    auto* srv=from.srv.Get();context_->PSSetShaderResources(0,1,&srv);
    context_->Draw(3,0);
    srv=nullptr;context_->PSSetShaderResources(0,1,&srv);
    context_->OMSetRenderTargets(0,nullptr,nullptr);
}
Image Dx11::filtered_layer(ImDrawList& layer,ImVec4 bounds,float sigma){
    return render_layer(layer,bounds,sigma,1,1);
}
Image Dx11::adjusted_layer(ImDrawList& layer,ImVec4 bounds,float brightness,float contrast){
    if(!std::isfinite(brightness)||!std::isfinite(contrast)||brightness<0||contrast<0)
        throw std::invalid_argument("invalid procedural layer color adjustment");
    return render_layer(layer,bounds,0,brightness,contrast);
}
Image Dx11::render_layer(ImDrawList& layer,ImVec4 bounds,float sigma,float brightness,float contrast){
    // Owned immediate-context path; finished before the host's main draw.
    const float w=bounds.z-bounds.x,h=bounds.w-bounds.y;
    if(w<=0||h<=0||w>4096||h>2160||!std::isfinite(sigma)||sigma<0||sigma>24)
        throw std::invalid_argument("invalid procedural layer bounds or blur radius");
    init_filter();
    const auto iw=static_cast<unsigned>(std::ceil(w)),ih=static_cast<unsigned>(std::ceil(h));
    layer_source_.resize(device_.Get(),iw,ih);layer_temp_.resize(device_.Get(),iw,ih);
    if(layer_count_==filtered_.size())filtered_.emplace_back();
    auto& out=filtered_[layer_count_++];out.resize(device_.Get(),iw,ih);
    const float clear[4]{};auto* surface=layer_source_.target.Get();
    context_->OMSetRenderTargets(1,&surface,nullptr);context_->ClearRenderTargetView(surface,clear);
    ImDrawData data;data.Valid=true;data.DisplayPos={bounds.x,bounds.y};
    data.DisplaySize={static_cast<float>(iw),static_cast<float>(ih)};data.FramebufferScale={1,1};
    data.AddDrawList(&layer);
    draw_data(&data);
    if(sigma>0){filter(layer_temp_,layer_source_,sigma,false);filter(out,layer_temp_,sigma,true,brightness,contrast);}
    else filter(out,layer_source_,0,true,brightness,contrast);
    return {reinterpret_cast<ImTextureID>(out.srv.Get()),static_cast<int>(iw),static_cast<int>(ih)};
}

Image Dx11::image(const std::filesystem::path& path) { return load_image(path,false); }
Image Dx11::minified_image(const std::filesystem::path& path) { return load_image(path,true); }
Image Dx11::glyph_image(const std::filesystem::path& path) {
    const auto image=load_image(path,glyph_coverage_);
    if(glyph_coverage_)row_atlas_=image.texture;
    return image;
}

Image Dx11::load_image(const std::filesystem::path& path, bool mipmapped) {
    const auto key=std::make_pair(path,mipmapped);
    if (auto found=textures_.find(key); found!=textures_.end()) return found->second.first;
    ComPtr<IWICBitmapDecoder> decoder; ComPtr<IWICBitmapFrameDecode> frame;
    checked(wic_->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder),"image source");
    checked(decoder->GetFrame(0,&frame),"image frame");
    ComPtr<IWICFormatConverter> converter;
    checked(wic_->CreateFormatConverter(&converter),"image converter");
    checked(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),"image conversion");
    UINT w=0,h=0;
    checked(converter->GetSize(&w,&h),"image size");
    if (!w || !h || w>8192 || h>8192) throw std::runtime_error("image outside texture budget");
    std::vector<BYTE> pixels(w*h*4);
    checked(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(pixels.size()),pixels.data()),"image bytes");
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=w; desc.Height=h; desc.MipLevels=1; desc.ArraySize=1; desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count=1; desc.BindFlags=D3D11_BIND_SHADER_RESOURCE; desc.Usage=D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA data{pixels.data(),w*4,0};
    ComPtr<ID3D11Texture2D> texture;
    if (mipmapped) {
        if (!mip_sampler_) {
            UINT support=0;
            checked(device_->CheckFormatSupport(desc.Format,&support),"image mip support");
            if (!(support&D3D11_FORMAT_SUPPORT_MIP_AUTOGEN)) throw std::runtime_error("Image mip generation not supported");
            D3D11_SAMPLER_DESC sampler{};
            sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
            sampler.MaxAnisotropy=1;
            sampler.ComparisonFunc=D3D11_COMPARISON_ALWAYS;
            sampler.MaxLOD=D3D11_FLOAT32_MAX;
            checked(device_->CreateSamplerState(&sampler,&mip_sampler_),"image mip sampler");
        }
        desc.MipLevels=0;
        desc.Usage=D3D11_USAGE_DEFAULT;
        desc.BindFlags|=D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    }
    checked(device_->CreateTexture2D(&desc,mipmapped?nullptr:&data,&texture),"image texture");
    ComPtr<ID3D11ShaderResourceView> srv;
    checked(device_->CreateShaderResourceView(texture.Get(),nullptr,&srv),"image shader view");
    if (mipmapped) {
        context_->UpdateSubresource(texture.Get(),0,nullptr,data.pSysMem,data.SysMemPitch,0);
        context_->GenerateMips(srv.Get());
    }
    Image image{reinterpret_cast<ImTextureID>(srv.Get()),static_cast<int>(w),static_cast<int>(h)};
    textures_.emplace(key,std::make_pair(image,std::move(srv)));
    return image;
}
}
