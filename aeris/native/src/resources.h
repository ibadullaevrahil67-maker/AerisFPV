#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace echo {
std::string resource(unsigned id);
std::string sha256(std::string_view bytes);
std::string sha256_file(const std::filesystem::path& path);
void verify_resources();
std::filesystem::path runtime_dll_path(const std::filesystem::path& data_root);
}
