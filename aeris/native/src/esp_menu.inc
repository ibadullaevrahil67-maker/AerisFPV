// The sample is built in and never reads or represents a game character.
static Color esp_rgb(uint32_t v,BYTE alpha=255) {return Color(alpha,BYTE(v>>16),BYTE(v>>8),BYTE(v));}
Json Menu::picker_value(const Hit& hit,int x,int y,const Json& settings) {
    const auto index=hit.control-6;
    auto& picker=pickers_[index];auto hsv=picker.sync(settings.at("esp").at(pages()[1].controls[hit.control].key));
    if(hit.action==100)hsv.h=359.999*std::clamp((x-hit.value.left)/double(std::max(1L,hit.value.right-hit.value.left-1)),0.,1.);
    else {hsv.s=std::clamp((x-hit.value.left)/double(std::max(1L,hit.value.right-hit.value.left-1)),0.,1.);hsv.v=1-std::clamp((y-hit.value.top)/double(std::max(1L,hit.value.bottom-hit.value.top-1)),0.,1.);}
    if(hsv.h!=picker.hsv.h||hsv.s!=picker.hsv.s||hsv.v!=picker.hsv.v)++view_revision_;
    return picker.set(hsv);
}
bool Menu::action(const Hit& hit,int step,const Json& settings,MenuChange& change) {
    if(!step)return false;
    if(hit.action==0||hit.action==1){esp_tab_=hit.action;color_background_.reset();focused_=-1;hits_page_=-1;++view_revision_;return false;}
    if(hit.action==2||hit.action==3){
        const bool ally=hit.action==3;
        if(esp_preview_ally_!=ally){esp_preview_ally_=ally;++view_revision_;}
        return false;
    }
    if(hit.action>=100) {
        const auto& key=pages()[1].controls[hit.control].key;const uint32_t old=settings.at("esp").at(key);
        auto& picker=pickers_[hit.control-6];auto hsv=picker.sync(old);
        if(hit.action==100)hsv.h=std::fmod(hsv.h+step*3+360.,360.);
        else hsv.v=std::clamp(hsv.v+step*.01,0.,1.);
        ++view_revision_;change={"esp",key,picker.set(hsv)};return change.value!=old;
    }
    return false;
}
// Coordinates belong only to the supplied menu illustration, never to gameplay.
static RectF esp_preview_rect(RECT area,double scale) {
    const float split=float(area.left+(area.right-area.left)*.53);
    const float panel_width=float(area.right)-split;
    const float height=float(area.bottom-area.top-105*scale);
    const float aspect=551.f/1401.f;
    const float width=std::min(float(panel_width-56*scale),height*aspect);
    return {split+(panel_width-width)*.5f,float(area.top+86*scale),width,width/aspect};
}
static void esp_preview_overlay(Graphics& g,const Json& settings,RECT area,double scale,bool colors,int role) {
    const auto& esp=settings.at("esp");const auto pal=aeris::esp_palette(esp);
    const bool ally=role>=8;
    const bool box=colors?role%2==0:esp.value("box",false);
    const bool skeleton=colors?role%2==1:esp.value("skeleton",false);
    const auto r=esp_preview_rect(area,scale);
    const auto cycle=aeris::rgb_cycle(aeris::rgb_cycle_time());
    if(box){Pen pen(esp_rgb(esp.value(aeris::rgb_setting(ally,false),false)?cycle:aeris::esp_color(pal,"team",ally,aeris::EspVisibility::Unknown,false)),2.f*float(scale));g.DrawRectangle(&pen,r);}
    if(skeleton){
        const std::array<PointF,17> joints{{{.50f,.095f},{.50f,.175f},{.50f,.28f},{.50f,.48f},
            {.17f,.225f},{.08f,.365f},{.095f,.50f},{.83f,.225f},{.92f,.365f},{.905f,.50f},
            {.36f,.49f},{.30f,.70f},{.24f,.945f},{.64f,.49f},{.70f,.70f},{.76f,.945f},{.50f,.20f}}};
        const std::array<std::array<int,2>,15> links{{{1,16},{16,2},{16,4},{16,7},{2,3},{4,5},{5,6},{7,8},{8,9},{3,10},{10,11},{11,12},{3,13},{13,14},{14,15}}};
        auto point=[&](PointF p){return PointF(r.X+p.X*r.Width,r.Y+p.Y*r.Height);};
        Pen pen(esp_rgb(esp.value(aeris::rgb_setting(ally,true),false)?cycle:aeris::esp_color(pal,"team",ally,aeris::EspVisibility::Unknown,true)),2.4f*float(scale));
        pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        for(const auto& link:links)g.DrawLine(&pen,point(joints[link[0]]),point(joints[link[1]]));
        const auto head=point(joints[0]);const float radius=r.Height*.070f;
        g.DrawEllipse(&pen,head.X-radius,head.Y-radius,radius*2,radius*2);
        g.DrawLine(&pen,PointF(head.X,head.Y+radius),point(joints[1]));
    }
}
bool Menu::active_color_patch() const {
#if AERIS_READ_ONLY_EXTERNAL
    return has_slider_patch()&&page_==1&&esp_tab_==1&&active_.action>=100&&bool(color_background_);
#else
    return false;
#endif
}
void Menu::render_esp_color_overlay(Graphics& g,const Json& settings,RECT area,double scale) const {
#if AERIS_READ_ONLY_EXTERNAL
    auto s=[&](double v){return int(std::lround(v*scale));};
    const int left=area.left,top=area.top,split=left+int((area.right-left)*.53),edit_right=split-s(18);
    const auto& controls=pages()[1].controls;const auto& esp=settings.at("esp");
    const int cardw=(edit_right-left-s(8))/2;
    for(int i=6;i<10;++i){const int x=left+(i-6)%2*(cardw+s(8)),y=top+s(68+(i-6)/2*52);
        brand::round_rect(g,RectF(float(x+cardw-s(30)),float(y+s(11)),float(s(22)),float(s(23))),float(s(4)),esp_rgb(esp.at(controls[i].key)));
    }
    const auto hsv=pickers_[esp_color_-6].value(esp.at(controls[esp_color_].key));
    RECT sv{left,top+s(227),edit_right,top+s(386)};
    LinearGradientBrush sat(Point(sv.left,sv.top),Point(sv.right,sv.top),Color(255,255,255,255),esp_rgb(aeris::hsv_rgb({hsv.h,1,1})));
    g.FillRectangle(&sat,RectF(float(sv.left),float(sv.top),float(sv.right-sv.left),float(sv.bottom-sv.top)));
    LinearGradientBrush val(Point(sv.left,sv.top),Point(sv.left,sv.bottom),Color(0,0,0,0),Color(255,0,0,0));
    g.FillRectangle(&val,RectF(float(sv.left),float(sv.top),float(sv.right-sv.left),float(sv.bottom-sv.top)));
    const float cx=float(sv.left+(sv.right-sv.left-1)*hsv.s),cy=float(sv.top+(sv.bottom-sv.top-1)*(1-hsv.v));
    Pen ring(Color(255,255,255,255),2);g.DrawEllipse(&ring,cx-s(5),cy-s(5),float(s(10)),float(s(10)));
    RECT hue{left,top+s(399),edit_right,top+s(418)};
    const int hx=hue.left+int(hsv.h/360*(hue.right-hue.left-1));line(g,Color(255,255,255,255),hx,hue.top-s(2),hx,hue.bottom+s(2),2);
    esp_preview_overlay(g,settings,area,scale,true,esp_color_);
#endif
}
std::shared_ptr<Gdiplus::Bitmap> Menu::render_esp_color_surface(const Json& settings) const {
    if(!color_background_)throw std::runtime_error("Color preview cache missing");
    const int w=color_area_.right-color_area_.left,h=color_area_.bottom-color_area_.top;
    auto surface=std::make_shared<Gdiplus::Bitmap>(w,h,PixelFormat32bppARGB);
    Graphics g(surface.get());g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.DrawImage(color_background_.get(),0,0,w,h);
    g.TranslateTransform(float(-color_area_.left),float(-color_area_.top));
    render_esp_color_overlay(g,settings,color_content_area_,scale_);g.Flush(FlushIntentionSync);
    return surface;
}
bool Menu::rgb_preview_enabled(const Json& settings) const {
    if(page_!=1||!rgb_preview_background_)return false;
    const auto& esp=settings.at("esp");
    const bool ally=esp_tab_==1?esp_color_>=8:esp_preview_ally_;
    return (esp.value(aeris::rgb_setting(ally,false),false)&&(esp_tab_==1?esp_color_%2==0:esp.value("box",false)))||
           (esp.value(aeris::rgb_setting(ally,true),false)&&(esp_tab_==1?esp_color_%2==1:esp.value("skeleton",false)));
}
Bitmap Menu::render_rgb_preview_patch(const Json& settings) const {
    if(!rgb_preview_background_)throw std::runtime_error("RGB preview background missing");
    const int w=rgb_preview_area_.right-rgb_preview_area_.left,h=rgb_preview_area_.bottom-rgb_preview_area_.top;
    Gdiplus::Bitmap surface(w,h,PixelFormat32bppARGB);Graphics g(&surface);
    g.SetSmoothingMode(SmoothingModeAntiAlias);g.DrawImage(rgb_preview_background_.get(),0,0,w,h);
    g.TranslateTransform(float(-rgb_preview_area_.left),float(-rgb_preview_area_.top));
    esp_preview_overlay(g,settings,rgb_preview_content_,scale_,esp_tab_==1,esp_tab_==1?esp_color_:esp_preview_ally_?8:6);
    g.Flush(FlushIntentionSync);return bitmap_pixels(surface,w,h);
}
void Menu::render_esp(Graphics& g,const Json& settings,RECT area,double scale,bool background_only) {
#if AERIS_READ_ONLY_EXTERNAL
    const auto p=palette(settings);auto s=[&](double v){return int(std::lround(v*scale));};
    const int left=area.left,top=area.top,w=area.right-area.left,split=left+int(w*.53),right=area.right,edit_right=split-s(18);
    if(esp_tab_==1&&!background_only) {
        // A full render rebuilds the static cache for the current role, theme,
        // language and geometry. Drag frames reuse it without fonts or artwork.
        // Include the marker's antialiased fringe when it reaches zero saturation.
        color_area_={left-s(8),top,right,area.bottom};color_content_area_=area;
        color_background_=std::make_shared<Gdiplus::Bitmap>(w+s(8),area.bottom-top,PixelFormat32bppARGB);
        Graphics background(color_background_.get());background.SetSmoothingMode(SmoothingModeAntiAlias);
        background.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);background.Clear(p.surface);
        background.TranslateTransform(float(-color_area_.left),float(-top));
        render_esp(background,settings,area,scale,true);background.Flush(FlushIntentionSync);
        auto surface=render_esp_color_surface(settings);
        g.DrawImage(surface.get(),color_area_.left,top,w+s(8),area.bottom-top);return;
    }
    const auto& controls=pages()[1].controls;const auto& esp=settings.at("esp");
    auto caption=[&](std::wstring label,int x,int y,int width,int height,int size,Color c){text(g,translate(settings,label),x,y,width,height,s(size),false,c);};
    auto button=[&](RECT box,std::wstring label,int action,bool selected){
        brand::round_rect(g,RectF(float(box.left),float(box.top),float(box.right-box.left),float(box.bottom-box.top)),float(s(7)),selected?p.accent_dim:p.raised);
        caption(label,box.left+s(10),box.top+s(7),box.right-box.left-s(16),s(23),12,selected?p.text:p.muted);hits_.push_back({box,box,-1,-1,action});
    };
    const int tabw=(edit_right-left-s(8))/2;
    button({left,top,left+tabw,top+s(34)},L"Elements",0,esp_tab_==0);
    button({left+tabw+s(8),top,edit_right,top+s(34)},L"Colors",1,esp_tab_==1);
    if(esp_tab_==0) {
        const std::array<int,9> order{0,1,2,14,15,16,3,5,4};
        const int row_step=std::min(s(48),std::max(s(36),(int(area.bottom)-top-s(43)-s(62)-s(24))/8));
        for(int row=0;row<9;++row){const int index=order[row],y=top+s(43)+row*row_step;
            RECT box{left,y,edit_right,y+(index==4?s(62):row_step-s(2))};auto value=draw_control(g,p,controls[index],settings,box,scale);hits_.push_back({box,value,-1,index});
        }
    } else {
        caption(L"Choose a color",left,top+s(43),edit_right-left,s(23),12,p.muted);
        const int cardw=(edit_right-left-s(8))/2;
        for(int i=6;i<10;++i){const int col=(i-6)%2,row=(i-6)/2,x=left+col*(cardw+s(8)),y=top+s(68+row*52);RECT box{x,y,x+cardw,y+s(44)};
            brand::round_rect(g,RectF(float(x),float(y),float(cardw),float(s(44))),float(s(8)),i==esp_color_?p.accent_dim:p.raised);
            caption(controls[i].label,x+s(8),y+s(10),cardw-s(44),s(28),11,p.text);
            RECT swatch{x+cardw-s(30),y+s(11),x+cardw-s(8),y+s(34)};hits_.push_back({box,swatch,-1,i});
        }
        pickers_[esp_color_-6].sync(esp.at(controls[esp_color_].key));
        caption(controls[esp_color_].label,left,top+s(182),edit_right-left,s(28),14,p.text);
        RECT sv{left,top+s(227),edit_right,top+s(386)};hits_.push_back({sv,sv,-1,esp_color_,101});
        RECT hue{left,top+s(399),edit_right,top+s(418)};
        for(int x=hue.left;x<hue.right;++x){Pen pen(esp_rgb(aeris::hsv_rgb({360.*(x-hue.left)/std::max(1L,hue.right-hue.left),1,1})));g.DrawLine(&pen,x,hue.top,x,hue.bottom);}
        hits_.push_back({hue,hue,-1,esp_color_,100});
        const int i=10+esp_color_-6;
        {
            RECT box{left,top+s(433),left+cardw,top+s(475)};
            auto value=draw_control(g,p,controls[i],settings,box,scale);hits_.push_back({box,value,-1,i});
        }
    }
    const int px=split,py=top,pw=right-px;
    brand::round_rect(g,RectF(float(px),float(py),float(pw),float(area.bottom-py)),float(s(12)),blend(p.surface,p.background,.45));
    caption(L"Preview",px+s(16),py+s(12),pw-s(32),s(28),14,p.text);
    if(esp_tab_==1)caption(controls[esp_color_].label,px+s(16),py+s(46),pw-s(32),s(26),12,p.muted);
    else {
        const int half=(pw-s(40))/2,x=px+s(16),y=py+s(46);
        button({x,y,x+half,y+s(30)},L"Enemy",2,!esp_preview_ally_);
        button({x+half+s(8),y,px+pw-s(16),y+s(30)},L"Teammate",3,esp_preview_ally_);
    }
    const auto r=esp_preview_rect(area,scale);brand::draw_image(g,114,r.X,r.Y,r.Width,r.Height);
    const bool ally=esp_tab_==1?esp_color_>=8:esp_preview_ally_;
    if(esp.value(aeris::rgb_setting(ally,false),false)||esp.value(aeris::rgb_setting(ally,true),false)) {
        const int margin=s(5);
        rgb_preview_area_={std::max(split,int(std::floor(r.X))-margin),int(std::floor(r.Y))-margin,
            std::min(right,int(std::ceil(r.X+r.Width))+margin),std::min(int(area.bottom),int(std::ceil(r.Y+r.Height))+margin)};
        rgb_preview_content_=area;
        const int bw=rgb_preview_area_.right-rgb_preview_area_.left,bh=rgb_preview_area_.bottom-rgb_preview_area_.top;
        rgb_preview_background_=std::make_shared<Gdiplus::Bitmap>(bw,bh,PixelFormat32bppARGB);
        Graphics cached(rgb_preview_background_.get());cached.Clear(blend(p.surface,p.background,.45));
        cached.TranslateTransform(float(-rgb_preview_area_.left),float(-rgb_preview_area_.top));
        brand::draw_image(cached,114,r.X,r.Y,r.Width,r.Height);cached.Flush(FlushIntentionSync);
    } else rgb_preview_background_.reset();
    if(esp_tab_==0)esp_preview_overlay(g,settings,area,scale,false,esp_preview_ally_?8:6);
#endif
}
