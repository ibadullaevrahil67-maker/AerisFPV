#pragma once
#include "core.h"
#include "component_guard.h"
#include "gpu_overlay.h"
namespace fpv
{
struct Application
{
    std::filesystem::path root;
    Log log;
    std::mutex mutex;
    Config config;
    std::shared_ptr<const Snapshot> snapshot = std::make_shared<Snapshot>();
    EspFrameHistory display_history;
    Json bridge = {{"state", "inactive"}};
    Json renderer = Json::object();
    Json components = Json::object();
    std::optional<TeleportRequest> teleport_request;
    std::optional<DroneRequest> drone_request;
    bool menu_open{true}, closing{};
    std::atomic_bool finish{}, initial_sample_complete{}, effects_failed{};
    std::string warning;
    // Caller holds mutex. One-shot requests must never survive an uncertain command.
    void disarm() {
        config.silent=config.fly=config.speed=config.god=config.infinite_ammo=false;
        teleport_request.reset();drone_request.reset();
    }
    void failure(const char* component,const char* reason,bool disarm_effects=false) {
        log.write("component_error",{{"component",component},{"reason",reason},{"effects_disarmed",disarm_effects}});
        std::lock_guard lock(mutex);
        components[component]={{"state","faulted"},{"reason",reason}};
        warning=std::string(component)+": "+reason;
        if(disarm_effects)disarm();
    }
    explicit Application(std::filesystem::path p) : root(std::move(p)), log(root / L"logs/runtime.jsonl")
    {
        config = Config::load(root / L"config.json", warning);
    }
};
int run_ui(Application &);
int renderer_check(const std::filesystem::path &);
} // namespace fpv
