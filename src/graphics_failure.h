#pragma once
#include <windows.h>
#include <dxgi.h>
#include <d2d1.h>
#include <chrono>
#include <stdexcept>
#include <string>
namespace fpv {
struct GraphicsFailure:std::runtime_error {
    HRESULT code;
    GraphicsFailure(HRESULT result,const char* operation):std::runtime_error(std::string(operation)+" HRESULT="+std::to_string(uint32_t(result))),code(result){}
};
inline bool recoverable_graphics(HRESULT code){return code==DXGI_ERROR_DEVICE_REMOVED||code==DXGI_ERROR_DEVICE_RESET||code==DXGI_ERROR_DEVICE_HUNG||code==D2DERR_RECREATE_TARGET;}
template<class Readback>
HRESULT map_graphics_readback(Readback&& readback, std::chrono::milliseconds budget)
{
    const auto deadline = std::chrono::steady_clock::now() + budget;
    HRESULT result{};
    while ((result = readback()) == DXGI_ERROR_WAS_STILL_DRAWING) {
        if (std::chrono::steady_clock::now() >= deadline) return DXGI_ERROR_WAIT_TIMEOUT;
        Sleep(1);
    }
    return result;
}
class GraphicsRecovery {
    using Clock=std::chrono::steady_clock;
    Clock::time_point stable_since_{};
    unsigned attempts_{};
public:
    bool failure(){stable_since_={};return ++attempts_<=3;}
    void success(Clock::time_point now){if(stable_since_==Clock::time_point{})stable_since_=now;if(now-stable_since_>=std::chrono::seconds(30))attempts_=0;}
    unsigned attempts()const{return attempts_;}
};
}
