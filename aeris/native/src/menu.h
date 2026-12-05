#pragma once
#include "settings.h"
#include "../shared/color_picker.h"
#include <windows.h>
#include <string>
#include <array>
#include <vector>
#include <memory>

namespace Gdiplus {class Graphics;class Bitmap;}
namespace echo {
enum class ControlKind { toggle, choice, slider, color };
struct Control {
    std::wstring label;
    std::string section;
    std::string key;
    ControlKind kind = ControlKind::toggle;
    std::vector<std::pair<std::wstring, Json>> choices;
};
const std::vector<Control>& controls_for_page(int page);
struct MenuChange { std::string section, key; Json value; };
struct Bitmap { int width = 0, height = 0; std::string rgba; };
Bitmap columns_menu_preview(const Json& settings);
class Menu {
public:
    bool set_drone_state(Json state){if(state==drone_state_)return false;drone_state_=std::move(state);++view_revision_;return true;}
    Bitmap render(const Json& settings, int client_width, int client_height, const std::wstring& status);
    Bitmap render_active_slider_patch(const Json& settings) const;
    bool rgb_preview_enabled(const Json&) const;
    Bitmap render_rgb_preview_patch(const Json&) const;
    RECT rgb_preview_rect() const {return rgb_preview_area_;}
    RECT toggle_motion_rect(const MenuChange&) const;
    Bitmap render_toggle_motion(const Json&,RECT,double position) const;
    bool pointer_down(int x, int y, const Json& settings, MenuChange& change);
    bool pointer_move(int x,int y,const Json& settings,MenuChange& change);
    bool pointer_move(int x,const Json& settings,MenuChange& change) {return pointer_move(x,active_.value.top,settings,change);}
    bool character(wchar_t,MenuChange&);
    bool keyboard(unsigned key,bool backwards,const Json&,MenuChange&);
    bool wheel(int x,int y,int delta,const Json&,MenuChange&);
    void pointer_up() { released_patch_=dragging_&&!active_changes_palette();dragging_ = false; }
    void cancel_drag() { dragging_ = false;released_patch_=false; }
    bool dragging() const { return dragging_; }
    bool has_slider_patch() const {return dragging_||released_patch_;}
    RECT active_slider_rect() const { return has_slider_patch() ? (active_color_patch()?color_area_:active_.box) : RECT{}; }
    bool active_color_patch() const;
    bool active_changes_palette() const;
    uint64_t view_revision() const {return view_revision_;}
    int page() const { return page_; }
    RECT control_value_rect(const std::string& section,const std::string& key) const;
    RECT action_rect(int action,int index=-1) const;
    void select_page(int page){if(page<0||page>6)return;cancel_drag();page_=page;focused_=-1;keyboard_focus_=false;++view_revision_;}
    int width() const { return width_; }
    int height() const { return height_; }
private:
    bool drone_allies_view_{},drone_editing_{};
    int drone_ally_edit_{-1},drone_ally_scroll_{};
    std::wstring drone_ally_text_;
    Json drone_ally_rows_=Json::array();
    Json drone_state_=Json::object();int player_scroll_{},drone_scroll_{};
    void render_drone(Gdiplus::Graphics&,const Json&,RECT,double);
    bool drone_action(int action,int index,MenuChange&);
    struct Hit { RECT box{}, value{}; int page = -1, control = -1, action = -1; Json payload=nullptr; };
    void render_drone_fpv(Gdiplus::Graphics&,const Json&,RECT,double);
    bool drone_fpv_action(const Hit&,MenuChange&);
    void render_teleport(Gdiplus::Graphics&,const Json&,RECT,double);
    bool teleport_action(const Hit&,MenuChange&);
    Json slider_value(const Hit& hit, int x) const;
    Json picker_value(const Hit&,int x,int y,const Json&);
    std::vector<Hit> hits_;
    int page_ = 0;
    int width_ = 0, height_ = 0;
    double scale_ = 1.0;
    bool dragging_ = false;
    bool released_patch_ = false;
    Hit active_{};
    int focused_{-1},wheel_remainder_{},wheel_owner_{-1},hits_page_{-1};
    bool keyboard_focus_{};
    int esp_tab_{},esp_color_{6};
    bool esp_preview_ally_{};
    std::array<aeris::PickerState,4> pickers_{};
    uint64_t view_revision_{};
    std::shared_ptr<Gdiplus::Bitmap> color_background_;
    RECT color_area_{};
    RECT color_content_area_{};
    std::shared_ptr<Gdiplus::Bitmap> rgb_preview_background_;
    RECT rgb_preview_area_{},rgb_preview_content_{};
    bool action(const Hit&,int,const Json&,MenuChange&);
    void render_esp(Gdiplus::Graphics&,const Json&,RECT,double,bool background_only=false);
    void render_esp_color_overlay(Gdiplus::Graphics&,const Json&,RECT,double) const;
    std::shared_ptr<Gdiplus::Bitmap> render_esp_color_surface(const Json&) const;
    bool adjust(const Hit&,int steps,const Json&,MenuChange&);
};
}
