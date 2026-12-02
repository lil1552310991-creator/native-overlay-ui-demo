#pragma once

#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace persona::island_geometry {
// App.tsx islandPts: shared silhouette definition for frame drawing and the
// music content's pointer clip. The surface div itself remains rectangular.
inline std::array<ImVec2,17> silhouette(float w,float h,float n){
    return {{{12,0},{w*.3f,3},{w*.3f+n,0},{w*.7f,2},{w-30,0},{w,8},
        {w-3,h*.42f},{w+1,h*.42f+n*.8f},{w-6,h-6},{w-14,h},{w*.64f,h-3},
        {w*.64f-n*1.4f,h},{24,h-1},{0,h-9},{5,h*.55f},{0,h*.55f-n},{3,10}}};
}
inline std::array<ImVec2,17> silhouette(float w,float h){return silhouette(w,h,std::min(10.f,h*.22f));}
inline auto music_clip(float w,float h){
    auto points=silhouette(w,h);
    // musicClip serializes the same silhouette to tenths of a CSS pixel.
    for(auto& v:points){v.x=std::round(v.x*10)*.1f;v.y=std::round(v.y*10)*.1f;}
    return points;
}
}
