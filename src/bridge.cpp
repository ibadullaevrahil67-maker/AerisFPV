#include "bridge.h"
#include "component_guard.h"
#include "embedded.h"
#include "teleport.h"
#include "effects_recovery.h"
#include <frida-core.h>
#include <sstream>
#include <stdexcept>
#include <thread>
namespace fpv
{
static std::string address(uintptr_t p)
{
    std::ostringstream o;
    o << "0x" << std::hex << p;
    return o.str();
}
struct Bridge::Impl
{
    Log &log;
    FridaDeviceManager *manager{};
    FridaDevice *device{};
    FridaSession *session{};
    FridaScript *script{};
    bool ready{}, safe{}, detached{}, stopping{};
    uint64_t generation{};
    DWORD pid{};
    Json state = {{"state", "inactive"}};
    Json drone = nullptr;
    std::optional<TeleportRequest> pending;
    bool teleport_dispatched{};
    Json teleport_state = Json::object();
    Time teleport_observe_until{};
    Time last_stop{}, last_heartbeat{};
    struct Callbacks {ComponentInbox<Json> inbox;std::atomic_bool failed{};};
    std::shared_ptr<Callbacks> callbacks=std::make_shared<Callbacks>();
    gulong message_signal{},detach_signal{};
    static void release_callbacks(gpointer data,GClosure*) {delete static_cast<std::shared_ptr<Callbacks>*>(data);}

    explicit Impl(Log &l) : log(l)
    {
    }
    static void message(FridaScript *, const gchar *raw, GBytes *, gpointer v) noexcept
    {
        auto self=*static_cast<std::shared_ptr<Callbacks>*>(v);
        component_step([&]{
            auto j=Json::parse(raw);
            const auto event=j.value("type", "")=="send"?j["payload"].value("event", ""):std::string("script_error");
            self->inbox.push(std::move(j),event=="safe_to_detach"||event=="agent_error"||event=="script_error");
        },[&](const char*){self->failed=true;});
    }
    void handle_message(const Json &j)
    {
        auto &self=*this;
        try
        {
            if (j.value("type", "") == "send")
            {
                auto p = j["payload"];
                auto event = p.value("event", "");
                self.log.write(event, p);
                if (event == "agent_ready")
                    self.ready = true;
                if (event == "safe_to_detach")
                    self.safe = true;
                if (event == "agent_error")
                {
                    self.state = {{"state", "error"}, {"reason", p.value("error", "")}};
                }
                if (event == "agent_status") {
                    self.state["runtime"] = p;self.last_heartbeat=Clock::now();
                }
                if (event == "teleport_result" && self.pending && p.value("id", uint64_t{}) == self.pending->id)
                {
                    self.teleport_state = p;
                    if (p.value("state", "") == "applied_local")
                        self.teleport_observe_until = Clock::now() + std::chrono::seconds(6);
                    self.pending.reset();
                    self.teleport_dispatched = false;
                }
                if ((event == "teleport_movement_response" || event == "teleport_position_returned") &&
                    p.value("id", uint64_t{}) == self.teleport_state.value("id", uint64_t{}))
                {
                    if (event == "teleport_movement_response" && p.value("returned_to_original", false))
                    {
                        self.teleport_state["state"] = "corrected";
                        self.teleport_state["reason"] = "movement_response_returned_to_original";
                    }
                    else if (event == "teleport_position_returned" &&
                             self.teleport_state.value("state", "") != "corrected")
                    {
                        self.teleport_state["state"] = "returned";
                        self.teleport_state["reason"] = "original_position_restored_cause_unverified";
                    }
                    self.teleport_state["observation"] = p;
                }
            }
            else if (j.value("type", "") == "error")
            {
                self.state = {{"state", "error"}, {"reason", j.value("description", "")}};
                self.log.write("script_error", j);
            }
        }
        catch (const std::exception &e)
        {
            state={{"state","error"},{"reason",std::string("invalid_agent_message: ")+e.what()}};
            log.write("agent_message_error",state);
        }
    }
    static void on_detach(FridaSession *, FridaSessionDetachReason reason, FridaCrash *, gpointer p) noexcept
    {
        auto state=*static_cast<std::shared_ptr<Callbacks>*>(p);
        component_step([&]{state->inbox.push(Json{{"type","session_detached"},{"reason",int(reason)}},true);},
                       [&](const char*){state->failed=true;});
    }
    void handle_detach(int reason)
    {
        auto &s=*this;
        s.detached = true;
        s.ready = false;
        if (s.pending && s.teleport_dispatched)
        {
            s.teleport_state = {
                {"state", "cancelled"}, {"id", s.pending->id}, {"reason", "agent_detached_before_ack_not_retried"}};
            s.log.write("teleport_cancelled", s.teleport_state);
            s.pending.reset();
            s.teleport_dispatched = false;
        }
        s.state={{"state","error"},{"reason","agent_session_detached"},{"detach_reason",reason}};
        s.log.write("agent_detached",s.state);
    }
    void check_health(Time now) {
        if(pid&&!detached&&now-last_heartbeat>std::chrono::seconds(3)&&state.value("state", "")!="error"){
            state={{"state","error"},{"reason","agent_heartbeat_timeout"}};
            log.write("agent_heartbeat_timeout",{{"pid",pid}});
        }
    }
    void pump()
    {
        if(manager)for(int i=0;i<256&&g_main_context_pending(nullptr);++i)
            g_main_context_iteration(nullptr,FALSE);
        auto batch=callbacks->inbox.drain();
        for(const auto &notice:batch.values) {
            if(notice.value("type", "")=="session_detached")handle_detach(notice.value("reason",-1));
            else handle_message(notice);
        }
        if(batch.overflow||callbacks->failed.exchange(false)) {
            state={{"state","error"},{"reason","agent_callback_queue_failed"}};log.write("agent_callback_error",state);
        }
    }
    static void check(GError *&e)
    {
        if (e)
        {
            std::string text = e->message;
            g_error_free(e);
            e = nullptr;
            throw std::runtime_error(text);
        }
    }
    void close()
    {
        GError *e{};
        if (script)
        {
            if(message_signal){g_signal_handler_disconnect(script,message_signal);message_signal=0;}
            if (!detached)
                frida_script_unload_sync(script, nullptr, &e);
            if (e)
            {
                g_error_free(e);
                e = nullptr;
            }
            frida_unref(script);
            script = nullptr;
        }
        if (session)
        {
            if(detach_signal){g_signal_handler_disconnect(session,detach_signal);detach_signal=0;}
            if (!detached)
                frida_session_detach_sync(session, nullptr, &e);
            if (e)
            {
                g_error_free(e);
                e = nullptr;
            }
            frida_unref(session);
            session = nullptr;
        }
        if (device)
        {
            frida_unref(device);
            device = nullptr;
        }
        if (manager)
        {
            frida_device_manager_close_sync(manager, nullptr, &e);
            if (e)
                g_error_free(e);
            frida_unref(manager);
            manager = nullptr;
        }
        callbacks=std::make_shared<Callbacks>();last_heartbeat={};
        ready = false;
        safe = false;
        detached = false;
        stopping = false;
        pid = 0;
        teleport_observe_until = {};
        teleport_dispatched = false;
        state = {{"state", "inactive"}};
    }
    Json command(const Snapshot &s, const Config &cfg, bool menu)
    {
        Config c = cfg;
        c.validate();
        Json j = {{"valid", s.valid},
                  {"base", address(s.base)},
                  {"world", address(s.world)},
                  {"pc", address(s.pc)},
                  {"local", address(s.local)},
                  {"movement", address(s.movement)},
                  {"camera_manager", address(s.camera_manager)},
                  {"game_state", address(s.game_state)},
                  {"window", address(reinterpret_cast<uintptr_t>(s.window))},
                  {"generation", s.generation},
                  {"local_team", s.local_team},
                  {"authority_mode", {{"address", address(s.authority_mode.address)},
                                      {"index", s.authority_mode.index}, {"serial", s.authority_mode.serial}}},
                  {"menu_open", menu},
                  {"survival", s.survival},
                  {"local_drone", s.drone_control},
                  {"drone_allies", c.drone_allies},
                  {"drone", drone},
                  {"targets", Json::array()},
                  {"config",
                   {{"silent", c.silent},
                    {"drones", c.silent_drones},
                    {"through_obstacles", c.through_obstacles},
                    {"fly", c.fly},
                    {"speed", c.speed},
                    {"god", c.god},
                    {"infinite_ammo", c.infinite_ammo},
                    {"fly_speed", c.fly_speed},
                    {"multiplier", c.multiplier},
                    {"aim_distance", c.aim_distance},
                    {"fov", c.fov},
                    {"bone", c.bone},
                    {"priority", c.priority}}}};
        auto now = Clock::now();
        j["age_ms"] = fresh(s.sampled, now)
                          ? std::max(std::chrono::duration<double, std::milli>(now - s.sampled).count(),
                                     std::chrono::duration<double, std::milli>(now - s.camera_at).count())
                          : 100000.;
        j["valid"] = gameplay_session_active(s, now) && fresh(s.camera_at, now);
        for (auto &e : s.entities)
        {
            Json id = {{"address", address(e.id.address)}, {"index", e.id.index}, {"serial", e.id.serial}};
            if (e.self && e.id.address == s.local)
                j["local_identity"] = id;
            if (e.drone && fresh(e.bounds_at, now))
            {
                auto idJson = [&](const Identity &v) { return Json{{"address", address(v.address)}, {"index", v.index}, {"serial", v.serial}}; };
                id.update({{"drone", true}, {"team", e.team}, {"player_state", address(e.player_state)},
                           {"team_source", e.team_source}, {"body", idJson(e.body_identity)}, {"kind_class", idJson(e.kind_class)},
                           {"bounds_age_ms", std::chrono::duration<double, std::milli>(now - e.bounds_at).count()}});
                if (c.silent_drones && !e.self) j["targets"].push_back(id);
            }
            else if (e.pose_valid && fresh(e.pose_at, now))
            {
                id.update({{"mesh", address(e.mesh)},
                           {"asset", address(e.asset)},
                           {"bone_count", e.bone_count},
                           {"head", e.head},
                           {"chest", e.chest},
                           {"team", e.team},
                           {"player_state", address(e.player_state)},
                           {"team_source", e.team_source},
                           {"pose_frame", e.pose_frame},
                           {"pose_age_ms", std::chrono::duration<double, std::milli>(now - e.pose_at).count()}});
                j["targets"].push_back(id);
            }
        }
        if (!j.contains("local_identity"))
            j["valid"] = false;
        if (pending)
            j["teleport"] = teleport_command(s, *pending, now);
        return j;
    }
    void post(Json j)
    {
        if (script && !detached)
            frida_script_post(script, Json{{"type", "control"}, {"payload", std::move(j)}}.dump().c_str(), nullptr);
    }
    void attach(const Snapshot &s, const Config &c, bool menu, const std::string &fixture_source = {})
    {
        static std::once_flag once;
        std::call_once(once, [] { frida_init(); });
        GError *e{};
        auto cancel = g_cancellable_new();
        std::jthread watchdog([cancel](std::stop_token stop) {
            auto end = Clock::now() + std::chrono::seconds(10);
            while (!stop.stop_requested() && Clock::now() < end)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            if (!stop.stop_requested())
                g_cancellable_cancel(cancel);
        });
        try
        {
            manager = frida_device_manager_new();
            device = frida_device_manager_get_device_by_type_sync(manager, FRIDA_DEVICE_TYPE_LOCAL, 3000, cancel, &e);
            check(e);
            session = frida_device_attach_sync(device, s.pid, nullptr, cancel, &e);
            check(e);
            detach_signal=g_signal_connect_data(session,"detached",G_CALLBACK(on_detach),new std::shared_ptr<Callbacks>(callbacks),release_callbacks,GConnectFlags(0));
            Json options = {{"base", address(s.base)}, {"functions", s.functions}, {"command", command(s, c, menu)}};
            std::string src = "const profile=" + Json::parse(embedded_profile).dump() +
                              ";\nconst options=" + options.dump() + ";\n" + embedded_agent;
            if(!fixture_source.empty())src=fixture_source;
            script = frida_session_create_script_sync(session, src.c_str(), nullptr, cancel, &e);
            check(e);
            message_signal=g_signal_connect_data(script,"message",G_CALLBACK(message),new std::shared_ptr<Callbacks>(callbacks),release_callbacks,GConnectFlags(0));
            frida_script_load_sync(script, cancel, &e);
            check(e);
            teleport_dispatched = pending.has_value();
            pid = s.pid;
            generation = s.generation;
            last_heartbeat=Clock::now();
            state = {{"state", "hooks_loading"}};
            log.write("agent_loaded", {{"pid", pid}, {"generation", generation}});
        }
        catch (...)
        {
            watchdog.request_stop();
            watchdog.join();
            g_object_unref(cancel);
            close();
            throw;
        }
        watchdog.request_stop();
        watchdog.join();
        g_object_unref(cancel);
    }
};
Bridge::Bridge(Log &l) : impl_(std::make_unique<Impl>(l))
{
}
Bridge::~Bridge()
{
    if (impl_->script && !impl_->safe && !impl_->detached)
        impl_->log.write("cleanup_unconfirmed", {{"reason", "no_game_thread_acknowledgment"}});
    impl_->close();
}
void Bridge::update(const Snapshot &s, const Config &c, bool menu, const std::optional<TeleportRequest> &request, const std::optional<DroneRequest> &drone, bool maintain_connection)
{
    auto &i = *impl_;
    i.pump();
    i.drone = drone ? drone_command(s, *drone, c, Clock::now()) : Json(nullptr);
    const bool autopilot = drone.has_value();
    if (request && !i.pending)
    {
        i.pending = request;
        i.teleport_dispatched = false;
        i.teleport_state = {{"state", "pending"}, {"id", request->id}, {"generation", request->generation}};
    }
    if (i.pending && teleport_command(s, *i.pending, Clock::now()).is_null())
    {
        i.teleport_state = {{"state", "cancelled"}, {"id", i.pending->id}, {"reason", "expired_target_or_context"}};
        i.log.write("teleport_cancelled", i.teleport_state);
        i.pending.reset();
        i.teleport_dispatched = false;
    }
    if (i.pending && !s.server_authority && !i.teleport_dispatched)
    {
        i.teleport_state = {{"state", "rejected"}, {"id", i.pending->id},
                            {"reason", "server_authority_required"}};
        i.log.write("teleport_rejected", i.teleport_state);
        i.pending.reset();
    }
    i.check_health(Clock::now());
    // Publish the fault before cleanup; the host must disarm rather than silently
    // reattach and resume old intent after unexpected component loss.
    if(i.detached||i.state.value("state", "")=="error") {
        if(i.script&&!i.detached)i.post({{"valid",false},{"stop",true}});
        return;
    }
    if (i.script)
    {
        if (i.stopping || !(maintain_connection || c.silent || c.fly || c.speed || c.god || c.infinite_ammo || autopilot || i.pending || Clock::now() < i.teleport_observe_until) ||
            s.pid != i.pid || s.generation != i.generation)
        {
            i.stopping = true;
            i.state["state"] = "detaching";
            auto j = i.command(s, Config{}, true);
            j["valid"] = false;
            j["stop"] = true;
            i.post(j);
            if (i.safe)
                i.close();
            return;
        }
        i.post(i.command(s, c, menu));
        if (i.pending)
            i.teleport_dispatched = true;
        if (i.ready && i.state.value("state", "") != "error")
            i.state["state"] = !s.server_authority && (c.fly || c.speed || c.god || c.infinite_ammo || (c.silent && c.through_obstacles))
                                   ? "server_authority_required"
                                   : "hooks_ready_unverified_game_effect";
        return;
    }
    if ((maintain_connection || c.silent || c.fly || c.speed || c.god || c.infinite_ammo || autopilot || i.pending) && (maintain_connection || !menu))
    {
        if (!gameplay_session_active(s, Clock::now()) || (!s.movement && !s.drone_control.value("ready",false)))
        {
            i.state = {{"state", "waiting_for_data"}, {"reason", "living_controlled_soldier_required"}};
            return;
        }
        if (!s.server_authority && !c.silent && !autopilot && !maintain_connection)
        {
            i.state = {{"state", "server_authority_required"},
                       {"reason", "features_require_authoritative_host_or_server_integration"}};
            return;
        }
        for (const char *key : {"GA_WeaponFire_C.ApplySpread", "BP_Character_Base_C.ReceiveTick",
                                "GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire",
                                "PrimitiveComponent.K2_LineTraceComponent", "KismetSystemLibrary.LineTraceSingleForObjects",
                                "KismetSystemLibrary.SphereTraceSingleForObjects",
                                "BFL_Combat_C.ProcessCombatHit",
                                "CharacterMovementComponent.SetMovementMode", "Pawn.AddMovementInput",
                                "MovementComponent.StopMovementImmediately"})
        {
            if (!s.functions.contains(key))
            {
                i.state = {
                    {"state", "waiting_for_data"}, {"reason", "waiting_for_qualified_function"}, {"function", key}};
                return;
            }
        }
        if (autopilot) {
            const auto spec = Json::parse(embedded_profile)["drone_control"];
            for (const auto &f : spec["qualified_functions"]) if (!s.functions.contains(f["function"].get<std::string>())) {
                i.state = {{"state", "waiting_for_data"}, {"reason", "waiting_for_qualified_drone_function"}};
                return;
            }
        }
        if (i.pending &&
            (!s.functions.contains("Actor.K2_TeleportTo") || !s.functions.contains("Actor.K2_GetActorRotation")))
        {
            i.state = {{"state", "waiting_for_data"}, {"reason", "waiting_for_qualified_teleport_functions"}};
            return;
        }
        try
        {
            i.attach(s, c, menu);
        }
        catch (const std::exception &e)
        {
            if (i.pending)
            {
                i.teleport_state = {
                    {"state", "cancelled"}, {"id", i.pending->id}, {"reason", "attach_failed_not_retried"}};
                i.pending.reset();
                i.teleport_dispatched = false;
            }
            i.state = {{"state", "error"}, {"reason", e.what()}};
            i.log.write("attach_error", i.state);
        }
    }
}
bool Bridge::stop()
{
    auto &i = *impl_;
    i.pump();
    if (!i.script || i.detached)
    {
        i.close();
        return true;
    }
    i.post({{"valid", false}, {"stop", true}});
    if (i.safe)
    {
        i.close();
        return true;
    }
    return false;
}
Json Bridge::status() const
{
    auto result = impl_->state;
    result["teleport"] = impl_->teleport_state;
    result["heartbeat_age_ms"] = impl_->last_heartbeat==Time{}?Json(nullptr):Json(std::chrono::duration<double,std::milli>(Clock::now()-impl_->last_heartbeat).count());
    return result;
}
Json Bridge::component_check(Log &log)
{
    unsigned checks=0;
    auto expect=[&](bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);};
    Bridge bridge(log);auto &i=*bridge.impl_;
    auto holder=i.callbacks;
    const auto status=Json{{"type","send"},{"payload",{{"event","agent_status"},{"command_fresh",true}}}}.dump();
    std::jthread producer([&]{Impl::message(nullptr,status.c_str(),nullptr,&holder);});producer.join();
    expect(!i.state.contains("runtime"),"callback mutated owner state outside effects thread");
    i.pump();expect(i.state["runtime"].value("command_fresh",false)&&i.last_heartbeat!=Time{},"queued heartbeat not applied");
    Impl::message(nullptr,"invalid-json",nullptr,&holder);i.pump();
    expect(i.state.value("reason", "")=="agent_callback_queue_failed","malformed callback failed silently");
    i.state={{"state","ready"}};i.pid=GetCurrentProcessId();i.last_heartbeat=Clock::now()-std::chrono::seconds(4);
    i.check_health(Clock::now());expect(i.state.value("reason", "")=="agent_heartbeat_timeout","silent agent did not expire");
    i.pending=TeleportRequest{};i.pending->id=42;i.teleport_dispatched=true;
    Impl::on_detach(nullptr,FridaSessionDetachReason(0),nullptr,&holder);i.pump();
    expect(i.detached&&!i.pending&&!i.teleport_dispatched,"unexpected detach preserved replayable teleport");
    expect(i.state.value("state", "")=="error"&&i.teleport_state.value("id",uint64_t{})==42,"detach fault was hidden as inactive");
    auto old=holder;i.close();
    Impl::message(nullptr,status.c_str(),nullptr,&old);i.pump();
    expect(!i.state.contains("runtime"),"retired generation delivered callback into new state");
    i.close();
    // Actual Frida script load -> runtime fault -> acknowledged retirement ->
    // reload in an owned child. Never targets the game or invokes game APIs.
    struct OwnedChild {
        PROCESS_INFORMATION p{};
        ~OwnedChild(){if(p.hProcess){TerminateProcess(p.hProcess,0);WaitForSingleObject(p.hProcess,2000);CloseHandle(p.hProcess);CloseHandle(p.hThread);}}
    } child;
    wchar_t image[32768]{};GetModuleFileNameW(nullptr,image,32768);
    std::wstring command=L"\""+std::wstring(image)+L"\" --native-fixture";
    STARTUPINFOW startup{sizeof(startup)};
    expect(CreateProcessW(image,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&child.p),"owned bridge child did not start");
    Snapshot sample;sample.pid=child.p.dwProcessId;sample.generation=1;
    sample.valid=sample.gameplay=true;sample.world=1;sample.pc=2;sample.local=3;sample.game_state=4;sample.movement=5;
    sample.sampled=sample.camera_at=Clock::now();
    Entity own;own.self=own.alive=true;own.id.address=sample.local;sample.entities.push_back(own);
    bridge.update(sample,Config{},true,std::nullopt,std::nullopt,true);
    expect(i.state.value("reason", "")=="waiting_for_qualified_function", "disarmed client/menu prewarm blocked by authority instead of qualification");
    sample.local=0;sample.entities.clear();sample.valid=sample.gameplay=false;
    const std::string source=R"JS(
      let stopped=false;
      function control(){recv('control',m=>{
        if(m.payload.fixture_fail)send({event:'agent_error',error:'owned_fault_fixture'});
        if(m.payload.stop){stopped=true;send({event:'safe_to_detach'});}
        control();
      });}control();
      setInterval(()=>{if(!stopped)send({event:'agent_status',command_fresh:true});},50);
      send({event:'agent_ready'});
    )JS";
    auto until=[&](auto predicate){
        const auto deadline=Clock::now()+std::chrono::seconds(5);
        while(Clock::now()<deadline){i.pump();if(predicate())return true;Sleep(5);}return false;
    };
    i.attach(sample,Config{},true,source);
    expect(until([&]{return i.ready;}),"owned agent did not load");
    i.post({{"fixture_fail",true}});
    expect(until([&]{return i.state.value("state", "")=="error";}),"owned runtime fault not observed");
    EffectsRecovery recovery;auto now=Clock::now();recovery.fail(now);
    expect(!recovery.resume(now+std::chrono::seconds(20)),"reloaded while faulted script remained attached");
    expect(until([&]{return bridge.stop();}),"owned agent cleanup never acknowledged");
    recovery.retired=true;
    expect(recovery.resume(now+std::chrono::seconds(1)),"recovery could not leave retired state");
    i.attach(sample,Config{},true,source);
    expect(until([&]{return i.ready&&i.last_heartbeat!=Time{};}),"second actual Frida load did not become healthy");
    expect(i.pid==child.p.dwProcessId,"recovery changed target PID");
    GError *detachError{};frida_session_detach_sync(i.session,nullptr,&detachError);Impl::check(detachError);
    expect(until([&]{return i.detached;}),"native detach event not delivered");
    expect(bridge.stop(),"detached session could not retire");
    i.attach(sample,Config{},true,source);
    expect(until([&]{return i.ready;}),"native detach could not reconnect");
    expect(until([&]{return bridge.stop();}),"final owned agent did not clean up");
    return {{"checks",checks},{"actual_owned_child_loads",3},{"scope","callbacks_and_actual_frida_recovery_owned_child_no_game_access"}};
}
int bridge_check(const std::filesystem::path &root)
{
    try{
        std::filesystem::create_directories(root);Log log(root/L"bridge-check.jsonl");
        auto report=Bridge::component_check(log);std::ofstream(root/L"bridge-report.json")<<report.dump(2);return 0;
    }catch(const std::exception& e){std::ofstream(root/L"bridge-error.txt")<<e.what();return 1;}
}
} // namespace fpv
