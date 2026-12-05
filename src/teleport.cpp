#include "teleport.h"
#include <algorithm>
#include <sstream>
namespace fpv
{
std::string identity_token(const Identity &i)
{
    return std::to_string(i.index) + ":" + std::to_string(i.serial);
}
static std::string player_key(const Snapshot &s, const Identity &i)
{
    return std::to_string(s.pid) + ":" + std::to_string(s.generation) + ":" + std::to_string(s.game_state) + ":" +
           identity_token(i);
}
static Json identity_json(const Identity &i)
{
    std::ostringstream address;
    address << "0x" << std::hex << i.address;
    return {{"address", address.str()}, {"index", i.index}, {"serial", i.serial}};
}
static bool enemy_player(const Snapshot &s, const Entity &e)
{
    return s.local_team >= 0 && e.team >= 0 && e.team != s.local_team && e.alive && !e.self && !e.drone && e.id.address &&
           e.player_state && finite(e.position);
}
static Json enemy_rows(const Snapshot &s, const Config *c = nullptr)
{
    std::vector<const Entity *> rows;
    for (const auto &e : s.entities) if (enemy_player(s, e) && (!c || !c->drone_ally(e.player_name))) rows.push_back(&e);
    std::sort(rows.begin(), rows.end(), [](auto a, auto b) {
        return a->player_name == b->player_name ? a->id < b->id : a->player_name < b->player_name;
    });
    Json result = Json::array();
    for (auto e : rows) {
        auto label = e->player_name.empty() ? "Игрок #" + std::to_string(e->id.index) : e->player_name;
        label += " · " + std::to_string(int(distance_m(s.camera.position, e->position))) + " м";
        result.push_back(Json::array({player_key(s, e->id), label}));
    }
    return result;
}
Json drone_menu_data(const Snapshot &s, const std::string &selected, const Json &runtime, const Config &c)
{
    Json data = {{"players", Json::array()}, {"selected", ""}, {"status", ""}, {"ready", false}};
    if (gameplay_session_active(s, Clock::now())) {
        data["players"] = enemy_rows(s, &c);
        for (const auto &row : data["players"]) if (row[0] == selected) data["selected"] = selected;
        data["ready"] = s.drone_control.value("ready", false);
    }
    if (runtime.contains("drone_reason")) data["status"] = runtime["drone_reason"];
    return data;
}
std::optional<DroneRequest> request_drone(const Snapshot &s, const std::string &key, uint64_t id, const Config &c)
{
    if (!id || !gameplay_session_active(s, Clock::now()) || !s.drone_control.value("ready", false)) return {};
    for (const auto &e : s.entities) if (enemy_player(s, e) && !c.drone_ally(e.player_name) && player_key(s, e.id) == key)
        return DroneRequest{s.pid, s.generation, id, s.world, s.local, s.game_state, e.id};
    return {};
}
Json drone_command(const Snapshot &s, const DroneRequest &r, const Config &c, Time now)
{
    if (s.pid != r.pid || s.generation != r.generation || s.world != r.world || s.local != r.local ||
        s.game_state != r.game_state || !gameplay_session_active(s, now) || !s.drone_control.value("ready", false)) return nullptr;
    for (const auto &e : s.entities) if (e.id == r.target && enemy_player(s, e) && !c.drone_ally(e.player_name)) {
        auto target = identity_json(e.id);
        target.update({{"player_state", identity_json({e.player_state,0,0})["address"]}, {"team", e.team}, {"team_source", e.team_source}});
        return {{"id", r.id}, {"generation", r.generation}, {"target", target}, {"speed_mps", c.drone_speed}};
    }
    return nullptr;
}
Json teleport_menu_data(const Snapshot &s, const std::string &selected, const Json &result)
{
    Json data = {{"players", Json::array()},
                 {"points", Json::array()},
                 {"selected", ""},
                 {"status", ""}};
    if (gameplay_session_active(s, Clock::now()) && s.movement)
    {
        data["players"] = enemy_rows(s);
        for (const auto &row : data["players"]) if (row[0] == selected) data["selected"] = selected;
        for (const auto &o : s.objectives)
            data["points"].push_back(o.label);
    }
    auto state = result.value("state", std::string{});
    if (result.value("generation", s.generation) != s.generation)
        state.clear();
    if (state == "pending")
        data["status"] = "Ожидает игрового потока";
    if (state == "applied_local")
        data["status"] = "Локальное перемещение выполнено; сервер ещё не подтверждён";
    if (state == "returned")
        data["status"] = "Позиция вернулась обратно; причина уточняется в диагностике";
    if (state == "corrected")
        data["status"] = "Позиция возвращена обработчиком сетевого перемещения";
    if (state == "uncertain")
        data["status"] = "Результат перемещения не подтверждён; автоматический повтор отключён";
    if (state == "rejected" || state == "cancelled")
        data["status"] = result.value("reason", std::string{}) == "server_authority_required"
                             ? "Не выполнено: требуется выполнение на сервере"
                             : "Не выполнено: " + result.value("reason", std::string{});
    return data;
}
std::optional<TeleportRequest> request_teleport(const Snapshot &s, const std::string &kind, const std::string &key,
                                                uint64_t id, Time now, std::string &reason)
{
    reason.clear();
    if (!id || !gameplay_session_active(s, now) || !s.movement)
    {
        reason = "living_controlled_soldier_required";
        return {};
    }
    TeleportRequest r{id, s.generation, s.pid, s.world, s.local, s.game_state, {}, kind, key, now};
    if (kind == "player")
    {
        for (const auto &e : s.entities)
            if (enemy_player(s, e) && player_key(s, e.id) == key)
            {
                r.target = e.id;
                return r;
            }
    }
    else if (kind == "point" && key.size() == 1 && key[0] >= 'A' && key[0] <= 'E')
    {
        for (const auto &o : s.objectives)
            if (o.label == key && o.id.address && finite(o.position))
            {
                r.target = o.id;
                return r;
            }
    }
    reason = "target_no_longer_available";
    return {};
}
Json teleport_command(const Snapshot &s, const TeleportRequest &r, Time now)
{
    if (!fresh(r.created, now, std::chrono::seconds(5)) || r.pid != s.pid || r.generation != s.generation ||
        r.world != s.world || r.local != s.local || r.game_state != s.game_state || !gameplay_session_active(s, now) ||
        !s.movement)
        return nullptr;
    Json target = identity_json(r.target);
    if (r.kind == "player")
    {
        auto e = std::find_if(s.entities.begin(), s.entities.end(), [&](const auto &e) {
            return e.id == r.target && enemy_player(s, e);
        });
        if (e == s.entities.end())
            return nullptr;
        target["player_state"] = identity_json({e->player_state, 0, 0})["address"];
        target["team_source"] = e->team_source;
        target["team"] = e->team;
    }
    else
    {
        auto o = std::find_if(s.objectives.begin(), s.objectives.end(), [&](const auto &o) {
            return o.id == r.target && o.label == r.label && finite(o.position);
        });
        if (o == s.objectives.end())
            return nullptr;
        target["point_index"] = o->index;
    }
    return {{"id", r.id},
            {"kind", r.kind},
            {"target", target},
            {"label", r.label},
            {"age_ms", std::chrono::duration<double, std::milli>(now - r.created).count()}};
}
} // namespace fpv
