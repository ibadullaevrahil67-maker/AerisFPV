#pragma once
#include <nlohmann/json.hpp>
#include <filesystem>
#include <string>

namespace echo {
using Json = nlohmann::json;
std::filesystem::path data_root();
std::filesystem::path executable_dir();
Json defaults();
Json schema();
Json normalize(const Json& source);
void atomic_write(const std::filesystem::path& path, const Json& data);
class Settings {
public:
    explicit Settings(std::filesystem::path root);
    void load();
    void save();
    const Json& get() const { return value_; }
    Json& edit() { return value_; }
    const std::filesystem::path& path() const { return path_; }
    const std::string& notification() const { return notification_; }
private:
    std::filesystem::path path_;
    Json value_;
    std::string notification_;
};
}
