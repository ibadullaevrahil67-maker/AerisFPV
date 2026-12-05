// Adapted from the provided Aeris drone_menu.inc list/button presentation.
// This page emits stable identity tokens, never a current row index as a target.
static std::wstring teleport_wide(const std::string& value){
    int n=MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),nullptr,0);
    std::wstring out(n,L' ');MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),out.data(),n);return out;
}
void Menu::render_teleport(Graphics& g,const Json& settings,RECT area,double scale){
    auto s=[&](double n){return int(std::lround(n*scale));};const auto p=palette(settings);
    const auto state=settings.value("teleport",Json::object());
    const auto players=state.value("players",Json::array()),points=state.value("points",Json::array());
    const auto selected=state.value("selected",std::string{});
    auto button=[&](RECT r,const std::wstring& label,int action,Json value=nullptr,int index=-1,bool active=false,bool enabled=true){
        brand::round_rect(g,RectF(float(r.left),float(r.top),float(r.right-r.left),float(r.bottom-r.top)),8,active?p.accent_dim:p.raised);
        text(g,label,r.left+s(10),r.top+s(6),r.right-r.left-s(20),r.bottom-r.top-s(9),s(13),active,enabled?p.text:p.muted);
        if(enabled){hits_.push_back({r,r,-1,index,action});hits_.back().payload=std::move(value);}
    };
    const int top=area.top,width=area.right-area.left,gap=s(10);
    text(g,L"Противники",area.left,top,width,s(26),s(15),true,p.text);
    player_scroll_=std::clamp(player_scroll_,0,std::max(0,int(players.size())-4));
    bool selectedAvailable=false;for(const auto &row:players)if(row[0]==selected)selectedAvailable=true;
    for(int n=0;n<4;++n){
        int i=player_scroll_+n,y=top+s(31)+n*s(33);
        if(i<int(players.size()))button({area.left,y,area.right,y+s(30)},teleport_wide(players[i][1].get<std::string>()),400,players[i][0],i,players[i][0]==selected);
        else if(n==0)text(g,L"Нет подтверждённых противников",area.left,y,width,s(28),s(13),false,p.muted);
    }
    const int pager=top+s(169);
    button({area.left,pager,area.left+width/2-gap/2,pager+s(28)},L"‹",402);
    button({area.left+width/2+gap/2,pager,area.right,pager+s(28)},L"›",403);
    button({area.left,top+s(207),area.right,top+s(245)},L"Телепортироваться к противнику",401,selected,-1,false,selectedAvailable);
    text(g,L"Точки захвата",area.left,top+s(267),width,s(26),s(15),true,p.text);
    const int cell=(width-gap*4)/5;
    for(int i=0;i<5;++i){
        std::string label(1,char('A'+i));bool available=std::find(points.begin(),points.end(),Json(label))!=points.end();
        int x=area.left+i*(cell+gap);button({x,top+s(301),x+cell,top+s(341)},teleport_wide(label),420+i,label,-1,false,available);
    }
    text(g,teleport_wide(state.value("status",std::string{})),area.left,top+s(358),width,s(62),s(12),false,p.muted);
}
bool Menu::teleport_action(const Hit& hit,MenuChange& change){
    if(hit.action==402||hit.action==403){player_scroll_+=hit.action==402?-4:4;++view_revision_;return false;}
    if(hit.action==400){change={"@teleport","select",hit.payload};return true;}
    if(hit.action==401){change={"@teleport","player",hit.payload};return true;}
    if(hit.action>=420&&hit.action<=424){change={"@teleport","point",hit.payload};return true;}
    return false;
}
RECT Menu::action_rect(int action,int index) const{
    for(const auto &hit:hits_)if(hit.action==action&&(index<0||hit.control==index))return hit.box;
    return {};
}
