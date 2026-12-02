#include "persona.hpp"
#include <imgui_internal.h> // UTF-8 decode for matching font fallback runs
#include "panel_geometry.hpp"
#include "slider_geometry.hpp"
#include "seek_geometry.hpp"
#include "island_rail_geometry.hpp"
#include "island_geometry.hpp"
#include "island_content_geometry.hpp"
#include "enemy_geometry.hpp"
#include "perf_geometry.hpp"
#include "island_deck_geometry.hpp"
#include "nav_motion.hpp"
#include "nav_lettering_data.hpp"
#include "page_motion.hpp"
#include "menu_motion.hpp"
#include "reset_dialog.hpp"
#include "dropdown_motion.hpp"
#include "shortcut_motion.hpp"
#include "toast_motion.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <stdexcept>

namespace persona {
namespace {
using V=ImVec2;
using F=Field;
using S=Row::Style;
using K=HitKind;
constexpr auto white=IM_COL32(255,255,255,255),black=IM_COL32(0,0,0,255);
constexpr ImU32 colors[]={IM_COL32(229,0,28,255),white,IM_COL32(255,212,0,255),IM_COL32(0,224,255,255),IM_COL32(124,255,58,255),IM_COL32(255,79,216,255)};
constexpr const auto& themes=nav_motion::themes;
constexpr const char* tab_en[]={"VISUAL","CONTROL","MONITOR","SETTINGS"},*tab_zh[]={"视觉","操作","监控","设置"};
constexpr const char* targets[]={"NEAREST","LOWEST HP","CROSSHAIR","THREAT"};
constexpr const char* app_stamps[]={"MUS","ENE","PER"};
constexpr std::array<V,16> outer{{{222,-8},{520,-2},{538,-14},{924,-6},{1182,-12},{1190,122},{1178,132},{1184,424},{1172,592},{862,586},{842,598},{330,590},{204,580},{214,402},{198,392},{210,140}}};
constexpr auto& inner=panel::outline;
constexpr float rad=std::numbers::pi_v<float>/180;
constexpr float anton_em=3083.f/2048;
float p(double t,double ms){return static_cast<float>(std::clamp(t/ms,0.,1.));}
ImU32 alpha(ImU32 color,float a){return (color&0xffffffu)|(static_cast<ImU32>(std::lround((color>>24)*std::clamp(a,0.f,1.f)))<<24);}
ImU32 mix(ImU32 a,ImU32 b,float t){
    t=std::clamp(t,0.f,1.f);ImU32 c=0;
    for(int i=0;i<32;i+=8)c|=static_cast<ImU32>(std::lround(std::lerp(float((a>>i)&255),float((b>>i)&255),t)))<<i;
    return c;
}
struct Matrix {
    float a=1,b=0,c=0,d=1,x=0,y=0;
    V operator()(V v) const {return {x+a*v.x+c*v.y,y+b*v.x+d*v.y};}
    Matrix operator*(const Matrix& r)const{const auto q=(*this)({r.x,r.y});return {a*r.a+c*r.b,b*r.a+d*r.b,a*r.c+c*r.d,b*r.c+d*r.d,q.x,q.y};}
};
Matrix translate(float x,float y){return {1,0,0,1,x,y};}
Matrix scale(float x,float y){return {x,0,0,y,0,0};}
Matrix rotate(float degree){const float c=std::cos(degree*rad),s=std::sin(degree*rad);return {c,s,-s,c,0,0};}
Matrix skew(float degree){return {1,0,std::tan(degree*rad),1,0,0};}
Matrix pivot(float x,float y,Matrix m){return translate(x,y)*m*translate(-x,-y);}

struct Ink {
    ImDrawList& d;
    ImFont *en,*bang,*zh;
    Matrix m{};
    float opacity=1;
    Ink child(Matrix matrix,float a=1) const {return {d,en,bang,zh,m*matrix,opacity*a};}
    void poly(std::span<const V> points,ImU32 fill,ImU32 line=0,float width=1) const {
        if(opacity<=0||points.size()<3)return;
        std::array<V,96> pos{};
        if(points.size()>pos.size())return;
        size_t i=0;float area=0;
        for(auto v:points)pos[i++]=m(v);
        for(size_t j=0,n=points.size();j<n;++j){auto a=pos[j],b=pos[(j+1)%n];area+=a.x*b.y-b.x*a.y;}
        if(area<0)std::reverse(pos.begin(),pos.begin()+static_cast<ptrdiff_t>(i));
        if(fill>>24)d.AddConcavePolyFilled(pos.data(),static_cast<int>(i),alpha(fill,opacity));
        if(line>>24)d.AddPolyline(pos.data(),static_cast<int>(i),alpha(line,opacity),ImDrawFlags_Closed,std::max(.7f,width*std::hypot(m.a,m.b)));
    }
    void poly(std::initializer_list<V> ps,ImU32 c,ImU32 s=0,float w=1) const {poly(std::span(ps.begin(),ps.size()),c,s,w);}
    void rect(Rect r,ImU32 c) const {
        if(r.w<=0||r.h<=0)return;
        if(m.b==0&&m.c==0&&m.a>=0&&m.d>=0)d.AddRectFilled(m({r.x,r.y}),m({r.x+r.w,r.y+r.h}),alpha(c,opacity));
        else poly({{r.x,r.y},{r.x+r.w,r.y},{r.x+r.w,r.y+r.h},{r.x,r.y+r.h}},c);
    }
    void line(V a,V b,ImU32 color,float w=1) const {d.AddLine(m(a),m(b),alpha(color,opacity),std::max(.7f,w*std::hypot(m.a,m.b)));}
    float em(ImFont* f) const {return f==en?anton_em:f==bang?1.064f:1.448f;}
    float measure(std::string_view text,float sz,ImFont* f)const{return f->CalcTextSizeA(sz*em(f),1e6f,0,text.data(),text.data()+text.size()).x;}
    void txt(V pos,std::string_view text,float size,ImU32 color=white,ImFont* f=nullptr,bool italic=false,float outline=0,float em_override=0)const{
        if(text.empty()||opacity<=0)return;
        if(!f)f=en;
        const float em_scale=em_override>0?em_override:em(f);
        auto a=child(translate(pos.x,pos.y)* (italic?skew(-10):Matrix{}));
        // Glyph rasterization is native ImGui. Render at framebuffer scale first, then apply the affine pose.
        const float z=std::max(.01f,std::hypot(m.a,m.b));
        d.PushTextureID(f->ContainerAtlas->TexID);
        auto pass=[&](V q,ImU32 c){
            const auto ink=alpha(c,opacity);
            if(!(ink&IM_COL32_A_MASK))return;
            const int from=d.VtxBuffer.Size;
            // Local glyph bounds are not a draw-command scissor, even when
            // PrimReserve starts a command with a new 16-bit vertex offset.
            f->RenderText(&d,size*z*em_scale,{0,0},ink,{-1e5f,-1e5f,1e5f,1e5f},
                text.data(),text.data()+text.size(),0,false);
            for(int i=from;i<d.VtxBuffer.Size;++i){const auto pt=d.VtxBuffer[i].pos;
                d.VtxBuffer[i].pos=a.m({pt.x/z+q.x,pt.y/z-size*(em_scale-1)*.5f+q.y});}
        };
        if(outline>0)for(V q:std::array<V,5>{{{-outline,0},{outline,0},{0,-outline},{0,outline},{outline*2,outline*2}}})pass(q,black);
        pass({0,0},color);
        d.PopTextureID();
    }
    void center(Rect r,std::string_view text,float sz,ImU32 c=white,ImFont* f=nullptr,bool italic=false)const{
        if(!f)f=en;
        txt({r.x+(r.w-measure(text,sz,f))*.5f,r.y+(r.h-sz)*.5f},text,sz,c,f,italic);
    }
    void img(Rect r,preview::Image image,V uv0={0,0},V uv1={1,1},ImU32 tint=white)const{
        if(!image.texture)return;
        d.AddImageQuad(image.texture,m({r.x,r.y}),m({r.x+r.w,r.y}),m({r.x+r.w,r.y+r.h}),m({r.x,r.y+r.h}),
            uv0,{uv1.x,uv0.y},uv1,{uv0.x,uv1.y},alpha(tint,opacity));
    }
    void paper(Rect r,std::span<const V> shape,ImU32 fill,ImU32 edge=0,float line=2)const{
        std::array<V,16> pts{};size_t i=0;
        for(auto xy:shape)pts[i++]={r.x+xy.x*r.w/100,r.y+xy.y*r.h/100};
        poly(std::span(pts.data(),i),fill,edge,line);
    }
};
static void focus_outline(const Ink& ink,Rect r,float offset=4,float width=2,ImU32 color=white){
    const float x=r.x-offset-width,y=r.y-offset-width,w=r.w+2*(offset+width),h=r.h+2*(offset+width);
    ink.rect({x,y,w,width},color);ink.rect({x,y+h-width,w,width},color);
    ink.rect({x,y+width,width,h-2*width},color);ink.rect({x+w-width,y+width,width,h-2*width},color);
}
constexpr std::array<V,4> paper{{{0,10},{100,0},{95,100},{3,90}}};
constexpr std::array<V,4> slab{{{1,18},{99,2},{92,86},{4,98}}};
constexpr const auto& cards=nav_motion::cards;
std::vector<V> star(int n,float r,float in){
    std::vector<V> out;
    for(int i=0;i<n*2;++i){const float a=std::numbers::pi_v<float>*i/n;out.push_back({std::sin(a)*(i%2?in:r),-std::cos(a)*(i%2?in:r)});}
    return out;
}
const std::vector<std::array<V,3>>& panel_triangles();
void dots(const Ink& d,Rect r,std::span<const V> clip,float grid,float radius,ImU32 color,float dx=0,float dy=0){
    auto& list=d.d;const auto ink=alpha(color,d.opacity);if(!(ink>>24))return;
    const float rr=std::max(.4f,radius*std::hypot(d.m.a,d.m.b));
    // Use ImGui's actual AA fringe, UVs and winding as the stamp. Only centres move.
    ImDrawVert stamp[10];ImDrawIdx indices[39];int nv=0,ni=0;
    std::array<V,96> centers;int count=0;
    auto emit=[&]{if(!count)return;list.PrimReserve(ni*count,nv*count);
        for(int k=0;k<count;++k){const auto base=list._VtxCurrentIdx;
            for(int j=0;j<ni;++j)list.PrimWriteIdx(static_cast<ImDrawIdx>(base+indices[j]));
            for(int j=0;j<nv;++j){auto v=stamp[j];list.PrimWriteVtx({centers[k].x+v.pos.x,centers[k].y+v.pos.y},v.uv,v.col);}}
        count=0;};
    for(float y=r.y+dy;y<r.y+r.h;y+=grid)for(float x=r.x+dx;x<r.x+r.w;x+=grid){
        if(!clip.empty()&&!panel::contains(clip,{x,y}))continue;
        const auto center=d.m({x,y});
        if(!nv){int v0=list.VtxBuffer.Size,i0=list.IdxBuffer.Size;
            list.AddCircleFilled(center,rr,ink,5);nv=list.VtxBuffer.Size-v0;ni=list.IdxBuffer.Size-i0;
            IM_ASSERT(nv<=10&&ni<=39);const auto base=list._VtxCurrentIdx-nv;
            for(int j=0;j<nv;++j){stamp[j]=list.VtxBuffer[v0+j];stamp[j].pos.x-=center.x;stamp[j].pos.y-=center.y;}
            for(int j=0;j<ni;++j)indices[j]=static_cast<ImDrawIdx>(list.IdxBuffer[i0+j]-base);
        }else{centers[count++]=center;if(count==int(centers.size()))emit();}
    }emit();
}
void panel_dots(const Ink& d,Rect r,std::span<const V> clip,float amount,preview::AssetLoader& assets){
    const auto origin=panel::halftone_origin(amount);
    const auto& triangles=panel_triangles();
    std::vector<V> screen,pattern;
    screen.reserve(triangles.size()*3);pattern.reserve(triangles.size()*3);
    for(const auto& triangle:triangles)for(V point:triangle){
        screen.push_back(d.m(point));
        pattern.push_back({point.x-origin.x,point.y-origin.y});
    }
    const auto ink=alpha(black,.2f+.15f*amount);
    if(assets.draw_radial_halftone(d.d,screen,pattern,panel::halftone_period,
        panel::halftone_inner_stop,panel::halftone_outer_stop,alpha(ink,d.opacity)))return;
    const auto center=panel::halftone_center_origin(amount);
    const float x0=panel::first_periodic_center(r.x,center.x);
    const float y0=panel::first_periodic_center(r.y,center.y);
    const float radius=panel::halftone_fallback_radius*std::hypot(d.m.a,d.m.b);
    for(float y=y0;y<r.y+r.h;y+=panel::halftone_period)
        for(float x=x0;x<r.x+r.w;x+=panel::halftone_period)
            if(panel::contains(clip,{x,y}))
                d.d.AddCircleFilled(d.m({x,y}),std::max(.4f,radius),alpha(ink,d.opacity),panel::halftone_segments);
}
float segment(float a,float b,float t,float start,float end){return std::lerp(a,b,std::clamp((t-start)/(end-start),0.f,1.f));}
float motion_key(float t,float start,float end,float x1=.25f,float y1=.1f,float x2=.25f,float y2=1){
    return ease(segment(0,1,t,start,end),x1,y1,x2,y2);
}
float alternate(double age,double duration){
    const float cycle=static_cast<float>(std::fmod(std::max(0.,age),duration*2)/duration);
    return ease(cycle>1?2-cycle:cycle,.42f,0,.58f,1);
}
template<size_t N> V keypoint(const std::array<float,N>& timeline,const std::array<V,N>& points,float t,
                             float x1,float y1,float x2,float y2){
    size_t i=1;
    while(i+1<N&&timeline[i]<t)++i;
    const float f=motion_key(t,timeline[i-1],timeline[i],x1,y1,x2,y2);
    return {std::lerp(points[i-1].x,points[i].x,f),std::lerp(points[i-1].y,points[i].y,f)};
}
using panel::side;
std::vector<V> cut(std::span<const V> poly,V a,V b){
    std::vector<V> result;
    if(poly.empty())return result;
    V previous=poly.back();
    float last=side(a,b,previous);
    for(V point:poly){
        const float distance=side(a,b,point);
        if((last>=0)!=(distance>=0)){
            const float fraction=last/(last-distance);
            result.push_back({std::lerp(previous.x,point.x,fraction),std::lerp(previous.y,point.y,fraction)});
        }
        if(distance>=0)result.push_back(point);
        previous=point;last=distance;
    }
    return result;
}
std::vector<std::array<V,3>> triangulate_outline(std::span<const V> outline){
    std::vector<V> remaining(outline.begin(),outline.end());
    std::vector<std::array<V,3>> result;
    while(remaining.size()>2){
        const size_t n=remaining.size();
        bool found=false;
        for(size_t i=0;i<n;++i){
            const auto j=(i+n-1)%n,k=(i+1)%n;
            const V a=remaining[j],b=remaining[i],c=remaining[k];
            if(side(a,b,c)<=0)continue;
            bool contains=false;
            for(size_t m=0;m<n;++m)if(m!=i&&m!=j&&m!=k){
                const V q=remaining[m];
                if(side(a,b,q)>=0&&side(b,c,q)>=0&&side(c,a,q)>=0){contains=true;break;}
            }
            if(contains)continue;
            result.push_back({a,b,c});
            remaining.erase(remaining.begin()+static_cast<std::ptrdiff_t>(i));
            found=true;break;
        }
        if(!found)throw std::logic_error("invalid content outline");
    }
    return result;
}
const std::vector<std::array<V,3>>& panel_triangles(){
    static const auto triangles=triangulate_outline(inner);
    return triangles;
}

// Clip only scoped pane geometry. Each fragment keeps its interpolated UV and
// coverage, so glyphs/AA use the same ImGui textures and the host needs no stencil.
struct MeshPoint {
    V pos,uv;
    std::array<float,4> rgba;
    explicit MeshPoint(ImDrawVert v):pos(v.pos),uv(v.uv),rgba{}{
        for(int i=0;i<4;++i)rgba[i]=static_cast<float>((v.col>>(8*i))&255u);
    }
    MeshPoint()=default;
    ImU32 color()const{
        ImU32 out=0;
        for(int i=0;i<4;++i)out|=static_cast<ImU32>(std::lround(rgba[i]))<<(8*i);
        return out;
    }
};
struct Fragment {
    // Triangle + two convex quads + one triangular cell needs at most 14 vertices.
    std::array<MeshPoint,16> vertices{};
    size_t n=0;
    void push(MeshPoint v){vertices[n++]=v;}
    void clip(std::span<const V> ring){
        for(size_t i=0;i<ring.size()&&n>=3;++i){
            const V a=ring[i],b=ring[(i+1)%ring.size()];
            Fragment next;
            auto prev=vertices[n-1];float dist=side(a,b,prev.pos);
            for(size_t j=0;j<n;++j){
                const auto& v=vertices[j];const float d=side(a,b,v.pos);
                if((dist<0&&d>0)||(dist>0&&d<0)){
                    const float t=dist/(dist-d);
                    auto mix2=[&](V u,V w){return V{std::lerp(u.x,w.x,t),std::lerp(u.y,w.y,t)};};
                    MeshPoint cut;cut.pos=mix2(prev.pos,v.pos);cut.uv=mix2(prev.uv,v.uv);
                    for(int channel=0;channel<4;++channel)cut.rgba[channel]=std::lerp(prev.rgba[channel],v.rgba[channel],t);
                    next.push(cut);
                }
                if(d>=0)next.push(v);
                prev=v;dist=d;
            }
            *this=next;
        }
    }
    void emit(ImDrawList& out)const{
        if(n<3)return;
        out.PrimReserve(static_cast<int>(3*(n-2)),static_cast<int>(n));
        const auto b=out._VtxCurrentIdx;
        for(unsigned i=1;i+1<n;++i){out.PrimWriteIdx(static_cast<ImDrawIdx>(b));
            out.PrimWriteIdx(static_cast<ImDrawIdx>(b+i));out.PrimWriteIdx(static_cast<ImDrawIdx>(b+i+1));}
        for(size_t i=0;i<n;++i){const auto& v=vertices[i];out.PrimWriteVtx(v.pos,v.uv,v.color());}
    }
};
struct Bounds {
    float x0,y0,x1,y1;
    explicit Bounds(V v):x0(v.x),y0(v.y),x1(v.x),y1(v.y){}
    void add(V v){x0=std::min(x0,v.x);y0=std::min(y0,v.y);x1=std::max(x1,v.x);y1=std::max(y1,v.y);}
    bool overlaps(Bounds b)const{return b.x0<=x1&&x0<=b.x1&&b.y0<=y1&&y0<=b.y1;}
};
template<size_t N> std::array<V,N> project(Matrix m,std::array<V,N> poly){
    for(auto& v:poly)v=m(v);
    return poly;
}
std::array<V,4> corners(Rect r){return {{{r.x,r.y},{r.x+r.w,r.y},{r.x+r.w,r.y+r.h},{r.x,r.y+r.h}}};}
class PaneClip {
    struct Cell {
        std::array<V,3> points;
        Bounds box;
        explicit Cell(std::array<V,3> p):points(p),box(p[0]){box.add(p[1]);box.add(p[2]);}
    };
    std::vector<V> boundary_;
    std::vector<Bounds> edges_;
    std::vector<Cell> cells_;
    ImDrawList scratch_;
    void clip(ImDrawList& out,Fragment piece,std::span<const V> reveal,std::span<const V> scroll)const{
        piece.clip(reveal);piece.clip(scroll);
        if(piece.n<3)return;
        if(boundary_.empty()){piece.emit(out);return;}
        Bounds bounds(piece.vertices[0].pos);
        for(size_t i=1;i<piece.n;++i)bounds.add(piece.vertices[i].pos);
        // A fragment away from every silhouette edge is either fully in or out.
        // Keep interior triangles intact instead of splitting them on artificial seams.
        if(std::none_of(edges_.begin(),edges_.end(),[&](Bounds b){return b.overlaps(bounds);})){
            if(panel::contains(boundary_,piece.vertices[0].pos))piece.emit(out);
            return;
        }
        for(const auto& cell:cells_)if(cell.box.overlaps(bounds)){
            auto clipped=piece;clipped.clip(cell.points);clipped.emit(out);
        }
    }
public:
    explicit PaneClip(const Ink& root):PaneClip(root,inner,panel_triangles()){}
    PaneClip(const Ink& root,std::span<const V> outline,std::span<const std::array<V,3>> triangles)
        :boundary_(outline.begin(),outline.end()),scratch_(root.d._Data){
        for(auto& v:boundary_)v=root.m(v);
        edges_.reserve(boundary_.size());
        for(size_t i=0;i<boundary_.size();++i){Bounds box(boundary_[i]);box.add(boundary_[(i+1)%boundary_.size()]);edges_.push_back(box);}
        for(const auto& t:triangles)cells_.emplace_back(project(root.m,t));
    }
    template<class Draw> void draw(const Ink& into,std::span<const V> reveal,std::span<const V> scroll,Draw ink){
        auto& d=into.d;
        scratch_._ResetForNewFrame();scratch_.Flags=d.Flags;scratch_._FringeScale=d._FringeScale;
        const auto cliprect=d._CmdHeader.ClipRect;
        scratch_.PushClipRect({cliprect.x,cliprect.y},{cliprect.z,cliprect.w});
        scratch_.PushTextureID(d._CmdHeader.TextureId);
        ink(Ink{scratch_,into.en,into.bang,into.zh,into.m,into.opacity});
        for(const auto& cmd:scratch_.CmdBuffer){
            if(!cmd.ElemCount)continue;
            d.PushTextureID(cmd.GetTexID());
            const auto a=cmd.ClipRect;
            d.PushClipRect({a.x,a.y},{a.z,a.w},true);
            for(unsigned i=cmd.IdxOffset;i<cmd.IdxOffset+cmd.ElemCount;i+=3){
                Fragment p;
                for(unsigned j=0;j<3;++j)p.push(MeshPoint(scratch_.VtxBuffer[cmd.VtxOffset+scratch_.IdxBuffer[i+j]]));
                clip(d,p,reveal,scroll);
            }
            d.PopClipRect();d.PopTextureID();
        }
    }
};

void panel_pattern(const Ink& root,PaneClip& pane,ImU32 red,double age,preview::AssetLoader& assets){
    const auto& triangles=panel_triangles();
    const float fade=.25f+.25f*alternate(age,3000);
    std::vector<V> screen,pattern;
    screen.reserve(triangles.size()*3);pattern.reserve(triangles.size()*3);
    for(const auto& triangle:triangles)for(V point:triangle){screen.push_back(root.m(point));pattern.push_back(point);}
    const float corner=panel::vignette_farthest_corner_scale;
    const V radius{panel::vignette_farthest_side_radii.x*corner,panel::vignette_farthest_side_radii.y*corner};
    if(!assets.draw_radial_vignette(root.d,screen,pattern,panel::vignette_center,radius,.2f,.9f,fade,alpha(red,root.opacity))){
    const auto tex=ImGui::GetFontTexUvWhitePixel();
    for(const auto& [a,b,c]:triangles){
        auto rgb=[&](V pt){return mix(red,black,fade*panel::vignette_darkness(pt));};
        const auto paint=[&](V q,V r,V s){
            root.d.PrimReserve(3,3);
            const auto base=root.d._VtxCurrentIdx;
            root.d.PrimWriteIdx(static_cast<ImDrawIdx>(base));
            root.d.PrimWriteIdx(static_cast<ImDrawIdx>(base+1));
            root.d.PrimWriteIdx(static_cast<ImDrawIdx>(base+2));
            for(V pt:{q,r,s})root.d.PrimWriteVtx(root.m(pt),tex,alpha(rgb(pt),root.opacity));
        };
        constexpr int divisions=16;
        const auto coordinate=[&](int x,int y){return V{a.x+((b.x-a.x)*x+(c.x-a.x)*y)/divisions,
                                                        a.y+((b.y-a.y)*x+(c.y-a.y)*y)/divisions};};
        for(int x=0;x<divisions;++x)for(int y=0;y<divisions-x;++y){
            paint(coordinate(x,y),coordinate(x+1,y),coordinate(x,y+1));
            if(x+y+1<divisions)paint(coordinate(x+1,y),coordinate(x+1,y+1),coordinate(x,y+1));
        }
    }
    }
    constexpr std::array<float,10> drift_time{{0,.14f,.27f,.38f,.46f,.53f,.66f,.78f,.89f,1}};
    constexpr std::array<V,10> drift_positions{{{-760,-420},{-200,-520},{520,-460},{820,-80},{380,60},
        {760,380},{120,520},{-700,360},{-860,-60},{-760,-420}}};
    constexpr std::array<float,7> spin_time{{0,.18f,.31f,.52f,.64f,.83f,1}};
    constexpr std::array<V,7> spin_angles{{{0,0},{50,0},{38,0},{120,0},{104,0},{190,0},{240,0}}};
    const auto drift=keypoint(drift_time,drift_positions,static_cast<float>(std::fmod(std::max(0.,age),47000)/47000),.45f,0,.55f,1);
    const float spin_cycle=static_cast<float>(std::fmod(std::max(0.,age),62000)/31000);
    const float spin=keypoint(spin_time,spin_angles,spin_cycle>1?2-spin_cycle:spin_cycle,.42f,0,.58f,1).x;
    const V hub={590+drift.x,295+drift.y};
    std::vector<V> ray_screen,ray_pattern;
    ray_screen.reserve(triangles.size()*3);ray_pattern.reserve(triangles.size()*3);
    for(const auto& triangle:triangles)for(V point:triangle){
        ray_screen.push_back(root.m(point));
        ray_pattern.push_back(point);
    }
    if(!assets.draw_repeating_conic(root.d,ray_screen,ray_pattern,hub,spin,18.f,6.f,alpha(black,.32f*root.opacity))){
        for(int i=0;i<20;++i){
            const float a=(spin+i*18-90)*rad,b=a+6*rad;
            const V q={hub.x+5000*std::cos(a),hub.y+5000*std::sin(a)},r={hub.x+5000*std::cos(b),hub.y+5000*std::sin(b)};
            root.poly(cut(cut(inner,hub,q),r,hub),alpha(black,.32f));
        }
    }
    const float halftone=alternate(age,7000);
    panel_dots(root,{206,0,978,587},inner,halftone,assets);
    const float offset=400*static_cast<float>(std::fmod(std::max(0.,age),1200)/1200);
    for(float x=-offset;x<1190;x+=91){
        root.poly(cut(cut(inner,{x+30,600},{x+30,-20}),{x+32,-20},{x+32,600}),alpha(white,.04f));
        root.poly(cut(cut(inner,{x+90,600},{x+90,-20}),{x+91,-20},{x+91,600}),alpha(white,.07f));
    }
    const float pulse=alternate(age,4000);
    // App.tsx: one SVG polygon, not separately antialiased wedges. Apply
    // coverage to the silhouette before clipping, never to its internal triangles.
    static const auto burst=[] {
        std::array<V,32> polygon{};
        for(size_t i=0;i<polygon.size();++i){
            const double a=std::numbers::pi*i/16;
            const double r=i%2?110:200*(.85+((i*7)%5)*.05);
            polygon[i]={static_cast<float>(std::round(std::cos(a)*r*10)*.105),
                        static_cast<float>(std::round(std::sin(a)*r*10)*.105)};
        }
        return polygon;
    }();
    // The 420px SVG has a 400-unit viewBox and sits 24 Tailwind units past each edge.
    constexpr float box_width=420,overshoot=24*4;
    const auto pose=translate(1180+overshoot-box_width/2,590+overshoot-box_width/2)*
        rotate(6*pulse)*scale(1+.05f*pulse,1+.05f*pulse);
    pane.draw(root.child(pose),{},{},[&](const Ink& ink){ink.poly(burst,alpha(black,.9f));});
}
std::string digits(int n){return (n<10?"0":"")+std::to_string(n);}
std::string tim(double t){int n=std::max(0,static_cast<int>(t));return std::to_string(n/60)+":"+digits(n%60);}
void control_slab(const Ink& d,Rect r,ImU32 red,std::string_view text,bool danger,bool over){
    d.paper(r.move(5,5),paper,white);d.paper(over?r.move(-2,-2):r,paper,danger?red:black,white,2);
    d.center(r,text,18,white,nullptr,true);
}
void fab_labels(const Ink& d,double age,const FabLabelPose& pose){
    // The SVG uses a 100-unit viewBox; its sibling labels use a 112px CSS box.
    const auto body=d.child(scale(100.f/112,100.f/112)*scale(pose.scale,pose.scale)*translate(pose.translate,pose.translate));
    constexpr float size=13,half_body=56;
    const auto baseline_text=[](const Ink& label,float x,float baseline,std::string_view text,ImFont* font,ImU32 ink,float gap){
        const float em=label.em(font);
        const float glyph_scale=size*em/font->FontSize;
        const float y=baseline+size*(em-1)*.5f-std::round(font->Ascent)*glyph_scale;
        for(char character:text){
            label.txt({x,y},std::string_view(&character,1),size,ink,font);
            x+=font->GetCharAdvance(static_cast<ImWchar>(character))*glyph_scale+gap;
        }
    };

    // Intrinsic border boxes of the fixed strings in the original fonts:
    // 27.6875px of shaped text (including .04em tracking for Bangers),
    // plus padding and, for MENU, a 2px border. Line height is 13px.
    constexpr float menu_w=43.6875f,menu_h=21,open_w=35.6875f,open_h=17;
    const auto menu=body.child(translate(0,half_body-10-menu_h*.5f)*rotate(-8)*translate(-menu_w*.5f,-menu_h*.5f));
    menu.rect({0,0,menu_w,menu_h},black);
    menu.rect({2,2,menu_w-4,menu_h-4},white);
    baseline_text(menu,8,4+12,"MENU",menu.en,black,0);

    // CSS individual rotate(14deg) composes with floaty's transform.
    const float lift=alternate(age,800);
    const auto open=body.child(translate(half_body-6-open_w*.5f,8-half_body+open_h*.5f)*
        rotate(14)*translate(0,-4*lift)*rotate(-3*lift)*translate(-open_w*.5f,-open_h*.5f));
    open.rect({0,0,open_w,open_h},black);
    baseline_text(open,4,2+11,"OPEN!",open.bang,white,.04f*size);
}
V wire_normal(V,V);
V miter_point(V,V,V,float);
std::vector<V> fab_star(int teeth,double outer,double inner){
    std::vector<V> points(teeth*2);
    // App.tsx::star starts on the right, with a patterned outer radius.
    for(int i=0;i<teeth*2;++i){
        const double angle=std::numbers::pi*i/teeth;
        const double r=i%2?inner:outer*(.85+((i*7)%5)*.05);
        points[i]={static_cast<float>(std::round(10*r*std::cos(angle))*.1),
                   static_cast<float>(std::round(10*r*std::sin(angle))*.1)};
    }
    return points;
}
void fab_star_fill(const Ink& ink,std::span<const V> points,ImU32 fill,ImU32 stroke,float width){
    // At these tooth angles, the original SVG miter limit is never exceeded.
    std::array<V,32> outer{},inner{};
    const auto n=points.size();
    for(size_t i=0;i<n;++i){
        const auto a=wire_normal(points[(i+n-1)%n],points[i]);
        const auto b=wire_normal(points[i],points[(i+1)%n]);
        outer[i]=miter_point(points[i],a,b,width*.5f);
        inner[i]=miter_point(points[i],a,b,-width*.5f);
    }
    // In the opaque stars the inset fill over the stroke silhouette avoids
    // blending overlapping thick line joints and preserves the CSS contour.
    ink.poly(std::span(outer.data(),n),stroke);
    ink.poly(std::span(inner.data(),n),fill);
}
void fab(const Ink& all,const Layout& l,const Controller& c,ImU32 red){
    const auto pose=c.fab_ink();
    if(pose.scale<=0)return;
    const auto age=c.fab_age();
    const float z=pose.scale*l.fab.w/100;
    auto d=all.child(translate(l.fab.x+l.fab.w*.5f,l.fab.y+l.fab.h*.5f)*rotate(pose.angle)*scale(z,z));
    if(c.returning_fab()&&age>=580&&age<1020){
        const float t=ease(p(age-580,440));
        const float k=std::lerp(.2f,1.9f,t)*176/112;
        static const auto burst=fab_star(14,50,26);
        d.child(rotate(40*t)*scale(k,k),1-t).poly(burst,red,black,2);
    }
    static const auto ring=fab_star(12,50,38),ping=fab_star(12,50,40),face=fab_star(9,46,34);
    const float pulse=ease(p(std::fmod(std::max(0.,age-1000),2400),2400),0,0,.58f,1);
    if(age>=1000)d.child(scale(.9f+pulse*.6f,.9f+pulse*.6f)*rotate(20*pulse),.9f*(1-pulse)).poly(ping,0,red,3);
    fab_star_fill(d.child(rotate(static_cast<float>(std::fmod(age,16000)*.0225))),ring,black,white,3);
    const bool h=false,b=c.pressed.kind==K::Fab;
    auto front=d.child(rotate(b?90:h?14:0)*scale(b?.86f:h?1.12f:1,b?.86f:h?1.12f:1));
    if(h)for(int i=0;i<32;++i){const float t=i*std::numbers::pi_v<float>/16;
        front.line({44*std::cos(t),44*std::sin(t)},{44*std::cos(t+.08f),44*std::sin(t+.08f)},white,1.5f);}
    front.child(translate(4,4)).poly(face,red);
    fab_star_fill(front,face,black,white,3);
    // SVG strokes both disconnected X arms as one path. Fill their geometric
    // union per color so the crossing is rasterized/composited only once.
    constexpr std::array<V,12> x_stroke{{
        {-17.949747f,-13.f},{-13.f,-17.949747f},{0.f,-4.949747f},
        {13.f,-17.949747f},{17.949747f,-13.f},{4.949747f,0.f},
        {17.949747f,13.f},{13.f,17.949747f},{0.f,4.949747f},
        {-13.f,17.949747f},{-17.949747f,13.f},{-4.949747f,0.f}
    }};
    front.child(translate(2.5f,2.5f)).poly(x_stroke,red);
    front.poly(x_stroke,white);
    fab_labels(d,age,c.fab_label_pose());
}
void close_button(const Ink& all,const Controller& c,ImU32 red){
    const auto pose=menu_motion::close_button(c.menu_mount_age(c.sample),c.menu_speed());
    if(pose.opacity<=0)return;
    const auto m=pose.transform;
    const auto root=all.child({m.a,m.b,m.c,m.d,m.x,m.y},pose.opacity);
    const auto feedback=c.menu_close_feedback();
    const auto q=root.child(translate(1168,4)*translate(feedback.x,feedback.y)*
        rotate(feedback.angle)*scale(.72f*feedback.scale,.72f*feedback.scale));
    auto d=q.child(rotate(8));
    std::array<V,4> a{{{-38,-34},{40,-40},{34,36},{-42,32}}};
    d.child(translate(7,7)).poly(a,red);d.child(translate(3,3)).poly(a,black,black,2);d.poly(a,white,black,4);
    if(feedback.ring>0){
        constexpr std::array<V,4> ring{{{-30,-26},{32,-31},{27,28},{-33,24}}};
        constexpr float dash=6,cycle=9,half_stroke=.75f;
        float distance=0;
        for(size_t i=0;i<ring.size();++i){
            const auto start=ring[i],end=ring[(i+1)%ring.size()];
            const float length=std::hypot(end.x-start.x,end.y-start.y);
            const V tangent{(end.x-start.x)/length,(end.y-start.y)/length};
            const V normal{-tangent.y*half_stroke,tangent.x*half_stroke};
            for(float at=-std::fmod(distance,cycle);at<length;at+=cycle){
                const float lo=std::max(at,0.f),hi=std::min(at+dash,length);
                if(hi<=lo)continue;
                const V a{start.x+tangent.x*lo,start.y+tangent.y*lo},b{start.x+tangent.x*hi,start.y+tangent.y*hi};
                d.poly({{a.x+normal.x,a.y+normal.y},{b.x+normal.x,b.y+normal.y},
                    {b.x-normal.x,b.y-normal.y},{a.x-normal.x,a.y-normal.y}},alpha(black,feedback.ring));
            }
            distance+=length;
        }
    }
    const std::array<V,4> x{{{-30,-30},{-16,-22},{30,26},{14,20}}},y{{{26,-32},{18,-14},{-28,30},{-20,12}}};
    q.child(translate(4,4)).poly(x,black);q.child(translate(4,4)).poly(y,black);q.poly(x,red,black,2.5f);q.poly(y,red,black,2.5f);
    auto label=q.child(translate(14,40)*rotate(-10));label.rect({-20,-7,40,14},black);label.center({-20,-7,40,14},"CLOSE",11);
    if(c.keyboard_focused("menu.close"))focus_outline(root,menu_motion::close_box,0,1,IM_COL32(16,16,16,255));
}
void switch_control(const Ink& all,Rect r,const Controller& c,const UiState& s,F field,ImU32 red){
    const bool on=s.get(field)!=0;
    const auto i=static_cast<size_t>(field);
    const float u=p(c.sample-c.changed[i],260*c.motion);
    const float stroke=u<.4f?ease(u/.4f):ease((u-.4f)/.6f);
    const float squash=u<.4f?std::lerp(1.f,.85f,stroke):std::lerp(.85f,1.f,stroke);
    const float rise=u<.4f?std::lerp(1.f,1.12f,stroke):std::lerp(1.12f,1.f,stroke);
    const auto id=spec(field).id;
    const bool hovered=c.hover.id==id&&c.pressed.id!=id&&!c.keyboard_pressed(id);
    const auto button=all.child(translate(r.x,r.y-(hovered?2:0)));
    auto d=button.child(pivot(62,21,scale(squash,rise)));
    if(c.keyboard_focused(id))focus_outline(button,{0,0,124,42});
    const std::array<V,4> border{{{6,4},{120,0},{116,38},{0,42}}};
    if(hovered)d.child(translate(3,3)).poly(border,red);
    d.poly(border,black,white,3);
    // The keyed SVG body remounts with the new fill and shape on every toggle.
    if(on)d.poly({{62,6},{116,3},{113,35},{58,39}},red);
    else d.poly({{6,7},{62,4},{58,36},{3,38}},white);
    const float fade=ease(p(c.sample-c.changed[i],150));
    auto label=[&](float x,std::string_view str,ImU32 ink,bool active){
        const auto j=p(c.sample-c.changed[i],300*c.motion);
        const float jolt=!active||j>=1?1:(j<.3f?segment(1,1.35f,j,0,.3f):j<.6f?segment(1.35f,.92f,j,.3f,.6f):segment(.92f,1,j,.6f,1));
        d.child(pivot(x+31,21,rotate(-4)*scale(jolt,jolt))).center({x,0,62,42},str,18,ink);
    };
    const auto dim=alpha(white,.3f);
    label(0,"OFF",u==1?(on?dim:black):mix(on?black:dim,on?dim:black,fade),!on);
    label(62,on?"ON!":"ON",u==1?(on?white:dim):mix(on?dim:white,on?white:dim,fade),on);
    const auto boom=p(c.sample-c.changed[i],420*c.motion);
    if(on&&boom<1){const float b=ease(boom), z=.8f*std::lerp(.2f,1.9f,b);
        all.child(translate(r.x+108,r.y+16)*rotate(40*b)*scale(z,z),1-b).poly(star(12,48,22),red,black,3);}
}
void slider(const Ink& all,Rect r,const Controller& c,const UiState& s,F f,ImU32 red){
    const auto& spec_=spec(f);const int v=s.get(f);
    const float t=(v-spec_.min)/float(spec_.max-spec_.min);
    const bool held=c.pressed.id==spec_.id;
    const float x=r.x,y=r.y,w=r.w;
    // Stroke width is a screen-space value in the source SVG.
    const float stroke_scale=std::hypot(all.m.a,all.m.b);
    all.poly(slider_geometry::rail(r),black,white,slider_geometry::rail_stroke/stroke_scale);
    all.poly({{x,y+30},{x+w*t,y+30-t*12},{x+w*t,y+40-t*6},{x,y+40}},red);
    for(int j=0;j<=10;++j){
        const auto tick=slider_geometry::tick(r,j);
        all.line(tick.from,tick.to,j/10.f<=t?red:white,tick.stroke/stroke_scale);
    }
    const auto pose=c.slider_pose(f);
    constexpr V thumb_box{36,44}; // SVG viewport; viewBox is 40 × 48, centered meet.
    constexpr float fit=thumb_box.x/40;
    const auto base=all.child(translate(x+t*w,y+r.h/2+thumb_box.y*(.5f-.55f))*rotate(pose.angle)*
                              scale(pose.scale,pose.scale));
    const float grow=1+.1f*pose.hover;
    const auto svg=base.child(scale(grow,grow));
    const std::array<V,4> handle{{{-14,-22},{16,-16},{10,22},{-16,14}}};
    const auto art=svg.child(scale(fit,fit));
    if(pose.hover>0)svg.child(translate(3*pose.hover,2*pose.hover)*scale(fit,fit),pose.hover).poly(handle,red,red,3);
    art.poly(handle,white,black,3);art.poly({{-7,-12},{9,-8},{5,12},{-9,7}},held?red:black);
    const std::array<V,6> outline{{{12,3},{97,0},{100,38},{92,48},{8,45},{0,24}}};
    const auto box=slider_tag(r);
    const auto tag=all.child(translate(box.x,box.y));tag.child(translate(4,4)).poly(outline,red);tag.poly(outline,held?white:black,held?black:white,3);
    tag.poly({{16,38},{88,38},{87,41},{15,41}},alpha(held?black:white,held?.15f:.18f));
    tag.poly({{16,38},{16+72*t,38},{15+72*t,41},{15,41}},red);
    const auto number=std::to_string(v);
    const float number_w=tag.measure(number,26,tag.en),unit_w=tag.measure(spec_.unit,11,tag.en);
    const float left=12+(box.w-12-number_w-unit_w-2)/2;
    const auto labels=tag.child(pivot(box.w/2,box.h/2,skew(-8)));
    labels.txt({left,(box.h-6-26)/2},number,26,held?black:white);
    labels.txt({left+number_w+2,box.h-6-4-11},spec_.unit,11,red);
    if(pose.arrow_opacity>0){
        const auto mark=pose.arrow_direction<0?"▼":"▲";
        tag.txt({box.w-4-tag.measure(mark,13,tag.zh),-8},mark,13,alpha(red,pose.arrow_opacity),tag.zh);
    }
}
void graph(const Ink& d,Rect r,const Performance& m,ImU32 red){
    d.paper(r,paper,black,white,1.5f);
    const float h=r.h-6;
    for(int i=1;i<=4;++i)for(float x=r.x+5;x<r.x+r.w-8;x+=10)d.line({x,r.y+i*h/5},{x+4,r.y+i*h/5},alpha(white,.18f));
    V last{r.x+4,r.y+r.h-3},start=last;
    for(size_t i=0;i<m.history.size();++i){
        const V now{r.x+4+(r.w-8)*i/(m.history.size()-1),r.y+3+h*(1-m.history[i]/100)};
        if(i){d.poly({last,now,{now.x,start.y},{last.x,start.y}},alpha(red,.35f));d.line(last,now,red,3);d.line(last,now,white,1);}
        last=now;
    }
}
void metric(const Ink& d,Rect r,int n,const Performance& m,ImU32 red){
    const float x=r.x+r.w-20;
    if(m.real&&n>0&&n<5){
        char value[64]{};
        if(n==1){if(m.cpu<0)std::snprintf(value,sizeof(value),"N/A");else std::snprintf(value,sizeof(value),"%d%% / 1 CORE",m.cpu);}
        if(n==2){if(m.gpu_draw_ms<0)std::snprintf(value,sizeof(value),"N/A");else std::snprintf(value,sizeof(value),"%.2f MS FINAL DRAW",m.gpu_draw_ms);}
        if(n==3){if(m.memory<0)std::snprintf(value,sizeof(value),"N/A");else std::snprintf(value,sizeof(value),"%.0f MIB PSS",m.memory);}
        if(n==4){if(m.frame_p95<=0)std::snprintf(value,sizeof(value),"N/A");else std::snprintf(value,sizeof(value),"%.1f MS / %.0f HZ",m.frame_p95,m.refresh);}
        d.txt({x-d.measure(value,24,d.en),r.y+16},value,24,white);return;
    }
    if(n==0)d.txt({x-75,r.y+18},std::to_string(m.fps),64,m.fps<45?red:white,nullptr,true,2);
    else if(n==1||n==2){
        const int value=n==1?m.cpu:m.gpu;
        const auto a=d.child(translate(x-300,r.y+18)*skew(-20));a.rect({0,0,224,24},white);a.rect({3,3,218,18},black);
        a.rect({3,3,218.f*value/100,18},red);for(int i=8;i<218*value/100;i+=11)a.rect({static_cast<float>(i),3,3,18},alpha(black,.45f));
        d.txt({x-46,r.y+14},std::to_string(value)+"%",24);
    } else if(n==3){char v[32]{};std::snprintf(v,sizeof(v),"%.0f",m.memory);d.txt({x-145,r.y+13},v,33);d.txt({x-75,r.y+28},"MIB PSS",13,red);}
    else if(n==4){d.txt({x-142,r.y+16},std::to_string(m.ping)+" MS",26);const auto a=d.child(pivot(x-37,r.y+27,rotate(-6)));
        a.paper({x-75,r.y+15,75,25},paper,m.ping<60?white:m.ping<130?colors[2]:red,black);
        a.center({x-75,r.y+14,75,25},m.ping<60?"GOOD":m.ping<130?"WARN":"DANGER!",19,m.ping<130?black:white,a.bang);
    }else graph(d,{r.x+20,r.y+42,r.w-40,128},m,red);
}

void row_chinese(const Ink& d,const row_type::Atlas& atlas,Rect r,const Row& row,int i,float old_y){
    using namespace row_type;
    const auto width=atlas.widths.find(row.en);
    if(!atlas.image.texture||width==atlas.widths.end()){
        d.txt({r.x+64+d.measure(row.en,22,d.en),old_y+7},row.zh,12,alpha(white,.63f),d.zh);
        return;
    }
    const bool wide=row.style==S::Slider||(row.style==S::Metric&&i==5);
    const auto y=r.y+baseline_offset(r.h,wide);
    float x=r.x+en_start+width->second+gap;
    constexpr float ratio=size/em_pixels;
    const std::string_view text=row.zh;
    for(const char* p=text.data();p<text.data()+text.size();){
        unsigned cp=0;
        const int n=ImTextCharFromUtf8(&cp,p,text.data()+text.size());
        if(n<=0)break;
        p+=n;
        const auto found=atlas.glyphs.find(cp);
        if(found==atlas.glyphs.end())return;
        const auto g=found->second;
        const float u=static_cast<float>(g.index%columns*cell),v=static_cast<float>(g.index/columns*cell);
        const auto w=static_cast<float>(atlas.image.width),h=static_cast<float>(atlas.image.height);
        d.img({x-left*ratio,y-baseline*ratio,cell*ratio,cell*ratio},atlas.image,
              {u/w,v/h},{(u+cell)/w,(v+cell)/h},alpha(white,weight_alpha));
        x+=g.advance*size;
    }
}

void row(const Ink& d,Rect r,const Row& row_,int i,const Controller& c,const UiState& s,ImU32 red,const row_type::Atlas& font){
    const std::array<V,7> e{{{0,0},{99,4},{100,96},{40,98},{38,92},{2,100},{0,0}}};
    const std::array<V,6> o{{{1,4},{62,1.5f},{64,8},{100,0},{98,100},{0,96}}};
    const std::array<V,4> re{{{0,0},{99,4},{100,96},{2,100}}},ro{{{1,4},{100,0},{98,100},{0,96}}};
    d.paper(r.move(r.w*.006f,r.h*.07f),i%2?ro:re,red);
    d.paper(r,i%2?std::span<const V>(o):std::span<const V>(e.data(),e.size()-1),black,white,2.2f);
    const float y=row_.style==S::Slider||(row_.style==S::Metric&&i==5)?r.y+18:r.y+r.h*.5f-11;
    const std::array<V,4> badge{{{18,0},{100,0},{82,100},{0,100}}};
    d.paper({r.x+10,y,30,22},badge,red);d.center({r.x+10,y,30,22},digits(i+1),14);
    d.txt({r.x+52,y-1},row_.en,22,white,nullptr,true);
    row_chinese(d,font,r,row_,i,y);
    const float right=r.x+r.w-20;
    switch(row_.style){
    case S::Switch:switch_control(d,{right-124,r.y+12,124,42},c,s,row_.field,red);break;
    case S::Slider:slider(d,slider_track(r),c,s,row_.field,red);break;
    case S::Swatches:
        for(int k=0;k<6;++k){const float x=right-232+40*k;
            const float z=s.get(F::Color)==k?1.3f:1;
            auto a=d.child(translate(x+16,r.y+28)*rotate(k%2?8:-8)*scale(z,z));
            constexpr std::array<V,4> sw{{{10,0},{100,12},{88,100},{0,85}}};
            a.paper({-16,-16,32,32},sw,colors[k],s.get(F::Color)==k?white:black,3);
            if(c.focus.kind==K::Swatch&&c.focus.a==k&&c.keyboard_focused(c.focus.id))focus_outline(a,{-16,-16,32,32});
            if(z>1){a.rect({11,-23,13,13},black);a.line({13,-17},{16,-14},white,1.5);a.line({16,-14},{21,-20},white,1.5);}
        }break;
    case S::Dropdown:{
        const Rect a=dropdown_motion::trigger(r);
        const auto hover=c.dropdown_hover(0,c.sample);
        const auto button=d.child(translate(0,hover.y));
        if(hover.shadow&IM_COL32_A_MASK)
            button.paper(a.move(hover.shadow_offset,hover.shadow_offset),dropdown_motion::trigger_paper,hover.shadow);
        button.paper(a,dropdown_motion::trigger_paper,white);
        button.txt({a.x+16,a.y+10},targets[s.get(F::Target)],18,black);
        const auto glyph=dropdown_motion::arrow_box(a);
        const auto arrow=button.child(pivot(glyph.x+glyph.w*.5f,glyph.y+glyph.h*.5f,rotate(c.dropdown_arrow())));
        arrow.poly(dropdown_motion::arrow_outline(glyph),red);
        if(c.keyboard_focused("control.target"))focus_outline(button,a);
        break;
    }
    case S::Shortcut:{
        const auto rect=shortcut_motion::button(r);
        const auto pose=c.shortcut_hover(c.sample);
        const auto button=d.child(translate(0,pose.y));
        if(pose.shadow&IM_COL32_A_MASK)
            button.paper(rect.move(pose.shadow_offset,pose.shadow_offset),shortcut_motion::paper,pose.shadow,pose.shadow,3);
        button.paper(rect,shortcut_motion::paper,c.shortcut?red:black,white,3);
        if(c.shortcut){
            using namespace shortcut_motion;
            const auto color=alpha(white,c.shortcut_opacity());
            const float prefix_width=button.measure(waiting_prefix,font_size,button.en);
            const float x=rect.x+(rect.w-prefix_width-ellipsis_advance)*.5f;
            const float baseline=rect.y+(rect.h+(2409-674)*em_unit)*.5f;
            button.txt({x,rect.y+(rect.h-font_size)*.5f},waiting_prefix,font_size,color);
            for(const auto left:ellipsis_left)
                button.rect({x+prefix_width+left*em_unit,baseline-ellipsis_top*em_unit,
                             ellipsis_width*em_unit,(ellipsis_top-ellipsis_bottom)*em_unit},color);
        }else button.center(rect,shortcut_motion::presets.at(s.get(F::Shortcut)),shortcut_motion::font_size);
        if(c.keyboard_focused(shortcut_motion::id))focus_outline(button,rect);
        break;
    }
    case S::Metric:metric(d,r,i,s.main_monitor,red);break;
    case S::Theme:control_slab(d,{right-141,r.y+12,141,44},red,"CHANGE!",false,c.hover.id=="settings.theme");break;
    case S::Reset:control_slab(d,{right-115,r.y+12,115,44},red,"RESET",true,c.hover.id=="settings.reset");break;
    }
    if(row_.style==S::Theme||row_.style==S::Reset){
        const auto id=row_.style==S::Reset?"settings.reset":spec(row_.field).id;
        const float w=row_.style==S::Theme?141:115;
        if(c.keyboard_focused(id))focus_outline(d,{right-w,r.y+12,w,44});
    }
}

Matrix nav_matrix(nav_motion::Affine m){return {m.a,m.b,m.c,m.d,m.x,m.y};}

void title(const Ink& d,int tab,double age,float speed,float base,ImU32 red){
    const auto number=digits(tab+1);
    const Rect n{0,8,d.measure(number,88,d.en),88};
    const auto pop=page_motion::pop(n,age-base,380,speed,-4,.9f);
    d.child(nav_matrix(pop.transform),pop.opacity).txt({n.x,n.y},number,88,red,nullptr,false,1.5f);

    const Rect en{100,12,d.measure(tab_en[tab],54,d.en)+24,54};
    const auto slash=page_motion::slash(en,age-base-90,speed);
    const auto label=d.child(nav_matrix(slash.transform),slash.opacity).child(pivot(en.x+en.w/2,en.y+en.h/2,rotate(-3)));
    constexpr std::array<V,4> title_cut{{{0,6},{100,0},{97,100},{2,92}}};
    label.paper(en,title_cut,white);
    label.txt({en.x+12,en.y},tab_en[tab],54,black,nullptr,true);

    const float zh_width=d.measure(tab_zh[tab],18,d.zh);
    constexpr std::string_view motto="TAKE YOUR TIME!";
    const Rect zh{118,64,28+zh_width+8+d.measure(motto,14,d.bang),36};
    const auto stamp=page_motion::pop(zh,age-base-200,300,speed,2);
    const auto r=d.child(nav_matrix(stamp.transform),stamp.opacity);
    r.rect(zh,white);r.rect({zh.x+2,zh.y+2,zh.w-4,zh.h-4},black);
    r.txt({zh.x+14,zh.y+4},tab_zh[tab],18,white,r.zh);
    r.txt({zh.x+22+zh_width,zh.y+8},motto,14,red,r.bang);
}

V wire_normal(V a,V b){
    const float dx=b.x-a.x,dy=b.y-a.y,len=std::hypot(dx,dy);
    return len>0?V{dy/len,-dx/len}:V{};
}
V miter_point(V p,V a,V b,float radius){
    const float length=1+a.x*b.x+a.y*b.y;
    // The generated zigzag and the head never reach SVG's miter limit of 4.
    return {p.x+radius*(a.x+b.x)/length,p.y+radius*(a.y+b.y)/length};
}
void draw_nav_wire(const Ink& ink,std::span<const V> path,float width,ImU32 color){
    if(path.size()<2)return;
    std::array<V,20> outline{};
    for(size_t i=0;i<path.size();++i){
        const auto a=wire_normal(path[i?i-1:i],path[i?i:1]);
        const auto b=i+1==path.size()?a:wire_normal(path[i],path[i+1]);
        outline[i]=miter_point(path[i],a,b,width*.5f);
        outline[2*path.size()-1-i]=miter_point(path[i],a,b,-width*.5f);
    }
    ink.poly(std::span(outline.data(),2*path.size()),color);
}
void draw_nav_hop(const Ink& root,const Controller& c,ImU32 red){
    const auto from=c.nav_from();
    if(!from||*from==c.tab)return;
    const auto pose=nav_motion::hop(*from,c.tab,c.sample-c.page_at,c.menu_speed());
    const auto host=root.child(translate(-6,120));
    if(pose.dash>0&&pose.line_alpha>0){
        const auto path=nav_motion::wire(*from,c.tab,pose.dash);
        const auto line=host.child({},pose.line_alpha);
        const auto points=std::span(path.points.data(),path.count);
        draw_nav_wire(line,points,7,black);draw_nav_wire(line,points,3.5f,white);
    }
    if(pose.head_alpha>0){
        constexpr std::array<V,4> head{{{-4,-16},{22,-12},{16,16},{-10,12}}};
        std::array<V,4> border{},fill{};
        for(size_t i=0;i<head.size();++i){
            const auto a=wire_normal(head[(i+head.size()-1)%head.size()],head[i]);
            const auto b=wire_normal(head[i],head[(i+1)%head.size()]);
            border[i]=miter_point(head[i],a,b,1.5f);
            fill[i]=miter_point(head[i],a,b,-1.5f);
        }
        const auto ink=host.child(nav_matrix(pose.head),pose.head_alpha);
        ink.poly(border,black);ink.poly(fill,red);
    }
}
void draw_nav_paper(const Ink& d,int i,const nav_motion::Card& pose,ImU32 red){
    constexpr auto paper_box=nav_motion::paper_box;
    constexpr float w=paper_box.w,h=paper_box.h,inset=3;
    const auto& shape=cards[i];
    const auto active=d.child(nav_matrix(nav_motion::paper_matrix(pose)));
    const Rect face{inset,inset,w-2*inset,h-2*inset};
    active.paper(paper_box.move(11,9),shape,black);active.paper(paper_box.move(5,4),shape,white);
    active.paper(paper_box,shape,black);active.paper(face,shape,red);
    // The repeat grid and clipping trapezoid are relative to the paper, not
    // screen coordinates. Transform each dot with the same paper pose.
    constexpr float dw=w*.26f,dx=w*(1-.06f)-dw,radius=1.435f;
    constexpr std::array<V,4> halftone{{{dx+dw*.30f,0},{dx+dw,0},{dx+dw*.70f,h},{dx,h}}};
    for(float y=3.5f;y<h+radius;y+=7)for(float x=dx+3.5f;x<dx+dw+radius;x+=7){
        std::vector<V> dot;
        for(int j=0;j<16;++j){const float angle=2*std::numbers::pi_v<float>*j/16;
            dot.push_back({x+radius*std::cos(angle),y+radius*std::sin(angle)});}
        for(size_t j=0;j<halftone.size();++j)dot=cut(dot,halftone[j],halftone[(j+1)%halftone.size()]);
        active.poly(dot,alpha(black,.25f));
    }
    if(pose.glint_left+60+std::abs(std::tan(-25*rad))*face.h*.5f<=0||
       pose.glint_left-std::abs(std::tan(-25*rad))*face.h*.5f>=face.w)return;
    const auto shiny=pivot(face.x+pose.glint_left+30,h*.5f,skew(-25));
    const float x=face.x+pose.glint_left;
    std::vector<V> beam{shiny({x,face.y}),shiny({x+60,face.y}),shiny({x+60,face.y+face.h}),shiny({x,face.y+face.h})};
    std::array<V,4> clip{};
    for(size_t j=0;j<shape.size();++j)clip[j]={face.x+shape[j].x*face.w/100,face.y+shape[j].y*face.h/100};
    for(size_t j=0;j<clip.size();++j)beam=cut(beam,clip[j],clip[(j+1)%clip.size()]);
    active.poly(beam,alpha(white,.8f));
}
void draw_nav_translation(const Ink& d,ImFont* lettering,int i,bool selected){
    const float title_x=selected?64.f:52.f, title_size=selected?40.f:32.f;
    const float x=title_x+d.measure(tab_en[i],title_size,d.en)+8;
    const float y=selected?41.f:42.f, size=selected?23.f:20.f;
    if(selected)d.txt({x+3,y+3},tab_zh[i],size,black,lettering,true,0,1);
    d.txt({x,y},tab_zh[i],size,selected?white:alpha(white,.87f),lettering,true,0,1);
}
void draw_active_nav_labels(const Ink& d,int i,const nav_motion::Card& pose,ImFont* lettering){
    const auto wedge=d.child(translate(pose.wedge.x,0),pose.wedge.opacity);
    wedge.poly({{-8,37},{3,45},{-8,53}},black);
    wedge.poly({{-10,35},{1,43},{-10,51}},white);
    const auto number=d.child(nav_matrix(nav_motion::number_matrix(pose)),pose.labels[0].opacity);
    number.paper(nav_motion::number_box,nav_motion::number_clip,white);
    number.center(nav_motion::number_box,digits(i+1),30,black);
    const auto en=d.child(translate(pose.labels[1].x,0),pose.labels[1].opacity);
    en.txt({67,17},tab_en[i],40,black,nullptr,true);en.txt({64,14},tab_en[i],40,white,nullptr,true);
    const auto zh=d.child(translate(pose.labels[2].x,0),pose.labels[2].opacity);
    draw_nav_translation(zh,lettering,i,true);
}

Rect screen_enclosure(const Ink& q,Rect r,float padding){
    const V p[]={q.m({r.x,r.y}),q.m({r.x+r.w,r.y}),q.m({r.x+r.w,r.y+r.h}),q.m({r.x,r.y+r.h})};
    float left=p[0].x,right=left,top=p[0].y,bottom=top;
    for(auto v:p){left=std::min(left,v.x);right=std::max(right,v.x);top=std::min(top,v.y);bottom=std::max(bottom,v.y);}
    left=std::floor(left-padding);top=std::floor(top-padding);
    return {left,top,std::ceil(right+padding)-left,std::ceil(bottom+padding)-top};
}

template<class Draw> preview::Image isolated_layer(const Ink& q,preview::AssetLoader& assets,Rect r,float sigma,Draw draw,
    std::optional<ImVec2> adjustment={}){
    if(!assets.has_filtered_layers())return {};
    ImDrawList scratch(ImGui::GetDrawListSharedData());
    scratch._ResetForNewFrame();
    scratch.Flags=q.d.Flags;
    scratch._FringeScale=q.d._FringeScale;
    scratch.PushTextureID(q.en->ContainerAtlas->TexID);
    scratch.PushClipRect({r.x,r.y},{r.x+r.w,r.y+r.h});
    draw(Ink{scratch,q.en,q.bang,q.zh,q.m});
    scratch.PopClipRect();scratch.PopTextureID();
    const ImVec4 bounds{r.x,r.y,r.x+r.w,r.y+r.h};
    return adjustment?assets.adjusted_layer(scratch,bounds,adjustment->x,adjustment->y):assets.filtered_layer(scratch,bounds,sigma);
}

// The CSS filter is in the node's coordinate system, not the final screen
// system. Preserve the visible aperture plus the kernel support in that space.
Rect filter_input_bounds(Matrix pose,Rect clip){
    const float det=pose.a*pose.d-pose.b*pose.c;
    if(std::abs(det)<1e-6f)return {};
    const auto unproject=[&](V p){
        const float x=p.x-pose.x,y=p.y-pose.y;
        return V{(pose.d*x-pose.c*y)/det,(pose.a*y-pose.b*x)/det};
    };
    Bounds b(unproject({clip.x,clip.y}));
    for(V p:corners(clip))b.add(unproject(p));
    return {b.x0,b.y0,b.x1-b.x0,b.y1-b.y0};
}

template<class Draw> bool local_blurred_layer(const Ink& posed,preview::AssetLoader& assets,Rect input,
    float raster_scale,float blur,Draw draw){
    if(!assets.has_filtered_layers()||input.w<=0||input.h<=0||raster_scale<=0)return false;
    // Rasterization density is independent of the node's animated scale/skew.
    // Draw the unposed source at full alpha, convolve in that layer, then apply
    // the original affine and group opacity to the result exactly once.
    const auto origin=posed.m({0,0});
    const Ink source{posed.d,posed.en,posed.bang,posed.zh,translate(origin.x,origin.y)*scale(raster_scale,raster_scale)};
    const float sigma=blur*raster_scale;
    const auto bounds=screen_enclosure(source,input,std::ceil(3*sigma)+2);
    const auto filtered=isolated_layer(source,assets,bounds,sigma,[&](const Ink& ink){draw(ink,bounds);});
    if(!filtered.texture)return false;
    posed.img({(bounds.x-origin.x)/raster_scale,(bounds.y-origin.y)/raster_scale,
               bounds.w/raster_scale,bounds.h/raster_scale},filtered);
    return true;
}

Rect union_bounds(Rect a,Rect b){
    const float x=std::min(a.x,b.x),y=std::min(a.y,b.y);
    return {x,y,std::max(a.x+a.w,b.x+b.w)-x,std::max(a.y+a.h,b.y+b.h)-y};
}
void draw_nav_button(const Ink& all,const Ink& root,preview::AssetLoader& assets,Rect r,const Controller& c,int i,const nav_motion::Card& card,ImU32 red,ImFont* lettering){
    const auto pose=c.menu_nav_pose(i);
    if(pose.intro.opacity<=0)return;
    const bool on=static_cast<int>(c.tab)==i;
    const bool focus=c.focus.kind==K::Nav&&c.focus.a==i&&c.keyboard_focused(c.focus.id);
    const auto d=root.child(nav_matrix(nav_motion::button_matrix(r,pose)),pose.intro.opacity);
    const auto contents=[&](const Ink& ink){
        if(on){
            draw_nav_paper(ink,i,card,red);
            draw_active_nav_labels(ink,i,card,lettering);
        }else{
            const auto& shape=cards[i];const Rect rr{2,16,280,60};
            ink.paper(rr.move(5,4),shape,red);ink.paper(rr,shape,white);ink.paper({4,18,276,56},shape,black);
            ink.txt({6,24},digits(i+1),30,white,nullptr,true);ink.txt({52,22},tab_en[i],32,white,nullptr,true,1);
            draw_nav_translation(ink,lettering,i,false);
        }
        if(focus)focus_outline(ink,{0,0,r.w,r.h});
    };
    if(pose.shadow&IM_COL32_A_MASK){
        auto box=screen_enclosure(d,{0,0,r.w,r.h},focus?8:2);
        if(on){
            const auto p=nav_motion::paper_box;
            box=union_bounds(box,screen_enclosure(d.child(nav_matrix(nav_motion::paper_matrix(card))),{p.x,p.y,p.w+11,p.h+9},2));
            box=union_bounds(box,screen_enclosure(d.child(nav_matrix(nav_motion::number_matrix(card))),nav_motion::number_box,2));
            const auto w=nav_motion::wedge_box.move(card.wedge.x,0);
            box=union_bounds(box,screen_enclosure(d,{w.x,w.y,w.w+2,w.h+2},2));
        }
        const auto mask=isolated_layer(d,assets,box,0,[&](const Ink& ink){
            contents(ink);
            for(auto& v:ink.d.VtxBuffer)v.col|=0x00ffffffu;
        });
        const auto delta_x=pose.shadow_offset*(d.m.a+d.m.c),delta_y=pose.shadow_offset*(d.m.b+d.m.d);
        all.child({},d.opacity).img(box.move(delta_x,delta_y),mask,{0,0},{1,1},pose.shadow);
    }
    contents(d);
}

menu_motion::HeaderBoxes header_layout(ImFont* anton){
    const auto measure=[&](std::string_view s,float px){
        return anton->CalcTextSizeA(px*anton_em,1e6f,0,s.data(),s.data()+s.size()).x;
    };
    return menu_motion::header_boxes(measure("PHANTOM",menu_motion::header_title_font),measure("MENU",menu_motion::header_tag_font));
}
void paint_header_labels(const Ink& root,preview::AssetLoader& assets,double age,float speed){
    using namespace menu_motion;
    const auto boxes=header_layout(root.en);
    const auto label=[&](Rect box,const page_motion::TitlePose& pose,bool tag,auto paint){
        if(pose.opacity<=0)return;
        const auto placed=root.child(nav_matrix(header_matrix(box,pose.transform,tag)));
        if(pose.opacity<1&&assets.has_filtered_layers()){
            // CSS opacity belongs to the element including its stroke,
            // shadow or colored base, not to each overlaid glyph draw.
            const auto bounds=screen_enclosure(placed,box,8);
            const auto layer=isolated_layer(placed,assets,bounds,0,paint);
            if(layer.texture){
                Ink{root.d,root.en,root.bang,root.zh,{},root.opacity*pose.opacity}.img(bounds,layer);
                return;
            }
        }
        paint(placed.child({},pose.opacity));
    };
    label(boxes.title,header_title(age,speed),false,[&](const Ink& ink){
        ink.txt({boxes.title.x,boxes.title.y},"PHANTOM",header_title_font,white,nullptr,true,2);
    });
    label(boxes.tag,header_tag(age,speed),true,[&](const Ink& ink){
        ink.rect(boxes.tag,black);
        ink.txt({boxes.tag.x+header_tag_padding,boxes.tag.y+(header_tag_line_height-header_tag_font)*.5f},
            "MENU",header_tag_font);
    });
}
void menu_art(const Ink& root,const Layout& l,const Controller& c,const UiState& s,ImU32 red,preview::AssetLoader& assets,const row_type::Atlas& font,preview::Image shadow,ImFont* lettering){
    const double anchor=c.menu_mount_age(c.sample);
    if(shadow.texture)root.img(panel::shadow_texture,shadow);
    else for(int i=3;i>=1;--i)root.child(translate(10+i*2.f,22+i*2.f)).poly(outer,alpha(black,.12f));
    root.child(translate(16,14)).poly(outer,black);
    root.poly({{196,548},{252,560},{236,604},{182,596}},red,black,3);
    root.poly(outer,white,black,4); root.line({560,-1},{920,4},black,2);root.line({920,4},{1120,-1},black,2);
    PaneClip pane(root);
    panel_pattern(root,pane,red,anchor,assets);
    constexpr auto hr=menu_motion::header_box;
    root.paper(hr.move(8,8),slab,black,black,3);root.paper(hr,slab,red,white,3);
    std::array<V,4> hp{};for(int i=0;i<4;++i)hp[i]={hr.x+slab[i].x*hr.w*.01f,hr.y+slab[i].y*hr.h*.01f};
    dots(root,hr,hp,7,1.7f,alpha(black,.35f));
    paint_header_labels(root,assets,anchor,c.menu_speed());
    const int tab=static_cast<int>(c.tab);
    const auto page_age=c.sample-c.page_at;
    const auto pose=c.incoming_page(c.sample);
    const auto reveal=panel::reveal(c.entering(),page_age,c.menu_speed());
    const auto reveal_quad=project(root.m,reveal.polygon());
    const auto reveal_clip=reveal.active?std::span<const V>(reveal_quad):std::span<const V>{};
    const auto content=page_motion::content;
    const auto frame_layer=[&](const page_motion::Pose& page,Rect rect,std::span<const V> clip,auto paint){
        if(page.opacity<=0)return;
        const auto placed=root.child(nav_matrix(page.transform));
        const float sigma=page.blur*std::hypot(placed.m.a,placed.m.b);
        if((sigma>0||page.opacity<1)&&assets.has_filtered_layers()){
            // First rasterize the page, including its internal overflow/row
            // clips, into transparent native ImGui ink. The parent reveal
            // and frame clip are outside CSS filter and group opacity.
            const auto bounds=screen_enclosure(placed,rect,std::ceil(sigma*3)+2);
            const auto layer=isolated_layer(placed,assets,bounds,sigma,paint);
            if(layer.texture){
                const auto surface=Ink{root.d,root.en,root.bang,root.zh,{},root.opacity*page.opacity};
                pane.draw(surface,clip,{},[&](const Ink& d){d.img(bounds,layer);});
                return;
            }
        }
        pane.draw(placed.child({},page.opacity),clip,{},paint);
    };
    if(const auto prior=c.outgoing_tab()){
        const auto age=c.outgoing_page_age();
        frame_layer(page_motion::outgoing(age,c.menu_speed()),{content.x-260,content.y-80,600,244},{},[&](const Ink& d){
            title(d.child(translate(content.x,content.y)),static_cast<int>(*prior),age,c.menu_speed(),0,red);
        });
    }
    if(!reveal.empty())frame_layer(pose,{content.x-260,content.y-80,content.w+400,content.h+116},reveal_clip,[&](const Ink& page){
        title(page.child(translate(content.x,content.y)),tab,page_age,c.menu_speed(),c.entering()?400*c.menu_speed():0,red);
        const auto scroll_quad=project(page.m,corners(l.row_clip));
        PaneClip inner_clip(page,{},{});
        const auto list=rows(c.tab);
        for(size_t i=0;i<list.size();++i){
            const auto r=l.rows[i];
            const auto source_index=page_motion::source_row_index(c.tab,i);
            const auto motion=page_motion::row(r,page_age,source_index,c.entering(),c.menu_speed());
            if(motion.opacity<=0)continue;
            const auto ink=page.child(nav_matrix(motion.transform),motion.opacity);
            const auto row_clip=project(ink.m,motion.clip);
            inner_clip.draw(ink,scroll_quad,row_clip,[&](const Ink& d){row(d,r,list[i],static_cast<int>(source_index),c,s,red,font);});
        }
        // The rail is a sibling of the scrollable body, not a descendant of its overflow clip.
        if(l.scroll_max>0){
            const auto& d=page;
            const float x=l.rail.x+l.rail.w*.5f,y=l.rail.y,h=l.rail.h;
            d.rect({x-12,y,24,h},black);for(float i=y;i<y+h;i+=10)d.rect({x-1,i,2,4},alpha(white,.32f));
            const bool held=c.pressed.kind==K::Scroll;
            const float thumb=l.thumb*h/l.rail.h,off=(h-thumb)*l.rail_scroll/l.scroll_max;
            const float step=ease(p(c.sample-c.rail_release,300),.2f,1.4f,.4f,1);
            const float w=std::min(32.f,20/l.panel_scale)*(held?.84f:std::lerp(.84f,1.f,step));
            d.rect({x-w*.5f,y+off,w,thumb},white);if(!held)d.rect({x-w*.5f+2,y+off+2,w-4,thumb-4},black);
            for(int i=-1;i<=1;++i)d.rect({x-5,y+off+thumb*.5f+i*8-1.5f,10,3},held?black:white);
            if(c.keyboard_focused("menu.scroll"))focus_outline(d,l.rail,2);
        }
    });
    if(!c.entering()&&page_age<410*c.motion)pane.draw(root,{},{},[&](const Ink& d){
        // A band is a translated/skewed rectangle, clipped by the same frame as content.
        constexpr float delay[]{0,30,70},width[]{1180*.06f,1180*.22f,1180*.03f};
        const ImU32 col[]{red,black,white};
        for(int i=0;i<3;++i){
            const float u=panel::progress(page_age,c.motion,delay[i]);
            const float x=std::lerp(-640.f,1720.f,u);
            d.child(translate(x,0)*pivot(width[i]*.5f,295,skew(-22))).rect({0,-59,width[i],708},col[i]);
        }
    });
    draw_nav_hop(root,c,red);
    const auto nav_pose=nav_motion::card(page_age,290);
    const Ink surface{root.d,root.en,root.bang,root.zh};
    for(int i=0;i<4;++i)draw_nav_button(surface,root,assets,l.nav[i],c,i,nav_pose,red,lettering);
    root.child(pivot(100,562,rotate(-4))).txt({24,557},"PROTOTYPE · VIRTUAL DATA ONLY",14,alpha(white,.7f),root.bang);
    close_button(root,c,red);
}
void menu(const Ink& all,const Layout& l,const Controller& c,const UiState& s,ImU32 red,preview::AssetLoader& assets,const row_type::Atlas& font,preview::Image shadow,ImFont* lettering){
    const auto& pos=l.panel;
    const auto sheet=c.menu_sheet_at(l,c.sample);
    const float opacity=s.get(F::Opacity)/100.f*sheet.opacity;
    if(opacity<=0)return;
    const auto root=all.child(translate(pos.x,pos.y)*scale(l.panel_scale,l.panel_scale)*
        pivot(590,295,nav_matrix(sheet.transform)));
    const bool closing=c.phase==Phase::Closing;
    if((closing||opacity<1)&&assets.has_filtered_layers()){
        // The sheet animation and the user opacity are element-group alphas.
        // Paint over transparent ink first (including swipe, nav and labels),
        // then blend once onto the scene. The separate backdrop and island do
        // not belong to this group. Preserve legal overflow of the paper.
        const auto screen=ImGui::GetIO().DisplaySize;
        Rect visible{0,0,screen.x,screen.y};
        if(closing){
            constexpr Rect paper_overflow{-26,-90,1270,754};
            const auto local=shadow.texture?union_bounds(paper_overflow,panel::shadow_texture):paper_overflow;
            const auto raw=screen_enclosure(root,local,4);
            const float x=std::max(0.f,raw.x),y=std::max(0.f,raw.y);
            visible={x,y,std::min(raw.x+raw.w,screen.x)-x,std::min(raw.y+raw.h,screen.y)-y};
        }
        if(visible.w>0&&visible.h>0){
            const auto adjust=closing?std::optional(ImVec2{sheet.brightness,sheet.contrast}):std::nullopt;
            const auto layer=isolated_layer(root,assets,visible,0,[&](const Ink& d){menu_art(d,l,c,s,red,assets,font,shadow,lettering);},adjust);
            if(layer.texture){all.child({},opacity).img(visible,layer);return;}
        }
    }
    // Host fallback without isolated draw surfaces retains per-ink alpha.
    menu_art(root.child({},opacity),l,c,s,red,assets,font,shadow,lettering);
}

// Keep design metrics at their source point sizes while rasterizing atlas
// glyphs above target resolution for transformed-text coverage.
constexpr float font_raster_density=4.f;
ImFont* font(const std::filesystem::path& path,int px,const ImWchar* ranges,ImFontConfig* given=nullptr){
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in)throw std::runtime_error("unable to read local preview font");
    const int len=static_cast<int>(in.tellg());in.seekg(0);
    auto* bytes=IM_ALLOC(len);in.read(static_cast<char*>(bytes),len);
    if(!in){IM_FREE(bytes);throw std::runtime_error("font file read failed");}
    ImFontConfig config=given?*given:ImFontConfig{};
    config.RasterizerDensity=font_raster_density;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(bytes,len,static_cast<float>(px),&config,ranges);
}
}
Painter::Painter(preview::AssetLoader& l,const std::filesystem::path& assets,bool draw_background):assets_(l),draw_background_(draw_background){
    row_type_.load(l,assets);
    if(const auto path=assets/"panel-shadow.png";std::filesystem::exists(path)){
        panel_shadow_=l.image(path);
        if(!panel_shadow_.texture||panel_shadow_.width!=panel::shadow_texture.w||panel_shadow_.height!=panel::shadow_texture.h)
            throw std::runtime_error("invalid panel-shadow.png; regenerate Persona assets");
    }
    auto* fonts=ImGui::GetIO().Fonts;
    if(fonts->IsBuilt()) fonts->Clear();
    fonts->TexGlyphPadding=8;
    // The export uses Anton first, including the prime in six lines of song 5.
    // It is in the font cmap but not in ImGui's default Latin-1 glyph range.
    static constexpr ImWchar anton_ranges[]{0x0020,0x00ff,0x2032,0x2032,0};
    anton_=font(assets/"anton.ttf",48,anton_ranges);
    bangers_=font(assets/"bangers.ttf",40,fonts->GetGlyphRangesDefault());
    static ImVector<ImWchar> ranges;
    if(ranges.empty()){
        ImFontGlyphRangesBuilder builder;builder.AddRanges(fonts->GetGlyphRangesDefault());
        builder.AddText("视觉操作监控设置高亮显示方框骨骼准星距离颜色辅助瞄半径灵敏度目标模式自动快捷键菜单缩放岛最小化悬浮窗大小音乐音量透明动画速度声音反馈主题重置帧率处理器显卡内存网络延迟性能曲线所有将恢复为默认值。此无法撤销顺序循环单曲随机播放敌方帧间隔♪▲▼");
        for(int i=1;i<=5;++i){std::ifstream f(assets/("song-"+std::to_string(i)+".tsv"),std::ios::binary);std::string line;
            while(std::getline(f,line))builder.AddText(line.c_str());}
        std::ifstream catalogue(assets/"tracks.tsv",std::ios::binary);std::string item;
        while(std::getline(catalogue,item))builder.AddText(item.c_str());
        builder.BuildRanges(&ranges);
    }
    lyric_cjk_=font(assets/"music-cjk.ttf",26,ranges.Data);
    cjk_=lyric_cjk_;
    // The bundled lyric face is intentionally narrow; its cmap omits several
    // rail labels. Merge a tiny, portable TrueType subset instead of relying
    // on a Windows-only TTC path that does not exist in the Android host.
    static constexpr ImWchar rail_fallback_ranges[]{
        0x4e50,0x4e50, // 乐
        0x654c,0x654c, // 敌
        0x65b9,0x65b9, // 方
        0x6027,0x6027, // 性
        0x80fd,0x80fd, // 能
        0
    };
    ImFontConfig rail_fallback;rail_fallback.MergeMode=true;rail_fallback.DstFont=cjk_;
    font(assets/"rail-cjk-fallback.ttf",26,rail_fallback_ranges,&rail_fallback);
    // The source switcher is outside .music-type. Keep all six characters on
    // one actual Noto Sans SC Black face; merging cannot replace existing glyphs.
    static constexpr ImWchar rail_black_ranges[]{0x4e50,0x4e50,0x6027,0x6027,0x60c5,0x60c5,0x654c,0x654c,0x80fd,0x80fd,0x97f3,0x97f3,0};
    rail_black_=font(assets/"rail-black.ttf",16,rail_black_ranges);
    static constexpr ImWchar music_symbols[]{0x266a,0x266a,0};
    const std::filesystem::path symbol=L"C:/Windows/Fonts/seguisym.ttf";
    if(std::filesystem::exists(symbol))music_symbol_=font(symbol,38,music_symbols);
    ImFontConfig nav_config;
    nav_config.FontDataOwnedByAtlas=false;
    nav_config.RasterizerDensity=font_raster_density;
    nav_lettering_=fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(nav_lettering::ttf),
        sizeof(nav_lettering::ttf),24,&nav_config,nav_lettering::ranges);
    if(!anton_||!bangers_||!cjk_||!lyric_cjk_||!nav_lettering_)throw std::runtime_error("preview fonts could not be loaded");
    if(draw_background_)background_=l.image(assets/"bg.jpg");
    // The packer verifies aliases byte-for-byte. New artwork loads independently.
    std::ifstream aliases(assets/"cover-aliases.txt");
    for(int i=1;i<=5;++i){int src=i;if(!(aliases>>src)||src<1||src>i)src=i;
        covers_[i-1]=src==i?l.minified_image(assets/("cover-"+std::to_string(i)+".jpg")):covers_[src-1];}
}

namespace {
constexpr float lyric_lh=28,lyric_inset=8,lyric_text_pad=12;

struct LyricRun {std::string_view str;ImFont* font;};
struct LyricLabel {
    std::vector<LyricRun> runs;
    float size=20,width=0;
    LyricLabel(const Ink& q,std::string_view text,float fixed_size=0,bool prefer_bangers=false){
        int units=0;
        for(size_t i=0;i<text.size();){
            unsigned cp=0;
            const int step=ImTextCharFromUtf8(&cp,text.data()+i,text.data()+text.size());
            if(step<=0)break;
            units+=cp<=0xff?1:cp<=0xffff?2:4;
            ImFont* f=cp<=IM_UNICODE_CODEPOINT_MAX&&q.en->FindGlyphNoFallback(static_cast<ImWchar>(cp))?q.en:q.zh;
            if(prefer_bangers&&cp<=IM_UNICODE_CODEPOINT_MAX&&q.bang->FindGlyphNoFallback(static_cast<ImWchar>(cp)))f=q.bang;
            if(!runs.empty()&&runs.back().font==f)
                runs.back().str=std::string_view(runs.back().str.data(),runs.back().str.size()+step);
            else runs.push_back({text.substr(i,step),f});
            i+=step;
        }
        size=fixed_size>0?fixed_size:std::clamp(620.f/std::max(1,units),10.f,20.f);
        for(const auto& r:runs)width+=q.measure(r.str,size,r.font);
    }
    void draw(const Ink& q,V pos,ImU32 color,bool italic=true)const{
        // The source has no italic face. Synthesize it within each line box,
        // with the same shear origin for the Latin and fallback glyphs.
        const auto ink=q.child(translate(pos.x,pos.y)*(italic?pivot(0,size*.5f,skew(-14)):Matrix{}));
        float x=0;
        for(const auto& r:runs){ink.txt({x,0},r.str,size,color,r.font);x+=q.measure(r.str,size,r.font);}
    }
    void draw_lyric(const Ink& q,V line_top,ImU32 color)const{
        // App.tsx uses a one-em line strut (leading-none) of the primary
        // Anton face even when every glyph comes from the Music CJK fallback.
        // Chromium on Windows rounds Anton's ascender/descender to CSS px
        // before positioning its shared baseline within this line box.
        constexpr float ascender=2409.f/2048,descender=674.f/2048;
        const float baseline=std::floor((size+std::round(size*ascender)-std::round(size*descender))*.5f);
        // Chromium synthesizes the italic with a -1/4 shear about the glyph
        // baseline, not about the middle of the combined line box.
        const auto ink=q.child(translate(line_top.x,line_top.y+baseline)*Matrix{1,0,-.25f,1});
        float x=0;
        for(const auto& r:runs){
            const float em=q.em(r.font);
            const float atlas_baseline=std::round(r.font->Ascent)*size*em/r.font->FontSize;
            const float ink_offset=size*(em-1)*.5f; // undo Ink::txt's generic centering
            ink.txt({x,ink_offset-atlas_baseline},r.str,size,color,r.font);
            x+=q.measure(r.str,size,r.font);
        }
    }
};

void paint_lyric_row(const Ink& q,preview::AssetLoader& assets,Rect bounds,float width,std::string_view text,ImU32 red,const LyricRowPose& pose){
    const LyricLabel label(q,text);
    const float text_y=(lyric_lh-label.size)*.5f;
    const Rect box{0,text_y-3,std::min(label.width+2*lyric_text_pad,width-2*lyric_inset),label.size+6};
    const auto row=q.child(translate(lyric_inset,0));
    const auto paper_draw=[&](const Ink& ink){
        constexpr std::array<V,4> cut_paper{{{0,14},{100,0},{97,100},{2,88}}};
        const auto slab=ink.child(pivot(0,lyric_lh*.5f,rotate(pose.paper_angle)*scale(pose.paper_scale,1)));
        slab.paper(box.move(5,4),cut_paper,white,white,1);
        slab.paper(box,cut_paper,red,black,2.5f);
        const auto diamond=slab.child(translate(-2,lyric_lh*.5f)*rotate(45));
        diamond.rect({-4,-4,8,8},black);diamond.rect({-3,-3,6,6},white);
    };
    if(box.w>0&&pose.paper_alpha>0){
        if(pose.paper_alpha<1){
            const auto paper_texture=isolated_layer(row,assets,bounds,0,paper_draw);
            if(paper_texture.texture)Ink{row.d,row.en,row.bang,row.zh,{},row.opacity*pose.paper_alpha}.img(bounds,paper_texture);
            else paper_draw(row.child({},pose.paper_alpha));
        }else paper_draw(row);
    }
    if(pose.active)label.draw_lyric(row,{lyric_text_pad+2,text_y+2},black);
    label.draw_lyric(row,{lyric_text_pad,text_y},white);
}

void composite_lyric_mask(const Ink& q,Rect scroll,Rect bounds,preview::Image rendered){
    // Apply the mask once to the already composited row stack. This matters
    // when moving neighbors overlap inside one of the two fade bands.
    constexpr float stops[]={0,.18f,.82f,1},strength[]={0,1,1,0};
    const auto uv=[&](V p){return V{(p.x-bounds.x)/rendered.width,(p.y-bounds.y)/rendered.height};};
    q.d.PushTextureID(rendered.texture);
    for(int i=0;i<3;++i){
        const float y=scroll.y+scroll.h*stops[i],yy=scroll.y+scroll.h*stops[i+1];
        const V tl=q.m({scroll.x,y}),tr=q.m({scroll.x+scroll.w,y});
        const V br=q.m({scroll.x+scroll.w,yy}),bl=q.m({scroll.x,yy});
        const auto top=alpha(white,strength[i]*q.opacity),bottom=alpha(white,strength[i+1]*q.opacity);
        q.d.PrimReserve(6,4);
        const auto at=static_cast<ImDrawIdx>(q.d._VtxCurrentIdx);
        for(int j:{0,1,2,0,2,3})q.d.PrimWriteIdx(static_cast<ImDrawIdx>(at+j));
        q.d.PrimWriteVtx(tl,uv(tl),top);q.d.PrimWriteVtx(tr,uv(tr),top);
        q.d.PrimWriteVtx(br,uv(br),bottom);q.d.PrimWriteVtx(bl,uv(bl),bottom);
    }
    q.d.PopTextureID();
}

void paint_lyrics(const Ink& q,const Layout& l,const Controller& c,std::span<const Lyric> lines,preview::AssetLoader& assets,ImU32 red){
    const auto& motion=c.lyrics_motion();
    const auto scroll=l.music_lyrics;
    if(scroll.w>2*lyric_inset){
        // Keep the Gaussian input beyond the mask's edges. A fixed maximum
        // kernel pad for this layout avoids per-frame resizes during scrubs.
        const float z=std::hypot(q.m.a,q.m.b);
        const auto bounds=screen_enclosure(q,scroll,std::ceil(3*6*z)+2);
        const auto rows=motion.rows(c.sample);
        const auto draw_rows=[&](const Ink& scroller,bool filter){
            for(const auto& pose:rows){
                if(pose.key<0||static_cast<size_t>(pose.key)>=lines.size()||pose.opacity<=0)continue;
                const auto placement=translate(scroll.x,scroll.y+pose.y)*pivot(0,lyric_lh*.5f,scale(pose.scale,pose.scale)*skew(pose.skew));
                const auto row=scroller.child(placement,pose.opacity);
                const auto draw=[&](const Ink& ink,Rect source){
                    paint_lyric_row(ink,assets,source,scroll.w,lines[pose.key].text,red,pose);
                };
                if(filter){
                    if(pose.blur>0&&local_blurred_layer(row,assets,filter_input_bounds(placement,scroll),z,pose.blur,draw))continue;
                    // Even without blur, keep the row's paper/text group opacity.
                    const auto tex=isolated_layer(row,assets,bounds,0,[&](const Ink& ink){draw(ink,bounds);});
                    if(tex.texture){Ink{row.d,row.en,row.bang,row.zh,{},row.opacity}.img(bounds,tex);continue;}
                }
                draw(row,bounds);
            }
        };
        const auto texture=isolated_layer(q,assets,bounds,0,[&](const Ink& scroller){draw_rows(scroller,true);});
        if(texture.texture)composite_lyric_mask(q,scroll,bounds,texture);
        else{
            q.d.PushClipRect(q.m({scroll.x,scroll.y}),q.m({scroll.x+scroll.w,scroll.y+scroll.h}),true);
            draw_rows(q,false);q.d.PopClipRect();
        }
    }
    const auto card=l.music_lyric_meta;
    const auto slip=q.child(translate(card.x,card.y)*pivot(card.w*.5f,card.h*.5f,rotate(-3)));
    constexpr std::array<V,4> corners{{{8,0},{100,4},{92,100},{0,96}}};
    const Rect box{0,0,card.w,card.h};
    slip.paper(box.move(4,4),corners,red,red,1);
    slip.paper(box,corners,white,black,2.5f);
    constexpr float mark_size=10,mark_height=14,mark_top=6;
    const float mark_width=slip.measure("LINE",mark_size,slip.bang)+12+4*.04f*mark_size;
    const auto mark=slip.child(pivot(card.w*.5f,mark_top+mark_height*.5f,rotate(-4)));
    const Rect mark_box{(card.w-mark_width)*.5f,mark_top,mark_width,mark_height};
    mark.rect(mark_box,black);mark.center(mark_box,"LINE",mark_size,white,mark.bang);
    const auto digits=[](int n){return (n<10?"0":"")+std::to_string(n);};
    constexpr float count_top=mark_top+mark_height+4,count_size=34;
    const auto jolt=motion.counter_transform(c.sample);
    slip.child(pivot(card.w*.5f,count_top+count_size*.5f,scale(jolt.x,jolt.x)*rotate(jolt.y)))
        .center({0,count_top,card.w,count_size},digits(motion.current()+1),count_size,black,nullptr,true);
    slip.center({0,count_top+count_size,card.w,10},"OF "+digits(motion.total()),10,alpha(black,.5f));
    const auto levels=motion.segment_levels(c.sample);
    constexpr float gap=3,w=6,h=8;
    const float x=(card.w-(levels.size()*w+(levels.size()-1)*gap))*.5f,y=card.h-8-h;
    for(size_t i=0;i<levels.size();++i){
        const Rect r{x+i*(w+gap),y,w,h};
        // Legacy CSS colors interpolate in premultiplied sRGB; convert
        // back to straight RGB for ImGui's blend state.
        const float a=std::lerp(LyricsMotion::inactive_segment_alpha,1.f,levels[i]);
        const auto c=alpha(mix(black,red,levels[i]/a),a);
        slip.child(pivot(r.x+r.w*.5f,r.y+r.h*.5f,skew(-20))).rect(r,c);
    }
}
}

// The procedural ImGui layer is built flat, then sampled as one surface.
// Draw-list UVs are affine, so a fine grid represents the CSS projective plane
// without baking any UI frames into the asset folder or distorting hit tests.
static void draw_content_layer(const Ink& q,Rect bounds,preview::Image image,const island_content::Projection& pose){
    const auto point=[&](V screen){
        // The root island Ink is an unrotated logical-to-screen scale.
        return q.m(pose.map({(screen.x-q.m.x)/q.m.a,(screen.y-q.m.y)/q.m.d}));
    };
    if(pose.perspective_y==0){
        Ink screen{q.d,q.en,q.bang,q.zh,{},q.opacity};
        const auto p=point({bounds.x,bounds.y});
        screen.img({p.x,p.y,bounds.w,bounds.h},image);
        return;
    }
    constexpr float cell=10;
    const int nx=std::max(1,int(std::ceil(bounds.w/cell))),ny=std::max(1,int(std::ceil(bounds.h/cell)));
    // Reserve a row at a time so the standard ImGui 16-bit VtxOffset path
    // remains valid if other UI already occupied most of this draw command.
    q.d.PushTextureID(image.texture);
    for(int y=0;y<ny;++y){
        const float top=float(y)/ny, bottom=float(y+1)/ny;
        q.d.PrimReserve(6*nx,2*(nx+1));
        const auto base=q.d._VtxCurrentIdx;
        for(int i=0;i<nx;++i){
            const auto a=base+2*i,b=a+1,c=a+2,d=a+3;
            for(auto v:{a,c,d,a,d,b})q.d.PrimWriteIdx(static_cast<ImDrawIdx>(v));
        }
        const auto color=alpha(white,q.opacity);
        for(int i=0;i<=nx;++i){
            const float x=float(i)/nx;
            for(float v:{top,bottom})q.d.PrimWriteVtx(point({bounds.x+x*bounds.w,bounds.y+v*bounds.h}),{x,v},color);
        }
    }
    q.d.PopTextureID();
}

// SVG authored in a fixed viewBox, including its stroke. Transform the
// complete stroke geometry non-uniformly, not a uniform thin screen line.
static void perf_plot(const Ink& q,Rect rect,const Performance& m,bool expanded,ImU32 red){
    if(rect.w<=0||rect.h<=0)return;
    const float w=expanded?200.f:100.f,h=expanded?40.f:20.f;
    const size_t n=expanded?m.history.size():20;
    const auto local=q.child(translate(rect.x,rect.y)*scale(rect.w/w,rect.h/h));
    std::vector<V> samples; samples.reserve(n);
    for(size_t i=0;i<n;++i){
        const float value=m.history[m.history.size()-n+i];
        const float d=std::isfinite(value)?std::clamp(value,0.f,100.f):0.f;
        samples.push_back({expanded?w*i/(n-1):i*5.26f,h*(1-d/100.f)});
    }
    if(expanded){
        std::vector<V> area; area.reserve(n+2); area.push_back({0,h});
        area.insert(area.end(),samples.begin(),samples.end());area.push_back({w,h});
        local.poly(area,alpha(red,.35f));
    }
    constexpr float half=1.25f;
    const auto normal=[](V a,V b){const float x=b.x-a.x,y=b.y-a.y,l=std::hypot(x,y);return V{-y/l,x/l};};
    std::vector<V> stroke(2*n);
    for(size_t i=0;i<n;++i){
        const auto a=normal(samples[i?i-1:0],samples[i?i:1]);
        const auto b=i+1<n?normal(samples[i],samples[i+1]):a;
        const float len=half/std::max(.25f,1+a.x*b.x+a.y*b.y);
        const V p=samples[i],o{(a.x+b.x)*len,(a.y+b.y)*len};
        stroke[i]={p.x+o.x,p.y+o.y};stroke[2*n-1-i]={p.x-o.x,p.y-o.y};
    }
    const std::array<V,4> mask{{{0,0},{w,0},{w,h},{0,h}}};
    for(size_t i=0;i<mask.size();++i)stroke=cut(stroke,mask[i],mask[(i+1)%mask.size()]);
    local.poly(stroke,red);
}
static void draw_perf(const Ink& q,const perf_geometry::Sheet& g,const Performance& m,PerfPose pose,bool expanded,ImU32 red){
    using namespace perf_geometry;
    const auto fps=std::to_string(m.fps),ping=ping_label(m,expanded);
    const auto col=m.fps<45?red:white;
    if(!expanded){
        q.txt({g.fps.x,g.fps.y},fps,24,col,q.en,true);
        q.center(g.title,"FPS",12,alpha(white,.6f),q.bang);
        q.center(g.ping,ping,12);
        perf_plot(q,g.plot,m,expanded,red);
        for(int i=0;i<3;++i){
            const Rect r{g.marks.x,g.marks.y+i*9,g.marks.w,6};
            q.child(pivot(r.x+3,r.y+3,rotate(45))).rect(r,i==2?red:alpha(white,.3f));
        }
        return;
    }
    q.txt({g.title.x,g.title.y},"FRAME RATE",14,red,q.bang);
    const auto f=q.child(pivot(g.fps.x+g.fps.w*.5f,g.fps.y+g.fps.h*.5f,
        rotate(pose.fps_angle)*scale(pose.fps_scale,pose.fps_scale)));
    f.txt({g.fps.x,g.fps.y},fps,60,col,q.en,true,.5f);
    const auto badge=q.child(pivot(g.ping.x+g.ping.w*.5f,g.ping.y+g.ping.h*.5f,rotate(ping_angle)));
    badge.rect(g.ping,white);badge.center(g.ping,ping,11,black);
    const auto values=perf_geometry::values(m);
    for(size_t i=0;i<g.rows.size();++i){
        const auto& r=g.rows[i];
        char draw[32]="N/A";if(m.gpu_draw_ms>=0)std::snprintf(draw,sizeof(draw),"%.2fms",m.gpu_draw_ms);
        const auto value=m.real?(i==0?(m.cpu<0?std::string("N/A"):std::to_string(m.cpu)+"%"):
            i==1?std::string(draw):
            m.memory<0?std::string("N/A"):std::to_string(static_cast<int>(std::round(m.memory)))+"M"):
            std::to_string(values[i])+"%";
        q.txt({r.label.x,r.label.y+2},labels[i],12);
        q.txt({r.value.x+r.value.w-q.measure(value,12,q.en),r.value.y+2},value,12);
        const auto bar=q.child(pivot(r.bar.x+r.bar.w*.5f,r.bar.y+r.bar.h*.5f,skew(-25)));
        bar.rect(r.bar,alpha(white,.15f));
        bar.rect({r.bar.x,r.bar.y,r.bar.w*pose.fill[i],r.bar.h},red);
    }
    perf_plot(q,g.plot,m,expanded,red);
}

namespace {
// Inline paths from the exported playback button, expressed in its 24px viewBox.
void mode_paths(const Ink& icon,PlaybackMode mode){
    const auto stroke=[&](std::initializer_list<V> path){draw_nav_wire(icon,{path.begin(),path.size()},2,white);};
    if(mode==PlaybackMode::Mix){
        stroke({{3,5},{6,5},{18,19},{21,19}});stroke({{17,15},{21,19},{17,23}});
        stroke({{3,19},{6,19},{10,14}});stroke({{14,10},{18,5},{21,5}});stroke({{17,1},{21,5},{17,9}});
    }else{
        stroke({{4,10},{4,6},{20,6},{16,2}});stroke({{20,14},{20,18},{4,18},{8,22}});
        stroke({{20,6},{16,10}});stroke({{4,18},{8,14}});
        if(mode==PlaybackMode::One){stroke({{10,11},{12,10},{12,15}});stroke({{10,15},{14,15}});}
    }
}
void draw_mode(const Ink& q,Rect r,const Controller& c,PlaybackMode mode,preview::AssetLoader& assets,ImU32 red){
    const auto feedback=c.mode_feedback(c.sample);
    const auto a=c.mode_scale();
    const auto b=q.child(translate(0,feedback.y)*pivot(r.x+r.w*.5f,r.y+r.h*.5f,scale(a,a)));
    const auto tag=std::array<std::string_view,3>{"LOOP","ONE","MIX"}[static_cast<int>(mode)];
    const auto draw=[&](const Ink& ink){
        constexpr std::array<V,4> corners{{{4,10},{100,0},{96,100},{0,90}}};
        const Rect paper{r.x+4,r.y+4,r.w-8,r.h-8};
        ink.paper(paper.move(3,3),corners,red,black);ink.paper(paper,corners,black,white);
        // CSS .f-bang adds .04em; the bundled Bangers GPOS pair L/O
        // contributes -22/1000 em. The flex group uses these same advances.
        constexpr float tag_size=11.f, letter_space=.04f*tag_size, kern_lo=-.022f*tag_size;
        float tag_width=0;
        for(size_t i=0;i<tag.size();++i){
            tag_width+=ink.measure(tag.substr(i,1),tag_size,ink.bang)+letter_space;
            if(i+1<tag.size()&&tag[i]=='L'&&tag[i+1]=='O')tag_width+=kern_lo;
        }
        const float x=r.x+(r.w-(20+6+tag_width))*.5f;
        const float mid=r.y+r.h*.5f;
        const auto jolt=c.mode_jolt();
        const auto icon=ink.child(translate(x,mid-10)*pivot(10,10,rotate(jolt.y)*scale(jolt.x,jolt.x))*scale(20.f/24,20.f/24));
        mode_paths(icon,mode);
        float tag_x=x+26;
        for(size_t i=0;i<tag.size();++i){
            const auto glyph=tag.substr(i,1);
            ink.txt({tag_x,mid-tag_size*.5f},glyph,tag_size,white,ink.bang);
            tag_x+=ink.measure(glyph,tag_size,ink.bang)+letter_space;
            if(i+1<tag.size()&&tag[i]=='L'&&tag[i+1]=='O')tag_x+=kern_lo;
        }
        if(c.keyboard_focused("music.mode"))focus_outline(ink,r);
    };
    if(feedback.shadow&IM_COL32_A_MASK){
        const auto box=screen_enclosure(b,r,8);
        const auto mask=isolated_layer(b,assets,box,0,draw);
        const auto offset=feedback.shadow_offset;
        Ink{b.d,b.en,b.bang,b.zh,{},b.opacity}.img(box.move(offset*(b.m.a+b.m.c),offset*(b.m.b+b.m.d)),mask,{0,0},{1,1},feedback.shadow);
    }
    draw(b);
}
void compact_lyrics(const Ink& q,Rect box,const Controller& c,std::span<const Lyric> lines,ImFont* lyric_cjk,preview::AssetLoader& assets){
    if(box.w<=0)return;
    const Ink glyphs{q.d,q.en,q.bang,lyric_cjk,q.m,q.opacity};
    const std::array<V,4> corners{{{box.x,box.y},{box.x+box.w,box.y},{box.x+box.w,box.y+box.h},{box.x,box.y+box.h}}};
    const std::array<std::array<V,3>,2> triangles{{{corners[0],corners[1],corners[2]},{corners[0],corners[2],corners[3]}}};
    PaneClip parent(glyphs,corners,triangles);
    parent.draw(glyphs,{},{},[&](const Ink& g){
        const float z=std::hypot(g.m.a,g.m.b);
        for(const auto& pose:c.compact_lyrics().rows(c.sample)){
            if(pose.index<0||size_t(pose.index)>=lines.size()||pose.opacity<=0||lines[pose.index].text.empty())continue;
            const auto placement=translate(box.x,box.y+pose.y)*pivot(box.w*.5f,box.h*.5f,scale(1,pose.scale_y)*skew(pose.skew));
            const auto row=g.child(placement,pose.opacity);
            const auto draw=[&](const Ink& b,Rect){LyricLabel(b,lines[pose.index].text,14).draw_lyric(b,{0,(box.h-14)*.5f},white);};
            if(pose.blur>0&&local_blurred_layer(row,assets,filter_input_bounds(placement,box),z,pose.blur,draw))continue;
            draw(row,{});
        }
    });
}
}
static void draw_music_directory(const Ink& q,const Layout& l,const Controller& c,int track,preview::AssetLoader& assets,ImU32 red){
    const Rect clip=l.music_directory;
    const std::array<V,4> corners{{{clip.x,clip.y},{clip.x+clip.w,clip.y},{clip.x+clip.w,clip.y+clip.h},{clip.x,clip.y+clip.h}}};
    const std::array<std::array<V,3>,2> triangles{{{corners[0],corners[1],corners[2]},{corners[0],corners[2],corners[3]}}};
    PaneClip wrapper(q,corners,triangles);
    const float progress=c.song_motion_progress();
    const float roll=28*c.song_motion_direction()*(1-progress);
    wrapper.draw(q,{},{},[&](const Ink& host){
        for(int i=0;i<3;++i){
            const auto r=l.music_slots[i];
            const auto pose=c.directory_slot(i,track,c.sample);
            const float z=i==1?1.15f:1.f;
            const auto b=host.child(translate(0,pose.translate_y)*pivot(r.x+r.w*.5f,r.y+r.h*.5f,skew(-20)*scale(z,z)),pose.opacity);
            const bool focus=c.keyboard_focused("music.track."+std::to_string(track+i-1));
            const auto draw=[&](const Ink& ink,Rect){
                const auto tile=ink.child(translate(roll,0),std::lerp(.25f,1.f,progress));
                tile.rect(r,black);
                tile.rect({r.x+2,r.y+2,r.w-4,r.h-4},i==1?red:white);
                if(focus)focus_outline(ink,r);
            };
            if(pose.blur>0){
                auto bounds=union_bounds(r,r.move(roll,0));
                if(focus)bounds=union_bounds(bounds,{r.x-6,r.y-6,r.w+12,r.h+12});
                const float density=std::hypot(host.m.a,host.m.b);
                if(local_blurred_layer(b,assets,bounds,density,pose.blur,draw))continue;
            }
            draw(b,{});
        }
    });
}
namespace {
constexpr std::array<V,4> cover_cut{{{0,8},{100,0},{92,100},{5,94}}},title_cut{{{0,8},{100,0},{97,100},{2,92}}};
std::array<V,4> fit_cut(Rect box,std::array<V,4> cut){
    for(auto& v:cut)v={box.x+box.w*v.x*.01f,box.y+box.h*v.y*.01f};
    return cut;
}
template<class Draw> void music_group(const Ink& q,Rect box,float opacity,preview::AssetLoader& assets,Draw draw){
    if(opacity<=0)return;
    if(opacity<1){
        const auto bounds=screen_enclosure(q,box,2);
        const auto layer=isolated_layer(q,assets,bounds,0,draw);
        if(layer.texture){Ink{q.d,q.en,q.bang,q.zh,{},q.opacity*opacity}.img(bounds,layer);return;}
    }
    draw(q.child({},opacity));
}
void draw_cover(const Ink& out,Rect box,preview::Image image,const Track& track,const Controller& c,
                bool playing,preview::AssetLoader& assets,ImFont* symbol,ImU32 red){
    const bool small=box.w<50;
    const float inset=small?2.f:3.f,shadow=small?2.f:4.f;
    const auto pose=c.music_cover_pose();
    const auto q=out.child(translate(box.x+pose.x,box.y)*pivot(box.w*.5f,box.h*.5f,
        rotate(-5+pose.angle)*scale(pose.scale,pose.scale)));
    music_group(q,{-4,-19,box.w+25,box.h+25},pose.opacity,assets,[&](const Ink& q){
        const Rect outer{0,0,box.w,box.h},inner{inset,inset,box.w-2*inset,box.h-2*inset};
        q.paper(outer.move(shadow,shadow),cover_cut,red);
        q.paper(outer,cover_cut,white);
        const auto clip=project(q.m,fit_cut(inner,cover_cut));
        const auto parent=project(q.m,fit_cut(outer,cover_cut));
        const float zoom=small?2.2f:1.35f;
        const float drift=c.cover_drift();
        const V focus{track.focus_x,track.focus_y};
        const float unit=std::max(inner.w/std::max(1,image.width),inner.h/std::max(1,image.height));
        const float iw=unit*std::max(1,image.width),ih=unit*std::max(1,image.height);
        const Rect art{inner.x+(inner.w-zoom*iw)*focus.x-inner.w*.04f*drift,
                       inner.y+(inner.h-zoom*ih)*focus.y+inner.h*.03f*drift,iw*zoom,ih*zoom};
        PaneClip pane(q,{},{});
        pane.draw(q,clip,parent,[&](const Ink& a){a.rect(inner,black);a.img(art,image);});
        if(!small){
            // Multiplying the opaque cover by the opaque stripe is equivalent to
            // drawing the same texels tinted by RGB inside the rotated stripe.
            const Rect stripe{inner.x-8,inner.y+inner.h-20,inner.w*1.4f,12};
            const auto stripe_cut=project(q.m*pivot(stripe.x+stripe.w*.5f,stripe.y+6,rotate(-12)),corners(stripe));
            pane.draw(q,clip,stripe_cut,[&](const Ink& a){a.img(art,image,{0,0},{1,1},red);});
            // Black multiply at 20% group alpha is ordinary black at 20% alpha
            // over an opaque image. Geometric dots approximate the CSS stop ramp.
            pane.draw(q,clip,parent,[&](const Ink& a){
                for(float y=inner.y+3.5f;y<inner.y+inner.h;y+=7)
                    for(float x=inner.x+3.5f;x<inner.x+inner.w;x+=7)
                        a.d.AddCircleFilled(a.m({x,y}),1.435f*std::hypot(a.m.a,a.m.b),alpha(black,.2f*a.opacity),12);
            });
            if(playing){
                const auto mark=q.child(translate(box.w-2,2)*rotate(c.cover_star_angle())*scale(.28f,.28f));
                std::array<V,16> points{};
                for(size_t i=0;i<points.size();++i){
                    const float angle=float(i)*std::numbers::pi_v<float>/8;
                    const float r=i%2?26.f:48*(.85f+((i*7)%5)*.05f);
                    points[i]={std::round(std::cos(angle)*r*10)/10,std::round(std::sin(angle)*r*10)/10};
                }
                mark.poly(points,black,white,6);
                if(symbol)mark.center({-50,-28,100,38},"♪",38,red,symbol);
            }
        }
    });
}
void draw_eq(const Ink& q,Rect box,int count,const Controller& c,ImU32 red){
    for(int i=0;i<count;++i){
        const auto pose=c.equalizer_pose(i);
        q.child(translate(box.x+7*i,box.y+box.h)*skew(pose.skew)*scale(1,pose.scale_y))
            .rect({0,-box.h,4,box.h},red);
    }
}
constexpr std::string_view ellipsis="…";
std::string clipped_title(const Ink& text,std::string_view title,float font_size,float max_width,bool bang=false){
    if(LyricLabel(text,title,font_size,bang).width<=max_width)return std::string(title);
    if(LyricLabel(text,ellipsis,font_size,bang).width>max_width)return {};
    size_t end=title.size();
    while(end){
        do --end; while(end&&(static_cast<unsigned char>(title[end])&0xc0)==0x80);
        const auto result=std::string(title.substr(0,end))+std::string(ellipsis);
        if(LyricLabel(text,result,font_size,bang).width<=max_width)return result;
    }
    return std::string(ellipsis);
}
}
float Painter::compact_lyric_advance(const UiState& s) const {
    const auto& lines=s.lyrics.at(s.player.track);
    const auto i=lyric_at(lines,s.player.position);
    if(i<0)return 0;
    const Ink ink{*ImGui::GetBackgroundDrawList(),anton_,bangers_,lyric_cjk_};
    return LyricLabel(ink,lines[i].text,14).width;
}

static void draw_island(const Ink& d,const Layout& l,const Controller& c,const UiState& s,std::span<const preview::Image> covers,preview::AssetLoader& assets,ImFont* lyric_cjk,ImFont* music_symbol,ImFont* rail_black,ImU32 red){
    const auto ir=l.island;const float z=l.island_scale,w=ir.w/z,h=ir.h/z;
    const int app=static_cast<int>(c.island);
    const float reveal=c.shell.visibility.value(c.sample);if(reveal<=.001f)return;
    const auto root=d.child(translate(ir.x,ir.y-(1-reveal)*ir.h*.6f)*pivot(ir.w*.5f,0,scale(.80f+.20f*reveal,.45f+.55f*reveal))*scale(z,z),reveal);
    const auto shape=[&](float hh){return island_geometry::silhouette(w,hh,std::min(10.f,h*.22f));};
    const auto title=[&](const Ink& q,std::string_view t,V p,float px,ImU32 color=white){q.txt(p,t,px,color,q.bang);};
    const auto& player=s.player;const int track=std::clamp(player.track,0,4);const auto& song=s.tracks[track];
    const auto& m=s.island_monitor;
    const auto perf=app==2?perf_geometry::layout(w,h,m,c.expanded):perf_geometry::Sheet{};
    const double now=c.scrub?c.preview_seek:player.position;
    auto icon=[&](const Ink& q,int i,V at){
        const auto b=q.child(translate(at.x,at.y));
        if(i==0){ b.img({0,0,22,22},covers[track]);b.poly({{0,0},{22,0},{22,22},{0,22}},0,white,2);}
        else if(i==1){b.poly({{4,3},{16,2},{17,11},{13,16},{7,16},{3,11}},white);b.poly({{6,8},{9,8.5f},{8,11}},red);b.poly({{14,8},{11,8.5f},{12,11}},red);b.line({8,13},{12,13},black);}
        else b.poly({{11,1},{3,12},{9,12},{7,19},{16,8},{10,8}},red,white,1);};
    const auto deck=c.deck_pose();
    for(int k : {1,0}){
        const auto& card=deck[k];const int i=card.app;const auto t=card.transform;
        if(card.opacity<=0)continue;
        const auto q=root.child(translate(t.x,t.y)*pivot(0,island_deck::origin_y,rotate(t.angle)*scale(t.scale,t.scale)),card.opacity);
        const bool near=card.slot==1;
        q.poly(island_deck::outline(w),near?red:white,near?white:black,island_deck::stroke);
        const float side=i==0?26.f:24.f;
        // Top-centered flex column: -4px icon margins, 2px gap, 9px line box.
        const float y=(island_deck::height-(side-8+2+9))*.5f;
        const auto stamp=q.child(translate(w-6-side,y-4)*pivot(side*.5f,side*.5f,scale(.7f,.7f)));
        if(i==0){
            const auto art=stamp.child(pivot(side*.5f,side*.5f,rotate(-6)));
            art.rect({0,0,side,side},white);art.img({2,2,side-4,side-4},covers[track]);
        }else icon(stamp.child(scale(side/20,side/20)),i,{0,0});
        q.center({w-6-side,y+side-6,side,9},app_stamps[i],9,near?white:black,d.bang);
    }
    if(c.expanded){
        using namespace island_rail;
        const auto pose=c.island_rail_pose();
        // Rail is painted below the primary surface, as are its transformed hits.
        const auto rail=root.child({1,0,pose.shear,1,w+left+pose.slide_x-pose.shear*height*.5f,top},pose.opacity);
        rail.child(translate(shadow_offset,shadow_offset)).poly(outline,alpha(black,.6f));
        rail.poly(outline,black,white,stroke_width);
        const float aim=c.rail_slot.value(c.sample,.3f,1.7f,.5f,1);
        const float burst=p(c.sample-c.island_rail_selection_at(),300);
        const bool first=burst<.5f;
        const float spring=ease(first?burst*2:burst*2-1,.2f,1.4f,.4f,1);
        const auto paper=rail.child(translate(-10,aim)*pivot(84,30,
            scale(std::lerp(first?.5f:1.12f,first?1.12f:1.f,spring),1)*skew(std::lerp(first?-20.f:6.f,first?6.f:0.f,spring))));
        paper.child(translate(5,4)).poly(slash,white);
        paper.poly(slash,red,black,3);
        paper.poly({{0,28},{-10,30},{0,36}},red);
        for(int i=0;i<3;++i){
            const auto b=pose.buttons[i];
            const auto item=rail.child(translate(0,i*slot_height+b.y)*pivot(width*.5f,slot_height*.5f,scale(b.scale,b.scale)));
            const float side=i==0?26.f:24.f, y=(slot_height-side-2.f-10.f)*.5f;
            const float pop=.8f+.3f*b.selected;
            const auto orb=item.child(translate((width-side)*.5f-6*b.selected,y)*pivot(side*.5f,side*.5f,
                rotate(-8*b.selected)*scale(pop,pop)));
            if(i==0){const auto art=orb.child(pivot(side*.5f,side*.5f,rotate(-6)));
                art.rect({0,0,side,side},white);art.img({2,2,side-4,side-4},covers[track]);}
            else icon(orb.child(scale(side/20,side/20)),i,{0,0});
            // Source flex column: 2px gap, 10px line-height, 900 weight.
            item.center({i==app?-6.f:0.f,y+side+2,width,10},i==0?"音乐":i==1?"敌情":"性能",10,
                alpha(white,.5f+.5f*b.selected),rail_black);
        }
    }
    const auto jelly=c.jelly.pose(c.sample);
    const auto a=root.child(pivot(w*jelly.anchor,h*.5f,scale(jelly.x,jelly.y)));
    const auto cues=[&]{
        if(c.expanded||jelly.cue<=0)return;
        for(int dir:{-1,1})for(int shadow:{1,0}){
            float x=(dir<0?12:w-14)+dir*jelly.offset+shadow,y=h*.5f+shadow;
            auto color=alpha(shadow?black:white,jelly.cue);
            a.line({x,y-5},{x+dir*5,y},color,2);a.line({x+dir*5,y},{x,y+5},color,2);
        }
    };
    const auto ps=shape(h);
    a.child(translate(7,6)).poly(ps,red);
    a.poly({{w*.55f,h},{w-8,h-2},{w+4,h+9},{w*.6f,h+11}},black);
    a.poly(ps,IM_COL32(22,22,22,255));
    const float grain=static_cast<float>(std::fmod(c.sample/7000,1));
    dots(a,{2,4,w-3,h-6},ps,7,1.8f,alpha(black,.67f),std::fmod(3-grain*24,7.f),std::fmod(2+grain*16,7.f));
    a.poly({{w*.78f,0},{w*.78f+7,0},{w*.78f-h*.45f+7,h-3},{w*.78f-h*.45f,h-3}},alpha(red,.85f));
    a.poly(ps,0,white,3);
    for(size_t i=0;i<ps.size();++i){const auto x=ps[i],y=ps[(i+1)%ps.size()];const float len=std::hypot(y.x-x.x,y.y-x.y);
        if(len<12)continue;
        for(float t=4;t<len-8;t+=14){const auto v=[&](float k){return V{std::lerp(x.x,y.x,k/len)+(x.x<w/2?3.f:-3.f),std::lerp(x.y,y.y,k/len)+(x.y<h/2?4.f:-4.f)};};a.line(v(t),v(t+7),alpha(red,.65f));}}
    a.poly({{8,-7},{46,-9},{43,1},{6,2}},red,black,1.5f);a.poly({{12,-5},{15,-6},{14,0},{11,0}},white);
    a.poly({{w-18,-10},{w-6,-4},{w-15,-2}},white);
    const auto paint_content=[&](const Ink& q){
        if(!c.expanded){
            if(app==1)for(int i=0;i<3;++i)q.child(translate(w-18,12+11*i)*rotate(45)).rect({-2,-2,4,4},i==app?red:alpha(white,.3f));
            if(app==0){
                // flex: 12px left, 30px cover, 12px gaps; EQ = 5*4+4*3,
                // marks = 6px + 4px margin, 16px right. The text flexes between them.
                const float mark_x=w-16-6, eq_x=mark_x-4-12-32;
                const Rect line{54,(h-9-19)*.5f+9,eq_x-12-54,19};
                draw_cover(q,{12,(h-30)*.5f,30,30},covers[track],song,c,player.playing,assets,music_symbol,red);
                if(line.w>0){
                    const auto jolt=c.compact_title_pose();
                    const Rect title_box{line.x,line.y-9,line.w,9};
                    const auto matrix=pivot(title_box.x+title_box.w*.5f,title_box.y+4.5f,rotate(jolt.y)*scale(jolt.x,jolt.x));
                    const Ink glyphs{q.d,q.en,q.bang,lyric_cjk,q.m*matrix,q.opacity};
                    const auto label=clipped_title(glyphs,song.title,9,line.w,true);
                    PaneClip pane(glyphs,{},{});
                    pane.draw(glyphs,project(glyphs.m,corners(title_box)),{},[&](const Ink& text){
                        LyricLabel(text,label,9,true).draw(text,{title_box.x,title_box.y},red,false);
                    });
                }
                compact_lyrics(q,line,c,s.lyrics[track],lyric_cjk,assets);
                draw_eq(q,{eq_x,(h-18)*.5f,32,18},5,c,red);
                for(int i=0;i<3;++i)q.child(translate(mark_x+3,h*.5f+(i-1)*9)*rotate(45)).rect({-3,-3,6,6},i==app?red:alpha(white,.3f));
            }
            else if(app==1){title(q,"ENEMY TEAM",{15,8},12,red);int alive=0,ults=0;
                for(int i=0;i<5;++i){const auto& f=s.foes[i];alive+=!f.respawn;ults+=f.cooldown[2]==0;
                    q.child(translate(26+i*16.f,27)*rotate(45)).rect({-4,-4,8,8},f.respawn?alpha(white,.28f):f.hp<30?red:white);}
                q.txt({112,21},std::to_string(alive)+"/5",14);q.txt({w-74,15},"ULT×"+std::to_string(ults),12,red);}
            else draw_perf(q,perf,m,{},false,red);
            return;
        }
        if(app==0){
            const auto head=seek_geometry::header(w,song.title);
            draw_cover(q,head.cover,covers[track],song,c,player.playing,assets,music_symbol,red);
            const Ink glyphs{q.d,q.en,q.bang,lyric_cjk,q.m,q.opacity};
            const std::string_view status=player.error.empty()?(player.loading?"LOADING…":player.playing?"NOW PLAYING ♪":"PAUSED"):std::string_view(player.error);
            if(head.status.w>0){
                PaneClip crop(glyphs,{},{});
                const auto status_text=clipped_title(glyphs,status,14,head.status.w,true);
                crop.draw(glyphs,project(glyphs.m,corners(head.status)),{},[&](const Ink& q){
                    if(music_symbol&&status_text.ends_with(" ♪")){
                        const std::string_view prefix(status_text.data(),status_text.size()-sizeof("♪")+1);
                        const LyricLabel text(q,prefix,14,true);
                        text.draw(q,{head.status.x,head.status.y},red,false);
                        q.txt({head.status.x+text.width,head.status.y},"♪",14,red,music_symbol);
                    }else LyricLabel(q,status_text,14,true).draw(q,{head.status.x,head.status.y},red,false);
                });
            }
            const float px=seek_geometry::title_size(song.title);
            Rect label=head.title;label.w=std::min(label.w,LyricLabel(glyphs,song.title,px).width+16);
            if(label.w>0){
                const auto pose=c.music_title_pose();
                const auto posed=glyphs.child(translate(pose.x,0)*pivot(label.x+label.w*.5f,label.y+label.h*.5f,rotate(-2)*scale(pose.scale,1)));
                const auto title=clipped_title(glyphs,song.title,px,label.w-16);
                music_group(posed,label,pose.opacity,assets,[&](const Ink& b){
                    b.paper(label,title_cut,white);
                    PaneClip clip(b,{},{});
                    clip.draw(b,project(b.m,fit_cut(label,title_cut)),{},[&](const Ink& text){
                        LyricLabel(text,title,px).draw(text,{label.x+8,label.y+(label.h-px)*.5f},black);
                    });
                });
            }
            if(head.artist.w>0){
                PaneClip clip(glyphs,{},{});
                clip.draw(glyphs,project(glyphs.m,corners(head.artist)),{},[&](const Ink& text){
                    text.txt({head.artist.x,head.artist.y+(head.artist.h-11)*.5f},song.artist,11,alpha(white,.7f),text.zh);
                });
            }
            draw_eq(q,head.eq,6,c,red);
            draw_music_directory(q,l,c,track,assets,red);
            draw_mode(q,l.music_mode,c,player.mode,assets,red);
            paint_lyrics(glyphs,l,c,s.lyrics[track],assets,red);
            const Rect seek=l.music_seek;
            const float mid=seek.y+seek.h*.5f;
            const auto duration=player.display_duration(song.seconds);
            q.txt({20,mid-6},tim(now),12);q.txt({seek.x+seek.w+12,mid-6},tim(duration),12);
            const float f=static_cast<float>(std::clamp(now/std::max(1.,duration),0.,1.));
            const auto pose=c.seek_pose();const auto g=seek_geometry::parts(seek,pose,f);
            const auto bar=q.child(pivot(seek.x+seek.w*.5f,mid,skew(seek_geometry::skew_degrees)));
            bar.rect(g.track,alpha(white,pose.track_alpha));
            bar.rect({g.track.x,g.track.y,g.track.w*f,g.track.h},red);
            const auto knob=bar.child(pivot(g.center.x,g.center.y,rotate(pose.angle)));
            if(pose.hovered)knob.rect(g.knob.move(2,2),red);
            knob.rect(g.knob,black);
            knob.rect({g.knob.x+2,g.knob.y+2,g.knob.w-4,g.knob.h-4},white);
            if(pose.focus_visible&&seek.w>0){
                // CSS outline is 2px with a 4px offset from the unskewed box.
                const Rect r{seek.x-6,seek.y-6,seek.w+12,seek.h+12};
                q.rect({r.x,r.y,r.w,2},white);q.rect({r.x,r.y+r.h-2,r.w,2},white);
                q.rect({r.x,r.y+2,2,r.h-4},white);q.rect({r.x+r.w-2,r.y+2,2,r.h-4},white);
            }
            if(c.scrub&&seek.w>0){
                const auto label=tim(now);constexpr float badge_h=19.5f;
                const float width=q.measure(label,13,q.en)+12, y=seek.y-20;
                const Rect r{g.center.x-width*.5f,y,width,badge_h};
                const auto badge=q.child(pivot(g.center.x,y+badge_h*.5f,rotate(-6)));
                badge.rect(r,white);badge.center(r,label,13,black);
            }
            for(int i=0;i<3;++i){auto r=l.music_transport[i];q.paper(r.move(3,3),paper,red);q.paper(r,paper,i==1?red:black,white,2);
                const auto b=q.child(translate(r.x+r.w*.5f,r.y+r.h*.5f));
                if(i==1&&player.playing){b.rect({-9,-10,6,20},white);b.rect({3,-10,6,20},white);}
                else if(i==1)b.poly({{-7,-12},{13,0},{-7,12}},white);
                else if(i==0){b.rect({-11,-9,3,18},white);b.poly({{10,-9},{-5,0},{10,9}},white);}
                else{b.rect({8,-9,3,18},white);b.poly({{-10,-9},{5,0},{-10,9}},white);}}
        } else if(app==1){
            const auto sheet=enemy_geometry::layout(w,h);
            const int alive=static_cast<int>(std::count_if(s.foes.begin(),s.foes.end(),[](const auto& f){return f.respawn==0;}));
            const auto& hd=sheet.title;
            if(hd.h>enemy_geometry::title_line){
                title(q,"ENEMY",{hd.x,hd.y},14,red);title(q,"TEAM",{hd.x,hd.y+enemy_geometry::title_line},14,red);
            }else title(q,"ENEMY TEAM",{hd.x,hd.y},14,red);
            const Rect ab=sheet.alive;
            const auto badge=q.child(pivot(ab.x+ab.w*.5f,ab.y+ab.h*.5f,rotate(-3)));
            badge.rect(ab,white);
            const auto count=std::to_string(alive)+"/5";
            if(ab.h>enemy_geometry::alive_line){
                badge.txt({ab.x+6,ab.y+2},count,11,black);
                badge.txt({ab.x+6,ab.y+2+enemy_geometry::alive_line},"ALIVE",11,black);
            }else badge.txt({ab.x+6,ab.y+2},count+" ALIVE",11,black);
            constexpr std::array<std::string_view,5> columns{"SK 1","SK 2","ULT","SPELL","STATUS"};
            for(size_t j=0;j<columns.size();++j)q.center(sheet.grid_head[j],columns[j],9,alpha(white,.5f));
            constexpr std::array<V,4> player_edge{{{0,8},{100,0},{92,100},{6,92}}},
                chip_edge{{{8,0},{100,6},{92,100},{0,94}}}, status_edge{{{0,12},{100,0},{94,100},{4,88}}};
            for(int i=0;i<5;++i){
                const auto& foe=s.foes[i]; const auto& r=sheet.rows[i];
                const auto data=c.enemy_row_pose(i); const bool dead=foe.respawn>0,low=foe.hp<30&&!dead;
                const auto b=q.child({},data.opacity);
                b.paper(r.badge,player_edge,dead?IM_COL32(51,51,51,255):red,white,2);
                b.center(r.badge,foe.name.substr(0,1),15);
                const auto level=std::to_string(foe.level);
                const float level_w=b.measure(level,9,b.en)+4;
                const Rect lr{r.badge.x+r.badge.w+6-level_w,r.badge.y+r.badge.h-5,level_w,9};
                b.rect(lr,white);b.center(lr,level,9,black);
                if(r.label.w>0){
                    const float role_w=b.measure(foe.role,8,b.zh);
                    const float name_w=std::min(b.measure(foe.name,14,b.en),std::max(0.f,r.label.w-role_w-6));
                    if(name_w>0){
                        const auto p0=b.m({r.label.x,r.label.y}),p1=b.m({r.label.x+name_w,r.label.y+16});
                        b.d.PushClipRect(p0,p1,true);b.txt({r.label.x,r.label.y+1},foe.name,14,white,nullptr,true);b.d.PopClipRect();
                    }
                    if(role_w<r.label.w)b.txt({r.label.x+name_w+6,r.label.y+6},foe.role,8,alpha(white,.45f),b.zh);
                    const Rect hp{r.label.x,r.label.y+19,r.label.w,10};
                    const auto bar=b.child(pivot(hp.x+hp.w*.5f,hp.y+hp.h*.5f,skew(-25)));
                    bar.rect(hp,alpha(white,.15f));bar.rect({hp.x,hp.y,hp.w*data.hp,hp.h},foe.hp<30?red:white);
                }
                for(int j=0;j<4;++j){
                    const auto pose=c.enemy_chip_pose(i,j);
                    const auto chip=r.chips[j].move(pose.x,pose.y);
                    const bool ok=foe.cooldown[j]==0,wide=j==3;
                    const auto fg=ok&&wide?black:white;
                    if(pose.shadow>0)b.paper(chip.move(3*pose.shadow,3*pose.shadow),chip_edge,alpha(red,pose.shadow));
                    b.paper(chip,chip_edge,ok?(wide?white:red):IM_COL32(17,17,17,255),ok?black:alpha(white,.55f),2);
                    if(!ok){
                        const Rect track{chip.x+3,chip.y+chip.h-6,chip.w-6,3};
                        b.rect(track,alpha(white,.15f));b.rect({track.x,track.y,track.w*pose.fill,track.h},red);
                    }
                    const float value_size=wide?11.f:13.f, top=(chip.h-(8+value_size))*.5f;
                    b.center({chip.x,chip.y+top,chip.w,8},j==0?"1":j==1?"2":j==2?"ULT":foe.spell,8,alpha(fg,ok?.8f:.5f));
                    const auto value=ok?(wide?std::string{"READY"}:std::string{}):std::to_string(foe.cooldown[j]);
                    if(ok&&!wide){
                        const auto x=chip.x+chip.w*.5f,y=chip.y+top+8+value_size*.5f;
                        b.line({x-4,y},{x-1,y+3},fg,1.2f);b.line({x-1,y+3},{x+4,y-4},fg,1.2f);
                    }else b.center({chip.x,chip.y+top+8,chip.w,value_size},value,value_size,fg);
                    if(pose.focus){
                        const Rect outline{chip.x-6,chip.y-6,chip.w+12,chip.h+12};
                        b.poly(corners(outline),0,white,2);
                    }
                }
                b.paper(r.status,status_edge,dead?red:low?colors[2]:black,dead?black:white,1.5f);
                b.center(r.status,dead?"DEAD "+std::to_string(foe.respawn):low?"LOW HP":"ALIVE",12,low?black:white,b.bang);
            }
        }else draw_perf(q,perf,m,c.perf_pose(),true,red);
    };
    const auto motion=c.island_content_pose();
    if(motion.opacity<=0){cues();return;}
    const auto pose=island_content::project(motion,w,h);
    auto composite=[&](const Ink& target){
        if(!motion.animating()){paint_content(target);return;}
        const float sigma=motion.blur*z;
        const float pad=std::ceil(3*sigma)+8;
        // Flex children can overflow the not-yet-expanded box. Music's
        // polygon clips the composited layer, not the Gaussian's input.
        float left=0,top=0,right=w,bottom=h;
        if(c.expanded&&app==0)bottom=std::max(h,l.music_transport[1].y+l.music_transport[1].h);
        if(c.expanded&&app==1){
            const auto sheet=enemy_geometry::layout(w,h);
            right=std::max(w,sheet.right);bottom=std::max(h,sheet.bottom);
        }
        if(c.expanded&&app==2){
            const auto fps=c.perf_pose();
            const auto bounds=perf_geometry::enclosing(perf.fps,fps.fps_scale,fps.fps_angle);
            const auto ping=perf_geometry::enclosing(perf.ping,1,perf_geometry::ping_angle);
            left=std::min(0.f,bounds.x);top=std::min(0.f,bounds.y);
            right=std::max({w,bounds.x+bounds.w,ping.x+ping.w});
            bottom=std::max({h,bounds.y+bounds.h,ping.y+ping.h});
        }
        const auto bounds=screen_enclosure(target,{left,top,right-left,bottom-top},pad);
        const auto layer=isolated_layer(target,assets,bounds,sigma,paint_content);
        if(layer.texture){
            draw_content_layer(target.child({},motion.opacity),bounds,layer,pose);
        }else{
            // A host without native RGBA isolation can still draw the view.
            // Documented fallback: affine pose, no group blur/opacity isolation.
            const auto affine=pivot(pose.origin.x,pose.origin.y,scale(1,pose.cosine));
            paint_content(target.child(translate(0,pose.dy)*affine,motion.opacity));
        }
    };
    if(app==0){
        // The compact clip moves with the animated div, whereas in expanded
        // Music it is a separate, untransformed parent of the flipping content.
        const auto clip_root=c.expanded?a:a.child(translate(0,pose.dy));
        const auto ring=island_geometry::music_clip(w,h);
        const auto triangles=triangulate_outline(ring);
        PaneClip mask(clip_root,ring,triangles);
        mask.draw(a,{},{},composite);
    }else composite(a);
    cues();
}
static void opening_burst(const Ink& d,V size,double age,float speed,ImU32 red,preview::AssetLoader& assets){
    if(age<=0)return; // CSS clip at the first keyframe has zero area.
    using namespace menu_motion;
    const auto scarlet=burst(size,age,speed,false);
    const auto delayed=burst(size,age,speed,true);
    if(scarlet.opacity>0)d.poly(scarlet.outline,alpha(red,scarlet.opacity));
    if(age>60&&delayed.opacity>0)d.poly(delayed.outline,alpha(black,delayed.opacity));
    if(scarlet.opacity<=0)return;
    const auto ink=alpha(black,scarlet.opacity);
    if(assets.draw_radial_tiles(d.d,scarlet.outline,burst_tile,burst_inner,burst_outer,ink))return;
    // The fallback can produce more than 64k vertices over the viewport.
    // Keep the base burst on a renderer that cannot split vertex offsets.
    if(sizeof(ImDrawIdx)==2&&!(d.d.Flags&ImDrawListFlags_AllowVtxOffset))return;
    // Generic ImGui host fallback. Keep the pattern anchored and clip the dot
    // polygons rather than dropping whole dots when their centers cross a cut.
    const auto clipped=std::span(scarlet.outline);
    constexpr float r=(burst_inner+burst_outer)*.5f;
    for(float y=burst_tile*.5f;y<size.y+r;y+=burst_tile)for(float x=burst_tile*.5f;x<size.x+r;x+=burst_tile){
        const V center{x,y};
        bool rejected=false,inside=true;
        for(size_t i=0;i<clipped.size();++i){
            const auto a=clipped[i],b=clipped[(i+1)%clipped.size()];
            const float distance=side(a,b,center),margin=r*std::hypot(b.x-a.x,b.y-a.y);
            if(distance < -margin){rejected=true;break;}
            if(distance < margin)inside=false;
        }
        if(rejected)continue;
        std::array<V,12> dot{};
        for(size_t i=0;i<dot.size();++i){
            const float angle=(360.f/float(dot.size()))*float(i)*rad;
            dot[i]={x+r*std::cos(angle),y+r*std::sin(angle)};
        }
        if(inside){d.d.AddConvexPolyFilled(dot.data(),static_cast<int>(dot.size()),ink);continue;}
        std::vector<V> partial(dot.begin(),dot.end());
        for(size_t i=0;i<clipped.size()&&!partial.empty();++i)partial=cut(partial,clipped[i],clipped[(i+1)%clipped.size()]);
        d.poly(partial,ink);
    }
}
menu_motion::HeaderBoxes Painter::menu_header_boxes() const {return header_layout(anton_);}
static void draw_reset_dialog(const Ink& screen,V size,const Layout& layout,const Controller& c,ImU32 red,preview::AssetLoader& assets){
    namespace reset=reset_dialog;
    const Rect viewport{0,0,size.x,size.y};
    screen.rect(viewport,alpha(black,.60f));
    const auto surround=corners(viewport);
    const float radial=3*std::sqrt(2.f);
    if(!assets.draw_radial_tiles(screen.d,surround,6,radial*.25f,radial*.27f,alpha(white,.35f)))
        dots(screen,viewport,{},6,radial*.25f,alpha(white,.35f),3,3);

    const double age=c.sample-c.modal_at;
    const auto plane=reset::plane(layout.dialog,age,c.menu_speed());
    if(plane.opacity<=0)return;
    const auto placed=screen.child(nav_matrix(plane.transform));
    // Element opacity takes place after children, text, paper and shadows
    // have been composed. Multiplying the individual draws shows red through white.
    const auto group=[&](const Ink& target,Rect bounds,float opacity,const auto& paint){
        if(opacity<=0)return;
        if(opacity<1&&assets.has_filtered_layers()){
            const auto tex=isolated_layer(target,assets,bounds,0,paint);
            if(tex.texture){screen.child({},opacity).img(bounds,tex);return;}
        }
        paint(target.child({},opacity));
    };
    const auto wing_ink=placed.child(nav_matrix(reset::wing_matrix()));
    const auto paper_ink=placed.child(nav_matrix(reset::paper_matrix()));
    const auto enclosure=union_bounds(screen_enclosure(wing_ink,reset::wing,2),screen_enclosure(paper_ink,reset::box,6));
    group(placed,enclosure,plane.opacity,[&](const Ink& root){
        const auto wing=root.child(nav_matrix(reset::wing_matrix()));
        wing.paper(reset::wing,reset::red_wing,red);
        std::array<V,4> clip{};
        for(size_t i=0;i<clip.size();++i)clip[i]={reset::wing.x+reset::red_wing[i].x*reset::wing.w*.01f,
            reset::wing.y+reset::red_wing[i].y*reset::wing.h*.01f};
        dots(wing,reset::wing,clip,7,3.5f*std::sqrt(2.f)*.28f,alpha(black,.30f),3.5f,3.5f);

        const auto page=root.child(nav_matrix(reset::paper_matrix()));
        page.paper(reset::box,reset::white_paper,white,black,5);
        const Rect warning{reset::pad,reset::warning_y,reset::width-2*reset::pad,reset::warning_h};
        const auto warn=page_motion::pop(warning,age-120,300,c.menu_speed(),-3);
        page.child(nav_matrix(warn.transform),warn.opacity).txt({warning.x,warning.y+4},"WARNING!!",20,red,page.bang);
        const Rect title{reset::pad,reset::title_y,warning.w,reset::title_line*2};
        const auto rise=reset::title(title,age,c.menu_speed());
        const auto heading=page.child(nav_matrix(rise.transform));
        const auto draw_title=[&](const Ink& ink){
            constexpr float font=58,text_pad=8;
            const float y=title.y+reset::title_line;
            const auto text_y=[&](float line){return line+(reset::title_line-font)*.5f;};
            ink.txt({title.x,text_y(title.y)},"RESET",font,black,nullptr,true);
            const auto label=ink.child(translate(title.x,y+reset::title_line*.5f)*skew(-10)*translate(0,-reset::title_line*.5f));
            label.rect({0,0,ink.measure("EVERYTHING?",font,ink.en)+2*text_pad,reset::title_line},black);
            label.txt({text_pad,text_y(0)},"EVERYTHING?",font,white);
        };
        // Use the same scratch draw list as the containing group for the title's
        // own compositing, then let that group blend onto the screen.
        if(rise.opacity>0&&rise.opacity<1&&assets.has_filtered_layers()){
            const auto bounds=screen_enclosure(heading,title,12);
            const auto tex=isolated_layer(heading,assets,bounds,0,draw_title);
            if(tex.texture)root.d.AddImage(tex.texture,{bounds.x,bounds.y},
                {bounds.x+bounds.w,bounds.y+bounds.h},{0,0},{1,1},alpha(white,root.opacity*rise.opacity));
            else draw_title(heading.child({},rise.opacity));
        }else draw_title(heading.child({},rise.opacity));
        page.txt({reset::pad,reset::copy_y+3},"所有设置将恢复为默认值。此操作无法撤销。",14,black,page.zh);
        for(int i=0;i<2;++i){
            const auto r=reset::button(i);const auto pose=c.reset_button_pose(i,c.sample);
            const auto button=page.child(nav_matrix(reset::button_matrix(i,pose)));
            const bool focus=c.keyboard_focused(i?"reset.confirm":"reset.cancel");
            const auto contents=[&](const Ink& q){
                if(i)q.paper(r,reset::yes_paper,red,black,4);
                else q.paper(r,reset::no_paper,black);
                q.center(r,i?"YES, DO IT!":"NO",24,white,nullptr,i!=0);
                if(focus)focus_outline(q,r);
            };
            if(pose.shadow&IM_COL32_A_MASK){
                const auto bounds=screen_enclosure(button,r,focus?8:3);
                const auto mask=isolated_layer(button,assets,bounds,0,[&](const Ink& q){
                    contents(q);for(auto& v:q.d.VtxBuffer)v.col|=0x00ffffffu;
                });
                if(mask.texture)page.d.AddImage(mask.texture,{bounds.x+pose.shadow_offset*(button.m.a+button.m.c),bounds.y+pose.shadow_offset*(button.m.b+button.m.d)},
                    {bounds.x+bounds.w+pose.shadow_offset*(button.m.a+button.m.c),bounds.y+bounds.h+pose.shadow_offset*(button.m.b+button.m.d)},
                    {0,0},{1,1},alpha(pose.shadow,page.opacity));
            }
            contents(button);
        }
    });
}

static void draw_toast(const Ink& screen,V size,const Controller& c,ImU32 red,preview::AssetLoader& assets){
    namespace toast=toast_motion;
    const auto message=c.toast().message();
    const auto box=toast::layout(size,message);
    const auto pose=toast::pose(box,c.toast().age(c.sample));
    if(pose.opacity<=0)return;
    const auto placed=screen.child(nav_matrix(pose.transform));
    const auto paint=[&](const Ink& ink){
        ink.paper(box,toast::paper,black,red,5);
        ink.txt({box.x+toast::pad_x,box.y+toast::pad_y},toast::text(message),toast::font_size,white,nullptr,true);
    };
    // The alpha of glyphs and ink is composed inside the CSS animated node.
    if(pose.opacity<1&&assets.has_filtered_layers()){
        const auto bounds=screen_enclosure(placed,box,6);
        const auto layer=isolated_layer(placed,assets,bounds,0,paint);
        if(layer.texture){screen.child({},pose.opacity).img(bounds,layer);return;}
    }
    paint(placed.child({},pose.opacity));
}

void Painter::draw(ImDrawList& list,ImVec2 size,const Controller& c,const UiState& s,ImDrawList* island_layer) const {
    const Ink d{list,anton_,bangers_,cjk_};
    if(draw_background_){
        const auto bg=background_cover_rect(size,background_.width,background_.height);
        if(!assets_.draw_opaque_bilinear16(list,background_,{bg.x,bg.y,bg.x+bg.w,bg.y+bg.h}))d.img(bg,background_);
    }
    const ImU32 red=themes[s.get(F::Theme)];const auto l=c.layout(size,s);
    if(c.phase==Phase::Opening)opening_burst(d,size,c.sample-c.phase_at,c.menu_speed(),red,assets_);
    if(c.visible())menu(d,l,c,s,red,assets_,row_type_,panel_shadow_,nav_lettering_);
    if(c.phase==Phase::Closing){
        const ImU32 col[]{red,black,white};
        for(int i=0;i<3;++i)d.child(nav_matrix(menu_motion::band(i,size,c.window_animation_age(),c.menu_speed())))
            .rect(menu_motion::band_box(i,size),col[i]);
    }
    if(c.fab_mounted())fab(d,l,c,red);
    if(c.modal)draw_reset_dialog(d,size,l,c,red,assets_);
    if(c.toast().message()!=toast_motion::Message::None)draw_toast(d,size,c,red,assets_);
    if(!c.demo_layout())draw_island(d,l,c,s,covers_,assets_,lyric_cjk_,music_symbol_,rail_black_,red);
    if(c.dropdown)for(int i=0;i<dropdown_motion::count;++i){
        const Rect r=c.dropdown_item(i);
        const auto pose=c.dropdown_pose(i,c.sample);
        if(pose.opacity<=0)continue; // Transparent items still own hit testing in Controller.
        const auto button=d.child(nav_matrix(pose.transform));
        const auto hover=c.dropdown_hover(i+1,c.sample);
        const bool focused=c.keyboard_focused(dropdown_motion::id(i));
        const auto ink=[&](const Ink& q){
            if(hover.shadow&IM_COL32_A_MASK)
                q.paper(r.move(hover.shadow_offset,hover.shadow_offset),dropdown_motion::item_paper,hover.shadow,hover.shadow,3);
            q.paper(r,dropdown_motion::item_paper,s.get(F::Target)==i?red:black,white,3);
            q.center(r,targets[i],18);
            if(focused)focus_outline(q,r);
        };
        if(pose.opacity<1&&assets_.has_filtered_layers()){
            const auto bounds=screen_enclosure(button,r,focused?12:8);
            const auto layer=isolated_layer(button,assets_,bounds,0,ink);
            if(layer.texture){d.child({},pose.opacity).img(bounds,layer);continue;}
        }
        ink(button.child({},pose.opacity));
    }
    if(c.demo_layout())draw_island(island_layer?Ink{*island_layer,anton_,bangers_,cjk_}:d,l,c,s,covers_,assets_,lyric_cjk_,music_symbol_,rail_black_,red);
    const auto& sh=c.shell;const auto fore=island_layer?Ink{*island_layer,anton_,bangers_,cjk_}:d;
    const float hold=sh.progress(c.sample);
    if(hold>.18f){auto r=sh.candidate==K::Fab?l.fab:l.island;const float w=std::min(r.w*.6f,148.f),x=r.x+(r.w-w)/2,y=r.y+r.h+4;
        fore.rect({x,y,w,5},black);fore.rect({x,y,w*hold,5},red);}
    if(c.sample<sh.keyErrorUntil){auto r=l.island;fore.rect({r.x,r.y+r.h+5,r.w,24},black);fore.center({r.x,r.y+r.h+5,r.w,24},"VOLUME KEYS UNAVAILABLE",16,white,fore.bang);}
    const float t=sh.sheet.value(c.sample);if(t>.001f){
        const auto r=MobileShell::box(size);const float z=r.w/480;
        auto q=fore.child(translate(0,(1-t)*18*z)*pivot(size.x*.5f,size.y*.5f,rotate(-3*(1-t))*scale(.9f+.1f*t,.9f+.1f*t)),t);
        q.paper(r.move(7*z,8*z),paper,red);q.paper(r,paper,black,white,3*z);
        q.txt({r.x+.075f*r.w,r.y+.10f*r.h},"CLOSE OVERLAY?",38*z,white,q.bang);
        q.txt({r.x+.077f*r.w,r.y+.38f*r.h},"END THIS SESSION",14*z,white,q.en);
        for(int n:{1,2}){const auto b=MobileShell::choice(r,n).move(0,sh.button==n?2*z:0);
            q.paper(b,paper,n==1?white:red,white,2*z);q.center(b,n==1?"CANCEL":"CLOSE",22*z,n==1?black:white,q.en);}
    }
}
}
