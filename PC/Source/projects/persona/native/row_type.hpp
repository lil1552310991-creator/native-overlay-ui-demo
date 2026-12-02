#pragma once

#include "preview.hpp"
#include <fstream>
#include <stdexcept>

namespace persona::row_type {
inline constexpr int cell=64,columns=8,left=8,baseline=50,em_pixels=48;
inline constexpr float size=12,line_height=16,weight_alpha=.6f;
inline constexpr float gap=12, row_left=20, number_margin=-10, number_width=30;
inline constexpr float en_start=row_left+number_margin+number_width+gap;
inline float baseline_offset(float row_height,bool wide){
    // The 22px Anton line has a baseline 20.5px from its top. The
    // 20px number contributes 4.5px of descent to the baseline flex group.
    constexpr float vertical_padding=12,anton_baseline=20.5f,heading_height=25;
    return vertical_padding+(wide?0:(row_height-2*vertical_padding-heading_height)*.5f)+anton_baseline;
}

struct Glyph {int index; float advance;};
struct Atlas {
    preview::Image image;
    std::map<unsigned,Glyph> glyphs;
    std::map<std::string,float,std::less<>> widths;

    void load(preview::AssetLoader& assets,const std::filesystem::path& folder){
        const auto metadata=folder/"row-type.tsv", texture=folder/"row-type.png";
        // Existing custom asset packs remain usable; the supplied pack always
        // carries both files. A partially installed upgrade fails explicitly.
        if(!std::filesystem::exists(metadata)&&!std::filesystem::exists(texture))return;
        const auto invalid=[](){throw std::runtime_error("invalid menu row typography assets");};
        std::ifstream data(metadata);
        int count=0,rows=0;
        if(!(data>>count>>rows)||count<1||count>1024||rows<1||rows>128)invalid();
        for(int i=0;i<count;++i){
            unsigned cp=0;float advance=0;
            if(!(data>>cp>>advance)||cp>0x10ffff||!(advance>0&&advance<=2)||!glyphs.emplace(cp,Glyph{i,advance}).second)invalid();
        }
        std::string heading;
        for(int i=0;i<rows;++i){
            float width=0;
            if(!std::getline(data>>std::ws,heading,'\t')||!(data>>width)||!(width>0&&width<600)||
               !widths.emplace(heading,width).second)invalid();
        }
        image=assets.glyph_image(texture);
        if(!image.texture||image.width!=cell*columns||image.height!=cell*((count+columns-1)/columns))invalid();
    }
};
}
