#pragma once
#include "core.h"
namespace fpv
{
// Separate named snapshots; autosave always continues to use root/config.json.
class ConfigLibrary
{
    std::filesystem::path directory_;
    std::filesystem::path path(const std::string &) const;
  public:
    explicit ConfigLibrary(const std::filesystem::path &root);
    std::vector<std::string> list() const;
    void save(const std::string &, const Config &) const;
    Config load(const std::string &) const;
    void remove(const std::string &) const;
};
bool valid_binding_key(int key);
std::string binding_key_name(int key);
} // namespace fpv
