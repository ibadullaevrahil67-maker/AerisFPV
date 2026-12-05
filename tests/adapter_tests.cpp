#include "adapter.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string_view>
using namespace fpv;
namespace fpv
{
// Uses real read-only RPM against this test's own allocated memory. It cannot
// select a game PID or inject synthetic data into the production application.
struct AdapterTestAccess
{
    struct Item
    {
        uintptr_t object{};
        uint32_t flags{};
        int cluster{}, serial{}, pad{};
    };
    std::array<unsigned char, 131072> names{};
    std::array<unsigned char, 32> pool{}, array{};
    std::array<Item, 512> items{};
    uintptr_t chunk = reinterpret_cast<uintptr_t>(items.data());
    std::vector<std::unique_ptr<unsigned char[]>> allocations;
    unsigned cursor{};
    int checks{};
    Adapter adapter;
    template <class T> static void write(uintptr_t p, T value)
    {
        memcpy(reinterpret_cast<void *>(p), &value, sizeof(value));
    }
    void check(bool value, const char *why)
    {
        ++checks;
        if (!value)
            throw std::runtime_error(why);
    }
    uint32_t name(std::string s)
    {
        unsigned id = cursor / 2;
        write(reinterpret_cast<uintptr_t>(names.data()) + cursor, uint16_t(s.size() << 6));
        memcpy(names.data() + cursor + 2, s.data(), s.size());
        cursor = (cursor + 2 + unsigned(s.size()) + 1) & ~1u;
        write(reinterpret_cast<uintptr_t>(pool.data()) + 12, cursor);
        return id;
    }
    uintptr_t make(std::string n, uintptr_t cls = 0, uintptr_t super = 0)
    {
        auto mem = std::make_unique<unsigned char[]>(4096);
        auto p = reinterpret_cast<uintptr_t>(mem.get());
        allocations.push_back(std::move(mem));
        int index = int(allocations.size() - 1);
        write(p + 12, index);
        write(p + 16, cls);
        write(p + 24, name(n));
        write(p + 64, super);
        items[index] = {p, 0, 0, index + 100, 0};
        write(reinterpret_cast<uintptr_t>(array.data()) + 20, index + 1);
        return p;
    }
    AdapterTestAccess()
    {
        check(adapter.reader_.open(GetCurrentProcessId()), "read-only self handle");
        auto base = adapter.reader_.base;
        adapter.profile_["name_pool_rva"] = reinterpret_cast<uintptr_t>(pool.data()) - base;
        adapter.profile_["object_array_rva"] = reinterpret_cast<uintptr_t>(array.data()) - base;
        write(reinterpret_cast<uintptr_t>(pool.data()) + 16, reinterpret_cast<uintptr_t>(names.data()));
        write(reinterpret_cast<uintptr_t>(array.data()), reinterpret_cast<uintptr_t>(&chunk));
    }
    void crate_geometry(){
        auto meta=adapter.classes_.at("Class");
        auto actorType=make("Actor",meta),levelType=make("Level",meta),meshType=make("StaticMeshComponent",meta);
        auto baseType=make("BP_Pickup_Base_C",meta,actorType),dronePickup=make("BP_Pickup_Drone_C",meta,baseType);
        auto concrete=make("BP_FPVBox_IEDW1_C",meta,dronePickup),ammoType=make("BP_Pickup_Ammo_C",meta,baseType);
        auto pg7=make("BP_Pickup_FPV_PG7VS_C",meta,dronePickup),vog=make("BP_Pickup_Striker_VOG17M_C",meta,dronePickup);
        auto lightingFixture=make("FixtureLightDronePickup",meta,dronePickup);
        for(auto c:{actorType,levelType,meshType,baseType,dronePickup,concrete,ammoType,pg7,vog,lightingFixture})
            adapter.register_class(adapter.live_object(c));
        auto world=make("CrateWorld"),level=make("CrateLevel",levelType),crate=make("RealCrate",concrete),mesh=make("CrateMesh",meshType);
        write(level+32,world);write(crate+32,level);write(mesh+32,crate);write(crate+912,mesh);
        write(crate+944,3);write(crate+960,3);write(crate+964,uint8_t{0});
        const std::array<float,4> blue{0.f, 0.205254f, 0.573959f, 1.f};
        const std::array<float,4> red{0.573959f, 0.f, 0.f, 1.f};
        const std::array<float,4> yellow{1.f, 0.437644f, 0.f, 1.f};
        write(crate+1136,blue);
        write(mesh+416,uint8_t{32});
        const std::array<double,7> bounds{10000,0,1000,50,45,35,65};
        std::memcpy(reinterpret_cast<void*>(mesh+264),bounds.data(),56);
        auto code=make("CrateBoundsCode");const auto signature=adapter.profile_["drone"]["component_bounds"]["code_hex"].get<std::string>();
        for(size_t i=0;i<signature.size()/2;++i)write(code+256+i,uint8_t(std::stoul(signature.substr(i*2,2),nullptr,16)));
        adapter.profile_["drone"]["component_bounds"]["code_rva"]=code+256-adapter.reader_.base;
        Snapshot s;s.world=world;const auto now=Clock::now();auto o=adapter.live_object(crate);
        auto result=adapter.drone_crate(o,s,now);
        check(result&&result->count==3&&result->extent.x==50&&result->position.x==10000,"read-only crate uses measured owned static mesh even if bCanPickup false");
        check(s.entities.empty(),"reading crate populated gameplay target list");
        write(crate+944,0);check(!adapter.drone_crate(o,s,now),"empty pickup rejected");write(crate+944,3);
        write(crate+944,4);check(!adapter.drone_crate(o,s,now),"invalid item count rejected");write(crate+944,3);
        write(crate+88,uint8_t{128});check(!adapter.drone_crate(o,s,now),"hidden crate rejected");write(crate+88,uint8_t{});
        write(mesh+417,uint8_t{8});check(!adapter.drone_crate(o,s,now),"hidden mesh rejected");write(mesh+417,uint8_t{});
        write(mesh+416,uint8_t{});check(!adapter.drone_crate(o,s,now),"invisible mesh rejected");write(mesh+416,uint8_t{32});
        write(mesh+32,level);check(!adapter.drone_crate(o,s,now),"foreign component rejected");write(mesh+32,crate);
        s.world=world+64;check(!adapter.drone_crate(o,s,now),"old-map crate rejected");s.world=world;
        write(crate+16,ammoType);check(!adapter.drone_crate(adapter.live_object(crate),s,now),"ammo pickup not mistaken for drone crate");write(crate+16,concrete);
        write(crate+16,pg7);write(crate+1136,red);
        check(adapter.drone_crate(adapter.live_object(crate),s,now).has_value(),"red PG7VS crate accepted");
        write(crate+1136,yellow);
        check(!adapter.drone_crate(adapter.live_object(crate),s,now),"combat class with a yellow foam color rejected");
        write(crate+16,vog);
        check(!adapter.drone_crate(adapter.live_object(crate),s,now),"yellow Striker pickup excluded even with the same box model");
        write(crate+16,lightingFixture);check(!adapter.drone_crate(adapter.live_object(crate),s,now),"unlisted drone subtype rejected with otherwise valid geometry");
        write(crate+16,dronePickup);check(!adapter.drone_crate(adapter.live_object(crate),s,now),"generic drone pickup rejected");
        write(crate+16,concrete);write(crate+1136,blue);
        auto index=adapter.live_object(mesh).index;items[index].serial++;
        check(!adapter.drone_crate(o,s,now)||adapter.drone_crate(o,s,now)->mesh.serial==items[index].serial,"reused mesh cannot retain old serial");
        items[index].object=0;check(!adapter.drone_crate(o,s,now),"expired mesh rejected");items[index].object=mesh;
        write(mesh+288,std::numeric_limits<double>::quiet_NaN());check(!adapter.drone_crate(o,s,now),"nonfinite bounds rejected");write(mesh+288,50.);
        write(code+256,uint8_t{});check(!adapter.drone_crate(o,s,now),"unqualified bounds contract rejected");
        adapter.crate_candidates_.push_back(o);adapter.reset();
        check(adapter.crate_candidates_.empty(),"process reset preserved old crate candidates");
    }
    void process_selection() {
        Adapter resolver;
        wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
        resolver.profile_["sha256"]=sha256(exe);
        Snapshot s;
        check(resolver.select_process({0,GetCurrentProcessId()},s),"inaccessible orphan blocked exact-build process");
        check(resolver.reader_.pid==GetCurrentProcessId()&&s.connection["unreadable"]==1,"resolver selected wrong PID or lost rejection reason");
        resolver.reader_.close();
        check(!resolver.select_process({0},s)&&!resolver.reader_.pid,"unreadable candidate selected");
        resolver.profile_["sha256"]=std::string(64,'0');
        check(!resolver.select_process({GetCurrentProcessId()},s)&&s.state=="incompatible_version","wrong executable hash admitted");
    }
    int run()
    {
        auto t = Clock::now();
        auto initial = adapter.sample();
        check(initial->state == "connecting" && initial->reason == "waiting_for_game_object_catalog",
              "production sampler waits for uninitialized engine instead of permanently losing data");
        name("None");
        auto meta = make("Class");
        write(meta + 16, meta);
        check(!adapter.bootstrap(t + std::chrono::seconds(2)), "partial catalog remains connecting");
        auto world = make("World", meta), character = make("FPVCharacter", meta), function = make("Function", meta);
        check(adapter.bootstrap(t + std::chrono::seconds(4)),
              "later engine class initialization recovers without reopen");
        check(adapter.classes_.at("World") == world, "fresh class catalog used");
        const auto immunityName = name("Gameplay.DamageImmunity"), magazineName = name("Weapon.MagazineAmmo");
        name("Weapon.MagazineSize"); name("Weapon.SpareAmmo");
        Snapshot survivalState; adapter.survival(survivalState);
        check(survivalState.survival["tags"]["immunity"]["index"] == immunityName &&
              survivalState.survival["tags"]["magazine"]["index"] == magazineName,
              "tag names are resolved from this process rather than stale profile indices");
        auto bp = make("BP_Character_Base_C", meta, character), stateClass = make("BP_PlayerState_C", meta);
        auto ps = make("PlayerStateInstance", stateClass), soldier = make("SoldierInstance", bp);
        write(soldier + 2040, ps); // inspected Blueprint CurPlayerState
        adapter.character_classes_[bp] = false;
        adapter.refresh_characters();
        check(adapter.is_a(bp, "BP_Character_Base_C"), "streamed class registered incrementally");
        check(adapter.characters_.size() == 1, "negative pre-load character classification invalidated");
        std::string source;
        auto obj = adapter.live_object(soldier);
        check(adapter.player_state(obj, source) == ps && source == "BP_Character_Base_C.CurPlayerState",
              "unpossessed living pilot retains qualified team state");
        write(soldier + 712, ps);
        check(adapter.player_state(obj, source) == ps && source == "Pawn.PlayerState", "current Pawn state preferred");
        write(soldier + 712, uintptr_t{});
        auto psIndex = *reinterpret_cast<int *>(ps + 12);
        items[psIndex].object = 0;
        check(!adapter.player_state(obj, source), "expired Blueprint player state never used");
        items[psIndex].object = ps;
        auto pawnClass = make("Pawn", meta), droneClass = make("FPVDrone", meta, pawnClass);
        auto droneBP = make("BP_Kamikaze_C", meta, droneClass), drone = make("DroneInstance", droneBP);
        auto healthClass = make("FPVHealthSet", meta), hcClass = make("FPVHealthComponent", meta);
        auto droneOff = [&](const char *type, const char *key) { return adapter.profile_["types"][type]["fields"][key]["offset"].get<int>(); };
        const auto pilotDroneHealth = make("PilotDroneHealth", healthClass);
        const auto pilotDroneHealthComponent = make("PilotDroneHealthComponent", hcClass);
        write(drone + droneOff("FPVDrone", "HealthSet"), pilotDroneHealth);
        write(drone + droneOff("FPVDrone", "HealthComponent"), pilotDroneHealthComponent);
        const auto pilotDroneHp = pilotDroneHealth + droneOff("FPVHealthSet", "Health") + 12;
        write(pilotDroneHp, 100.f);
        write(pilotDroneHealthComponent + droneOff("FPVHealthComponent", "DeathState"), uint8_t{});
        adapter.register_class(adapter.live_object(pawnClass));
        adapter.register_class(adapter.live_object(droneClass));
        write(ps + 800, drone); write(drone + 712, ps);
        check(adapter.drone_operator(obj, ps), "reciprocal current FPVDrone possession marks the soldier as operator");
        write(pilotDroneHp, 0.f);
        check(!adapter.drone_operator(obj, ps), "a destroyed drone does not keep its detached operator visible");
        write(pilotDroneHp, 100.f);
        write(ps + 800, soldier);
        check(!adapter.drone_operator(obj, ps), "ordinary soldier possession does not mark an operator");
        write(ps + 800, drone); write(drone + 712, uintptr_t{});
        check(!adapter.drone_operator(obj, ps), "one-way stale drone relation cannot mark an operator");
        write(drone + 712, ps);
        auto droneIndex = *reinterpret_cast<int *>(drone + 12);
        items[droneIndex].object = 0;
        check(!adapter.drone_operator(obj, ps), "expired drone cannot mark an operator");
        items[droneIndex].object = drone;
        write(soldier + 2040, uintptr_t{});
        check(!adapter.drone_operator(obj, ps), "old soldier player state cannot mark another player's operator");
        write(soldier + 2040, ps); write(ps + 800, uintptr_t{});
        auto droneBase = make("BP_Drone_Base_C", meta, droneClass), flyingType = make("BP_FPV_Test_C", meta, droneBase);
        auto bodyClass = make("SkeletalMeshComponent", meta);
        for (auto cls : {droneBase, healthClass, hcClass, bodyClass}) adapter.register_class(adapter.live_object(cls));
        auto flying = make("FlyingTest", flyingType), body = make("BodyTest", bodyClass);
        auto droneHS = make("DroneHealth", healthClass), droneHC = make("DroneHC", hcClass), nativeCode = make("CodeFixture");
        write(body + 32, flying); write(flying + 928, body); write(flying + 832, droneHS); write(flying + 848, droneHC);
        write(flying + 712, ps); write(ps + 800, flying); write(ps + 916, 1);
        write(droneHS + droneOff("FPVHealthSet", "Health") + 12, 100.f);
        write(droneHS + droneOff("FPVHealthSet", "MaxHealth") + 12, 100.f);
        const std::array<double,7> actualBounds{1000,0,0,17,17,12,18};
        std::memcpy(reinterpret_cast<void *>(body+264),actualBounds.data(),56);
        const auto signature = adapter.profile_["drone"]["component_bounds"]["code_hex"].get<std::string>();
        for (size_t i = 0; i < signature.size()/2; ++i) write(nativeCode + 256 + i, uint8_t(std::stoul(signature.substr(i*2,2),nullptr,16)));
        adapter.profile_["drone"]["component_bounds"]["code_rva"] = nativeCode + 256 - adapter.reader_.base;
        Snapshot droneSnapshot;
        auto flyingObject = adapter.live_object(flying);
        auto flyingEntity = adapter.drone_entity(flyingObject, t, droneSnapshot);
        check(flyingEntity && flyingEntity->drone && flyingEntity->team == 1 && flyingEntity->position.x == 1000 &&
                  flyingEntity->bounds_extent.z == 12 && !flyingEntity->pose_valid,
              "production drone reader uses genuine engine bounds and drone health without synthesizing bones");
        write(flying+1040,uint8_t{1});
        check(!adapter.drone_entity(flyingObject,t,droneSnapshot), "broken drone is excluded"); write(flying+1040,uint8_t{});
        write(ps+800,soldier);
        check(!adapter.drone_entity(flyingObject,t,droneSnapshot), "drone without reciprocal current possession is excluded"); write(ps+800,flying);
        write(nativeCode+256,uint8_t{});
        check(!adapter.drone_entity(flyingObject,t,droneSnapshot), "unknown native bounds layout fails closed");
        write(nativeCode+256,uint8_t(std::stoul(signature.substr(0,2),nullptr,16)));
        auto bodyIndex=adapter.live_object(body).index; items[bodyIndex].object=0;
        check(!adapter.drone_entity(flyingObject,t,droneSnapshot), "expired drone body is excluded before geometry reads"); items[bodyIndex].object=body;
        auto spectatorClass=make("BP_Spectator_C",meta,droneBase); adapter.register_class(adapter.live_object(spectatorClass));
        write(flying+16,spectatorClass);
        check(!adapter.drone_entity(adapter.live_object(flying),t,droneSnapshot), "spectator camera never becomes a drone target");
        write(flying+16,flyingType);
        auto fpvClass = make("BP_Drone_FPV_C",meta,droneBase);
        adapter.register_class(adapter.live_object(fpvClass)); write(flyingType+64,fpvClass);
        auto levelClass = make("Level",meta), settingsClass = make("WorldSettings",meta);
        adapter.register_class(adapter.live_object(settingsClass));
        auto flightWorld = make("FlightWorld",world), flightLevel = make("FlightLevel",levelClass), flightSettings = make("FlightSettings",settingsClass);
        auto physicsVtable = make("PhysicsVtableFixture");
        write(flightLevel+32,flightWorld);write(flightSettings+32,flightLevel);
        write(flightWorld+adapter.offset("World","PersistentLevel"),flightLevel);
        write(flightLevel+adapter.offset("Level","WorldSettings"),flightSettings);
        write(flightSettings+adapter.offset("WorldSettings","WorldGravityZ"),-980.f);
        write(flightSettings+adapter.offset("WorldSettings","bWorldGravitySet"),uint8_t{1});
        write(flying+adapter.offset("BP_Drone_Base_C","bIsControlled"),uint8_t{1});
        write(body,physicsVtable);
        write(physicsVtable+adapter.profile_["drone_control"]["force_vtable_offset"].get<int>(),
              adapter.reader_.base+adapter.profile_["drone_control"]["force_rva"].get<uintptr_t>());
        Snapshot flightSnapshot;flightSnapshot.local=flying;flightSnapshot.world=flightWorld;
        flyingEntity->self=true;flyingEntity->bounds_at=Clock::now();flightSnapshot.entities.push_back(*flyingEntity);
        adapter.drone_control(flightSnapshot);
        check(flightSnapshot.drone_control.value("ready",false),"live FPV physics controller resolves genuine body and world gravity identity");
        write(flightSettings+adapter.offset("WorldSettings","bWorldGravitySet"),uint8_t{});
        adapter.drone_control(flightSnapshot);
        check(flightSnapshot.drone_control.value("ready",false),"replicated world gravity is valid on clients without transient lazy-cache flag");
        write(flying+adapter.offset("BP_Drone_Base_C","bIsControlled"),uint8_t{});adapter.drone_control(flightSnapshot);
        check(!flightSnapshot.drone_control.value("ready",false),"uncontrolled drone cannot qualify autopilot");
        write(flying+adapter.offset("BP_Drone_Base_C","bIsControlled"),uint8_t{1});
        write(flightLevel+adapter.offset("Level","WorldSettings"),ps);adapter.drone_control(flightSnapshot);
        check(!flightSnapshot.drone_control.value("ready",false),"unrelated live world-settings pointer cannot qualify gravity");
        write(flightLevel+adapter.offset("Level","WorldSettings"),flightSettings);
        write(flightSettings+adapter.offset("WorldSettings","WorldGravityZ"),std::numeric_limits<float>::quiet_NaN());adapter.drone_control(flightSnapshot);
        check(!flightSnapshot.drone_control.value("ready",false),"invalid physical gravity cannot arm guidance");
        write(flightSettings+adapter.offset("WorldSettings","WorldGravityZ"),-980.f);
        flightSnapshot.entities[0].bounds_at=Clock::now()-std::chrono::seconds(1);adapter.drone_control(flightSnapshot);
        check(!flightSnapshot.drone_control.value("ready",false),"stale local physical bounds cannot arm guidance");
        write(ps+800,uintptr_t{});

        auto ga = make("GA_WeaponFire_C", meta), uf = make("ApplySpread", function);
        write(uf + 32, ga);
        write(uf + 0xb4, uint8_t{3});
        write(uf + 0xb6, uint16_t{56});
        write(uf + 0xd8, adapter.reader_.base + adapter.profile_["native"]["process_internal_rva"].get<uintptr_t>());
        adapter.qualify_function(adapter.live_object(uf));
        check(adapter.functions_.size() == 1, "qualified function captured");
        auto primitive = make("PrimitiveComponent", meta), componentTrace = make("K2_LineTraceComponent", function);
        write(componentTrace + 32, primitive);
        write(componentTrace + 0xb4, uint8_t{10});
        write(componentTrace + 0xb6, uint16_t{369});
        write(componentTrace + 0xb0, uint32_t{0x4c20403});
        write(componentTrace + 0xd8, adapter.reader_.base + uintptr_t{0x38b4ab1});
        adapter.qualify_function(adapter.live_object(componentTrace));
        check(!adapter.functions_.contains("PrimitiveComponent.K2_LineTraceComponent"), "unexpected component trace native thunk is not qualified");
        write(componentTrace + 0xd8, adapter.reader_.base + uintptr_t{0x38b4ab0});
        write(componentTrace + 0xb0, uint32_t{});
        adapter.qualify_function(adapter.live_object(componentTrace));
        check(!adapter.functions_.contains("PrimitiveComponent.K2_LineTraceComponent"), "unexpected component trace flags are rejected");
        write(componentTrace + 0xb0, uint32_t{0x4c20403});
        adapter.qualify_function(adapter.live_object(componentTrace));
        check(adapter.functions_.contains("PrimitiveComponent.K2_LineTraceComponent"), "exact native ABI component query is qualified");
        auto kismet = make("KismetSystemLibrary", meta), sphereTrace = make("SphereTraceSingleForObjects", function);
        write(sphereTrace + 32, kismet);
        write(sphereTrace + 0xb4, uint8_t{14});
        write(sphereTrace + 0xb6, uint16_t{409});
        write(sphereTrace + 0xb0, uint32_t{0x4c22403});
        write(sphereTrace + 0xd8, adapter.reader_.base + uintptr_t{0x3ea57c1});
        adapter.qualify_function(adapter.live_object(sphereTrace));
        check(!adapter.functions_.contains("KismetSystemLibrary.SphereTraceSingleForObjects"), "muzzle sphere trace rejects a different native thunk");
        write(sphereTrace + 0xd8, adapter.reader_.base + uintptr_t{0x3ea57c0});
        write(sphereTrace + 0xb6, uint16_t{401});
        adapter.qualify_function(adapter.live_object(sphereTrace));
        check(!adapter.functions_.contains("KismetSystemLibrary.SphereTraceSingleForObjects"), "muzzle sphere trace rejects line-trace parameter layout");
        write(sphereTrace + 0xb6, uint16_t{409});
        adapter.qualify_function(adapter.live_object(sphereTrace));
        check(adapter.functions_.contains("KismetSystemLibrary.SphereTraceSingleForObjects"), "exact muzzle sphere trace ABI is qualified");
        auto modeBase = make("GameModeBase", meta), modeClass = make("BP_ConquestGameMode_C", meta, modeBase);
        adapter.register_class(adapter.live_object(modeBase));
        auto mode = make("AuthorityMode", modeClass), worldInstance = make("RuntimeWorld", world);
        auto controller = make("OwnedController", meta);
        Snapshot authoritative;
        authoritative.world = worldInstance;
        authoritative.pc = controller;
        authoritative.local = soldier;
        const auto off = [&](const char *type, const char *field) { return adapter.offset(type, field); };
        write(worldInstance + off("World", "AuthorityGameMode"), mode);
        write(controller + off("Controller", "Pawn"), soldier);
        write(soldier + off("Pawn", "Controller"), controller);
        write(soldier + off("Actor", "Role"), uint8_t{3});
        write(controller + off("Actor", "Role"), uint8_t{3});
        adapter.authority(authoritative);
        check(authoritative.server_authority && authoritative.authority_mode.address == mode &&
                  authoritative.authority_mode.serial == adapter.live_object(mode).serial,
              "authority requires a live qualified GameMode and reciprocal owned authority roles");
        write(soldier + off("Actor", "Role"), uint8_t{2});
        adapter.authority(authoritative);
        check(!authoritative.server_authority && !authoritative.authority_mode.address && authoritative.local_role == 2,
              "client role clears prior authority metadata rather than retaining host capability");
        write(soldier + off("Actor", "Role"), uint8_t{3});
        write(worldInstance + off("World", "AuthorityGameMode"), uintptr_t{});
        adapter.authority(authoritative);
        check(!authoritative.server_authority, "authority role without GameMode is not a server path");
        write(worldInstance + off("World", "AuthorityGameMode"), ps);
        adapter.authority(authoritative);
        check(!authoritative.server_authority, "unrelated live object cannot impersonate authority GameMode");
        write(worldInstance + off("World", "AuthorityGameMode"), mode);
        const auto modeIndex = adapter.live_object(mode).index;
        items[modeIndex].object = 0;
        adapter.authority(authoritative);
        check(!authoritative.server_authority, "destroyed GameMode is not trusted through its stale world pointer");
        items[modeIndex].object = mode;
        adapter.movement_path_ = 123;
        adapter.measured_speed_ = 7;
        adapter.movement_measurement_ = t;
        adapter.reset();
        check(adapter.functions_.empty() && adapter.function_objects_.empty(),
              "disconnect discards all old function addresses and serials");
        check(adapter.names_.empty() && adapter.classes_.empty() && adapter.characters_.empty(),
              "disconnect discards process-specific catalogs");
        check(!adapter.catalog_ready_ && adapter.bootstrap_attempt_ == Time{}, "new process must bootstrap again");
        check(adapter.measured_speed_ == 0 && adapter.movement_path_ == 0 && adapter.movement_measurement_ == Time{},
              "movement measurement cannot cross process boundary");
        auto generation = adapter.generation_;
        adapter.reset();
        adapter.reset();
        check(adapter.generation_ == generation, "waiting for absent game does not change generation each poll");
        check(adapter.reader_.open(GetCurrentProcessId()), "new read-only handle opens after reset");
        write(componentTrace + 0xb0, uint32_t{});
        write(sphereTrace + 0xb0, uint32_t{});
        check(adapter.bootstrap(Clock::now()), "second connection discovers fresh catalogs");
        check(adapter.functions_.size() == 1, "function requalified from new connection, not retained");
        check(!adapter.functions_.contains("PrimitiveComponent.K2_LineTraceComponent"),
              "reconnect does not retain a formerly qualified component query whose ABI no longer matches");
        check(!adapter.functions_.contains("KismetSystemLibrary.SphereTraceSingleForObjects"),
              "reconnect discards the muzzle trace when its formerly valid flags change");
        auto after = adapter.sample();
        check(after->pid == GetCurrentProcessId() && after->reason == "world_controller_camera_unavailable",
              "production sampler advances past catalog initialization without a reconnect");
        return checks;
    }
    void process_restart()
    {
        wchar_t exe[32768]{};
        GetModuleFileNameW(nullptr, exe, 32768);
        Reader reader;
        uintptr_t bases[2]{};
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            auto eventName = L"Local\\AerisFpvReaderFixture-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                             std::to_wstring(attempt);
            HANDLE readyEvent = CreateEventW(nullptr, TRUE, FALSE, eventName.c_str());
            check(readyEvent != nullptr, "own process readiness event created");
            std::wstring command = L"\"" + std::wstring(exe) + L"\" --reader-child " + eventName;
            STARTUPINFOW startup{sizeof(startup)};
            PROCESS_INFORMATION child{};
            check(CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                 nullptr, nullptr, &startup, &child),
                  "own child process starts");
            bool early = reader.open(child.dwProcessId);
            bool earlyClean = early || (!reader.pid && !reader.base && !reader.running());
            reader.close();
            ResumeThread(child.hThread);
            bool ready = WaitForSingleObject(readyEvent, 5000) == WAIT_OBJECT_0;
            bool opened = reader.open(child.dwProcessId);
            bool running = reader.running();
            bool image = reader.value<uint16_t>(reader.base) == 0x5a4d;
            bases[attempt] = reader.base;
            Adapter resolver;resolver.profile_["sha256"]=sha256(exe);Snapshot selection;
            check(!resolver.select_process({GetCurrentProcessId(),child.dwProcessId},selection)&&
                  selection.state=="ambiguous_process"&&!resolver.reader_.pid,
                  "two actual compatible processes must never select the first blindly");
            TerminateProcess(child.hProcess, 0);
            WaitForSingleObject(child.hProcess, 2000);
            bool exited = !reader.running();
            reader.close();
            CloseHandle(child.hThread);
            CloseHandle(child.hProcess);
            CloseHandle(readyEvent);
            check(earlyClean, "opening loader-incomplete process must either succeed fully or retain no handle/base");
            check(ready, "own child acknowledges normal runtime initialization");
            check(opened && running && image, "fresh child read handle and PE base validated");
            check(exited, "old process handle detects termination");
            check(!reader.pid && !reader.base && !reader.running(), "closed process retains no identity/base");
        }
        check(bases[0] && bases[1], "read-only Reader reopens second actual process");
    }
};
} // namespace fpv
int main(int argc, char **argv)
{
    if (argc > 1 && std::string_view(argv[1]) == "--reader-child")
    {
        HANDLE ready = argc > 2 ? OpenEventA(EVENT_MODIFY_STATE, FALSE, argv[2]) : nullptr;
        if (ready)
        {
            SetEvent(ready);
            CloseHandle(ready);
        }
        Sleep(30000);
        return 0;
    }
    try
    {
        AdapterTestAccess fixture;
        auto checks = fixture.run();
        fixture.process_restart();
        fixture.process_selection();
        fixture.crate_geometry();
        checks = fixture.checks;
        std::cout << checks << " adapter checks passed (own memory, no gameplay claim)\n";
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
