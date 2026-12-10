#include "menu.h"
#include "internal.h"
#include "app.h"
#include "wordmark.h"
#include "imgui_internal.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace menu
{
State S;
namespace
{
bool russian{}, indexing{}, index_ready{}, search_requested{};
float transition_elapsed{1.f};
char query[128]{};
int indexed_page{}, indexed_sub{};
struct Entry
{
    std::string label;
    std::wstring folded;
    int page, sub;
};
std::vector<Entry> search_index;
const NavItem navigation[] = {{ui::icon::Gauge, "Aim", {}, 0},
                              {ui::icon::Eye, "ESP", {"Elements", "Colors"}, 2},
                              {ui::icon::Game, "Drone", {}, 0},
                              {ui::icon::Zap, "Miscellaneous", {}, 0},
                              {ui::icon::Flag, "Teleport", {}, 0},
                              {ui::icon::Folder, "Config", {}, 0},
                              {ui::icon::Sliders, "Settings", {"Appearance", "Keys", "Capture privacy"}, 3}};
const NavItem translated[] = {{ui::icon::Gauge, "Сайлент", {}, 0},
                              {ui::icon::Eye, "ВХ", {"Элементы", "Цвета"}, 2},
                              {ui::icon::Game, "Дрон", {}, 0},
                              {ui::icon::Zap, "Прочее", {}, 0},
                              {ui::icon::Flag, "Телепорт", {}, 0},
                              {ui::icon::Folder, "Конфиг", {}, 0},
                              {ui::icon::Sliders, "Настройки", {"Вид", "Клавиши", "Скрытие при записи"}, 3}};
const NavItem &item(int page)
{
    return russian ? translated[page] : navigation[page];
}
std::wstring fold(const std::string &value)
{
    const int count = MultiByteToWideChar(CP_UTF8, 0, value.data(), int(value.size()), nullptr, 0);
    std::wstring result(count, 0);
    MultiByteToWideChar(CP_UTF8, 0, value.data(), int(value.size()), result.data(), count);
    CharLowerBuffW(result.data(), DWORD(result.size()));
    return result;
}
void collect(const char *label, const char *end)
{
    const std::string text = end ? std::string(label, end) : std::string(label);
    const bool exists = std::any_of(search_index.begin(), search_index.end(), [&](const Entry &entry) {
        return entry.page == indexed_page && entry.sub == indexed_sub && entry.label == text;
    });
    if (!text.empty() && !exists)
        search_index.push_back({text, fold(text), indexed_page, indexed_sub});
}
void build_index()
{
    indexing = true;
    search_index.clear();
    ui::SetLabelSink(collect);
    ImGui::SetNextWindowPos({-10000, -10000});
    ImGui::SetNextWindowSize({800, 2000});
    ImGui::Begin("##aeris_index", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
    for (indexed_page = 0; indexed_page < Page_COUNT; ++indexed_page)
        for (indexed_sub = 0; indexed_sub < std::max(1, item(indexed_page).subCount); ++indexed_sub)
        {
            collect(item(indexed_page).label, nullptr);
            ImGui::PushID(indexed_page);
            ImGui::PushID(indexed_sub);
            DrawAerisPage(indexed_page, indexed_sub);
            ImGui::PopID();
            ImGui::PopID();
        }
    ImGui::End();
    ui::SetLabelSink(nullptr);
    indexing = false;
    index_ready = true;
}
void search_popup(ImVec2 anchor)
{
    using namespace theme;
    if (search_requested)
    {
        ImGui::OpenPopup("##aeris_search");
        query[0] = 0;
        search_requested = false;
    }
    ImGui::SetNextWindowPos(anchor, ImGuiCond_Appearing, {1, 0});
    ImGui::SetNextWindowSize({dp(340), 0});
    if (!ImGui::BeginPopup("##aeris_search"))
        return;
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool enter = ImGui::InputTextWithHint("##query", Tr("Search settings", "Поиск настроек"), query,
                                                sizeof(query), ImGuiInputTextFlags_EnterReturnsTrue);
    const auto needle = fold(query);
    unsigned shown = 0;
    for (const auto &entry : search_index)
    {
        if (entry.folded.find(needle) == std::wstring::npos)
            continue;
        ImGui::PushID(int(shown));
        const bool selected = ImGui::Selectable(entry.label.c_str(), false, 0, {0, dp(26)}) || (enter && shown == 0);
        if (selected)
        {
            SetPage(entry.page, entry.sub);
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopID();
        if (++shown == 8)
            break;
    }
    if (!shown)
        ImGui::TextDisabled("%s", Tr("No matches", "Ничего не найдено"));
    ImGui::EndPopup();
}
void sidebar(float width, bool compact)
{
    using namespace theme;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, WithAlpha(P.sidebar, 1.f - .08f * glow_strength));
    ImGui::BeginChild("##navigation", {width, 0}, ImGuiChildFlags_NavFlattened,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    auto *draw = ImGui::GetWindowDrawList();
    const auto origin = ImGui::GetWindowPos();
    const float logo_height = dp(compact ? 23.f : 17.f);
    const float logo_x = compact ? (width - logo_height * .68f) * .5f : dp(20);
    fpv::wordmark(
        [&](float x1, float y1, float x2, float y2, bool suffix) {
            draw->AddLine({x1, y1}, {x2, y2}, Col(suffix ? Hex(0xAFC3D0) : P.text), dp(1.7f));
        },
        origin.x + logo_x, origin.y + dp(24), logo_height, compact);
    for (int page = 0; page < Page_COUNT; ++page)
    {
        const bool selected = S.page == page;
        ImGui::SetCursorPos({dp(10), dp(80.f + float(page) * 43.f)});
        ImGui::PushID(page);
        const bool pressed = ImGui::InvisibleButton("nav", {width - dp(20), dp(35)}, ImGuiButtonFlags_EnableNav);
        const char *ids[] = {"nav_0", "nav_1", "nav_2", "nav_3", "nav_4", "nav_5", "nav_6"};
        ui::RecordItem(ids[page]);
        if (pressed)
            SetPage(page, page == Page_Settings ? 0 : -1);
        const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const float hover = ui::Anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f);
        const float active = ui::Anim(ImGui::GetItemID() ^ 0x55AA, selected ? 1.f : 0.f, 18.f);
        if (active > .01f || hover > .01f)
            draw->AddRectFilled(
                a, b,
                Col(Mix(P.sidebar, Mix(P.sidebar, P.accent, .06f + .05f * glow_strength), active + hover * .12f)),
                dp(5));
        ui::DrawIcon(draw, item(page).icon, {a.x + dp(18), a.y + dp(17.5f)}, dp(14),
                     Col(selected ? P.accent : P.textMute));
        if (!compact)
            ui::TextAt(draw, selected ? F.semibold : F.regular, dp(kTextM), a + ImVec2(dp(39), dp(8)),
                       Col(selected ? P.text : P.textDim), item(page).label);
        else
            ui::ItemTooltip(item(page).label);
        ImGui::PopID();
    }
    ImGui::EndChild();
}
void header(float height)
{
    using namespace theme;
    const auto origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    auto *draw = ImGui::GetWindowDrawList();
    ui::TextAt(draw, F.semibold, dp(kTextXL), origin + ImVec2(dp(20), dp(17)), Col(P.text), item(S.page).label);
    const float title_width = ui::Measure(F.semibold, dp(kTextXL), item(S.page).label).x;
    ImGui::SetCursorScreenPos(origin + ImVec2(title_width + dp(36), dp(15)));
    for (int sub = 0; sub < item(S.page).subCount; ++sub)
    {
        if (sub)
            ImGui::SameLine(0, dp(4));
        ImGui::PushID(sub);
        ImGui::PushStyleColor(ImGuiCol_Button, S.sub[S.page] == sub ? P.field : P.bg);
        ImGui::PushStyleColor(ImGuiCol_Text, S.sub[S.page] == sub ? P.text : P.textMute);
        if (ImGui::Button(item(S.page).subs[sub], {0, dp(30)}))
            SetPage(S.page, sub);
        ImGui::PopStyleColor(2);
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(origin + ImVec2(width - dp(106), dp(15)));
    if (ui::IconButton("search", ui::icon::Search, Tr("Search · Ctrl+K", "Поиск · Ctrl+K")))
        search_requested = true;
    ImGui::SameLine(0, dp(3));
    if (ui::IconButton("hide", ui::icon::Minimize, Tr("Hide menu", "Свернуть меню")))
        app::Minimize();
    ImGui::SameLine(0, dp(3));
    if (ui::IconButton("exit", ui::icon::Close, Tr("Exit AerisFPV", "Закрыть AerisFPV"), 0, true))
        app::Close();
    search_popup(origin + ImVec2(width - dp(15), height));
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy({width, height});
}
} // namespace
const char *Tr(const char *en, const char *ru)
{
    return russian ? ru : en;
}
void SetLanguage(bool value)
{
    if (russian != value)
    {
        russian = value;
        index_ready = false;
    }
}
void SetPage(int page, int sub)
{
    page = std::clamp(page, 0, int(Page_COUNT) - 1);
    const bool changed = S.page != page || (sub >= 0 && S.sub[page] != sub);
    S.page = page;
    if (sub >= 0)
        S.sub[page] = std::clamp(sub, 0, std::max(0, item(page).subCount - 1));
    if (changed)
    {
        CancelKeyCapture();
        RestartTransition();
        S.changedAt = ImGui::GetTime();
        S.resetScroll = true;
    }
}
bool BeginColumns(const char *id, float weight)
{
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp))
        return false;
    ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthStretch, weight);
    ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthStretch, 1.f - weight);
    ImGui::TableNextColumn();
    return true;
}
void NextColumn()
{
    ImGui::TableNextColumn();
}
void EndColumns()
{
    ImGui::EndTable();
}
int ViewCount()
{
    int count = 0;
    for (int page = 0; page < Page_COUNT; ++page)
        count += std::max(1, item(page).subCount);
    return count;
}
void SetView(int view)
{
    for (int page = 0; page < Page_COUNT; ++page)
    {
        const int count = std::max(1, item(page).subCount);
        if (view < count)
        {
            SetPage(page, view);
            return;
        }
        view -= count;
    }
}
void RestartTransition() { transition_elapsed = 0.f; }
void Init()
{
    CancelKeyCapture();
    RestartTransition();
    S = {};
    index_ready = false;
    search_requested = false;
    query[0] = 0;
}
bool Indexing()
{
    return indexing;
}
float IdleDelay()
{
    if ((theme::animations && transition_elapsed < .22f) || CapturingKey() || ui::IsAnimating() || theme::IsAnimating() || ImGui::IsAnyItemActive())
        return 0;
    return ImGui::GetIO().WantTextInput || ImGui::IsAnyItemHovered() ? .1f : 1.f;
}
void Render()
{
    using namespace theme;
    ui::NewFrame();
    Tick(ImGui::GetIO().DeltaTime);
    if (!index_ready)
        build_index();
    if (!ImGui::GetIO().WantTextInput && !CapturingKey())
    {
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_K))
            search_requested = true;
        for (int page = 0; page < Page_COUNT; ++page)
            if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey(ImGuiKey_1 + page)))
                SetPage(page);
    }
    const auto *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, WithAlpha(P.bg, 1.f - .58f * glow_strength));
    ImGui::Begin("##aeris_root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    const bool compact = settings->at("appearance").value("layout", std::string{}) == "nebula_compact";
    sidebar(dp(compact ? 60.f : 164.f), compact);
    ImGui::SameLine(0, 0);
    ImGui::BeginChild("##content", {0, 0}, ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoScrollbar);
    header(dp(60));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(14), dp(16)});
    ImGui::BeginChild("##body", {0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    if (S.resetScroll)
    {
        ImGui::SetScrollY(0);
        S.resetScroll = false;
    }
    transition_elapsed = std::min(.22f, transition_elapsed + ImGui::GetIO().DeltaTime);
    const float progress = animations ? std::clamp(transition_elapsed / .22f, 0.f, 1.f) : 1.f;
    const float ease = 1.f - std::pow(1.f - progress, 3.f);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + dp(8.f * (1.f - ease)));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (.35f + .65f * ease));
    DrawAerisPage(S.page, S.sub[S.page]);
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::End();
}
} // namespace menu
