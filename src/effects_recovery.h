#pragma once
#include "core.h"
namespace fpv {
// A failed agent is retired before another can load. Retry delay is bounded;
// gameplay intent and one-shot requests are disarmed by the application owner.
struct EffectsRecovery {
    bool faulted{}, retired{};
    unsigned attempts{};
    Time retry_at{}, healthy_at{};
    bool fail(Time now) {
        if(faulted)return false;
        faulted=true;retired=false;healthy_at={};
        retry_at=now+std::chrono::seconds(1u<<std::min(4u,attempts));
        attempts=std::min(5u,attempts+1);return true;
    }
    bool resume(Time now) {
        if(!faulted||!retired||now<retry_at)return false;
        faulted=retired=false;return true;
    }
    void success(Time now) {
        if(faulted)return;
        if(healthy_at==Time{})healthy_at=now;
        if(now-healthy_at>=std::chrono::seconds(30))attempts=0;
    }
};
}
