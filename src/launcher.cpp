#include "launcher.h"
#include "glass_material.h"
#include "launcher_resources.h"
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include "../aeris/native/src/brand.h"
#include "wordmark.h"
#include <stdexcept>

namespace fpv
{
namespace
{
constexpr DWORD launcher_style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

const wchar_t *launcher_label(LauncherStatus status, bool russian)
{
    switch (status)
    {
    case LauncherStatus::incompatible:
        return russian ? L"Версия игры не поддерживается" : L"Unsupported game version";
    case LauncherStatus::ambiguous:
        return russian ? L"Открыто несколько копий игры" : L"Multiple game instances";
    default:
        return russian ? L"Ожидание игры" : L"Waiting for the game";
    }
}
void launcher_background(Gdiplus::Graphics& graphics,int width,int height)
{
    using namespace Gdiplus;
    const float w=float(launcher_width),h=float(launcher_height);
    graphics.SetPageUnit(UnitPixel);
    graphics.ScaleTransform(float(width) / w, float(height) / h);
    graphics.Clear(Color(32, 40, 52));
    const auto& pixels=launcher_glass_pixels(launcher_width,launcher_height);
    if(pixels.size()==size_t(launcher_width)*launcher_height*4)
    {
        Bitmap backdrop(launcher_width,launcher_height,launcher_width*4,PixelFormat32bppARGB,
                        reinterpret_cast<BYTE*>(const_cast<char*>(pixels.data())));
        graphics.DrawImage(&backdrop,0.f,0.f,w,h);
    }
    // Translucent, softly lit pane; the shader stays underneath the text.
    echo::brand::round_rect(graphics,RectF(20,25,w-40,h-53),14,Color(120,49,60,75));
}
} // namespace

void draw_launcher(Gdiplus::Graphics &graphics, int width, int height, LauncherStatus status, bool russian)
{
    using namespace Gdiplus;
    const float w = float(launcher_width), h = float(launcher_height);
    launcher_background(graphics,width,height);
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    const float logo_height = 28;
    wordmark(
        [&](float x1, float y1, float x2, float y2, bool suffix) {
            Pen pen(suffix ? Color(175, 195, 208) : Color(226, 233, 242), 2.3f);
            graphics.DrawLine(&pen, x1, y1, x2, y2);
        },
        (w - wordmark_width(logo_height)) * .5f, 53.f, logo_height);
    echo::brand::centered_label(graphics, launcher_label(status, russian), 24.f, 116.f, w - 48.f, 40.f, 18.f, false,
                                Color(226, 233, 242));
    echo::brand::centered_label(graphics, russian ? L"Лицензии и авторские права" : L"Licenses and copyrights", 24, 178,
                                w - 48, 28, 12, false, Color(178, 192, 209));
}

LauncherWindow::LauncherWindow()
{
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = L"AerisFPVLauncher";
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_AERIS_FPV));
    window_class.hIconSm =
        static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_AERIS_FPV), IMAGE_ICON,
                                      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    if (!window_class.hIcon || !window_class.hIconSm)
        throw std::runtime_error("launcher_icon");
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("launcher_class");

    window_ = CreateWindowExW(0, window_class.lpszClassName, L"Aeris FPV", launcher_style, CW_USEDEFAULT, CW_USEDEFAULT,
                              launcher_width, launcher_height, nullptr, nullptr, instance, this);
    if (!window_)
        throw std::runtime_error("launcher_window");
    licenses_link_ =
        CreateWindowExW(0, L"BUTTON", L"Лицензии и авторские права", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                        0, 0, 1, 1, window_, HMENU(10), instance, nullptr);
    if (!licenses_link_)
        throw std::runtime_error("launcher_licenses_link");
    layout_link();

    const BOOL dark = TRUE;
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const auto dpi = GetDpiForWindow(window_);
    RECT size{0, 0, MulDiv(launcher_width, dpi, 96), MulDiv(launcher_height, dpi, 96)};
    AdjustWindowRectExForDpi(&size, launcher_style, FALSE, 0, dpi);
    MONITORINFO monitor{sizeof(monitor)};
    if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTOPRIMARY), &monitor))
    {
        const auto &work = monitor.rcWork;
        const int width = size.right - size.left, height = size.bottom - size.top;
        SetWindowPos(window_, nullptr, work.left + (work.right - work.left - width) / 2,
                     work.top + (work.bottom - work.top - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

LauncherWindow::~LauncherWindow()
{
    licenses_.reset();
    DestroyWindow(window_);
    if (link_font_)
        DeleteObject(link_font_);
}

void LauncherWindow::layout_link()
{
    if (!licenses_link_)
        return;
    const auto size = client_size();
    SetWindowPos(licenses_link_, nullptr, MulDiv(24, size.cx, launcher_width), MulDiv(178, size.cy, launcher_height),
                 MulDiv(launcher_width - 48, size.cx, launcher_width), MulDiv(28, size.cy, launcher_height),
                 SWP_NOZORDER | SWP_NOACTIVATE);
    if (link_font_)
        DeleteObject(link_font_);
    link_font_ =
        CreateFontW(-MulDiv(12, size.cy, launcher_height), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    SendMessageW(licenses_link_, WM_SETFONT, WPARAM(link_font_), TRUE);
}
bool LauncherWindow::process(MSG &message)
{
    if (licenses_ && licenses_->process(message))
        return true;
    return IsWindowVisible(window_) && (message.hwnd == window_ || IsChild(window_, message.hwnd)) &&
           IsDialogMessageW(window_, &message);
}
bool LauncherWindow::licenses_link_test()
{
    LauncherWindow fixture;
    fixture.hidden_fixture_ = true;
    SendMessageW(fixture.window_, WM_COMMAND, MAKEWPARAM(10, BN_CLICKED), LPARAM(fixture.licenses_link_));
    return fixture.licenses_ && !fixture.exit_requested_ && !IsWindowVisible(fixture.window_) &&
           (GetWindowLongPtrW(fixture.licenses_link_, GWL_STYLE) & WS_TABSTOP);
}

SIZE LauncherWindow::client_size() const
{
    RECT client{};
    GetClientRect(window_, &client);
    return {client.right, client.bottom};
}

bool LauncherWindow::update(bool show, LauncherStatus status, bool russian)
{
    if (status_ != status || russian_ != russian)
    {
        status_ = status;
        russian_ = russian;
        SetWindowTextW(licenses_link_, russian ? L"Лицензии и авторские права" : L"Licenses and copyrights");
        InvalidateRect(window_, nullptr, FALSE);
    }
    show &= !exit_requested_;
    if (show == (IsWindowVisible(window_) != FALSE))
        return false;
    ShowWindow(window_, show ? SW_SHOWNOACTIVATE : SW_HIDE);
    return show == (IsWindowVisible(window_) != FALSE);
}

LRESULT CALLBACK LauncherWindow::window_proc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_NCCREATE)
    {
        const auto create = reinterpret_cast<const CREATESTRUCTW *>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    const auto self = reinterpret_cast<LauncherWindow *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message)
    {
    case WM_COMMAND:
        if (LOWORD(w) == 10 && HIWORD(w) == BN_CLICKED)
        {
            if (!self->licenses_)
                self->licenses_ = std::make_unique<LicensesWindow>(window);
            if (!self->hidden_fixture_)
                self->licenses_->show();
            return 0;
        }
        break;
    case WM_DRAWITEM: {
        const auto *item = reinterpret_cast<DRAWITEMSTRUCT *>(l);
        if (item->CtlID != 10)
            break;
        {
            RECT client{}; GetClientRect(window,&client);
            RECT link{}; GetWindowRect(self->licenses_link_,&link);
            POINT offset{link.left,link.top}; ScreenToClient(window,&offset);
            Gdiplus::Graphics background(item->hDC);
            background.TranslateTransform(float(-offset.x),float(-offset.y));
            launcher_background(background,client.right,client.bottom);
        }
        const auto old = SelectObject(item->hDC, self->link_font_);
        SetBkMode(item->hDC, TRANSPARENT);
        SetTextColor(item->hDC, item->itemState & (ODS_FOCUS | ODS_SELECTED) ? RGB(175, 195, 208) : RGB(178, 192, 209));
        wchar_t label[96]{};
        GetWindowTextW(item->hwndItem, label, 96);
        auto bounds = item->rcItem;
        DrawTextW(item->hDC, label, -1, &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (item->itemState & ODS_FOCUS)
            DrawFocusRect(item->hDC, &item->rcItem);
        SelectObject(item->hDC, old);
        return TRUE;
    }
    case WM_SETCURSOR:
        if (HWND(w) == self->licenses_link_)
        {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_SIZE:
        self->layout_link();
        return 0;
    case WM_CLOSE:
        self->exit_requested_ = true;
        ShowWindow(window, SW_HIDE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DPICHANGED: {
        const auto &bounds = *reinterpret_cast<const RECT *>(l);
        SetWindowPos(window, nullptr, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(window, nullptr, FALSE);
        self->layout_link();
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        RECT rect{};
        GetClientRect(window, &rect);
        if (rect.right && rect.bottom)
        {
            Gdiplus::Graphics graphics(dc);
            draw_launcher(graphics, rect.right, rect.bottom, self->status_, self->russian_);
        }
        EndPaint(window, &paint);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(window, message, w, l);
}
} // namespace fpv
