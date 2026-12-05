static std::wstring drone_wide(const std::string& value){const int n=MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),nullptr,0);std::wstring result(n,L' ');MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),result.data(),n);return result;}
void Menu::render_drone(Graphics& g,const Json& settings,RECT area,double scale){
    auto s=[&](double n){return int(std::lround(n*scale));};const auto p=palette(settings);
    const auto players=drone_state_.value("players",Json::array()),drones=drone_state_.value("drones",Json::array());
    const int gap=s(12),width=(area.right-area.left-gap)/2,top=area.top;
    auto button=[&](RECT r,const std::wstring& label,int action,int index=-1,bool selected=false){
        brand::round_rect(g,RectF(float(r.left),float(r.top),float(r.right-r.left),float(r.bottom-r.top)),8,selected?p.accent_dim:p.raised);
        text(g,label,r.left+s(9),r.top+s(5),r.right-r.left-s(18),r.bottom-r.top-s(6),s(13),selected,p.text);hits_.push_back({r,{},-1,index,action});
    };
    button({area.left,top,area.left+width,top+s(34)},translate(settings,L"Refresh Players"),200);
    button({area.left+width+gap,top,area.right,top+s(34)},translate(settings,L"Refresh Drones"),201);
    auto list=[&](const Json& rows,int x,int& scroll,const char* selected,int action){
        scroll=std::clamp(scroll,0,std::max(0,int(rows.size())-4));
        for(int n=0;n<4;++n){const int i=scroll+n,y=top+s(42)+n*s(32);RECT box{x,y,x+width,y+s(29)};
            if(i<int(rows.size())&&rows[i].is_array()&&rows[i].size()==2){const auto label=rows[i][1].get<std::string>();
                button(box,drone_wide(label),action,i,rows[i][0]==drone_state_.value(selected,Json(0)));}
            else if(n==0)text(g,translate(settings,L"No available objects"),box.left+s(5),box.top,width,s(28),s(12),false,p.muted);
        }
        button({x,top+s(174),x+width/2-s(3),top+s(202)},L"‹",action+2,-1);
        button({x+width/2+s(3),top+s(174),x+width,top+s(202)},L"›",action+3,-1);
    };
    list(players,area.left,player_scroll_,"target",210);list(drones,area.left+width+gap,drone_scroll_,"drone",220);
    const auto& controls=pages()[3].controls;
    const int row_y=top+s(211),third=(area.right-area.left-2*gap)/3;
    for(int i=0;i<3;++i){RECT box{area.left+i*(third+gap),row_y,area.left+i*(third+gap)+third,row_y+s(63)};
        auto value=draw_control(g,p,controls[i],settings,box,scale,true);hits_.push_back({box,value,-1,i});}
    const int y=top+s(284);button({area.left,y,area.left+third,y+s(36)},translate(settings,L"Start"),202);
    button({area.left+third+gap,y,area.left+2*third+gap,y+s(36)},translate(settings,L"Stop"),203);
    button({area.left+2*(third+gap),y,area.right,y+s(36)},translate(settings,L"Manual control"),204);
    const auto state=drone_state_.value("state",std::string("stopped"));
    text(g,translate(settings,L"State")+L": "+translate(settings,drone_wide(state)),area.left,top+s(330),area.right-area.left,s(27),s(13),true,p.text);
    text(g,translate(settings,L"Connect your UAV terminal; local drones only"),area.left,top+s(365),area.right-area.left,s(42),s(12),false,p.muted);
}
bool Menu::drone_action(int action,int index,MenuChange& change){
    if(action==212||action==213){player_scroll_+=action==212?-4:4;++view_revision_;return false;}
    if(action==222||action==223){drone_scroll_+=action==222?-4:4;++view_revision_;return false;}
    change={"@drone","",0};
    if(action==210||action==220){const auto rows=drone_state_.value(action==210?"players":"drones",Json::array());if(index<0||index>=int(rows.size()))return false;
        change.key=action==210?"target":"drone";change.value=rows[index][0];return true;}
    change.key=action==200?"refresh_players":action==201?"refresh_drones":action==202?"start":action==203?"stop":"manual";return true;
}
