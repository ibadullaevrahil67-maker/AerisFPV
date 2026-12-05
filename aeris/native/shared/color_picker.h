#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace aeris {
struct Hsv {double h{},s{},v{};};
inline Hsv rgb_hsv(uint32_t rgb,double achromatic_hue=0) {
 const double r=((rgb>>16)&255)/255.,g=((rgb>>8)&255)/255.,b=(rgb&255)/255.;
 const auto hi=std::max({r,g,b}),lo=std::min({r,g,b}),d=hi-lo;
 double h=achromatic_hue;
 if(d>0){h=hi==r?60*std::fmod((g-b)/d,6.):hi==g?60*((b-r)/d+2):60*((r-g)/d+4);if(h<0)h+=360;}
 return {h,hi>0?d/hi:0,hi};
}
inline uint32_t hsv_rgb(Hsv hsv) {
 const double h=std::fmod(std::fmod(hsv.h,360.)+360.,360.)/60.,s=std::clamp(hsv.s,0.,1.),v=std::clamp(hsv.v,0.,1.);
 const double c=v*s,x=c*(1-std::abs(std::fmod(h,2.)-1)),m=v-c;
 double r{},g{},b{};if(h<1){r=c;g=x;}else if(h<2){r=x;g=c;}else if(h<3){g=c;b=x;}else if(h<4){g=x;b=c;}else if(h<5){r=x;b=c;}else {r=c;b=x;}
 auto channel=[&](double q){return uint32_t(std::lround((q+m)*255));};
 return (channel(r)<<16)|(channel(g)<<8)|channel(b);
}
// Keep the user's coordinates instead of reconstructing them from 8-bit RGB.
// In particular, black/gray cannot encode the selected hue and saturation.
struct PickerState {
 Hsv hsv{};
 uint32_t rgb{};
 bool loaded{};
 Hsv value(uint32_t current) const {return loaded&&current==rgb?hsv:rgb_hsv(current,hsv.h);}
 Hsv sync(uint32_t current) {hsv=value(current);rgb=current;loaded=true;return hsv;}
 uint32_t set(Hsv next) {hsv=next;rgb=hsv_rgb(next);loaded=true;return rgb;}
};
}
