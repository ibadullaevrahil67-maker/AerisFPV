#pragma once
#include "core.h"
#include <unordered_map>
namespace fpv
{
class Reader
{
    HANDLE handle_{};

  public:
    uintptr_t base{};
    DWORD pid{};
    std::filesystem::path image;
    ~Reader()
    {
        close();
    }
    void close();
    bool open(DWORD);
    bool running() const;
    bool read(uintptr_t, void *, size_t) const;
    template <class T> std::optional<T> get(uintptr_t p) const
    {
        T v{};
        if (read(p, &v, sizeof(v)))
            return v;
        return {};
    }
    template <class T> T value(uintptr_t p) const
    {
        return get<T>(p).value_or(T{});
    }
};
class Adapter
{
    friend struct AdapterTestAccess;
    struct Object
    {
        uintptr_t p{}, cls{}, outer{};
        uint32_t flags{}, name{};
        int index{}, serial{};
    };
    struct PoseClock
    {
        uint32_t frame{};
        Time changed{};
        bool advanced{};
        uintptr_t asset{};
    };
    Reader reader_;
    Json profile_;
    DWORD target_pid_{};
    Json connection_ = Json::object();
    bool select_process(const std::vector<DWORD> &, Snapshot &);
    Json survival_tags_ = Json::object();
    Time survival_names_at_{};
    uintptr_t world_{}, pc_{}, local_{};
    uint64_t generation_{};
    Time discovery_at_{}, camera_changed_{};
    float camera_time_{};
    std::unordered_map<uint32_t, std::string> names_;
    std::unordered_map<uintptr_t, Object> objects_;
    std::unordered_map<std::string, uintptr_t> classes_;
    std::vector<Object> characters_;
    std::vector<Object> crate_candidates_;
    using CrateColor = std::array<float, 4>;
    std::unordered_map<uintptr_t, std::optional<CrateColor>> crate_classes_;
    std::optional<CrateColor> combat_crate_color(uintptr_t);
    std::optional<DroneCrate> drone_crate(const Object &, const Snapshot &, Time);
    std::unordered_map<uintptr_t, PoseClock> poses_;
    std::shared_ptr<Snapshot> previous_;
    Json functions_ = Json::object();
    std::unordered_map<std::string, Object> function_objects_;
    bool catalog_ready_{};
    Time bootstrap_attempt_{};
    int scan_cursor_{};
    std::unordered_map<uintptr_t, bool> character_classes_;
    Time movement_measurement_{};
    double movement_path_{}, measured_speed_{}, measured_seconds_{};
    std::string name(uint32_t);
    Object object(uintptr_t, int serial = 0);
    std::string object_name(uintptr_t);
    bool is_a(uintptr_t, std::string_view);
    bool identity(const Object &);
    Object live_object(uintptr_t);
    bool register_class(const Object &);
    bool bootstrap(Time);
    uintptr_t player_state(const Object &, std::string &source);
    bool drone_operator(const Object &, uintptr_t player_state);
    std::string string_value(uintptr_t, int max_length = 128);
    void objectives(Snapshot &);
    void authority(Snapshot &);
    void survival(Snapshot &);
    void drone_control(Snapshot &);
    void discover();
    void refresh_characters();
    void qualify_function(const Object &);
    int offset(std::string_view, std::string_view) const;
    bool boolean(uintptr_t, std::string_view, std::string_view) const;
    std::vector<uintptr_t> array(uintptr_t, int max = 8192) const;
    std::optional<Entity> entity(const Object &, Time, Snapshot &);
    std::optional<Entity> drone_entity(const Object &, Time, Snapshot &);

  public:
    explicit Adapter(DWORD target_pid = 0);
    std::shared_ptr<Snapshot> sample(bool include_drone_crates = false);
    Json profile() const
    {
        return profile_;
    }
    void reset();
};
// Independent read-only handle on the renderer thread. Camera acquisition is
// repeated after compositor capacity becomes available, as in Aeris.
class LateCamera
{
    Reader reader_;
    Json profile_;
    uint64_t generation_{};
    float engine_time_{};
    Time changed_{};

  public:
    LateCamera();
    std::optional<CameraSample> read(const Snapshot &);
    bool refresh(Snapshot &);
};
} // namespace fpv
