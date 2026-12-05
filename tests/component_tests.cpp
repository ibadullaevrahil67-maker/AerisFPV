#include "ui.h"
#include "graphics_failure.h"
#include "effects_recovery.h"
#include <iostream>
#include <thread>
#include <set>
#include <stdexcept>
using namespace fpv;
int checks=0;
void check(bool ok,const char* reason){++checks;if(!ok)throw std::runtime_error(reason);}
int main(int argc,char** argv){
 try{
    std::string failure;bool reached=false;
    std::jthread worker([&]{
        check(!component_step([]{throw std::runtime_error("worker_fixture");},[&](const char* e){failure=e;}),"failed worker reported success");
        reached=true;
    });worker.join();
    check(reached&&failure=="worker_fixture","worker exception escaped or lost reason");
    check(!component_step([]{throw 7;},[&](const char* e){failure=e;})&&failure=="unknown_cpp_exception","unknown exception escaped");
    check(!component_step([]{throw 7;},[](const char*){throw 8;}),"failure handler exception escaped");
    ComponentInbox<int> inbox;
    std::vector<std::jthread> producers;
    for(int i=0;i<4;++i)producers.emplace_back([&,i]{for(int n=0;n<200;++n)inbox.push(i*200+n);});
    for(auto& t:producers)t.join();
    auto batch=inbox.drain();
    check(batch.values.size()==800&&!batch.overflow,"concurrent agent callbacks lost messages");
    check(std::set<int>(batch.values.begin(),batch.values.end()).size()==800,"concurrent callbacks corrupted messages");
    check(inbox.drain().values.empty(),"callback facts replayed after drain");
    for(int i=0;i<1100;++i)inbox.push(i);
    inbox.push(-1,true);batch=inbox.drain();
    check(batch.overflow&&batch.values.size()==1024&&batch.values.back()==-1,"overflow must remain bounded and retain terminal callback");
    check(!inbox.drain().overflow,"overflow report must acknowledge exactly one batch");
    GraphicsRecovery recovery;
    check(recovery.failure()&&recovery.failure()&&recovery.failure()&&!recovery.failure(),"graphics recovery must stop after bounded retries");
    auto now=std::chrono::steady_clock::now();recovery.success(now);recovery.success(now+std::chrono::seconds(30));
    check(recovery.failure(),"sustained healthy rendering must replenish recovery budget");
    unsigned reads = 0;
    check(map_graphics_readback([&] { ++reads; return DXGI_ERROR_WAS_STILL_DRAWING; },
              std::chrono::milliseconds(0)) == DXGI_ERROR_WAIT_TIMEOUT && reads == 1,
          "GPU readback exceeded its deadline instead of returning a timeout");
    reads = 0;
    check(map_graphics_readback([&] { return ++reads < 3 ? DXGI_ERROR_WAS_STILL_DRAWING : S_OK; },
              std::chrono::milliseconds(100)) == S_OK && reads == 3,
          "GPU readback did not accept a completed transfer after temporary pressure");
    check(map_graphics_readback([] { return DXGI_ERROR_DEVICE_REMOVED; },
              std::chrono::milliseconds(100)) == DXGI_ERROR_DEVICE_REMOVED,
          "GPU readback swallowed a device error");
    EffectsRecovery effects;
    check(effects.fail(now),"agent failure did not begin recovery");
    check(!effects.resume(now+std::chrono::seconds(20)),"agent reloaded before old agent retired");
    effects.retired=true;
    check(!effects.resume(now+std::chrono::milliseconds(999)),"agent retry storm has no backoff");
    check(effects.resume(now+std::chrono::seconds(1))&&!effects.faulted,"agent stayed permanently retired after cleanup");
    effects.fail(now);effects.retired=true;
    check(!effects.resume(now+std::chrono::seconds(1))&&effects.resume(now+std::chrono::seconds(2)),"repeated agent failure lost increasing backoff");
    effects.success(now);effects.success(now+std::chrono::seconds(31));
    check(effects.attempts==0,"healthy agent never replenished recovery");
    Application app(argc>1?argv[1]:"build/component-test-state");
    app.config.silent=app.config.fly=app.config.god=true;
    app.teleport_request=TeleportRequest{};app.drone_request=DroneRequest{};
    auto original=app.snapshot;
    component_step([]{throw std::runtime_error("effects_fixture");},[&](const char* e){app.failure("effects",e,true);});
    check(!app.finish&&app.snapshot==original,"isolated agent fault stopped independent UI/data components");
    check(!app.config.silent&&!app.config.fly&&!app.config.god&&!app.teleport_request&&!app.drone_request,"failed control retained intent or replayable request");
    check(app.components["effects"]["reason"]=="effects_fixture","component reason missing from diagnostic report");
    app.config.silent=true;app.failure("renderer","fixture_gpu_failure");
    check(app.config.silent&&!app.finish,"renderer error disarmed unrelated effects or killed app");
    std::cout<<checks<<" component isolation / callback concurrency checks passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
