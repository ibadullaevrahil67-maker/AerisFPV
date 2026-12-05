#pragma once
#include <windows.h>
#include <filesystem>
#include <string>
namespace fpv
{
// One interactive overlay per Windows session, across paths and releases.
// Probe, renderer and native ABI fixtures acquire no production token.
class InteractiveInstance
{
    HANDLE token_{};
    DWORD existing_{};
    std::wstring reason_;
    void release() { if (token_) CloseHandle(token_); token_ = nullptr; }
    static DWORD legacy_process()
    {
        HWND previous{};
        while (auto window = FindWindowExW(nullptr, previous, L"AerisFPVLauncher", L"Aeris FPV"))
        {
            previous = window;
            DWORD pid{}; GetWindowThreadProcessId(window, &pid);
            if (!pid || pid == GetCurrentProcessId()) continue;
            auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!process) continue;
            wchar_t image[32768]{}; DWORD size = 32768;
            const bool read = QueryFullProcessImageNameW(process, 0, image, &size) != FALSE;
            CloseHandle(process);
            if (read && _wcsicmp(std::filesystem::path(image).filename().c_str(), L"AerisFPV.exe") == 0) return pid;
        }
        return 0;
    }
  public:
    InteractiveInstance() = default;
    ~InteractiveInstance() { release(); }
    InteractiveInstance(const InteractiveInstance &) = delete;
    bool acquire(const std::wstring &name = L"Local\\AerisFPV.Interactive", bool inspect_legacy = true)
    {
        if (token_) return true;
        SetLastError(0);
        token_ = CreateMutexW(nullptr, FALSE, name.c_str());
        const auto error = GetLastError();
        if (!token_) { reason_ = L"Cannot acquire interactive instance token"; return false; }
        if (error == ERROR_ALREADY_EXISTS)
        {
            if (inspect_legacy) existing_ = legacy_process();
            reason_ = L"Aeris is already running"; release(); return false;
        }
        if (inspect_legacy && (existing_ = legacy_process()))
        {
            reason_ = L"An older Aeris is already running"; release(); return false;
        }
        return true;
    }
    DWORD existing_pid() const { return existing_; }
    const std::wstring &reason() const { return reason_; }
};
}
