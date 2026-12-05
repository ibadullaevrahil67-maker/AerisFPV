#include "menu.h"
#include "internal.h"
#include "../../../aeris/native/src/localization.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <utility>

using namespace theme;
using namespace ui;

namespace menu
{
const fpv::Json* settings{};
const std::string* feedback{};
const std::wstring* application_status{};
std::vector<echo::MenuChange>* changes{};

namespace
{
constexpr int aim = 0, visuals = 1, appearance = 2, movement = 3, keys = 4, drone = 6;

std::string Utf8(const std::wstring& value)
{
    if (value.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

void Emit(const std::string& section, const std::string& key, fpv::Json value)
{
    if (!Indexing())
        changes->push_back({section, key, std::move(value)});
}

const char* Units(const std::string& key)
{
    if (key == "fov_degrees") return "%.1f°";
    if (key == "multiplier") return "%.2fx";
    if (key == "max_distance_m") return Tr("%.0f m", "%.0f м");
    if (key == "fly_speed") return Tr("%.1f m/s", "%.1f м/с");
    if (key == "speed_mps") return Tr("%.0f m/s", "%.0f м/с");
    return "%.2f";
}

void Field(int page, int index)
{
    const auto& control = echo::controls_for_page(page).at(index);
    auto label = Utf8(echo::translate(*settings, control.label));
    if (control.key == "glass_strength") label = Tr("Glow strength", "Яркость свечения");
    if (control.key == "ui_scale") label = Tr("UI scale", "Масштаб");
    if (control.key == "aim_point") label = Tr("Aim point", "Точка цели");
    if (control.key == "fly_speed") label = Tr("Fly speed", "Скорость полёта");
    const auto& value = settings->at(control.section).at(control.key);
    ImGui::PushID(control.key.c_str());
    switch (control.kind)
    {
    case echo::ControlKind::toggle:
    {
        bool checked = control.choices.empty() ? value.get<bool>() : value == control.choices.front().second;
        if (Checkbox(label.c_str(), &checked))
            Emit(control.section, control.key, control.choices.empty() ? fpv::Json(checked) : control.choices[checked ? 0 : 1].second);
        break;
    }
    case echo::ControlKind::choice:
    {
        int selected = 0;
        std::vector<std::string> labels;
        for (const auto& [name, option] : control.choices)
        {
            if (value == option)
                selected = int(labels.size());
            labels.push_back(Utf8(echo::translate(*settings, name)));
        }
        std::vector<const char*> items;
        for (const auto& item : labels)
            items.push_back(item.c_str());
        if (Combo(label.c_str(), &selected, items.data(), int(items.size())))
            Emit(control.section, control.key, control.choices[selected].second);
        break;
    }
    case echo::ControlKind::slider:
    {
        static const auto ranges = echo::schema();
        const auto& range = ranges.at(control.section + "." + control.key);
        const double low = range.at("minimum"), high = range.at("maximum"), step = range.at("step");
        const bool percent = control.key == "glass_strength";
        const double factor = percent ? 100.0 : 1.0;
        float current = float(value.get<double>() * factor);
        if (Slider(label.c_str(), &current, float(low * factor), float(high * factor),
                   percent ? "%.0f%%" : Units(control.key)))
        {
            const auto adjusted = std::clamp(std::round(current / (factor * step)) * step, low, high);
            if (adjusted != value.get<double>())
                Emit(control.section, control.key, adjusted);
        }
        break;
    }
    case echo::ControlKind::color:
    {
        const auto rgb = Hex(value.get<unsigned>());
        std::array color{rgb.x, rgb.y, rgb.z, rgb.w};
        if (ColorRow(label.c_str(), color.data()))
        {
            auto byte = [](float v) { return unsigned(std::lround(std::clamp(v, 0.f, 1.f) * 255.f)); };
            Emit(control.section, control.key, byte(color[0]) << 16 | byte(color[1]) << 8 | byte(color[2]));
        }
        break;
    }
    }
    if (!Indexing()) ui::RecordItem(control.key.c_str());
    ImGui::PopID();
}

void Fields(const char* id, unsigned icon, const char* title, int page, std::initializer_list<int> items)
{
    if (BeginGroup(id, icon, title))
        for (const int index : items)
            Field(page, index);
    EndGroup();
}

void AppButton(const char* id, const char* label, unsigned icon, ButtonKind kind = Btn_Ghost)
{
    ImGui::PushID(id);
    if (Button(label, icon, kind, ImVec2(ImGui::GetContentRegionAvail().x, 0)))
        Emit("@app", id, true);
    if (!Indexing()) ui::RecordItem(id);
    ImGui::PopID();
}

void Hint(const char* text)
{
    if (*text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, P.textDim);
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
    }
}

void PlayerList(const fpv::Json& state, const char* section)
{
    const auto active = state.value("selected", std::string{});
    if (Indexing())
        return;
    const auto list = state.value("players", fpv::Json::array());
    if (list.empty())
        return;
    ImGui::BeginChild("##players", ImVec2(0, dp(130)), ImGuiChildFlags_None);
    for (const auto& row : list)
    {
        const auto token = row[0].get<std::string>();
        const auto label = row[1].get<std::string>();
        ImGui::PushID(token.c_str());
        if (ImGui::Selectable("##player", active == token, 0, ImVec2(0, dp(25))))
            Emit(section, "select", token);
        const auto at = ImGui::GetItemRectMin() + ImVec2(dp(5), dp(3));
        TextFit(ImGui::GetWindowDrawList(), F.regular, dp(kTextM), at, Col(P.text), label.c_str(),
                ImGui::GetItemRectMax().x - at.x - dp(5));
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void AimPage()
{
    if (!BeginColumns("##aim")) return;
    Fields("##aim_active", icon::Gauge, Tr("Silent aim", "Сайлент аим"), aim, {0, 6, 7});
    Fields("##aim_display", icon::Eye, Tr("Display", "Отображение"), aim, {1});
    NextColumn();
    Fields("##aim_target", icon::Flag, Tr("Target selection", "Выбор цели"), aim, {2, 3});
    Fields("##aim_range", icon::Gauge, Tr("Working range", "Область действия"), aim, {4, 5});
    EndColumns();
}

void VisualsPage(int sub)
{
    if (!BeginColumns("##visuals")) return;
    if (sub == 0)
    {
        Fields("##players", icon::Contact, Tr("Players", "Игроки"), visuals, {0, 1, 2, 14, 3});
        NextColumn();
        Fields("##drones", icon::Game, Tr("Drones", "Дроны"), visuals, {15, 16});
        Fields("##render", icon::Eye, Tr("Display", "Отображение"), visuals, {4});
    }
    else
    {
        Fields("##enemy", icon::Palette, Tr("Enemies", "Противники"), visuals, {6, 7, 10, 11});
        NextColumn();
        Fields("##allied", icon::Palette, Tr("Teammates", "Союзники"), visuals, {8, 9, 12, 13});
    }
    EndColumns();
}

void MovementPage()
{
    if (!BeginColumns("##move")) return;
    Fields("##fly", icon::Game, Tr("Flight", "Полёт"), movement, {0, 1});
    Fields("##health", icon::Shield, Tr("Health", "Здоровье"), movement, {4});
    NextColumn();
    Fields("##speed", icon::Zap, Tr("Speed", "Скорость"), movement, {2, 3});
    Fields("##ammo", icon::Layers, Tr("Ammunition", "Боеприпасы"), movement, {5});
    EndColumns();
}

void DronePage()
{
    const auto& state = settings->at("drone");
    if (!BeginColumns("##drone")) return;
    if (BeginGroup("##roster", icon::Contact, Tr("Players", "Игроки")))
        PlayerList(state, "@drone");
    EndGroup();
    NextColumn();
    if (BeginGroup("##autopilot", icon::Game, Tr("Autopilot", "Автопилот")))
    {
        Field(drone, 0);
        const auto selected = state.value("selected", std::string{});
        ImGui::BeginDisabled(selected.empty() || !state.value("ready", false));
        if (Button(Tr("Fly to player", "Лететь к игроку"), icon::Flag, Btn_Primary, ImVec2(-FLT_MIN, 0)))
            Emit("@drone", "start", selected);
        ImGui::EndDisabled();
        if (Button(Tr("Stop · F9", "Стоп · F9"), icon::Cancel, Btn_Ghost, ImVec2(-FLT_MIN, 0)))
            Emit("@drone", "stop", true);
    }
    EndGroup();
    EndColumns();
}

void TeleportPage()
{
    const auto& state = settings->at("teleport");
    if (!BeginColumns("##teleport")) return;
    if (BeginGroup("##roster", icon::Contact, Tr("Opponents", "Противники")))
    {
        PlayerList(state, "@teleport");
        const auto selected = state.value("selected", std::string{});
        ImGui::BeginDisabled(selected.empty());
        if (Button(Tr("Teleport to player", "Перейти к игроку"), icon::Flag, Btn_Primary, ImVec2(-FLT_MIN, 0)))
            Emit("@teleport", "player", selected);
        ImGui::EndDisabled();
    }
    EndGroup();
    NextColumn();
    if (BeginGroup("##points", icon::Flag, Tr("Capture points", "Точки захвата")))
    {
        const auto points = state.value("points", fpv::Json::array());
        for (const char* id : {"A", "B", "C", "D", "E"})
        {
            ImGui::BeginDisabled(std::find(points.begin(), points.end(), fpv::Json(id)) == points.end());
            if (Button(id, 0, Btn_Ghost, ImVec2(dp(34), 0)))
                Emit("@teleport", "point", id);
            ImGui::EndDisabled();
            if (*id != 'E')
                ImGui::SameLine();
        }
        if (!Indexing())
            Hint(state.value("status", "").c_str());
    }
    EndGroup();
    EndColumns();
}

void ProfilePage()
{
    if (!BeginColumns("##profile")) return;
    if (BeginGroup("##config", icon::Folder, Tr("Configuration", "Конфигурация")))
    {
        AppButton("save", Tr("Save", "Сохранить"), icon::Save, Btn_Primary);
        AppButton("load", Tr("Load", "Загрузить"), icon::Folder);
    }
    EndGroup();
    NextColumn();
    if (BeginGroup("##app", icon::Info, "Aeris FPV"))
    {
        AppButton("diagnostics", Tr("Diagnostic report", "Сохранить отчёт"), icon::Pulse);
        AppButton("exit", Tr("Exit Aeris", "Закрыть Aeris"), icon::Close, Btn_Danger);
        if (!Indexing()) Hint(Utf8(*application_status).c_str());
    }
    EndGroup();
    EndColumns();
}

void SettingsPage(int sub)
{
    if (!BeginColumns("##settings")) return;
    if (sub == 0)
    {
        Fields("##appearance", icon::Palette, Tr("Appearance", "Оформление"), appearance, {0, 1, 2, 3, 4});
        NextColumn();
        if (BeginGroup("##navigation", icon::Layers, Tr("Navigation", "Навигация")))
        {
            int layout = settings->at("appearance").value("layout", std::string{}) == "nebula_compact" ? 1 : 0;
            const char* const layouts[] = {Tr("Expanded", "С подписями"), Tr("Compact", "Только иконки")};
            if (Combo(Tr("Sidebar", "Боковое меню"), &layout, layouts, 2))
                Emit("appearance", "layout", layout ? "nebula_compact" : "glass_sidebar");
            if (!Indexing()) ui::RecordItem("layout");
        }
        EndGroup();
    }
    else if (sub == 1)
    {
        Fields("##keys", icon::Keyboard, Tr("Menu and aim", "Меню и сайлент"), keys, {0, 3});
        NextColumn();
        Fields("##movement_keys", icon::Game, Tr("Movement", "Движение"), keys, {1, 2});
    }
    else
    {
        if (BeginGroup("##fps", icon::Gauge, Tr("Frame rate", "Частота кадров")))
        {
            AppButton("graphics_apply", Tr("Limit to 120 FPS", "Ограничить до 120 FPS"), icon::Zap, Btn_Primary);
            AppButton("graphics_restore", Tr("Restore previous limit", "Вернуть прежний лимит"), icon::Refresh);
            if (!Indexing()) Hint(feedback->c_str());
        }
        EndGroup();
        NextColumn();
        if (BeginGroup("##capture", icon::Monitor, Tr("Recording", "Запись")))
        {
            Field(appearance, 5);
            if (settings->at("appearance").value("recording_mode", false))
                Hint(Tr("Windowed or borderless mode required", "Нужен оконный или безрамочный режим"));
        }
        EndGroup();
    }
    EndColumns();
}
} // namespace

void DrawAerisPage(int page, int sub)
{
    switch (page)
    {
    case Page_Aim: AimPage(); break;
    case Page_Visuals: VisualsPage(sub); break;
    case Page_Drone: DronePage(); break;
    case Page_Movement: MovementPage(); break;
    case Page_Teleport: TeleportPage(); break;
    case Page_Configs: ProfilePage(); break;
    case Page_Settings: SettingsPage(sub); break;
    }
}
} // namespace menu
