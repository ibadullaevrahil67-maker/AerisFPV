#include "render_frame.h"
#include "targeting.h"
#include "radar.h"
#include "game/skeleton.h"
#include "game/display_bounds.h"
#include "game/gameplay_session.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>

extern "C" int echo_runtime_project_points(const double*,const double*,unsigned,double*);
namespace aeris::external {
namespace {
constexpr auto max_age=std::chrono::milliseconds(50);
TimePoint context_time(const GameSnapshot& s) {return s.context_checked_at==TimePoint{}?s.timestamp:s.context_checked_at;}
std::optional<TimePoint> display_pose_time(const SkeletonPose& p,const EntityState& e,const GameSnapshot& s,TimePoint now) {
    const auto observed=e.skeleton_pose?e.pose_observed_at:TimePoint{};
    if(observed==TimePoint{})return pose_matches(p,e,s,now)?std::optional{p.sampled_at}:std::nullopt;
    // Display the latest coherently read visual state for at most 50 ms after
    // receipt. Its original content age must have been qualified at that read.
    // The conservative engine-frame bound remains untouched for aiming/writes.
    if(!fresh(observed,now,max_age)||!pose_matches(p,e,s,observed))return {};
    return observed;
}
double distance(Vec3 a,Vec3 b) { return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]); }
bool finite(Vec3 a) { return std::all_of(a.begin(),a.end(),[](double x){return std::isfinite(x);}); }
bool clip_head_endpoint(ScreenPoint& from,const ScreenPoint& to,const ScreenPoint& center,double radius) {
    const double nx=from.x-center.x,ny=from.y-center.y,dx=to.x-from.x,dy=to.y-from.y;
    const double squared=dx*dx+dy*dy,offset=nx*nx+ny*ny-radius*radius,dot=nx*dx+ny*dy;
    if(offset>=0)return true;
    if(squared<=0)return false;
    const double t=(-dot+std::sqrt(dot*dot-squared*offset))/squared;
    if(t>=1)return false;
    from.x+=dx*t;from.y+=dy*t;return true;
}
constexpr Color label{.92f,.96f,.98f,1};
Color rgb(uint32_t v){return {float((v>>16)&255)/255,float((v>>8)&255)/255,float(v&255)/255,1};}
void box(RenderFrame& f,EntityId id,double l,double t,double w,double h,Color c,const std::string& style,bool pose_dependent=false) {
    const float weight=style=="tactical"?3.f:2.f;
    auto line=[&](double x,double y,double x2,double y2){f.lines.push_back({id,float(x),float(y),float(x2),float(y2),weight,c,pose_dependent});};
    if(style=="corner") {
        const double cw=std::max(6.,w*.27),ch=std::max(8.,h*.18);
        line(l,t,l+cw,t);line(l,t,l,t+ch);line(l+w-cw,t+h,l+w,t+h);line(l+w,t+h-ch,l+w,t+h);
    } else {
        line(l,t,l+w,t);line(l,t+h,l+w,t+h);
        if(style!="minimal") {line(l,t,l,t+h);line(l+w,t,l+w,t+h);}
    }
}
}
aeris::EspVisibility display_visibility(const EntityState& e,const GameSnapshot& s,TimePoint now) {
    const auto& v=e.visibility_result;
    if(!s.local_player||!matches(v.stamp,s,*s.local_player,now)||v.target!=e.id||
       !v.geometry_identity||!v.geometry_version||v.geometry_identity!=s.geometry_identity||v.geometry_version!=s.geometry_version)
        return aeris::EspVisibility::Unknown;
    return v.state==Visibility::Visible?aeris::EspVisibility::Visible:v.state==Visibility::Occluded?aeris::EspVisibility::Occluded:aeris::EspVisibility::Unknown;
}
bool valid_pose_bone(const SkeletonPose& p,unsigned i,TimePoint now) {
    return i<p.world_bones.size() && !p.source.empty() && fresh(p.sampled_at,now,max_age) &&
        p.world_bones[i] && finite(p.origin) && finite(*p.world_bones[i]) && distance(*p.world_bones[i],p.origin)<=5;
}
std::optional<ScreenPoint> project(const CameraState& c,Vec3 p,int w,int h) {
    if(!c.valid || w<=0 || h<=0 || c.center[0]<=0 || c.center[1]<=0) return {};
    std::array<double,16> packed{};
    std::copy(c.position.begin(),c.position.end(),packed.begin());
    std::copy(c.right.begin(),c.right.end(),packed.begin()+3);
    std::copy(c.up.begin(),c.up.end(),packed.begin()+6);
    std::copy(c.forward.begin(),c.forward.end(),packed.begin()+9);
    packed[12]=c.center[0];packed[13]=c.center[1];packed[14]=c.tan_half_fov_x;packed[15]=c.tan_half_fov_y;
    std::array<double,5> out{};
    if(!echo_runtime_project_points(packed.data(),p.data(),1,out.data()) || out[4]!=1) return {};
    return ScreenPoint{out[0]*w/(c.center[0]*2),out[1]*h/(c.center[1]*2),out[2],out[3]==1};
}
bool presentable(const RenderFrame& f,TimePoint now) {
    return f.valid && f.window.width>0 && f.window.height>0 && !f.window.minimized &&
        f.window.focused && fresh(f.sampled_at,now,max_age) &&
        std::all_of(f.poses.begin(),f.poses.end(),[&](const auto& p){return fresh(p.sampled_at,now,p.bounds?display_bounds_age:max_age);});
}
bool current_entities(const RenderFrame& f,const GameSnapshot& s,TimePoint now,std::string* rejection) {
    const auto reject=[&](std::string reason) {if(rejection)*rejection=std::move(reason);return false;};
    if(rejection)rejection->clear();
    if(f.visual_config&&f.visual_config->radar.enabled){
        if(!s.local_player)return reject("radar_local_missing");
        const auto local=std::find_if(s.entities.begin(),s.entities.end(),[&](const auto& e){return e.id==*s.local_player&&e.is_local&&e.valid&&e.alive&&fresh(e.fast_at,now,max_age);});
        if(local==s.entities.end())return reject("radar_local_expired");
    }
    if(f.visual_config&&f.visual_config->require_gameplay_session&&!gameplay_session_active(s,now))
        return reject("outside_gameplay");
    if(!s.valid || !s.camera.valid || f.process_generation!=s.process_generation || f.world_generation!=s.world_generation ||
        f.sequence>s.sequence || f.camera_identity!=s.camera.identity || !fresh(context_time(s),now,max_age) || !fresh(s.camera.sampled_at,now,max_age) ||
        f.window.hwnd!=s.window.hwnd || f.window.x!=s.window.x || f.window.y!=s.window.y ||
        f.window.width!=s.window.width || f.window.height!=s.window.height || f.window.dpi!=s.window.dpi) return reject("display_context");
    for(auto id:f.owners) {
        auto e=std::find_if(s.entities.begin(),s.entities.end(),[&](const auto& e){return e.id==id;});
        if(e!=s.entities.end()) {
            if(!e->valid || !e->alive || !e->point_valid)return reject("owner_invalid:"+std::to_string(id));
            if(!fresh(e->fast_at,now,max_age))return reject("owner_age:"+std::to_string(id));
        } else {
            auto v=std::find_if(s.vehicles.begin(),s.vehicles.end(),[&](const auto& v){return v.entity.id==id;});
            if(v==s.vehicles.end())return reject("vehicle_missing:"+std::to_string(id));
            if(!v->entity.valid || !v->entity.alive || !v->entity.point_valid)return reject("vehicle_owner_invalid:"+std::to_string(id));
            if(!fresh(v->entity.fast_at,now,max_age))return reject("vehicle_owner_age:"+std::to_string(id));
            if(v->damage && (!std::isfinite(*v->damage) || *v->damage>=1))return reject("vehicle_destroyed:"+std::to_string(id));
        }
    }
    for(const auto& pose:f.poses) {
        if(!fresh(pose.sampled_at,now,pose.bounds?display_bounds_age:max_age)) return reject("drawn_pose_age:"+std::to_string(pose.entity));
        auto e=std::find_if(s.entities.begin(),s.entities.end(),[&](const auto& e){return e.id==pose.entity;});
        if(e==s.entities.end())return reject("pose_owner_missing:"+std::to_string(pose.entity));
        if(pose.bounds) {
            if(!e->display_bounds||!display_bounds_match(*e->display_bounds,*e,s,now)||pose.definition!=e->display_bounds->definition)
                return reject("latest_bounds_age_or_identity:"+std::to_string(pose.entity));
            continue;
        }
        const auto& p=pose.head?(e->display_skull_pose?e->display_skull_pose:e->aim_pose):pose.aim?e->aim_pose:e->skeleton_pose;
        if(!p)return reject("latest_pose_missing:"+std::to_string(pose.entity));
        const auto receipt=e->skeleton_pose?display_pose_time(*e->skeleton_pose,*e,s,now):std::nullopt;
        if(!(pose.head?(receipt&&display_head_pose(*e,s,*receipt)):
            pose.aim?aim_pose_matches(*p,*e,s,now):display_pose_time(*p,*e,s,now).has_value()))return reject("latest_pose_age_or_identity:"+std::to_string(pose.entity));
        if(p->definition_identity!=pose.definition)return reject("pose_definition_changed:"+std::to_string(pose.entity));
    }
    return true;
}
RenderFramePtr filter_current_entities(RenderFramePtr frame,const GameSnapshot& s,TimePoint now,bool removal_only) {
    if(!frame) return {};
    // Keep the original strict checker as the publication fence. Context is
    // checked separately before selectively discarding invalid owner geometry.
    RenderFrame context;context.process_generation=frame->process_generation;context.world_generation=frame->world_generation;
    context.visual_config=frame->visual_config;
    context.sequence=frame->sequence;context.camera_identity=frame->camera_identity;context.window=frame->window;
    if(!current_entities(context,s,now)) return {};
    // A later real context can keep the same actors valid while the previously
    // drawn frame's own context deadline expires. Rebuild that frame as well;
    // never return it only because its owners still pass their checks.
    if(current_entities(*frame,s,now)&&presentable(*frame,now)) return frame;
    // A pose-derived box cannot survive loss of that pose. Rebuild the whole
    // owner from the current publication, including its explicit box-only
    // fallback, rather than mixing old pose extents with new entity state.
    if(frame->visual_config&&!removal_only)return build_render_frame(std::make_shared<GameSnapshot>(s),*frame->visual_config,now,frame->window_pid);
    auto result=std::make_shared<RenderFrame>(*frame);
    if(frame->audit_source)result->audit_source=std::make_shared<GameSnapshot>(s);
    std::unordered_set<EntityId> invalid_owners,invalid_poses;
    for(auto id:frame->owners) {
        auto owner=context;owner.owners={id};
        if(!current_entities(owner,s,now)) invalid_owners.insert(id);
    }
    for(const auto& stamp:frame->poses) {
        auto pose=context;pose.poses={stamp};
        if(!current_entities(pose,s,now)) invalid_poses.insert(stamp.entity);
    }
    std::erase_if(result->lines,[&](const auto& line){return invalid_owners.contains(line.entity)||
        (line.pose_dependent&&invalid_poses.contains(line.entity));});
    std::erase_if(result->texts,[&](const auto& text){return invalid_owners.contains(text.entity)||
        (frame->visual_config&&invalid_poses.contains(text.entity));});
    std::erase_if(result->owners,[&](auto id){return invalid_owners.contains(id);});
    std::erase_if(result->poses,[&](const auto& pose){return invalid_owners.contains(pose.entity)||invalid_poses.contains(pose.entity);});
    if(frame->visual_config&&!invalid_poses.empty()) {
        // Preserve a current position-only box for a living owner whose pose
        // expired. Rebuild just that owner's fallback; never reintroduce its
        // bones or actors already removed from this submission.
        auto fallback_source=std::make_shared<GameSnapshot>(s);
        fallback_source->camera=frame->camera;fallback_source->window=frame->window;
        std::erase_if(fallback_source->entities,[&](const auto& e){return
            !invalid_poses.contains(e.id)||invalid_owners.contains(e.id);});
        fallback_source->vehicles.clear();
        for(auto& e:fallback_source->entities) {
            e.skeleton_pose.reset();e.aim_pose.reset();e.bones.fill(std::nullopt);e.bones_at={};e.pose_observed_at={};
        }
        auto policy=*frame->visual_config;
        policy.radar.enabled=false;
        policy.skeleton=policy.direction_preview=policy.vehicles=policy.show_fov=policy.menu_visible=policy.diagnostic_text=false;
        auto fallback=build_render_frame(fallback_source,policy,now,frame->window_pid);
        std::erase_if(result->owners,[&](auto id){return invalid_poses.contains(id);});
        result->owners.insert(result->owners.end(),fallback->owners.begin(),fallback->owners.end());
        result->lines.insert(result->lines.end(),fallback->lines.begin(),fallback->lines.end());
        result->texts.insert(result->texts.end(),fallback->texts.begin(),fallback->texts.end());
        result->poses.insert(result->poses.end(),fallback->poses.begin(),fallback->poses.end());
    }
    result->players=std::count_if(result->owners.begin(),result->owners.end(),[&](auto id){return
        std::any_of(s.entities.begin(),s.entities.end(),[&](const auto& e){return e.id==id;});});
    result->vehicles=result->owners.size()-result->players;
    if(!current_entities(*result,s,now)) return {};
    return result;
}
RenderFramePtr build_render_frame(SnapshotPtr s,const VisualConfig& c,TimePoint now,unsigned pid) {
    auto f=std::make_shared<RenderFrame>(); f->built_at=now;
    f->visual_config=std::make_shared<const VisualConfig>(c);
    if(!s) return f;
    if(c.display_audit)f->audit_source=s;
    f->sequence=s->sequence;f->process_generation=s->process_generation;f->world_generation=s->world_generation;
    f->camera_identity=s->camera.identity;
    f->camera=s->camera;
    f->window=s->window;f->window_pid=pid;f->sampled_at=context_time(*s);f->replay=s->replay;
    if(c.require_gameplay_session&&!gameplay_session_active(*s,now)) {
        f->rejection_reason="outside_gameplay";return f;
    }
    if(!s->valid || !s->camera.valid || !fresh(context_time(*s),now,max_age) ||
       !fresh(s->camera.sampled_at,now,max_age)) {
        ++f->stale_rejects;
        f->rejection_reason=!s->valid?(s->invalid_reason.empty()?"invalid_primary":s->invalid_reason):
            !s->camera.valid?"invalid_camera":!fresh(context_time(*s),now,max_age)?"expired_primary":"expired_camera";
        return f;
    }
    const int w=s->window.width,h=s->window.height;
    if(w<1 || h<1 || w>16384 || h>16384) {f->rejection_reason="invalid_viewport";return f;}
    f->valid=true;
    append_radar(*f,*s,c.radar,now);
    if(c.show_fov) f->fov_radius=fov_screen_radius(c.fov_radius,w,h);
    if(c.menu_visible) f->menu=c.menu;
    std::vector<const EntityState*> actors;
    for(const auto& e:s->entities) if(display_eligible(e,c.allies) && finite(e.position) &&
        distance(e.position,s->camera.position)<=c.max_distance) actors.push_back(&e);
    std::sort(actors.begin(),actors.end(),[&](auto a,auto b){
        auto da=distance(a->position,s->camera.position),db=distance(b->position,s->camera.position);
        return da!=db?da<db:a->id<b->id;
    });
    if(actors.size()>50) actors.resize(50);
    for(auto e:actors) {
        if(!fresh(e->fast_at,now,max_age)) {++f->stale_rejects;continue;}
        const auto visibility=display_visibility(*e,*s,now);
        const bool friendly=e->relationship==Relationship::Friendly;
        const auto cycle=aeris::rgb_cycle(uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()));
        const Color color=rgb((friendly?c.friendly_rgb_box:c.rgb_box)?cycle:aeris::esp_color(c.palette,c.box_color_mode,friendly,visibility,false));
        const Color skeleton_color=rgb((friendly?c.friendly_rgb_skeleton:c.rgb_skeleton)?cycle:aeris::esp_color(c.palette,c.skeleton_color_mode,friendly,visibility,true));
        // The box, distance anchor and skeleton must use the same render root.
        // Simulation origin remains the explicit box-only fallback when the
        // real pose is unavailable; it never supplies anatomical bones.
        const auto shown_pose=e->skeleton_pose?display_pose_time(*e->skeleton_pose,*e,*s,now):std::nullopt;
        const auto skull=shown_pose?display_head_pose(*e,*s,*shown_pose):nullptr;
        const bool shown_bounds=e->display_bounds&&display_bounds_match(*e->display_bounds,*e,*s,now);
        const auto anchor=shown_pose
            ?e->skeleton_pose->origin:e->position;
        auto feet=project(s->camera,anchor,w,h);
        // Exact legacy fallback extent: a display box, never an anatomical bone.
        auto top_world=anchor;top_world[1]+=1.8;
        auto head=project(s->camera,top_world,w,h);
        bool drawn=false;
        bool box_pose=false;
        if(c.box&&(e->display_bounds?shown_bounds:shown_pose.has_value())) {
            std::vector<ScreenPoint> points;
            if(shown_bounds) {
                const auto current_bounds=shown_pose?measure_display_bounds(*e,*s):std::nullopt;
                const auto& bounds=current_bounds?*current_bounds:*e->display_bounds;
                for(unsigned corner=0;corner<8;++corner) {
                    auto point=anchor;
                    for(unsigned axis=0;axis<3;++axis)point[axis]+=(corner&(1u<<axis))?bounds.maximum[axis]:bounds.minimum[axis];
                    if(auto p=project(s->camera,point,w,h))points.push_back(*p);
                }
            } else {
                const auto& pose=*e->skeleton_pose;
                for(unsigned i=0;i<pose.world_bones.size();++i)if(valid_pose_bone(pose,i,*shown_pose)) {
                    if(auto p=project(s->camera,*pose.world_bones[i],w,h))points.push_back(*p);
                }
                if(auto outline=display_head(pose,skull)) {
                    auto center=project(s->camera,outline->center,w,h);auto edge=outline->center;
                    for(unsigned axis=0;axis<3;++axis)edge[axis]+=s->camera.up[axis]*outline->radius;
                    auto projected_edge=project(s->camera,edge,w,h);
                    if(center&&projected_edge) {
                        const double radius=std::hypot(center->x-projected_edge->x,center->y-projected_edge->y);
                        points.push_back({center->x-radius,center->y-radius,center->depth,center->inside});
                        points.push_back({center->x+radius,center->y+radius,center->depth,center->inside});
                    }
                }
            }
            if(points.size()>=2&&std::any_of(points.begin(),points.end(),[](const auto& p){return p.inside;})) {
                if(feet)points.push_back(*feet);
                double left=points.front().x,right=left,top=points.front().y,bottom=top;
                for(const auto& p:points) {left=std::min(left,p.x);right=std::max(right,p.x);top=std::min(top,p.y);bottom=std::max(bottom,p.y);}
                // Independent outward integer rounding changed a rigid body's
                // apparent width/height as it crossed a fractional pixel. D2D
                // accepts subpixel edges; keep the measured projected extent.
                const auto bw=std::max(12.,right-left),bh=std::max(24.,bottom-top);
                box(*f,e->id,(left+right-bw)*.5,(top+bottom-bh)*.5,bw,bh,color,c.style,true);
                if(shown_bounds)f->poses.push_back({e->id,e->display_bounds->definition,e->display_bounds->observed_at,false,true});
                else f->poses.push_back({e->id,e->skeleton_pose->definition_identity,*shown_pose});
                box_pose=drawn=true;
            }
        }
        if(c.box && !box_pose && !e->display_bounds && feet && head && (feet->inside || head->inside)) {
            const double t=std::min(feet->y,head->y),bottom=std::max(feet->y,head->y);
            const double bh=std::clamp(bottom-t,24.,1024.),bw=std::clamp(bh*.38,12.,500.);
            const double center=(feet->x+head->x)*.5;
            box(*f,e->id,center-bw*.5,t,bw,bh,color,c.style);drawn=true;
        } else if(c.box&&!box_pose) ++f->projection_rejects;
        if(c.distance && feet && feet->inside) {
            f->texts.push_back({e->id,float(feet->x),
                float(std::clamp(feet->y+6,0.,std::max(0.,h-16.))),
                std::to_wstring(int(std::round(distance(anchor,s->camera.position))))+L"m",{1,1,1,1},true,true});drawn=true;
        }
        if(c.skeleton) {
            const auto before=f->lines.size();
            // Schema-1 recordings have world bones but no explicit Pose object.
            // Migrate their supplied data; there is no generated/live fallback.
            SkeletonPose legacy{0,e->position,e->bones,e->bones_at,"recorded-world-bones"};
            legacy.entity=e->id;legacy.process_generation=s->process_generation;
            legacy.world_generation=s->world_generation;legacy.valid=s->replay;
            const auto& p=e->skeleton_pose?*e->skeleton_pose:legacy;
            const auto displayed=display_pose_time(p,*e,*s,now);
            if(!displayed) ++f->stale_pose_rejects;
            if(!displayed) {++f->skeleton_rejects;++f->pose_generation_rejects;}
            else {
              std::optional<std::pair<ScreenPoint,double>> head_circle;
              if(valid_pose_bone(p,0,*displayed)&&valid_pose_bone(p,1,*displayed)&&
                 (!p.world_bones[2]||valid_pose_bone(p,2,*displayed)))if(auto outline=display_head(p,skull)) {
                  auto center=project(s->camera,outline->center,w,h);auto edge=outline->center;
                  for(unsigned axis=0;axis<3;++axis)edge[axis]+=s->camera.up[axis]*outline->radius;
                  auto tip=project(s->camera,edge,w,h);
                  if(center&&tip) {
                      const auto radius=std::hypot(center->x-tip->x,center->y-tip->y);
                      if(std::isfinite(radius)&&radius>0&&radius<std::max(w,h)*.1)head_circle=std::pair{*center,radius};
                  }
              }
              // The engine neck can be inside the head outline. A display-only
              // collar junction lies between the exposed neck and shoulder
              // midpoint, keeping both shoulders separate from the head stem.
              std::array<std::optional<Vec3>,17> joints{};
              std::copy(p.world_bones.begin(),p.world_bones.end(),joints.begin());
              std::optional<ScreenPoint> collar;
              if(valid_pose_bone(p,1,*displayed)&&valid_pose_bone(p,4,*displayed)&&valid_pose_bone(p,7,*displayed)) {
                  Vec3 midpoint{},junction{};
                  for(unsigned axis=0;axis<3;++axis) {
                      midpoint[axis]=((*joints[4])[axis]+(*joints[7])[axis])*.5;
                      junction[axis]=((*joints[1])[axis]+midpoint[axis])*.5;
                  }
                  auto neck=project(s->camera,*joints[1],w,h),shoulders=project(s->camera,midpoint,w,h);
                  if(neck&&shoulders&&(!head_circle||clip_head_endpoint(*neck,*shoulders,head_circle->first,head_circle->second))) {
                      ScreenPoint point{(neck->x+shoulders->x)*.5,(neck->y+shoulders->y)*.5,(neck->depth+shoulders->depth)*.5};
                      point.inside=point.x>=0&&point.x<=w&&point.y>=0&&point.y<=h;
                      if(!head_circle||std::hypot(point.x-head_circle->first.x,point.y-head_circle->first.y)>head_circle->second) {
                          collar=point;joints[16]=junction;
                      }
                  }
              }
              std::vector<std::array<unsigned,2>> links(skeleton_links.begin()+1,skeleton_links.end());
              std::erase_if(links,[](const auto& link){return link==std::array<unsigned,2>{2,4}||link==std::array<unsigned,2>{2,7};});
              if(collar) {
                  std::erase(links,std::array<unsigned,2>{1,2});
                  links.insert(links.begin(),{{1,16},{16,2},{16,4},{16,7}});
              }
              const auto valid_joint=[&](unsigned i){return i==16?collar.has_value():valid_pose_bone(p,i,*displayed);};
              const auto screen_joint=[&](unsigned i){return i==16?collar:project(s->camera,*joints[i],w,h);};
              for(auto link:links) {
                if(!valid_joint(link[0]) || !valid_joint(link[1])) {++f->skeleton_rejects;continue;}
                double length=distance(*joints[link[0]],*joints[link[1]]);
                if(length<.015 || length>1.5) {++f->skeleton_rejects;continue;}
                auto a=screen_joint(link[0]),b=screen_joint(link[1]);
                if(!a || !b || (!a->inside && !b->inside) || std::hypot(a->x-b->x,a->y-b->y)>std::max(w,h)*.3) {++f->projection_rejects;continue;}
                // A neck joint can project inside the head outline. Trim the
                // torso line at the circle rather than drawing into its face.
                if(head_circle&&(link[0]==1||link[1]==1)) {
                    auto& neck=link[0]==1?*a:*b;const auto& torso=link[0]==1?*b:*a;
                    if(!clip_head_endpoint(neck,torso,head_circle->first,head_circle->second))continue;
                }
                f->lines.push_back({e->id,float(a->x),float(a->y),float(b->x),float(b->y),3.4f,skeleton_color,true,true});drawn=true;
              }
            }
            if(displayed&&valid_pose_bone(p,0,*displayed)&&valid_pose_bone(p,1,*displayed)&&(!p.world_bones[2]||valid_pose_bone(p,2,*displayed))) {
                if(auto outline=display_head(p,skull)) {
                    auto center=project(s->camera,outline->center,w,h),neck=project(s->camera,*p.world_bones[1],w,h);
                    auto edge=outline->center;for(unsigned axis=0;axis<3;++axis)edge[axis]+=s->camera.up[axis]*outline->radius;
                    auto projected_edge=project(s->camera,edge,w,h);
                    if(center&&neck&&projected_edge&&(center->inside||neck->inside)) {
                        const double radius=std::hypot(center->x-projected_edge->x,center->y-projected_edge->y);
                        if(std::isfinite(radius)&&radius>0&&radius<std::max(w,h)*.1) {
                            auto line=[&](double x,double y,double x2,double y2){f->lines.push_back({e->id,float(x),float(y),float(x2),float(y2),3.4f,skeleton_color,true,true});};
                            constexpr unsigned segments=32;constexpr double tau=6.283185307179586;
                            for(unsigned i=0;i<segments;++i)line(center->x+radius*std::cos(tau*i/segments),center->y+radius*std::sin(tau*i/segments),
                                center->x+radius*std::cos(tau*(i+1)/segments),center->y+radius*std::sin(tau*(i+1)/segments));
                            const double gap=std::hypot(neck->x-center->x,neck->y-center->y);
                            if(gap>radius)line(neck->x,neck->y,center->x+(neck->x-center->x)*radius/gap,center->y+(neck->y-center->y)*radius/gap);
                            drawn=true;
                        }
                    }
                }
            }
            if(f->lines.size()!=before&&(!box_pose||shown_bounds)) f->poses.push_back({e->id,p.definition_identity,*displayed});
            if(skull&&f->lines.size()!=before)f->poses.push_back({e->id,skull->definition_identity,*displayed,false,false,true});
        }
        if(skull&&box_pose&&!c.skeleton)f->poses.push_back({e->id,skull->definition_identity,*shown_pose,false,false,true});
        if(drawn) {++f->players;f->owners.push_back(e->id);}
    }
    if(c.vehicles) for(const auto& v:s->vehicles) {
        const auto& e=v.entity;
        if(!e.valid || !e.alive || !e.point_valid || e.is_local || e.relationship==Relationship::Self ||
           (e.relationship==Relationship::Friendly && !c.allies) || !finite(e.position) ||
           (v.damage && (!std::isfinite(*v.damage) || *v.damage>=1)) || distance(e.position,s->camera.position)>c.max_distance) continue;
        if(!fresh(e.fast_at,now,max_age)) {++f->stale_rejects;continue;}
        if(v.subtype!="CAR" && v.subtype!="TANK" && v.subtype!="AIR" && v.subtype!="BOAT") continue;
        auto p=project(s->camera,e.position,w,h);
        if(!p || !p->inside) {++f->projection_rejects;continue;}
        if(f->vehicles>=50) break;
        f->texts.push_back({e.id,float(p->x),
            float(std::clamp(p->y-30,0.,std::max(0.,h-20.))),std::wstring(v.subtype.begin(),v.subtype.end()),label,true,true});
        ++f->vehicles;
        f->owners.push_back(e.id);
    }
    if(c.direction_preview&&s->local_player&&matches(s->direction_preview.stamp,*s,*s->local_player,now)) {
        const auto& aim=s->direction_preview;
        const auto target=std::find_if(s->entities.begin(),s->entities.end(),[&](const auto& e){return e.id==aim.target;});
        if(target!=s->entities.end()&&target_eligible(*target)&&target->aim_pose&&aim_pose_matches(*target->aim_pose,*target,*s,now)) {
            if(auto p=project(s->camera,aim.predicted_point,w,h);p&&p->inside) {
                const Color preview{.2f,.8f,1.f,1.f};
                f->lines.push_back({target->id,float(p->x-6),float(p->y),float(p->x+6),float(p->y),2,preview,true});
                f->lines.push_back({target->id,float(p->x),float(p->y-6),float(p->x),float(p->y+6),2,preview,true});
                f->texts.push_back({target->id,float(p->x+10),float(p->y),L"Direction preview",preview});
                if(std::find(f->owners.begin(),f->owners.end(),target->id)==f->owners.end()) {f->owners.push_back(target->id);++f->players;}
                f->poses.push_back({target->id,target->aim_pose->definition_identity,target->aim_pose->sampled_at,true});
            }
        }
    }
    if(c.direction_preview)f->texts.push_back({0,12,30,L"Direction preview / camera input disabled",label});
    if(c.diagnostic_text) f->texts.push_back({0,12,12,L"AERIS external / frame "+std::to_wstring(f->sequence),label});
    return f;
}
RenderFramePtr refresh_render_frame(RenderFramePtr frame,SnapshotPtr current,TimePoint now) {
    if(!frame||!current) return {};
    RenderFrame context;context.sequence=frame->sequence;context.process_generation=frame->process_generation;
    context.visual_config=frame->visual_config;
    context.world_generation=frame->world_generation;context.camera_identity=frame->camera_identity;context.window=frame->window;
    if(!current_entities(context,*current,now)) return {};
    if(frame->visual_config&&(current->sequence!=frame->sequence||current->camera.sampled_at!=frame->camera.sampled_at))
        return build_render_frame(std::move(current),*frame->visual_config,now,frame->window_pid);
    return filter_current_entities(std::move(frame),*current,now);
}
RenderFramePtr latch_render_frame(RenderFramePtr frame,const std::function<SnapshotPtr()>& source,TimePoint& now) {
    if(!source)return frame;
    if(!frame)return {};
    auto observation=latch_render_snapshot(*frame,source,now);
    return refresh_render_frame(std::move(frame),std::move(observation),now);
}
SnapshotPtr latch_render_snapshot(const RenderFrame& frame,const std::function<SnapshotPtr()>& source,
        TimePoint& now,const std::function<TimePoint()>& clock) {
    auto observation=source?source():SnapshotPtr{};now=std::max(now,clock());
    if(!observation||observation->valid||observation->replay||
       observation->invalid_reason!="camera_channel_expired"||
       observation->process_generation!=frame.process_generation||observation->world_generation!=frame.world_generation||
       observation->sequence<frame.sequence||observation->camera.identity!=frame.camera_identity||
       observation->window.hwnd!=frame.window.hwnd||observation->window.x!=frame.window.x||observation->window.y!=frame.window.y||
       observation->window.width!=frame.window.width||observation->window.height!=frame.window.height||
       observation->window.dpi!=frame.window.dpi||!observation->window.focused||observation->window.minimized)return observation;
    auto newer=source();now=std::max(now,clock());
    RenderFrame context;context.sequence=observation->sequence;context.process_generation=frame.process_generation;
    context.visual_config=frame.visual_config;
    context.world_generation=frame.world_generation;context.camera_identity=frame.camera_identity;context.window=frame.window;
    if(newer&&!newer->replay&&newer->window.focused&&!newer->window.minimized&&current_entities(context,*newer,now))return newer;
    return observation;
}
RenderFramePtr recover_render_input(RenderFramePtr frame,const std::function<SnapshotPtr()>& source,TimePoint& now) {
    if(!frame||frame->valid||frame->replay||!frame->visual_config||!source)return frame;
    // A producer can replace an expired observation between frame construction
    // and the renderer's admission check. Try that actual publication before
    // hiding the OS window. The latch enforces the original process/world/
    // camera/window identity and measurement deadlines; no old stamp changes.
    auto recovered=latch_render_frame(frame,source,now);
    return recovered&&recovered->valid&&!recovered->replay&&presentable(*recovered,now)?recovered:frame;
}
RenderSubmission draw_current_frame(RenderFramePtr frame,const std::function<SnapshotPtr()>& source,
        const std::function<void(const RenderFrame&)>& draw,const std::function<TimePoint()>& clock) {
    RenderSubmission result;
    const auto filter=[&](RenderFramePtr value,bool removal_only=false,bool reproject=false) {
        auto now=clock();
        const auto current=source&&value?latch_render_snapshot(*value,source,now,clock):SnapshotPtr{};
        if(source) {
            if(!current||current->replay||!current->window.focused||current->window.minimized)return RenderFramePtr{};
            std::string reason;
            if(value&&!current_entities(*value,*current,now,&reason))++result.rebuild_reasons[reason];
            if(reproject&&value&&value->visual_config&&
               (value->sequence!=current->sequence||value->camera.sampled_at!=current->camera.sampled_at)) {
                if(value->camera.sampled_at!=current->camera.sampled_at)++result.rebuild_reasons["camera_updated"];
                value=refresh_render_frame(std::move(value),current,now);
            } else value=filter_current_entities(std::move(value),*current,now,removal_only);
        }
        return value&&presentable(*value,now)?value:RenderFramePtr{};
    };
    frame=filter(std::move(frame),false,true);
    if(!frame) {result.rejection="context_before_draw";return result;}
    const bool had_world_geometry=!frame->owners.empty();
    // First allow a normal reprojection/fallback rebuild. If many independent
    // pose deadlines cross during drawing, stop adding geometry to this
    // submission and only remove the invalid owners/poses. The remaining
    // constraint count is a finite work bound: each further redraw must remove
    // at least one constraint, and valid neighbours are never cleared wholesale.
    unsigned prune_budget=0;
    for(unsigned attempt=0;;++attempt) {
        draw(*frame);
        if(attempt==2)prune_budget=unsigned(frame->owners.size()+frame->poses.size());
        // One late reprojection closes the gap between latching and drawing.
        // Continuous camera publications cannot cause an unbounded redraw loop;
        // later passes still enforce every owner, pose and context deadline.
        auto verified=filter(frame,attempt>=2,attempt==0);
        if(!verified) {result.rejection="context_after_draw";return result;}
        if(verified==frame) {
            result.screen_only=had_world_geometry&&frame->owners.empty();
            result.frame=std::move(frame);return result;
        }
        if(attempt>=2) {
            const auto before=frame->owners.size()+frame->poses.size();
            const auto after=verified->owners.size()+verified->poses.size();
            if(after>=before||!prune_budget) {result.rejection="pruning_did_not_progress";return result;}
            --prune_budget;
        }
        frame=std::move(verified);++result.redraws;
    }
}
}
