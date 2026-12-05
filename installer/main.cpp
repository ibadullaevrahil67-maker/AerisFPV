#include <windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <stdexcept>
#include <system_error>
#include <vector>

#include "../src/instance_guard.h"
#include "payload.h"

namespace
{
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
using Bytes = std::span<const unsigned char>;

[[noreturn]] void win_error(const char *operation)
{
    throw std::system_error(GetLastError(), std::system_category(), operation);
}

void require(HRESULT result, const char *operation)
{
    if (FAILED(result))
        throw std::runtime_error(operation);
}

struct Handle
{
    HANDLE value;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

struct Apartment
{
    Apartment() { require(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED), "CoInitializeEx"); }
    ~Apartment() { CoUninitialize(); }
};

fs::path known_folder(REFKNOWNFOLDERID id)
{
    PWSTR raw{};
    require(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &raw), "SHGetKnownFolderPath");
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> value(raw, CoTaskMemFree);
    return fs::path(value.get());
}

void reject_redirected_path(const fs::path &path)
{
    const auto attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        throw std::runtime_error("Redirected installation path");
}

Bytes resource(HINSTANCE exe, WORD id)
{
    const auto item = FindResourceW(exe, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!item)
        win_error("FindResource");
    const auto contents = LoadResource(exe, item);
    if (!contents)
        win_error("LoadResource");
    const auto data = static_cast<const unsigned char *>(LockResource(contents));
    const auto size = SizeofResource(exe, item);
    if (!data || !size)
        throw std::runtime_error("Empty installer payload");
    return {data, size};
}

std::array<unsigned char, 32> sha256(Bytes bytes)
{
    BCRYPT_ALG_HANDLE algorithm{};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("BCryptOpenAlgorithmProvider");
    std::array<unsigned char, 32> digest{};
    const auto result = BCryptHash(algorithm, nullptr, 0, const_cast<unsigned char *>(bytes.data()),
                                   static_cast<ULONG>(bytes.size()), digest.data(),
                                   static_cast<ULONG>(digest.size()));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (result < 0)
        throw std::runtime_error("BCryptHash");
    return digest;
}

std::vector<unsigned char> existing_bytes(const fs::path &path, size_t size)
{
    reject_redirected_path(path);
    std::error_code error;
    if (fs::file_size(path, error) != size || error)
        return {};
    std::vector<unsigned char> data(size);
    std::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(size)))
        return {};
    return data;
}

struct StagedFile
{
    fs::path path;
    explicit StagedFile(const fs::path &target) : path(target)
    {
        GUID guid{};
        require(CoCreateGuid(&guid), "CoCreateGuid");
        wchar_t suffix[40]{};
        StringFromGUID2(guid, suffix, static_cast<int>(std::size(suffix)));
        path += suffix;
        path += L".tmp";
    }
    ~StagedFile()
    {
        std::error_code ignored;
        fs::remove(path, ignored);
    }
    void publish(const fs::path &target)
    {
        if (!MoveFileExW(path.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            win_error("Replace installed file");
    }
};

void install_file(const fs::path &target, Bytes bytes)
{
    const auto existing = existing_bytes(target, bytes.size());
    if (std::ranges::equal(existing, bytes))
        return;
    StagedFile staging(target);
    std::ofstream file(staging.path, std::ios::binary);
    file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (!file)
        throw std::runtime_error("Write installed file");
    staging.publish(target);
}

void install_program(HINSTANCE exe, const fs::path &target)
{
    if (const auto old = existing_bytes(target, program_size); !old.empty() && sha256(old) == program_hash)
        return;
    const auto packed = resource(exe, 101);
    std::vector<unsigned char> unpacked(program_size);
    DECOMPRESSOR_HANDLE handle{};
    if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &handle))
        win_error("CreateDecompressor");
    size_t written{};
    const auto result = Decompress(handle, packed.data(), packed.size(), unpacked.data(), unpacked.size(), &written);
    const auto error = GetLastError();
    CloseDecompressor(handle);
    if (!result)
    {
        SetLastError(error);
        win_error("Decompress");
    }
    if (written != program_size || sha256(unpacked) != program_hash)
        throw std::runtime_error("Invalid executable checksum");
    install_file(target, unpacked);
}

void install_shortcut(const fs::path &shortcut, const fs::path &target)
{
    reject_redirected_path(shortcut);
    ComPtr<IShellLinkW> link;
    require(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)), "Create shortcut");
    ComPtr<IPersistFile> file;
    require(link.As(&file), "Shortcut persistence");
    wchar_t current[32768]{};
    wchar_t arguments[1024]{};
    const auto directory = target.parent_path();
    wchar_t current_directory[32768]{};
    if (SUCCEEDED(file->Load(shortcut.c_str(), STGM_READ)) &&
        SUCCEEDED(link->GetPath(current, static_cast<int>(std::size(current)), nullptr, SLGP_RAWPATH)) &&
        _wcsicmp(current, target.c_str()) == 0 &&
        SUCCEEDED(link->GetWorkingDirectory(current_directory, static_cast<int>(std::size(current_directory)))) &&
        _wcsicmp(current_directory, directory.c_str()) == 0 &&
        SUCCEEDED(link->GetArguments(arguments, static_cast<int>(std::size(arguments)))) && !arguments[0])
        return;
    require(link->SetPath(target.c_str()), "Set shortcut target");
    require(link->SetWorkingDirectory(directory.c_str()), "Set shortcut directory");
    require(link->SetArguments(L""), "Set shortcut arguments");
    require(link->SetDescription(L"Aeris FPV"), "Set shortcut description");
    StagedFile staging(shortcut);
    require(file->Save(staging.path.c_str(), TRUE), "Save shortcut");
    staging.publish(shortcut);
}

fs::path install(HINSTANCE exe, const fs::path &base, const fs::path &program_menu)
{
    reject_redirected_path(base);
    fs::create_directories(base);
    const auto lock_path = base / L".setup.lock";
    reject_redirected_path(lock_path);
    Handle lock{CreateFileW(lock_path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr)};
    if (lock.value == INVALID_HANDLE_VALUE)
        win_error("Lock installation");

    const auto release = base / release_name;
    reject_redirected_path(release);
    fs::create_directories(release);
    fs::create_directories(program_menu);
    constexpr std::array names{L"build-manifest.json", L"THIRD_PARTY_NOTICES.md", L"frida-COPYING", L"nlohmann-LICENSE.MIT"};
    for (size_t i = 0; i < names.size(); ++i)
        install_file(release / names[i], resource(exe, static_cast<WORD>(102 + i)));
    const auto program = release / L"AerisFPV.exe";
    install_program(exe, program);
    install_shortcut(program_menu / L"Aeris FPV.lnk", program);
    return program;
}
} // namespace

int WINAPI wWinMain(HINSTANCE exe, HINSTANCE, PWSTR, int)
{
    try
    {
        const Apartment apartment;
#ifdef AERIS_SETUP_FIXTURE
        int count{};
        const std::unique_ptr<wchar_t *, decltype(&LocalFree)> arguments(CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
        if (!arguments || count != 2)
            return 2;
        const fs::path root(arguments.get()[1]);
        install(exe, root / L"Programs" / L"AerisFPV", root / L"Start Menu");
#else
        const auto program = install(exe, known_folder(FOLDERID_LocalAppData) / L"Programs" / L"AerisFPV",
                                     known_folder(FOLDERID_Programs));
        bool can_launch;
        {
            fpv::InteractiveInstance instance;
            can_launch = instance.acquire();
        }
        if (!can_launch)
        {
            MessageBoxW(nullptr, L"Сборка установлена. Закройте открытую Aeris FPV и запустите новую из меню «Пуск».",
                        L"Aeris FPV", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(program.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr,
                            program.parent_path().c_str(), &startup, &child))
            win_error("Launch Aeris FPV");
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
#endif
        return 0;
    }
    catch (const std::exception &error)
    {
#ifdef AERIS_SETUP_FIXTURE
        std::fprintf(stderr, "%s\n", error.what());
#else
        OutputDebugStringA(error.what());
        MessageBoxW(nullptr, L"Не удалось завершить установку. Закройте Aeris FPV, проверьте свободное место и запустите установщик ещё раз.",
                    L"Aeris FPV", MB_OK | MB_ICONERROR);
#endif
        return 1;
    }
}
