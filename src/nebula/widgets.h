#pragma once
#include "imgui.h"
namespace ui
{
namespace icon
{
enum : unsigned
{
    Gauge,
    Eye,
    Game,
    Zap,
    Flag,
    Folder,
    Sliders,
    Search,
    Minimize,
    Close,
    Palette,
    Keyboard,
    Monitor,
    Shield,
    Layers,
    Contact,
    Info,
    Pulse,
    Save,
    Refresh,
    Cancel
};
} // namespace icon
using LabelSink = void (*)(const char *, const char *);
using ItemSink = void (*)(const char *, ImVec2, ImVec2);
void SetItemSink(ItemSink);
void RecordItem(const char *);
void SetLabelSink(LabelSink);
void NewFrame();
bool IsAnimating();
float Anim(ImGuiID, float target, float speed = 18.f, bool keep_awake = true);
void DrawIcon(ImDrawList *, unsigned, ImVec2, float, ImU32);
void TextAt(ImDrawList *, ImFont *, float, ImVec2, ImU32, const char *, const char *end = nullptr);
float TextFit(ImDrawList *, ImFont *, float, ImVec2, ImU32, const char *, float, const char *end = nullptr);
ImVec2 Measure(ImFont *, float, const char *, const char *end = nullptr);
void ItemTooltip(const char *);
bool BeginGroup(const char *, unsigned, const char *, bool *enabled = nullptr);
void EndGroup();
bool Checkbox(const char *, bool *);
bool Slider(const char *, float *, float, float, const char *format = "%.0f");
bool Combo(const char *, int *, const char *const *, int);
bool ColorRow(const char *, float[4]);
enum ButtonKind
{
    Btn_Primary,
    Btn_Ghost,
    Btn_Danger
};
bool Button(const char *, unsigned = 0, ButtonKind = Btn_Primary, ImVec2 = ImVec2(0, 0));
bool IconButton(const char *, unsigned, const char *tooltip = nullptr, float size = 0, bool danger = false);
} // namespace ui
