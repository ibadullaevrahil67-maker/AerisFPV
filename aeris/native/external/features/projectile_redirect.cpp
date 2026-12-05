#include "projectile_redirect.h"
#include "long_range_prediction.h"
#include <algorithm>
#include <cmath>
namespace aeris::external {
TimePoint projectile_guidance_deadline(TimePoint ammunition_deadline,double flight) {
    if(!std::isfinite(flight)||flight<=0||flight>10)return ammunition_deadline;
    // Anchored to the original ammunition observation, never the newest pose.
    // Ordinary acquisition stays at 20ms; opt-in guidance gets at most the
    // ORIGINAL predicted flight (capped to one second) beyond that deadline.
    return ammunition_deadline+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(std::min(flight,1.)));
}
bool first_step_observed(const Vec3& initial,const ProjectileMotion& motion,TimePoint now,TimePoint deadline) {
    if(now>=deadline||!fresh(motion.sampled_at,now,std::chrono::milliseconds(4)))return false;
    for(auto value:initial)if(!std::isfinite(value))return false;
    for(auto value:motion.position)if(!std::isfinite(value))return false;
    return initial!=motion.position;
}
bool projectile_event_current(const FeatureState& f,const GameSnapshot& latest,TimePoint now,std::string* rejection) {
    const auto reject=[&](const char* reason){if(rejection)*rejection=reason;return false;};
    if(rejection)rejection->clear();
    if(!f.snapshot||!f.target||!f.aim_solution.stamp.valid||!latest.valid||latest.replay||!latest.local_player||
       !latest.window.focused||latest.window.minimized)return reject("target_context_or_focus_unavailable");
    if(!fresh(latest.timestamp,now,std::chrono::milliseconds(50)))return reject("latest_primary_expired");
    const auto& s=*f.snapshot;
    if(!fresh(s.timestamp,now,std::chrono::milliseconds(50)))return reject("feature_primary_expired");
    if(!s.valid||s.replay||!s.local_player||s.local_player!=latest.local_player||
       s.process_generation!=latest.process_generation||s.world_generation!=latest.world_generation||
       !fresh(s.timestamp,now,std::chrono::milliseconds(50))||!matches(f.aim_solution.stamp,s,*s.local_player,now)||
       f.aim_solution.target!=f.target->id||s.window.hwnd!=latest.window.hwnd||
       s.firing_ray.weapon!=latest.firing_ray.weapon||s.firing_ray.muzzle!=latest.firing_ray.muzzle||
       !latest.ballistics.valid||s.ballistics.speed!=latest.ballistics.speed||s.ballistics.gravity!=latest.ballistics.gravity||
       s.ballistics.air_friction!=latest.ballistics.air_friction||s.ballistics.weapon!=latest.ballistics.weapon||
       s.ballistics.magazine!=latest.ballistics.magazine)return reject("feature_context_or_ammo_changed");
    for(auto id:{*s.local_player,f.aim_solution.target}) {
        const auto current=std::find_if(latest.entities.begin(),latest.entities.end(),[&](const auto& e){return e.id==id;});
        if(current==latest.entities.end()||!current->valid||!current->alive||!fresh(current->fast_at,now,std::chrono::milliseconds(50)))return reject("owner_state_expired_or_changed");
        if(id!=*s.local_player&&(!target_eligible(*current)||!current->aim_pose||!aim_pose_matches(*current->aim_pose,*current,latest,now)))return reject("target_pose_expired_or_changed");
    }
    // Recheck the selected bone against the same visible circle at the write
    // boundary. A target lock cannot keep a target outside the configured FOV.
    GameSnapshot current;current.valid=latest.valid;current.timestamp=latest.timestamp;
    current.camera=latest.camera;current.window=latest.window;
    const auto selected=std::find_if(latest.entities.begin(),latest.entities.end(),[&](const auto& e){return e.id==f.target->id;});
    current.entities.push_back(*selected);
    auto& e=current.entities.front();
    {
        e.head=e.aim_pose->world_bones[0];e.chest=e.aim_pose->world_bones[2];e.bones_at=e.aim_pose->sampled_at;
        if(f.targeting_policy.point==AimPoint::Auto) {
            // Preserve the chosen auto bone, rather than switching at the boundary.
            const auto old=std::find_if(s.entities.begin(),s.entities.end(),[&](const auto& x){return x.id==e.id;});
            e.auto_point.reset();
            if(old!=s.entities.end()&&old->aim_pose)
                for(unsigned bone:{0u,2u})if(old->aim_pose->world_bones[bone]==std::optional<Vec3>{f.target->point})
                    e.auto_point=e.aim_pose->world_bones[bone];
        }
    }
    const auto candidates=Targeting{}.rank(current,f.targeting_policy,now);
    const double w=current.window.width>0?current.window.width:current.camera.center[0]*2;
    const double h=current.window.height>0?current.window.height:current.camera.center[1]*2;
    const double radius=fov_screen_radius(f.targeting_policy.fov_radius_px,w,h);
    if(std::none_of(candidates.begin(),candidates.end(),[&](const auto& t){return t.id==f.target->id&&t.screen_error<=radius;}))return reject("selected_point_outside_fov_or_range");
    // Recoil may change the camera while the selected point stays in the circle.
    // Exact camera identity, mouse receipt and optical zeroing are not required;
    // the projectile uses its own measured world velocity/position.
    return true;
}
std::optional<ProjectilePlan> plan_projectile_redirect(const FeatureState& f,const ProjectileMotion& p,TimePoint now,bool prediction,bool fast_projectile) {
    if(!f.snapshot||!f.target)return {};
    const auto& s=*f.snapshot;const auto& a=f.aim_solution;
    if(!s.valid||s.replay||!s.local_player||!s.ballistics.valid||!a.stamp.valid||a.target!=f.target->id||
       !matches(a.stamp,s,*s.local_player,now)||!fresh(s.timestamp,now,std::chrono::milliseconds(50))||
       !fresh(p.sampled_at,now,std::chrono::milliseconds(4)))return {};
    const auto target=std::find_if(s.entities.begin(),s.entities.end(),[&](const auto& e){return e.id==a.target;});
    if(target==s.entities.end()||!target_eligible(*target)||!target->velocity_valid||!target->aim_pose||
       !aim_pose_matches(*target->aim_pose,*target,s,now))return {};
    for(auto v:{p.position,p.velocity,a.target_point,target->velocity})for(double x:v)if(!std::isfinite(x))return {};
    for(float x:p.inverse)if(!std::isfinite(x))return {};
    // Only rigid inverse transforms are supported; reject scales/singular data.
    for(int i=0;i<3;++i)for(int j=0;j<3;++j) {
        double dot{};for(int k=0;k<3;++k)dot+=double(p.inverse[i*3+k])*p.inverse[j*3+k];
        if(std::abs(dot-(i==j?1.:0.))>0.002)return {};
    }
    const double determinant=p.inverse[0]*(p.inverse[4]*p.inverse[8]-p.inverse[5]*p.inverse[7])-
        p.inverse[3]*(p.inverse[1]*p.inverse[8]-p.inverse[2]*p.inverse[7])+
        p.inverse[6]*(p.inverse[1]*p.inverse[5]-p.inverse[2]*p.inverse[4]);
    if(std::abs(determinant-1.)>0.003)return {};
    const double speed=std::hypot(p.velocity[0],p.velocity[1],p.velocity[2]);
    if(!std::isfinite(speed)||speed<50||speed>3000)return {};
    auto target_point=a.target_point;
    const auto age=std::chrono::duration<double>(now-target->aim_pose->sampled_at).count();
    if(age<0||age>0.05)return {};
    const auto velocity=prediction?target->velocity:Vec3{};
    // Bounded observation transport; never renew the original pose's lease.
    for(int i=0;i<3;++i)target_point[i]+=velocity[i]*age;
    double ahead{};for(int i=0;i<3;++i)ahead+=(target_point[i]-p.position[i])*p.velocity[i];
    if(ahead<=0)return {}; // never pull a projectile back after it passed the target
    // Accelerated mode uses the upper speed already admitted by this channel,
    // never an unbounded/infinite velocity. It is opt-in pending live collision
    // validation; no damage or target-health writes are performed. Recompute
    // interception at the actual requested speed, not the ordinary-speed aim.
    const double output_speed=fast_projectile?3000.:speed;
    // World speed already includes shooter motion; do not add it twice.
    std::array<double,15> input{p.position[0],p.position[1],p.position[2],target_point[0],target_point[1],target_point[2],
        velocity[0],velocity[1],velocity[2],output_speed,s.ballistics.gravity,0,0,0,s.ballistics.air_friction};
    std::array<double,7> solution{};
    if(!solve_projectile_prediction(input.data(),solution.data()))return {};
    Vec3 direction{};for(int i=0;i<3;++i)direction[i]=solution[i+1]-p.position[i];
    const auto length=std::hypot(direction[0],direction[1],direction[2]);
    if(!std::isfinite(length)||length<1e-6)return {};
    ProjectilePlan out;out.flight_seconds=solution[0];out.speed=output_speed;out.target=a.target;
    for(int i=0;i<3;++i)out.impact_point[i]=solution[4+i];
    for(int i=0;i<3;++i)out.speeds[i]=float(direction[i]*output_speed/length);
    // Same multiplication/addition order as the pinned e76340 data path.
    for(int i=0;i<3;++i)out.speeds[3+i]=(out.speeds[1]*p.inverse[3+i]+out.speeds[0]*p.inverse[i])+out.speeds[2]*p.inverse[6+i];
    for(float x:out.speeds)if(!std::isfinite(x))return {};
    return out;
}
void ShotTicket::reset() {seen_.clear();magazine_=0;rounds_=0;armed_at_={};primed_=armed_=false;}
void ShotTicket::ammunition(uintptr_t magazine,uint32_t rounds,TimePoint now,bool eligible) {
    if(!magazine||rounds>100000) {reset();return;}
    if(magazine_!=magazine) {cancel();magazine_=magazine;rounds_=rounds;return;}
    if(rounds!=rounds_) {
        // Single-shot weapons only. A burst observed as one decrement is
        // ambiguous, as are two pending shots before the first was resolved.
        const bool single=rounds_<100000&&rounds+1==rounds_;
        const bool unresolved=armed_&&fresh(armed_at_,now,std::chrono::milliseconds(20));
        if(primed_&&eligible&&single&&!unresolved)armed_=true;else cancel();
        armed_at_=now;rounds_=rounds;
    }
    if(!eligible||(armed_&&!fresh(armed_at_,now,std::chrono::milliseconds(20))))cancel();
}
std::optional<uintptr_t> ShotTicket::select(std::span<const std::pair<uintptr_t,bool>> objects,TimePoint now,
        const std::function<bool(uintptr_t)>& coherent,const std::function<TimePoint()>& completion_time) {
    std::map<uintptr_t,Seen> next;
    std::vector<uintptr_t> candidates;
    for(const auto [address,active]:objects) {
        auto old=seen_.find(address);
        const bool newborn=old==seen_.end()||(!old->second.active&&active);
        Seen state{active,newborn?(primed_?now:TimePoint{}):old->second.born,newborn?false:old->second.consumed};
        next.emplace(address,state);
        if(armed_&&active&&!state.consumed&&state.born>=armed_at_-std::chrono::milliseconds(4)&&
           fresh(state.born,now,std::chrono::milliseconds(20)))candidates.push_back(address);
    }
    seen_=std::move(next);primed_=true;
    if(!armed_)return {};
    if(!fresh(armed_at_,now,std::chrono::milliseconds(20))) {cancel();return {};}
    if(candidates.empty())return {};
    if(candidates.size()!=1) {cancel();return {};}
    // Acquisition may race a mutable motion update. Keep the same unique birth
    // and original ammunition deadline until a coherent sample exists. Once
    // selected, a boundary/write failure still consumes this sole attempt.
    if(coherent&&!coherent(candidates.front()))return {};
    const auto completed=completion_time?completion_time():now;
    if(completed<now||!fresh(armed_at_,completed,std::chrono::milliseconds(20))||
       !fresh(seen_.at(candidates.front()).born,completed,std::chrono::milliseconds(20))) {
        cancel();return {};
    }
    armed_=false;seen_.at(candidates.front()).consumed=true;
    return candidates.front();
}
}
