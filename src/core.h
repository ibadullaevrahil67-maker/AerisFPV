#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>
#include <windows.h>
namespace fpv
{
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
struct Vec
{
    double x{}, y{}, z{};
    Vec operator+(Vec b) const
    {
        return {x + b.x, y + b.y, z + b.z};
    }
    Vec operator-(Vec b) const
    {
        return {x - b.x, y - b.y, z - b.z};
    }
    Vec operator*(double s) const
    {
        return {x * s, y * s, z * s};
    }
};
double length(Vec);
bool finite(Vec);
double dot(Vec, Vec);
Vec normalized(Vec);
Vec input_vector(double yaw, int forward, int right, int vertical);
struct Transform
{
    double q[4]{};
    Vec translation;
    double pad{};
    Vec scale;
    double pad2{};
};
static_assert(sizeof(Transform) == 96);
bool valid(const Transform &);
Vec transform_point(const Transform &, Vec);
struct Camera
{
    Vec position, rotation;
    double fov{}, aspect{}, near_cm{10};
    bool constrain{};
    float engine_time{};
    int axis_constraint{1}; // UE: 0 maintain Y, 1 maintain X, 2 major axis
    bool legacy_y_fov{};
    double offset_x{}, offset_y{};
};
struct CameraSample
{
    Camera camera;
    Time at{};
};
struct Screen
{
    double x{}, y{}, depth{};
};
class Projection
{
    std::array<double, 16> view_{};
    double near_cm_{}, offset_x_{}, offset_y_{}, focal_{};

  public:
    Projection(const Camera &, int width, int height);
    double focal_pixels() const { return focal_; }
    std::optional<Screen> project(Vec) const;
};
std::array<Vec, 3> axes(Vec rotation);
double projection_focal_pixels(const Camera &, int width, int height);
std::optional<Screen> project(const Camera &, Vec, int width, int height);
bool clip_segment(Screen &, Screen &, int, int);
double distance_m(Vec, Vec);
bool in_distance(Vec, Vec, double);
double angle_degrees(Vec, Vec);
Json default_appearance();
Json default_visuals();
struct Config
{
    bool box{true}, skeleton{true}, distance{true}, player_names{true}, silent{}, through_obstacles{}, fly{}, speed{}, god{}, infinite_ammo{};
    double esp_distance{500}, aim_distance{500}, fov{10}, drone_speed{200}, fly_speed{5}, multiplier{1.5};
    std::vector<std::string> drone_allies;
    bool drone_ally(const std::string &) const;
    std::string bone{"head"};
    bool show_fov{true}, show_allies{true}, esp_drones{}, silent_drones{}, esp_drone_crates{};
    std::string priority{"crosshair"}, box_style{"clean"};
    Json appearance = default_appearance(), visuals = default_visuals();
    int menu_key{VK_INSERT}, fly_key{VK_F6}, speed_key{VK_F7}, aim_key{VK_F8};
    void validate();
    Json json() const;
    static Config load(const std::filesystem::path &, std::string &);
    void save(const std::filesystem::path &) const;
};
struct Identity
{
    uintptr_t address{};
    int index{}, serial{};
    auto operator<=>(const Identity &) const = default;
};
struct Entity
{
    Identity id;
    Vec position;
    uintptr_t mesh{}, asset{}, pose_array{};
    uintptr_t player_state{};
    std::string team_source;
    std::string player_name;
    int bone_count{}, selector{}, team{-1};
    uint32_t pose_frame{};
    bool alive{}, self{}, pose_valid{}, drone_operator{}, drone{};
    bool esp_eligible{true};
    Identity body_identity, kind_class;
    Vec bounds_extent;
    Time bounds_at{};
    float half_height{}, radius{};
    double health_fraction{-1};
    std::vector<Vec> bones;
    std::vector<std::string> names;
    std::vector<int> parents;
    int head{-1}, chest{-1};
    std::array<uint32_t, 2> head_name{};
    Time pose_at{}, pose_read_at{};
    Vec render_origin;
};
// Display-only pickup geometry. Kept out of Entity/aim/teleport/flight targets.
struct DroneCrate {
    Identity id, mesh;
    Vec position, extent;
    int count{};
    Time bounds_at{};
};
struct Objective
{
    Identity id;
    Vec position;
    std::string label;
    int index{};
};
struct TeleportRequest
{
    uint64_t id{}, generation{};
    DWORD pid{};
    uintptr_t world{}, local{}, game_state{};
    Identity target;
    std::string kind, label;
    Time created{};
};
struct DroneRequest
{
    DWORD pid{};
    uint64_t generation{}, id{};
    uintptr_t world{}, local{}, game_state{};
    Identity target;
};
struct Snapshot
{
    std::string state{"game_not_found"}, reason;
    DWORD pid{};
    uintptr_t base{}, world{}, pc{}, local{}, movement{}, camera_manager{}, local_player{}, game_state{};
    HWND window{};
    uint64_t generation{};
    Camera camera;
    Time sampled{}, camera_at{};
    bool valid{}, gameplay{};
    Identity authority_mode;
    int local_role{-1};
    bool server_authority{};
    std::string gameplay_reason;
    int local_team{-1}, object_count{}, candidate_count{};
    std::vector<Entity> entities;
    std::vector<Objective> objectives;
    std::vector<DroneCrate> drone_crates;
    std::map<std::string, int> rejected;
    Json functions = Json::object();
    Json survival = Json::object();
    Json drone_control = Json::object();
    Json connection = Json::object();
    double speed_mps{}, velocity_mps{}, acquisition_ms{}, measurement_seconds{};
    bool correction_suspected{};
    int movement_mode{-1};
};
bool gameplay_session_active(const Snapshot &, Time);
bool fresh(Time stamp, Time now, std::chrono::milliseconds age = std::chrono::milliseconds(150));
bool compatible_context(const Snapshot &, const Snapshot &);
class ContextPolicy
{
    DWORD pid_{};
    uintptr_t world_{}, pc_{}, game_state_{};
    uint64_t generation_{};

  public:
    struct Changes
    {
        bool session{}, control{}, process{};
    };
    Changes update(const Snapshot &, Config &);
};
struct Selection
{
    size_t entity{};
    int bone{};
    double angle{}, distance{};
};
std::optional<Selection> select_target(const Snapshot &, const Config &, Vec shot_origin, Vec direction, Time now);
Json diagnostic(const Snapshot &);
Json filter_diagnostic(const Snapshot &, const Config &);
std::string sha256(const std::filesystem::path &);
class Log
{
    std::filesystem::path path_;
    std::mutex mutex_;

  public:
    explicit Log(std::filesystem::path);
    void write(std::string event, Json data = Json::object());
};
std::filesystem::path default_root();
} // namespace fpv
