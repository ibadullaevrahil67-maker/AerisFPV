#include "game_graphics.h"
#include "core.h"
#include <tlhelp32.h>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace fpv
{
namespace
{
constexpr float previous_frame_rate_limit = 90;
struct Entry
{
    size_t offset{};
    std::string_view value;
    float number{};
};
std::string_view trim(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t\r");
    return first == value.npos ? std::string_view{} : value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
}

Entry parse(std::string_view file)
{
    if (file.find('\0') != file.npos)
        throw std::runtime_error("game_settings_encoding");
    Entry entry{};
    std::string_view section;
    size_t offset = file.starts_with("\xef\xbb\xbf") ? 3 : 0;
    while (offset < file.size())
    {
        const auto end = file.find('\n', offset);
        auto line = trim(file.substr(offset, end == file.npos ? file.npos : end - offset));
        if (line.starts_with('[') && line.ends_with(']'))
            section = trim(line.substr(1, line.size() - 2));
        else if (section == "/Script/Engine.GameUserSettings")
        {
            if (const auto equal = line.find('='); equal != line.npos && trim(line.substr(0, equal)) == "FrameRateLimit")
            {
                if (!entry.value.empty())
                    throw std::runtime_error("game_settings_ambiguous");
                auto suffix = line.substr(equal + 1);
                entry.value = trim(suffix.substr(0, suffix.find_first_of(";#")));
                if (entry.value.empty())
                    throw std::runtime_error("game_settings_value");
                entry.offset = size_t(entry.value.data() - file.data());
                const auto last = entry.value.data() + entry.value.size();
                const auto number = std::from_chars(entry.value.data(), last, entry.number);
                if (number.ec != std::errc{} || number.ptr != last || !std::isfinite(entry.number) || entry.number < 0)
                    throw std::runtime_error("game_settings_value");
            }
        }
        if (end == file.npos)
            break;
        offset = end + 1;
    }
    if (entry.value.empty())
        throw std::runtime_error("game_frame_rate_limit_missing");
    return entry;
}

std::string read(const std::filesystem::path &path)
{
    if (std::filesystem::file_size(path) > 1024 * 1024)
        throw std::runtime_error("game_settings_file_size");
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("game_settings_read");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void atomic_write(const std::filesystem::path &path, const std::string &contents, bool replace)
{
    auto temp = path;
    temp += L".aeris-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    file.close();
    if (file && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
        return;
    std::error_code ignored;
    std::filesystem::remove(temp, ignored);
    throw std::runtime_error("game_settings_write");
}

bool game_running()
{
    const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        throw std::runtime_error("game_process_check");
    PROCESSENTRY32W process{};
    process.dwSize = sizeof(process);
    auto found = Process32FirstW(snapshot, &process);
    while (found && _wcsicmp(process.szExeFile, L"FPVKamikazeDrone-Win64-Shipping.exe") != 0 &&
           _wcsicmp(process.szExeFile, L"FPVKamikazeDrone.exe") != 0)
        found = Process32NextW(snapshot, &process);
    const auto error = found ? ERROR_SUCCESS : GetLastError();
    CloseHandle(snapshot);
    if (error != ERROR_SUCCESS && error != ERROR_NO_MORE_FILES)
        throw std::runtime_error("game_process_check");
    return found != FALSE;
}

}

std::filesystem::path game_graphics_path()
{
    return default_root().parent_path() / L"FPVKamikazeDrone" / L"Saved" / L"Config" / L"Windows" / L"GameUserSettings.ini";
}

GraphicsResult update_game_graphics(const std::filesystem::path &path, GraphicsAction action, bool check_running)
{
    if (check_running && game_running())
        return GraphicsResult::game_running;
    auto backup = path;
    backup += L".aeris-graphics.bak";
    const bool has_backup = std::filesystem::exists(backup);
    if (action == GraphicsAction::restore && !has_backup)
        return GraphicsResult::no_backup;

    const auto original = read(path);
    const auto entry = parse(original);
    const auto saved_text = has_backup ? read(backup) : std::string{};
    const auto saved = has_backup ? std::optional{parse(saved_text)} : std::nullopt;
    const bool previous_preset = saved && entry.number == previous_frame_rate_limit &&
        (saved->number == 0 || saved->number > previous_frame_rate_limit);
    auto changed = original;
    if (action == GraphicsAction::apply)
    {
        if (!previous_preset && entry.number > 0 && entry.number <= game_frame_rate_limit)
            return GraphicsResult::unchanged;
        if (!previous_preset && saved && saved->number != entry.number)
            throw std::runtime_error("game_frame_rate_changed_after_preset");
        changed.replace(entry.offset, entry.value.size(), std::to_string(game_frame_rate_limit) + ".000000");
    }
    else
    {
        if (entry.number == game_frame_rate_limit || previous_preset)
            changed.replace(entry.offset, entry.value.size(), saved->value);
    }
    if (check_running && game_running())
        return GraphicsResult::game_running;
    if (read(path) != original)
        throw std::runtime_error("game_settings_changed");
    if (action == GraphicsAction::apply && !has_backup)
        atomic_write(backup, original, false);
    if (check_running && game_running())
        return GraphicsResult::game_running;
    if (changed != original)
        atomic_write(path, changed, true);
    if (action == GraphicsAction::restore)
    {
        std::filesystem::remove(backup);
        return changed == original ? GraphicsResult::limit_already_changed : GraphicsResult::restored;
    }
    return GraphicsResult::applied;
}
}
