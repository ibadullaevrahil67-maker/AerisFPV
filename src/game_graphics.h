#pragma once
#include <filesystem>

namespace fpv
{
inline constexpr int game_frame_rate_limit = 120;
enum class GraphicsAction { apply, restore };
enum class GraphicsResult { applied, restored, unchanged, no_backup, game_running, limit_already_changed };

std::filesystem::path game_graphics_path();
GraphicsResult update_game_graphics(const std::filesystem::path &, GraphicsAction, bool check_running = true);
}
