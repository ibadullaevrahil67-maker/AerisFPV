#include "menu.h"
#include "config_library.h"
#include "brand.h"
#include "theme.h"
#include "localization.h"
#include "../shared/esp_palette.h"
#include "../shared/color_picker.h"
#include "../shared/rgb_cycle.h"
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <map>
#include <tuple>

namespace echo {
using namespace Gdiplus;
struct Page { std::wstring title; std::vector<Control> controls; };
static constexpr std::array app_actions{"exit"};
static const std::vector<Page>& pages() {
    static const std::vector<Page> data = {
        {L"Silent aim", {
            {L"Silent aim", "aim", "silent_enabled"}, {L"Fov", "aim", "show_fov"},
            {L"Aim point", "aim", "aim_point", ControlKind::choice, {{L"Chest","chest"},{L"Head","head"}}},
            {L"Target priority", "aim", "target_priority", ControlKind::choice, {{L"Crosshair","crosshair"},{L"Distance","distance"},{L"Health","health"}}},
            {L"Maximum distance", "aim", "max_distance_m", ControlKind::slider},
            {L"FOV (full angle, deg)", "aim", "fov_degrees", ControlKind::slider},
            {L"Through obstacles", "aim", "through_obstacles"}, {L"Target drones", "aim", "drones"}}},
        {L"ESP", {
            {L"Box","esp","box"}, {L"Skeleton","esp","skeleton"}, {L"Distance","esp","distance_label"},
            {L"Show Allies","esp","show_allies"}, {L"Maximum distance","esp","max_distance_m",ControlKind::slider},
            {L"Box style","esp","box_style",ControlKind::choice,{{L"Clean","clean"},{L"Corner","corner"}}},
            {L"Enemy box","esp","enemy_box_color",ControlKind::color},
            {L"Enemy skeleton","esp","enemy_skeleton_color",ControlKind::color},
            {L"Teammate box","esp","friendly_box_color",ControlKind::color},
            {L"Teammate skeleton","esp","friendly_skeleton_color",ControlKind::color},
            {L"RGB box","esp","rgb_box"}, {L"RGB skeleton","esp","rgb_skeleton"},
            {L"RGB box","esp","friendly_rgb_box"}, {L"RGB skeleton","esp","friendly_rgb_skeleton"},
            {L"Player names","esp","player_names"}, {L"Drone boxes and distance","esp","drones"}, {L"Combat drone crates","esp","drone_crates"}}},
        {L"Appearance", {
            {L"Theme","appearance","theme",ControlKind::choice,{{L"Warm Slate","crimson_glass"},{L"Monochrome","monochrome"},{L"Emerald","emerald"},{L"Violet","violet"}}},
            {L"UI scale","appearance","ui_scale",ControlKind::choice,{{L"90%",.9},{L"100%",1.},{L"110%",1.1},{L"125%",1.25},{L"140%",1.4}}},
            {L"Glass strength","appearance","glass_strength",ControlKind::slider},
            {L"Language","appearance","language",ControlKind::choice,{{L"English","en"},{L"Русский","ru"}}},
            {L"Animations","appearance","animations",ControlKind::toggle,{{L"Enabled","full"},{L"Disabled","off"}}},
            {L"Hide ESP from recordings","appearance","recording_mode"}}},
        {L"Movement", {
            {L"Soldier flight (host)","movement","fly"}, {L"Fly speed (m/s)","movement","fly_speed",ControlKind::slider},
            {L"Soldier speed (host)","movement","speed"}, {L"Speed multiplier","movement","multiplier",ControlKind::slider},
            {L"Invulnerability (host)","survival","god"}, {L"Infinite ammunition (host)","survival","infinite_ammo"}}},
        {L"Settings", {
            {L"Menu key","keys","menu",ControlKind::choice},
            {L"Fly key","keys","fly",ControlKind::choice},
            {L"Speed key","keys","speed",ControlKind::choice},
            {L"Silent key","keys","aim",ControlKind::choice}}},
        {L"Teleport", {}},
        {L"Drone autopilot", {{L"Drone flight speed (m/s)","drone","speed_mps",ControlKind::slider}}}};
    return data;
}

const std::vector<Control>& controls_for_page(int page) { return pages().at(page).controls; }

static constexpr int appearance_page = AERIS_READ_ONLY_EXTERNAL ? 2 : 3;

static void line(Graphics& g, const Color& c, int x1, int y1, int x2, int y2, float width = 1) {
    Pen p(c, width);
    g.DrawLine(&p, x1, y1, x2, y2);
}
static void text(Graphics& g, const std::wstring& value, int x, int y, int w, int h,
                 int size, bool bold, const Color& c, bool stable_navigation=false) {
    if(stable_navigation && w>0 && h>0) {
        // GDI+ can round a few glyph edge pixels differently on repeated full
        // rasters. Reuse the same small navigation glyph bitmap for cached tabs
        // and full-frame comparisons. This cache is local to the render thread.
        using Key=std::tuple<std::wstring,int,int,int,bool,ARGB>;
        struct Entry {std::string pixels;uint64_t used;};
        static thread_local std::map<Key,Entry> cache;
        static thread_local uint64_t clock{};
        Key key{value,w,h,size,bold,c.GetValue()};
        auto found=cache.find(key);
        if(found==cache.end()) {
            if(cache.size()>=64) {
                const auto oldest=std::min_element(cache.begin(),cache.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
                cache.erase(oldest);
            }
            auto image=std::make_unique<Gdiplus::Bitmap>(w,h,PixelFormat32bppARGB);
            {
                Graphics raster(image.get());raster.Clear(Color(0,0,0,0));
                raster.SetSmoothingMode(SmoothingModeAntiAlias);
                raster.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                text(raster,value,0,0,w,h,size,bold,c);
            }
            Rect region(0,0,w,h);BitmapData bits{};
            if(image->LockBits(&region,ImageLockModeRead,PixelFormat32bppARGB,&bits)!=Ok)
                throw std::runtime_error("Cannot cache navigation text");
            std::string pixels(size_t(w)*h*4,'\0');
            for(int row=0;row<h;++row)
                std::memcpy(pixels.data()+size_t(row)*w*4,
                    static_cast<const char*>(bits.Scan0)+ptrdiff_t(row)*bits.Stride,size_t(w)*4);
            image->UnlockBits(&bits);
            found=cache.emplace(std::move(key),Entry{std::move(pixels),0}).first;
        }
        found->second.used=++clock;
        Gdiplus::Bitmap cached(w,h,w*4,PixelFormat32bppARGB,
            reinterpret_cast<BYTE*>(found->second.pixels.data()));
        g.DrawImage(&cached,x,y,w,h);
        return;
    }
    FontFamily family(L"Segoe UI");
    Font font(&family, static_cast<REAL>(size<=14?std::max(13,size):size), bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(c);
    StringFormat format;
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    if(size<=14&&w>0&&h>0) {
        // Small glyphs get twice the raster resolution, then one high-quality
        // resolve. The logical bounds and mouse coordinates stay unchanged.
        Gdiplus::Bitmap glyphs(w*2,h*2,PixelFormat32bppPARGB);
        Graphics raster(&glyphs);raster.Clear(Color(0,0,0,0));
        raster.ScaleTransform(2.f,2.f);
        raster.SetTextRenderingHint(TextRenderingHintAntiAlias);
        raster.DrawString(value.c_str(),-1,&font,RectF(0.f,0.f,REAL(w),REAL(h)),&format,&brush);
        raster.Flush(FlushIntentionSync);
        const auto state=g.Save();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        ImageAttributes attributes;attributes.SetWrapMode(WrapModeTileFlipXY);
        g.DrawImage(&glyphs,Rect(x,y,w,h),0,0,w*2,h*2,UnitPixel,&attributes);
        g.Restore(state);return;
    }
    g.DrawString(value.c_str(), -1, &font, RectF(static_cast<REAL>(x), static_cast<REAL>(y),
                 static_cast<REAL>(w), static_cast<REAL>(h)), &format, &brush);
}
static void nav_icon(Graphics& g, int page, int x, int y, const Color& color) {
    Pen pen(color,1.7f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    const float cx=static_cast<float>(x+11),cy=static_cast<float>(y+11);
    if(page==0) {
        g.DrawEllipse(&pen,cx-6,cy-6,12.f,12.f);
        g.DrawEllipse(&pen,cx-2,cy-2,4.f,4.f);
        g.DrawLine(&pen,cx-10,cy,cx-5,cy); g.DrawLine(&pen,cx+5,cy,cx+10,cy);
        g.DrawLine(&pen,cx,cy-10,cx,cy-5); g.DrawLine(&pen,cx,cy+5,cx,cy+10);
    } else if(page==1) {
        GraphicsPath eye;
        eye.AddBezier(cx-10,cy,cx-5,cy-8,cx+5,cy-8,cx+10,cy);
        eye.AddBezier(cx+10,cy,cx+5,cy+8,cx-5,cy+8,cx-10,cy);
        g.DrawPath(&pen,&eye); g.DrawEllipse(&pen,cx-3,cy-3,6.f,6.f);
    } else if(page==2) {
        PointF arrow[]={PointF(cx-7,cy-9),PointF(cx-7,cy+9),PointF(cx-2,cy+4),
                         PointF(cx+2,cy+10),PointF(cx+5,cy+8),PointF(cx+1,cy+2),PointF(cx+8,cy+1)};
        g.DrawLines(&pen,arrow,7); g.DrawLine(&pen,arrow[6],arrow[0]);
    } else if(page==3) {
        g.DrawImage(&brand::navigation_brush(color),Rect(x,y,22,22),0,0,22,22,UnitPixel);
    } else {
        g.DrawLine(&pen,cx-9,cy+9,cx+9,cy+9);
        g.DrawLine(&pen,cx-7,cy+6,cx-7,cy+1);
        g.DrawLine(&pen,cx-2,cy+6,cx-2,cy-4);
        g.DrawLine(&pen,cx+3,cy+6,cx+3,cy-1);
        g.DrawLine(&pen,cx+8,cy+6,cx+8,cy-8);
    }
}
static std::wstring display_value(const Control& c, const Json& value) {
    if(c.section=="keys") {
        const auto text=fpv::binding_key_name(value.get<int>());
        return std::wstring(text.begin(),text.end());
    }
    if (c.kind == ControlKind::choice) {
        for (const auto& item : c.choices) if (item.second == value) return item.first;
        return L"?";
    }
    if (value.is_number()) {
        wchar_t result[80];
        if (c.key == "glass_strength"||(c.section=="radar"&&(c.key=="x"||c.key=="y"))) swprintf_s(result, L"%.0f%%", value.get<double>()*100);
        else if(c.key=="multiplier") swprintf_s(result,L"%.0fx",value.get<double>());
        else if(c.key=="fly_speed") swprintf_s(result,L"%.0f m/s",value.get<double>());
        else if(c.key=="fov_degrees") swprintf_s(result,L"%.1f°",value.get<double>());
        else if (c.key == "smooth_lambda") swprintf_s(result, L"%.1f", value.get<double>());
        else swprintf_s(result, L"%.0f%s", value.get<double>(),
                 c.key == "max_distance_m" ? L" m" :
                 c.key.ends_with("_ms") ? L" ms" : L"");
        return result;
    }
    return value == true ? L"Enabled" : L"Disabled";
}
static bool inside(const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
static bool toggle_enabled(const Control& c,const Json& value) {
    return c.choices.empty()?value.get<bool>():value==c.choices.front().second;
}
static Json toggled_value(const Control& c,const Json& value) {
    return c.choices.empty()?Json(!value.get<bool>()):c.choices[toggle_enabled(c,value)?1:0].second;
}

static void draw_toggle(Graphics& g,const Palette& p,RECT value_box,double scale,double position) {
    auto s=[&](double n){return int(std::lround(n*scale));};
    position=std::clamp(position,0.,1.);
    brand::round_rect(g,RectF(float(value_box.left),float(value_box.top),
        float(value_box.right-value_box.left),float(value_box.bottom-value_box.top)),float(s(12)),
        blend(p.tinted_controls?p.border:parse_color("#36536B"),p.accent,position));
    const float knob=float(value_box.left+s(3)+(value_box.right-s(21)-value_box.left-s(3))*position);
    SolidBrush b(parse_color("#F8FBFF"));
    g.FillEllipse(&b,knob,float(value_box.top+s(3)),float(s(18)),float(s(18)));
}
static RECT draw_control(Graphics& g, const Palette& p, const Control& c,
                         const Json& settings, RECT box, double scale, bool compact=false) {
    auto s=[&](double n) { return static_cast<int>(std::lround(n*scale)); };
    const int x=box.left,y=box.top,col_w=box.right-box.left,row_h=box.bottom-box.top;
    brand::round_rect(g,RectF(static_cast<REAL>(x),static_cast<REAL>(y),
                            static_cast<REAL>(col_w),static_cast<REAL>(row_h)),
                      static_cast<REAL>(std::max(10,s(12))),p.raised);
    brand::round_outline(g,RectF(static_cast<REAL>(x)+.5f,static_cast<REAL>(y)+.5f,
                    static_cast<REAL>(col_w)-1.f,static_cast<REAL>(row_h)-1.f),
                    static_cast<REAL>(std::max(10,s(12))),blend(p.border,p.raised,.42));
    const bool rgb_toggle=c.key=="rgb_box"||c.key=="rgb_skeleton"||c.key=="friendly_rgb_box"||c.key=="friendly_rgb_skeleton";
    const bool stacked=compact&&c.kind!=ControlKind::toggle;
    const int label_reserve=rgb_toggle||(compact&&c.kind==ControlKind::toggle)?80:
        stacked?32:c.kind==ControlKind::choice?180:135;
    text(g,translate(settings,c.label),x+s(16),y+s(stacked?7:13),col_w-s(label_reserve),s(stacked?22:28),
         std::max(12,s(rgb_toggle||stacked?12:14)),false,p.text);
    const Json& value=settings.at(c.section).at(c.key);
    RECT value_box{};
    if(c.kind==ControlKind::toggle) {
        value_box={box.right-s(61),y+row_h/2-s(12),box.right-s(17),y+row_h/2+s(12)};
        draw_toggle(g,p,value_box,scale,toggle_enabled(c,value)?1.:0.);
    } else if(c.kind==ControlKind::choice) {
        if(compact) {
            value_box={x+s(16),y+s(30),box.right-s(12),box.bottom-s(7)};
            text(g,translate(settings,display_value(c,value)),value_box.left,value_box.top,
                 value_box.right-value_box.left-s(26),s(23),std::max(11,s(13)),false,p.text);
            const int arrow_y=value_box.top+s(8);
            line(g,p.muted,value_box.right-s(13),arrow_y,value_box.right-s(9),arrow_y+s(4));
            line(g,p.muted,value_box.right-s(9),arrow_y+s(4),value_box.right-s(5),arrow_y);
            return value_box;
        }
        value_box={box.right-s(154),y+s(9),box.right-s(12),box.bottom-s(9)};
        brand::round_rect(g,RectF(static_cast<REAL>(value_box.left),static_cast<REAL>(value_box.top),
                            static_cast<REAL>(value_box.right-value_box.left),
                            static_cast<REAL>(value_box.bottom-value_box.top)),static_cast<REAL>(s(9)),
                            blend(p.raised,p.sidebar,.32));
        brand::round_outline(g,RectF(static_cast<REAL>(value_box.left)+.5f,
            static_cast<REAL>(value_box.top)+.5f,
            static_cast<REAL>(value_box.right-value_box.left)-1.f,
            static_cast<REAL>(value_box.bottom-value_box.top)-1.f),static_cast<REAL>(s(9)),blend(p.border,p.raised,.45));
        text(g,translate(settings,display_value(c,value)),value_box.left+s(12),value_box.top+s(9),
             value_box.right-value_box.left-s(35),s(27),std::max(11,s(13)),false,p.text);
        line(g,p.muted,value_box.right-s(23),value_box.top+s(16),value_box.right-s(19),value_box.top+s(20));
        line(g,p.muted,value_box.right-s(19),value_box.top+s(20),value_box.right-s(15),value_box.top+s(16));
    } else {
        value_box={x+s(16),box.bottom-s(29),box.right-s(compact?77:16),box.bottom-s(7)};
        const Json spec=schema().at(c.section+"."+c.key);
        const double a=spec.at("minimum").get<double>(), b=spec.at("maximum").get<double>();
        const int px=value_box.left+static_cast<int>(std::lround((value.get<double>()-a)/(b-a)*(value_box.right-value_box.left)));
        const int track_y=box.bottom-s(18);
        line(g,p.tinted_controls?p.border:parse_color("#3C5D77"),value_box.left,track_y,value_box.right,track_y,3);
        line(g,p.accent,value_box.left,track_y,px,track_y,3);
        SolidBrush brush(parse_color("#F1F8FF"));
        g.FillEllipse(&brush,px-s(5),track_y-s(5),s(10),s(10));
        text(g,display_value(c,value),box.right-s(compact?65:105),compact?box.bottom-s(29):y+s(12),s(compact?49:87),s(24),
             std::max(11,s(compact?12:13)),false,p.text);
    }
    return value_box;
}

static Bitmap bitmap_pixels(Gdiplus::Bitmap& image,int width,int height) {
    Bitmap bitmap;
    bitmap.width=width; bitmap.height=height;
    Rect lock_rect(0,0,width,height);
    BitmapData bits{};
    if(image.LockBits(&lock_rect,ImageLockModeRead,PixelFormat32bppARGB,&bits)!=Ok)
        throw std::runtime_error("GDI+ menu bitmap lock failed");
    bitmap.rgba.resize(static_cast<size_t>(width)*height*4);
    for(int y=0;y<height;++y) {
        const auto* src=static_cast<const unsigned char*>(bits.Scan0)+static_cast<ptrdiff_t>(y)*bits.Stride;
        auto* dst=reinterpret_cast<unsigned char*>(bitmap.rgba.data()+static_cast<size_t>(y)*width*4);
        for(int x=0;x<width;++x) {
            dst[x*4]=src[x*4+2]; dst[x*4+1]=src[x*4+1];
            dst[x*4+2]=src[x*4]; dst[x*4+3]=src[x*4+3];
        }
    }
    image.UnlockBits(&bits);
    return bitmap;
}

#include "esp_menu.inc"
#include "teleport_menu.inc"
#include "drone_fpv_menu.inc"
// Drone/Arma commands are not part of this application.
bool Menu::drone_action(int,int,MenuChange&){return false;}

Bitmap Menu::render(const Json& settings, int client_width, int client_height, const std::wstring& status) {
    // Prepare every theme's tiny sprites/logos during initial menu prewarm,
    // before interactive theme selection. Never repeat this work on clicks.
    brand::prewarm_menu_artwork();
    const double ui = settings.at("appearance").at("ui_scale").get<double>();
    width_ = std::min(static_cast<int>(std::lround(1080*ui)), std::max(620, client_width-72));
    height_ = std::min(static_cast<int>(std::lround(620*ui)), std::max(480, client_height-72));
    const double scale = std::min(width_/1080.0, height_/620.0);
    scale_ = scale;
    auto s = [&](double n) { return static_cast<int>(std::lround(n*scale)); };
    Gdiplus::Bitmap image(width_, height_, PixelFormat32bppARGB);
    Graphics g(&image);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const Palette p = palette(settings);
    g.Clear(Color(0,0,0,0));
    hits_.clear();hits_page_=page_;
    const int pad = std::max(14,s(16)), sidebar = std::max(190,s(225));
    const int left=sidebar+pad,right=width_-pad,top=pad,bottom=height_-pad;
    const REAL panel_radius=REAL(s(16));
    // One continuous surface joins navigation to the controls. The outside
    // remains transparent; there is no extra dark frame around the surface.
    brand::round_rect(g,RectF(REAL(pad),REAL(top),REAL(right-pad),REAL(bottom-top)),panel_radius,p.surface);
    brand::logo(g,static_cast<REAL>(pad+s(14)),static_cast<REAL>(pad+s(13)),
                static_cast<REAL>(s(172)),static_cast<REAL>(s(74)),true,settings.at("appearance").at("theme").get<std::string>());
    const int nav_y = pad+std::max(90,s(98)), nav_h = std::max(42,s(46)), nav_gap = std::max(7,s(9));
    const auto nav_colors=navigation_colors(p);
    const auto nav_selected=nav_colors[0],nav_unselected=nav_colors[1];
    // Prepare both tiny sprites during menu prewarm, before any tab click.
    brand::navigation_brush(nav_selected);brand::navigation_brush(nav_unselected);
    for (size_t i=0; i<pages().size(); ++i) {
        RECT box{pad+s(10), nav_y+static_cast<int>(i)*(nav_h+nav_gap),
                 sidebar-s(10), nav_y+static_cast<int>(i)*(nav_h+nav_gap)+nav_h};
        if (static_cast<int>(i)==page_) {
            LinearGradientBrush selected(Point(box.left,box.top),Point(box.right,box.bottom),
                                          p.tinted_controls?p.accent_dim:parse_color("#20567E"),
                                          p.tinted_controls?p.surface:parse_color("#173651"));
            GraphicsPath shape;
            const REAL radius=static_cast<REAL>(s(11)),d=radius*2;
            const REAL x=static_cast<REAL>(box.left),y=static_cast<REAL>(box.top),
                w=static_cast<REAL>(box.right-box.left),h=static_cast<REAL>(box.bottom-box.top);
            shape.AddArc(x,y,d,d,180,90); shape.AddArc(x+w-d,y,d,d,270,90);
            shape.AddArc(x+w-d,y+h-d,d,d,0,90); shape.AddArc(x,y+h-d,d,d,90,90);
            shape.CloseFigure(); g.FillPath(&selected,&shape);
            brand::round_outline(g,RectF(x+.5f,y+.5f,w-1.f,h-1.f),radius,p.tinted_controls?p.border:parse_color("#32638A"));
        }
        nav_icon(g,(static_cast<int>(i)==appearance_page?3:static_cast<int>(i)),box.left+s(15),box.top+s(12),
                 static_cast<int>(i)==page_?nav_selected:nav_unselected);
        text(g,translate(settings,pages()[i].title),box.left+s(47),box.top+s(11),
             box.right-box.left-s(55),box.bottom-box.top-s(10),
             std::max(12,s(14)),false,static_cast<int>(i)==page_?p.text:(p.tinted_controls?p.muted:parse_color("#C0D2E1")),true);
        hits_.push_back({box,{},static_cast<int>(i),-1});
    }
    text(g,translate(settings,pages()[page_].title),left+s(24),top+s(18),
         right-left-s(48),s(43),std::max(24,s(29)),true,p.text);
    const int divider=top+std::max(69,s(76));
    const auto& controls = pages()[page_].controls;
#if AERIS_READ_ONLY_EXTERNAL
    if(page_==0) {
        // Keep the Silent controls compact instead of stretching every card
        // across the entire content panel. Rendering and input share the boxes.
        const int x=left+s(22),y=divider+s(17),gap=s(12);
        const int card_w=std::min((right-left-s(44)-gap)/2,s(220)),width=2*card_w+gap;
        auto item=[&](int index,RECT box){auto value=draw_control(g,p,controls[index],settings,box,scale,true);hits_.push_back({box,value,-1,index});};
        const int toggle_w=card_w;
        for(int i=0;i<2;++i)item(i,{x+i*(toggle_w+gap),y,x+i*(toggle_w+gap)+toggle_w,y+s(62)});
        text(g,translate(settings,L"Target selection"),x,y+s(84),width,s(24),s(14),true,p.muted);
        const int half=card_w;
        item(3,{x,y+s(117),x+half,y+s(179)});item(2,{x+half+gap,y+s(117),x+width,y+s(179)});
        text(g,translate(settings,L"Working range"),x,y+s(210),width,s(24),s(14),true,p.muted);
        item(4,{x,y+s(243),x+half,y+s(305)});item(5,{x+half+gap,y+s(243),x+width,y+s(305)});
        item(6,{x,y+s(317),x+width,y+s(379)});
        item(7,{x,y+s(391),x+width,y+s(453)});
    }
    else
    if(page_==1) {render_esp(g,settings,{left+s(22),divider+s(17),right-s(22),bottom-s(16)},scale);}
    else
    if(page_==6) {render_drone_fpv(g,settings,{left+s(22),divider+s(17),right-s(22),bottom-s(16)},scale);}
    else
    if(page_==5) {render_teleport(g,settings,{left+s(22),divider+s(17),right-s(22),bottom-s(16)},scale);}
    else
    if(page_==4) {
        const int x=left+s(22), y=divider+s(17), w=right-left-s(44), gap=s(12), cw=(w-gap)/2;
        for(int i=0;i<4;++i){const int xx=x+(i%2)*(cw+gap),yy=y+(i/2)*s(80);RECT box{xx,yy,xx+cw,yy+s(68)};auto value=draw_control(g,p,controls[i],settings,box,scale);hits_.push_back({box,value,-1,i});}
        text(g,status,x,y+s(330),w,s(64),s(12),false,p.muted);
    }
    else
#endif
    if (controls.empty()) {
        brand::round_rect(g,RectF(static_cast<REAL>(left+22),static_cast<REAL>(divider+22),
                          static_cast<REAL>(right-left-44),static_cast<REAL>(bottom-divider-72)),
                          11.f,p.raised);
        text(g,translate(settings,L"Connection"),left+44,divider+44,right-left-88,32,s(17),true,p.text);
        text(g,status,left+44,divider+84,right-left-88,45,s(16),true,p.accent);
    } else {
        const int content_t=divider+s(17), content_b=bottom-s(page_==3?105:16), gap=std::max(9,s(10));
        const int col_gap=std::max(12,s(14));
        const int inner=right-left-s(44), col_w=(inner-col_gap)/2;
        const bool esp_group=page_==1;
        const int rows=page_==0?static_cast<int>((controls.size()+1)/2):page_==appearance_page?static_cast<int>(controls.size()):esp_group?5:3;
        const int row_h=std::max(page_==0&&rows>6?36:52,std::min(s(70),
            (content_b-content_t-gap*(rows-1)-(esp_group?s(28):0))/std::max(1,rows)));
        if(esp_group) {
            text(g,translate(settings,L"Player"),left+s(24),content_t,col_w,s(24),
                 std::max(13,s(16)),true,parse_color("#BED8EA"));
            text(g,translate(settings,L"Car"),left+s(24)+col_w+col_gap,content_t,
                 col_w,s(24),std::max(13,s(16)),true,parse_color("#BED8EA"));
        }
        for (size_t i=0; i<controls.size(); ++i) {
            const Control& c=controls[i];
            const int col=esp_group?(i==controls.size()-1?1:0):page_==appearance_page?0:page_==3?(i<4?static_cast<int>(i)/2:static_cast<int>(i)-4):
                static_cast<int>(i)/rows;
            const int row=esp_group?(i==controls.size()-1?0:static_cast<int>(i)):
                page_==appearance_page?static_cast<int>(i):page_==3?(i<4?static_cast<int>(i)%2:2):static_cast<int>(i)%rows;
            const int x=left+s(22)+col*(col_w+col_gap);
            const int y=content_t+(esp_group?s(28):0)+row*(row_h+gap);
            RECT box{x,y,x+col_w,y+row_h};
            RECT value_box=draw_control(g,p,c,settings,box,scale);
            hits_.push_back({box,value_box,-1,static_cast<int>(i)});
        }
#if AERIS_READ_ONLY_EXTERNAL
        if(page_==appearance_page) {
            text(g,translate(settings,L"Recording privacy"),left+s(22)+col_w+col_gap,content_t,col_w,s(28),s(16),true,p.text);
            text(g,translate(settings,L"Windowed or borderless mode required"),left+s(22)+col_w+col_gap,content_t+s(42),col_w,s(66),s(13),false,p.muted);
            text(g,translate(settings,L"OBS: Window Capture (WGC) or Display Capture. Game Capture is unreliable."),left+s(22)+col_w+col_gap,content_t+s(130),col_w,s(120),s(13),false,p.muted);
        }
#endif
    }
    const auto first_line=status.substr(0,status.find(L'\n'));
    text(g,first_line,pad+s(16),bottom-s(66),sidebar-pad-s(32),s(52),s(12),false,p.muted);
    if(page_==3)text(g,status,left+s(24),bottom-s(85),right-left-s(48),s(65),s(12),false,p.muted);
    if(keyboard_focus_&&focused_>=0&&size_t(focused_)<hits_.size()) {
        const auto r=hits_[focused_].box;
        brand::round_outline(g,RectF(static_cast<REAL>(r.left)+2.5f,static_cast<REAL>(r.top)+2.5f,
            static_cast<REAL>(r.right-r.left)-5.f,static_cast<REAL>(r.bottom-r.top)-5.f),
            static_cast<REAL>(std::max(8,s(10))),p.accent);
    }
    g.Flush(FlushIntentionSync);
    return bitmap_pixels(image,width_,height_);
}

Bitmap columns_menu_preview(const Json& settings) {
    // Review-only concept. It shares real controls/values and drawing with the
    // application, but does not install a layout or create input hit boxes.
    constexpr int width=980,height=670,panel_width=300,gap=20,panel_top=96;
    Gdiplus::Bitmap image(width,height,PixelFormat32bppARGB);Graphics g(&image);
    g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(0,0,0,0));const auto p=palette(settings);
    brand::logo(g,20.f,8.f,150.f,65.f,true,settings.at("appearance").at("theme").get<std::string>());
    text(g,translate(settings,L"Preview"),200,26,220,26,13,false,p.muted);
    const std::array<int,3> source_pages{0,1,appearance_page};
    for(int column=0;column<3;++column) {
        const auto& page=pages()[source_pages[column]];
        const int count=column==1?6:std::min(6,int(page.controls.size()));
        const int x=20+column*(panel_width+gap),panel_height=70+count*70+(column==1?64:0);
        brand::round_rect(g,RectF(REAL(x),REAL(panel_top),REAL(panel_width),REAL(panel_height)),12.f,p.surface);
        brand::round_rect(g,RectF(REAL(x),REAL(panel_top),REAL(panel_width),58.f),12.f,p.accent_dim);
        nav_icon(g,column==2?3:column,x+16,panel_top+17,p.text);
        text(g,translate(settings,page.title),x+50,panel_top+14,panel_width-66,36,22,true,p.text);
        for(int row=0;row<count;++row) {
            const int y=panel_top+70+row*70;
            draw_control(g,p,page.controls[row],settings,{x+14,y,x+panel_width-14,y+62},1.,true);
        }
        if(column==1) {
            const int y=panel_top+70+count*70;
            text(g,translate(settings,L"Colors"),x+18,y+2,panel_width-36,24,13,false,p.muted);
            const std::array<const char*,4> roles{"enemy_box_color","enemy_skeleton_color","friendly_box_color","friendly_skeleton_color"};
            for(int i=0;i<4;++i) {
                const auto rgb=settings.at("esp").value(roles[i],uint32_t(0xffffff));
                const Color color(255,BYTE(rgb>>16),BYTE(rgb>>8),BYTE(rgb));
                brand::round_rect(g,RectF(REAL(x+18+i*67),REAL(y+30),54.f,20.f),5.f,color);
            }
        }
    }
    g.Flush(FlushIntentionSync);return bitmap_pixels(image,width,height);
}

RECT Menu::control_value_rect(const std::string& section,const std::string& key)const {
 if(hits_page_!=page_)return {};for(const auto&hit:hits_)if(hit.control>=0&&size_t(hit.control)<pages()[page_].controls.size()){
 const auto&c=pages()[page_].controls[hit.control];if(c.section==section&&c.key==key)return hit.value;}return {};
}
RECT Menu::toggle_motion_rect(const MenuChange& change) const {
    if(hits_page_!=page_)return {};
    for(const auto& hit:hits_)if(hit.control>=0&&size_t(hit.control)<pages()[page_].controls.size()){
        const auto& c=pages()[page_].controls[hit.control];
        if(c.kind==ControlKind::toggle&&c.section==change.section&&c.key==change.key)
            return {hit.value.left-2,hit.value.top-2,hit.value.right+2,hit.value.bottom+2};
    }
    return {};
}
Bitmap Menu::render_toggle_motion(const Json& settings,RECT area,double position) const {
    const int w=area.right-area.left,h=area.bottom-area.top;
    if(w<5||h<5||area.left<0||area.top<0||area.right>width_||area.bottom>height_)throw std::runtime_error("Toggle motion bounds");
    Gdiplus::Bitmap image(w,h,PixelFormat32bppARGB);Graphics g(&image);
    g.SetSmoothingMode(SmoothingModeAntiAlias);const auto p=palette(settings);g.Clear(p.raised);
    draw_toggle(g,p,{2,2,w-2,h-2},scale_,position);g.Flush(FlushIntentionSync);
    return bitmap_pixels(image,w,h);
}
Bitmap Menu::render_active_slider_patch(const Json& settings) const {
    if(!has_slider_patch() || active_.control<0 ||
       static_cast<size_t>(active_.control)>=pages()[page_].controls.size())
        throw std::runtime_error("No active slider to render");
    const RECT box=active_slider_rect();
    const int width=box.right-box.left,height=box.bottom-box.top;
    if(width<=0 || height<=0 || width>2048 || height>2048)
        throw std::runtime_error("Invalid active slider rectangle");
    if(active_color_patch()) {
        auto surface=render_esp_color_surface(settings);
        return bitmap_pixels(*surface,width,height);
    }
    Gdiplus::Bitmap image(width,height,PixelFormat32bppARGB);
    Graphics g(&image);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const Palette p=palette(settings);
    g.Clear(p.surface);
    g.TranslateTransform(static_cast<REAL>(-box.left),static_cast<REAL>(-box.top));
    draw_control(g,p,pages()[page_].controls[active_.control],settings,box,scale_,AERIS_READ_ONLY_EXTERNAL&&page_==0);
    if(keyboard_focus_&&focused_>=0&&size_t(focused_)<hits_.size()&&hits_[focused_].control==active_.control) {
        brand::round_outline(g,RectF(static_cast<REAL>(box.left)+2.5f,static_cast<REAL>(box.top)+2.5f,
            static_cast<REAL>(width)-5.f,static_cast<REAL>(height)-5.f),
            static_cast<REAL>(std::max(8,int(std::lround(10*scale_)))),p.accent);
    }
    g.Flush(FlushIntentionSync);
    return bitmap_pixels(image,width,height);
}

Json Menu::slider_value(const Hit& hit, int x) const {
    const Control& c=pages()[page_].controls[hit.control];
    const Json spec=schema().at(c.section+"."+c.key);
    const double a=spec.at("minimum").get<double>(), b=spec.at("maximum").get<double>();
    double fraction=std::clamp((x-hit.value.left)/static_cast<double>(std::max(1,static_cast<int>(hit.value.right-hit.value.left))),0.0,1.0);
    double value=a+fraction*(b-a);
    if (!spec.at("step").is_null()) { const double step=spec.at("step").get<double>(); value=std::round(value/step)*step; }
    value=std::clamp(value,a,b);
    return spec.at("kind")=="int"?Json(static_cast<int>(std::lround(value))):Json(value);
}
bool Menu::active_changes_palette() const {
    // ESP color patches include the preview; the distance slider does not
    // alter this fixed menu illustration.
    return dragging_ && active_.control >= 0 &&
        static_cast<size_t>(active_.control) < pages()[page_].controls.size() &&
        pages()[page_].controls[active_.control].section == "appearance" &&
        pages()[page_].controls[active_.control].key == "glass_strength";
}
bool Menu::pointer_down(int x,int y,const Json& settings,MenuChange& change) {
    if(keyboard_focus_)color_background_.reset();
    cancel_drag();keyboard_focus_=false;
    if(hits_page_!=page_) return false;
    for (const Hit& hit:hits_) {
        if (!inside(hit.box,x,y)) continue;
        focused_=int(&hit-hits_.data());
        if (hit.page>=0) { page_=hit.page; return false; }
        if(hit.action>=0) {
            if(hit.action>=500)return drone_fpv_action(hit,change);
            if(hit.action>=400)return teleport_action(hit,change);
            if(hit.action>=300){change={"@app",app_actions.at(hit.action-300),true};return true;}
            if(hit.action>=200)return false;
            if(hit.action>=100) {active_=hit;dragging_=true;
                change={"esp",pages()[1].controls[hit.control].key,picker_value(hit,x,y,settings)};return true;}
            return action(hit,1,settings,change);
        }
        const Control& c=pages()[page_].controls[hit.control];
        change.section=c.section; change.key=c.key;
        const Json& current=settings.at(c.section).at(c.key);
        if(c.kind==ControlKind::color){esp_color_=hit.control;color_background_.reset();++view_revision_;return false;}
        if (c.kind==ControlKind::toggle) change.value=toggled_value(c,current);
        else if (c.kind==ControlKind::choice) {
            if(c.choices.empty()) return false;
            size_t index=0;
            for (size_t i=0;i<c.choices.size();++i) if(c.choices[i].second==current){index=i+1;break;}
            change.value=c.choices[index%c.choices.size()].second;
        } else {
            RECT clickable=hit.value;
            clickable.left-=6; clickable.right+=6;
            clickable.top-=6; clickable.bottom+=6;
            if (!inside(clickable,x,y)) return false;
            dragging_=true; active_=hit; change.value=slider_value(hit,x);
        }
        return true;
    }
    return false;
}
bool Menu::pointer_move(int x,int y,const Json& settings,MenuChange& change) {
    if (!dragging_) return false;
    const Control& c=pages()[page_].controls[active_.control];
    change={c.section,c.key,active_.action>=100?picker_value(active_,x,y,settings):slider_value(active_,x)};
    return change.value!=settings.at(c.section).at(c.key);
}
bool Menu::adjust(const Hit& hit,int steps,const Json& settings,MenuChange& change) {
    if(hit.action>=0)return action(hit,steps,settings,change);
    if(!steps||hit.control<0||size_t(hit.control)>=pages()[page_].controls.size()) return false;
    const auto& c=pages()[page_].controls[hit.control];const auto& current=settings.at(c.section).at(c.key);
    change.section=c.section;change.key=c.key;
    if(c.kind==ControlKind::color){esp_color_=hit.control;color_background_.reset();++view_revision_;return false;}
    if(c.kind==ControlKind::toggle) change.value=toggled_value(c,current);
    else if(c.kind==ControlKind::choice) {
        if(c.choices.empty()) return false;
        int index{};for(size_t i=0;i<c.choices.size();++i) if(c.choices[i].second==current) index=int(i);
        const auto count=int(c.choices.size());index=((index+steps)%count+count)%count;change.value=c.choices[index].second;
    } else {
        const auto spec=schema().at(c.section+"."+c.key);const double a=spec.at("minimum"),b=spec.at("maximum");
        const double step=spec.at("step").is_null()?(b-a)/100:spec.at("step").get<double>();
        auto value=std::clamp(current.get<double>()+steps*step,a,b);
        if(!spec.at("step").is_null()) value=std::clamp(std::round(value/step)*step,a,b);
        change.value=spec.at("kind")=="int"?Json(int(std::lround(value))):Json(value);
    }
    return change.value!=current;
}
bool Menu::keyboard(unsigned key,bool backwards,const Json& settings,MenuChange& change) {
    released_patch_=false;
    if(page_==6&&drone_allies_view_&&drone_editing_){
        if(key==VK_TAB){drone_editing_=false;++view_revision_;}else return false;
    }
    if(hits_.empty()||hits_page_!=page_) return false;
    if(key==VK_TAB) {keyboard_focus_=true;const int count=int(hits_.size());focused_=focused_<0?(backwards?count-1:0):(focused_+(backwards?-1:1)+count)%count;return false;}
    if(focused_<0||size_t(focused_)>=hits_.size()) return false;
    const auto hit=hits_[focused_];
    int step=key==VK_LEFT||key==VK_DOWN?-1:key==VK_RIGHT||key==VK_UP||key==VK_RETURN||key==VK_SPACE?1:0;
    if(!step) return false;
    keyboard_focus_=true;
    if(hit.page>=0) {
        if(key==VK_RETURN||key==VK_SPACE) page_=hit.page;
        else {page_=(page_+step+int(pages().size()))%int(pages().size());focused_=page_;}
        dragging_=false;return false;
    }
    if(hit.action==101&&(key==VK_LEFT||key==VK_RIGHT||key==VK_UP||key==VK_DOWN)) {
        const auto& keyname=pages()[1].controls[hit.control].key;
        auto& picker=pickers_[hit.control-6];auto hsv=picker.sync(settings.at("esp").at(keyname));
        if(key==VK_LEFT||key==VK_RIGHT)hsv.s=std::clamp(hsv.s+step*.01,0.,1.);
        else hsv.v=std::clamp(hsv.v+step*.01,0.,1.);
        ++view_revision_;change={"esp",keyname,picker.set(hsv)};return change.value!=settings.at("esp").at(keyname);
    }
    if(hit.action>=500){if(key!=VK_SPACE&&key!=VK_RETURN)return false;return drone_fpv_action(hit,change);}
    if(hit.action>=400){if(key!=VK_SPACE&&key!=VK_RETURN)return false;return teleport_action(hit,change);}
    if(hit.action>=300){if(key!=VK_SPACE&&key!=VK_RETURN)return false;change={"@app",app_actions.at(hit.action-300),true};return true;}
    if(hit.action>=200)return false;
    return adjust(hit,step,settings,change);
}
bool Menu::wheel(int x,int y,int delta,const Json& settings,MenuChange& change) {
    released_patch_=false;
    keyboard_focus_=false;
    if(hits_page_!=page_) return false;
    const auto hit=std::find_if(hits_.begin(),hits_.end(),[&](const auto& h){return inside(h.box,x,y);});
    if(hit==hits_.end()||(hit->control<0&&hit->action<0)) {wheel_remainder_=0;wheel_owner_=-1;return false;}
    focused_=int(hit-hits_.begin());
    if(wheel_owner_!=focused_) {wheel_owner_=focused_;wheel_remainder_=0;}
    wheel_remainder_+=delta;
    const auto steps=wheel_remainder_/WHEEL_DELTA;wheel_remainder_%=WHEEL_DELTA;
    if(hit->action>=500){if(hit->action==500)drone_scroll_-=steps;++view_revision_;return false;}
    if(hit->action>=400){if(hit->action==400)player_scroll_-=steps;++view_revision_;return false;}
    if(hit->action>=200){
        if(hit->action>=210&&hit->action<220)player_scroll_-=steps;
        if(hit->action>=220&&hit->action<230)drone_scroll_-=steps;
        ++view_revision_;return false;
    }
    return adjust(*hit,steps,settings,change);
}
}
