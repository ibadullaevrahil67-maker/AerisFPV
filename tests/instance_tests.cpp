#include "instance_guard.h"
#include <iostream>
#include <stdexcept>
using namespace fpv;
int wmain(int argc, wchar_t **argv)
{
    if (argc == 3 && std::wstring(argv[1]) == L"--child")
    {
        InteractiveInstance child;
        return child.acquire(argv[2], false) ? 0 : 17;
    }
    unsigned checks{};
    auto check = [&](bool v, const char *s) { ++checks; if (!v) throw std::runtime_error(s); };
    try
    {
        wchar_t exe[32768]{}; GetModuleFileNameW(nullptr, exe, 32768);
        const auto name = L"Local\\AerisFPV.InstanceFixture." + std::to_wstring(GetCurrentProcessId());
        auto run_child = [&] {
            std::wstring command = L"\"" + std::wstring(exe) + L"\" --child " + name;
            STARTUPINFOW startup{sizeof(startup)}; PROCESS_INFORMATION process{};
            if (!CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
                throw std::runtime_error("fixture child startup");
            CloseHandle(process.hThread);
            const auto result = WaitForSingleObject(process.hProcess, 5000);
            DWORD code{}; GetExitCodeProcess(process.hProcess, &code); CloseHandle(process.hProcess);
            if (result != WAIT_OBJECT_0) throw std::runtime_error("fixture child did not finish");
            return code;
        };
        {
            InteractiveInstance first, duplicate;
            check(first.acquire(name, false), "initial token acquisition");
            check(first.acquire(name, false), "same owner can query again");
            check(!duplicate.acquire(name, false), "duplicate interactive instance rejected");
            check(run_child() == 17, "independent native process cannot create a second overlay token");
            check(!duplicate.acquire(name, false), "rejected child cannot release existing owner token");
        }
        check(run_child() == 0, "normal owner exit releases token for a different native process");
        InteractiveInstance next;
        check(next.acquire(name, false), "new parent can acquire after child exit");
        std::cout << checks << " isolated native instance checks passed; no game or desktop input\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
