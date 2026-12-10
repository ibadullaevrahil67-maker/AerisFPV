#include "config_library.h"
#include <algorithm>
#include <cwctype>
#include <stdexcept>
namespace fpv
{
namespace
{
std::wstring checked_name(const std::string &name)
{
    const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), int(name.size()), nullptr, 0);
    if (length < 1 || length > 48 || name.size() > 144)
        throw std::runtime_error("invalid_name");
    std::wstring value(length, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), int(name.size()), value.data(), length);
    if (value.front() == L' ' || value.back() == L' ' ||
        std::any_of(value.begin(), value.end(), [](wchar_t c) {
            return c < 32 || std::wstring_view(L"<>:\"/\\|?*.").find(c) != std::wstring_view::npos;
        }))
        throw std::runtime_error("invalid_name");
    auto upper = value;
    CharUpperBuffW(upper.data(), DWORD(upper.size()));
    if (upper == L"CON" || upper == L"PRN" || upper == L"AUX" || upper == L"NUL" ||
        (upper.size() == 4 && (upper.starts_with(L"COM") || upper.starts_with(L"LPT")) &&
         upper[3] >= L'0' && upper[3] <= L'9'))
        throw std::runtime_error("invalid_name");
    return value;
}
std::string utf8(const std::wstring &text)
{
    const auto bytes = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string value(bytes, 0);
    WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), value.data(), bytes, nullptr, nullptr);
    return value;
}
void reject_link(const std::filesystem::path &path)
{
    // Reject junctions as well as symlinks before opening or replacing a preset.
    const auto attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        throw std::runtime_error("config_link_rejected");
}
}
ConfigLibrary::ConfigLibrary(const std::filesystem::path &root) : directory_(root / L"configs")
{
    reject_link(directory_);
    std::filesystem::create_directories(directory_);
}
std::filesystem::path ConfigLibrary::path(const std::string &name) const
{
    reject_link(directory_);
    const auto value = directory_ / (checked_name(name) + L".json");
    reject_link(value);
    auto temporary = value; temporary += L".tmp";
    reject_link(temporary);
    return value;
}
std::vector<std::string> ConfigLibrary::list() const
{
    reject_link(directory_);
    std::vector<std::string> names;
    for (const auto &entry : std::filesystem::directory_iterator(directory_))
    {
        if (entry.path().extension() != L".json") continue;
        try
        {
            reject_link(entry.path());
            if (!entry.is_regular_file()) continue;
            const auto name = utf8(entry.path().stem().wstring());
            (void)checked_name(name);
            names.push_back(name);
        }
        catch (...) { /* A foreign entry must not break the list. */ }
    }
    std::sort(names.begin(), names.end());
    return names;
}
void ConfigLibrary::save(const std::string &name, const Config &config) const { config.save(path(name)); }
Config ConfigLibrary::load(const std::string &name) const
{
    std::string warning;
    auto config = Config::load(path(name), warning);
    if (!warning.empty()) throw std::runtime_error("config_load_failed");
    return config;
}
void ConfigLibrary::remove(const std::string &name) const
{
    if (!std::filesystem::remove(path(name))) throw std::runtime_error("config_not_found");
}
bool valid_binding_key(int key)
{
    return (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') ||
           (key >= VK_F1 && key <= VK_F24 && key != VK_F9) ||
           (key >= VK_NUMPAD0 && key <= VK_DIVIDE) ||
           (key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE ||
           key == VK_BACK || key == VK_TAB || key == VK_RETURN || key == VK_SPACE ||
           key == VK_CAPITAL || key == VK_NUMLOCK || key == VK_SCROLL ||
           (key >= VK_OEM_1 && key <= VK_OEM_3) || (key >= VK_OEM_4 && key <= VK_OEM_8) || key == VK_OEM_102;
}
std::string binding_key_name(int key)
{
    if (key >= '0' && key <= 'Z') return std::string(1, char(key));
    if (key >= VK_F1 && key <= VK_F24) return "F" + std::to_string(key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return "Num " + std::to_string(key - VK_NUMPAD0);
    switch (key)
    {
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    case VK_BACK: return "Backspace";
    case VK_TAB: return "Tab";
    case VK_RETURN: return "Enter";
    case VK_SPACE: return "Space";
    case VK_PRIOR: return "Page Up";
    case VK_NEXT: return "Page Down";
    case VK_HOME: return "Home";
    case VK_END: return "End";
    case VK_LEFT: return "Left";
    case VK_RIGHT: return "Right";
    case VK_UP: return "Up";
    case VK_DOWN: return "Down";
    default: break;
    }
    wchar_t text[64]{};
    const auto scan = MapVirtualKeyW(UINT(key), MAPVK_VK_TO_VSC);
    if (GetKeyNameTextW(LONG(scan << 16), text, int(std::size(text)))) return utf8(text);
    return "Key " + std::to_string(key);
}
} // namespace fpv
