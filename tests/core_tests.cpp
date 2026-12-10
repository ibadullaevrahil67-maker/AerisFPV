#include "core.h"
#include "game_graphics.h"
#include "aeris_menu.h"
#include "gpu_overlay.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace fpv;
int checks = 0;
void check(bool x, const char *message)
{
    ++checks;
    if (!x)
        throw std::runtime_error(message);
}
void expect_near(double a, double b, const char *m)
{
    check(std::abs(a - b) < 1e-8, m);
}
int main()
{
    try
    {
        expect_near(distance_m({0, 0, 0}, {300, 400, 0}), 5, "3D units -> metres");
        expect_near(distance_m({0, 0, 0}, {0, 0, 50000}), 500, "vertical distance");
        check(in_distance({}, {49999.9, 0, 0}, 500), "below 500");
        check(in_distance({}, {50000, 0, 0}, 500), "inclusive 500");
        check(!in_distance({}, {50000.01, 0, 0}, 500), "over 500");
        check(!in_distance({}, {100001, 0, 0}, 9999), "execution clamps max");
        check(!in_distance({}, {NAN, 0, 0}, 500), "nan distance");
        Camera c{{}, {}, 90, 16. / 9, 10, false};
        auto p = project(c, {100, 0, 0}, 1920, 1080);
        check(bool(p), "forward projects");
        expect_near(p->x, 960, "screen center x");
        expect_near(p->y, 540, "screen center y");
        p = project(c, {100, 100, 0}, 1920, 1080);
        expect_near(p->x, 1920, "horizontal 90deg boundary");
        check(!project(c, {-100, 0, 0}, 1920, 1080), "behind rejected");
        check(!project(c, {10, 0, 0}, 1920, 1080), "near plane rejected");
        check(!project(c, {NAN, 0, 0}, 1920, 1080), "projection nan");
        check(!project(c, {100, 0, 0}, 0, 1080), "empty viewport");
        c.rotation = {0, 90, 0};
        p = project(c, {0, 100, 0}, 800, 600);
        check(bool(p), "UE yaw axis");
        expect_near(p->x, 400, "yaw center");
        c.rotation = {90, 0, 0};
        p = project(c, {0, 0, 100}, 800, 600);
        expect_near(p->y, 300, "pitch up");
        Screen a{-100, 200}, b{1000, 200};
        check(clip_segment(a, b, 800, 600), "segment clipped");
        expect_near(a.x, 0, "clip left");
        expect_near(b.x, 800, "clip right");
        a = {-100, -50};
        b = {-20, 100};
        check(!clip_segment(a, b, 800, 600), "offscreen segment rejected");
        Transform t{{0, 0, std::sqrt(.5), std::sqrt(.5)}, {100, 200, 300}, 0, {2, 3, 4}, 0};
        check(valid(t), "valid quaternion");
        Vec point = transform_point(t, {1, 0, 0});
        expect_near(point.x, 100, "rotation x");
        expect_near(point.y, 202, "scaled rotated y");
        expect_near(point.z, 300, "translation z");
        t.q[3] = NAN;
        check(!valid(t), "invalid quaternion rejected");
        Config cfg;
        cfg.esp_distance = 900;
        cfg.aim_distance = -10;
        cfg.fly_speed = INFINITY;
        cfg.fov = NAN;
        cfg.multiplier = 99;
        cfg.bone = "imaginary";
        cfg.aim_key = cfg.fly_key;
        cfg.validate();
        expect_near(cfg.esp_distance, 500, "ESP config clamp");
        expect_near(cfg.aim_distance, 1, "aim config lower clamp");
        expect_near(cfg.fly_speed, 5, "infinite speed fallback");
        expect_near(cfg.fov, 10, "NaN fov fallback");
        expect_near(cfg.multiplier, 3, "speed range");
        check(cfg.bone == "head", "bone fallback");
        check(cfg.aim_key != cfg.fly_key, "hotkey conflict");
        auto dir = input_vector(0, 1, 1, 1);
        expect_near(length(dir), 1, "3D input normalized");
        expect_near(length(input_vector(60, 0, 0, 0)), 0, "idle input zero");
        Vec accumulated;
        for (int i = 0; i < 60; ++i)
            accumulated = accumulated + dir * (500. / 60);
        expect_near(length(accumulated), 500, "60fps integration");
        Vec other;
        for (int i = 0; i < 144; ++i)
            other = other + dir * (500. / 144);
        expect_near(length(other), 500, "144fps integration");
        auto now = Clock::now();
        Snapshot s;
        s.valid = true;
        s.sampled = s.camera_at = now;
        s.pid = 1;
        s.generation = 3;
        s.world = 50;
        s.pc = 60;
        s.local = 70;
        s.local_team = 1;
        Entity e;
        e.id = {90, 4, 5};
        e.alive = e.pose_valid = true;
        e.team = 2;
        e.head = 0;
        e.chest = 1;
        e.pose_at = now;
        e.bones = {{50000, 0, 0}, {50000, 0, 0}};
        s.entities.push_back(e);
        Config aim;
        aim.fov = 10;
        auto q = select_target(s, aim, {}, {1, 0, 0}, now);
        check(bool(q), "500m target selected");
        s.entities[0].bones[0].x += .01;
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "target over 500 excluded");
        s.entities[0] = e;
        s.entities[0].bones[0] = {10000 * cos(5 * 3.141592653589793 / 180), 10000 * sin(5 * 3.141592653589793 / 180),
                                  0};
        check(bool(select_target(s, aim, {}, {1, 0, 0}, now)), "FOV inclusive full-angle half boundary");
        s.entities[0].bones[0].y += 1;
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "outside FOV");
        s.entities[0] = e;
        s.entities[0].team = -1;
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "unknown team not enemy");
        s.entities[0] = e;
        s.entities[0].team = 1;
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "allies excluded");
        s.entities[0] = e;
        s.entities[0].self = true;
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "local excluded");
        s.entities[0] = e;
        s.entities[0].head = -1;
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "missing bone excluded");
        s.entities[0] = e;
        s.entities[0].alive = false;
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "dead excluded");
        s.entities[0] = e;
        check(!select_target(s, aim, {}, {1, 0, 0}, now + std::chrono::seconds(1)), "stale snapshot");
        s.entities[0].pose_at = now - std::chrono::seconds(1);
        check(!select_target(s, aim, {}, {1, 0, 0}, now), "stale bones");
        s.entities[0] = e;
        e.id.index = 2;
        s.entities.push_back(e);
        q = select_target(s, aim, {}, {1, 0, 0}, now);
        check(q && q->entity == 1, "stable equal-angle index tie");
        auto savedEntities = s.entities;
        Entity aimDrone; aimDrone.drone = aimDrone.alive = true; aimDrone.id = {91, 5, 6};
        aimDrone.team = 2; aimDrone.position = {1000, 0, 0}; aimDrone.bounds_at = now;
        s.entities = {aimDrone};
        check(!select_target(s, aim, {}, {1,0,0}, now), "drone aim requires its own switch");
        aim.silent_drones = true;
        auto selectedDrone = select_target(s, aim, {}, {1,0,0}, now);
        check(selectedDrone && selectedDrone->bone == -1, "drone uses real body center without a fabricated human bone");
        s.entities[0].bounds_at -= std::chrono::seconds(1);
        check(!select_target(s, aim, {}, {1,0,0}, now), "stale drone center cannot be selected");
        s.entities = savedEntities; aim.silent_drones = false;
        auto copy = s;
        check(compatible_context(s, copy), "same context");
        ++copy.generation;
        check(!compatible_context(s, copy), "new generation invalidates");
        check(!fresh(now + std::chrono::seconds(1), now), "future timestamp rejected");
        auto path = std::filesystem::temp_directory_path() / L"AerisFPV-tests" / L"config.json";
        std::filesystem::create_directories(path.parent_path());
        std::string warning;
        {
            std::ofstream f(path);
            f << "{broken";
        }
        auto loaded = Config::load(path, warning);
        check(!warning.empty(), "damaged config diagnosed");
        {
            std::ofstream f(path);
            f << Json{{"schema", 999}};
        }
        loaded = Config::load(path, warning);
        check(warning == "config_schema", "unknown schema rejected");
        cfg.silent = cfg.through_obstacles = cfg.fly = cfg.speed = true;
        cfg.god = cfg.infinite_ammo = true;
        cfg.save(path);
        loaded = Config::load(path, warning);
        check(!loaded.silent && !loaded.through_obstacles && !loaded.fly && !loaded.speed, "mutating functions never auto-arm");
        check(!loaded.god && !loaded.infinite_ammo, "protection and ammo never auto-arm from saved settings");
        check(warning.empty(), "saved config loads");
        {
            auto legacy = Json::parse(std::ifstream(path));
            legacy["trigger"] = true;
            legacy["trigger_enabled"] = true;
            legacy["trigger_delay_ms"] = 0;
            legacy["aim_distance_m"] = 135.;
            std::ofstream(path) << legacy;
        }
        loaded = Config::load(path, warning);
        loaded.save(path);
        const auto migrated = Json::parse(std::ifstream(path));
        check(!migrated.contains("trigger") && !migrated.contains("trigger_enabled") &&
              !migrated.contains("trigger_delay_ms"), "removed automatic fire fields are discarded");
        expect_near(loaded.aim_distance, 135., "other legacy settings are preserved");
        check(!aeris_settings(loaded)["aim"].contains("trigger_enabled"), "removed automatic fire has no menu binding");
        auto game_settings = path;
        game_settings += L".graphics.ini";
        auto graphics_backup = game_settings;
        graphics_backup += L".aeris-graphics.bak";
        const auto put_settings = [&](const std::string &contents) {
            std::ofstream(game_settings, std::ios::binary) << contents;
        };
        const auto load_settings = [&] {
            std::ifstream file(game_settings, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(file), {});
        };
        const std::string graphics_prefix = "\xef\xbb\xbf[ScalabilityGroups]\r\nsg.ShadowQuality=3\r\n"
            "sg.TextureQuality=3\r\n[/Script/Engine.GameUserSettings]\r\nResolutionSizeX=2560\r\nFrameRateLimit = ";
        const std::string graphics_suffix = " ; pacing\r\nbUseVSync=False\r\n[Other]\r\nFrameRateLimit=241\r\n";
        const auto graphics_original = graphics_prefix + "0.000000" + graphics_suffix;
        const auto graphics_limited = graphics_prefix + "120.000000" + graphics_suffix;
        put_settings(graphics_original);
        check(update_game_graphics(game_settings, GraphicsAction::apply, false) == GraphicsResult::applied &&
                  load_settings() == graphics_limited && std::filesystem::exists(graphics_backup),
              "game smoothness changes only the game FPS limit and saves rollback input");
        check(update_game_graphics(game_settings, GraphicsAction::apply, false) == GraphicsResult::unchanged &&
                  load_settings() == graphics_limited, "applying FPS cap twice keeps the same config");
        put_settings(graphics_limited + "Other=updated\r\n");
        check(update_game_graphics(game_settings, GraphicsAction::restore, false) == GraphicsResult::restored &&
                  load_settings() == graphics_original + "Other=updated\r\n" && !std::filesystem::exists(graphics_backup),
              "restoring game FPS preserves unrelated edits");
        put_settings(graphics_prefix + "90.000000" + graphics_suffix);
        check(update_game_graphics(game_settings, GraphicsAction::apply, false) == GraphicsResult::unchanged,
              "a manually chosen 90 FPS limit is preserved");
        std::ofstream(graphics_backup, std::ios::binary) << graphics_original;
        check(update_game_graphics(game_settings, GraphicsAction::apply, false) == GraphicsResult::applied &&
                  load_settings() == graphics_limited, "the previous Aeris 90 FPS preset upgrades to 120 FPS");
        check(update_game_graphics(game_settings, GraphicsAction::restore, false) == GraphicsResult::restored &&
                  load_settings() == graphics_original, "updating the preset preserves its original rollback");
        put_settings(graphics_prefix + "60.000000" + graphics_suffix);
        check(update_game_graphics(game_settings, GraphicsAction::apply, false) == GraphicsResult::unchanged &&
                  load_settings() == graphics_prefix + "60.000000" + graphics_suffix &&
                  !std::filesystem::exists(graphics_backup), "a lower existing FPS cap is preserved");
        std::filesystem::remove(game_settings);
        {
            std::ofstream f(path);
            f << Json{{"schema", 1}, {"appearance", {{"hide_from_recording", true}, {"theme", "emerald"}}}};
        }
        auto recording_config = Config::load(path, warning);
        check(warning.empty() && recording_config.appearance["recording_mode"] == false &&
                  !recording_config.appearance.contains("hide_from_recording") &&
                  recording_config.appearance["theme"] == "emerald",
              "legacy capture exclusion is discarded without changing appearance or enabling recording mode");
        apply_aeris_change(recording_config, {"appearance", "recording_mode", true});
        recording_config.save(path);
        recording_config = Config::load(path, warning);
        check(warning.empty() && aeris_settings(recording_config)["appearance"]["recording_mode"] == true &&
                  recording_config.box && recording_config.skeleton,
              "recording mode persists without changing configured ESP elements");
        {
            std::ofstream f(path);
            f << Json{{"schema", 1}, {"appearance", {{"theme", "midnight"}, {"language", "en"}}}};
        }
        const auto legacy_nebula = Config::load(path, warning);
        check(warning.empty() && legacy_nebula.appearance["theme"] == "violet" &&
                  legacy_nebula.appearance["language"] == "en",
              "retired Nebula theme migrates to Violet while preserving other appearance settings");
        apply_aeris_change(loaded, {"aim", "through_obstacles", true});
        check(loaded.through_obstacles && aeris_settings(loaded)["aim"]["through_obstacles"] == true,
              "through-obstacles switch reaches runtime config and canonical menu state");
        apply_aeris_change(loaded, {"survival", "god", true});
        apply_aeris_change(loaded, {"survival", "infinite_ammo", true});
        check(loaded.god && loaded.infinite_ammo && aeris_settings(loaded)["survival"]["god"] == true,
              "survival controls reach canonical runtime config");
        apply_aeris_change(loaded, {"appearance", "glass_strength", .43});
        expect_near(loaded.appearance["glass_strength"].get<double>(), .43,
                    "Aeris glass slider persists numeric types");
        apply_aeris_change(loaded, {"esp", "rgb_box", false});
        check(!loaded.visuals["rgb_box"].get<bool>(), "Aeris RGB toggle changes runtime config");
        apply_aeris_change(loaded, {"movement", "fly_speed", 12.5});
        expect_near(loaded.fly_speed, 13, "Aeris movement slider stores whole metres per second");
        apply_aeris_change(loaded, {"esp", "max_distance_m", 900});
        expect_near(loaded.esp_distance, 500, "Aeris menu range bounded at runtime");
        loaded.appearance["ui_scale"] = 99.;
        loaded.appearance["theme"] = "invalid";
        loaded.visuals["enemy_box_color"] = -50;
        loaded.validate();
        expect_near(loaded.appearance["ui_scale"].get<double>(), 1.4, "UI scale clamp");
        check(loaded.appearance["theme"] == "violet" && loaded.visuals["enemy_box_color"] == 0,
              "damaged visual configuration normalized");
        HWND fixture = CreateWindowExW(0, L"STATIC", L"Aeris FPV hidden geometry fixture", WS_POPUP, 0, 0, 640, 360,
                                       nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        check(fixture != nullptr, "hidden viewport fixture created");
        Snapshot display;
        display.valid = true;
        display.gameplay = true;
        display.pid = 1;
        display.generation = 1;
        display.world = 3;
        display.pc = 4;
        display.local = 1;
        display.game_state = 2;
        display.window = fixture;
        display.sampled = display.camera_at = Clock::now();
        display.camera.fov = 90;
        display.local_team = 0;
        Entity visible;
        visible.alive = true;
        visible.team = 1;
        visible.position = {50000, 0, 0};
        visible.radius = 34;
        visible.half_height = 90;
        Entity owner;
        owner.self = true;
        owner.alive = true;
        owner.id.address = 1;
        display.entities = {visible, owner};
        Config visual;
        visual.show_fov = false;
        visual.skeleton = false;
        auto header=build_gpu_frame_header(display);
        check(header.valid&&header.lines.empty()&&header.texts.empty()&&header.fov_radius==0,
              "render seed must not project entities or calculate FOV before capacity wait");
        auto frame = build_gpu_frame(display, visual);
        check(frame.texts.size() == 1 && frame.texts[0].text == L"500 m" && frame.lines.size() == 4,
              "GPU ESP includes exact 500m and real capsule");
        auto &posed = display.entities[0];
        posed.pose_valid = true;
        posed.pose_at = Clock::now();
        posed.bones = {{49990, 5, 0}, {49990, 5, 40}, {49995, 15, 70}};
        posed.names = {"pelvis", "spine_03", "head"};
        posed.parents = {-1, 0, 1};
        visual.skeleton = true;
        auto pose_frame = build_gpu_frame(display, visual);
        check(pose_frame.lines.size() == 6 && pose_frame.lines[0].skeleton &&
                  pose_frame.lines[2].x1 == frame.lines[0].x1 && pose_frame.lines[2].y1 == frame.lines[0].y1 &&
                  pose_frame.texts[0].y == frame.texts[0].y,
              "a fresh skeleton does not move the capsule box or distance label");
        auto pose_source = std::make_shared<Snapshot>(display);
        auto &confirmed = pose_source->entities[0];
        const auto pose_time = Clock::now() - std::chrono::milliseconds(15);
        pose_source->sampled = pose_source->camera_at = confirmed.pose_at = pose_time;
        confirmed.pose_read_at = pose_time + std::chrono::milliseconds(9);
        confirmed.id = {200, 3, 4};
        confirmed.mesh = 201;
        confirmed.asset = 202;
        confirmed.player_state = 203;
        confirmed.position.x -= 100;
        EspPoseHistory history;
        history.update(pose_source, pose_time + std::chrono::milliseconds(4));
        auto gap = std::make_shared<Snapshot>(*pose_source);
        gap->sampled += std::chrono::milliseconds(12);
        gap->entities[0].pose_valid = false;
        gap->entities[0].bones.clear();
        gap->entities[0].position.y += 25;
        history.update(gap, gap->sampled);
        const auto held = build_gpu_frame(*gap, visual, {gap->camera, pose_time}, &history);
        const auto baseline = build_gpu_frame(*pose_source, visual);
        check(held.lines.size() == 6 && held.lines[0].skeleton && held.lines[0].x1 > baseline.lines[0].x1,
              "brief pose gap keeps actual skeleton translated to the current root");
        auto changed_player = gap->entities[0];
        ++changed_player.id.serial;
        check(!history.recent(changed_player, gap->sampled), "reused actor index cannot inherit a pose");
        changed_player = gap->entities[0];
        ++changed_player.mesh;
        check(!history.recent(changed_player, gap->sampled), "new mesh cannot inherit a pose");
        changed_player = gap->entities[0];
        changed_player.position.y += 500;
        check(!history.recent(changed_player, gap->sampled), "a position discontinuity discards held pose geometry");
        check(!history.recent(gap->entities[0], pose_time + std::chrono::milliseconds(33)),
              "an expired held pose cannot be reused");
        auto next_round = std::make_shared<Snapshot>(*gap);
        ++next_round->game_state;
        history.update(next_round, gap->sampled);
        check(!history.recent(next_round->entities[0], gap->sampled), "held pose clears when the match changes");
        const auto pose_check_at = Clock::now();
        display.sampled = display.camera_at = pose_check_at;
        posed.pose_at = pose_check_at - std::chrono::milliseconds(115);
        check(build_gpu_frame(display, visual).lines.size() == 6,
              "a pose still valid under acquisition's age limit is drawn");
        posed.pose_at = pose_check_at - std::chrono::milliseconds(151);
        check(build_gpu_frame(display, visual).lines.size() == 4,
              "an expired pose leaves the player box visible");
        posed = visible;
        visual.skeleton = false;
        display.entities[0].position.x = 50000.01;
        check(build_gpu_frame(display, visual).texts.empty(), "GPU ESP excludes beyond 500m without rounding");
        display.entities[0].position.x = -1000;
        check(build_gpu_frame(display, visual).lines.empty(), "GPU ESP rejects behind camera");
        display.entities[0] = visible;
        display.entities[0].self = true;
        check(build_gpu_frame(display, visual).texts.empty(), "GPU ESP excludes self");
        display.entities[0] = visible;
        display.entities[0].team = 0;
        visual.show_allies = false;
        check(build_gpu_frame(display, visual).texts.empty(), "Aeris show allies filter wired");
        display.entities[0] = visible;
        display.sampled -= std::chrono::seconds(1);
        check(!build_gpu_frame(display, visual).valid, "GPU renderer rejects stale snapshots");
        display.sampled = display.camera_at = Clock::now();
        display.entities[0] = visible;
        visual.show_fov = true;
        visual.show_allies = true;
        display.gameplay = false;
        auto lobby = build_gpu_frame(display, visual);
        check(!lobby.valid && lobby.fov_radius == 0 && lobby.lines.empty() && lobby.texts.empty(),
              "main menu with real camera cannot draw FOV or ESP");
        display.gameplay = true;
        display.entities[1].alive = false;
        check(!build_gpu_frame(display, visual).valid, "no living owned character blocks session admission");
        display.entities[1].alive = true;
        display.entities[0].team = -1;
        visual.show_allies = false;
        check(build_gpu_frame(display, visual).lines.empty(), "unknown team cannot bypass hide-allies as cyan actor");
        display.entities[0] = visible;
        auto colored = build_gpu_frame(display, visual);
        check(colored.texts.size() == 1 && colored.texts[0].color.r == .92f && colored.texts[0].color.g == .96f &&
                  colored.texts[0].color.b == .98f,
              "distance uses original fixed white Aeris label even with RGB box");
        visible.player_name = "Игрок Ω";
        display.entities[0] = visible;
        auto named = build_gpu_frame(display, visual);
        check(named.texts.size() == 2 && named.texts[0].text == L"Игрок Ω" && named.texts[0].above &&
                  named.texts[0].centered && named.texts[0].outlined && named.texts[0].font_size == 14 &&
                  named.texts[0].color.r == named.texts[1].color.r && named.texts[0].color.g == named.texts[1].color.g &&
                  named.texts[0].color.b == named.texts[1].color.b && named.texts[0].y < named.texts[1].y,
              "Unicode name above body uses the exact fixed white distance style");
        display.entities[0].drone_operator = true;
        auto pilot = build_gpu_frame(display, visual);
        check(pilot.texts.size() == 2 && pilot.texts[0].text == L"СЫН ШЛЮХИ" && pilot.texts[0].font_size == 22 &&
                  pilot.texts[1].text == L"500 m" && pilot.texts[1].font_size == 14,
              "operator replaces name with larger label while keeping distance unchanged");
        visual.distance = false;
        check(build_gpu_frame(display, visual).texts.size() == 1, "name visibility is independent of distance");
        visual.player_names = false;
        check(build_gpu_frame(display, visual).texts.empty(), "names toggle hides both normal and operator labels");
        visual.distance = true; visual.player_names = true;
        display.entities[0].drone_operator = false;
        display.entities[0].player_name = "line\nname\t";
        check(build_gpu_frame(display, visual).texts[0].text == L"line name ", "player text cannot introduce multiple overlay lines");
        display.entities[0].player_name = std::string("\xff");
        check(build_gpu_frame(display, visual).texts.size() == 1, "invalid UTF-8 omits only the name");
        display.entities[0] = visible;
        apply_aeris_change(loaded, {"esp", "player_names", false});
        loaded.save(path); loaded = Config::load(path, warning);
        check(!loaded.player_names && !aeris_settings(loaded)["esp"]["player_names"].get<bool>(),
              "name visibility persists and is wired to the canonical menu");
        auto ally = visible;
        ally.team = 0;
        ally.position = {40000, 500, 0};
        display.entities = {visible, ally, owner};
        visual.show_allies = true;
        auto together = build_gpu_frame(display, visual);
        check(together.lines.size() == 8, "enemy and ally both have real boxes");
        check(together.lines[0].color.r == together.lines[4].color.r &&
                  together.lines[0].color.g == together.lines[4].color.g &&
                  together.lines[0].color.b == together.lines[4].color.b,
              "enemy ally RGB share one exact frame phase");
        visual.show_allies = false;
        check(build_gpu_frame(display, visual).lines.size() == 4, "known ally excluded while enemy kept");
        check(build_gpu_frame(display, visual).texts.size() == 2, "hide allies hides ally names as well as geometry");
        visual.show_allies = true;
        check(build_gpu_frame(display, visual).texts.size() == 4, "show allies admits both player names");
        display.entities = {visible, owner};
        Camera measured{{}, {}, 80, 4. / 3., 10, false};
        measured.axis_constraint = 0;
        expect_near(projection_focal_pixels(measured, 1920, 1080), 720 / std::tan(40 * 3.141592653589793 / 180),
                    "maintainY uses source camera aspect, not window width");
        auto y16 = project(measured, {100, 0, 100}, 1920, 1080), y21 = project(measured, {100, 0, 100}, 2560, 1080);
        expect_near(y16->y, y21->y, "maintainY vertical scale survives viewport widening");
        measured.axis_constraint = 1;
        auto x16 = project(measured, {100, 100, 0}, 1920, 1080), x21 = project(measured, {100, 100, 0}, 2560, 1080);
        expect_near((x16->x - 960) / 1920, (x21->x - 1280) / 2560, "maintainX horizontal scale independent of height");
        measured.axis_constraint = 0;
        measured.legacy_y_fov = true;
        expect_near(projection_focal_pixels(measured, 1920, 1080), 540 / std::tan(40 * 3.141592653589793 / 180),
                    "legacy Y branch keeps supplied vertical FOV");
        measured.legacy_y_fov = false;
        measured.constrain = true;
        expect_near(projection_focal_pixels(measured, 1920, 1080), 720 / std::tan(40 * 3.141592653589793 / 180),
                    "constrained aspect uses the letterboxed viewport");
        Entity droneView; droneView.drone = droneView.alive = true; droneView.team = 1;
        droneView.id = {100, 9, 19}; droneView.position = {10000,0,0}; droneView.bounds_extent = {17,17,12};
        droneView.bounds_at = Clock::now(); display.sampled = display.camera_at = Clock::now();
        display.entities = {droneView, owner}; visual.box = visual.distance = false;
        check(build_gpu_frame(display, visual).lines.empty(), "drone ESP is off by default independently of player ESP");
        visual.esp_drones = true;
        auto droneFrame = build_gpu_frame(display, visual);
        check(droneFrame.lines.size() == 4 && droneFrame.texts.size() == 1 && droneFrame.texts[0].text == L"100 m",
              "drone switch draws frame and white distance without inventing a skeleton or player name");
        display.entities[0].bounds_at -= std::chrono::seconds(1);
        check(build_gpu_frame(display, visual).lines.empty(), "expired drone geometry is never rendered");
        display.entities[0] = droneView; display.entities[0].team = 0; visual.show_allies = false;
        check(build_gpu_frame(display, visual).texts.empty(), "hide allies applies to drone frame and distance");
        visual.show_allies = true;
        check(build_gpu_frame(display, visual).texts.size() == 1, "allied drone can be shown explicitly");
        apply_aeris_change(loaded, {"aim","drones",true});
        apply_aeris_change(loaded, {"esp","drones",true});
        loaded.save(path); loaded = Config::load(path,warning);
        check(loaded.silent_drones && loaded.esp_drones && !loaded.silent,
              "drone targeting/display preferences persist while master Silent still starts disarmed");
        // Pickups are display-only neutral geometry, separate from all targets.
        display.entities={owner};display.sampled=display.camera_at=Clock::now();
        display.drone_crates={DroneCrate{{200,10,20},{201,11,21},{10000,0,0},{50,45,35},3,Clock::now()}};
        visual.box=visual.skeleton=visual.distance=visual.show_allies=visual.esp_drones=false;
        visual.esp_drone_crates=false;
        check(build_gpu_frame(display,visual).lines.empty(),"drone crate switch starts disabled independently");
        visual.esp_drone_crates=true;
        auto crates=build_gpu_frame(display,visual);
        check(crates.lines.size()==4&&crates.texts.empty(),"neutral crate draws genuine bounds independently of player/drone/team switches");
        check(crates.lines[0].color.r>crates.lines[0].color.b&&!crates.lines[0].pose_dependent,
              "crate uses neutral gold and never a human pose");
        check(!select_target(display,aim,{}, {1,0,0},Clock::now()),"display-only crate never becomes an aim target");
        auto moving_player = visible;
        moving_player.position = {10000, 100, 0};
        display.entities = {moving_player, droneView, owner};
        display.sampled = display.camera_at = display.entities[1].bounds_at = display.drone_crates[0].bounds_at = Clock::now();
        auto all_visual = visual;
        all_visual.box = all_visual.esp_drones = true;
        const auto straight = build_gpu_frame(display, all_visual);
        CameraSample turned{display.camera, Clock::now()};
        turned.camera.rotation.y = 10;
        const auto rotated = build_gpu_frame(display, all_visual, turned);
        check(rotated.lines.size() == 12 && straight.lines.size() == 12 &&
                  rotated.lines[0].x1 < straight.lines[0].x1 &&
                  rotated.lines[4].x1 < straight.lines[4].x1 &&
                  rotated.lines[8].x1 < straight.lines[8].x1 && rotated.camera_at == turned.at,
              "player, drone and crate boxes all use the same late camera sample");
        display.entities[0].position.y += 100;
        display.entities[1].position.y += 100;
        const auto moved = build_gpu_frame(display, all_visual, turned);
        check(moved.lines.size() == 12 && moved.lines[0].x1 > rotated.lines[0].x1 &&
                  moved.lines[4].x1 > rotated.lines[4].x1 && moved.lines[8].x1 == rotated.lines[8].x1,
              "moving entities use their new world positions on the next frame");
        turned.at -= std::chrono::seconds(1);
        check(!build_gpu_frame(display, all_visual, turned).valid, "stale late camera cannot render any category");
        display.entities = {owner};
        visual.box_style="corner";check(build_gpu_frame(display,visual).lines.size()==8,"crate uses selected corner box style");
        visual.distance=true;check(build_gpu_frame(display,visual).texts.size()==1,"crate distance obeys existing distance switch");
        display.drone_crates[0].bounds_at-=std::chrono::seconds(1);
        check(build_gpu_frame(display,visual).lines.empty(),"stale crate bounds cannot be rendered");
        display.drone_crates[0].bounds_at=Clock::now();display.drone_crates[0].count=0;
        check(build_gpu_frame(display,visual).lines.empty(),"empty crate omitted");
        display.drone_crates[0].count=1;display.drone_crates[0].position.x=-1000;
        check(build_gpu_frame(display,visual).lines.empty(),"crate behind camera omitted");
        display.drone_crates[0].position.x=100000;
        check(build_gpu_frame(display,visual).lines.empty(),"crate obeys ESP distance limit");
        apply_aeris_change(loaded,{"esp","drone_crates",true});loaded.save(path);loaded=Config::load(path,warning);
        check(loaded.esp_drone_crates&&aeris_settings(loaded)["esp"]["drone_crates"]==true&&!loaded.silent,
              "crate switch persists independently of all effect switches");

        using namespace std::chrono_literals;
        const auto display_time = Clock::now();
        auto past = std::make_shared<Snapshot>(display);
        past->sampled = past->camera_at = display_time - 60ms;
        past->camera.engine_time = 1;
        past->camera.rotation.y = 179;
        past->drone_crates[0].bounds_at = past->sampled;
        past->drone_crates[0].position = {-10000, 0, 0};
        auto actor = visible;
        actor.id = {500, 31, 17};
        actor.position = {-10000, 0, 0};
        actor.player_name.clear();
        past->entities.push_back(actor);
        auto following = std::make_shared<Snapshot>(*past);
        following->sampled = following->camera_at = display_time - 40ms;
        following->camera.engine_time = 2;
        following->camera.rotation.y = -179;
        following->camera.position = {0, 200, 0};
        EspFrameHistory alignment;
        alignment.update(past, {past->camera, past->camera_at});
        check(!alignment.select(display_time - 15ms), "new session waits until it has the displayed time");
        alignment.update(following, {following->camera, following->camera_at});
        const auto aligned = alignment.select(display_time);
        check(aligned && aligned->scene == past && aligned->at == display_time - 50ms,
              "camera and objects use the same display timeline");
        expect_near(aligned->camera.rotation.y, 180, "aligned yaw blends across the wrap on the short arc");
        expect_near(aligned->camera.position.y, 100, "aligned camera follows translation");
        auto live = *following;
        live.sampled = live.camera_at = display_time;
        live.drone_crates[0].position.y = 2000;
        live.entities.back().alive = false;
        auto synchronized = build_gpu_frame(live, visual, {live.camera, live.camera_at}, nullptr, &*aligned);
        check(synchronized.valid && synchronized.lines.size() == 8 && synchronized.texts.size() == 1 &&
                  synchronized.display_sample_at == aligned->at && synchronized.camera_at == live.camera_at,
              "draws the aligned crate with live camera and session validation still enforced");
        check(std::abs(synchronized.texts[0].x - 323.2f) < .02f,
              "uses displayed crate position rather than its future live position");
        live.drone_crates.clear();
        check(build_gpu_frame(live, visual, {live.camera, live.camera_at}, nullptr, &*aligned).lines.empty(),
              "a crate removed from the live snapshot is omitted immediately");
        live.entities.back().alive = true;
        live.entities.back().position.y = 2000;
        auto actor_visual = visual;
        actor_visual.box = true;
        const auto synchronized_actor = build_gpu_frame(live, actor_visual, {live.camera, live.camera_at}, nullptr, &*aligned);
        check(synchronized_actor.lines.size() == 8 && synchronized_actor.texts.size() == 1 &&
                  std::abs(synchronized_actor.texts[0].x - 323.2f) < .02f,
              "a moving actor uses position and camera from the displayed time");
        live.entities.back().alive = false;
        check(build_gpu_frame(live, actor_visual, {live.camera, live.camera_at}, nullptr, &*aligned).lines.empty(),
              "display history does not keep the box of a dead actor");
        live.entities.back().alive = true;
        live.entities.back().esp_eligible = false;
        const auto detached = build_gpu_frame(live, actor_visual, {live.camera, live.camera_at}, nullptr, &*aligned);
        check(detached.lines.empty() && detached.texts.empty(),
              "a detached or hidden body cannot keep its historical box or nickname");
        auto later_session = std::make_shared<Snapshot>(live);
        ++later_session->game_state;
        alignment.update(later_session, {later_session->camera, later_session->camera_at});
        check(!alignment.select(display_time), "match change invalidates display history");

        EspFrameHistory sparse_alignment;
        auto sparse_left = std::make_shared<Snapshot>(*past);
        sparse_left->sampled = sparse_left->camera_at = display_time - 82ms;
        auto sparse_right = std::make_shared<Snapshot>(*following);
        sparse_right->sampled = sparse_right->camera_at = display_time - 35ms;
        sparse_right->drone_crates[0].bounds_at = sparse_right->sampled;
        sparse_alignment.update(sparse_left, {sparse_left->camera, sparse_left->camera_at});
        check(!sparse_alignment.select(display_time), "history rejects a frame beyond the sample gap");
        sparse_alignment.update(sparse_right, {sparse_right->camera, sparse_right->camera_at});
        const auto recovered = sparse_alignment.select(display_time);
        check(recovered && recovered->scene == sparse_right && recovered->camera.rotation.y == -179 &&
                  recovered->at == display_time - 50ms,
              "a gap before the display time uses the next camera and scene within the same bound");
        live.drone_crates = sparse_right->drone_crates;
        check(build_gpu_frame(live, visual, {live.camera, live.camera_at}, nullptr, &*recovered).lines.size() == 8,
              "an in-range following scene preserves the overlay including geometry timestamped after the target");
        check(!sparse_alignment.select(display_time + 41ms), "a history gap never retains expired samples");
        EspFrameHistory skipped_pose_history;
        auto prior_pose = std::make_shared<Snapshot>(*past);
        prior_pose->sampled = prior_pose->camera_at = display_time - 67ms;
        auto no_pose = std::make_shared<Snapshot>(*past);
        no_pose->sampled = no_pose->camera_at = display_time - 57ms;
        no_pose->camera.engine_time = 2;
        skipped_pose_history.update(prior_pose, {prior_pose->camera, prior_pose->camera_at});
        skipped_pose_history.update(no_pose, {no_pose->camera, no_pose->camera_at});
        const auto after_skipped = skipped_pose_history.select(display_time);
        check(after_skipped && after_skipped->scene == no_pose && after_skipped->pose_candidates.size() == 1 &&
                  after_skipped->pose_candidates.front() == prior_pose,
              "a sample skipped by rendering is still available to recover a recent pose");

        auto lift_start = std::make_shared<Snapshot>(*past);
        lift_start->camera.rotation = {0, 180, 0};
        auto lift_end = std::make_shared<Snapshot>(*lift_start);
        lift_end->sampled = lift_end->camera_at = display_time - 40ms;
        lift_end->camera.engine_time = 2;
        lift_end->camera.position = {0, 80, 120};
        lift_end->entities.back().position = lift_end->entities.back().position + lift_end->camera.position;
        EspFrameHistory lift_history;
        lift_history.update(lift_start, {lift_start->camera, lift_start->camera_at});
        lift_history.update(lift_end, {lift_end->camera, lift_end->camera_at});
        auto lift_live = *lift_end;
        lift_live.sampled = lift_live.camera_at = display_time;
        lift_live.drone_crates.clear();
        const auto at_start = lift_history.select(display_time - 10ms);
        const auto mid_lift = lift_history.select(display_time);
        check(at_start && mid_lift && mid_lift->following_scene == lift_end, "moving frame has adjacent geometry");
        const auto starting_frame = build_gpu_frame(lift_live, actor_visual, {lift_live.camera, lift_live.camera_at},
                                                     nullptr, &*at_start);
        const auto middle_frame = build_gpu_frame(lift_live, actor_visual, {lift_live.camera, lift_live.camera_at},
                                                   nullptr, &*mid_lift);
        check(starting_frame.lines.size() == 8 && middle_frame.lines.size() == 8 &&
                  std::abs(starting_frame.lines[0].x1 - middle_frame.lines[0].x1) < .01f &&
                  std::abs(starting_frame.lines[0].y1 - middle_frame.lines[0].y1) < .01f,
              "identical camera and actor translation keeps the box stable during horizontal and vertical movement");
        DestroyWindow(fixture);
        std::filesystem::remove(path);
        std::cout << checks << " checks passed\n";
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << "FAILED after " << checks << ": " << e.what() << '\n';
        return 1;
    }
}
