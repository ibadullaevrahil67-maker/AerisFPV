#include "widgets.h"
#include "theme.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace ui
{
namespace
{
struct Transition
{
    float value;
    int seen;
};
std::unordered_map<ImGuiID, Transition> transitions;
bool animating{};
LabelSink label_sink{};
ItemSink item_sink{};
void index_label(const char *label)
{
    if (label_sink)
        label_sink(label, nullptr);
}
} // namespace
void SetLabelSink(LabelSink sink)
{
    label_sink = sink;
}
void SetItemSink(ItemSink sink)
{
    item_sink = sink;
}
void RecordItem(const char *id)
{
    if (item_sink)
        item_sink(id, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
}
void NewFrame()
{
    animating = false;
    const int frame = ImGui::GetFrameCount();
    if (frame % 300 == 0)
        std::erase_if(transitions, [frame](const auto &item) { return frame - item.second.seen > 180; });
}
bool IsAnimating()
{
    return animating;
}
float Anim(ImGuiID id, float target, float speed, bool keep_awake)
{
    auto [found, inserted] = transitions.try_emplace(id, Transition{target, ImGui::GetFrameCount()});
    auto &transition = found->second;
    transition.seen = ImGui::GetFrameCount();
    if (!theme::animations)
        return transition.value = target;
    const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
    transition.value = std::lerp(transition.value, target, 1.f - std::exp(-speed * dt));
    if (std::abs(transition.value - target) < 0.002f)
        transition.value = target;
    else
        animating |= keep_awake;
    return transition.value;
}
ImVec2 Measure(ImFont *font, float size, const char *text, const char *end)
{
    return font->CalcTextSizeA(size, FLT_MAX, 0, text, end);
}
void TextAt(ImDrawList *draw, ImFont *font, float size, ImVec2 at, ImU32 color, const char *text, const char *end)
{
    draw->AddText(font, size, at, color, text, end);
}
float TextFit(ImDrawList *draw, ImFont *font, float size, ImVec2 at, ImU32 color, const char *text, float width,
              const char *end)
{
    const ImVec4 clip(at.x, at.y, at.x + std::max(0.f, width), at.y + size * 1.5f);
    draw->AddText(font, size, at, color, text, end, 0, &clip);
    return std::min(width, Measure(font, size, text, end).x);
}
void DrawIcon(ImDrawList *draw, unsigned kind, ImVec2 c, float size, ImU32 color)
{
    const float r = size * .42f, stroke = std::max(1.f, theme::dpi * 1.35f);
    auto line = [&](float x1, float y1, float x2, float y2) {
        draw->AddLine(c + ImVec2(x1 * r, y1 * r), c + ImVec2(x2 * r, y2 * r), color, stroke);
    };
    switch (kind)
    {
    case icon::Close:
    case icon::Cancel:
        line(-.7f, -.7f, .7f, .7f);
        line(-.7f, .7f, .7f, -.7f);
        break;
    case icon::Minimize:
        line(-.8f, .3f, .8f, .3f);
        break;
    case icon::Search:
        draw->AddCircle(c - ImVec2(r * .2f, r * .2f), r * .65f, color, 18, stroke);
        line(.3f, .3f, 1, 1);
        break;
    case icon::Gauge:
        draw->AddCircle(c, r * .8f, color, 24, stroke);
        line(-1.1f, 0, -.4f, 0);
        line(.4f, 0, 1.1f, 0);
        line(0, -1.1f, 0, -.4f);
        line(0, .4f, 0, 1.1f);
        break;
    case icon::Eye:
        line(-1, 0, -.45f, -.65f);
        line(-.45f, -.65f, .45f, -.65f);
        line(.45f, -.65f, 1, 0);
        line(1, 0, .45f, .65f);
        line(.45f, .65f, -.45f, .65f);
        line(-.45f, .65f, -1, 0);
        draw->AddCircle(c, r * .26f, color, 12, stroke);
        break;
    case icon::Zap:
        line(.1f, -1, -.7f, .15f);
        line(-.7f, .15f, .4f, .15f);
        line(.4f, .15f, -.1f, 1);
        break;
    case icon::Flag:
        line(-.65f, 1, -.65f, -1);
        line(-.65f, -.9f, .8f, -.9f);
        line(.8f, -.9f, .5f, .2f);
        line(.5f, .2f, -.65f, .2f);
        break;
    case icon::Sliders:
    case icon::Palette:
        for (int row = -1; row <= 1; ++row)
        {
            line(-1, row * .7f, 1, row * .7f);
            draw->AddCircleFilled(c + ImVec2((row == 0 ? .45f : -.35f) * r, row * .7f * r), stroke * 1.6f, color);
        }
        break;
    case icon::Folder:
    {
        // A single, continuous folder outline with an integrated tab.
        const ImVec2 points[] = {
            c + ImVec2(-r, -.78f * r), c + ImVec2(-.35f * r, -.78f * r),
            c + ImVec2(-.04f * r, -.43f * r), c + ImVec2(r, -.43f * r),
            c + ImVec2(r, .78f * r), c + ImVec2(-r, .78f * r)};
        draw->AddPolyline(points, int(std::size(points)), color, ImDrawFlags_Closed, stroke);
        line(-1.f, -.20f, 1.f, -.20f);
        break;
    }
    case icon::Save:
        draw->AddRect(c - ImVec2(r, r * .6f), c + ImVec2(r, r * .8f), color, theme::dp(2), 0, stroke);
        line(-1, -.6f, -.2f, -.6f);
        line(-.2f, -.6f, -.4f, -1);
        line(-.4f, -1, -1, -1);
        line(-1, -1, -1, -.6f);
        break;
    case icon::Game:
        line(-1, -1, 1, 1);
        line(-1, 1, 1, -1);
        for (float x : {-1.f, 1.f})
            for (float y : {-1.f, 1.f})
                draw->AddCircle(c + ImVec2(x * r, y * r), r * .3f, color, 12, stroke);
        break;
    case icon::Refresh:
        draw->AddCircle(c, r * .8f, color, 18, stroke);
        line(.8f, -.5f, .8f, -1);
        line(.8f, -1, .3f, -1);
        break;
    default:
        draw->AddRect(c - ImVec2(r * .8f, r * .8f), c + ImVec2(r * .8f, r * .8f), color, theme::dp(2), 0, stroke);
        line(-.4f, 0, .4f, 0);
        break;
    }
}
void ItemTooltip(const char *text)
{
    if (text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", text);
}
bool BeginGroup(const char *id, unsigned, const char *title, bool *)
{
    using namespace theme;
    index_label(title);
    ImGui::PushID(id);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, WithAlpha(P.group, 1.f - .17f * glow_strength));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(dp(12), dp(10)));
    const bool visible = ImGui::BeginChild("##panel", ImVec2(0, 0),
                                           ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize |
                                               ImGuiChildFlags_AlwaysUseWindowPadding,
                                           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::TextColored(P.textDim, "%s", title);
    ImGui::Dummy(ImVec2(0, dp(5)));
    return visible;
}
void EndGroup()
{
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::PopID();
    ImGui::Dummy(ImVec2(0, theme::dp(6)));
}
bool Checkbox(const char *label, bool *value)
{
    using namespace theme;
    index_label(label);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = dp(31);
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, height), ImGuiButtonFlags_EnableNav);
    if (clicked)
        *value = !*value;
    const float t = Anim(ImGui::GetItemID(), *value ? 1.f : 0.f);
    auto *draw = ImGui::GetWindowDrawList();
    TextFit(draw, F.regular, dp(kTextM), origin + ImVec2(0, dp(7)), Col(ImGui::IsItemHovered() ? P.text : P.textDim),
            label, width - dp(46));
    const ImVec2 start(origin.x + width - dp(32), origin.y + dp(7));
    draw->AddRectFilled(start, start + ImVec2(dp(32), dp(17)), Col(Mix(P.borderStrong, P.accent, t)), dp(8.5f));
    draw->AddCircleFilled(start + ImVec2(dp(8.5f + 15 * t), dp(8.5f)), dp(5.5f), Col(Mix(P.text, P.bg, t)), 16);
    return clicked;
}
bool Slider(const char *label, float *value, float low, float high, const char *format)
{
    using namespace theme;
    index_label(label);
    ImGui::PushID(label);
    char number[64];
    std::snprintf(number, sizeof(number), format, *value);
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::TextColored(P.textDim, "%s", label);
    ImGui::SameLine(std::max(0.f, width - Measure(F.regular, dp(kTextS), number).x));
    ImGui::TextColored(P.text, "%s", number);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, dp(1)));
    for (const auto color : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab,
                             ImGuiCol_SliderGrabActive})
        ImGui::PushStyleColor(color, ImVec4(0, 0, 0, 0));
    const bool changed = ImGui::SliderFloat("##value", value, low, high, "", ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopStyleColor(5);
    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    const float y = (a.y + b.y) * .5f;
    const float fraction = Anim(ImGui::GetID("##thumb_animation"), std::clamp((*value - low) / (high - low), 0.f, 1.f), 24.f);
    const float x = std::lerp(a.x + dp(4), b.x - dp(4), fraction);
    auto *drawing = ImGui::GetWindowDrawList();
    drawing->AddLine({a.x + dp(4), y}, {b.x - dp(4), y}, Col(P.borderStrong), dp(3));
    drawing->AddLine({a.x + dp(4), y}, {x, y}, Col(P.accent), dp(3));
    drawing->AddCircleFilled({x, y}, dp(ImGui::IsItemActive() ? 5.f : 4.f), Col(P.accent), 16);
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}
bool Combo(const char *label, int *current, const char *const *items, int count)
{
    using namespace theme;
    index_label(label);
    ImGui::PushID(label);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    TextFit(ImGui::GetWindowDrawList(), F.regular, dp(kTextM), start + ImVec2(0, dp(7)), Col(P.textDim), label,
            width * .45f);
    ImGui::SetCursorScreenPos(start + ImVec2(width * .48f, 0));
    ImGui::SetNextItemWidth(width * .52f);
    bool changed = false;
    const char* preview = *current >= 0 && *current < count ? items[*current] : "";
    if (ImGui::BeginCombo("##choice", preview, ImGuiComboFlags_NoArrowButton))
    {
        for (int index = 0; index < count; ++index)
        {
            ImGui::PushID(index);
            const bool selected = index == *current;
            if (ImGui::Selectable(items[index], selected))
            {
                changed = index != *current;
                *current = index;
            }
            if (selected) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}
bool ColorRow(const char *label, float color[4])
{
    using namespace theme;
    index_label(label);
    ImGui::PushID(label);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    TextFit(ImGui::GetWindowDrawList(), F.regular, dp(kTextM), start + ImVec2(0, dp(6)), Col(P.textDim), label,
            width - dp(45));
    ImGui::SetCursorScreenPos(start + ImVec2(width - dp(32), 0));
    const bool changed = ImGui::ColorEdit4("##color", color,
                                           ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel |
                                               ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_PickerHueBar);
    ImGui::PopID();
    return changed;
}
bool Button(const char *label, unsigned, ButtonKind kind, ImVec2 size)
{
    using namespace theme;
    index_label(label);
    if (size.y == 0)
        size.y = dp(30);
    ImGui::PushStyleColor(ImGuiCol_Button, kind == Btn_Primary  ? Mix(P.field, P.accent, .16f)
                                           : kind == Btn_Danger ? WithAlpha(P.danger, .12f)
                                                                : P.field);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kind == Btn_Primary ? Mix(P.field, P.accent, .26f) : P.hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, kind == Btn_Primary ? Mix(P.field, P.accent, .34f) : P.borderStrong);
    ImGui::PushStyleColor(ImGuiCol_Text, kind == Btn_Danger ? P.danger : P.text);
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return pressed;
}
bool IconButton(const char *id, unsigned icon, const char *tooltip, float size, bool danger)
{
    using namespace theme;
    if (size == 0)
        size = dp(30);
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(size, size), ImGuiButtonFlags_EnableNav);
    auto *draw = ImGui::GetWindowDrawList();
    const auto a = ImGui::GetItemRectMin();
    if (ImGui::IsItemHovered() || ImGui::IsItemFocused())
        draw->AddRectFilled(a, a + ImVec2(size, size), Col(P.hover), dp(4));
    DrawIcon(draw, icon, a + ImVec2(size * .5f, size * .5f), dp(13),
             Col(danger && ImGui::IsItemHovered() ? P.danger : P.textDim));
    ItemTooltip(tooltip);
    return pressed;
}
} // namespace ui
