#pragma once
#include <windows.h>
#include <stdexcept>
#include <string>

namespace aeris::capture {
inline constexpr DWORD excluded=0x11;
inline DWORD set(HWND window,bool enabled) {
    if(!window)return ERROR_INVALID_WINDOW_HANDLE;
    DWORD pid{};GetWindowThreadProcessId(window,&pid);
    if(pid!=GetCurrentProcessId()||GetAncestor(window,GA_ROOT)!=window)return ERROR_ACCESS_DENIED;
    const DWORD requested=enabled?excluded:WDA_NONE;
    if(!SetWindowDisplayAffinity(window,requested))return GetLastError();
    DWORD actual{};
    if(!GetWindowDisplayAffinity(window,&actual))return GetLastError();
    return actual==requested?ERROR_SUCCESS:ERROR_NOT_SUPPORTED;
}
inline void require(HWND window,bool enabled) {
    const auto error=set(window,enabled);
    if(error)throw std::runtime_error("Window capture exclusion failed: "+std::to_string(error));
}
// Protect this application's UI-thread windows, including owned About dialogs.
// The activation callback runs before the new dialog becomes active. Other
// applications and other processes' game windows are never changed.
class ThreadWindows {
    inline static thread_local ThreadWindows* current_{};
    HHOOK hook_{};bool enabled_{};DWORD error_{};
    static LRESULT CALLBACK hook(int code,WPARAM window,LPARAM data) {
        auto* self=current_;
        if(code==HCBT_ACTIVATE&&self&&self->enabled_) {
            self->error_=set(reinterpret_cast<HWND>(window),true);
            if(self->error_)return 1;
        }
        return CallNextHookEx(nullptr,code,window,data);
    }
    static BOOL CALLBACK apply(HWND window,LPARAM context) {
        auto& self=*reinterpret_cast<ThreadWindows*>(context);
        const auto error=set(window,self.enabled_);
        if(error&&!self.error_)self.error_=error;
        return TRUE;
    }
public:
    ThreadWindows() {
        if(current_)throw std::runtime_error("Capture policy already installed on this thread");
        current_=this;hook_=SetWindowsHookExW(WH_CBT,hook,nullptr,GetCurrentThreadId());
        if(!hook_){current_=nullptr;throw std::runtime_error("Capture policy window hook failed");}
    }
    ~ThreadWindows(){if(hook_)UnhookWindowsHookEx(hook_);if(current_==this)current_=nullptr;}
    ThreadWindows(const ThreadWindows&)=delete;
    ThreadWindows& operator=(const ThreadWindows&)=delete;
    void enable(bool enabled) {
        enabled_=enabled;error_=0;
        EnumThreadWindows(GetCurrentThreadId(),apply,reinterpret_cast<LPARAM>(this));
        if(error_)throw std::runtime_error("Capture policy failed: "+std::to_string(error_));
    }
};
}
