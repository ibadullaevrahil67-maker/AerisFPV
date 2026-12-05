#pragma once
#include "settings.h"
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace echo {
inline Gdiplus::Color parse_color(const char* hex,BYTE alpha=255) {
    unsigned value{};sscanf_s(hex+1,"%x",&value);
    return Gdiplus::Color(alpha,BYTE(value>>16),BYTE(value>>8),BYTE(value));
}
struct Palette { Gdiplus::Color background,sidebar,surface,raised,border,accent,accent_dim,text,muted; bool tinted_controls{}; };
inline Gdiplus::Color blend(const Gdiplus::Color& a,const Gdiplus::Color& b,double amount) {
    amount=std::clamp(amount,0.,1.);
    auto channel=[&](BYTE from,BYTE to){return BYTE(std::lround(from+(to-from)*amount));};
    return Gdiplus::Color(channel(a.GetA(),b.GetA()),channel(a.GetR(),b.GetR()),channel(a.GetG(),b.GetG()),channel(a.GetB(),b.GetB()));
}
inline Palette palette(const Json& settings) {
    const auto theme=settings.at("appearance").at("theme").get<std::string>();
    const char* colors[]={"#08111D","#0A1421","#0D1B2A","#14283C","#29445D","#45A9F8","#1D4E73"};
    if(theme=="crimson_glass"){static const char* values[]={"#111114","#1B1B20","#25262B","#303138","#48484F","#B0A4A9","#40363B"};std::copy(values,values+7,colors);}
    if(theme=="monochrome"){static const char* values[]={"#101215","#191B1F","#22252A","#2C3035","#454B51","#C4CDD2","#3A4248"};std::copy(values,values+7,colors);}
    if(theme=="emerald"){static const char* values[]={"#091510","#0D1C15","#142A20","#1A3529","#2D5140","#45D69A","#205B41"};std::copy(values,values+7,colors);}
    if(theme=="violet"){static const char* values[]={"#100D1C","#181225","#231A36","#302343","#514063","#B18AFF","#4C366C"};std::copy(values,values+7,colors);}
    Palette result={parse_color(colors[0]),parse_color(colors[1]),parse_color(colors[2]),parse_color(colors[3]),parse_color(colors[4]),parse_color(colors[5]),parse_color(colors[6]),parse_color("#F2F6FA"),parse_color("#A3B3C4")};
    result.tinted_controls=theme=="emerald"||theme=="violet";
    if(result.tinted_controls){result.text=parse_color("#EDF2F5");result.muted=parse_color(theme=="emerald"?"#9FBAB0":"#B2A8C5");}
    const auto strength=settings.at("appearance").at("glass_strength").get<double>();
    result.surface=blend(result.background,result.surface,.56+.40*strength);
    result.raised=blend(result.background,result.raised,.58+.40*strength);
    return result;
}
inline std::array<Gdiplus::Color,2> navigation_colors(const Palette& p) {
    return {p.tinted_controls?blend(p.accent,p.text,.55):parse_color("#B7E2FF"),
            p.tinted_controls?p.muted:parse_color("#9DBDD6")};
}
}
