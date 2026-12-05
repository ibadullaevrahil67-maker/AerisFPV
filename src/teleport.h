#pragma once
#include "core.h"
namespace fpv
{
Json drone_menu_data(const Snapshot &, const std::string &selected, const Json &result, const Config & = Config{});
std::optional<DroneRequest> request_drone(const Snapshot &, const std::string &key, uint64_t id, const Config & = Config{});
Json drone_command(const Snapshot &, const DroneRequest &, const Config &, Time now);
std::string identity_token(const Identity &);
Json teleport_menu_data(const Snapshot &, const std::string &selected, const Json &result);
std::optional<TeleportRequest> request_teleport(const Snapshot &, const std::string &kind, const std::string &key,
                                                uint64_t request_id, Time now, std::string &reason);
Json teleport_command(const Snapshot &, const TeleportRequest &, Time now);
} // namespace fpv
