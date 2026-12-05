#include "snapshot_pipeline.h"
#include "cadence_wait.h"
#include <algorithm>

namespace aeris::external
{
namespace
{
SnapshotPtr empty_snapshot(std::string reason="missing_primary",SnapshotPtr provenance={})
{
    auto result = std::make_shared<GameSnapshot>();
    result->timestamp = Clock::now();
    result->invalid_reason=std::move(reason);
    if(provenance) {
        // An invalid display input contains no usable camera or actors. Keep
        // only its original admission identity/clocks so the renderer can
        // compare a later real publication before hiding its window. This is
        // not a valid frame or an extension of any source measurement lease.
        result->sequence=provenance->sequence;
        result->process_generation=provenance->process_generation;
        result->world_generation=provenance->world_generation;
        result->timestamp=provenance->timestamp;
        result->context_checked_at=provenance->context_checked_at;
        result->camera.identity=provenance->camera.identity;
        result->camera.sampled_at=provenance->camera.sampled_at;
        result->window=provenance->window;result->replay=provenance->replay;
    }
    return result;
}
} // namespace
SnapshotPipeline::SnapshotPipeline(ProviderFactory factory) : factory_(std::move(factory))
{
    configure({});
    configure_visuals({});
    observation_.store(std::make_shared<PipelineObservation>(PipelineObservation{empty_snapshot(),{}}));
    features_.store(std::make_shared<FeatureState>());
}
SnapshotPipeline::~SnapshotPipeline()
{
    stop();
}
void SnapshotPipeline::configure(TargetingConfig config)
{
    config_.store(std::make_shared<const TargetingConfig>(config), std::memory_order_release);
}
void SnapshotPipeline::start(bool automatic_calculation)
{
    stop();
    acquisition_ = std::jthread([this](std::stop_token stop) { acquisition(stop); });
    if(automatic_calculation)calculation_ = std::jthread([this](std::stop_token stop) { calculation(stop); });
}
void SnapshotPipeline::configure_visuals(VisualConfig config)
{
    visual_config_.store(std::make_shared<const VisualConfig>(std::move(config)),std::memory_order_release);
}
void SnapshotPipeline::stop()
{
    acquisition_.request_stop();
    calculation_.request_stop();
    if (acquisition_.joinable())
        acquisition_.join();
    if (calculation_.joinable())
        calculation_.join();
    observation_.store(std::make_shared<PipelineObservation>(PipelineObservation{empty_snapshot(),{}}),std::memory_order_release);
    features_.store(std::make_shared<FeatureState>(), std::memory_order_release);
}
PipelineDiagnostics SnapshotPipeline::diagnostics() const
{
    std::lock_guard lock(diagnostics_mutex_);
    return diagnostics_;
}
ProviderDiagnostics SnapshotPipeline::provider_context() const {
    std::lock_guard lock(diagnostics_mutex_);ProviderDiagnostics result;
    const auto& source=diagnostics_.provider;result.pid=source.pid;result.module_base=source.module_base;
    result.image_size=source.image_size;result.state=source.state;result.snapshot_ms=source.snapshot_ms;return result;
}
RenderFramePtr SnapshotPipeline::render_frame() const {
    auto raw=presentation_snapshot();
    DWORD pid{};
    if(raw&&raw->window.hwnd) GetWindowThreadProcessId(reinterpret_cast<HWND>(raw->window.hwnd),&pid);
    return build_render_frame(std::move(raw),*visual_config_.load(std::memory_order_acquire),Clock::now(),pid);
}
SnapshotPtr SnapshotPipeline::presentation_snapshot() const {
    const auto observation=observation_.load(std::memory_order_acquire);
    if(!observation)return {};
    auto raw=observation->primary;
    const auto calculated=features_.load(std::memory_order_acquire);
    // A preview belongs to exactly the entity/weapon observation used to
    // calculate it. Never graft an old target point onto a newer primary.
    if(raw&&calculated&&calculated->snapshot&&calculated->snapshot->sequence==raw->sequence&&
       calculated->snapshot->process_generation==raw->process_generation&&calculated->snapshot->world_generation==raw->world_generation)
        raw=calculated->snapshot;
    const auto now=Clock::now();
    return compose_presentation_actors(compose_presentation(raw,observation->view,now),observation->actors,now);
}
SnapshotPtr compose_presentation_actors(SnapshotPtr raw,PresentationActorsPtr actors,TimePoint now) {
    if(!raw||!raw->valid||!actors||actors->empty())return raw;
    std::shared_ptr<GameSnapshot> result;
    for(const auto& [id,observation]:*actors) {
        const auto& measured=observation.entity;
        if(id!=measured.id||observation.process_generation!=raw->process_generation||
           observation.world_generation!=raw->world_generation||observation.camera_identity!=raw->camera.identity||
           !fresh(measured.fast_at,now,std::chrono::milliseconds(50)))continue;
        if(observation.vehicle) {
            const auto existing=std::find_if(raw->vehicles.begin(),raw->vehicles.end(),[&](const auto& v){return v.entity.id==id;});
            if(existing==raw->vehicles.end()||existing->entity.type!=measured.type||measured.fast_at<existing->entity.fast_at)continue;
            if(!result)result=std::make_shared<GameSnapshot>(*raw);
            auto& display=result->vehicles[size_t(existing-raw->vehicles.begin())];
            display.entity.valid=measured.valid;display.entity.alive=measured.alive;display.entity.point_valid=measured.point_valid;
            display.entity.position=measured.position;display.entity.fast_at=measured.fast_at;
            display.entity.health=measured.health;display.entity.health_at=measured.health_at;
            // Complete-primary subtype, occupants and relationship/local policy
            // remain authoritative. Damage is an actual separate read, not a
            // renewal of the preceding vehicle measurement.
            display.damage=observation.vehicle_damage;
            continue;
        }
        auto existing=std::find_if(raw->entities.begin(),raw->entities.end(),[&](const auto& e){return e.id==id;});
        if(existing==raw->entities.end()||measured.fast_at<existing->fast_at)continue;
        if(!result)result=std::make_shared<GameSnapshot>(*raw);
        auto& display=result->entities[size_t(existing-raw->entities.begin())];
        // Relationships/local ownership and control geometry remain from the
        // complete primary. Only newly read display data is grafted here.
        display.valid=measured.valid;display.alive=measured.alive;display.point_valid=measured.point_valid;
        display.position=measured.position;display.fast_at=measured.fast_at;
        display.health=measured.health;display.health_at=measured.health_at;
        if(!display.valid||!display.alive) {
            display.skeleton_pose.reset();display.display_skull_pose.reset();display.display_skull_definition.reset();display.display_bounds.reset();continue;
        }
        if(measured.skeleton_pose&&measured.pose_observed_at>=display.pose_observed_at&&
           fresh(measured.pose_observed_at,now,std::chrono::milliseconds(50))&&
           pose_matches(*measured.skeleton_pose,measured,*raw,measured.pose_observed_at)) {
            display.skeleton_definition=measured.skeleton_definition;display.skeleton_pose=measured.skeleton_pose;
            display.pose_observed_at=measured.pose_observed_at;display.bones_at=measured.bones_at;
            display.display_skull_pose=measured.display_skull_pose?measured.display_skull_pose:measured.aim_pose;
            display.display_skull_definition=measured.display_skull_pose?measured.display_skull_definition:measured.aim_definition;
        }
        if(measured.display_bounds&&(!display.display_bounds||
           measured.display_bounds->observed_at>=display.display_bounds->observed_at))
            display.display_bounds=measured.display_bounds;
    }
    return result?result:raw;
}
SnapshotPtr compose_presentation(SnapshotPtr raw,PresentationCameraPtr view,TimePoint now) {
    if(!raw||!view) return raw;
    if(!raw->valid)return raw;
    if(!view->valid)return empty_snapshot("camera_channel_invalid",raw);
    if(view->process_generation!=raw->process_generation||view->world_generation!=raw->world_generation||view->camera.identity!=raw->camera.identity)
        return empty_snapshot("camera_channel_context",raw);
    if(!fresh(view->camera.sampled_at,now,std::chrono::milliseconds(20)))return empty_snapshot("camera_channel_expired",raw);
    if(view->window.hwnd!=raw->window.hwnd||view->window.x!=raw->window.x||view->window.y!=raw->window.y||
       view->window.width!=raw->window.width||view->window.height!=raw->window.height||view->window.dpi!=raw->window.dpi)
        return empty_snapshot("camera_channel_window",raw);
    if(view->camera.sampled_at<raw->camera.sampled_at) return raw;
    auto result=std::make_shared<GameSnapshot>(*raw);result->camera=view->camera;result->window=view->window;
    if(fresh(view->context_checked_at,now,std::chrono::milliseconds(20))&&
       view->context_checked_at>=raw->context_checked_at)
        result->context_checked_at=view->context_checked_at;
    return result;
}
PresentationCameraPtr select_presentation_camera(PresentationCameraPtr previous,PresentationCameraPtr attempt,TimePoint now) {
    if(previous&&attempt&&!attempt->valid&&attempt->retryable&&previous->valid&&
       previous->process_generation==attempt->process_generation&&previous->world_generation==attempt->world_generation&&
       previous->camera.identity==attempt->camera.identity&&fresh(previous->camera.sampled_at,now,std::chrono::milliseconds(20))&&
       previous->window.hwnd==attempt->window.hwnd&&previous->window.x==attempt->window.x&&previous->window.y==attempt->window.y&&
       previous->window.width==attempt->window.width&&previous->window.height==attempt->window.height&&previous->window.dpi==attempt->window.dpi&&
       previous->window.focused==attempt->window.focused&&previous->window.minimized==attempt->window.minimized)return previous;
    return attempt;
}
bool retain_display_pose(EntityState& current,const EntityState& previous,const GameSnapshot& context,TimePoint now) {
    if(current.skeleton_pose||!context.valid||!current.valid||!current.alive||!current.point_valid||
       !previous.valid||!previous.alive||current.id!=previous.id||current.type!=previous.type||
       !current.skeleton_definition||!previous.skeleton_definition||
       current.skeleton_definition->identity!=previous.skeleton_definition->identity||!previous.skeleton_pose)return false;
    const auto receipt=previous.pose_observed_at==TimePoint{}?previous.skeleton_pose->sampled_at:previous.pose_observed_at;
    if(!fresh(receipt,now,std::chrono::milliseconds(50))||!pose_matches(*previous.skeleton_pose,current,context,receipt))return false;
    current.skeleton_pose=previous.skeleton_pose;current.pose_observed_at=receipt;current.bones_at=previous.bones_at;
    current.display_skull_pose=previous.display_skull_pose?previous.display_skull_pose:previous.aim_pose;
    current.display_skull_definition=previous.display_skull_pose?previous.display_skull_definition:previous.aim_definition;
    return true;
}
void SnapshotPipeline::publish_snapshot(SnapshotPtr value) {
    if(!value)return;
    auto view=std::make_shared<PresentationCamera>();view->camera=value->camera;view->window=value->window;
    view->context_checked_at=value->context_checked_at;
    view->process_generation=value->process_generation;view->world_generation=value->world_generation;view->valid=value->valid;
    const auto prior=observation_.load(std::memory_order_acquire);const auto now=Clock::now();
    auto retained=std::make_shared<PresentationActors>();
    if(value->valid&&prior&&prior->primary&&prior->primary->valid&&
       value->process_generation==prior->primary->process_generation&&value->world_generation==prior->primary->world_generation&&
       value->camera.identity==prior->primary->camera.identity) {
        const auto previous=compose_presentation_actors(prior->primary,prior->actors,now);
        for(const auto& owner:value->entities) {
            if(owner.skeleton_pose)continue;
            const auto old=std::find_if(previous->entities.begin(),previous->entities.end(),[&](const auto& e){return e.id==owner.id;});
            auto display=owner;
            if(old!=previous->entities.end()&&retain_display_pose(display,*old,*value,now))
                (*retained)[owner.id]={value->process_generation,value->world_generation,value->camera.identity,std::move(display)};
        }
    }
    // Only the display channel bridges an acquisition gap. Primary/control
    // observations and every pose's original content/receipt clocks are intact.
    observation_.store(std::make_shared<PipelineObservation>(PipelineObservation{std::move(value),std::move(view),std::move(retained)}),std::memory_order_release);
    std::lock_guard lock(diagnostics_mutex_);++diagnostics_.published;
}
void SnapshotPipeline::publish_camera(PresentationCameraPtr view) {
    const auto prior=observation_.load(std::memory_order_acquire);
    if(!prior)return;
    view=select_presentation_camera(prior->view,std::move(view),Clock::now());
    observation_.store(std::make_shared<PipelineObservation>(PipelineObservation{prior->primary,std::move(view),prior->actors}),std::memory_order_release);
}
void SnapshotPipeline::publish_actor(PresentationActorPtr actor) {
    const auto prior=observation_.load(std::memory_order_acquire);
    const auto now=Clock::now();
    if(!prior||!prior->primary||!prior->primary->valid||!prior->view||!prior->view->valid||!actor||
       actor->process_generation!=prior->primary->process_generation||actor->world_generation!=prior->primary->world_generation||
       actor->camera_identity!=prior->primary->camera.identity||actor->camera_identity!=prior->view->camera.identity||
       actor->process_generation!=prior->view->process_generation||actor->world_generation!=prior->view->world_generation||
       !fresh(prior->view->context_checked_at,now,std::chrono::milliseconds(20)))return;
    const bool known=actor->vehicle
        ?std::any_of(prior->primary->vehicles.begin(),prior->primary->vehicles.end(),[&](const auto& v){return v.entity.id==actor->entity.id&&v.entity.type==actor->entity.type;})
        :std::any_of(prior->primary->entities.begin(),prior->primary->entities.end(),[&](const auto& e){return e.id==actor->entity.id;});
    if(!known)return;
    auto actors=prior->actors?std::make_shared<PresentationActors>(*prior->actors):std::make_shared<PresentationActors>();
    const auto previous=actors->find(actor->entity.id);
    if(previous!=actors->end()&&previous->second.entity.fast_at>actor->entity.fast_at)return;
    auto display=*actor;
    if(!display.vehicle) {
        const auto old=std::find_if(prior->primary->entities.begin(),prior->primary->entities.end(),[&](const auto& e){return e.id==display.entity.id;});
        if(previous!=actors->end())retain_display_pose(display.entity,previous->second.entity,*prior->primary,now);
        else if(old!=prior->primary->entities.end())retain_display_pose(display.entity,*old,*prior->primary,now);
    }
    (*actors)[actor->entity.id]=std::move(display);
    observation_.store(std::make_shared<PipelineObservation>(PipelineObservation{prior->primary,prior->view,std::move(actors)}),std::memory_order_release);
    std::lock_guard lock(diagnostics_mutex_);++diagnostics_.presentation_actor_observations;
}
void SnapshotPipeline::acquisition(std::stop_token stop)
{
    // Provider, process handle, RTTI and mutable metadata have exactly one owner.
    // No renderer or feature thread can call into the reader.
    std::unique_ptr<IGameStateProvider> provider;
    CadenceWait cadence;
    {
        std::lock_guard lock(diagnostics_mutex_);
        diagnostics_.reader_high_resolution_timer = cadence.high_resolution();
    }
    TimePoint retry{},next_world{},last_world_started{};
    std::optional<uint32_t> last_world_frame;
    while (!stop.stop_requested())
    {
        const auto started = Clock::now();
        if(provider&&provider->attached()&&started<next_world) {
            bool new_frame=false;
            try {
                auto view=provider->sample_camera();
                new_frame=view&&view->valid&&view->camera.engine_frame&&last_world_frame&&
                    *view->camera.engine_frame!=*last_world_frame&&started-last_world_started>=std::chrono::milliseconds(4);
                publish_camera(std::move(view));
            }
            catch(...) {publish_camera(std::make_shared<PresentationCamera>());
                std::lock_guard lock(diagnostics_mutex_);++diagnostics_.presentation_errors;}
            if(!new_frame) {
                cadence.until(stop,std::max(Clock::now(),std::min(next_world,started+std::chrono::milliseconds(2))));
                continue;
            }
            // The engine advanced before the ordinary 8ms world deadline.
            // Reacquire actual poses now, on the same sole reader owner. No
            // extrapolated bones or old poses receive a newer timestamp.
            std::lock_guard lock(diagnostics_mutex_);++diagnostics_.engine_frame_refreshes;
        }
        SnapshotPtr value;
        bool failed = false;
        try
        {
            if (!provider)
                provider = factory_();
            if (!provider)
                throw std::runtime_error("Provider factory returned null");
            provider->set_presentation_sink([this](PresentationCameraPtr view) {
                publish_camera(std::move(view));
            });
            provider->set_presentation_actor_sink([this](PresentationActorPtr actor) {publish_actor(std::move(actor));});
            provider->set_snapshot_sink([this](SnapshotPtr value) {publish_snapshot(std::move(value));});
            if (!provider->attached() && started >= retry)
            {
                provider->attach();
                // A protected process is present. Avoid continuously opening
                // denied module snapshots; retain recovery after policy changes.
                retry = started + std::chrono::milliseconds(
                    provider->diagnostics().state=="access_denied"?2000:250);
            }
            const auto calculated=features();
            const auto targeting=config_.load(std::memory_order_acquire);
            const auto target=targeting->interior_point&&calculated&&calculated->target&&calculated->snapshot?calculated->target->id:0;
            provider->configure_aim_body(target,target?calculated->snapshot->process_generation:0,target?calculated->snapshot->world_generation:0);
            value = provider->attached() ? provider->read_snapshot() : empty_snapshot();
            if (!value)
                throw std::runtime_error("Provider returned null snapshot");
        }
        catch (...)
        {
            if (provider)
                provider->detach();
            value = empty_snapshot();
            failed = true;
            retry = started + std::chrono::milliseconds(250);
        }
        last_world_frame=value->camera.engine_frame;last_world_started=started;
        publish_snapshot(std::move(value));
        {
            std::lock_guard lock(diagnostics_mutex_);
            if (failed)
                ++diagnostics_.acquisition_errors;
            diagnostics_.acquisition_ms =
                std::chrono::duration<double, std::milli>(Clock::now() - started).count();
            if (provider)
                diagnostics_.provider = provider->diagnostics();
        }
        // Acquisition cadence is independent of presentation. Overruns discard
        // their missed deadline instead of doing a catch-up busy loop.
        next_world=std::max(Clock::now(),started+std::chrono::milliseconds(8));
        cadence.until(stop,std::max(Clock::now(),std::min(next_world,Clock::now()+std::chrono::milliseconds(2))));
    }
    if (provider)
        provider->detach();
}
void SnapshotPipeline::calculation(std::stop_token stop)
{
    FeatureEngine engine;
    CadenceWait cadence;
    {
        std::lock_guard lock(diagnostics_mutex_);
        diagnostics_.feature_high_resolution_timer = cadence.high_resolution();
    }
    while (!stop.stop_requested())
    {
        const auto started = Clock::now();
        FeaturePtr value;
        bool failed = false;
        try
        {
            auto raw=snapshot();
            value = engine.evaluate(raw,
                                    *config_.load(std::memory_order_acquire), started);
        }
        catch (...)
        {
            engine.reset();
            value = std::make_shared<FeatureState>();
            failed = true;
        }
        publish_features(std::move(value),std::chrono::duration<double,std::milli>(Clock::now()-started).count(),failed);
        cadence.until(stop, std::max(Clock::now(), started + std::chrono::milliseconds(4)));
    }
}
void SnapshotPipeline::publish_features(FeaturePtr value,double milliseconds,bool failed) {
    features_.store(std::move(value),std::memory_order_release);
    std::lock_guard lock(diagnostics_mutex_);++diagnostics_.evaluated;
    if(failed)++diagnostics_.feature_errors;diagnostics_.feature_ms=milliseconds;
}
} // namespace aeris::external
