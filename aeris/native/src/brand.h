#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include "resources.h"
#include "theme.h"
#include "wordmark.h"

namespace echo::brand {
inline Gdiplus::Color ink() { return Gdiplus::Color(255, 231, 238, 242); }
inline Gdiplus::Color accent() { return Gdiplus::Color(255, 145, 175, 191); }
inline Gdiplus::Color muted() { return Gdiplus::Color(255, 133, 150, 162); }
inline void folder_icon(Gdiplus::Graphics& g,float cx,float cy,const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath outline;
    const Gdiplus::PointF corners[]={{cx-15,cy-10},{cx-4,cy-10},{cx,cy-5},
        {cx+15,cy-5},{cx+15,cy+12},{cx-15,cy+12}};
    outline.AddPolygon(corners,6);
    Gdiplus::Pen pen(color,2);pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPath(&pen,&outline);g.DrawLine(&pen,cx-15,cy-3,cx+15,cy-3);
}

inline void round_rect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                       const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    const float d = radius * 2;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.GetRight()-d, r.Y, d, d, 270, 90);
    path.AddArc(r.GetRight()-d, r.GetBottom()-d, d, d, 0, 90);
    path.AddArc(r.X, r.GetBottom()-d, d, d, 90, 90);
    path.CloseFigure();
    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

inline void round_outline(Gdiplus::Graphics& g, const Gdiplus::RectF& r,
                          float radius, const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    const float d = radius * 2;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.GetRight()-d, r.Y, d, d, 270, 90);
    path.AddArc(r.GetRight()-d, r.GetBottom()-d, d, d, 0, 90);
    path.AddArc(r.X, r.GetBottom()-d, d, d, 90, 90);
    path.CloseFigure();
    Gdiplus::Pen pen(color, 1.f);
    g.DrawPath(&pen, &path);
}

inline void label(Gdiplus::Graphics& g, const std::wstring& value, float x, float y,
                  float w, float h, float size, bool bold, const Gdiplus::Color& color) {
    Gdiplus::FontFamily family(L"Segoe UI");
    Gdiplus::Font font(&family, size, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
                       Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(color);
    Gdiplus::StringFormat format;
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    g.DrawString(value.c_str(), -1, &font, Gdiplus::RectF(x,y,w,h), &format, &brush);
}

inline void centered_label(Gdiplus::Graphics& g, const std::wstring& value,
                           float x, float y, float w, float h, float size, bool bold,
                           const Gdiplus::Color& color) {
    Gdiplus::FontFamily family(L"Segoe UI");
    Gdiplus::Font font(&family,size,bold?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,
                       Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(color);
    Gdiplus::StringFormat format;
    format.SetAlignment(Gdiplus::StringAlignmentCenter);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    g.DrawString(value.c_str(),-1,&font,Gdiplus::RectF(x,y,w,h),&format,&brush);
}

struct ImageResource {
    IStream* stream = nullptr;
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    void clear() {
        bitmap.reset();
        if (stream) { stream->Release(); stream = nullptr; }
    }
    ~ImageResource() { clear(); }
};

inline std::array<ImageResource, 25>& images() {
    // Resource IDs 130/131 belong to the fullscreen DLL/bootstrap, not artwork.
    static std::array<ImageResource, 25> cache;
    return cache;
}

inline Gdiplus::Bitmap& image(unsigned id) {
    static std::mutex lock;
    std::lock_guard<std::mutex> guard(lock);
    auto& entry = images().at(id - 109);
    if (!entry.bitmap) {
        const bool person=id==114;
        entry.bitmap=std::make_unique<Gdiplus::Bitmap>(person?120:400,person?240:80,PixelFormat32bppARGB);
        Gdiplus::Graphics drawing(entry.bitmap.get());
        drawing.Clear(Gdiplus::Color(0,0,0,0));
        drawing.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        if (person) {
            Gdiplus::Pen outline(Gdiplus::Color(255,154,168,173),9);
            outline.SetStartCap(Gdiplus::LineCapRound); outline.SetEndCap(Gdiplus::LineCapRound);
            drawing.DrawEllipse(&outline,46,8,28,28);
            drawing.DrawLine(&outline,60,48,60,135);
            drawing.DrawLine(&outline,60,60,28,110); drawing.DrawLine(&outline,60,60,92,110);
            drawing.DrawLine(&outline,60,135,36,218); drawing.DrawLine(&outline,60,135,84,218);
        } else if (id==123) {
            Gdiplus::Pen outline(Gdiplus::Color(255,255,255,255),8);
            drawing.DrawLine(&outline,60,20,340,20); drawing.DrawLine(&outline,60,40,260,40);
            drawing.DrawLine(&outline,60,60,300,60);
        } else {
            fpv::wordmark([&](float x1,float y1,float x2,float y2,bool suffix) {
                Gdiplus::Pen pen(suffix?Gdiplus::Color(255,184,211,147):Gdiplus::Color(255,237,240,233),3);
                drawing.DrawLine(&pen,x1,y1,x2,y2);
            },18,14,50);
        }
    }
    return *entry.bitmap;
}

struct NavigationBrush {
    Gdiplus::ARGB color{};
    uint64_t last_used{};
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
};
inline std::atomic<uint64_t>& navigation_brush_rasterizations() {
    static std::atomic<uint64_t> count{};
    return count;
}
inline std::array<NavigationBrush,6>& navigation_brushes() {
    // Three original themes share a pair; Emerald/Violet each add a pair.
    static std::array<NavigationBrush,6> cache;
    return cache;
}
inline Gdiplus::Bitmap& navigation_brush(const Gdiplus::Color& color) {
    static std::mutex lock;
    std::lock_guard<std::mutex> guard(lock);
    static uint64_t access{};
    ++access;
    auto& cache=navigation_brushes();
    for(auto& entry:cache)if(entry.bitmap&&entry.color==color.GetValue()) {
        entry.last_used=access;
        return *entry.bitmap;
    }
    // A theme prewarms its selected and muted colors in succession. Evict
    // the least recently used entry so the second color cannot evict the
    // first while an unused color from the previous theme occupies slot 1.
    auto* target=&*std::min_element(cache.begin(),cache.end(),[](const auto& a,const auto& b){return a.last_used<b.last_used;});
    for(auto& entry:cache)if(!entry.bitmap){target=&entry;break;}
    auto bitmap=std::make_unique<Gdiplus::Bitmap>(22,22,PixelFormat32bppARGB);
    if(bitmap->GetLastStatus()!=Gdiplus::Ok)throw std::runtime_error("Cannot allocate navigation brush");
    {
        Gdiplus::Graphics raster(bitmap.get());
        raster.Clear(Gdiplus::Color(0,0,0,0));
        raster.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        raster.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        raster.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        const Gdiplus::ColorMatrix tint={{{0,0,0,0,0},{0,0,0,0,0},{0,0,0,0,0},
            {0,0,0,color.GetA()/255.f,0},
            {color.GetR()/255.f,color.GetG()/255.f,color.GetB()/255.f,0,1}}};
        Gdiplus::ImageAttributes attributes;attributes.SetColorMatrix(&tint);
        if(raster.DrawImage(&image(123),Gdiplus::RectF(0.f,0.f,22.f,22.f),
            284.f,254.f,770.f,770.f,Gdiplus::UnitPixel,&attributes)!=Gdiplus::Ok)
            throw std::runtime_error("Cannot rasterize navigation brush");
        raster.Flush(Gdiplus::FlushIntentionSync);
    }
    target->color=color.GetValue();target->last_used=access;target->bitmap=std::move(bitmap);
    navigation_brush_rasterizations().fetch_add(1,std::memory_order_relaxed);
    return *target->bitmap;
}
inline void prewarm_navigation_brushes() {
    static std::once_flag warmed;
    std::call_once(warmed,[]{
        for(const char* theme:{"midnight","crimson_glass","monochrome","emerald","violet"}) {
            const auto p=palette(Json{{"appearance",{{"theme",theme},{"glass_strength",1.}}}});
            for(const auto& color:navigation_colors(p))navigation_brush(color);
        }
    });
}
inline void prewarm_menu_artwork() {
    static std::once_flag warmed;
    std::call_once(warmed,[]{
        prewarm_navigation_brushes();
        for(unsigned id:{110u,116u,119u,125u,128u})image(id);
    });
}
inline void release_images() {
    for(auto& entry:navigation_brushes())entry.bitmap.reset();
    for (auto& entry : images()) entry.clear();
}

inline void draw_image(Gdiplus::Graphics& g, unsigned id, float x, float y, float w, float h) {
    const auto state = g.Save();
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.DrawImage(&image(id), Gdiplus::RectF(x, y, w, h));
    g.Restore(state);
}

inline void feather(Gdiplus::Graphics& g, float x, float y, float size) {
    draw_image(g, 111, x, y, size, size);
}

inline void logo(Gdiplus::Graphics& g, float x, float y, float width, float height, bool compact=false,
                 std::string_view theme={}) {
    const unsigned id=theme=="crimson_glass" ? (compact?116:115) :
                      theme=="monochrome" ? (compact?119:118) :
                      theme=="emerald" ? (compact?125:124) :
                      theme=="violet" ? (compact?128:127) : (compact?110:109);
    draw_image(g, id, x, y, width, height);
}
}
