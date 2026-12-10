#pragma once

#include "aeris_menu.h"
#include "../../aeris/native/src/menu_window.h"
#include <memory>

namespace fpv
{
const char* nebula_version();

class NebulaRenderer
{
public:
    NebulaRenderer();
    ~NebulaRenderer();
    NebulaRenderer(const NebulaRenderer&) = delete;
    NebulaRenderer& operator=(const NebulaRenderer&) = delete;

    using Kind = echo::MenuWindow::Kind;
    struct Frame
    {
        echo::Bitmap pixels;
        std::vector<echo::MenuChange> changes;
        bool close_menu{};
    };

    void input(Kind, int x, int y, int value);
    void focus(bool active);
    bool capture_escape() const;
    bool wants_keyboard() const;
    bool blocks_shortcut(int key) const;
    bool frame_due() const;
    int page() const;
    bool glass_active() const;
    bool needs_runtime_data() const;
    int width() const;
    int height() const;
    int view_count() const;
    void select_view(int index);
    Frame render(const Json&, int client_width, int client_height,
                 const std::string& graphics_feedback, const std::wstring& status);
    bool device_recovery_test(const Json&);

private:
    void render_once(const Json&, int, int, const std::string&, const std::wstring&, Frame&);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
