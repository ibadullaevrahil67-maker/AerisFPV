#include "adapter.h"
#include "bridge.h"
#include "ui.h"
#include "teleport.h"
#include "instance_guard.h"
#include "effects_recovery.h"
#include "licenses.h"
#include <dbghelp.h>
#include <iostream>
#include <thread>
using namespace fpv;
namespace fpv
{
int instrumentation_check(const std::filesystem::path &);
int bridge_check(const std::filesystem::path &);
}
static std::filesystem::path crash_root;
static LONG WINAPI crash(EXCEPTION_POINTERS *ep)
{
    try
    {
        std::filesystem::create_directories(crash_root / L"logs");
        HANDLE file = CreateFileW((crash_root / L"logs/crash.dmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), ep, FALSE};
            MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &info, nullptr,
                              nullptr);
            CloseHandle(file);
        }
        std::ofstream f(crash_root / L"logs/crash.txt");
        auto proc = GetCurrentProcess();
        SymInitialize(proc, nullptr, TRUE);
        STACKFRAME64 frame{};
        auto ctx = *ep->ContextRecord;
        frame.AddrPC = {ctx.Rip, 0, AddrModeFlat};
        frame.AddrStack = {ctx.Rsp, 0, AddrModeFlat};
        frame.AddrFrame = {ctx.Rbp, 0, AddrModeFlat};
        f << "build=" << FPV_BUILD << " exception=" << std::hex << ep->ExceptionRecord->ExceptionCode << "\n";
        for (int i = 0; i < 40; ++i)
        {
            alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 2048]{};
            auto symbol = reinterpret_cast<SYMBOL_INFO *>(buffer);
            symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
            symbol->MaxNameLen = 2047;
            DWORD64 disp{};
            f << std::hex << frame.AddrPC.Offset << " ";
            if (SymFromAddr(proc, frame.AddrPC.Offset, &disp, symbol))
                f << symbol->Name << "+" << disp;
            f << '\n';
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, GetCurrentThread(), &frame, &ctx, nullptr,
                             SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
                break;
        }
        SymCleanup(proc);
    }
    catch (...)
    {
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
int wmain(int argc, wchar_t **argv)
{
    std::filesystem::path root;
    bool probe = false, no_connect = false, verbose = false;
    int seconds = 0;
    DWORD target_pid = 0;
    for (int i = 1; i < argc; ++i)
    {
        std::wstring a = argv[i];
        if (a == L"--export-compliance" && i + 1 < argc)
        {
            try { export_embedded_compliance(argv[++i]); return 0; }
            catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 2; }
        }
        if (a == L"--native-fixture")
        {
            Sleep(30000);
            return 0;
        }
        if(a==L"--bridge-check"&&i+1<argc)return bridge_check(argv[++i]);
        if (a == L"--instrumentation-check" && i + 1 < argc)
            return instrumentation_check(argv[++i]);
        if (a == L"--renderer-check" && i + 1 < argc)
            return renderer_check(argv[++i]);
        if (a == L"--root" && i + 1 < argc)
            root = argv[++i];
        else if (a == L"--pid" && i + 1 < argc)
        {
            wchar_t *end{};
            const auto value = _wcstoui64(argv[++i], &end, 10);
            if (!value || value > MAXDWORD || !end || *end) { std::cerr << "Invalid game PID\n"; return 2; }
            target_pid = DWORD(value);
        }
        else if (a == L"--probe" && i + 1 < argc)
        {
            probe = true;
            seconds = _wtoi(argv[++i]);
        }
        else if (a == L"--startup-check" && i + 1 < argc)
            seconds = _wtoi(argv[++i]);
        else if (a == L"--no-connect")
            no_connect = true;
        else if (a == L"--verbose")
            verbose = true;
        else if (a == L"--help")
        {
            std::cout << "AerisFPV [--pid GAME_PID] [--root PATH] [--probe SECONDS] [--startup-check SECONDS] [--no-connect]\n";
            return 0;
        }
    }
    InteractiveInstance instance;
    if (!probe && !instance.acquire()) {
        std::wcerr << instance.reason() << L" (PID " << instance.existing_pid()
                   << L"). Close the existing Aeris before launching another build.\n";
        return 0;
    }
    try
    {
        if(root.empty())root=default_root();
        if (probe && seconds <= 0)
            seconds = 5;
        crash_root = std::filesystem::absolute(root);
        SetUnhandledExceptionFilter(crash);
        Application app(root);
        app.log.write("startup", {{"config_warning", app.warning}, {"connect", !no_connect}, {"process_selection", target_pid?"explicit_pid":"automatic"}, {"instrumentation", "embedded_frida_17.18.0_static"}, {"runtime_download_required", false}});
        Adapter adapter(target_pid);
        Json final;
        std::jthread worker([&](std::stop_token stop) {
          component_step([&] {
            LateCamera lateProbe;
            auto started = Clock::now(), lastLog = Time{};
            ContextPolicy context_policy;
            unsigned validSamples = 0, invalidSamples = 0;
            while (!stop.stop_requested())
            {
                auto s = std::make_shared<Snapshot>();
                if (no_connect)
                {
                    s->state = "connection_disabled";
                    s->reason = "startup_check_no_game_access";
                }
                else {
                    bool include_crates;
                    {std::lock_guard lock(app.mutex);include_crates=app.config.esp_drone_crates;}
                    s = adapter.sample(include_crates);
                }
                Config c;
                bool closing;
                {
                    std::lock_guard lock(app.mutex);
                    const auto changed = context_policy.update(*s, app.config);
                    if (changed.control || changed.session)
                    {
                        app.teleport_request.reset();
                        app.drone_request.reset();
                        app.log.write("context_changed_effects_suspended",
                                      {{"generation", s->generation},
                                       {"new_session", changed.session},
                                       {"silent_intent_preserved", app.config.silent},
                                       {"movement_intent_preserved", app.config.fly || app.config.speed},
                                       {"survival_intent_preserved", app.config.god || app.config.infinite_ammo}});
                    }
                    c = app.config;
                    closing = app.closing;
                }
                if (s->valid)
                    ++validSamples;
                else
                    ++invalidSamples;
                if (probe || no_connect)
                    c.silent = c.fly = c.speed = c.god = c.infinite_ammo = false;
                if (seconds > 0 && Clock::now() - started >= std::chrono::seconds(seconds))
                    closing = true;
                {
                    std::lock_guard lock(app.mutex);
                    app.snapshot = s;
                    // Keep the 50 ms display history populated while Present or readback blocks the renderer.
                    if (!probe && gameplay_session_active(*s, Clock::now()))
                        app.display_history.update(s, {s->camera, s->camera_at});
                    app.initial_sample_complete = true;
                    if (closing)
                        app.closing = true;
                }
                if (Clock::now() - lastLog >= std::chrono::seconds(1))
                {
                    component_step([&] {
                    auto report = diagnostic(*s);
                    report["filters"] = filter_diagnostic(*s, c);
                    if (verbose)
                    {
                        auto late = *s;
                        const auto lateBegin = Clock::now();
                        report["late_camera_read_only_valid"] = lateProbe.refresh(late);
                        report["late_camera_read_ms"] =
                            std::chrono::duration<double, std::milli>(Clock::now() - lateBegin).count();
                        report["camera_cache_time"] = s->camera.engine_time;
                        report["late_camera_cache_time"] = late.camera.engine_time;
                        report["camera_position_cm"] = {s->camera.position.x, s->camera.position.y,
                                                        s->camera.position.z};
                        report["camera_rotation_deg"] = {s->camera.rotation.x, s->camera.rotation.y,
                                                         s->camera.rotation.z};
                        report["entities"] = Json::array();
                        for (const auto &e : s->entities)
                        {
                            Json entity = {{"index", e.id.index},
                                           {"serial", e.id.serial},
                                           {"self", e.self},
                                           {"team", e.team},
                                           {"team_source", e.team_source},
                                           {"root_cm", {e.position.x, e.position.y, e.position.z}},
                                           {"pose_valid", e.pose_valid},
                                           {"head_index", e.head},
                                           {"chest_index", e.chest}};
                            if (e.pose_valid && e.head >= 0)
                            {
                                const auto head = e.bones[e.head];
                                entity["head_cm"] = {head.x, head.y, head.z};
                            }
                            report["entities"].push_back(entity);
                        }
                    }
                    app.log.write("snapshot", report);
                    },[&](const char* reason){app.failure("snapshot_diagnostics",reason);});
                    lastLog = Clock::now();
                }
                if (app.finish)
                {
                    final = diagnostic(*s);
                    final["valid_samples"] = validSamples;
                    final["invalid_samples"] = invalidSamples;
                    final["probe_only"] = probe;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(s->pid ? 2 : 200));
            }
          }, [&](const char* reason) {
              app.failure("acquisition",reason,true);
              auto invalid=std::make_shared<Snapshot>();invalid->state="component_error";invalid->reason=reason;
              std::lock_guard lock(app.mutex);app.snapshot=invalid;app.initial_sample_complete=true;if(seconds>0)app.closing=true;
          });
        });
        // Injection and RPC must never stall camera/entity acquisition.
        std::jthread effects([&](std::stop_token stop) {
          component_step([&] {
            Bridge bridge(app.log);
            Time drone_missing_since{};
            EffectsRecovery recovery;
            while (!stop.stop_requested())
            {
              if(recovery.faulted&&recovery.retired) {
                  bool closing;{std::lock_guard lock(app.mutex);closing=app.closing;}
                  if(closing){app.finish=true;break;}
                  if(!recovery.resume(Clock::now())){
                      std::this_thread::sleep_for(std::chrono::milliseconds(50));continue;
                  }
                  {std::lock_guard lock(app.mutex);app.components.erase("effects");app.warning.clear();}
                  app.log.write("agent_reconnect_attempt",{{"attempt",recovery.attempts},{"effects_disarmed",true}});
              }
              component_step([&] {
                std::shared_ptr<const Snapshot> s;
                Config c;
                std::optional<TeleportRequest> teleport;
                std::optional<DroneRequest> drone;
                bool menu, closing;
                {
                    std::lock_guard lock(app.mutex);
                    s = app.snapshot;
                    c = app.config;
                    menu = app.menu_open;
                    closing = app.closing;
                    drone = app.drone_request;
                    if (drone && drone_command(*s, *drone, c, Clock::now()).is_null()) {
                        if (drone_missing_since == Time{}) drone_missing_since = Clock::now();
                        if (Clock::now() - drone_missing_since > std::chrono::milliseconds(500)) {
                            app.drone_request.reset(); drone.reset();
                            app.log.write("drone_cancelled", {{"reason", "target_or_control_changed"}});
                        }
                    } else drone_missing_since = {};
                    teleport = std::move(app.teleport_request);
                    app.teleport_request.reset();
                }
                if (probe || no_connect)
                {
                    c.silent = c.fly = c.speed = c.god = c.infinite_ammo = false;
                    teleport.reset();
                    drone.reset();
                }
                bool done = false;
                if (closing || recovery.faulted)
                    done = bridge.stop();
                else
                    bridge.update(*s, c, menu, teleport, drone, !probe && !no_connect);
                {
                    std::lock_guard lock(app.mutex);
                    app.bridge = bridge.status();
                    if (app.bridge.value("state", "") == "error")
                    {
                        app.disarm();
                        if(recovery.fail(Clock::now()))
                            app.log.write("agent_recovery_scheduled",{{"attempt",recovery.attempts},{"failure",app.bridge}});
                        app.components["effects"]=app.bridge;
                        app.warning = "agent_reconnecting_effects_disarmed";
                    }
                }
                if (done)
                {
                    if(closing)app.finish = true;
                    else {recovery.retired=true;std::lock_guard lock(app.mutex);
                        app.bridge={{"state","reconnecting"},{"reason","effects_disarmed_after_agent_failure"},
                            {"attempt",recovery.attempts},{"previous_error",app.components.value("effects",Json::object())}};}

                }
                if(!recovery.faulted && bridge.status().value("state", "")=="hooks_ready_unverified_game_effect")
                    recovery.success(Clock::now());
              },[&](const char* reason){recovery.fail(Clock::now());app.failure("effects",reason,true);});
                if(app.finish)break;
                std::this_thread::sleep_for(std::chrono::milliseconds(12));
            }
          },[&](const char* reason){app.failure("effects",reason,true);app.effects_failed=true;});
        });
        int code = 0;
        if (probe)
        {
            while (!app.finish) {
                if(app.effects_failed){std::lock_guard lock(app.mutex);if(app.closing)app.finish=true;}
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
        else
        {
            if (seconds == 0)
                FreeConsole();
            component_step([&]{code=run_ui(app);},[&](const char* reason){
                code=1;app.failure("ui",reason,true);
                std::lock_guard lock(app.mutex);app.closing=true;
            });
            if(app.effects_failed)app.finish=true;
        }
        {
            std::lock_guard lock(app.mutex);
            app.config.silent = app.config.fly = app.config.speed = app.config.god = app.config.infinite_ammo = false;
            component_step([&]{app.config.save(root / L"config.json");},[&](const char* reason){app.log.write("config_save_error",{{"error",reason}});});
        }
        // finish is set only after the effects owner has completed detachment.
        effects.join();
        worker.join();
        if (!final.empty())
        {
            std::ofstream(root / L"last-check.json") << final.dump(2);
            std::cout << final.dump(2) << '\n';
        }
        if(seconds>0&&!app.components.empty())code=1;
        app.log.write("shutdown", {{"exit_code", code}, {"components",app.components}});
        return code;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
