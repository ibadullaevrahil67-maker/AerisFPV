#pragma once
#include "menu.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace echo {
// Display-only transitions between cached renders. Settings and hit regions
// already describe the destination; animation never delays a feature change.
class MenuMotion {
    Bitmap from_,to_,target_;
    RECT bounds_{};
    uint64_t started_{};
    unsigned duration_{};
    static bool valid(const Bitmap& b) {return b.width>0&&b.height>0&&b.rgba.size()==size_t(b.width)*b.height*4;}
    static Bitmap crop(const Bitmap& b,RECT r) {
        Bitmap result{int(r.right-r.left),int(r.bottom-r.top),{}};
        result.rgba.resize(size_t(result.width)*result.height*4);
        for(int y=0;y<result.height;++y)
            std::copy_n(b.rgba.data()+(size_t(y+r.top)*b.width+r.left)*4,size_t(result.width)*4,
                        result.rgba.data()+size_t(y)*result.width*4);
        return result;
    }
public:
    bool running() const {return duration_!=0;}
    RECT bounds() const {return bounds_;}
    const Bitmap& target() const {return target_;}
    void reset() {duration_=0;from_={};to_={};target_={};bounds_={};}
    bool begin(const Bitmap& before,const Bitmap& after,uint64_t now,unsigned duration,RECT extra={}) {
        reset();
        if(!valid(before)||!valid(after)||before.width!=after.width||before.height!=after.height||!duration)return false;
        RECT r{after.width,after.height,0,0};
        for(int y=0;y<after.height;++y)for(int x=0;x<after.width;++x){
            const size_t i=(size_t(y)*after.width+x)*4;
            if(std::equal(before.rgba.data()+i,before.rgba.data()+i+4,after.rgba.data()+i))continue;
            r.left=std::min(r.left,LONG(x));r.top=std::min(r.top,LONG(y));
            r.right=std::max(r.right,LONG(x+1));r.bottom=std::max(r.bottom,LONG(y+1));
        }
        if(r.right<=r.left||r.bottom<=r.top)return false;
        if(extra.right>extra.left&&extra.bottom>extra.top){
            r.left=std::min(r.left,std::clamp(extra.left,0L,LONG(after.width)));
            r.top=std::min(r.top,std::clamp(extra.top,0L,LONG(after.height)));
            r.right=std::max(r.right,std::clamp(extra.right,0L,LONG(after.width)));
            r.bottom=std::max(r.bottom,std::clamp(extra.bottom,0L,LONG(after.height)));
        }
        bounds_=r;from_=crop(before,r);to_=crop(after,r);target_=after;started_=now;duration_=duration;return true;
    }
    double progress(uint64_t now) const {
        const double t=duration_?std::clamp(double(now>started_?now-started_:0)/duration_,0.,1.):1.;
        return t*t*(3-2*t);
    }
    Bitmap frame(uint64_t now) const {
        const unsigned weight=unsigned(std::lround(progress(now)*1024));
        if(!weight)return from_;if(weight==1024)return to_;
        Bitmap result=from_;
        for(size_t i=0;i<result.rgba.size();i+=4){
            const auto* a=reinterpret_cast<const unsigned char*>(from_.rgba.data()+i);
            const auto* b=reinterpret_cast<const unsigned char*>(to_.rgba.data()+i);
            auto* d=reinterpret_cast<unsigned char*>(result.rgba.data()+i);
            const unsigned alpha=a[3]*(1024-weight)+b[3]*weight;
            d[3]=static_cast<unsigned char>((alpha+512)/1024);
            for(int c=0;c<3;++c)d[c]=alpha?static_cast<unsigned char>(
                (a[c]*a[3]*(1024-weight)+b[c]*b[3]*weight+alpha/2)/alpha):0;
        }
        return result;
    }
    static void paste(Bitmap& canvas,RECT area,const Bitmap& patch) {
        if(!valid(canvas)||!valid(patch)||area.left<0||area.top<0||area.right>canvas.width||area.bottom>canvas.height||
           area.right-area.left!=patch.width||area.bottom-area.top!=patch.height)throw std::runtime_error("Menu motion patch bounds");
        for(int y=0;y<patch.height;++y)
            std::copy_n(patch.rgba.data()+size_t(y)*patch.width*4,size_t(patch.width)*4,
                        canvas.rgba.data()+(size_t(y+area.top)*canvas.width+area.left)*4);
    }
};
}
