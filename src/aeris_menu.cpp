#include "aeris_menu.h"
#include "../aeris/native/src/resources.h"
#include "embedded.h"
#include <stdexcept>
namespace fpv
{
Json default_appearance()
{
    static const Json value = Json::parse(embedded_visuals)["appearance"];
    return value;
}
Json default_visuals()
{
    static const Json value = Json::parse(embedded_visuals)["esp"];
    return value;
}
Json aeris_settings(const Config &c)
{
    Json esp = c.visuals;
    esp["box"] = c.box;
    esp["skeleton"] = c.skeleton;
    esp["distance_label"] = c.distance;
    esp["player_names"] = c.player_names;
    esp["drones"] = c.esp_drones;
    esp["drone_crates"] = c.esp_drone_crates;
    esp["show_allies"] = c.show_allies;
    esp["max_distance_m"] = c.esp_distance;
    esp["box_style"] = c.box_style;
    return {
        {"appearance", c.appearance},
        {"esp", esp},
        {"aim",
         {{"silent_enabled", c.silent},
          {"drones", c.silent_drones},
          {"through_obstacles", c.through_obstacles},
          {"show_fov", c.show_fov},
          {"aim_point", c.bone},
          {"target_priority", c.priority},
          {"max_distance_m", c.aim_distance},
          {"fov_degrees", c.fov}}},
        {"movement", {{"fly", c.fly}, {"fly_speed", c.fly_speed}, {"speed", c.speed}, {"multiplier", c.multiplier}}},
        {"survival", {{"god", c.god}, {"infinite_ammo", c.infinite_ammo}}},
        {"drone",{{"players",Json::array()},{"selected",""},{"status",""},{"ready",false},{"speed_mps",c.drone_speed},{"allies",c.drone_allies}}},
        {"teleport",{{"players",Json::array()},{"points",Json::array()},{"selected",""},{"status",""}}},
        {"configs", {{"names",Json::array()}, {"busy",false}, {"message",""}}},
        {"keys", {{"menu", c.menu_key}, {"fly", c.fly_key}, {"speed", c.speed_key}, {"aim", c.aim_key}}}};
}
void apply_aeris_change(Config &c, const echo::MenuChange &change)
{
    if(change.section=="drone"&&change.key=="allies"){
        c.drone_allies=change.value.get<std::vector<std::string>>();c.validate();return;
    }
    auto data = aeris_settings(c);
    if (!data.contains(change.section) || !data[change.section].contains(change.key))
        throw std::runtime_error("unknown_menu_binding:" + change.section + "." + change.key);
    data[change.section][change.key] = change.value;
    c.appearance = data["appearance"];
    c.visuals = data["esp"];
    c.box = data["esp"]["box"];
    c.skeleton = data["esp"]["skeleton"];
    c.distance = data["esp"]["distance_label"];
    c.player_names = data["esp"]["player_names"];
    c.esp_drones = data["esp"]["drones"];
    c.esp_drone_crates = data["esp"]["drone_crates"];
    c.silent_drones = data["aim"]["drones"];
    c.show_allies = data["esp"]["show_allies"];
    c.esp_distance = data["esp"]["max_distance_m"];
    c.box_style = data["esp"]["box_style"];
    c.silent = data["aim"]["silent_enabled"];
    c.through_obstacles = data["aim"]["through_obstacles"];
    c.show_fov = data["aim"]["show_fov"];
    c.bone = data["aim"]["aim_point"];
    c.priority = data["aim"]["target_priority"];
    c.aim_distance = data["aim"]["max_distance_m"];
    c.fov = data["aim"]["fov_degrees"];
    c.fly = data["movement"]["fly"];
    c.fly_speed = data["movement"]["fly_speed"];
    c.drone_speed = data["drone"]["speed_mps"];
    c.speed = data["movement"]["speed"];
    c.multiplier = data["movement"]["multiplier"];
    c.god = data["survival"]["god"];
    c.infinite_ammo = data["survival"]["infinite_ammo"];
    c.menu_key = data["keys"]["menu"];
    c.fly_key = data["keys"]["fly"];
    c.speed_key = data["keys"]["speed"];
    c.aim_key = data["keys"]["aim"];
    c.validate();
}
} // namespace fpv
namespace echo
{
Json defaults()
{
    return fpv::aeris_settings(fpv::Config{});
}
Json schema()
{
    Json result;
    auto slider = [&](const char *key, double lo, double hi, double value, double step) {
        result[key] = {{"minimum", lo}, {"maximum", hi}, {"default", value}, {"kind", "float"}, {"step", step}};
    };
    slider("aim.max_distance_m", 1, 500, 500, 1);
    slider("esp.max_distance_m", 1, 500, 500, 1);
    slider("aim.fov_degrees", 1, 90, 10, .5);
    slider("appearance.glass_strength", 0, 1, 1, .01);
    slider("movement.fly_speed", 1, 20, 5, 1);
    slider("drone.speed_mps", 5, 200, 200, 1);
    slider("movement.multiplier", 1, 3, 2, 1);
    return result;
}
std::string resource(unsigned id)
{
    auto module = GetModuleHandleW(nullptr);
    auto r = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r)
        throw std::runtime_error("aeris_artwork_resource_missing:" + std::to_string(id));
    auto size = SizeofResource(module, r);
    auto h = LoadResource(module, r);
    auto data = LockResource(h);
    if (!data || !size)
        throw std::runtime_error("aeris_artwork_resource_load");
    return {static_cast<const char *>(data), size};
}
} // namespace echo
