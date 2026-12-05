#include "teleport.h"
#include <iostream>
#include <stdexcept>
using namespace fpv;
int main()
{
    unsigned checks = 0;
    auto check = [&](bool x, const char *why) {
        ++checks;
        if (!x)
            throw std::runtime_error(why);
    };
    try
    {
        auto now = Clock::now();
        Snapshot s;
        s.valid = s.gameplay = true;
        s.pid = 123;
        s.generation = 9;
        s.world = 100;
        s.pc = 200;
        s.local = 300;
        s.game_state = 400;
        s.movement = 500;
        s.local_team = 0;
        s.sampled = s.camera_at = now;
        Entity self;
        self.alive = self.self = true;
        self.id = {300, 1, 10};
        self.player_state = 600;
        Entity player;
        player.alive = true;
        player.id = {700, 2, 20};
        player.player_state = 800;
        player.team = 1;
        player.player_name = "Alice";
        player.position = {70000, 0, 90};
        Entity dead = player;
        dead.id = {900, 3, 30};
        dead.alive = false;
        Entity npc = player;
        npc.id = {1000, 4, 40};
        npc.player_state = 0;
        Entity ally = player;
        ally.id = {1100, 5, 50};
        ally.team = 0;
        Entity unknown = player;
        unknown.id = {1200, 6, 60};
        unknown.team = -1;
        s.entities = {self, player, dead, npc, ally, unknown};
        for (int i = 0; i < 5; ++i)
            s.objectives.push_back({{uintptr_t(2000 + i), 10 + i, 50 + i},
                                    {double(i * 100000), 100, 300},
                                    std::string(1, char('A' + i)),
                                    i});
        auto menu = teleport_menu_data(s, "", Json::object());
        check(menu["players"].size() == 1, "list must omit self, dead actors, NPCs, allies and unknown teams");
        check(menu["players"][0][0] == "123:9:400:2:20",
              "menu selects stable identity rather than row or display name");
        check(menu["points"].size() == 5, "all available A-E shown");
        auto withDrone = s; auto dronePlayer = player;
        dronePlayer.drone = true; dronePlayer.id = {7700,77,177}; withDrone.entities.push_back(dronePlayer);
        check(teleport_menu_data(withDrone,"",Json::object())["players"].size()==1,
              "new drone entities never enter the existing player teleport list");
        std::string droneReason;
        check(!request_teleport(withDrone,"player","123:9:400:77:177",50,now,droneReason),
              "drone identity cannot be sent as a soldier teleport request");
        auto droneState = s; droneState.movement = 0; droneState.drone_control = {{"ready", true}};
        droneState.entities[0].drone = true;
        auto droneMenu = drone_menu_data(droneState, "123:9:400:2:20", Json::object());
        check(droneMenu["players"] == menu["players"] && droneMenu["selected"] == "123:9:400:2:20",
              "drone and teleport reuse the exact enemy/name roster and identity selection");
        auto flight = request_drone(droneState, "123:9:400:2:20", 1);
        check(flight.has_value(), "qualified local drone can start without soldier movement");
        Config droneConfig; droneConfig.drone_speed = 28;
        check(drone_command(droneState, *flight, droneConfig, now)["speed_mps"] == 28,
              "continuous command uses selected cruise speed");
        Config maxDrone; maxDrone.drone_speed = 200; maxDrone.validate();
        check(drone_command(droneState, *flight, maxDrone, now)["speed_mps"] == 200,
              "200 m/s survives configuration validation and command serialization");
        maxDrone.drone_speed = 201; maxDrone.validate();
        check(maxDrone.drone_speed == 200, "cruise remains bounded at 200 m/s");
        check(!request_drone(droneState, "123:9:400:5:50", 2), "forged ally is rejected by drone request");
        Config excluded=droneConfig;excluded.drone_allies={" alice ","АЛЕКСЕЙ","Alice",""};excluded.validate();
        check(excluded.drone_allies.size()==2&&excluded.drone_ally("Alice")&&excluded.drone_ally("алексей"),"ally names normalize, deduplicate and match Cyrillic");
        check(drone_menu_data(droneState,"123:9:400:2:20",Json::object(),excluded)["players"].empty(),"named ally never appears in drone roster");
        check(!request_drone(droneState,"123:9:400:2:20",3,excluded),"forged named ally request rejected");
        check(drone_command(droneState,*flight,excluded,now).is_null(),"adding ally cancels already active target");
        check(teleport_menu_data(s,"",Json::object())["players"].size()==1,"drone allies do not change teleport roster");
        auto renamed=droneState;renamed.entities[1].player_name="алексей";
        check(drone_command(renamed,*flight,excluded,now).is_null(),"new ally nickname cancels existing identity");
        auto persist=std::filesystem::temp_directory_path()/L"aeris-drone-allies-regression"/L"config.json";
        excluded.save(persist);std::string configWarning;auto restored=Config::load(persist,configWarning);
        check(configWarning.empty()&&restored.drone_allies==excluded.drone_allies,"allies survive save/restart without arming effects");
        std::filesystem::remove(persist);std::filesystem::remove(persist.parent_path());
        auto oldDrone = droneState; oldDrone.local++;
        check(drone_command(oldDrone, *flight, droneConfig, now).is_null(), "new possession cannot inherit autonomous flight");
        oldDrone = droneState; oldDrone.generation++;
        check(drone_command(oldDrone, *flight, droneConfig, now).is_null(), "retired agent generation cancels flight");
        oldDrone = droneState; oldDrone.entities[1].id.serial++;
        check(drone_command(oldDrone, *flight, droneConfig, now).is_null(), "actor reuse cancels flight rather than targeting replacement");
        oldDrone = droneState; oldDrone.entities[1].alive = false;
        check(drone_command(oldDrone, *flight, droneConfig, now).is_null(), "target death cancels continuous flight");
        oldDrone = droneState; oldDrone.entities[1].team = 0;
        check(drone_command(oldDrone, *flight, droneConfig, now).is_null(), "team switch cancels flight");
        oldDrone = droneState; oldDrone.drone_control["ready"] = false;
        check(!request_drone(oldDrone, "123:9:400:2:20", 2), "unqualified physics cannot arm");
        oldDrone = droneState; oldDrone.pid++;
        check(drone_command(oldDrone, *flight, droneConfig, now).is_null(), "process change cannot replay flight");
        oldDrone = droneState; oldDrone.game_state++;
        check(drone_command(oldDrone, *flight, droneConfig, now).is_null(), "new match cancels target instead of reusing a nick");
        check(drone_command(droneState, *flight, droneConfig, now + std::chrono::seconds(1)).is_null(),
              "stale snapshot cannot keep autopilot alive");
        std::string reason;
        auto r = request_teleport(s, "player", "123:9:400:2:20", 1, now, reason);
        check(r.has_value(), "player outside ESP500m may still be a real teleport target");
        check(!teleport_command(s, *r, now).is_null(), "valid explicit request reaches actual bridge command");
        check(!request_teleport(s, "player", "123:9:400:5:50", 2, now, reason), "forged ally row cannot queue teleport");
        check(!request_teleport(s, "player", "123:9:400:6:60", 2, now, reason), "unknown-team player is not an enemy");
        auto changed = s;
        changed.entities[1].team = s.local_team;
        check(teleport_command(changed, *r, now).is_null(), "target changed team after click: cancel before dispatch");
        check(teleport_menu_data(changed, "123:9:400:2:20", Json::object())["selected"] == "",
              "removed enemy selection is cleared instead of keeping an actionable ally");
        changed = s;
        changed.entities[1].team = -1;
        check(teleport_command(changed, *r, now).is_null(), "lost target team invalidates queued request");
        changed = s;
        changed.local_team = -1;
        check(teleport_menu_data(changed, "", Json::object())["players"].empty(), "unknown local team cannot list enemies");
        check(!request_teleport(changed, "player", "123:9:400:2:20", 2, now, reason), "unknown local team cannot request player teleport");
        check(teleport_command(changed, *r, now).is_null(), "lost local team cancels existing request");
        check(request_teleport(changed, "point", "A", 3, now, reason).has_value(), "enemy list filter must not disable actual objective selection");
        changed = s;
        changed.entities[1].id.serial = 21;
        check(teleport_command(changed, *r, now).is_null(),
              "same address/index with reused serial is never retargeted");
        changed = s;
        changed.generation++;
        check(teleport_command(changed, *r, now).is_null(), "respawn/possession invalidates queued teleport");
        changed = s;
        changed.pid++;
        check(teleport_command(changed, *r, now).is_null(), "new game process invalidates request");
        changed = s;
        changed.game_state++;
        check(teleport_command(changed, *r, now).is_null(),
              "GameState transition invalidates an already queued command");
        changed = s;
        changed.generation++;
        check(!request_teleport(changed, "player", "123:9:400:2:20", 2, now, reason),
              "old rendered row cannot select a same-index/serial player in a new session");
        check(teleport_command(s, *r, now + std::chrono::seconds(6)).is_null(), "expired request never replays");
        check(!request_teleport(s, "player", "123:9:400:1:10", 2, now, reason), "cannot teleport to self");
        check(!request_teleport(s, "player", "123:9:400:3:30", 2, now, reason), "dead player cannot be selected");
        for (char letter = 'A'; letter <= 'E'; ++letter)
        {
            auto point = request_teleport(s, "point", std::string(1, letter), uint64_t(letter), now, reason);
            check(point && teleport_command(s, *point, now)["target"]["point_index"] == letter - 'A',
                  "point button resolves its own actual actor");
        }
        check(!request_teleport(s, "point", "F", 2, now, reason), "unknown point not invented");
        auto point = request_teleport(s, "point", "A", 2, now, reason);
        changed = s;
        changed.objectives.clear();
        check(teleport_command(changed, *point, now).is_null(), "objective disappearance prevents replay");
        changed = s;
        changed.sampled -= std::chrono::seconds(1);
        check(!request_teleport(changed, "player", "123:9:400:2:20", 2, now, reason),
              "stale snapshot cannot queue action");
        check(!Config{}.json().contains("teleport"), "one-shot actions/live IDs are never saved in config");
        ContextPolicy policy;
        Config c;
        policy.update(s, c);
        c.silent = c.through_obstacles = c.fly = c.speed = true;
        c.god = c.infinite_ammo = true;
        changed = s;
        changed.local = 0;
        changed.generation++;
        changed.entities.clear();
        auto death = policy.update(changed, c);
        check(death.control && !death.session && c.silent && c.fly && c.speed,
              "death preserves chosen toggles while effects wait for qualified new ownership");
        check(c.god && c.infinite_ammo, "control loss retains survival intent for the next qualified soldier");
        changed = s;
        changed.local = 350;
        changed.generation += 2;
        policy.update(changed, c);
        check(c.silent && c.through_obstacles, "same-session respawn preserves enabled Silent options without applying to a dead pawn");
        changed.pc = 0;
        changed.world = 0;
        changed.game_state = 0;
        changed.generation++;
        policy.update(changed, c);
        check(c.silent, "temporary missing links suspend effect without erasing intent");
        changed = s;
        changed.generation += 4;
        policy.update(changed, c);
        check(c.silent, "same context recovery keeps intent");
        changed.world++;
        policy.update(changed, c);
        check(c.silent && c.through_obstacles && c.fly && c.speed && c.god && c.infinite_ammo,
              "new match retains all chosen feature toggles within the same game process");
        changed.pc++; changed.game_state++; changed.generation++;
        auto nextMatch = policy.update(changed, c);
        check(nextMatch.session && nextMatch.control && !nextMatch.process && c.silent && c.fly && c.god,
              "new controller and game state invalidate effects without erasing user choices");
        c.fly = c.infinite_ammo = false;
        changed.generation++; policy.update(changed, c);
        check(!c.fly && !c.infinite_ammo && c.silent && c.god,
              "disabled toggles stay disabled rather than restoring an earlier enabled snapshot");
        c.silent = true;
        changed.pid++;
        policy.update(changed, c);
        check(!c.silent && !c.fly && !c.speed && !c.god && !c.infinite_ammo && !c.through_obstacles, "process restart requires explicit enable for every mutating feature");
        c.silent = true;
        changed.pid = 0;
        changed.world = changed.pc = changed.game_state = 0;
        policy.update(changed, c);
        check(!c.silent, "game exit disarms intent");
        std::cout << checks << " teleport/session checks passed (isolated state; no game effect claim)\n";
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << "Failed after " << checks << ": " << e.what() << "\n";
        return 1;
    }
}
