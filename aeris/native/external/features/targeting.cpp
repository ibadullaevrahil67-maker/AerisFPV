#include "targeting.h"
#include <algorithm>
#include <cmath>

extern "C" int echo_runtime_target_metrics(const double *, const double *, unsigned, double *);

namespace aeris::external
{
bool target_eligible(const EntityState &e)
{
    return e.valid && !e.is_local && e.alive && e.side_valid && e.point_valid &&
           e.relationship == Relationship::Hostile;
}
bool display_eligible(const EntityState &e, bool show_allies)
{
    return e.valid && !e.is_local && e.alive && e.side_valid && e.point_valid &&
           (e.relationship == Relationship::Hostile ||
            (show_allies && e.relationship == Relationship::Friendly));
}
std::vector<RankedTarget> Targeting::rank(const GameSnapshot &s, const TargetingConfig &c,
                                          TimePoint now) const
{
    std::vector<RankedTarget> result;
    if (!s.valid || !s.camera.valid || !fresh(s.timestamp, now, std::chrono::milliseconds(50)) ||
        !fresh(s.camera.sampled_at, now, std::chrono::milliseconds(50)))
        return result;
    const auto &camera = s.camera;
    std::array<double, 18> packed{};
    std::copy(camera.position.begin(), camera.position.end(), packed.begin());
    std::copy(camera.right.begin(), camera.right.end(), packed.begin() + 3);
    std::copy(camera.up.begin(), camera.up.end(), packed.begin() + 6);
    std::copy(camera.forward.begin(), camera.forward.end(), packed.begin() + 9);
    packed[12] = camera.center[0];
    packed[13] = camera.center[1];
    packed[14] = camera.tan_half_fov_x;
    packed[15] = camera.tan_half_fov_y;
    packed[16] = s.window.width > 0 ? s.window.width : camera.center[0] * 2;
    packed[17] = s.window.height > 0 ? s.window.height : camera.center[1] * 2;
    for (const auto &e : s.entities)
    {
        if (!target_eligible(e) || !fresh(e.fast_at, now, std::chrono::milliseconds(50)))
            continue;
        // A real animated bone is required. Camera/height fallbacks would change
        // existing Soldier aimPosition semantics. Auto needs the separately
        // migrated skeleton's evaluated auto point, not a new ranking policy.
        const auto point = c.point == AimPoint::Head    ? e.head
                           : c.point == AimPoint::Chest ? e.chest
                                                        : e.auto_point;
        if (!point || !fresh(e.bones_at, now, std::chrono::milliseconds(50)) ||
            (c.visible_only && e.visibility != Visibility::Visible) ||
            (c.visible_only && !fresh(e.visibility_at, now, std::chrono::milliseconds(50))))
            continue;
        std::array<double, 6> row{};
        std::copy(e.position.begin(), e.position.end(), row.begin());
        std::copy(point->begin(), point->end(), row.begin() + 3);
        std::array<double, 3> metrics{};
        if (echo_runtime_target_metrics(packed.data(), row.data(), 1, metrics.data()) != 1 ||
            metrics[0] > c.max_distance)
            continue;
        double score=metrics[1];
        if(c.priority==TargetPriority::Distance)score=metrics[0];
        else if(c.priority==TargetPriority::Health)score=e.health&&fresh(e.health_at,now,std::chrono::milliseconds(50))&&
            std::isfinite(*e.health)&&*e.health>=0&&*e.health<=1?*e.health:2.;
        result.push_back({e.id, *point, score, metrics[0], metrics[2],metrics[1]});
    }
    // Total order independent of discovery order. FOV/eligibility remain filters.
    std::sort(result.begin(), result.end(),[&](const auto& a,const auto& b) {
        if(a.score!=b.score)return a.score<b.score;
        if(c.priority==TargetPriority::Health&&a.score==2.&&b.score==2.&&a.angular_error!=b.angular_error)return a.angular_error<b.angular_error;
        if(a.screen_error!=b.screen_error)return a.screen_error<b.screen_error;
        if(a.distance!=b.distance)return a.distance<b.distance;
        return a.id<b.id;
    });
    return result;
}
std::optional<RankedTarget> Targeting::select(const GameSnapshot &s, const TargetingConfig &c,
                                              TimePoint now)
{
    if(priority_!=c.priority){clear();priority_=c.priority;}
    auto candidates = rank(s, c, now);
    const double width = s.window.width > 0 ? s.window.width : s.camera.center[0] * 2;
    const double height = s.window.height > 0 ? s.window.height : s.camera.center[1] * 2;
    const double radius = fov_screen_radius(c.fov_radius_px,width,height);
    std::erase_if(candidates, [&](const auto &v) { return !(v.screen_error <= radius); });
    if (candidates.empty())
    {
        clear();
        return {};
    }
    auto selected = candidates.front();
    if (current_)
    {
        auto found = std::find_if(candidates.begin(), candidates.end(),
                                  [&](const auto &v) { return v.id == *current_; });
        if (found != candidates.end() &&
            (found->id == selected.id ||
             (c.priority==TargetPriority::Health&&selected.score==2.
                ? found->angular_error-selected.angular_error<=c.switch_threshold
                : found->score-selected.score<=(c.priority==TargetPriority::Distance?std::max(.5,selected.score*.02):c.priority==TargetPriority::Health?.025:c.switch_threshold))))
            selected = *found;
    }
    current_ = selected.id;
    return selected;
}
} // namespace aeris::external
