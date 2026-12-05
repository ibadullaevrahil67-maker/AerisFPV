#include "adapter.h"
#include "embedded.h"
#include <TlHelp32.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
namespace fpv
{
namespace
{
struct Array
{
    uintptr_t data;
    int count, max;
};
struct Header
{
    uintptr_t vtable;
    uint32_t flags;
    int index;
    uintptr_t cls;
    uint32_t name, number;
    uintptr_t outer;
};
static_assert(sizeof(Header) == 40);
struct Item
{
    uintptr_t object;
    uint32_t flags;
    int cluster, serial, pad;
};
static_assert(sizeof(Item) == 24);
HWND window_for(DWORD pid)
{
    struct State
    {
        DWORD pid;
        HWND hwnd;
        long area;
    };
    State s{pid};
    EnumWindows(
        [](HWND w, LPARAM p) -> BOOL {
            auto &s = *reinterpret_cast<State *>(p);
            DWORD pid{};
            GetWindowThreadProcessId(w, &pid);
            if (pid != s.pid || !IsWindowVisible(w) || GetWindow(w, GW_OWNER))
                return TRUE;
            auto ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
            if (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE))
                return TRUE;
            RECT r{};
            GetClientRect(w, &r);
            long area = r.right * r.bottom;
            if (area > s.area)
            {
                s.hwnd = w;
                s.area = area;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&s));
    return s.hwnd;
}
} // namespace
namespace
{
std::optional<Camera> camera_data(const Reader &r, const Snapshot &s, const Json &profile)
{
    auto off = [&](const char *t, const char *f) { return profile["types"][t]["fields"][f]["offset"].get<int>(); };
    const auto cache = s.camera_manager + off("PlayerCameraManager", "CameraCachePrivate");
    const auto pov = off("CameraCacheEntry", "POV");
    // One RPM call for timestamp and the full view data, followed by timestamp
    // validation. Retry one concurrent engine cache update, never extrapolate.
    std::array<unsigned char, 2256> bytes{};
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        if (!r.read(cache, bytes.data(), bytes.size()))
            continue;
        float stamp{};
        memcpy(&stamp, bytes.data(), 4);
        auto last = r.get<float>(cache);
        if (!last || *last != stamp)
            continue;
        auto value = [&]<class T>(int offset) {
            T out{};
            memcpy(&out, bytes.data() + pov + offset, sizeof(out));
            return out;
        };
        Camera c;
        c.position = value.operator()<Vec>(off("MinimalViewInfo", "Location"));
        c.rotation = value.operator()<Vec>(off("MinimalViewInfo", "Rotation"));
        c.fov = value.operator()<float>(off("MinimalViewInfo", "FOV"));
        c.aspect = value.operator()<float>(off("MinimalViewInfo", "AspectRatio"));
        c.engine_time = stamp;
        auto flag = profile["types"]["MinimalViewInfo"]["fields"]["bConstrainAspectRatio"];
        c.constrain = (bytes[pov + flag["offset"].get<int>()] & flag.value("mask", 1)) != 0;
        auto nearClip = value.operator()<float>(off("MinimalViewInfo", "PerspectiveNearClipPlane"));
        if (nearClip > 0 && nearClip < 10000)
            c.near_cm = nearClip;
        if (!finite(c.position) || !finite(c.rotation) || !std::isfinite(c.fov) || c.fov <= 1 || c.fov >= 179 ||
            !std::isfinite(stamp))
            continue;
        const auto axis = r.get<uint8_t>(s.local_player + off("LocalPlayer", "AspectRatioAxisConstraint"));
        if (!axis || *axis > 2)
            return {};
        c.axis_constraint = *axis;
        if (value.operator()<uint8_t>(off("MinimalViewInfo", "bOverrideAspectRatioAxisConstraint")))
        {
            c.axis_constraint = value.operator()<uint8_t>(off("MinimalViewInfo", "AspectRatioAxisConstraint"));
            if (c.axis_constraint > 2)
                return {};
        }
        auto legacyPtr =
            r.value<uintptr_t>(r.base + profile["native"]["legacy_y_fov_storage_ptr_rva"].get<uintptr_t>());
        auto legacy = r.get<uint8_t>(legacyPtr);
        if (!legacy || *legacy > 1)
            return {};
        c.legacy_y_fov = *legacy != 0;
        if (value.operator()<uint8_t>(off("MinimalViewInfo", "ProjectionMode")) != 0)
            return {};
        c.offset_x = value.operator()<double>(off("MinimalViewInfo", "OffCenterProjectionOffset"));
        c.offset_y = value.operator()<double>(off("MinimalViewInfo", "OffCenterProjectionOffset") + 8);
        if (!std::isfinite(c.offset_x) || !std::isfinite(c.offset_y))
            return {};
        return c;
    }
    return {};
}
} // namespace
LateCamera::LateCamera() : profile_(Json::parse(embedded_profile))
{
}
std::optional<CameraSample> LateCamera::read(const Snapshot &s)
{
    if (!s.valid || !fresh(s.sampled, Clock::now(), std::chrono::milliseconds(50)))
        return {};
    if (reader_.pid != s.pid || !reader_.running())
    {
        reader_.close();
        if (!reader_.open(s.pid) || reader_.base != s.base)
            return {};
        generation_ = 0;
    }
    auto off = [&](const char *t, const char *f) { return profile_["types"][t]["fields"][f]["offset"].get<int>(); };
    auto matches = [&] {
        bool world = false;
        for (auto v : profile_["world_rvas"])
            world |= reader_.value<uintptr_t>(reader_.base + v.get<uintptr_t>()) == s.world;
        return world && reader_.value<uintptr_t>(s.world + off("World", "GameState")) == s.game_state &&
               reader_.value<uintptr_t>(s.pc + off("Controller", "Pawn")) == s.local &&
               reader_.value<uintptr_t>(s.pc + off("PlayerController", "PlayerCameraManager")) == s.camera_manager;
    };
    if (!matches())
        return {};
    const auto camera = camera_data(reader_, s, profile_);
    if (!matches())
        return {};
    const auto now = Clock::now();
    if (!camera)
    {
        if (fresh(s.camera_at, now, std::chrono::milliseconds(12)))
            return CameraSample{s.camera, s.camera_at};
        return {};
    }
    if (generation_ != s.generation || camera->engine_time != engine_time_)
    {
        generation_ = s.generation;
        engine_time_ = camera->engine_time;
        changed_ = now;
    }
    if (s.camera.engine_time == engine_time_ && s.camera_at != Time{})
        changed_ = std::min(changed_, s.camera_at);
    if (!fresh(changed_, now, std::chrono::milliseconds(50)))
        return {};
    return CameraSample{*camera, changed_};
}
bool LateCamera::refresh(Snapshot &s)
{
    const auto sample = read(s);
    if (!sample)
        return false;
    s.camera = sample->camera;
    s.camera_at = sample->at;
    return true;
}
void Reader::close()
{
    if (handle_)
        CloseHandle(handle_);
    handle_ = nullptr;
    pid = 0;
    base = 0;
    image.clear();
}
bool Reader::open(DWORD id)
{
    close();
    handle_ = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, id);
    if (!handle_)
        return false;
    pid = id;
    wchar_t path[32768]{};
    DWORD n = 32768;
    if (!QueryFullProcessImageNameW(handle_, 0, path, &n))
    {
        close();
        return false;
    }
    image = path;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, id);
    if (snap == INVALID_HANDLE_VALUE)
    {
        close();
        return false;
    }
    MODULEENTRY32W m{sizeof(m)};
    if (Module32FirstW(snap, &m))
        base = reinterpret_cast<uintptr_t>(m.modBaseAddr);
    CloseHandle(snap);
    if (!base)
    {
        // A running process is not necessarily past loader initialization.
        // Never retain a "connected" handle with base=0 after an open failure.
        close();
        return false;
    }
    return true;
}
bool Reader::read(uintptr_t a, void *b, size_t n) const
{
    SIZE_T got{};
    return handle_ && a >= 0x10000 && n <= 16 * 1024 * 1024 &&
           ReadProcessMemory(handle_, reinterpret_cast<void *>(a), b, n, &got) && got == n;
}
bool Reader::running() const
{
    DWORD code{};
    return handle_ && GetExitCodeProcess(handle_, &code) && code == STILL_ACTIVE;
}
Adapter::Adapter(DWORD target_pid) : profile_(Json::parse(embedded_profile)), target_pid_(target_pid)
{
}
int Adapter::offset(std::string_view t, std::string_view f) const
{
    return profile_.at("types").at(std::string(t)).at("fields").at(std::string(f)).at("offset").get<int>();
}
bool Adapter::boolean(uintptr_t p, std::string_view t, std::string_view f) const
{
    const auto &q = profile_.at("types").at(std::string(t)).at("fields").at(std::string(f));
    return reader_.value<uint8_t>(p + q.at("offset").get<int>()) & q.at("mask").get<uint8_t>();
}
void Adapter::reset()
{
    const bool connected = reader_.pid != 0;
    reader_.close();
    world_ = pc_ = local_ = 0;
    names_.clear();
    survival_tags_ = Json::object();
    survival_names_at_ = {};
    objects_.clear();
    classes_.clear();
    characters_.clear();
    crate_candidates_.clear();
    poses_.clear();
    character_classes_.clear();
    crate_classes_.clear();
    scan_cursor_ = 0;
    functions_ = Json::object();
    function_objects_.clear();
    catalog_ready_ = false;
    bootstrap_attempt_ = {};
    movement_measurement_ = {};
    movement_path_ = measured_speed_ = measured_seconds_ = 0;
    previous_.reset();
    camera_changed_ = {};
    camera_time_ = 0;
    discovery_at_ = {};
    if (connected)
        ++generation_;
}
std::string Adapter::name(uint32_t id)
{
    auto it = names_.find(id);
    if (it != names_.end())
        return it->second;
    auto pool = reader_.base + profile_["name_pool_rva"].get<uintptr_t>();
    uint32_t block = id >> 16;
    if (block > reader_.value<uint32_t>(pool + 8))
        return {};
    auto data = reader_.value<uintptr_t>(pool + 16 + block * 8);
    auto p = data + (id & 65535) * 2;
    auto header = reader_.value<uint16_t>(p);
    unsigned n = header >> 6;
    if (!n || n > 1023)
        return {};
    std::string text;
    if (header & 1)
    {
        std::wstring w(n, L'\0');
        if (!reader_.read(p + 2, w.data(), n * 2))
            return {};
        int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(n), nullptr, 0, nullptr, nullptr);
        if (size <= 0)
            return {};
        text.resize(size);
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(n), text.data(), size, nullptr, nullptr);
    }
    else
    {
        text.resize(n);
        if (!reader_.read(p + 2, text.data(), n))
            return {};
    }
    if (names_.size() > 200000)
        names_.clear();
    names_[id] = text;
    return text;
}
Adapter::Object Adapter::object(uintptr_t p, int serial)
{
    auto h = reader_.get<Header>(p);
    if (!h)
        return {};
    return {p, h->cls, h->outer, h->flags, h->name, h->index, serial};
}
std::string Adapter::object_name(uintptr_t p)
{
    auto it = objects_.find(p);
    auto o = it == objects_.end() ? object(p) : it->second;
    return o.p ? name(o.name) : std::string{};
}
bool Adapter::is_a(uintptr_t cls, std::string_view wanted)
{
    auto it = classes_.find(std::string(wanted));
    if (it == classes_.end())
        return false;
    std::unordered_set<uintptr_t> visited;
    for (int i = 0; i < 64 && cls && visited.insert(cls).second; ++i)
    {
        if (cls == it->second)
            return true;
        cls = reader_.value<uintptr_t>(cls + 0x40);
    }
    return false;
}
bool Adapter::identity(const Object &o)
{
    auto arr = reader_.base + profile_["object_array_rva"].get<uintptr_t>();
    auto chunks = reader_.value<uintptr_t>(arr);
    auto num = reader_.value<int>(arr + 20);
    if (o.index < 0 || o.index >= num)
        return false;
    auto chunk = reader_.value<uintptr_t>(chunks + (o.index / 65536) * 8);
    auto item = reader_.get<Item>(chunk + (o.index % 65536) * 24);
    auto h = reader_.get<Header>(o.p);
    return item && h && item->object == o.p && item->serial == o.serial && h->index == o.index && h->cls == o.cls &&
           !(h->flags & 0x18030);
}
Adapter::Object Adapter::live_object(uintptr_t p)
{
    auto o = object(p);
    auto arr = reader_.base + profile_["object_array_rva"].get<uintptr_t>();
    int count = reader_.value<int>(arr + 20);
    if (!o.p || o.index < 0 || o.index >= count)
        return {};
    auto chunks = reader_.value<uintptr_t>(arr);
    auto chunk = reader_.value<uintptr_t>(chunks + size_t(o.index / 65536) * 8);
    auto item = reader_.get<Item>(chunk + size_t(o.index % 65536) * 24);
    if (!item || item->object != p)
        return {};
    o.serial = item->serial;
    return identity(o) ? o : Object{};
}
bool Adapter::register_class(const Object &o)
{
    auto type = object_name(o.cls);
    if (type != "Class" && type != "BlueprintGeneratedClass")
        return false;
    auto n = name(o.name);
    if (n.empty())
        return false;
    auto found = classes_.find(n);
    if (found != classes_.end() && found->second == o.p)
        return false;
    classes_[n] = o.p;
    // A previous negative answer may simply predate a streamed Blueprint class.
    character_classes_.clear();
    crate_classes_.clear();
    return true;
}
bool Adapter::bootstrap(Time now)
{
    if (catalog_ready_)
        return true;
    if (bootstrap_attempt_ != Time{} && now - bootstrap_attempt_ < std::chrono::seconds(1))
        return false;
    bootstrap_attempt_ = now;
    names_.clear();
    if (name(0) != "None")
        return false;
    discover();
    // Engine classes are required; gameplay Blueprints may legitimately load later.
    catalog_ready_ = classes_.contains("World") && classes_.contains("Class") && classes_.contains("Function") &&
                     classes_.contains("FPVCharacter");
    return catalog_ready_;
}
uintptr_t Adapter::player_state(const Object &o, std::string &source)
{
    auto checked = [&](uintptr_t p) {
        auto state = live_object(p);
        return state.p && is_a(state.cls, "BP_PlayerState_C") ? p : uintptr_t{};
    };
    if (auto p = checked(reader_.value<uintptr_t>(o.p + offset("Pawn", "PlayerState"))))
    {
        source = "Pawn.PlayerState";
        return p;
    }
    if (is_a(o.cls, "BP_Character_Base_C"))
        if (auto p = checked(reader_.value<uintptr_t>(o.p + offset("BP_Character_Base_C", "CurPlayerState"))))
        {
            source = "BP_Character_Base_C.CurPlayerState";
            return p;
        }
    source = "unavailable";
    return 0;
}
bool Adapter::drone_operator(const Object &soldier, uintptr_t ps)
{
    // Unpossessed bodies also retain CurPlayerState during ordinary transitions.
    // Only a current reciprocal PlayerState <-> FPVDrone possession qualifies.
    auto state = live_object(ps);
    if (!identity(soldier) || !state.p || !is_a(state.cls, "BP_PlayerState_C")) return false;
    const auto pawnAddress = reader_.value<uintptr_t>(ps + offset("PlayerState", "PawnPrivate"));
    auto pawn = live_object(pawnAddress);
    if (!pawn.p || !is_a(pawn.cls, "FPVDrone") ||
        reader_.value<uintptr_t>(pawnAddress + offset("Pawn", "PlayerState")) != ps) return false;
    const auto health_component = live_object(reader_.value<uintptr_t>(pawnAddress + offset("FPVDrone", "HealthComponent")));
    const auto health_set = live_object(reader_.value<uintptr_t>(pawnAddress + offset("FPVDrone", "HealthSet")));
    if (!health_component.p || !health_set.p || boolean(pawnAddress, "BP_Drone_Base_C", "bIsBroken")) return false;
    const auto death = reader_.get<uint8_t>(health_component.p + offset("FPVHealthComponent", "DeathState"));
    const auto health = reader_.get<float>(health_set.p + offset("FPVHealthSet", "Health") + 12);
    if (!death || *death != 0 || !health || !std::isfinite(*health) || *health <= 0) return false;
    std::string source;
    return player_state(soldier, source) == ps && identity(state) && identity(pawn) && identity(soldier) &&
           reader_.value<uintptr_t>(ps + offset("PlayerState", "PawnPrivate")) == pawnAddress &&
           reader_.value<uintptr_t>(pawnAddress + offset("Pawn", "PlayerState")) == ps;
}
std::string Adapter::string_value(uintptr_t p, int limit)
{
    auto a = reader_.get<Array>(p);
    if (!a || a->count < 1 || a->count > limit + 1 || a->max < a->count || a->max > 4096)
        return {};
    std::wstring value(a->count, L'\0');
    if (!reader_.read(a->data, value.data(), value.size() * 2) || value.back() != 0)
        return {};
    value.pop_back();
    for (auto &c : value)
        if (c < 32)
            c = L' ';
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), int(value.size()), nullptr, 0, nullptr,
                                nullptr);
    if (n <= 0)
        return {};
    std::string text(n, 0);
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), int(value.size()), text.data(), n, nullptr,
                        nullptr);
    return text;
}
void Adapter::objectives(Snapshot &s)
{
    if (!s.gameplay || !is_a(object(s.game_state).cls, "BP_ConquestGameState_C"))
        return;
    std::map<std::string, int> labels;
    for (auto p : array(s.game_state + offset("BP_ConquestGameState_C", "ControlPoints"), 64))
    {
        auto o = live_object(p);
        if (!o.p || !is_a(o.cls, "BP_ControlPointVolume_C"))
        {
            ++s.rejected["objective_identity"];
            continue;
        }
        int index = reader_.value<int>(p + offset("BP_ControlPointVolume_C", "Index"));
        auto textData = reader_.value<uintptr_t>(p + offset("BP_ControlPointVolume_C", "Name"));
        auto label = string_value(textData + profile_["teleport"]["literal_text_string_offset"].get<int>(), 1);
        if (label.size() != 1 || label[0] < 'A' || label[0] > 'E')
        {
            ++s.rejected["objective_label_unqualified"];
            continue;
        }
        auto root = reader_.value<uintptr_t>(p + offset("Actor", "RootComponent"));
        auto tr = reader_.get<Transform>(root + 0x1e0);
        if (!tr || !valid(*tr) || !identity(o))
        {
            ++s.rejected["objective_transform"];
            continue;
        }
        s.objectives.push_back({{o.p, o.index, o.serial}, tr->translation, label, index});
        ++labels[label];
    }
    std::erase_if(s.objectives, [&](const auto &o) { return labels[o.label] != 1; });
    std::sort(s.objectives.begin(), s.objectives.end(), [](const auto &a, const auto &b) { return a.label < b.label; });
}
std::vector<uintptr_t> Adapter::array(uintptr_t p, int max) const
{
    auto a = reader_.get<Array>(p);
    if (!a || a->count < 0 || a->max < a->count || a->count > max || a->max > max * 4)
        return {};
    std::vector<uintptr_t> result(a->count);
    if (!result.empty() && !reader_.read(a->data, result.data(), result.size() * 8))
        return {};
    return result;
}
void Adapter::discover()
{
    objects_.clear();
    classes_.clear();
    characters_.clear();
    crate_candidates_.clear();
    character_classes_.clear();
    crate_classes_.clear();
    scan_cursor_ = 0;
    auto arr = reader_.base + profile_["object_array_rva"].get<uintptr_t>();
    auto chunks = reader_.value<uintptr_t>(arr);
    int count = reader_.value<int>(arr + 20);
    if (count <= 0 || count > 2000000)
        throw std::runtime_error("object_array_invalid");
    std::vector<Item> items;
    for (int start = 0; start < count; start += 65536)
    {
        int n = std::min(65536, count - start);
        items.resize(n);
        auto p = reader_.value<uintptr_t>(chunks + size_t(start / 65536) * 8);
        if (!reader_.read(p, items.data(), size_t(n) * sizeof(Item)))
            throw std::runtime_error("object_chunk_read");
        for (int i = 0; i < n; ++i)
        {
            if (!items[i].object)
                continue;
            auto o = object(items[i].object, items[i].serial);
            if (o.p && o.index == start + i && !(o.flags & 0x18000))
                objects_[o.p] = o;
        }
    }
    for (auto &[p, o] : objects_)
    {
        register_class(o);
    }
    for (auto &[p, o] : objects_)
        if (!(o.flags & 0x30) && (is_a(o.cls, "FPVCharacter") || is_a(o.cls, "BP_Drone_Base_C")))
            characters_.push_back(o);
    for (const auto &[p, o] : objects_)
        if (!(o.flags & 0x30) && combat_crate_color(o.cls))
            crate_candidates_.push_back(o);
    functions_ = Json::object();
    function_objects_.clear();
    for (auto &[p, o] : objects_)
        if (object_name(o.cls) == "Function")
            qualify_function(o);
    std::sort(characters_.begin(), characters_.end(), [](const auto &a, const auto &b) { return a.index < b.index; });
    discovery_at_ = Clock::now();
}
void Adapter::qualify_function(const Object &o)
{
    const auto n = name(o.name), owner = name(object(o.outer).name);
    const std::string key = owner + "." + n;
    std::map<std::string, std::pair<unsigned, unsigned>> required = {
        {"GA_WeaponFire_C.ApplySpread", {3, 56}},
        {"GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire", {1, 4}},
        {"PrimitiveComponent.K2_LineTraceComponent", {10, 369}},
        {"KismetSystemLibrary.LineTraceSingleForObjects", {13, 401}},
        {"KismetSystemLibrary.SphereTraceSingleForObjects", {14, 409}},
        {"BFL_Combat_C.ProcessCombatHit", {10, 600}},
        {"BP_Character_Base_C.ReceiveTick", {1, 4}},
        {"CharacterMovementComponent.SetMovementMode", {2, 2}},
        {"Pawn.AddMovementInput", {3, 29}},
        {"MovementComponent.StopMovementImmediately", {0, 0}},
        {"Actor.K2_TeleportTo", {3, 49}},
        {"Actor.K2_GetActorRotation", {1, 24}},
        {"Character.ClientAdjustPosition", {8, 75}},
        {"Character.ClientVeryShortAdjustPosition", {7, 51}},
        {"Character.ClientMoveResponsePacked", {1, 280}}};
    for (const char *section : {"survival", "drone_control"}) if (profile_.contains(section))
        for (const auto &f : profile_[section]["qualified_functions"])
            required.emplace(f["function"].get<std::string>(),
                             std::pair{f["parms"].get<unsigned>(), f["size"].get<unsigned>()});
    auto found = required.find(key);
    if (found == required.end())
        return;
    if (reader_.value<uint8_t>(o.p + 0xb4) != found->second.first ||
        reader_.value<uint16_t>(o.p + 0xb6) != found->second.second || !identity(o))
        return;
    if (owner == "GA_WeaponFire_C" && reader_.value<uintptr_t>(o.p + 0xd8) !=
                                          reader_.base + profile_["native"]["process_internal_rva"].get<uintptr_t>())
        return;
    if (key == "Actor.K2_TeleportTo" &&
        reader_.value<uintptr_t>(o.p + 0xd8) != reader_.base + profile_["teleport"]["exec_rva"].get<uintptr_t>())
        return;
    if (key == "Actor.K2_GetActorRotation" &&
        reader_.value<uintptr_t>(o.p + 0xd8) !=
            reader_.base + profile_["teleport"]["rotation_exec_rva"].get<uintptr_t>())
        return;
    if (owner == "Character")
        for (const auto &response : profile_["movement_responses"])
            if (key == response["function"].get<std::string>() &&
                (reader_.value<uintptr_t>(o.p + 0xd8) != reader_.base + response["exec_rva"].get<uintptr_t>() ||
                 reader_.value<uint32_t>(o.p + 0xb0) != response["flags"].get<uint32_t>()))
                return;
    for (const char *section : {"obstacle_trace", "survival", "drone_control"})
      if (profile_.contains(section))
        for (const auto &function : profile_[section]["qualified_functions"])
            if (key == function["function"].get<std::string>() &&
                (reader_.value<uintptr_t>(o.p + 0xd8) != reader_.base + function["exec_rva"].get<uintptr_t>() ||
                 reader_.value<uint32_t>(o.p + 0xb0) != function["flags"].get<uint32_t>() ||
                 (function.contains("script_bytes") && reader_.value<int32_t>(o.p + 0x68) != function["script_bytes"].get<int32_t>())))
                return;
    std::ostringstream value;
    value << "0x" << std::hex << o.p;
    functions_[key] = value.str();
    function_objects_[key] = o;
}
void Adapter::drone_control(Snapshot &s)
{
    s.drone_control = {{"ready", false}};
    if (!s.local || !profile_.contains("drone_control") || !is_a(object(s.local).cls, "BP_Drone_FPV_C")) return;
    const auto entity = std::find_if(s.entities.begin(), s.entities.end(), [&](const auto &e) {
        return e.id.address == s.local && e.self && e.drone && e.alive && fresh(e.bounds_at, Clock::now());
    });
    if (entity == s.entities.end() || !boolean(s.local, "BP_Drone_Base_C", "bIsControlled")) return;
    auto level = live_object(reader_.value<uintptr_t>(s.world + offset("World", "PersistentLevel")));
    auto settings = live_object(reader_.value<uintptr_t>(level.p + offset("Level", "WorldSettings")));
    const auto klass = classes_.find("BP_Drone_FPV_C");
    if (!level.p || level.outer != s.world || !settings.p || settings.outer != level.p ||
        !is_a(settings.cls, "WorldSettings") || klass == classes_.end()) return;
    auto cls = live_object(klass->second);
    auto gravity = reader_.get<float>(settings.p + offset("WorldSettings", "WorldGravityZ"));
    if (!cls.p || !gravity || !std::isfinite(*gravity) || *gravity > 0 || *gravity < -10000) return;
    const auto &spec = profile_["drone_control"];
    const auto body = entity->body_identity.address;
    if (reader_.value<uintptr_t>(reader_.value<uintptr_t>(body) + spec["force_vtable_offset"].get<int>()) !=
        reader_.base + spec["force_rva"].get<uintptr_t>()) return;
    auto id = [](const Identity &v) { std::ostringstream a; a << "0x" << std::hex << v.address;
        return Json{{"address", a.str()}, {"index", v.index}, {"serial", v.serial}}; };
    s.drone_control = {{"ready", true}, {"class", id({cls.p,cls.index,cls.serial})},
        {"body", id(entity->body_identity)}, {"world_settings", id({settings.p,settings.index,settings.serial})}};
}
void Adapter::survival(Snapshot &s)
{
    s.survival = {{"god_ready", false}, {"ammo_ready", false}};
    if (!profile_.contains("survival"))
        return;
    const auto &spec = profile_["survival"];
    // Asset-loaded FName indices vary between processes. Profile numbers are
    // hints only; resolve exact literal names in this process's qualified pool.
    if (survival_tags_.size() != spec["tags"].size() &&
        (survival_names_at_ == Time{} || Clock::now() - survival_names_at_ > std::chrono::seconds(1)))
    {
        survival_names_at_ = Clock::now();
        for (auto it = spec["tags"].begin(); it != spec["tags"].end(); ++it)
            if (name(it.value()["index"].get<uint32_t>()) == it.value()["name"].get<std::string>())
                survival_tags_[it.key()] = it.value();
        const auto pool = reader_.base + profile_["name_pool_rva"].get<uintptr_t>();
        const auto last = reader_.value<uint32_t>(pool + 8), cursor = reader_.value<uint32_t>(pool + 12);
        if (last < 512 && cursor <= 131072)
            for (uint32_t block = 0; block <= last && survival_tags_.size() != spec["tags"].size(); ++block)
            {
                std::vector<unsigned char> data(block == last ? cursor : 131072);
                if (!reader_.read(reader_.value<uintptr_t>(pool + 16 + block * 8), data.data(), data.size()))
                    continue;
                for (size_t at = 0; at + 2 <= data.size();)
                {
                    uint16_t header{}; memcpy(&header, data.data() + at, 2);
                    const size_t length = header >> 6, bytes = length * ((header & 1) ? 2 : 1);
                    if (!length || length > 1023 || at + 2 + bytes > data.size()) break;
                    if (!(header & 1))
                        for (auto it = spec["tags"].begin(); it != spec["tags"].end(); ++it)
                        {
                            const auto wanted = it.value()["name"].get<std::string>();
                            if (wanted.size() == length && memcmp(data.data() + at + 2, wanted.data(), length) == 0)
                                survival_tags_[it.key()] = {{"name", wanted}, {"index", block * 65536 + at / 2}};
                        }
                    at = (at + 2 + bytes + 1) & ~size_t{1};
                }
            }
    }
    s.survival["tags"] = survival_tags_;
    s.survival["ammo_ready"] = survival_tags_.contains("magazine") && survival_tags_.contains("capacity") &&
                               survival_tags_.contains("spare") && functions_.contains("InventoryItemInstance.AddStatTagStack") &&
                               functions_.contains("InventoryItemInstance.RemoveStatTagStack");
    if (!survival_tags_.contains("immunity")) return;
    const auto found = classes_.find(spec["immunity_effect_class"].get<std::string>());
    if (found == classes_.end())
        return;
    const auto effect = live_object(found->second);
    if (!effect.p || !is_a(effect.p, "GameplayEffect"))
        return;
    const auto cdo = reader_.value<uintptr_t>(effect.p + spec["class_default_object_offset"].get<int>());
    const auto prototype = object(cdo);
    // CDOs intentionally have archetype flags and cannot pass pawn identity().
    // Qualify this one explicit prototype through the live object array instead.
    const auto arr = reader_.base + profile_["object_array_rva"].get<uintptr_t>();
    const int count = reader_.value<int>(arr + 20);
    if (!prototype.p || prototype.cls != effect.p || !(prototype.flags & 0x10) ||
        (prototype.flags & 0x18000) || prototype.index < 0 || prototype.index >= count)
        return;
    const auto chunks = reader_.value<uintptr_t>(arr);
    const auto chunk = reader_.value<uintptr_t>(chunks + size_t(prototype.index / 65536) * 8);
    const auto item = reader_.get<Item>(chunk + size_t(prototype.index % 65536) * 24);
    if (!item || item->object != cdo ||
        reader_.value<uint8_t>(cdo + offset("GameplayEffect", "DurationPolicy")) != 1 ||
        reader_.value<uint8_t>(cdo + offset("GameplayEffect", "StackingType")) != 0)
        return;
    bool grantsImmunity = false;
    for (auto component : array(cdo + offset("GameplayEffect", "GEComponents"), 32))
    {
        const auto o = object(component);
        if (!o.p || o.outer != cdo || (o.flags & 0x18000) ||
            object_name(o.cls) != "TargetTagsGameplayEffectComponent")
            continue;
        const auto tags = array(component + offset("TargetTagsGameplayEffectComponent", "InheritableGrantedTagsContainer"), 64);
        for (const auto tag : tags)
            if (tag == survival_tags_["immunity"]["index"].get<uint32_t>())
                grantsImmunity = true;
    }
    if (!grantsImmunity)
        return;
    std::ostringstream effectAddress;
    effectAddress << "0x" << std::hex << effect.p;
    s.survival["immunity_effect"] = {{"address", effectAddress.str()}, {"index", effect.index}, {"serial", effect.serial}};
    s.survival["god_ready"] = functions_.contains("AbilitySystemComponent.BP_ApplyGameplayEffectToSelf") &&
                              functions_.contains("AbilitySystemComponent.RemoveActiveGameplayEffect") &&
                              functions_.contains("AbilitySystemComponent.GetGameplayTagCount") &&
                              functions_.contains("AbilitySystemBlueprintLibrary.GetActiveGameplayEffectTotalDuration");
}
void Adapter::authority(Snapshot &s)
{
    s.server_authority = false;
    s.authority_mode = {};
    s.local_role = reader_.get<uint8_t>(s.local + offset("Actor", "Role")).value_or(255);
    if (!s.world || !s.pc || !s.local || s.local_role != 3 ||
        reader_.get<uint8_t>(s.pc + offset("Actor", "Role")).value_or(255) != 3 ||
        reader_.value<uintptr_t>(s.pc + offset("Controller", "Pawn")) != s.local ||
        reader_.value<uintptr_t>(s.local + offset("Pawn", "Controller")) != s.pc)
        return;
    const auto mode = live_object(reader_.value<uintptr_t>(s.world + offset("World", "AuthorityGameMode")));
    if (!mode.p || !is_a(mode.cls, "GameModeBase") || !identity(mode))
        return;
    s.authority_mode = {mode.p, mode.index, mode.serial};
    s.server_authority = true;
}
void Adapter::refresh_characters()
{
    auto arr = reader_.base + profile_["object_array_rva"].get<uintptr_t>();
    auto chunks = reader_.value<uintptr_t>(arr);
    int count = reader_.value<int>(arr + 20);
    if (count <= 0 || count > 2000000)
        throw std::runtime_error("object_array_invalid");
    if (scan_cursor_ >= count)
        scan_cursor_ = 0;
    int n = std::min({512, count - scan_cursor_, 65536 - scan_cursor_ % 65536});
    std::vector<Item> items(n);
    auto chunk = reader_.value<uintptr_t>(chunks + size_t(scan_cursor_ / 65536) * 8);
    if (!reader_.read(chunk + size_t(scan_cursor_ % 65536) * 24, items.data(), items.size() * 24))
        return;
    for (int i = 0; i < n; ++i)
    {
        if (!items[i].object)
            continue;
        auto o = object(items[i].object, items[i].serial);
        if (!o.p || o.index != scan_cursor_ + i || o.flags & 0x18000)
            continue;
        register_class(o);
        if (o.flags & 0x30)
            continue;
        auto functionClass = classes_.find("Function");
        if (functionClass != classes_.end() && o.cls == functionClass->second)
            qualify_function(o);
        if (combat_crate_color(o.cls))
        {
            auto old = std::find_if(crate_candidates_.begin(), crate_candidates_.end(),
                                    [&](const auto &v) { return v.index == o.index; });
            if (old == crate_candidates_.end())
                crate_candidates_.push_back(o);
            else
                *old = o;
        }
        auto it = character_classes_.find(o.cls);
        bool yes;
        if (it == character_classes_.end())
        {
            yes = is_a(o.cls, "FPVCharacter") || is_a(o.cls, "BP_Drone_Base_C");
            character_classes_[o.cls] = yes;
        }
        else
            yes = it->second;
        if (!yes)
            continue;
        auto existing =
            std::find_if(characters_.begin(), characters_.end(), [&](const auto &v) { return v.index == o.index; });
        if (existing == characters_.end())
            characters_.push_back(o);
        else
            *existing = o;
    }
    scan_cursor_ += n;
    if (scan_cursor_ >= count)
    {
        std::erase_if(characters_, [&](const auto &o) { return !identity(o); });
        std::erase_if(crate_candidates_, [&](const auto &o) { return !identity(o); });
        std::sort(characters_.begin(), characters_.end(),
                  [](const auto &a, const auto &b) { return a.index < b.index; });
        scan_cursor_ = 0;
        discovery_at_ = Clock::now();
    }
}
std::optional<Adapter::CrateColor> Adapter::combat_crate_color(uintptr_t cls)
{
    if (auto entry = crate_classes_.find(cls); entry != crate_classes_.end())
        return entry->second;
    const auto spec = profile_.find("drone_crates");
    if (spec == profile_.end())
        return {};
    const auto &colors = spec->at("combat_foam_colors");
    const auto color = colors.find(object_name(cls));
    std::optional<CrateColor> expected;
    if (color != colors.end() && is_a(cls, spec->at("actor_class").get<std::string>()))
        expected = color->get<CrateColor>();
    crate_classes_.emplace(cls, expected);
    return expected;
}
std::optional<DroneCrate> Adapter::drone_crate(const Object &o, const Snapshot &s, Time now)
{
    if(!identity(o)||(o.flags&0x30))return {};
    const auto expected_color = combat_crate_color(o.cls);
    if (!expected_color)
        return {};
    const auto color_address = o.p + offset("BP_Pickup_Drone_C", "Color");
    const auto color = reader_.get<CrateColor>(color_address);
    if (!color || !std::equal(color->begin(), color->end(), expected_color->begin(),
                             [](float a, float b) { return std::abs(a - b) <= 0.0001f; }))
        return {};
    const auto &spec=profile_.at("drone_crates");
    if(!is_a(o.cls,spec["pickup_base_class"].get<std::string>())||boolean(o.p,"Actor","bHidden"))return {};
    const auto level=live_object(o.outer);
    if(!level.p||!is_a(level.cls,"Level")||level.outer!=s.world)return {};
    auto mesh=live_object(reader_.value<uintptr_t>(o.p+offset("BP_Pickup_Base_C","StaticMesh")));
    if(!mesh.p||mesh.outer!=o.p||!is_a(mesh.cls,spec["mesh_class"].get<std::string>())||
       !boolean(mesh.p,"SceneComponent","bVisible")||boolean(mesh.p,"SceneComponent","bHiddenInGame"))return {};
    const auto count=reader_.get<int>(o.p+offset("BP_Pickup_Base_C","Count"));
    const auto maximum=reader_.get<int>(o.p+offset("BP_Pickup_Base_C","MaxCount"));
    if(!count||!maximum||*count<=0||*maximum<=0||*count>*maximum||*maximum>10000)return {};
    const auto &contract=profile_["drone"]["component_bounds"];
    const auto expected=contract["code_hex"].get<std::string>();
    std::vector<unsigned char> code(expected.size()/2);
    if(!reader_.read(reader_.base+contract["code_rva"].get<uintptr_t>(),code.data(),code.size()))return {};
    for(size_t i=0;i<code.size();++i)if(code[i]!=std::stoul(expected.substr(i*2,2),nullptr,16))return {};
    struct Bounds {Vec origin,extent;double radius;};
    const auto bounds=reader_.get<Bounds>(mesh.p+contract["origin_offset"].get<int>());
    auto good=[](double x){return std::isfinite(x)&&x>.1&&x<5000;};
    if(!bounds||!finite(bounds->origin)||!good(bounds->extent.x)||!good(bounds->extent.y)||!good(bounds->extent.z)||
       !good(bounds->radius))return {};
    if(!identity(o)||!identity(mesh)||!identity(level)||reader_.get<CrateColor>(color_address)!=color||
       reader_.value<uintptr_t>(o.p+offset("BP_Pickup_Base_C","StaticMesh"))!=mesh.p||
       reader_.value<int>(o.p+offset("BP_Pickup_Base_C","Count"))!=*count||
       boolean(o.p,"Actor","bHidden")||!boolean(mesh.p,"SceneComponent","bVisible")||boolean(mesh.p,"SceneComponent","bHiddenInGame"))return {};
    return DroneCrate{{o.p,o.index,o.serial},{mesh.p,mesh.index,mesh.serial},bounds->origin,bounds->extent,*count,now};
}
std::optional<Entity> Adapter::drone_entity(const Object &o, Time now, Snapshot &s)
{
    auto reject = [&](const char *why) -> std::optional<Entity> { ++s.rejected[why]; return {}; };
    if (!identity(o) || !is_a(o.cls, "BP_Drone_Base_C") || is_a(o.cls, "BP_Spectator_C")) return reject("drone_type_or_identity");
    const auto &contract = profile_["drone"]["component_bounds"];
    auto expected = contract["code_hex"].get<std::string>();
    std::vector<unsigned char> code(expected.size() / 2);
    if (!reader_.read(reader_.base + contract["code_rva"].get<uintptr_t>(), code.data(), code.size())) return reject("drone_bounds_contract");
    for (size_t i = 0; i < code.size(); ++i)
        if (code[i] != std::stoul(expected.substr(i * 2, 2), nullptr, 16)) return reject("drone_bounds_contract");
    auto body = live_object(reader_.value<uintptr_t>(o.p + offset("BP_Drone_Base_C", "Body")));
    auto hc = live_object(reader_.value<uintptr_t>(o.p + offset("FPVDrone", "HealthComponent")));
    auto hs = live_object(reader_.value<uintptr_t>(o.p + offset("FPVDrone", "HealthSet")));
    if (!body.p || body.outer != o.p || !is_a(body.cls, "SkeletalMeshComponent") ||
        !hc.p || !is_a(hc.cls, "FPVHealthComponent") || !hs.p || !is_a(hs.cls, "FPVHealthSet")) return reject("drone_components");
    auto health = reader_.get<float>(hs.p + offset("FPVHealthSet", "Health") + 12);
    auto death = reader_.get<uint8_t>(hc.p + offset("FPVHealthComponent", "DeathState"));
    if (!health || !std::isfinite(*health) || *health <= 0 || !death || *death != 0 ||
        boolean(o.p, "BP_Drone_Base_C", "bIsBroken")) return reject("drone_dead_or_broken");
    std::string source;
    auto ps = player_state(o, source);
    // Only a current reciprocal player possession establishes the relation/team.
    if (!ps || reader_.value<uintptr_t>(ps + offset("PlayerState", "PawnPrivate")) != o.p) return reject("drone_current_owner");
    struct Bounds { Vec origin, extent; double radius; };
    auto bounds = reader_.get<Bounds>(body.p + contract["origin_offset"].get<int>());
    auto good = [](Vec v) { return finite(v) && v.x > .1 && v.y > .1 && v.z > .1 && v.x < 5000 && v.y < 5000 && v.z < 5000; };
    if (!bounds || !finite(bounds->origin) || !good(bounds->extent) || !std::isfinite(bounds->radius) || bounds->radius <= 0 || bounds->radius > 5000) return reject("drone_bounds");
    auto base = live_object(classes_.at("BP_Drone_Base_C"));
    if (!base.p) return reject("drone_base_expired");
    Entity e;
    e.id = {o.p, o.index, o.serial}; e.kind_class = {base.p, base.index, base.serial};
    e.body_identity = {body.p, body.index, body.serial}; e.mesh = body.p;
    e.drone = e.alive = true; e.position = bounds->origin; e.bounds_extent = bounds->extent; e.bounds_at = now;
    e.player_state = ps; e.team_source = source;
    e.team = reader_.value<int>(ps + offset("BP_PlayerState_C", "TeamID"));
    if (e.team < 0 || e.team >= 64) e.team = -1;
    const auto ownState = reader_.value<uintptr_t>(s.pc + offset("Controller", "PlayerState"));
    e.self = o.p == s.local || (ownState && ownState == ps);
    auto maximum = reader_.get<float>(hs.p + offset("FPVHealthSet", "MaxHealth") + 12);
    if (maximum && std::isfinite(*maximum) && *maximum > 0) e.health_fraction = std::clamp(double(*health) / *maximum, 0., 1.);
    if (!identity(o) || !identity(body) || !identity(hc) || !identity(hs) ||
        reader_.value<uintptr_t>(o.p + offset("BP_Drone_Base_C", "Body")) != body.p ||
        reader_.value<uintptr_t>(o.p + offset("Pawn", "PlayerState")) != ps ||
        reader_.value<uintptr_t>(ps + offset("PlayerState", "PawnPrivate")) != o.p) return reject("drone_changed_during_read");
    return e;
}
std::optional<Entity> Adapter::entity(const Object &o, Time now, Snapshot &s)
{
    if (is_a(o.cls, "BP_Drone_Base_C")) return drone_entity(o, now, s);
    auto reject = [&](const char *r) -> std::optional<Entity> {
        ++s.rejected[r];
        return {};
    };
    if (!identity(o) || !is_a(o.cls, "FPVCharacter"))
        return reject("identity_changed");
    auto root = reader_.value<uintptr_t>(o.p + offset("Actor", "RootComponent"));
    auto tr = reader_.get<Transform>(root + 0x1e0);
    if (!tr || !valid(*tr))
        return reject("root_transform");
    auto hc = reader_.value<uintptr_t>(o.p + offset("FPVCharacter", "HealthComponent"));
    auto healthset = reader_.value<uintptr_t>(o.p + offset("FPVCharacter", "HealthSet"));
    auto death = reader_.get<uint8_t>(hc + offset("FPVHealthComponent", "DeathState"));
    auto health = reader_.get<float>(healthset + offset("FPVHealthSet", "Health") + 12);
    if (!hc || !healthset || !death || !health || !std::isfinite(*health))
        return reject("life_unknown");
    if (*death != 0 || *health <= 0)
        return reject("dead_or_downed");
    Entity e;
    e.id = {o.p, o.index, o.serial};
    e.alive = true;
    auto maxHealth = reader_.get<float>(healthset + offset("FPVHealthSet", "MaxHealth") + 12);
    if (maxHealth && std::isfinite(*maxHealth) && *maxHealth > 0)
        e.health_fraction = std::clamp(double(*health) / *maxHealth, 0., 1.);
    e.self = o.p == s.local;
    e.position = tr->translation;
    auto ps = player_state(o, e.team_source);
    e.player_state = ps;
    e.drone_operator = drone_operator(o, ps);
    if (ps)
        e.player_name = string_value(ps + offset("PlayerState", "PlayerNamePrivate"));
    auto ownState = reader_.value<uintptr_t>(s.pc + offset("Controller", "PlayerState"));
    if (ps && ownState && ps == ownState)
        e.self = true;
    if (ps)
    {
        auto team = reader_.get<int>(ps + offset("BP_PlayerState_C", "TeamID"));
        if (team && *team >= 0 && *team < 64)
            e.team = *team;
        if (!e.self && !e.drone_operator)
        {
            // A detached body can retain a name and positive health while
            // the PlayerState already belongs to another pawn or no pawn.
            const auto current = reader_.value<uintptr_t>(ps + offset("PlayerState", "PawnPrivate"));
            e.esp_eligible = current == o.p;
            if (!e.esp_eligible && current && is_a(o.cls, "BP_Character_Base_C") &&
                reader_.value<uintptr_t>(o.p + offset("BP_Character_Base_C", "Vehicle")) == current)
            {
                const auto vehicle = live_object(current);
                e.esp_eligible = vehicle.p && is_a(vehicle.cls, "Pawn") &&
                    reader_.value<uintptr_t>(current + offset("Pawn", "PlayerState")) == ps;
            }
            if (!e.esp_eligible) ++s.rejected["esp_stale_player_body"];
        }
    }
    auto capsule = reader_.value<uintptr_t>(o.p + offset("Character", "CapsuleComponent"));
    e.half_height =
        reader_.value<float>(capsule + offset("CapsuleComponent", "CapsuleHalfHeight")) * float(tr->scale.z);
    e.radius = reader_.value<float>(capsule + offset("CapsuleComponent", "CapsuleRadius")) *
               float(std::max(tr->scale.x, tr->scale.y));
    e.mesh = reader_.value<uintptr_t>(o.p + offset("Character", "Mesh"));
    if (!e.self && !e.drone_operator &&
        (boolean(o.p, "Actor", "bHidden") ||
         (e.mesh && boolean(e.mesh, "SceneComponent", "bHiddenInGame"))))
    {
        e.esp_eligible = false;
        ++s.rejected["esp_hidden_player_body"];
    }
    e.asset = reader_.value<uintptr_t>(e.mesh + offset("SkinnedMeshComponent", "SkeletalMesh"));
    if (!e.asset)
        e.asset = reader_.value<uintptr_t>(e.mesh + offset("SkinnedMeshComponent", "SkinnedAsset"));
    auto info = reader_.get<Array>(e.asset + 0x360);
    if (!info || info->count < 2 || info->count > 1024)
    {
        ++s.rejected["pose_missing_or_stale"];
        return e;
    }
    struct BoneInfo
    {
        uint32_t name, number;
        int parent;
    };
    std::vector<BoneInfo> bones(info->count);
    std::vector<Transform> trans(info->count);
    if (!reader_.read(info->data, bones.data(), bones.size() * 12))
    {
        ++s.rejected["pose_read"];
        return e;
    }
    if (bones[0].parent != -1)
    {
        ++s.rejected["pose_changed_during_read"];
        return e;
    }
    const auto frame_address = e.mesh + offset("SkeletalMeshComponent", "LastPoseTickFrame");
    auto &clock = poses_[e.mesh];
    const char *pose_failure = nullptr;
    std::optional<Transform> mt;
    std::optional<Array> poses;
    int selector{};
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        const auto frame = reader_.get<uint32_t>(frame_address);
        if (frame && (clock.frame != *frame || clock.asset != e.asset))
        {
            clock.advanced = clock.asset == e.asset && clock.changed != Time{};
            clock.frame = *frame;
            clock.changed = now;
            clock.asset = e.asset;
        }
        e.pose_at = clock.advanced ? clock.changed : Time{};
        e.pose_frame = frame.value_or(0);
        const auto selected = reader_.get<int>(e.mesh + 0x638);
        if (!frame || !selected || *selected < 0 || *selected > 1 || !fresh(e.pose_at, now))
        {
            pose_failure = "pose_missing_or_stale";
            break;
        }
        selector = *selected;
        poses = reader_.get<Array>(e.mesh + 0x5f0 + selector * 16);
        mt = reader_.get<Transform>(e.mesh + 0x1e0);
        if (!poses || poses->count != info->count || poses->max < poses->count || !mt || !valid(*mt))
        {
            pose_failure = "pose_missing_or_stale";
            break;
        }
        if (!reader_.read(poses->data, trans.data(), trans.size() * sizeof(Transform)))
        {
            pose_failure = "pose_read";
            continue;
        }
        auto mt_after = reader_.get<Transform>(e.mesh + 0x1e0);
        if (reader_.get<int>(e.mesh + 0x638) != selected || reader_.get<uint32_t>(frame_address) != frame)
        {
            pose_failure = "pose_changed_during_read";
            continue;
        }
        if (!mt_after || memcmp(&*mt_after, &*mt, sizeof(Transform)) != 0)
        {
            pose_failure = "mesh_transform_changed_during_pose";
            continue;
        }
        pose_failure = nullptr;
        break;
    }
    if (pose_failure)
    {
        ++s.rejected[pose_failure];
        return e;
    }
    for (size_t i = 0; i < bones.size(); ++i)
    {
        if (!valid(trans[i]) || bones[i].parent >= int(i) || bones[i].parent < -1)
        {
            ++s.rejected["bone_transform_or_hierarchy"];
            return e;
        }
        auto n = name(bones[i].name);
        if (n.empty())
        {
            ++s.rejected["bone_name"];
            return e;
        }
        Vec world = transform_point(*mt, trans[i].translation);
        if (!finite(world) || distance_m(world, e.position) > 5)
        {
            ++s.rejected["bone_outside_character"];
            return e;
        }
        e.bones.push_back(world);
        e.names.push_back(n);
        e.parents.push_back(bones[i].parent);
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (n == "head" || n == "head_01")
        {
            e.head = int(i);
            e.head_name = {bones[i].name, bones[i].number};
        }
        if (n == "spine_03" || n == "spine_05")
            e.chest = int(i);
    }
    if (!identity(o))
    {
        ++s.rejected["identity_after_pose"];
        return {};
    }
    e.pose_valid = true;
    e.render_origin = mt->translation;
    e.pose_read_at = Clock::now();
    e.pose_array = poses->data;
    e.bone_count = info->count;
    e.selector = selector;
    return e;
}
// Resolve actual readable, live, exact-build candidates before deciding whether
// selection is ambiguous. An inaccessible orphan must not veto a qualified game.
bool Adapter::select_process(const std::vector<DWORD> &candidates, Snapshot &s)
{
    std::vector<DWORD> qualified;
    unsigned unreadable=0, mismatched=0;
    const auto expected=profile_.at("sha256").get<std::string>();
    for (const auto id:candidates) {
        Reader candidate;
        if (!candidate.open(id) || !candidate.running()) { ++unreadable; continue; }
        try {
            if (sha256(candidate.image)!=expected) { ++mismatched; continue; }
        } catch (...) { ++unreadable; continue; }
        qualified.push_back(id);
    }
    s.connection={{"mode",target_pid_?"explicit_pid":"automatic"},{"candidates",candidates.size()},
        {"qualified",qualified.size()},{"unreadable",unreadable},{"incompatible",mismatched}};
    if (qualified.size()!=1) {
        s.state=qualified.size()>1?"ambiguous_process":mismatched?"incompatible_version":"waiting_for_game";
        s.reason=qualified.size()>1?"multiple_qualified_game_processes":mismatched?"game_executable_sha256_mismatch":
            candidates.empty()?"waiting_for_game_process":"waiting_for_readable_game_process";
        return false;
    }
    if (!reader_.open(qualified.front()) || !reader_.running() || sha256(reader_.image)!=expected) {
        reader_.close();s.reason="process_changed_during_qualification";return false;
    }
    connection_=s.connection;
    return true;
}
std::shared_ptr<Snapshot> Adapter::sample(bool include_drone_crates)
{
    auto begin = Clock::now();
    auto s = std::make_shared<Snapshot>();
    s->generation = generation_;
    try
    {
        if (!reader_.running())
        {
            reset();
            s->generation = generation_;
            std::vector<DWORD> candidates;
            HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (h != INVALID_HANDLE_VALUE)
            {
                PROCESSENTRY32W e{sizeof(e)};
                if (Process32FirstW(h, &e))
                    do
                    {
                        if (_wcsicmp(e.szExeFile, L"FPVKamikazeDrone-Win64-Shipping.exe") == 0 &&
                            (!target_pid_ || target_pid_ == e.th32ProcessID))
                            candidates.push_back(e.th32ProcessID);
                    } while (Process32NextW(h, &e));
                CloseHandle(h);
            }
            s->state = "connecting";
            if (!select_process(candidates, *s)) return s;
            ++generation_;
        }
        s->connection = connection_;
        s->pid = reader_.pid;
        s->base = reader_.base;
        s->window = window_for(s->pid);
        s->generation = generation_;
        if (!bootstrap(begin))
        {
            s->state = "connecting";
            s->reason = "waiting_for_game_object_catalog";
            return s;
        }
        s->object_count = int(objects_.size());
        refresh_characters();
        uintptr_t world{};
        for (auto rva : profile_.at("world_rvas"))
        {
            auto w = reader_.value<uintptr_t>(reader_.base + rva.get<uintptr_t>());
            if (!w || !is_a(object(w).cls, "World"))
                continue;
            auto gi = reader_.value<uintptr_t>(w + offset("World", "OwningGameInstance"));
            if (!array(gi + offset("GameInstance", "LocalPlayers"), 8).empty())
            {
                world = w;
                break;
            }
        }
        auto gi = reader_.value<uintptr_t>(world + offset("World", "OwningGameInstance"));
        auto players = array(gi + offset("GameInstance", "LocalPlayers"), 8);
        auto pc = players.empty() ? 0 : reader_.value<uintptr_t>(players[0] + offset("Player", "PlayerController"));
        auto local = reader_.value<uintptr_t>(pc + offset("Controller", "Pawn"));
        if (world != world_ || pc != pc_ || local != local_)
        {
            world_ = world;
            pc_ = pc;
            local_ = local;
            ++generation_;
            poses_.clear();
            character_classes_.clear();
            crate_classes_.clear();
            movement_measurement_ = {};
            movement_path_ = measured_speed_ = measured_seconds_ = 0;
            camera_changed_ = {};
            previous_.reset();
        }
        s->local_player = players.empty() ? 0 : players[0];
        s->game_state = reader_.value<uintptr_t>(world + offset("World", "GameState"));
        const bool gameplayClass = s->game_state && is_a(object(s->game_state).cls, "FPVGameState");
        s->gameplay = gameplayClass && boolean(s->game_state, "GameStateBase", "bReplicatedHasBegunPlay");
        s->gameplay_reason = s->gameplay ? "qualified_FPVGameState_begun_play" : "no_qualified_gameplay_state";
        s->world = world;
        s->pc = pc;
        s->local = local;
        s->generation = generation_;
        s->camera_manager = reader_.value<uintptr_t>(pc + offset("PlayerController", "PlayerCameraManager"));
        if (!world || !pc || !s->camera_manager)
        {
            s->state = "data_lost";
            s->reason = "world_controller_camera_unavailable";
            return s;
        }
        auto ps = reader_.value<uintptr_t>(pc + offset("Controller", "PlayerState"));
        if (ps && is_a(object(ps).cls, "BP_PlayerState_C"))
            s->local_team = reader_.value<int>(ps + offset("BP_PlayerState_C", "TeamID"));
        if (s->local_team < 0 || s->local_team >= 64)
            s->local_team = -1;
        s->gameplay = s->gameplay && s->local_team >= 0 && is_a(object(pc).cls, "BP_PlayerController_C");
        if (!s->gameplay)
            s->gameplay_reason = "game_state_or_local_owner_not_qualified";
        objectives(*s);
        s->candidate_count = int(characters_.size());
        for (auto &o : characters_)
        {
            auto e = entity(o, begin, *s);
            if (e)
                s->entities.push_back(std::move(*e));
        }
        // Independent display-only pickup list: never enters entities/effect commands.
        if(include_drone_crates)for(const auto &candidate:crate_candidates_)
            if(auto crate=drone_crate(candidate,*s,begin))s->drone_crates.push_back(*crate);
        // Possession can change before the incremental actor scan reaches the
        // newly spawned local pawn. Resolve it directly through the qualified
        // controller chain and the live object-table serial, never by a cache.
        if (local && (is_a(object(local).cls, "FPVCharacter") || is_a(object(local).cls, "BP_Drone_Base_C")) &&
            std::none_of(s->entities.begin(), s->entities.end(), [](const auto &e) { return e.self; }))
        {
            auto o = object(local);
            auto arrayAddress = reader_.base + profile_["object_array_rva"].get<uintptr_t>();
            int count = reader_.value<int>(arrayAddress + 20);
            if (o.index >= 0 && o.index < count)
            {
                auto chunks = reader_.value<uintptr_t>(arrayAddress);
                auto chunk = reader_.value<uintptr_t>(chunks + size_t(o.index / 65536) * 8);
                auto item = reader_.get<Item>(chunk + size_t(o.index % 65536) * 24);
                if (item && item->object == local)
                {
                    o.serial = item->serial;
                    auto e = entity(o, begin, *s);
                    if (e)
                        s->entities.push_back(std::move(*e));
                }
            }
        }
        if (is_a(object(local).cls, "FPVCharacter"))
        {
            s->movement = reader_.value<uintptr_t>(local + offset("Character", "CharacterMovement"));
            s->movement_mode =
                reader_.value<uint8_t>(s->movement + offset("CharacterMovementComponent", "MovementMode"));
            auto v = reader_.get<Vec>(s->movement + offset("MovementComponent", "Velocity"));
            if (v && finite(*v))
                s->velocity_mps = length(*v) / 100.;
        }
        authority(*s);
        survival(*s);
        drone_control(*s);
        if (world != reader_.value<uintptr_t>(reader_.base + profile_["world_rvas"][0].get<uintptr_t>()) &&
            world != reader_.value<uintptr_t>(reader_.base + profile_["world_rvas"][1].get<uintptr_t>()))
        {
            s->state = "data_lost";
            s->reason = "world_changed_during_read";
            return s;
        }
        const auto camera = camera_data(reader_, *s, profile_);
        if (!camera || reader_.value<uintptr_t>(pc + offset("Controller", "Pawn")) != local ||
            reader_.value<uintptr_t>(pc + offset("PlayerController", "PlayerCameraManager")) != s->camera_manager)
        {
            s->state = "data_lost";
            s->reason = "camera_or_pawn_changed_during_read";
            return s;
        }
        s->camera = *camera;
        if (camera_changed_ == Time{} || s->camera.engine_time != camera_time_)
        {
            camera_time_ = s->camera.engine_time;
            camera_changed_ = Clock::now();
        }
        s->camera_at = camera_changed_;
        s->sampled = begin;
        s->valid = fresh(s->camera_at, Clock::now()) && Clock::now() - begin < std::chrono::milliseconds(150);
        s->state = s->valid ? "ready" : "data_lost";
        if (!s->valid)
            s->reason = "camera_stale_or_acquisition_slow";
        else if (!s->movement)
            s->reason = "controlled_soldier_unavailable";
        for (auto it = functions_.begin(); it != functions_.end();)
        {
            auto address = std::stoull(it.value().get<std::string>(), nullptr, 0);
            const auto o = object(address);
            auto qualified = function_objects_.find(it.key());
            if (qualified == function_objects_.end() || !identity(qualified->second) ||
                name(object(o.outer).name) + "." + name(o.name) != it.key())
            {
                function_objects_.erase(it.key());
                it = functions_.erase(it);
            }
            else
                ++it;
        }
        s->functions = functions_;
        if (s->valid && previous_ && compatible_context(*previous_, *s))
        {
            auto find = [](const Snapshot &x) -> std::optional<Vec> {
                for (auto &e : x.entities)
                    if (e.self)
                        return e.position;
                return {};
            };
            auto a = find(*previous_), b = find(*s);
            double dt = std::chrono::duration<double>(s->sampled - previous_->sampled).count();
            if (a && b && dt > .005 && dt < .5)
            {
                double step = distance_m(*a, *b);
                movement_path_ += step;
                s->correction_suspected = std::abs(step - s->velocity_mps * dt) > 2.;
                if (movement_measurement_ == Time{})
                    movement_measurement_ = previous_->sampled;
                double duration = std::chrono::duration<double>(s->sampled - movement_measurement_).count();
                if (duration >= 1)
                {
                    measured_speed_ = movement_path_ / duration;
                    measured_seconds_ = duration;
                    movement_path_ = 0;
                    movement_measurement_ = s->sampled;
                }
            }
        }
        s->speed_mps = measured_speed_;
        s->measurement_seconds = measured_seconds_;
        if (s->valid)
            previous_ = s;
    }
    catch (const std::exception &e)
    {
        s->valid = false;
        s->state = "error";
        s->reason = e.what();
    }
    s->acquisition_ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    return s;
}
} // namespace fpv
