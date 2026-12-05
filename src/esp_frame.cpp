#include "gpu_overlay.h"
#include "../aeris/native/shared/esp_palette.h"
#include "../aeris/native/shared/rgb_cycle.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace fpv
{
namespace
{
using namespace std::chrono_literals;
constexpr auto display_camera_offset = 50ms; // Approximately three frames in the 60 FPS game capture.
constexpr auto allowable_sample_gap = 25ms;
constexpr auto display_history_span = display_camera_offset + 2 * allowable_sample_gap;
constexpr auto pose_hold = 32ms;
constexpr auto pose_max_age = 150ms;

bool same_display_context(const Snapshot &a, const Snapshot &b)
{
    return compatible_context(a, b) && a.game_state == b.game_state &&
           a.camera_manager == b.camera_manager && a.window == b.window;
}
bool same_projection(const Camera &a, const Camera &b)
{
    return a.axis_constraint == b.axis_constraint && a.constrain == b.constrain &&
           a.legacy_y_fov == b.legacy_y_fov && a.aspect == b.aspect && a.near_cm == b.near_cm;
}
bool same_display_actor(const Entity &a, const Entity &b)
{
    return b.id == a.id && b.alive && b.esp_eligible && !b.self && b.drone == a.drone && b.mesh == a.mesh &&
           b.asset == a.asset && b.player_state == a.player_state && b.team == a.team &&
           (!a.drone || b.body_identity == a.body_identity);
}
Color rgb(uint32_t c)
{
    return {float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255, 1};
}
std::wstring label_name(const std::string &name)
{
    if (name.empty() || name.size() > 512) return {};
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), int(name.size()), nullptr, 0);
    if (count <= 0 || count > 128) return {};
    std::wstring result(count, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), int(name.size()), result.data(), count);
    for (auto &ch : result)
        if (ch < 32 || (ch >= 0x7f && ch <= 0x9f) || (ch >= 0x2028 && ch <= 0x202e) ||
            (ch >= 0x2066 && ch <= 0x2069)) ch = L' ';
    return result;
}
bool anatomical(const std::string &n)
{
    static const std::set<std::string> names = {"pelvis",     "spine_01",   "spine_02",   "spine_03",   "spine_04",
                                                "spine_05",   "neck_01",    "neck_02",    "head",       "clavicle_l",
                                                "clavicle_r", "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r",
                                                "hand_l",     "hand_r",     "thigh_l",    "thigh_r",    "calf_l",
                                                "calf_r",     "foot_l",     "foot_r",     "ball_l",     "ball_r"};
    return names.contains(n);
}
RenderFrame frame_header(const Snapshot &s, Time camera_at, Time now)
{
    RenderFrame f;
    f.sampled_at=s.sampled;f.camera_at=camera_at;f.generation=s.generation;
    f.snapshot_state=s.state;
    RECT r{};POINT p{};
    if(!s.window||!GetClientRect(s.window,&r)||!ClientToScreen(s.window,&p)){
        f.rejection="game_window_unavailable";return f;
    }
    f.window={reinterpret_cast<uintptr_t>(s.window),p.x,p.y,int(r.right),int(r.bottom),GetDpiForWindow(s.window),
              GetForegroundWindow()==s.window,IsIconic(s.window)!=FALSE};
    if(!s.valid)f.rejection="snapshot_invalid";
    else if(!fresh(s.sampled,now,std::chrono::milliseconds(50)))f.rejection="snapshot_expired";
    else if(!fresh(camera_at,now,std::chrono::milliseconds(50)))f.rejection="camera_expired";
    else if(!gameplay_session_active(s,now))f.rejection="session_unavailable";
    else if(r.right<=0||r.bottom<=0)f.rejection="empty_viewport";
    else f.valid=true;
    return f;
}
} // namespace
void EspFrameHistory::clear()
{
    scenes_.clear();
    cameras_.clear();
}
void EspFrameHistory::update(std::shared_ptr<const Snapshot> scene, const CameraSample &view)
{
    if (!scenes_.empty() &&
        (!same_display_context(*scenes_.back(), *scene) || scene->sampled < scenes_.back()->sampled))
        clear();
    if (!cameras_.empty() && view.camera.engine_time < cameras_.back().camera.engine_time)
        clear();
    if (scenes_.empty() || scene->sampled > scenes_.back()->sampled)
        scenes_.push_back(std::move(scene));
    if (cameras_.empty() || (view.at > cameras_.back().at &&
                            view.camera.engine_time != cameras_.back().camera.engine_time))
        cameras_.push_back(view);
    const auto oldest = scenes_.back()->sampled - display_history_span;
    while (scenes_.size() > 1 && scenes_.front()->sampled < oldest)
        scenes_.pop_front();
    while (cameras_.size() > 1 && cameras_.front().at < oldest)
        cameras_.pop_front();
}
std::optional<EspDisplaySample> EspFrameHistory::select(Time now) const
{
    const auto target_time = now - display_camera_offset;
    const auto following_scene = std::upper_bound(scenes_.begin(), scenes_.end(), target_time, [](Time t, const auto &scene) {
        return t < scene->sampled;
    });
    if (following_scene == scenes_.begin())
        return {};
    auto scene = std::prev(following_scene);
    if (!fresh((*scene)->sampled, target_time, allowable_sample_gap))
    {
        if (following_scene == scenes_.end() || !fresh(target_time, (*following_scene)->sampled, allowable_sample_gap))
            return {};
        scene = following_scene;
    }
    const auto next = std::upper_bound(cameras_.begin(), cameras_.end(), target_time,
                                      [](Time t, const CameraSample &view) { return t < view.at; });
    if (next == cameras_.begin())
        return {};
    const auto &left = *std::prev(next);
    const bool have_left = fresh(left.at, target_time, allowable_sample_gap);
    const bool have_right = next != cameras_.end() && fresh(target_time, next->at, allowable_sample_gap);
    if (!have_left && !have_right)
        return {};
    Camera view = have_left ? left.camera : next->camera;
    if (have_left && have_right && same_projection(left.camera, next->camera))
    {
        const auto &right = next->camera;
        const double alpha = std::chrono::duration<double>(target_time - left.at).count() /
                             std::chrono::duration<double>(next->at - left.at).count();
        auto angle = [alpha](double from, double to) { return from + alpha * std::remainder(to - from, 360.); };
        view.position = left.camera.position + (right.position - left.camera.position) * alpha;
        view.rotation = {angle(view.rotation.x, right.rotation.x), angle(view.rotation.y, right.rotation.y),
                         angle(view.rotation.z, right.rotation.z)};
        view.fov = std::lerp(view.fov, right.fov, alpha);
        view.offset_x = std::lerp(view.offset_x, right.offset_x, alpha);
        view.offset_y = std::lerp(view.offset_y, right.offset_y, alpha);
    }
    auto following = scene != following_scene && following_scene != scenes_.end() &&
        fresh(target_time, (*following_scene)->sampled, allowable_sample_gap) ? *following_scene : nullptr;
    EspDisplaySample result{*scene, view, target_time, std::move(following), {}};
    const auto pose_time = std::max(target_time, (*scene)->sampled);
    for (auto candidate = scene; candidate != scenes_.begin();)
    {
        --candidate;
        if (!fresh((*candidate)->sampled, pose_time, pose_hold))
            break;
        result.pose_candidates.push_back(*candidate);
    }
    return result;
}
void EspPoseHistory::update(std::shared_ptr<const Snapshot> snapshot, Time now)
{
    const bool same_session = latest_ && same_display_context(*latest_, *snapshot);
    if (same_session && snapshot->sampled <= latest_->sampled)
        return;
    if (!same_session || !gameplay_session_active(*snapshot, now))
        poses_.clear();
    latest_ = std::move(snapshot);
    if (!gameplay_session_active(*latest_, now))
        return;
    std::erase_if(poses_, [&](const auto &entry) {
        return !fresh(entry.second.source->sampled, now, pose_hold) ||
               std::none_of(latest_->entities.begin(), latest_->entities.end(), [&](const Entity &e) {
                   return e.id == entry.first && e.alive && e.esp_eligible && !e.self && !e.drone;
               });
    });
    for (const auto &e : latest_->entities)
        // Receipt is recorded after acquisition began. Use the published snapshot's time on the display timeline.
        if (e.id.address && e.mesh && e.asset && e.player_state && e.alive && e.esp_eligible && !e.self && !e.drone &&
            e.pose_valid && fresh(e.pose_at, now, pose_max_age) &&
            fresh(latest_->sampled, e.pose_read_at, 50ms))
            poses_.insert_or_assign(e.id, Pose{latest_, &e});
}
const Entity *EspPoseHistory::recent(const Entity &e, Time now) const
{
    if (!e.alive || !e.esp_eligible || e.self || e.drone)
        return nullptr;
    const auto found = poses_.find(e.id);
    if (found == poses_.end())
        return nullptr;
    const auto &pose = *found->second.entity;
    if (e.mesh != pose.mesh || e.asset != pose.asset || e.player_state != pose.player_state ||
        !fresh(found->second.source->sampled, now, pose_hold) || !fresh(pose.pose_at, now, pose_max_age) ||
        distance_m(e.position, pose.position) > 1.)
        return nullptr;
    return &pose;
}
RenderFrame build_gpu_frame_header(const Snapshot &s)
{
    return frame_header(s, s.camera_at, Clock::now());
}
RenderFrame build_gpu_frame(const Snapshot &s, const Config &raw)
{
    return build_gpu_frame(s, raw, {s.camera, s.camera_at});
}
RenderFrame build_gpu_frame(const Snapshot &s, const Config &raw, const CameraSample &view, const EspPoseHistory *history,
                           const EspDisplaySample *display)
{
    Config c=raw;c.validate();
    const auto now = Clock::now();
    auto f=frame_header(s, view.at, now);
    if(!f.valid)return f;
    const int w=f.window.width,h=f.window.height;
    const auto &scene = display ? *display->scene : s;
    if (!same_display_context(s, scene))
    {
        f.valid = false;
        f.rejection = "display_context_changed";
        return f;
    }
    const auto &camera = display ? display->camera : view.camera;
    const auto scene_time = display ? std::max(display->at, scene.sampled) : now;
    if (display)
    {
        if ((!fresh(scene.sampled, display->at, allowable_sample_gap) &&
             !fresh(display->at, scene.sampled, allowable_sample_gap)) ||
            !fresh(display->at, now, display_camera_offset + allowable_sample_gap))
        {
            f.valid = false;
            f.rejection = "display_sample_expired";
            return f;
        }
        f.display_sample_at = display->at;
    }
    const Snapshot *following = display ? display->following_scene.get() : nullptr;
    const bool interpolate_positions = following && same_display_context(scene, *following) &&
        scene.sampled < display->at && display->at < following->sampled &&
        fresh(display->at, following->sampled, allowable_sample_gap);
    const double position_fraction = interpolate_positions
        ? std::chrono::duration<double>(display->at - scene.sampled).count() /
              std::chrono::duration<double>(following->sampled - scene.sampled).count()
        : 0.;
    const Projection projection(camera, w, h);
    const auto palette = aeris::esp_palette(c.visuals);
    auto segment = [&](Screen a, Screen b, Color color, bool pose = false, bool skeleton = false) {
        if (clip_segment(a, b, w, h))
            f.lines.push_back(
                {0, float(a.x), float(a.y), float(b.x), float(b.y), skeleton ? 1.5f : 1.5f, color, pose, skeleton});
    };
    auto draw_box = [&](double l,double t,double right,double b,Color boxColor,bool pose=false) {
            if (c.box_style == "corner")
            {
                double x = (right - l) * .25, y = (b - t) * .25;
                for (auto v : std::array<std::pair<Screen, Screen>, 8>{{{{l, t}, {l + x, t}},
                                                                        {{l, t}, {l, t + y}},
                                                                        {{right, t}, {right - x, t}},
                                                                        {{right, t}, {right, t + y}},
                                                                        {{l, b}, {l + x, b}},
                                                                        {{l, b}, {l, b - y}},
                                                                        {{right, b}, {right - x, b}},
                                                                        {{right, b}, {right, b - y}}}})
                    segment(v.first, v.second, boxColor, pose);
            }
            else
            {
                segment({l, t}, {right, t}, boxColor, pose);
                segment({right, t}, {right, b}, boxColor, pose);
                segment({right, b}, {l, b}, boxColor, pose);
                segment({l, b}, {l, t}, boxColor, pose);
            }
    };
    const uint32_t cycle = aeris::rgb_cycle(
        uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()));
    if (c.show_fov)
        f.fov_radius = projection.focal_pixels() * std::tan(c.fov * 3.141592653589793 / 360);
    for (const auto &e : scene.entities)
    {
        if ((e.drone && !c.esp_drones) || e.self || !e.alive || !e.esp_eligible)
            continue;
        if (display && std::none_of(s.entities.begin(), s.entities.end(), [&](const auto &current) {
                return same_display_actor(e, current);
            }))
            continue;
        Vec position = e.position;
        if (interpolate_positions)
        {
            const auto next = std::find_if(following->entities.begin(), following->entities.end(),
                                           [&](const auto &candidate) { return same_display_actor(e, candidate); });
            if (next != following->entities.end() && distance_m(position, next->position) <= 2.)
                position = position + (next->position - position) * position_fraction;
        }
        if (!in_distance(camera.position, position, c.esp_distance))
            continue;
        const bool known = e.team >= 0 && s.local_team >= 0, ally = known && e.team == s.local_team;
        // Match Aeris display_eligible: unknown relationship is not hostile.
        if (!known)
            continue;
        if (ally && !c.show_allies)
            continue;
        auto color = [&](bool skeleton) {
            uint32_t value = known ? aeris::esp_color(palette, "team", ally, aeris::EspVisibility::Unknown, skeleton)
                                   : palette.unknown;
            if (known && c.visuals.value(aeris::rgb_setting(ally, skeleton), false))
                value = cycle;
            return rgb(value);
        };
        const auto boxColor = color(false), skeletonColor = color(true);
        std::vector<Screen> bounds;
        const bool fresh_pose = !e.drone && e.pose_valid && fresh(e.pose_at, scene_time, pose_max_age);
        const bool capsule = !e.drone && e.radius > 1 && e.radius < 200 && e.half_height > 1 && e.half_height < 300;
        const Entity *pose = fresh_pose ? &e : nullptr;
        if (!pose && history && !e.drone && (c.skeleton || !capsule))
            pose = history->recent(e, scene_time);
        if (e.drone)
        {
            if (!fresh(e.bounds_at, scene_time, std::chrono::milliseconds(100))) continue;
            for (int x : {-1, 1}) for (int y : {-1, 1}) for (int z : {-1, 1})
            {
                auto q = projection.project(position + Vec{e.bounds_extent.x * x, e.bounds_extent.y * y, e.bounds_extent.z * z});
                if (q) bounds.push_back(*q);
            }
            if (bounds.size() != 8) continue;
        }
        if (pose && (c.skeleton || !capsule))
        {
            const auto root_delta = position - pose->position;
            for (size_t i = 0; i < pose->bones.size() && i < pose->names.size() && i < pose->parents.size(); ++i)
            {
                if (!anatomical(pose->names[i]))
                    continue;
                auto q = projection.project(pose->bones[i] + root_delta);
                if (q && !capsule)
                    bounds.push_back(*q);
                int parent = pose->parents[i];
                if (!c.skeleton || !q || parent < 0 || size_t(parent) >= pose->bones.size() ||
                    size_t(parent) >= pose->names.size() || !anatomical(pose->names[parent]) ||
                    distance_m(pose->bones[i], pose->bones[parent]) > .85)
                    continue;
                auto end = projection.project(pose->bones[parent] + root_delta);
                if (end)
                    segment(*q, *end, skeletonColor, true, true);
            }
        }
        // Use the measured capsule for the box and labels even when a render pose is available.
        // Pose availability can change independently of the player's movement.
        if (capsule)
        {
            bounds.clear();
            for (int x : {-1, 1})
                for (int y : {-1, 1})
                    for (int z : {-1, 1})
                    {
                        auto q = projection.project(position + Vec{e.radius * x, e.radius * y, e.half_height * z});
                        if (q)
                            bounds.push_back(*q);
                    }
            if (bounds.size() != 8)
                bounds.clear();
        }
        if (bounds.size() < 3)
            continue;
        double l = 1e10, t = 1e10, right = -1e10, b = -1e10;
        for (auto q : bounds)
        {
            l = std::min(l, q.x);
            t = std::min(t, q.y);
            right = std::max(right, q.x);
            b = std::max(b, q.y);
        }
        const bool pose_box = pose && !capsule;
        if (pose_box)
        {
            double margin = std::max(2., (b - t) * .05);
            l -= margin;
            right += margin;
            t -= margin;
            b += margin;
        }
        if (right - l <= 0 || b - t <= 0 || right - l > w * 2 || b - t > h * 2 || right < 0 || l > w || b < 0 || t > h)
            continue;
        if (c.box || e.drone)
        {
            draw_box(l,t,right,b,boxColor,pose_box);
        }
        if (c.player_names && !e.drone)
        {
            auto label = e.drone_operator ? std::wstring(L"СЫН ШЛЮХИ") : label_name(e.player_name);
            if (!label.empty())
                f.texts.push_back({0, float((l + right) * .5), float(t - 3), std::move(label),
                                   Color{.92f, .96f, .98f, 1}, true, true, e.drone_operator ? 22.f : 14.f, true});
        }
        if (c.distance || e.drone)
            f.texts.push_back({0, float((l + right) * .5), float(b + 3),
                               std::to_wstring(int(std::lround(distance_m(camera.position, position)))) + L" m",
                               Color{.92f, .96f, .98f, 1}, true, true});
    }
    if(c.esp_drone_crates)for(const auto &crate:scene.drone_crates){
        if(crate.count<=0||!fresh(crate.bounds_at,scene_time,std::chrono::milliseconds(100))||
           !finite(crate.position)||!finite(crate.extent)||crate.extent.x<=0||crate.extent.y<=0||crate.extent.z<=0||
           !in_distance(camera.position,crate.position,c.esp_distance))continue;
        if (display && std::none_of(s.drone_crates.begin(), s.drone_crates.end(), [&](const auto &current) {
                return current.id == crate.id && current.mesh == crate.mesh && current.count > 0;
            }))
            continue;
        double l=1e10,t=1e10,right=-1e10,b=-1e10;unsigned projected=0;
        for(int x:{-1,1})for(int y:{-1,1})for(int z:{-1,1}){
            const auto point=projection.project(crate.position+Vec{crate.extent.x*x,crate.extent.y*y,crate.extent.z*z});
            if(!point)continue;++projected;
            l=std::min(l,point->x);right=std::max(right,point->x);t=std::min(t,point->y);b=std::max(b,point->y);
        }
        if(projected!=8||right-l<=0||b-t<=0||right-l>w*2||b-t>h*2||right<0||l>w||b<0||t>h)continue;
        draw_box(l,t,right,b,rgb(0xF2C66D));
        if(c.distance)f.texts.push_back({0,float((l+right)*.5),float(b+3),
            std::to_wstring(int(std::lround(distance_m(camera.position,crate.position))))+L" m",
            Color{.92f,.96f,.98f,1},true,true});
    }
    return f;
}
} // namespace fpv
