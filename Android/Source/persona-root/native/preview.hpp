#pragma once

#include "imgui.h"

#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace preview {
using Value = std::variant<bool, int, double, std::string>;
using Fields = std::map<std::string, Value>;
struct Event { std::string type, id; Value value; };

struct Frame {
    double ms = 0;
    ImVec2 size{}, pos{};
    bool pressed = false, released = false, held = false, cancel = false, hovered = true;
    // A pointer move in this input batch, not an idle held sample or the
    // position included with a button/wheel event.
    bool moved = false;
    bool touch = false;
    float density = 1, pan_pixels = 0;
    double contact_ms = 0;
    float wheel_x = 0, wheel_y = 0;
    bool shift = false, control = false, alt = false, super = false;
    std::vector<ImGuiKey> keys;
    std::vector<ImGuiKey> released_keys;
    bool key_released(ImGuiKey k) const {
        for(auto released_key:released_keys)if(released_key==k)return true;
        return false;
    }
    bool key(ImGuiKey k) const {
        for (auto pressed_key : keys) if (pressed_key == k) return true;
        return false;
    }
};

struct Image { ImTextureID texture = 0; int width = 0, height = 0; };
struct AssetLoader {
    virtual ~AssetLoader() = default;
    virtual Image image(const std::filesystem::path&) = 0;
    // Hint for opaque image assets rendered much smaller than their source.
    // Existing backends can use their default loader until they support mips.
    virtual Image minified_image(const std::filesystem::path& path) { return image(path); }
    virtual Image glyph_atlas(const std::filesystem::path& path) { return minified_image(path); }
    // Optional draw for an opaque image in an axis-aligned logical rectangle
    // (left, top, right, bottom). Uses 4-bit fractional bilinear weights and
    // truncates the output bytes. False lets the caller use normal ImGui ink.
    virtual bool draw_opaque_bilinear16(ImDrawList&,const Image&,ImVec4 bounds) { (void)bounds; return false; }
    // Optional framebuffer-aligned repeating radial fill within a convex
    // clockwise outline. Period and radii are logical units, color is RGBA.
    virtual bool draw_radial_tiles(ImDrawList&,std::span<const ImVec2>,float,float,float,ImU32) { return false; }
    // CSS-like radial halftone over a triangle mesh. Pattern coordinates remain
    // in design-local units while vertices may be transformed to screen space.
    virtual bool draw_radial_halftone(ImDrawList&,std::span<const ImVec2>,std::span<const ImVec2>,
                                      float,float,float,ImU32) { return false; }
    // Evaluate a design-local elliptical radial darkening over a screen-space mesh.
    virtual bool draw_radial_vignette(ImDrawList&,std::span<const ImVec2>,std::span<const ImVec2>,
                                      ImVec2,ImVec2,float,float,float,ImU32) { return false; }
    // CSS repeating-conic pattern over a design-local triangle mesh.
    virtual bool draw_repeating_conic(ImDrawList&,std::span<const ImVec2>,std::span<const ImVec2>,
                                      ImVec2,float,float,float,ImU32) { return false; }
    // Rasterize one procedural RGBA draw layer, then filter it in isolated
    // premultiplied space. Result holds straight alpha until the main draw.
    // Bounds are in logical screen coordinates; empty means no layer backend.
    virtual bool has_filtered_layers() const { return false; }
    virtual Image filtered_layer(ImDrawList&, ImVec4, float) { return {}; }
    // Render one translucent procedural group with sequential brightness and
    // contrast, before the group's opacity is composited by the caller.
    virtual Image adjusted_layer(ImDrawList&, ImVec4, float, float) { return {}; }
};

class View {
public:
    virtual ~View() = default;
    virtual void frame(const Frame&, ImDrawList&) = 0;
    virtual Fields observe() const = 0;
    virtual Fields inspect() const { return {}; }
    virtual std::vector<Event> take_events() = 0;
};

std::unique_ptr<View> create_signal();
enum class PersonaLayout { Reference, Demo };
std::unique_ptr<View> create_persona(AssetLoader&, const std::filesystem::path&, bool audible, bool draw_background, PersonaLayout);
}
