#include "licenses.h"
#include "core.h"
#include "wordmark.h"
#include "licenses_data.h"
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <richedit.h>
#include <uxtheme.h>
#include <commdlg.h>
#include <algorithm>
#include <fstream>

namespace fpv
{
namespace
{
constexpr COLORREF background = RGB(21, 25, 29), panel = RGB(28, 34, 39), text = RGB(237, 240, 233),
                   muted = RGB(179, 189, 195);
std::wstring wide(const std::string &value)
{
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), nullptr, 0);
    std::wstring result(count, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), result.data(), count);
    return result;
}
struct CompliancePayload
{
    std::filesystem::path executable;
    uint64_t offset{}, size{};
    std::string digest;
};
CompliancePayload compliance_payload()
{
    wchar_t path[32768]{};
    const auto count = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
    if (!count || count >= std::size(path))
        throw std::runtime_error("Executable path unavailable");
    CompliancePayload payload{path};
    std::ifstream input(payload.executable, std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    constexpr char magic[16] = "AERIS-COMPLY-v1";
    constexpr uint64_t footer_size = 16 + 8 + 64;
    if (length < std::streamoff(footer_size))
        throw std::runtime_error("Embedded compliance archive unavailable");
    input.seekg(length - std::streamoff(footer_size));
    char actual[16]{};
    input.read(actual, sizeof(actual));
    input.read(reinterpret_cast<char *>(&payload.size), sizeof(payload.size));
    payload.digest.resize(64);
    input.read(payload.digest.data(), 64);
    if (!input || memcmp(actual, magic, sizeof(magic)) || !payload.size ||
        payload.size > 1024ull * 1024 * 1024 || uint64_t(length) < payload.size + footer_size ||
        !std::all_of(payload.digest.begin(), payload.digest.end(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        }))
        throw std::runtime_error("Embedded compliance archive unavailable or invalid");
    payload.offset = uint64_t(length) - payload.size - footer_size;
    return payload;
}
} // namespace
bool embedded_compliance_available()
{
    try { (void)compliance_payload(); return true; }
    catch (...) { return false; }
}
void export_embedded_compliance(const std::filesystem::path &destination)
{
    const auto payload = compliance_payload();
    const auto target = std::filesystem::absolute(destination);
    if (std::filesystem::exists(target) && std::filesystem::equivalent(target, payload.executable))
        throw std::runtime_error("Cannot replace running executable");
    auto temporary = target;
    temporary += L".tmp-" + std::to_wstring(GetCurrentProcessId());
    // Reserve a new file without overwriting any existing temporary path.
    const auto file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Cannot create compliance archive");
    CloseHandle(file);
    try
    {
        std::ifstream input(payload.executable, std::ios::binary);
        std::ofstream output(temporary, std::ios::binary);
        input.seekg(std::streamoff(payload.offset));
        std::array<char, 65536> buffer{};
        auto remaining = payload.size;
        while (remaining)
        {
            const auto bytes = std::streamsize(std::min<uint64_t>(remaining, buffer.size()));
            input.read(buffer.data(), bytes);
            output.write(buffer.data(), bytes);
            if (!input || !output)
                throw std::runtime_error("Compliance archive copy failed");
            remaining -= uint64_t(bytes);
        }
        output.close();
        if (!output || sha256(temporary) != payload.digest)
            throw std::runtime_error("Compliance archive checksum mismatch");
        if (!MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save compliance archive");
    }
    catch (...)
    {
        DeleteFileW(temporary.c_str());
        throw;
    }
}
struct LicensesWindow::Impl
{
    HWND window{}, list{}, body{}, export_button{};
    HFONT font{};
    HBRUSH background_brush = CreateSolidBrush(background), panel_brush = CreateSolidBrush(panel);
    HMODULE rich_edit = LoadLibraryW(L"Msftedit.dll");
    Json catalog = Json::parse(embedded_licenses);
    int scale(int value) const
    {
        return MulDiv(value, GetDpiForWindow(window), 96);
    }
    explicit Impl(HWND owner)
    {
        if (!rich_edit)
            throw std::runtime_error("Windows rich text control unavailable");
        WNDCLASSEXW type{sizeof(type)};
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpfnWndProc = proc;
        type.lpszClassName = L"AerisFPVCopyright";
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (!RegisterClassExW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Copyright window class");
        window = CreateWindowExW(WS_EX_CONTROLPARENT, type.lpszClassName, L"Лицензии и авторские права — AerisFPV",
                                 WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 920, 650, owner, nullptr,
                                 type.hInstance, this);
        if (!window)
            throw std::runtime_error("Copyright window creation");
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        list = CreateWindowExW(0, L"LISTBOX", L"Сторонние компоненты",
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED |
                                   LBS_HASSTRINGS,
                               0, 0, 1, 1, window, HMENU(1), type.hInstance, nullptr);
        body = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                                   ES_AUTOVSCROLL,
                               0, 0, 1, 1, window, HMENU(2), type.hInstance, nullptr);
        if (!list || !body)
            throw std::runtime_error("Copyright window controls");
        export_button = CreateWindowExW(0, L"BUTTON", L"Сохранить исходники и лицензии…",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                        0, 0, 1, 1, window, HMENU(3), type.hInstance, nullptr);
        if (!export_button)
            throw std::runtime_error("Compliance export control");
        EnableWindow(export_button, embedded_compliance_available());
        SetWindowTheme(list, L"DarkMode_Explorer", nullptr);
        SetWindowTheme(body, L"DarkMode_Explorer", nullptr);
        SendMessageW(body, EM_SETBKGNDCOLOR, 0, panel);
        SendMessageW(body, EM_SETLIMITTEXT, 8 * 1024 * 1024, 0);
        CHARFORMAT2W format{};
        format.cbSize = sizeof(format);
        format.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
        format.crTextColor = text;
        format.yHeight = 200;
        wcscpy_s(format.szFaceName, L"Segoe UI");
        SendMessageW(body, EM_SETCHARFORMAT, SCF_ALL, LPARAM(&format));
        PARAFORMAT2 paragraph{};
        paragraph.cbSize = sizeof(paragraph);
        paragraph.dwMask = PFM_STARTINDENT | PFM_RIGHTINDENT | PFM_SPACEAFTER;
        paragraph.dxStartIndent = 180;
        paragraph.dxRightIndent = 180;
        paragraph.dySpaceAfter = 80;
        SendMessageW(body, EM_SETPARAFORMAT, 0, LPARAM(&paragraph));
        for (const auto &entry : catalog)
            SendMessageW(list, LB_ADDSTRING, 0, LPARAM(wide(entry.at("name")).c_str()));
        resize();
        SendMessageW(list, LB_SETCURSEL, 0, 0);
        select();
    }
    ~Impl()
    {
        if (window)
            DestroyWindow(window);
        if (font)
            DeleteObject(font);
        DeleteObject(background_brush);
        DeleteObject(panel_brush);
        if (rich_edit)
            FreeLibrary(rich_edit);
    }
    void apply_body_colors()
    {
        CHARFORMAT2W format{};
        format.cbSize = sizeof(format);
        format.dwMask = CFM_COLOR | CFM_BACKCOLOR;
        format.crTextColor = text;
        format.crBackColor = panel;
        SendMessageW(body, EM_SETCHARFORMAT, SCF_ALL, LPARAM(&format));
        SendMessageW(body, EM_SETCHARFORMAT, SCF_DEFAULT, LPARAM(&format));
    }
    void select()
    {
        const auto selected = SendMessageW(list, LB_GETCURSEL, 0, 0);
        if (selected < 0 || size_t(selected) >= catalog.size())
            return;
        const auto &entry = catalog[size_t(selected)];
        const auto content =
            wide(entry.at("name").get<std::string>() + "\n" + entry.at("license").get<std::string>() + "\n\n" +
                 entry.at("authors").get<std::string>() + "\n\n" + entry.at("text").get<std::string>());
        SetWindowTextW(body, content.c_str());
        apply_body_colors();
        SendMessageW(body, EM_SETSEL, 0, 0);
        SendMessageW(body, WM_VSCROLL, SB_TOP, 0);
    }
    void resize()
    {
        if (!list || !body)
            return;
        RECT area{};
        GetClientRect(window, &area);
        const int padding = scale(20), top = scale(96), navigation = scale(210), gap = scale(12);
        SetWindowPos(export_button, nullptr, area.right - scale(310), scale(49), scale(290), scale(31),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(list, nullptr, padding, top, navigation, std::max<int>(scale(80), area.bottom - top - padding),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(body, nullptr, padding + navigation + gap, top,
                     std::max<int>(scale(120), area.right - navigation - gap - 2 * padding),
                     std::max<int>(scale(80), area.bottom - top - padding), SWP_NOZORDER | SWP_NOACTIVATE);
        if (font)
            DeleteObject(font);
        font = CreateFontW(-scale(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        SendMessageW(list, WM_SETFONT, WPARAM(font), TRUE);
        SendMessageW(body, WM_SETFONT, WPARAM(font), TRUE);
        SendMessageW(export_button, WM_SETFONT, WPARAM(font), TRUE);
        apply_body_colors();
        SendMessageW(list, LB_SETITEMHEIGHT, 0, scale(35));
    }
    void save_compliance()
    {
        wchar_t path[32768] = L"AerisFPV-исходники-и-лицензии.zip";
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner = window;
        dialog.lpstrFilter = L"ZIP-архив\0*.zip\0\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = DWORD(std::size(path));
        dialog.lpstrDefExt = L"zip";
        dialog.lpstrTitle = L"Сохранить исходники и лицензии";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&dialog))
            return;
        try
        {
            export_embedded_compliance(path);
            MessageBoxW(window, L"Архив сохранён. Инструкции находятся в compliance/READ_FIRST_RU.txt.",
                        L"AerisFPV", MB_OK | MB_ICONINFORMATION);
        }
        catch (...)
        {
            MessageBoxW(window, L"Не удалось сохранить архив. Проверьте свободное место и доступ к папке.",
                        L"AerisFPV", MB_OK | MB_ICONERROR);
        }
    }
    void paint(HDC dc)
    {
        RECT area{};
        GetClientRect(window, &area);
        FillRect(dc, &area, background_brush);
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        wordmark(
            [&](float x1, float y1, float x2, float y2, bool suffix) {
                Gdiplus::Pen pen(suffix ? Gdiplus::Color(255, 184, 211, 147) : Gdiplus::Color(255, 237, 240, 233),
                                 float(scale(2)));
                graphics.DrawLine(&pen, x1, y1, x2, y2);
            },
            float(scale(23)), float(scale(22)), float(scale(19)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, muted);
        const auto old = SelectObject(dc, font);
        RECT label{scale(22), scale(56), area.right - scale(20), scale(80)};
        DrawTextW(dc, L"Лицензии и авторские права", -1, &label, DT_SINGLELINE | DT_VCENTER);
        SelectObject(dc, old);
    }
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l)
    {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams));
        auto *self = reinterpret_cast<Impl *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self)
            return DefWindowProcW(window, message, w, l);
        switch (message)
        {
        case WM_CLOSE:
            ShowWindow(window, SW_HIDE);
            return 0;
        case WM_KEYDOWN:
            if (w == VK_ESCAPE)
            {
                ShowWindow(window, SW_HIDE);
                return 0;
            }
            break;
        case WM_COMMAND:
            if (LOWORD(w) == 3 && HIWORD(w) == BN_CLICKED)
            {
                self->save_compliance();
                return 0;
            }
            if (LOWORD(w) == IDCANCEL && HIWORD(w) == 0)
            {
                ShowWindow(window, SW_HIDE);
                return 0;
            }
            if (LOWORD(w) == 1 && HIWORD(w) == LBN_SELCHANGE)
            {
                self->select();
                return 0;
            }
            break;
        case WM_SIZE:
            self->resize();
            return 0;
        case WM_DPICHANGED: {
            const auto *bounds = reinterpret_cast<RECT *>(l);
            SetWindowPos(window, nullptr, bounds->left, bounds->top, bounds->right - bounds->left,
                         bounds->bottom - bounds->top, SWP_NOZORDER | SWP_NOACTIVATE);
            self->resize();
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto *limits = reinterpret_cast<MINMAXINFO *>(l);
            limits->ptMinTrackSize = {self->scale(640), self->scale(440)};
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PRINTCLIENT:
            self->paint(HDC(w));
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            auto dc = BeginPaint(window, &paint);
            self->paint(dc);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_DRAWITEM: {
            auto *item = reinterpret_cast<DRAWITEMSTRUCT *>(l);
            if (item->CtlID == 3)
            {
                FillRect(item->hDC, &item->rcItem, self->panel_brush);
                const auto old = SelectObject(item->hDC, self->font);
                SetBkMode(item->hDC, TRANSPARENT);
                SetTextColor(item->hDC, item->itemState & ODS_DISABLED ? RGB(100, 110, 115) : RGB(184, 211, 147));
                auto bounds = item->rcItem;
                DrawTextW(item->hDC, L"Сохранить исходники и лицензии…", -1, &bounds,
                          DT_SINGLELINE | DT_CENTER | DT_VCENTER);
                if (item->itemState & ODS_FOCUS) DrawFocusRect(item->hDC, &bounds);
                SelectObject(item->hDC, old);
                return TRUE;
            }
            const bool active = (item->itemState & ODS_SELECTED) != 0;
            const auto brush = CreateSolidBrush(active ? RGB(46, 57, 51) : panel);
            FillRect(item->hDC, &item->rcItem, brush);
            DeleteObject(brush);
            if (item->itemID == UINT(-1))
                return TRUE;
            const auto old = SelectObject(item->hDC, self->font);
            SetBkMode(item->hDC, TRANSPARENT);
            SetTextColor(item->hDC, active ? RGB(184, 211, 147) : muted);
            auto rect = item->rcItem;
            rect.left += self->scale(12);
            rect.right -= self->scale(8);
            const auto label = wide(self->catalog[item->itemID].at("name"));
            DrawTextW(item->hDC, label.c_str(), -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            if (item->itemState & ODS_FOCUS)
                DrawFocusRect(item->hDC, &item->rcItem);
            SelectObject(item->hDC, old);
            return TRUE;
        }
        }
        return DefWindowProcW(window, message, w, l);
    }
};
LicensesWindow::LicensesWindow(HWND owner) : impl_(std::make_unique<Impl>(owner))
{
}
LicensesWindow::~LicensesWindow() = default;
void LicensesWindow::show()
{
    ShowWindow(impl_->window, SW_SHOWNORMAL);
    SetForegroundWindow(impl_->window);
    SetFocus(impl_->list);
}
bool LicensesWindow::process(MSG &message)
{
    return IsWindowVisible(impl_->window) && (message.hwnd == impl_->window || IsChild(impl_->window, message.hwnd)) &&
           IsDialogMessageW(impl_->window, &message);
}
bool LicensesWindow::check(const std::filesystem::path &root)
{
    LicensesWindow fixture(nullptr);
    auto &p = *fixture.impl_;
    for (size_t index = 0; index < p.catalog.size(); ++index)
    {
        SendMessageW(p.list, LB_SETCURSEL, index, 0);
        SendMessageW(p.window, WM_COMMAND, MAKEWPARAM(1, LBN_SELCHANGE), LPARAM(p.list));
        if (GetWindowTextLengthW(p.body) < int(wide(p.catalog[index].at("text")).size()))
            return false;
        CHARFORMAT2W format{};
        format.cbSize = sizeof(format);
        SendMessageW(p.body, EM_GETCHARFORMAT, SCF_DEFAULT, LPARAM(&format));
        if (format.crTextColor != text)
            return false;
    }
    SetWindowPos(p.window, nullptr, 0, 0, 700, 500, SWP_NOZORDER | SWP_NOACTIVATE);
    p.resize();
    SendMessageW(p.list, LB_SETCURSEL, 0, 0);
    p.select();
    RECT area{};
    GetClientRect(p.window, &area);
    Gdiplus::Bitmap image(area.right, area.bottom, PixelFormat32bppRGB);
    {
        Gdiplus::Graphics graphics(&image);
        const auto dc = graphics.GetHDC();
        SendMessageW(p.window, WM_PRINT, WPARAM(dc), PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
        graphics.ReleaseHDC(dc);
    }
    UINT count{}, bytes{};
    Gdiplus::GetImageEncodersSize(&count, &bytes);
    std::vector<BYTE> storage(bytes);
    auto *codecs = reinterpret_cast<Gdiplus::ImageCodecInfo *>(storage.data());
    Gdiplus::GetImageEncoders(count, bytes, codecs);
    for (UINT index = 0; index < count; ++index)
        if (wcscmp(codecs[index].MimeType, L"image/png") == 0)
            if (image.Save((root / L"licenses.png").c_str(), &codecs[index].Clsid) != Gdiplus::Ok)
                return false;
    std::ofstream(root / L"licenses-check.json") << Json{
        {"components", p.catalog.size()},
        {"compliance_export_available", bool(IsWindowEnabled(p.export_button))},
        {"all_texts_readable", true},
        {"hidden", !IsWindowVisible(p.window)}}.dump(2);
    return !IsWindowVisible(p.window) && p.catalog.size() > 10;
}
} // namespace fpv
