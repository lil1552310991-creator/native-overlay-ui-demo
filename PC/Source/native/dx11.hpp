#pragma once

#include "preview.hpp"

#include <d3d11.h>
#include <dxgi1_3.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace preview {
using Microsoft::WRL::ComPtr;
class Dx11 final : public AssetLoader {
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> swap_;
    ComPtr<ID3D11Texture2D> target_, multisample_, staging_;
    ComPtr<ID3D11RenderTargetView> rtv_;
    ComPtr<IWICImagingFactory> wic_;
    ComPtr<ID3D11SamplerState> mip_sampler_;
    ComPtr<ID3D11PixelShader> glyph_ps_, saved_glyph_ps_;
    ComPtr<ID3D11SamplerState> saved_glyph_sampler_;
    ComPtr<ID3D11ShaderResourceView> glyph_atlas_;
    ImTextureID source_atlas_=0,row_atlas_=0;
    std::vector<ImVector<ImDrawCmd>> glyph_commands_;
    void init_glyph_coverage(ImTextureID);
    void draw_data(ImDrawData*);
    static void begin_glyphs(const ImDrawList*,const ImDrawCmd*);
    static void end_glyphs(const ImDrawList*,const ImDrawCmd*);
    struct LayerSurface {
        unsigned w=0,h=0;
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11ShaderResourceView> srv;
        ComPtr<ID3D11RenderTargetView> target;
        void resize(ID3D11Device*,unsigned width,unsigned height);
    };
    LayerSurface layer_source_,layer_temp_;
    std::vector<LayerSurface> filtered_;
    size_t layer_count_=0;
    ComPtr<ID3D11VertexShader> filter_vs_;
    ComPtr<ID3D11PixelShader> filter_ps_;
    ComPtr<ID3D11Buffer> filter_cb_;
    ComPtr<ID3D11RasterizerState> filter_raster_;
    void init_filter();
    ComPtr<ID3D11PixelShader> bilinear16_ps_;
    ComPtr<ID3D11Buffer> bilinear16_cb_;
    void init_bilinear16();
    static void bind_bilinear16(const ImDrawList*,const ImDrawCmd*);
    ComPtr<ID3D11PixelShader> radial_tiles_ps_;
    ComPtr<ID3D11Buffer> radial_tiles_cb_;
    void init_radial_tiles();
    static void bind_radial_tiles(const ImDrawList*,const ImDrawCmd*);
    ComPtr<ID3D11PixelShader> radial_halftone_ps_;
    ComPtr<ID3D11Buffer> radial_halftone_cb_;
    void init_radial_halftone();
    static void bind_radial_halftone(const ImDrawList*,const ImDrawCmd*);
    ComPtr<ID3D11PixelShader> radial_vignette_ps_;
    ComPtr<ID3D11Buffer> radial_vignette_cb_;
    void init_radial_vignette();
    static void bind_radial_vignette(const ImDrawList*,const ImDrawCmd*);
    ComPtr<ID3D11PixelShader> repeating_conic_ps_;
    ComPtr<ID3D11Buffer> repeating_conic_cb_;
    void init_repeating_conic();
    static void bind_repeating_conic(const ImDrawList*,const ImDrawCmd*);
    void filter(LayerSurface& to,const LayerSurface& from,float sigma,bool vertical,float brightness=1,float contrast=1);
    Image render_layer(ImDrawList&,ImVec4,float sigma,float brightness,float contrast);
    std::map<std::pair<std::filesystem::path, bool>, std::pair<Image, ComPtr<ID3D11ShaderResourceView>>> textures_;
    Image load_image(const std::filesystem::path&, bool mipmapped);
    static void bind_image_sampler(const ImDrawList*, const ImDrawCmd*);
    unsigned width_=0, height_=0;
    const unsigned samples_;
    const bool glyph_coverage_;
    UINT swap_flags_=0;
    struct WaitHandle {
        HANDLE value=nullptr;
        ~WaitHandle(){if(value)CloseHandle(value);}
    } frame_ready_;
    std::wstring renderer_=L"D3D11 WARP";
    void create_refresh_window(HWND window);
public:
    Dx11(HWND window, unsigned width, unsigned height, unsigned samples, bool high_refresh=false,bool glyph_coverage=false);
    HANDLE frame_ready() const { return frame_ready_.value; }
    const std::wstring& renderer() const { return renderer_; }
    ~Dx11();
    void resize(unsigned w, unsigned h);
    void render(ImDrawData* data);
    void capture(const std::filesystem::path& path);
    // Place before the first draw in an owned list. Single-level SRVs still
    // use exactly the default bilinear sample (fonts, geometry and background).
    void begin_owned_draw_list(ImDrawList&);
    bool minification_filter() const { return bool(mip_sampler_); }
    Image image(const std::filesystem::path&) override;
    Image minified_image(const std::filesystem::path&) override;
    Image glyph_image(const std::filesystem::path&) override;
    bool draw_opaque_bilinear16(ImDrawList&,const Image&,ImVec4 bounds) override;
    bool draw_radial_tiles(ImDrawList&,std::span<const ImVec2>,float,float,float,ImU32) override;
    bool draw_radial_halftone(ImDrawList&,std::span<const ImVec2>,std::span<const ImVec2>,
                              float,float,float,ImU32) override;
    bool draw_radial_vignette(ImDrawList&,std::span<const ImVec2>,std::span<const ImVec2>,
                              ImVec2,ImVec2,float,float,float,ImU32) override;
    bool draw_repeating_conic(ImDrawList&,std::span<const ImVec2>,std::span<const ImVec2>,
                              ImVec2,float,float,float,ImU32) override;
    bool has_filtered_layers() const override { return true; }
    Image filtered_layer(ImDrawList&,ImVec4,float) override;
    Image adjusted_layer(ImDrawList&,ImVec4,float,float) override;
};
}
