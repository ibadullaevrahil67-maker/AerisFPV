#include "core.h"
#include <algorithm>
#include <bcrypt.h>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
extern "C" int echo_runtime_project_points(const double *, const double *, unsigned, double *);
namespace fpv
{
constexpr double pi = 3.14159265358979323846;
double length(Vec a)
{
    return std::hypot(a.x, a.y, a.z);
}
bool finite(Vec a)
{
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}
double dot(Vec a, Vec b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec normalized(Vec a)
{
    auto n = length(a);
    return finite(a) && n > 1e-9 ? a * (1 / n) : Vec{};
}
Vec input_vector(double yaw, int f, int r, int z)
{
    auto a = yaw * pi / 180;
    return normalized({std::cos(a) * f - std::sin(a) * r, std::sin(a) * f + std::cos(a) * r, double(z)});
}
bool valid(const Transform &t)
{
    double n{};
    for (double q : t.q)
    {
        if (!std::isfinite(q))
            return false;
        n += q * q;
    }
    return n > .98 && n < 1.02 && finite(t.translation) && finite(t.scale) && t.scale.x > 0 && t.scale.y > 0 &&
           t.scale.z > 0 && t.scale.x < 100 && t.scale.y < 100 && t.scale.z < 100;
}
Vec transform_point(const Transform &t, Vec p)
{
    p = {p.x * t.scale.x, p.y * t.scale.y, p.z * t.scale.z};
    Vec q{t.q[0], t.q[1], t.q[2]};
    auto cross = [](Vec a, Vec b) { return Vec{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
    Vec u = cross(q, p) * 2;
    return p + u * t.q[3] + cross(q, u) + t.translation;
}
std::array<Vec, 3> axes(Vec r)
{
    auto p = r.x * pi / 180, y = r.y * pi / 180, z = r.z * pi / 180;
    auto sp = sin(p), cp = cos(p), sy = sin(y), cy = cos(y), sr = sin(z), cr = cos(z);
    return {Vec{cp * cy, cp * sy, sp}, Vec{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp},
            Vec{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp}};
}
double projection_focal_pixels(const Camera &c, int w, int h)
{
    if (w <= 0 || h <= 0 || !std::isfinite(c.fov) || c.fov <= 1 || c.fov >= 179)
        return 0;
    double vw = w, vh = h;
    const double tanHalf = std::tan(c.fov * pi / 360);
    if (c.constrain && std::isfinite(c.aspect) && c.aspect > 0)
    {
        if (vw / vh > c.aspect)
            vw = vh * c.aspect;
        else
            vh = vw / c.aspect;
        return vw / (2 * tanHalf);
    }
    const bool maintainX = c.axis_constraint == 1 || (c.axis_constraint == 2 && w > h);
    if (maintainX)
        return w / (2 * tanHalf);
    // Matches current EXE CalculateProjectionMatrixGivenViewRectangle: maintain
    // Y converts the supplied horizontal FOV using the view's original aspect.
    if (!c.legacy_y_fov && c.aspect > 0 && std::isfinite(c.aspect))
        return h * c.aspect / (2 * tanHalf);
    return h / (2 * tanHalf);
}
Projection::Projection(const Camera &c, int w, int h)
{
    if (!finite(c.position) || !finite(c.rotation))
        return;
    focal_ = projection_focal_pixels(c, w, h);
    if (!(focal_ > 0))
        return;
    const auto [forward, right, up] = axes(c.rotation);
    // Use the actual Aeris projection implementation with the measured UE basis.
    // Letterboxing is represented by different horizontal/vertical tangents.
    view_ = {c.position.x, c.position.y, c.position.z, right.x, right.y, right.z,
             up.x, up.y, up.z, forward.x, forward.y, forward.z,
             w * .5, h * .5, w / (2 * focal_), h / (2 * focal_)};
    near_cm_ = std::max(.01, c.near_cm);
    offset_x_ = c.offset_x * w * .5;
    offset_y_ = c.offset_y * h * .5;
}
std::optional<Screen> Projection::project(Vec p) const
{
    if (!(focal_ > 0) || !finite(p))
        return {};
    const double point[3] = {p.x, p.y, p.z};
    double result[5]{};
    if (!echo_runtime_project_points(view_.data(), point, 1, result) || result[4] != 1 || result[2] <= near_cm_)
        return {};
    Screen s{result[0] - offset_x_, result[1] + offset_y_, result[2]};
    if (!std::isfinite(s.x) || !std::isfinite(s.y) || std::abs(s.x) > 1e7 || std::abs(s.y) > 1e7)
        return {};
    return s;
}
std::optional<Screen> project(const Camera &c, Vec p, int w, int h)
{
    return Projection(c, w, h).project(p);
}
bool clip_segment(Screen &a, Screen &b, int w, int h)
{
    double t0 = 0, t1 = 1, dx = b.x - a.x, dy = b.y - a.y;
    auto edge = [&](double p, double q) {
        if (p == 0)
            return q >= 0;
        double r = q / p;
        if (p < 0)
        {
            if (r > t1)
                return false;
            t0 = std::max(t0, r);
        }
        else
        {
            if (r < t0)
                return false;
            t1 = std::min(t1, r);
        }
        return true;
    };
    if (!edge(-dx, a.x) || !edge(dx, w - a.x) || !edge(-dy, a.y) || !edge(dy, h - a.y))
        return false;
    auto orig = a;
    a.x = orig.x + t0 * dx;
    a.y = orig.y + t0 * dy;
    b.x = orig.x + t1 * dx;
    b.y = orig.y + t1 * dy;
    return true;
}
double distance_m(Vec a, Vec b)
{
    return length(a - b) / 100.;
}
bool in_distance(Vec a, Vec b, double limit)
{
    return finite(a) && finite(b) && std::isfinite(limit) && distance_m(a, b) <= std::clamp(limit, 1., 500.);
}
double angle_degrees(Vec a, Vec b)
{
    if (!finite(a) || !finite(b) || length(a) < 1e-9 || length(b) < 1e-9)
        return 180;
    return std::acos(std::clamp(dot(normalized(a), normalized(b)), -1., 1.)) * 180 / pi;
}
static double bounded(double v, double lo, double hi, double fallback)
{
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}
// Invariant Windows case mapping handles Cyrillic names as well as Latin.
static std::wstring ally_key(const std::string &name)
{
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),int(name.size()),nullptr,0);
    if(n<=0||n>128)return {};
    std::wstring w(n,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),int(name.size()),w.data(),n);
    auto first=w.find_first_not_of(L" \t\r\n"),last=w.find_last_not_of(L" \t\r\n");
    if(first==std::wstring::npos)return {};
    w=w.substr(first,last-first+1);
    if(std::any_of(w.begin(),w.end(),[](wchar_t c){return c<32;}))return {};
    std::wstring lower(w.size(),0);
    if(!LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_LOWERCASE,w.data(),int(w.size()),lower.data(),int(lower.size()),nullptr,nullptr,0))return {};
    return lower;
}
bool Config::drone_ally(const std::string &name) const
{
    const auto key=ally_key(name);if(key.empty())return false;
    return std::any_of(drone_allies.begin(),drone_allies.end(),[&](const auto &a){return ally_key(a)==key;});
}
void Config::validate()
{
    esp_distance = bounded(esp_distance, 1, 500, 500);
    aim_distance = bounded(aim_distance, 1, 500, 500);
    fov = bounded(fov, 1, 90, 10);
    fly_speed = bounded(fly_speed, 1, 20, 5);
    drone_speed = bounded(drone_speed, 5, 200, 200);
    std::vector<std::string> allies;
    for(const auto &a:drone_allies){
        if(allies.size()>=128)break;
        const auto k=ally_key(a);
        if(!k.empty()&&std::none_of(allies.begin(),allies.end(),[&](const auto &b){return ally_key(b)==k;}))allies.push_back(a);
    }
    drone_allies=std::move(allies);
    multiplier = bounded(multiplier, 1, 3, 1.5);
    if (bone != "head" && bone != "chest")
        bone = "head";
    if (priority != "crosshair" && priority != "distance" && priority != "health")
        priority = "crosshair";
    if (box_style != "clean" && box_style != "corner")
        box_style = "clean";
    const auto appearanceDefaults = default_appearance(), visualDefaults = default_visuals();
    if (!appearance.is_object())
        appearance = appearanceDefaults;
    appearance.erase("hide_from_recording");
    for (auto it = appearanceDefaults.begin(); it != appearanceDefaults.end(); ++it)
    {
        auto found = appearance.find(it.key());
        if (found == appearance.end() || (found->type() != it->type() && !(found->is_number() && it->is_number())))
            appearance[it.key()] = it.value();
    }
    if (!visuals.is_object())
        visuals = visualDefaults;
    for (auto it = visualDefaults.begin(); it != visualDefaults.end(); ++it)
    {
        auto found = visuals.find(it.key());
        if (found == visuals.end() || (found->type() != it->type() && !(found->is_number() && it->is_number())))
            visuals[it.key()] = it.value();
    }
    for (auto it = visualDefaults.begin(); it != visualDefaults.end(); ++it)
        if (it.key().ends_with("_color"))
            visuals[it.key()] =
                static_cast<uint32_t>(bounded(visuals[it.key()].get<double>(), 0, 16777215, it.value().get<double>()));
    const auto theme = appearance["theme"].get<std::string>();
    if (theme != "crimson_glass" && theme != "monochrome" && theme != "emerald" && theme != "violet")
        appearance["theme"] = appearanceDefaults["theme"];
    if (appearance["language"] != "en" && appearance["language"] != "ru")
        appearance["language"] = "ru";
    appearance["ui_scale"] = bounded(appearance["ui_scale"].get<double>(), .9, 1.4, 1.4);
    appearance["glass_strength"] = bounded(appearance["glass_strength"].get<double>(), 0, 1, 1);
    if (appearance["animations"] != "full" && appearance["animations"] != "off")
        appearance["animations"] = "full";
    int *keys[] = {&menu_key, &fly_key, &speed_key, &aim_key};
    int defaults[] = {VK_INSERT, VK_F6, VK_F7, VK_F8};
    std::vector<int> used;
    for (size_t i = 0; i < 4; ++i)
    {
        if (*keys[i] < VK_F1 || *keys[i] > VK_F12)
        {
            if (i != 0 || *keys[i] != VK_INSERT)
                *keys[i] = defaults[i];
        }
        if (std::find(used.begin(), used.end(), *keys[i]) != used.end())
        {
            *keys[i] = defaults[i];
            while (std::find(used.begin(), used.end(), *keys[i]) != used.end())
                ++*keys[i];
        }
        used.push_back(*keys[i]);
    }
}
Json Config::json() const
{
    return {{"schema", 1},
            {"box", box},
            {"skeleton", skeleton},
            {"distance", distance},
            {"player_names", player_names},
            {"esp_drones", esp_drones},
            {"esp_drone_crates", esp_drone_crates},
            {"silent_drones", silent_drones},
            {"esp_distance_m", esp_distance},
            {"aim_distance_m", aim_distance},
            {"fov_full_degrees", fov},
            {"bone", bone},
            {"fly_speed_mps", fly_speed},
            {"drone_speed_mps", drone_speed},
            {"drone_allies", drone_allies},
            {"speed_multiplier", multiplier},
            {"appearance", appearance},
            {"visuals", visuals},
            {"show_allies", show_allies},
            {"show_fov", show_fov},
            {"through_obstacles", through_obstacles},
            {"god", god},
            {"infinite_ammo", infinite_ammo},
            {"priority", priority},
            {"box_style", box_style},
            {"keys", {{"menu", menu_key}, {"fly", fly_key}, {"speed", speed_key}, {"aim", aim_key}}}};
}
Config Config::load(const std::filesystem::path &p, std::string &warning)
{
    Config c;
    warning.clear();
    try
    {
        if (!std::filesystem::exists(p))
        {
            warning = "config_missing_defaults";
            return c;
        }
        if (std::filesystem::file_size(p) > 65536)
            throw std::runtime_error("config_too_large");
        std::ifstream f(p);
        Json j;
        f >> j;
        if (j.value("schema", 0) != 1)
            throw std::runtime_error("config_schema");
        c.box = j.value("box", true);
        c.skeleton = j.value("skeleton", true);
        c.distance = j.value("distance", true);
        c.player_names = j.value("player_names", true);
        c.esp_drones = j.value("esp_drones", false);
        c.esp_drone_crates = j.value("esp_drone_crates", false);
        c.silent_drones = j.value("silent_drones", false);
        c.esp_distance = j.value("esp_distance_m", 500.);
        c.aim_distance = j.value("aim_distance_m", 500.);
        c.fov = j.value("fov_full_degrees", 10.);
        c.bone = j.value("bone", std::string("head"));
        c.fly_speed = j.value("fly_speed_mps", 5.);
        c.drone_speed = j.value("drone_speed_mps", 200.);
        c.drone_allies = j.value("drone_allies", std::vector<std::string>{});
        c.multiplier = j.value("speed_multiplier", 1.5);
        c.appearance = j.value("appearance", default_appearance());
        c.visuals = j.value("visuals", default_visuals());
        c.show_fov = j.value("show_fov", true);
        c.show_allies = j.value("show_allies", true);
        c.priority = j.value("priority", std::string("crosshair"));
        c.box_style = j.value("box_style", std::string("clean"));
        if (j.contains("keys"))
        {
            auto k = j["keys"];
            c.menu_key = k.value("menu", VK_INSERT);
            c.fly_key = k.value("fly", VK_F6);
            c.speed_key = k.value("speed", VK_F7);
            c.aim_key = k.value("aim", VK_F8);
        }
        c.validate();
    }
    catch (const std::exception &e)
    {
        warning = e.what();
        c = Config{};
    }
    c.silent = c.through_obstacles = c.fly = c.speed = c.god = c.infinite_ammo = false;
    return c;
}
void Config::save(const std::filesystem::path &p) const
{
    std::filesystem::create_directories(p.parent_path());
    auto tmp = p;
    tmp += L".tmp";
    Config c = *this;
    c.validate();
    {
        std::ofstream f(tmp);
        f << c.json().dump(2);
        if (!f)
            throw std::runtime_error("config_write");
    }
    if (!MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("config_replace");
}
bool fresh(Time t, Time now, std::chrono::milliseconds age)
{
    return t != Time{} && now >= t && now - t <= age;
}
bool gameplay_session_active(const Snapshot &s, Time now)
{
    if (!s.valid || !s.gameplay || !s.pid || !s.generation || !s.world || !s.pc || !s.local || !s.game_state ||
        !fresh(s.sampled, now, std::chrono::milliseconds(50)))
        return false;
    return std::any_of(s.entities.begin(), s.entities.end(),
                       [&](const Entity &e) { return e.self && e.alive && e.id.address != 0; });
}
bool compatible_context(const Snapshot &a, const Snapshot &b)
{
    return a.valid && b.valid && a.pid == b.pid && a.generation == b.generation && a.world == b.world && a.pc == b.pc &&
           a.local == b.local;
}
ContextPolicy::Changes ContextPolicy::update(const Snapshot &s, Config &c)
{
    Changes changes;
    changes.control = generation_ != s.generation;
    if (pid_ != s.pid)
    {
        changes.process = changes.session = true;
        pid_ = s.pid;
        world_ = pc_ = game_state_ = 0;
    }
    auto bind = [&](uintptr_t value, uintptr_t &previous) {
        if (value && value != previous)
        {
            changes.session = true;
            previous = value;
        }
    };
    bind(s.world, world_);
    bind(s.pc, pc_);
    bind(s.game_state, game_state_);
    // Retain the user's choices through possession, respawn and match travel.
    // Bridge retires the old generation and qualifies the new living owner before use.
    // A different/exited game process still requires an explicit new enable.
    if (pid_ == 0 || changes.process)
        c.silent = c.through_obstacles = c.fly = c.speed = c.god = c.infinite_ammo = false;
    generation_ = s.generation;
    return changes;
}
std::optional<Selection> select_target(const Snapshot &s, const Config &raw, Vec origin, Vec dir, Time now)
{
    Config c = raw;
    c.validate();
    if (!s.valid || !fresh(s.sampled, now) || !fresh(s.camera_at, now) || s.local_team < 0)
        return {};
    std::optional<Selection> best;
    for (size_t i = 0; i < s.entities.size(); ++i)
    {
        auto &e = s.entities[i];
        int b = e.drone ? -1 : c.bone == "head" ? e.head : e.chest;
        if (e.self || !e.alive || e.team < 0 || e.team == s.local_team) continue;
        if (e.drone ? (!c.silent_drones || !fresh(e.bounds_at, now))
                    : (!e.pose_valid || !fresh(e.pose_at, now) || b < 0 || size_t(b) >= e.bones.size())) continue;
        auto p = e.drone ? e.position : e.bones[b];
        if (!in_distance(origin, p, c.aim_distance))
            continue;
        double angle = angle_degrees(dir, p - origin);
        if (angle > c.fov * .5)
            continue;
        Selection q{i, b, angle, distance_m(origin, p)};
        auto score = [&](const Selection &v) {
            if (c.priority == "distance")
                return v.distance;
            if (c.priority == "health")
            {
                double value = s.entities[v.entity].health_fraction;
                return value >= 0 && value <= 1 ? value : 2.;
            }
            return v.angle;
        };
        if (!best || score(q) < score(*best) ||
            (score(q) == score(*best) &&
             (q.angle < best->angle || (q.angle == best->angle && (q.distance < best->distance ||
                                                                   (q.distance == best->distance &&
                                                                    e.id.index < s.entities[best->entity].id.index))))))
            best = q;
    }
    return best;
}
Json diagnostic(const Snapshot &s)
{
    std::map<uintptr_t,unsigned> states;
    for (const auto &e : s.entities) if (!e.drone && e.alive && e.player_state) ++states[e.player_state];
    const auto duplicated = std::count_if(states.begin(),states.end(),[](const auto &v){return v.second>1;});
    return {{"build", FPV_BUILD},
            {"game_build_id", "23452483"},
            {"state", s.state},
            {"reason", s.reason},
            {"pid", s.pid},
            {"connection", s.connection},
            {"generation", s.generation},
            {"objects", s.object_count},
            {"characters_before_filter", s.candidate_count},
            {"characters", s.entities.size()},
            {"duplicate_soldier_states", duplicated},
            {"named_characters", std::count_if(s.entities.begin(), s.entities.end(), [](const auto &e) { return !e.player_name.empty(); })},
            {"drones", std::count_if(s.entities.begin(), s.entities.end(), [](const auto &e) { return e.drone; })},
            {"drone_crates", s.drone_crates.size()},
            {"drone_operators", std::count_if(s.entities.begin(), s.entities.end(), [](const auto &e) { return e.drone_operator; })},
            {"objectives", s.objectives.size()},
            {"qualified_function_count", s.functions.size()},
            {"rejected", s.rejected},
            {"camera_fov", s.camera.fov},
            {"projection_axis", s.camera.axis_constraint},
            {"projection_aspect", s.camera.aspect},
            {"gameplay", s.gameplay},
            {"gameplay_reason", s.gameplay_reason},
            {"local_team", s.local_team},
            {"local_role", s.local_role},
            {"server_authority", s.server_authority},
            {"movement_mode", s.movement_mode},
            {"drone_control", s.drone_control},
            {"position_speed_mps", s.speed_mps},
            {"velocity_mps", s.velocity_mps},
            {"measurement_seconds", s.measurement_seconds},
            {"correction_suspected", s.correction_suspected},
            {"acquisition_ms", s.acquisition_ms}};
}
Json filter_diagnostic(const Snapshot &s, const Config &c)
{
    int self = 0, outside = 0, inside = 0, poses = 0, unknown = 0, projected = 0;
    double farthest = 0;
    RECT viewport{};
    GetClientRect(s.window, &viewport);
    for (const auto &e : s.entities)
    {
        if (e.self)
        {
            ++self;
            continue;
        }
        if (!in_distance(s.camera.position, e.position, c.esp_distance))
        {
            ++outside;
            continue;
        }
        ++inside;
        farthest = std::max(farthest, distance_m(s.camera.position, e.position));
        if (e.pose_valid && fresh(e.pose_at, Clock::now()))
            ++poses;
        if (e.team < 0)
            ++unknown;
        if (project(s.camera, e.position, viewport.right, viewport.bottom))
            ++projected;
    }
    auto target = select_target(s, c, s.camera.position, axes(s.camera.rotation)[0], Clock::now());
    return {{"esp_range_m", c.esp_distance},
            {"aim_range_m", c.aim_distance},
            {"self_excluded", self},
            {"distance_excluded", outside},
            {"in_range", inside},
            {"valid_skeletons", poses},
            {"unknown_team", unknown},
            {"projectable_roots", projected},
            {"farthest_available_m", farthest},
            {"candidate_preview", target ? Json(s.entities[target->entity].id.index) : Json(nullptr)},
            {"preview_origin", "camera_not_shot_event"},
            {"viewport", {viewport.right, viewport.bottom}},
            {"requested", {{"silent", c.silent}, {"fly", c.fly}, {"speed", c.speed}, {"god", c.god}, {"infinite_ammo", c.infinite_ammo}}}};
}
std::string sha256(const std::filesystem::path &p)
{
    BCRYPT_ALG_HANDLE a{};
    BCRYPT_HASH_HANDLE h{};
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("sha_provider");
    if (BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) < 0)
    {
        BCryptCloseAlgorithmProvider(a, 0);
        throw std::runtime_error("sha_create");
    }
    std::ifstream f(p, std::ios::binary);
    std::array<char, 65536> b{};
    while (f)
    {
        f.read(b.data(), b.size());
        if (f.gcount() && BCryptHashData(h, reinterpret_cast<PUCHAR>(b.data()), ULONG(f.gcount()), 0) < 0)
        {
            BCryptDestroyHash(h);
            BCryptCloseAlgorithmProvider(a, 0);
            throw std::runtime_error("sha_data");
        }
    }
    std::array<unsigned char, 32> d{};
    auto st = BCryptFinishHash(h, d.data(), 32, 0);
    BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(a, 0);
    if (st < 0 || !f.eof())
        throw std::runtime_error("sha_file");
    std::ostringstream out;
    for (auto x : d)
        out << std::hex << std::setw(2) << std::setfill('0') << unsigned(x);
    return out.str();
}
Log::Log(std::filesystem::path p) : path_(std::move(p))
{
    std::filesystem::create_directories(path_.parent_path());
}
void Log::write(std::string e, Json data)
{
    std::lock_guard lock(mutex_);
    try
    {
        if (std::filesystem::exists(path_) && std::filesystem::file_size(path_) > 2 * 1024 * 1024)
        {
            auto old = path_;
            old += L".1";
            std::error_code ec;
            std::filesystem::remove(old, ec);
            std::filesystem::rename(path_, old);
        }
        SYSTEMTIME t{};
        GetSystemTime(&t);
        char ts[64];
        sprintf_s(ts, "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                  t.wMilliseconds);
        std::ofstream f(path_, std::ios::app);
        f << Json{{"utc", ts}, {"build", FPV_BUILD}, {"application_pid", GetCurrentProcessId()}, {"event", e}, {"data", data}}.dump() << '\n';
    }
    catch (...)
    {
    }
}
std::filesystem::path default_root()
{
    wchar_t buf[32768]{};
    const auto length=GetEnvironmentVariableW(L"LOCALAPPDATA",buf,32768);
    if(!length||length>=32768||!std::filesystem::path(buf).is_absolute())
        throw std::runtime_error("LOCALAPPDATA unavailable; specify an absolute --root directory");
    return std::filesystem::path(buf) / L"AerisFPV";
}
} // namespace fpv
