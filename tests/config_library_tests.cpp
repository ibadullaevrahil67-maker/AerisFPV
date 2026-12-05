#include "config_library.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace fpv;
void check(bool value, const char* message) { if(!value) throw std::runtime_error(message); }
int wmain(int argc, wchar_t** argv)
{
    try
    {
        check(argc==2,"fixture path");
        const std::filesystem::path root=argv[1];
        ConfigLibrary library(root);
        Config first;
        first.appearance["language"]="en";
        first.menu_key='M'; first.fly_key='G'; first.speed_key=VK_NUMPAD2; first.aim_key=VK_F13;
        first.fly_speed=20; first.multiplier=3;
        first.silent=first.fly=first.speed=first.god=true;
        library.save("Основной",first);
        Config autosave; autosave.aim_distance=80; autosave.save(root/L"config.json");
        auto loaded=library.load("Основной");
        check(loaded.appearance["language"]=="en" && loaded.fly_speed==20 && loaded.multiplier==3,"named configuration roundtrip");
        check(loaded.menu_key=='M' && loaded.fly_key=='G' && loaded.speed_key==VK_NUMPAD2 && loaded.aim_key==VK_F13,"arbitrary keyboard bindings roundtrip");
        check(!loaded.silent && !loaded.fly && !loaded.speed && !loaded.god,"loading never arms effects");
        check(loaded.aim_distance!=autosave.aim_distance,"autosave cannot overwrite named configuration");
        first.fly_speed=12; library.save("Основной",first);
        check(library.load("Основной").fly_speed==12,"explicit overwrite");
        library.save("Second",first);
        const auto names=library.list();
        check(std::find(names.begin(),names.end(),"Основной")!=names.end(),"Unicode entry listed");
        for(const auto* name:{"../escape","CON","test.json","wrong/name"," trailing","nul","LPT1","a:b"})
        {
            bool rejected=false;
            try {library.save(name,first);}catch(...){rejected=true;}
            check(rejected,"invalid path rejected");
        }
        std::ofstream(root/L"configs/Corrupt.json")<<"{broken";
        bool rejected=false;try{(void)library.load("Corrupt");}catch(...){rejected=true;}
        check(rejected,"malformed configuration cannot silently apply defaults");
        std::filesystem::remove(root/L"configs/Corrupt.json");
        library.remove("Second"); library.remove("Основной");
        check(library.list().empty(),"delete updates list");
        for(int key:{int('X'),int(VK_INSERT),int(VK_F24),int(VK_NUMPAD7)}) check(valid_binding_key(key),"supported binding");
        for(int key:{0,256,int(VK_F9),int(VK_RSHIFT),int(VK_ESCAPE),int(VK_LBUTTON)}) check(!valid_binding_key(key),"reserved key rejected");
        check(binding_key_name(VK_F13)=="F13" && binding_key_name('X')=="X","binding names");
        std::cout<<"Named configurations, Unicode paths, autosave separation, corruption handling and keyboard persistence passed\n";
        return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
