#pragma once
#include "aeris_menu.h"
#include "../aeris/native/src/menu_motion.h"
#include "../aeris/native/src/menu_window.h"
namespace fpv
{
// One canonical bitmap, exactly as Aeris's interactive_bitmap_. No transition
// owns an obsolete copy while a slider or color picker is being edited.
class MenuCanvas
{
    struct Cached
    {
        std::string key;
        echo::Menu menu;
        echo::Bitmap pixels;
    };
    std::map<int, Cached> pages_;
    int drawn_page_{-1}, width_{}, height_{};
    std::string key_;
    std::string page_key(const Json &, int, int, int) const;
    void remember();

  public:
    echo::Menu menu;
    echo::Bitmap pixels;
    struct Update
    {
        bool patch{}, cached{};
        RECT area{};
        echo::Bitmap pixels;
        double render_ms{};
    };
    struct Input
    {
        bool changed{}, repaint{}, structural{};
        echo::MenuChange change;
    };
    Input input(echo::MenuWindow::Kind, int x, int y, int value, const Json &, bool backwards = false);
    void prewarm(const Json &, int, int, const std::wstring &);
    Update redraw(const Json &, int, int, const std::wstring &, bool structural);
    Update rgb_preview(const Json &);
};
} // namespace fpv
