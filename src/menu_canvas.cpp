#include "menu_canvas.h"
namespace fpv
{
MenuCanvas::Input MenuCanvas::input(echo::MenuWindow::Kind kind, int x, int y, int value, const Json &s, bool backwards)
{
    Input out;
    auto page = menu.page();
    auto revision = menu.view_revision();
    const bool dragging = menu.dragging();
    using Kind = echo::MenuWindow::Kind;
    switch (kind)
    {
    case Kind::down:
        out.changed = menu.pointer_down(x, y, s, out.change);
        break;
    case Kind::move:
        out.changed = menu.pointer_move(x, y, s, out.change);
        break;
    case Kind::up:
    case Kind::released:
        menu.pointer_up();
        out.repaint = dragging;
        break;
    case Kind::wheel:
        out.changed = menu.wheel(x, y, value, s, out.change);
        break;
    case Kind::character:
        out.changed = menu.character(wchar_t(value), out.change);
        break;
    case Kind::key:
        out.changed = menu.keyboard(value, backwards, s, out.change);
        break;
    default:
        break;
    }
    out.structural =
        page != menu.page() || (revision != menu.view_revision() && !menu.has_slider_patch()) || kind == Kind::key;
    if (out.changed && out.change.section == "appearance" && !menu.has_slider_patch())
        out.structural = true;
    out.repaint = out.repaint || out.changed || out.structural;
    return out;
}
std::string MenuCanvas::page_key(const Json &s, int page, int w, int h) const
{
    const char *section[] = {"aim", "esp", "appearance", "movement", "keys","teleport","drone"};
    return Json::array({page, w, h, s.at("appearance"), s.at(section[page])}).dump();
}
void MenuCanvas::remember()
{
    if (drawn_page_ < 0)
        return;
    auto saved = menu;
    saved.cancel_drag();
    pages_[drawn_page_] = {key_, std::move(saved), pixels};
}
void MenuCanvas::prewarm(const Json &s, int w, int h, const std::wstring &status)
{
    // Construct real hit regions together with every cached page. Runs once on
    // opening/geometry preparation, not on every pointer move or navigation click.
    if (width_ == w && height_ == h && pages_.size() == 7 && pages_[0].key == page_key(s, 0, w, h))
        return;
    pages_.clear();
    width_ = w;
    height_ = h;
    for (int page = 0; page < 7; ++page)
    {
        echo::Menu warm;
        warm.select_page(page);
        auto b = warm.render(s, w, h, status);
        pages_[page] = {page_key(s, page, w, h), std::move(warm), std::move(b)};
    }
    auto &first = pages_.at(menu.page());
    menu = first.menu;
    pixels = first.pixels;
    drawn_page_ = menu.page();
    key_ = first.key;
}
MenuCanvas::Update MenuCanvas::redraw(const Json &s, int w, int h, const std::wstring &status, bool structural)
{
    const auto begin = Clock::now();
    Update out;
    const auto newKey = page_key(s, menu.page(), w, h);
    if (!structural && drawn_page_ == menu.page() && width_ == w && height_ == h && menu.has_slider_patch() &&
        !menu.active_changes_palette())
    {
        out.patch = true;
        out.area = menu.active_slider_rect();
        out.pixels = menu.render_active_slider_patch(s);
        echo::MenuMotion::paste(pixels, out.area, out.pixels);
        key_ = newKey;
    }
    else
    {
        if (drawn_page_ != menu.page())
        {
            auto found = pages_.find(menu.page());
            if (found != pages_.end() && found->second.key == newKey)
            {
                menu = found->second.menu;
                pixels = found->second.pixels;
                out.cached = true;
            }
        }
        if (!out.cached)
            pixels = menu.render(s, w, h, status);
        width_ = w;
        height_ = h;
        drawn_page_ = menu.page();
        key_ = newKey;
        out.pixels = pixels;
    }
    remember();
    out.render_ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    return out;
}
MenuCanvas::Update MenuCanvas::rgb_preview(const Json &s)
{
    Update out;
    out.patch = true;
    out.area = menu.rgb_preview_rect();
    out.pixels = menu.render_rgb_preview_patch(s);
    if (out.pixels.width > 0)
    {
        echo::MenuMotion::paste(pixels, out.area, out.pixels);
        remember();
    }
    return out;
}
} // namespace fpv
