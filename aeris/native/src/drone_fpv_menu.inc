// FPV internal guidance uses the same qualified roster as Teleport.
void Menu::render_drone_fpv(Graphics& g,const Json& settings,RECT area,double scale){
    auto s=[&](double n){return int(std::lround(n*scale));};const auto p=palette(settings);
    const auto state=settings.at("drone"), players=state.value("players",Json::array());
    const auto selected=state.value("selected",std::string{});
    auto button=[&](RECT r,const std::wstring& label,int action,Json value=nullptr,int index=-1,bool active=false,bool enabled=true){
        brand::round_rect(g,RectF(float(r.left),float(r.top),float(r.right-r.left),float(r.bottom-r.top)),8,active?p.accent_dim:p.raised);
        text(g,label,r.left+s(10),r.top+s(6),r.right-r.left-s(20),r.bottom-r.top-s(9),s(13),active,enabled?p.text:p.muted);
        if(enabled){hits_.push_back({r,r,-1,index,action});hits_.back().payload=std::move(value);}
    };
    const int top=area.top,width=area.right-area.left,gap=s(10);
    drone_ally_rows_=state.value("allies",Json::array());
    if(drone_allies_view_){
        text(g,L"Союзники",area.left,top,width,s(26),s(15),true,p.text);
        button({area.right-s(120),top,area.right,top+s(28)},L"К целям",505);
        text(g,L"Исключаются из автопилота по нику, без учёта регистра",area.left,top+s(34),width,s(40),s(12),false,p.muted);
        drone_ally_scroll_=std::clamp(drone_ally_scroll_,0,std::max(0,int(drone_ally_rows_.size())-5));
        for(int row=0;row<5;++row){const int i=drone_ally_scroll_+row,y=top+s(80+38*row);
            if(i>=int(drone_ally_rows_.size()))break;
            button({area.left,y,area.right-s(104),y+s(32)},teleport_wide(drone_ally_rows_[i].get<std::string>()),508,drone_ally_rows_[i],i);
            button({area.right-s(98),y,area.right,y+s(32)},L"Удалить",509,i,i);
        }
        button({area.left,top+s(278),area.left+width/2-gap/2,top+s(308)},L"‹",510);
        button({area.left+width/2+gap/2,top+s(278),area.right,top+s(308)},L"›",511);
        text(g,drone_ally_edit_>=0?L"Изменить ник (нажмите запись)":L"Добавить ник",area.left,top+s(318),width,s(24),s(13),true,p.text);
        button({area.left,top+s(346),area.right,top+s(380)},drone_ally_text_.empty()?L"Нажмите и введите ник":drone_ally_text_+(drone_editing_?L" |":L""),506,nullptr,-1,drone_editing_);
        button({area.left,top+s(392),area.left+width/2-gap/2,top+s(430)},L"Сохранить",507);
        button({area.left+width/2+gap/2,top+s(392),area.right,top+s(430)},L"Очистить ввод",512);
        return;
    }
    text(g,L"Цель автопилота",area.left,top,width-s(140),s(26),s(15),true,p.text);
    button({area.right-s(130),top,area.right,top+s(28)},L"Союзники",505);
    drone_scroll_=std::clamp(drone_scroll_,0,std::max(0,int(players.size())-4));
    bool available=false;for(const auto &row:players)if(row[0]==selected)available=true;
    for(int n=0;n<4;++n){int i=drone_scroll_+n,y=top+s(31)+n*s(33);
        if(i<int(players.size()))button({area.left,y,area.right,y+s(30)},teleport_wide(players[i][1].get<std::string>()),500,players[i][0],i,players[i][0]==selected);
        else if(n==0)text(g,L"Нет подтверждённых противников",area.left,y,width,s(28),s(13),false,p.muted);
    }
    button({area.left,top+s(169),area.left+width/2-gap/2,top+s(197)},L"‹",502);
    button({area.left+width/2+gap/2,top+s(169),area.right,top+s(197)},L"›",503);
    RECT box{area.left,top+s(208),area.right,top+s(274)};
    auto value=draw_control(g,p,pages()[6].controls[0],settings,box,scale,true);hits_.push_back({box,value,-1,0});
    button({area.left,top+s(288),area.left+width/2-gap/2,top+s(330)},L"Лететь к игроку",501,selected,-1,false,available&&state.value("ready",false));
    button({area.left+width/2+gap/2,top+s(288),area.right,top+s(330)},L"Стоп / ручное управление",504);
    text(g,teleport_wide(state.value("status",std::string{})),area.left,top+s(344),width,s(54),s(13),false,p.text);
    text(g,L"Текущий управляемый FPV-дрон · остановка: F9\nУправление при закрытом меню и активной игре",area.left,top+s(408),width,s(46),s(12),false,p.muted);
}
bool Menu::drone_fpv_action(const Hit& hit,MenuChange& change){
    if(hit.action==505){drone_allies_view_=!drone_allies_view_;drone_editing_=false;++view_revision_;return false;}
    if(hit.action==506){drone_editing_=true;++view_revision_;return false;}
    if(hit.action==508){drone_ally_edit_=hit.control;drone_ally_text_=teleport_wide(hit.payload.get<std::string>());drone_editing_=true;++view_revision_;return false;}
    if(hit.action==509){auto rows=drone_ally_rows_;const int i=hit.payload.get<int>();
        if(i>=0&&i<int(rows.size()))rows.erase(rows.begin()+i);else return false;
        drone_ally_edit_=-1;drone_ally_text_.clear();change={"drone","allies",rows};++view_revision_;return true;}
    if(hit.action==510||hit.action==511){drone_ally_scroll_+=hit.action==510?-5:5;++view_revision_;return false;}
    if(hit.action==512){drone_ally_edit_=-1;drone_ally_text_.clear();drone_editing_=false;++view_revision_;return false;}
    if(hit.action==507){
        int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,drone_ally_text_.data(),int(drone_ally_text_.size()),nullptr,0,nullptr,nullptr);
        if(bytes<=0)return false;
        std::string name(bytes,0);WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,drone_ally_text_.data(),int(drone_ally_text_.size()),name.data(),bytes,nullptr,nullptr);
        auto rows=drone_ally_rows_;
        if(drone_ally_edit_>=0&&drone_ally_edit_<int(rows.size()))rows[drone_ally_edit_]=name;
        else if(rows.size()<128)rows.push_back(name);else return false;
        drone_ally_text_.clear();drone_ally_edit_=-1;drone_editing_=false;++view_revision_;change={"drone","allies",rows};return true;
    }
    if(hit.action==502||hit.action==503){drone_scroll_+=hit.action==502?-4:4;++view_revision_;return false;}
    if(hit.action==500){change={"@drone","select",hit.payload};return true;}
    if(hit.action==501){change={"@drone","start",hit.payload};return true;}
    if(hit.action==504){change={"@drone","stop",true};return true;}
    return false;
}

bool Menu::character(wchar_t ch,MenuChange& change){
    if(page_!=6||!drone_allies_view_||!drone_editing_)return false;
    if(ch==L'\r'){Hit hit;hit.action=507;return drone_fpv_action(hit,change);}
    if(ch==L'\b'){
        if(!drone_ally_text_.empty()){
            const auto last=drone_ally_text_.back();drone_ally_text_.pop_back();
            if(last>=0xdc00&&last<=0xdfff&&!drone_ally_text_.empty()&&drone_ally_text_.back()>=0xd800&&drone_ally_text_.back()<=0xdbff)drone_ally_text_.pop_back();
        }
    }else if(ch>=32&&ch!=127&&drone_ally_text_.size()<128)drone_ally_text_+=ch;
    ++view_revision_;return false;
}
