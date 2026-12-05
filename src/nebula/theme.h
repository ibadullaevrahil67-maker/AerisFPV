#pragma once
#include "imgui.h"
namespace theme
{
struct Palette
{
    ImVec4 bg, sidebar, group, field, hover, border, borderStrong;
    ImVec4 text, textDim, textMute, accent, accent2, success, warning, danger;
};
struct Fonts
{
    ImFont *regular{};
    ImFont *semibold{};
};
extern Palette P;
extern Fonts F;
extern float dpi, glow_strength;
extern bool animations;
constexpr float kTextXS = 13.f, kTextS = 15.f, kTextM = 17.f, kTextL = 18.f, kTextXL = 23.f;
inline float dp(float value)
{
    return value * dpi;
}
void LoadFonts();
void Setup();
void SetDpi(float);
void SetAccent(int, bool instant = false);
void Tick(float);
bool IsAnimating();
ImU32 Col(const ImVec4 &, float alpha = 1.f);
ImVec4 Mix(const ImVec4 &, const ImVec4 &, float);
ImVec4 WithAlpha(const ImVec4 &, float);
ImVec4 Hex(unsigned, float alpha = 1.f);
} // namespace theme
