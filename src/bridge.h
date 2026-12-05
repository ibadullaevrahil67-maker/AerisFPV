#pragma once
#include "core.h"
namespace fpv
{
class Bridge
{
    struct Impl;
    std::unique_ptr<Impl> impl_;

  public:
    explicit Bridge(Log &);
    ~Bridge();
    Bridge(const Bridge &) = delete;
    void update(const Snapshot &, const Config &, bool menu_open,
                const std::optional<TeleportRequest> &request = std::nullopt,
                const std::optional<DroneRequest> &drone = std::nullopt, bool maintain_connection = false);
    bool stop();
    Json status() const;
    static Json component_check(Log &);
};
} // namespace fpv
