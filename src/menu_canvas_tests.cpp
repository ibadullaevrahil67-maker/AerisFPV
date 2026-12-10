#include "menu_canvas.h"
#include <cmath>
#include <stdexcept>
#include <tuple>
#include <fstream>
namespace fpv
{
Json menu_interaction_tests()
{
    using Kind = echo::MenuWindow::Kind;
    Config c;
    c.appearance["ui_scale"] = 1.4;
    for (const char *k : {"rgb_box", "rgb_skeleton", "friendly_rgb_box", "friendly_rgb_skeleton"})
        c.visuals[k] = false;
    auto settings = aeris_settings(c);
    const std::wstring status = L"INPUT REGRESSION";
    MenuCanvas canvas;
    canvas.prewarm(settings, 2560, 1440, status);
    unsigned comparisons = 0, cached = 0;
    double patchMax = 0, tabMax = 0, fullMax = 0;
    auto require = [](bool okay, const char *why) {
        if (!okay)
            throw std::runtime_error(why);
    };
    auto input = [&](Kind kind, int x, int y, int value = 0) {
        auto result = canvas.input(kind, x, y, value, settings);
        if (result.changed)
        {
            apply_aeris_change(c, result.change);
            settings = aeris_settings(c);
        }
        return result;
    };
    auto draw = [&](MenuCanvas::Input result) {
        require(result.repaint, "input failed to schedule repaint immediately");
        auto updated = canvas.redraw(settings, 2560, 1440, status, result.structural);
        return updated;
    };
    const double scale = std::min(canvas.pixels.width / 1080., canvas.pixels.height / 620.);
    auto s = [&](double x) { return int(std::lround(x * scale)); };
    const int pad = std::max(14, s(16)), navY = pad + std::max(90, s(98)), navH = std::max(42, s(46)),
              navGap = std::max(7, s(9));
    for (int cycle = 0; cycle < 3; ++cycle)
        for (int page : {1, 2, 3, 4, 5, 6, 0})
        {
            auto result = input(Kind::down, pad + 20, navY + page * (navH + navGap) + navH / 2);
            require(canvas.menu.page() == page, "nav input changes page");
            auto update = draw(result);
            require(update.cached && !update.patch,
                    "tab must display prepared bitmap immediately, not wait for status");
            ++cached;
            tabMax = std::max(tabMax, update.render_ms);
            input(Kind::up, 0, 0);
        }
    auto compare = [&] {
        auto reference = canvas.menu;
        auto begin = Clock::now();
        auto full = reference.render(settings, 2560, 1440, status);
        fullMax = std::max(fullMax, std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
        if(full.rgba != canvas.pixels.rgba)
        {
            size_t different=0,first=0;
            for(size_t i=0;i<full.rgba.size();++i)
                if(full.rgba[i]!=canvas.pixels.rgba[i]) {if(!different)first=i; ++different;}
            std::filesystem::create_directories("build/legacy-render-diagnostic");
            std::ofstream("build/legacy-render-diagnostic/expected.rgba",std::ios::binary).write(full.rgba.data(),full.rgba.size());
            std::ofstream("build/legacy-render-diagnostic/actual.rgba",std::ios::binary).write(canvas.pixels.rgba.data(),canvas.pixels.rgba.size());
            std::ofstream("build/legacy-render-diagnostic/frame.json") << Json{{"width",full.width},{"height",full.height}};
            throw std::runtime_error("interactive patch mismatch: comparison="+std::to_string(comparisons)+
                " page="+std::to_string(canvas.menu.page())+" bytes="+std::to_string(different)+
                " first="+std::to_string(first));
        }
        ++comparisons;
    };
    // FOV scalar slider, at its actual compact Aeris control geometry.
    const int left = std::max(190, s(225)) + pad + s(22), divider = pad + std::max(69, s(76)), top = divider + s(17);
    const int card = std::min((canvas.pixels.width - pad - (std::max(190, s(225)) + pad) - s(44) - s(12)) / 2, s(220));
    const int fovLeft = left + card + s(12), fovBottom = top + s(305), fovY = fovBottom - s(18), fovX = fovLeft + s(16),
              fovRight = fovLeft + card - s(77);
    auto first = input(Kind::down, fovX, fovY);
    require(first.changed && first.change.key == "fov_degrees", "FOV fixture addresses actual slider");
    auto update = draw(first);
    require(update.patch, "FOV down must use row patch");
    for (int i = 0; i < 10; ++i)
    {
        auto result = input(Kind::move, fovX + (fovRight - fovX) * i / 9, fovY);
        if (result.repaint)
        {
            auto patch = draw(result);
            require(patch.patch, "drag must not animate whole menu");
            patchMax = std::max(patchMax, patch.render_ms);
            compare();
        }
    }
    auto release = input(Kind::up, 0, 0);
    require(release.repaint, "released slider schedules its final patch");
    draw(release);
    compare();
    auto obstacle = canvas.menu.control_value_rect("aim", "through_obstacles");
    require(obstacle.right > obstacle.left, "through-obstacles toggle has a real hit region");
    auto toggle = input(Kind::down, (obstacle.left + obstacle.right) / 2, (obstacle.top + obstacle.bottom) / 2);
    require(toggle.changed && toggle.change.key == "through_obstacles" && c.through_obstacles,
            "new row must toggle its own option without shifting FOV/target controls");
    draw(toggle);
    input(Kind::up, 0, 0);
    compare();
    auto aimDrones = canvas.menu.control_value_rect("aim", "drones");
    require(aimDrones.right > aimDrones.left && aimDrones.bottom <= canvas.pixels.height - s(40), "drone aim switch is visible");
    auto droneAimToggle = input(Kind::down, (aimDrones.left + aimDrones.right)/2, (aimDrones.top + aimDrones.bottom)/2);
    require(droneAimToggle.changed && c.silent_drones && !c.esp_drones, "drone aim switch is independent of drone ESP");
    draw(droneAimToggle); input(Kind::up,0,0); compare();
    draw(input(Kind::down, pad + 20, navY + 3 * (navH + navGap) + navH / 2));
    input(Kind::up, 0, 0);
    for (const char *key : {"god", "infinite_ammo"})
    {
        auto area = canvas.menu.control_value_rect("survival", key);
        require(area.right > area.left && area.left >= 0 && area.right <= canvas.pixels.width - pad &&
                    area.bottom <= canvas.pixels.height - s(85),
                "survival toggle must have a visible actual hit region");
        auto change = input(Kind::down, (area.left + area.right) / 2, (area.top + area.bottom) / 2);
        require(change.changed && change.change.section == "survival" && change.change.key == key &&
                    settings["survival"][key] == true,
                "survival toggle must change its own runtime setting");
        draw(change); input(Kind::up, 0, 0); compare();
    }
    // Switch ESP to Colors and exercise SV/hue plus their final released state.
    draw(input(Kind::down, pad + 20, navY + navH + navGap + navH / 2));
    input(Kind::up, 0, 0);
    for (const char *key : {"box", "skeleton", "distance_label", "player_names", "drones", "drone_crates", "show_allies", "box_style", "max_distance_m"})
    {
        const auto area = canvas.menu.control_value_rect("esp", key);
        require(area.right > area.left && area.left >= 0 && area.right <= canvas.pixels.width - pad &&
                    area.bottom <= canvas.pixels.height - s(50), "all ESP elements including drone crates remain visible");
    }
    auto droneArea = canvas.menu.control_value_rect("esp", "drones");
    auto droneToggle = input(Kind::down, (droneArea.left+droneArea.right)/2, (droneArea.top+droneArea.bottom)/2);
    require(droneToggle.changed && droneToggle.change.section=="esp" && droneToggle.change.key=="drones" && c.esp_drones && c.silent_drones,
            "drone ESP input changes its own runtime setting");
    draw(droneToggle); input(Kind::up,0,0); compare();
    auto crateArea=canvas.menu.control_value_rect("esp","drone_crates");
    auto crateToggle=input(Kind::down,(crateArea.left+crateArea.right)/2,(crateArea.top+crateArea.bottom)/2);
    require(crateToggle.changed&&crateToggle.change.key=="drone_crates"&&c.esp_drone_crates&&c.esp_drones&&c.silent_drones,
            "crate ESP input leaves drone ESP and aim untouched");
    draw(crateToggle);input(Kind::up,0,0);compare();
    auto nameArea = canvas.menu.control_value_rect("esp", "player_names");
    auto nameToggle = input(Kind::down, (nameArea.left + nameArea.right) / 2, (nameArea.top + nameArea.bottom) / 2);
    require(nameToggle.changed && nameToggle.change.key == "player_names" && !c.player_names,
            "actual name toggle changes its own runtime config");
    draw(nameToggle); input(Kind::up, 0, 0); compare();
    const int right = canvas.pixels.width - pad - s(22), split = left + int((right - left) * .53),
              editRight = split - s(18);
    draw(input(Kind::down, editRight - 20, top + s(16)));
    input(Kind::up, 0, 0);
    draw(input(Kind::down, left + s(15), top + s(82)));
    input(Kind::up, 0, 0);
    for (bool hue : {false, true})
    {
        auto begin = input(Kind::down, left + s(15), top + s(hue ? 408 : 245));
        require(begin.changed && canvas.menu.active_color_patch(),
                "actual palette input must keep cached color surface");
        auto initial = draw(begin);
        require(initial.patch, "palette down must be patch only");
        for (int i = 0; i < 10; ++i)
        {
            auto result =
                input(Kind::move, left + (editRight - left - 1) * i / 9, top + s(hue ? 408 : 227 + 159. * i / 9));
            if (result.repaint)
            {
                auto patch = draw(result);
                require(patch.patch, "palette move must not invalidate cached background");
                patchMax = std::max(patchMax, patch.render_ms);
                compare();
            }
        }
        draw(input(Kind::up, 0, 0));
        compare();
    }
    for (auto entry : std::array<std::tuple<int, const char *, const char *>, 5>{{{0, "aim", "max_distance_m"},
                                                                                  {3, "movement", "fly_speed"},
                                                                                  {3, "movement", "multiplier"},
                                                                                  {2, "appearance", "glass_strength"},
                                                                                  {1, "esp", "max_distance_m"}}})
    {
        auto [page, section, key] = entry;
        if (canvas.menu.page() != page)
        {
            draw(input(Kind::down, pad + 20, navY + page * (navH + navGap) + navH / 2));
            input(Kind::up, 0, 0);
        }
        if (page == 1)
        {
            draw(input(Kind::down, left + s(15), top + s(16)));
            input(Kind::up, 0, 0);
        }
        auto rect = canvas.menu.control_value_rect(section, key);
        require(rect.right > rect.left, "actual slider value rectangle exists");
        auto startDrag = input(Kind::down, rect.left + (rect.right - rect.left) / 3, (rect.top + rect.bottom) / 2);
        require(startDrag.changed && startDrag.change.key == key, "test addresses requested real slider");
        draw(startDrag);
        compare();
        for (int i = 0; i < 5; ++i)
        {
            auto result =
                input(Kind::move, rect.left + (rect.right - rect.left) * (i + 1) / 6, (rect.top + rect.bottom) / 2);
            if (result.repaint)
            {
                draw(result);
                compare();
            }
        }
        draw(input(Kind::up, 0, 0));
        compare();
    }
    // Isolated list fixture exercises production hit regions and captured IDs.
    auto teleportSettings = aeris_settings(c);
    teleportSettings["teleport"] = {
        {"players", Json::array({Json::array({"12:21", "Fixture Alice"}), Json::array({"13:22", "Fixture Bob"})})},
        {"points", Json::array({"A", "C", "E"})},
        {"selected", ""},
        {"status", "ISOLATED TELEPORT INPUT FIXTURE"}};
    MenuCanvas targetCanvas;
    targetCanvas.prewarm(teleportSettings, 2560, 1440, status);
    targetCanvas.menu.select_page(5);
    targetCanvas.redraw(teleportSettings, 2560, 1440, status, true);
    auto click = [&](int action, int row = -1) {
        auto r = targetCanvas.menu.action_rect(action, row);
        require(r.right > r.left, "teleport hit region missing");
        return targetCanvas.input(Kind::down, (r.left + r.right) / 2, (r.top + r.bottom) / 2, 0, teleportSettings);
    };
    std::swap(teleportSettings["teleport"]["players"][0], teleportSettings["teleport"]["players"][1]);
    auto select = click(400, 0);
    require(select.changed && select.change.section == "@teleport" && select.change.key == "select" &&
                select.change.value == "12:21",
            "list reorder retargeted the already drawn player row");
    teleportSettings["teleport"]["selected"] = "12:21";
    targetCanvas.redraw(teleportSettings, 2560, 1440, status, true);
    auto execute = click(401);
    require(execute.changed && execute.change.key == "player" && execute.change.value == "12:21",
            "player action must preserve selected identity");
    auto point = click(422);
    require(point.changed && point.change.key == "point" && point.change.value == "C",
            "C button must emit actual point label");
    require(targetCanvas.menu.action_rect(421).right == 0, "unavailable B must not be clickable");
    auto reference = targetCanvas.menu;
    auto full = reference.render(teleportSettings, 2560, 1440, status);
    require(full.rgba == targetCanvas.pixels.rgba, "teleport cache differs from real rendered page");
    auto droneSettings = aeris_settings(c);
    droneSettings["drone"]["players"] = Json::array({Json::array({"12:21", "Fixture Alice"}),Json::array({"13:22", "Fixture Bob"})});
    droneSettings["drone"]["ready"] = true;
    droneSettings["drone"]["selected"] = "12:21";
    targetCanvas.menu.select_page(6);
    targetCanvas.redraw(droneSettings, 2560, 1440, status, true);
    auto droneClick = [&](int action, int row = -1) {
        const auto r = targetCanvas.menu.action_rect(action, row);
        require(r.right > r.left && r.bottom < targetCanvas.pixels.height, "autopilot button must be visible");
        return targetCanvas.input(Kind::down, (r.left+r.right)/2, (r.top+r.bottom)/2, 0, droneSettings);
    };
    std::swap(droneSettings["drone"]["players"][0], droneSettings["drone"]["players"][1]);
    const auto droneSelect = droneClick(500,0);
    require(droneSelect.changed && droneSelect.change.section == "@drone" && droneSelect.change.value == "12:21",
            "drone selection preserves drawn identity when roster reorders");
    const auto launch = droneClick(501);
    require(launch.changed && launch.change.key == "start" && launch.change.value == "12:21", "start binds selected identity");
    const auto stop = droneClick(504);
    require(stop.changed && stop.change.key == "stop", "manual stop works independently of selected target");
    auto allyTab=droneClick(505);require(allyTab.structural,"allies subpage redraws immediately");
    targetCanvas.redraw(droneSettings,2560,1440,status,true);
    auto field=targetCanvas.menu.action_rect(506);
    require(field.right>field.left&&field.bottom<targetCanvas.pixels.height-s(40),"allies text field stays inside menu at 140 percent");
    droneClick(506);
    for(wchar_t ch:std::wstring(L"Алексей"))targetCanvas.input(Kind::character,0,0,ch,droneSettings);
    auto saveAlly=droneClick(507);
    require(saveAlly.changed&&saveAlly.change.section=="drone"&&saveAlly.change.value==Json::array({"Алексей"}),"manual Cyrillic text produces persisted ally list");
    droneSettings["drone"]["allies"]=saveAlly.change.value;
    targetCanvas.redraw(droneSettings,2560,1440,status,true);
    droneClick(508,0);targetCanvas.input(Kind::character,0,0,L'\b',droneSettings);targetCanvas.input(Kind::character,0,0,L'я',droneSettings);
    auto editedAlly=droneClick(507);
    require(editedAlly.changed&&editedAlly.change.value==Json::array({"Алексея"}),"existing ally nickname can be edited");
    droneSettings["drone"]["allies"]=editedAlly.change.value;
    targetCanvas.redraw(droneSettings,2560,1440,status,true);
    const auto deleteAlly=droneClick(509,0);
    require(deleteAlly.changed&&deleteAlly.change.value.empty(),"ally nickname can be deleted");
    droneClick(505);
    droneSettings["drone"]["ready"] = false;
    targetCanvas.redraw(droneSettings, 2560, 1440, status, true);
    require(targetCanvas.menu.action_rect(501).right == 0 && targetCanvas.menu.action_rect(504).right > 0,
            "unqualified drone disables start but keeps stop accessible");
    return {{"obstacle_toggle_checks", 2},
            {"survival_toggle_checks", 4},
            {"esp_name_toggle_and_bounds", true},
            {"drone_toggle_and_bounds_checks", 4},
            {"crate_toggle_and_bounds_checks", 2},
            {"teleport_input_checks", 5},
            {"drone_autopilot_input_checks", 4},
            {"drone_allies_add_edit_delete_unicode_and_bounds", true},
            {"cached_tab_switches", cached},
            {"pixel_identical_slider_palette_states", comparisons},
            {"max_cached_tab_ms", tabMax},
            {"max_patch_ms", patchMax},
            {"max_comparison_full_render_ms", fullMax}};
}
} // namespace fpv
