#include "theme.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>

namespace theme
{
Palette P;
Fonts F;
float dpi = 1.f, glow_strength = 0.f;
bool animations = true;
namespace
{
ImVec4 target_accent;
bool transitioning{};
} // namespace
ImVec4 Hex(unsigned rgb, float alpha)
{
    return {float((rgb >> 16) & 255) / 255.f, float((rgb >> 8) & 255) / 255.f, float(rgb & 255) / 255.f, alpha};
}
ImVec4 Mix(const ImVec4 &a, const ImVec4 &b, float t)
{
    return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), std::lerp(a.z, b.z, t), std::lerp(a.w, b.w, t)};
}
ImVec4 WithAlpha(const ImVec4 &value, float alpha)
{
    return {value.x, value.y, value.z, alpha};
}
ImU32 Col(const ImVec4 &value, float alpha)
{
    return ImGui::GetColorU32({value.x, value.y, value.z, value.w * alpha});
}
void LoadFonts()
{
    wchar_t windows[MAX_PATH]{};
    if (!GetWindowsDirectoryW(windows, MAX_PATH))
        throw std::runtime_error("Windows font directory");
    auto load = [&](const char *name) -> ImFont * {
        const auto path = std::filesystem::path(windows) / L"Fonts" / name;
        if (!std::filesystem::exists(path))
            return nullptr;
        const auto utf8 = path.u8string();
        return ImGui::GetIO().Fonts->AddFontFromFileTTF(reinterpret_cast<const char *>(utf8.c_str()), kTextM);
    };
    F.regular = load("segoeui.ttf");
    if (!F.regular)
        F.regular = ImGui::GetIO().Fonts->AddFontDefault();
    F.semibold = load("seguisb.ttf");
    if (!F.semibold)
        F.semibold = F.regular;
}
void SetDpi(float value)
{
    dpi = value;
    auto &style = ImGui::GetStyle();
    style.FontSizeBase = kTextM;
    style.FontScaleDpi = dpi;
    style.WindowPadding = {dp(12), dp(12)};
    style.FramePadding = {dp(9), dp(5)};
    style.ItemSpacing = {dp(8), dp(6)};
    style.ItemInnerSpacing = {dp(7), dp(5)};
    style.CellPadding = {dp(6), 0};
    style.WindowBorderSize = 0;
    style.ChildBorderSize = 0;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 0;
    style.WindowRounding = dp(8);
    style.ChildRounding = dp(7);
    style.FrameRounding = dp(4);
    style.PopupRounding = dp(6);
    style.GrabRounding = dp(4);
    style.GrabMinSize = dp(9);
    style.ScrollbarRounding = dp(3);
    style.ScrollbarSize = dp(5);
    style.DisabledAlpha = .68f;
    style.HoverDelayShort = .35f;
    style.Colors[ImGuiCol_NavCursor] = {0, 0, 0, 0};
}
void SetAccent(int index, bool instant)
{
    constexpr unsigned colors[] = {0x9DB6C5, 0x9DB6C5, 0x9BB8AE, 0xBCA997, 0xADB1C7, 0xBCB397, 0xBD9FA5, 0xB9C4CF};
    target_accent = Hex(colors[std::clamp(index, 0, 7)]);
    if (instant)
        P.accent = target_accent;
}
void Setup()
{
    P.bg = Hex(0x202834);
    P.sidebar = Hex(0x1C242E);
    P.group = Hex(0x2C3542);
    P.field = Hex(0x374352);
    P.hover = Hex(0x435164);
    P.border = Hex(0x3E4B5B);
    P.borderStrong = Hex(0x5C6E82);
    P.text = Hex(0xE2E9F2);
    P.textDim = Hex(0xCCD6E3);
    P.textMute = Hex(0xB2C0D1);
    P.success = Hex(0xACBFB3);
    P.warning = Hex(0xC3B394);
    P.danger = Hex(0xCDA6AA);
    SetDpi(dpi);
    SetAccent(0, true);
    Tick(0);
}
void Tick(float seconds)
{
    P.accent = animations ? Mix(P.accent, target_accent, 1.f - std::exp(-18.f * seconds)) : target_accent;
    const float difference = std::abs(P.accent.x - target_accent.x) + std::abs(P.accent.y - target_accent.y) +
                             std::abs(P.accent.z - target_accent.z);
    transitioning = difference > .002f;
    if (!transitioning)
        P.accent = target_accent;
    P.accent2 = Mix(P.accent, P.bg, .15f);
    auto *c = ImGui::GetStyle().Colors;
    c[ImGuiCol_Text] = P.text;
    c[ImGuiCol_TextDisabled] = P.textMute;
    c[ImGuiCol_WindowBg] = P.bg;
    c[ImGuiCol_ChildBg] = {0, 0, 0, 0};
    c[ImGuiCol_PopupBg] = P.group;
    c[ImGuiCol_Border] = P.borderStrong;
    c[ImGuiCol_BorderShadow] = {0, 0, 0, 0};
    c[ImGuiCol_FrameBg] = P.field;
    c[ImGuiCol_FrameBgHovered] = P.hover;
    c[ImGuiCol_FrameBgActive] = P.borderStrong;
    c[ImGuiCol_Button] = P.field;
    c[ImGuiCol_ButtonHovered] = P.hover;
    c[ImGuiCol_ButtonActive] = P.borderStrong;
    c[ImGuiCol_Header] = Mix(P.bg, P.accent, .13f);
    c[ImGuiCol_HeaderHovered] = P.hover;
    c[ImGuiCol_HeaderActive] = P.borderStrong;
    c[ImGuiCol_CheckMark] = P.accent;
    c[ImGuiCol_SliderGrab] = P.accent;
    c[ImGuiCol_SliderGrabActive] = P.text;
    c[ImGuiCol_Separator] = P.border;
    c[ImGuiCol_SeparatorHovered] = P.accent;
    c[ImGuiCol_SeparatorActive] = P.accent;
    c[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
    c[ImGuiCol_ScrollbarGrab] = P.borderStrong;
    c[ImGuiCol_ScrollbarGrabHovered] = P.textMute;
    c[ImGuiCol_ScrollbarGrabActive] = P.accent;
    c[ImGuiCol_TextSelectedBg] = WithAlpha(P.accent, .22f);
    c[ImGuiCol_NavCursor] = {0, 0, 0, 0};
}
bool IsAnimating()
{
    return transitioning;
}
} // namespace theme
