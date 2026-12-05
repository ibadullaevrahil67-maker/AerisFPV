#pragma once
#include <windows.h>
#include <memory>
#include "licenses.h"

namespace Gdiplus
{
class Graphics;
}

namespace fpv
{
inline constexpr int launcher_width = 464;
inline constexpr int launcher_height = 238;

enum class LauncherStatus
{
    waiting,
    incompatible,
    ambiguous
};

void draw_launcher(Gdiplus::Graphics &, int width, int height, LauncherStatus, bool russian);

class LauncherWindow
{
  public:
    LauncherWindow();
    ~LauncherWindow();
    LauncherWindow(const LauncherWindow &) = delete;
    LauncherWindow &operator=(const LauncherWindow &) = delete;

    bool update(bool show, LauncherStatus, bool russian);
    bool exit_requested() const
    {
        return exit_requested_;
    }
    SIZE client_size() const;
    bool process(MSG &);
    static bool licenses_link_test();

  private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);

    HWND window_{};
    HWND licenses_link_{};
    HFONT link_font_{};
    std::unique_ptr<LicensesWindow> licenses_;
    bool hidden_fixture_{};
    void layout_link();
    LauncherStatus status_ = LauncherStatus::waiting;
    bool russian_ = true;
    bool exit_requested_{};
};
} // namespace fpv
