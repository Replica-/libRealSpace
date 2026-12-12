//
//  campaign_check/mission_check.cpp
//  libRealSpace
//
//  Headless objective check of one Strike Commander mission ("god mode").
//
//  The mission is loaded and simulated by the game's own SCMission / SCPlane / AI code at a fixed 30 ticks per
//  simulated second, with no window. The checker plays a very strong, very simple player:
//    - the player cannot die (health and the alive flag are restored every tick),
//    - the player jumps along the mission's nav points the way the in-game autopilot does, waiting at each one so the
//      mission scenes and scripts run,
//    - every active enemy within KILL_RANGE of the player is destroyed through SCMissionActors::hasBeenHit, credited to
//      the player, exactly as a hit from a real weapon,
//    - after the last nav point the player is put back on the ground at the start position.
//  The mission's own scripts decide the outcome: the result printed is the mission's gameflow registers (0 = success,
//  1 = pay in thousands) and its exit code. This checks that the mission's goals can be completed in this engine,
//  not that a human can win the fights.
//

#include <random>
#include <sstream>
#include "../../strike_commander/precomp.h"
#include "../../engine/gametimer.h"
#include "../../engine/timer.h"
#include <type_traits>

#include <cmath>
#include <climits>
#include <cstdio>
#include <string>

namespace {

class FixedTimer : public Timer {
public:
    FixedTimer() { m_fixedDeltaTime = GameTimer::SIM_DT; }
    void update() override {
        m_deltaTime = m_fixedDeltaTime;
        m_totalTime += m_fixedDeltaTime;
        m_frameCount++;
    }
    float getDeltaTime() const override { return m_fixedDeltaTime; }
    double getTotalTime() const override { return m_totalTime; }
    uint32_t getFrameCount() const override { return m_frameCount; }
    bool shouldSimulate() override { return true; }
    float getFixedDeltaTime() const override { return m_fixedDeltaTime; }
};

// the simulation tick of the game (GameTimer::SIM_DT = 10/256 s, 25.6 a second)
constexpr float TICKS_PER_SECOND = GameTimer::SIM_HZ;
constexpr int ticks(float seconds) { return (int) (seconds * TICKS_PER_SECOND + 0.5f); }
constexpr float KILL_RANGE = 20000.0f;
constexpr float SAFE_ALTITUDE = 1500.0f;

void placePlane(SCMission *mission, SCPlane *plane, float x, float y, float z, bool keep_missiles = false) {
    // Missiles in flight at the player cannot follow a teleport: left to fly on without a target they came down on
    // whatever lay ahead (MISN-12B: a dozen AIM-9s fired at the player parked on the runway blew up Wildcat base's
    // object 26, whose "on destroyed" program fails the mission). A player who really took off would have drawn them
    // away, so they are removed. The hold (SC_HOLD_NAV) keeps them: its point stays put and the missiles are what it
    // measures.
    if (mission->player != nullptr && !keep_missiles) {
        int removed = 0;
        auto drop = [&](SCSimulatedObject *w) {
            if (w != nullptr && w->alive && w->target == mission->player && w->obj != nullptr &&
                w->obj->entity_type == EntityType::missiles) {
                w->alive = false;
                removed++;
            }
        };
        for (auto *actor : mission->actors) {
            if (actor == nullptr || actor == mission->player) continue;
            // SAM sites keep theirs on the actor, aircraft on the plane
            for (auto *w : actor->weapons_shooted) drop(w);
            if (actor->plane != nullptr) {
                for (auto *w : actor->plane->weaps_object) drop(w);
            }
        }
        if (removed > 0) {
            std::printf("CHECK: %d missile(s) aimed at the player removed by the jump\n", removed);
        }
    }
    plane->x = x;
    plane->z = z;
    float ground = mission->area->getY(x, z);
    plane->y = (std::max)(y, ground + SAFE_ALTITUDE);
    plane->yaw = 0;
    plane->pitch = 0;
    plane->roll = 0;
    plane->ptw.Identity();
    plane->ptw.translateM(plane->x, plane->y, plane->z);
    plane->ptw.rotateM(0, 0, 1, 0);
    plane->ptw.rotateM(0, 1, 0, 0);
    plane->ptw.rotateM(0, 0, 0, 1);
    plane->SetThrottle(100);
    plane->Simulate();
    plane->alignVelocityToNose();
}

// The headless player is not flown: left alone its nose sags and the plane dives, and wingmen in formation copy the
// leader's nose (kinematic formation of the original), so they followed it into the ground. Hold it level on its
// heading instead, as a player would on the way to the next nav point.
void holdLevel(SCPlane *plane) {
    float heading = plane->yaw;
    plane->pitch = 0;
    plane->roll = 0;
    plane->ptw.Identity();
    plane->ptw.translateM(plane->x, plane->y, plane->z);
    plane->ptw.rotateM(tenthOfDegreeToRad(heading), 0, 1, 0);
    plane->forward = Vector3D(-plane->ptw.v[2][0], -plane->ptw.v[2][1], -plane->ptw.v[2][2]);
    // cruise speed (the 760 ft/s of the fuel estimate): formation wingmen fly the leader's speed
    plane->velocity = plane->forward * 230.0f;
    plane->alignVelocityToNose();
}

float distance(SCMissionActors *a, SCPlane *p) {
    if (a->object == nullptr) return 1e12f;
    float dx = a->object->position.x - p->x;
    float dy = a->object->position.y - p->y;
    float dz = a->object->position.z - p->z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

const char *opName(uint8_t op) {
    switch (op) {
    case 0: return "NOOP";
    case 1: return "EXIT_PROG";
    case 2: return "EXEC_SUB_PROG";
    case 8: return "LABEL";
    case 9: return "SPOT_DATA";
    case 15: return "SET_EXIT_CODE";
    case 16: return "WORK=VALUE";
    case 17: return "WORK=FLAG";
    case 20: return "STAT[arg]=WORK";
    case 35: return "FLAG+=WORK";
    case 46: return "WORK*=VALUE";
    case 64: return "CMP_WORK_VALUE";
    case 65: return "CMP_VALUE_WORK";
    case 69: return "TEST_FLAG";
    case 70: return "GOTO_IF_CMD_IN_PROGRESS";
    case 72: return "BEQ";
    case 73: return "BNE";
    case 74: return "BLT";
    case 75: return "BGT";
    case 79: return "CALL";
    case 80: return "FLAG=WORK";
    case 82: return "FLAG=TRUE";
    case 83: return "FLAG=FALSE";
    case 85: return "FLAG+1";
    case 86: return "FLAG-1";
    case 128: return "ENABLE_SCENE";
    case 129: return "DISABLE_SCENE";
    case 144: return "ACTIVATE_OBJ";
    case 145: return "DEACTIVATE_OBJ";
    case 146: return "IF_TARGET_IN_AREA";
    case 147: return "IS_TARGET_ALIVE";
    case 148: return "INSTANT_DESTROY";
    case 149: return "DIST_TO_TARGET";
    case 151: return "DIST_TO_SPOT";
    case 152: return "IS_TARGET_ACTIVE";
    case 160: return "WAIT_SECONDS";
    case 161: return "OBJ_TAKE_OFF";
    case 162: return "OBJ_LAND";
    case 165: return "OBJ_FLY_TO_WP";
    case 166: return "OBJ_FLY_TO_AREA";
    case 167: return "OBJ_DESTROY_TARGET";
    case 168: return "OBJ_DEFEND_TARGET";
    case 169: return "OBJ_DEFEND_AREA";
    case 170: return "OBJ_FOLLOW_ALLY";
    case 171: return "SET_MESSAGE";
    case 0x15: return "WORK=RANDOM";
    case 0x20: return "WORK+=VALUE";
    case 0x21: return "WORK+=FLAG";
    case 0x24: return "WORK-=VALUE";
    case 0x25: return "WORK-=FLAG";
    case 0x2B: return "WORK&=FLAG";
    case 0x2F: return "WORK*=FLAG";
    case 0x4E: return "GOTO";
    case 172: return "OBJ_ATTACK_AREA";
    case 177: return "PATROL_ALTITUDE";
    case 178: return "PATROL_SPEED";
    case 181: return "ESCORT";
    case 182: return "SHOW_ON_NAV_MAP";
    case 183: return "HIDE_FROM_NAV_MAP";
    case 184: return "JOIN_PLAYER_TEAM";
    case 185: return "LEAVE_PLAYER_TEAM";
    case 190: return "PACIFY_TARGET";
    case 191: return "OBJ_PATROL_POSITION";
    case 208: return "SELECT_FLAG_208";
    default: return "?";
    }
}

void dumpProgs(SCMission *mission) {
    auto &progs = mission->mission->mission_data.prog;
    for (size_t p = 0; p < progs.size(); p++) {
        if (progs[p] == nullptr) continue;
        std::printf("PROGDUMP %zu:", p);
        for (auto &ins : *progs[p]) {
            const char *name = opName(ins.opcode);
            if (name[0] == '?') {
                std::printf(" OP%02X(%d)", (unsigned) ins.opcode, ins.arg);
            } else {
                std::printf(" %s(%d)", name, ins.arg);
            }
        }
        std::printf("\n");
    }
    {
        auto &spots = mission->mission->mission_data.spots;
        for (size_t i = 0; i < spots.size(); i++) {
            if (spots[i] == nullptr) continue;
            std::printf("SPOT %zu area=%d pos=%.0f,%.0f,%.0f\n", i, (int)spots[i]->area_id, spots[i]->position.x,
                        spots[i]->position.y, spots[i]->position.z);
        }
        auto &areas = mission->mission->mission_data.areas;
        for (size_t i = 0; i < areas.size(); i++) {
            if (areas[i] == nullptr) continue;
            std::printf("AREADUMP %zu \"%s\" pos=%.0f,%.0f,%.0f\n", i, areas[i]->AreaName, areas[i]->position.x,
                        areas[i]->position.y, areas[i]->position.z);
        }
    }
    for (auto s : mission->scenes) {
        if (s == nullptr || s->scene == nullptr) continue;
        std::printf("SCENEDUMP area=%d on_activated=%d on_leaving=%d progs:", (int)s->scene->area_id,
                    (int)s->scene->on_is_activated, (int)s->scene->on_leaving);
        for (auto id : s->scene->progs_id) std::printf(" %d", (int)id);
        std::printf("%s\n", s == mission->global_scene ? " (global)" : "");
    }
    for (auto a : mission->actors) {
        if (a == nullptr || a->object == nullptr) continue;
        std::printf("ACTOR %d %s team=%d active=%d area=%d progs:", a->actor_id, a->actor_name.c_str(), a->team_id,
                    a->is_active, (int)a->object->area_id);
        for (auto id : a->object->progs_id) std::printf(" %d", (int)id);
        std::printf(" pos=%.0f,%.0f,%.0f model=%s\n", a->object->position.x, a->object->position.y, a->object->position.z,
                    a->object->member_name.c_str());
    }
}

} // namespace

// Ops a "pure" end-of-mission program may use: flag and register arithmetic only. Such a program can be run as a dry
// run (flags and registers restored afterwards) to see what the mission would report if it ended now.
static bool isPureOp(uint8_t op) {
    switch (op) {
    case 0: case 1: case 8: case 16: case 17: case 20: case 35: case 46: case 64: case 65: case 69:
    case 72: case 73: case 74: case 75: case 80: case 82: case 83: case 85: case 86:
        return true;
    default:
        return false;
    }
}

// Set by --strike-neutral: strike runs also hit neutral (team 0) ground objects that run a script when destroyed.
// Off by default, because many of those are civilians whose loss lowers the pay (e.g. MISN-7A flag 6).
bool g_strike_neutral = false;
// Set by --landing-test SINK (m/s): instead of the mission, drop the player onto its start runway and report.
float g_landing_test_sink = -1.0f;
bool g_autoland = false;

int runMissionCheck(const std::string &mission_file, float max_minutes, bool dump, bool strike) {
    std::unordered_map<std::string, RSEntity *> object_cache;
    GameTimer::getInstance().setTimer(std::make_unique<FixedTimer>());

    std::string name = mission_file;
    if (name.find(".IFF") == std::string::npos) name += ".IFF";
    SCMission *mission = new SCMission(name, &object_cache);
    if (mission->player == nullptr || mission->player->plane == nullptr) {
        std::printf("RESULT %s status=LOAD_FAILED\n", name.c_str());
        return 3;
    }
    // the player's hit handler counts and repairs a hit that would destroy the aircraft, so the kill never reaches
    // the mission scripts (before, the plane was repaired one tick later, after its "on destroyed" program had run:
    // MISN-12B failed on STAT[2] when a missile fired before the last enemy died hit the player on the runway)
    mission->invulnerable_player = true;
    if (dump) {
        dumpProgs(mission);
    }
    SCMissionActors *player = mission->player;
    SCPlane *plane = player->plane;
    MISN_PART *start = player->object;
    plane->object = start;
    plane->yaw = (360 - start->azymuth) * 10.0f;
    Vector3D home = {start->position.x, start->position.y, start->position.z};
    float ground = mission->area->getY(home.x, home.z);
    if (std::fabs(ground - home.y) > 10.0f) {
        plane->SetThrottle(100);
        plane->SetWheel();
        plane->vz = -20;
        plane->Simulate();
    }
    mission->takeTeamWeaponsFromStock(false);

    // The kill "weapon": one hit is always enough.
    RSEntity weapon_entity;
    weapon_entity.entity_type = EntityType::swpn;
    using WeaponData = std::remove_pointer_t<decltype(weapon_entity.wdat)>;
    weapon_entity.wdat = new WeaponData();
    weapon_entity.wdat->damage = 60000;
    SCSimulatedObject weapon;
    weapon.obj = &weapon_entity;
    // the player's gun round at full damage, for aircraft
    SCSimulatedObject kill_round;
    kill_round.obj = (!plane->weaps_load.empty() && plane->weaps_load[0] != nullptr) ? plane->weaps_load[0]->objct : nullptr;
    kill_round.distance = 0.0f;
    kill_round.hit_part_known = true;  // no part named: the BIGSPHER 50/25/25 split
    kill_round.hit_part = "";

    // SC_GUN_TEST=NAME: how many full-damage rounds of the player's gun the named aircraft takes before the damage
    // share reaches its destroy threshold (damageAircraft: GOG's damage spread and kill test, no explosion or
    // scoring), 20 trials from fresh systems (SC_GUN_TRIALS=N for more), then exit. Hits land where no part is given
    // (the 50/25/25 split).
    if (const char *gun_test = std::getenv("SC_GUN_TEST")) {
        RSEntity *gun = (!plane->weaps_load.empty() && plane->weaps_load[0] != nullptr) ? plane->weaps_load[0]->objct
                                                                                      : nullptr;
        if (gun == nullptr) {
            std::printf("GUNTEST: no gun on the player\n");
            return 2;
        }
        SCSimulatedObject round;
        round.obj = gun;
        // SC_GUN_DIST=M: the distance the round has flown (TRCR damage falls with it), 0 by default
        const char *dist_env = std::getenv("SC_GUN_DIST");
        round.distance = dist_env != nullptr ? (float) std::atof(dist_env) : 0.0f;
        for (auto *a : mission->actors) {
            if (a == nullptr || a->plane == nullptr || a->actor_name != gun_test) continue;
            const int dmg = a->weaponDamage(&round);
            for (const auto &p : a->object->entity->exte_parts) {
                std::printf("GUNTEST part %c %-10s x %7.1f..%7.1f y %6.1f..%6.1f z %7.1f..%7.1f r %.1f\n", p.type,
                            p.name.c_str(), p.min[0], p.max[0], p.min[1], p.max[1], p.min[2], p.max[2], p.radius);
            }
            for (const auto &z : a->object->entity->sysm) {
                std::string sys;
                for (const auto &s : z.second) {
                    sys += " " + s.first + "=" + std::to_string(s.second);
                }
                std::printf("GUNTEST zone %s:%s\n", z.first.c_str(), sys.c_str());
            }
            std::printf("GUNTEST destroy threshold %d\n", a->object->entity->destroy_threshold);
            const auto fresh = a->plane->system_health;
            int killed = 0;
            std::string counts;
            // SC_GUN_PARTS=NAME:W,NAME:W: each round touches a part drawn with these weights (e.g. the mix measured
            // live), instead of no part (the 50/25/25 split)
            std::vector<std::pair<std::string, int>> part_mix;
            int part_total = 0;
            if (const char *mix = std::getenv("SC_GUN_PARTS")) {
                std::stringstream ss(mix);
                std::string item;
                while (std::getline(ss, item, ',')) {
                    size_t colon = item.find(':');
                    int weight = colon == std::string::npos ? 1 : std::atoi(item.c_str() + colon + 1);
                    part_mix.push_back({item.substr(0, colon), weight});
                    part_total += weight;
                }
            }
            std::mt19937 part_rng(77);
            const char *trials_env = std::getenv("SC_GUN_TRIALS");
            const int trials = trials_env != nullptr ? (std::max)(1, std::atoi(trials_env)) : 20;
            for (int trial = 0; trial < trials; trial++) {
                a->plane->system_health = fresh;
                std::srand(1000 + trial);
                int n = 0;
                bool dead = false;
                while (!dead && n < 5000) {
                    std::string part;
                    if (part_total > 0) {
                        int r = (int) (part_rng() % (unsigned) part_total);
                        for (auto &pm : part_mix) {
                            if ((r -= pm.second) < 0) {
                                part = pm.first;
                                break;
                            }
                        }
                    }
                    dead = a->damageAircraft(dmg, false, part);
                    n++;
                }
                killed += dead ? 1 : 0;
                counts += dead ? " " + std::to_string(n) : " never";
            }
            a->plane->system_health = fresh;
            std::printf("GUNTEST %s#%d: round damage %d, killed in %d of %d trials; rounds:%s\n", a->actor_name.c_str(),
                        a->actor_id, dmg, killed, trials, counts.c_str());
        }
        return 0;
    }

    // End-of-mission programs that compute the success register and can be dry-run.
    std::vector<std::pair<uint8_t, std::vector<PROG> *>> result_progs;
    bool result_progs_pure = true;
    {
        auto &progs = mission->mission->mission_data.prog;
        for (size_t p = 0; p < progs.size(); p++) {
            if (progs[p] == nullptr) continue;
            bool writes_stat0 = false;
            bool pure = true;
            for (auto &ins : *progs[p]) {
                if (ins.opcode == 20 && ins.arg == 0) writes_stat0 = true;
                if (!isPureOp(ins.opcode)) pure = false;
            }
            if (writes_stat0) {
                result_progs.push_back({(uint8_t)p, progs[p]});
                if (!pure) result_progs_pure = false;
            }
        }
    }
    auto peekSuccess = [&]() -> int {
        if (result_progs.empty() || !result_progs_pure) return -1;
        auto saved_registers = mission->gameflow_registers;
        auto saved_flags = mission->mission->mission_data.flags;
        for (auto &rp : result_progs) {
            SCProg *prog = mission->createProg(player, *rp.second, rp.first);
            prog->execute();
            delete prog;
        }
        int value = mission->gameflow_registers.count(0) ? mission->gameflow_registers[0] : 0;
        mission->gameflow_registers = saved_registers;
        mission->mission->mission_data.flags = saved_flags;
        return value;
    };

    int enemy_planes = 0;
    int enemy_ground = 0;
    for (auto e : mission->enemies) {
        if (e == nullptr || e->object == nullptr || e->team_id != 255) continue;
        if (e->plane != nullptr) enemy_planes++;
        else enemy_ground++;
    }
    int kills_air = 0;
    int kills_ground = 0;
    int max_player_health = (std::max)(player->health, 1000);
    int player_shot_down = 0;

    const int max_ticks = (int)(max_minutes * 60.0f * TICKS_PER_SECOND);
    const int dwell_ticks = ticks(60);
    size_t next_waypoint = 0;
    size_t next_area = 0;
    int tick = 0;
    int next_jump = ticks(20); // let the take-off and opening scripts run first
    bool holding = false;
    int land_at = -1;
    std::string end_reason = "time limit";
    int success_seen_at = -1;

    // Where the mission wants the player to land: its "landing" nav point, else the start. When the player's own
    // script names a touchdown spot (OBJ_LAND(approach) SPOT_DATA(touchdown)), the touchdown spot is used: a jet that
    // lands rolls out on the runway, not at the approach point.
    Vector3D landing = home;
    bool have_touchdown = false;
    Vector3D touchdown{};
    {
        auto &progs = mission->mission->mission_data.prog;
        auto &spots = mission->mission->mission_data.spots;
        for (auto id : player->object->progs_id) {
            if (id == 255 || id >= progs.size() || progs[id] == nullptr) continue;
            auto &code = *progs[id];
            for (size_t k = 0; k + 1 < code.size(); k++) {
                if (code[k].opcode == 162 && code[k + 1].opcode == 9 && code[k + 1].arg < spots.size() &&
                    spots[code[k + 1].arg] != nullptr) {
                    touchdown = spots[code[k + 1].arg]->position;
                    have_touchdown = true;
                }
            }
        }
    }

    if (g_landing_test_sink >= 0.0f) {
        // Touchdown test: from 3 m above the start runway, 70 m/s along the nose, gear down, sinking at the given
        // rate; the flight model's touchdown code decides (landed / bounce / crash).
        // runway centre, nose along its long axis (the start spot may sit at a runway end, facing off it)
        for (auto &o : mission->area->objectOverlay) {
            if (plane->x >= o.lx && plane->x <= o.hx && plane->z >= o.ly && plane->z <= o.hy) {
                plane->x = (o.lx + o.hx) * 0.5f;
                plane->z = (o.ly + o.hy) * 0.5f;
                plane->yaw = (o.hx - o.lx) > (o.hy - o.ly) ? 900.0f : 0.0f;
                plane->pitch = 0;
                plane->roll = 0;
                break;
            }
        }
        plane->y = mission->area->getY(plane->x, plane->z) + 3.0f;
        plane->Simulate();
        plane->y = mission->area->getY(plane->x, plane->z) + 3.0f;
        plane->on_ground = false;
        if (!plane->GetWheel()) plane->SetWheel();
        plane->SetThrottle(0);
        plane->velocity = plane->forward * 70.0f + Vector3D(0.0f, -g_landing_test_sink, 0.0f);
        std::printf("LANDING TEST: sink %.1f m/s, on runway %d at (%.0f, %.0f) nose (%.2f, %.2f)\n", g_landing_test_sink,
                    (int) plane->isOnRunWay(), plane->x, plane->z, plane->forward.x, plane->forward.z);
        for (auto &o : mission->area->objectOverlay) {
            if (plane->x > o.lx - 3000 && plane->x < o.hx + 3000 && plane->z > o.ly - 3000 && plane->z < o.hy + 3000) {
                std::printf("LANDING TEST: overlay box x %d..%d z %d..%d\n", o.lx, o.hx, o.ly, o.hy);
            }
        }
        for (int t = 0; t < ticks(6); t++) {
            GameTimer::getInstance().update();
            plane->Simulate();
            if (t % 3 == 0) {
                std::printf("LANDING TEST t=%.2f height=%.2f vy=%.2f speed=%.1f on_ground=%d runway=%d status=%d alive=%d\n",
                            t / (float) TICKS_PER_SECOND, plane->y - plane->groundlevel, plane->velocity.y,
                            plane->velocity.Length(), (int) plane->on_ground, (int) plane->isOnRunWay(),
                            (int) plane->status, (int) player->object->alive);
            }
        }
        return 0;
    }

    // Fuel budget of the nav route as the in-game autopilot would fly it (IDA sub_49242: each jump costs its flight
    // time at the current burn rate), sampled once the plane has flown a few seconds.
    Vector3D route_from = {plane->x, plane->y, plane->z};
    float route_length = 0.0f;
    for (auto wp : mission->waypoints) {
        if (wp == nullptr || wp->spot == nullptr) continue;
        route_length += (wp->spot->position - route_from).Length();
        route_from = wp->spot->position;
    }
    float fuel_speed = 0.0f;
    float fuel_burn = 0.0f;
    float fuel_start = 0.0f;
    for (; tick < max_ticks; tick++) {
        GameTimer::getInstance().update();
        if (fuel_speed <= 1.0f && tick % ticks(1) == 0 && plane->worldVelocity().Length() > 50.0f) {
            if (auto *jp = dynamic_cast<SCJetpPlane *>(plane)) {
                fuel_speed = plane->worldVelocity().Length();
                fuel_burn = jp->fuelBurnPerSecond();
                fuel_start = jp->fuelKg();
            }
        }

        // Ground vehicles driving to a point (GRND FLY_TO_WP orders): one line per vehicle per minute while it moves.
        if (tick % ticks(60) == 0) {
            for (auto *a : mission->actors) {
                if (a->isGroundVehicle() && !a->is_destroyed &&
                    (a->ground_driving || a->ground_velocity.x != 0.0f || a->ground_velocity.z != 0.0f)) {
                    float dx = a->ground_point.x - a->object->position.x;
                    float dz = a->ground_point.z - a->object->position.z;
                    std::printf("CHECK: minute %.1f, vehicle %s#%d %s at (%.0f, %.0f) speed %.1f, %.0f from its point\n",
                                tick / (60.0f * TICKS_PER_SECOND), a->actor_name.c_str(), a->actor_id,
                                a->ground_driving ? "driving" : "braking", a->object->position.x,
                                a->object->position.z,
                                sqrtf(a->ground_velocity.x * a->ground_velocity.x +
                                      a->ground_velocity.z * a->ground_velocity.z),
                                sqrtf(dx * dx + dz * dz));
                }
            }
        }
        // SC_TRACK=NAME: the named actors' positions every 15 s of simulation (compared with the original's hold_track.py)
        static const char *track_name = std::getenv("SC_TRACK");
        if (track_name != nullptr && tick % ticks(15) == 0) {
            for (auto *a : mission->actors) {
                if (a->actor_name == track_name && a->object != nullptr) {
                    std::printf("TRACK: minute %.2f %s#%d (%.0f, %.0f, %.0f) active %d alive %d\n", tick / (60.0f * TICKS_PER_SECOND),
                                a->actor_name.c_str(), a->actor_id, a->object->position.x, a->object->position.y,
                                a->object->position.z, a->is_active ? 1 : 0, a->object->alive ? 1 : 0);
                }
            }
        }
        // Invulnerable player. A hit that would have destroyed the plane since the last tick is counted (a measure of
        // how lethal the enemy is) and the plane is repaired.
        if (mission->player_saved_from_kill > 0) {
            player_shot_down += mission->player_saved_from_kill;
            std::printf("CHECK: minute %.1f, player would have been shot down (by %s)\n", tick / (60.0f * TICKS_PER_SECOND),
                        player->last_hit_by != nullptr ? player->last_hit_by->actor_name.c_str() : "?");
            mission->player_saved_from_kill = 0;
        }
        if (!player->object->alive) {
            player_shot_down++;
            std::printf("CHECK: minute %.1f, player would have been shot down (by %s)\n", tick / (60.0f * TICKS_PER_SECOND),
                        player->last_hit_by != nullptr ? player->last_hit_by->actor_name.c_str() : "?");
            for (auto &sys : player->object->entity->sysm) {
                for (auto &sub : sys.second) {
                    plane->system_health[sys.first][sub.first] = sub.second;
                }
            }
        }
        if (std::getenv("SC_HOLD_NAV") != nullptr && player->health <= max_player_health - 1) {
            std::printf("HIT: minute %.2f by %s damage %.0f\n", tick / (60.0f * TICKS_PER_SECOND),
                        player->last_hit_by != nullptr ? player->last_hit_by->actor_name.c_str() : "?",
                        max_player_health - player->health);
        }
        player->health = max_player_health;
        player->object->alive = true;
        plane->crached = false;
        plane->ejected = false;
        plane->blown_up = false;

        // SC_HOLD_NAV=N: stop at nav point N (1-based) and put the player back on it every 5 s (the original's
        // hold_track.py), so both games' enemies meet the same stationary target; every hit on the player is logged.
        static const int hold_nav = std::getenv("SC_HOLD_NAV") != nullptr ? std::atoi(std::getenv("SC_HOLD_NAV")) : 0;
        static Vector3D hold_point{0.0f, 0.0f, 0.0f};
        static bool hold_active = false;
        if (hold_nav > 0) {
            if (!hold_active && next_waypoint == (size_t) hold_nav && next_waypoint > 0) {
                SCMissionWaypoint *wp = mission->waypoints[hold_nav - 1];
                if (wp != nullptr && wp->spot != nullptr) {
                    hold_active = true;
                    hold_point = wp->spot->position;
                    // SC_HOLD_AT=X,UP,Z: hold there instead (remake axes), e.g. a few km from a SAM site
                    if (const char *at = std::getenv("SC_HOLD_AT")) {
                        std::sscanf(at, "%f,%f,%f", &hold_point.x, &hold_point.y, &hold_point.z);
                    }
                    std::printf("CHECK: minute %.1f, holding at nav point %d (%.0f, %.0f, %.0f)\n", tick / (60.0f * TICKS_PER_SECOND),
                                hold_nav, hold_point.x, hold_point.y, hold_point.z);
                }
            }
            if (hold_active) {
                next_jump = INT_MAX;
                // SC_HOLD_PERIOD=S: seconds between placements (default 5; the original's scripts place every 5 s
                // of real time, about 2.6 s of game time at the speed it runs under the debugger)
                static const int hold_ticks = (std::max)(
                    1, (int) lroundf((std::getenv("SC_HOLD_PERIOD") != nullptr ? (float) std::atof(std::getenv("SC_HOLD_PERIOD")) : 5.0f) *
                                     TICKS_PER_SECOND));
                if (tick % hold_ticks == 0) {
                    placePlane(mission, plane, hold_point.x, hold_point.y, hold_point.z, true);
                }
                // every missile at the player: launch time, closest pass, end (the original's misstrack.py)
                struct Pass { float launch; float best; float at; };
                static std::vector<std::pair<SCSimulatedObject *, Pass>> passes;
                float now = tick / (float) TICKS_PER_SECOND;
                auto follow = [&](SCSimulatedObject *w, const std::string &owner) {
                    if (w == nullptr || w->obj == nullptr || w->obj->entity_type != EntityType::missiles) {
                        return;
                    }
                    auto it = std::find_if(passes.begin(), passes.end(), [w](auto &p) { return p.first == w; });
                    if (it == passes.end()) {
                        if (!w->alive || w->target != player) return;
                        passes.push_back({w, {now, 1e9f, now}});
                        std::printf("MISSILE: %.1f s launched by %s\n", now, owner.c_str());
                        it = passes.end() - 1;
                    }
                    if (it->second.best < 0.0f) return;  // reported
                    if (w->alive) {
                        float d = (Vector3D(w->x, w->y, w->z) - plane->position).Length();
                        if (d < it->second.best) { it->second.best = d; it->second.at = now; }
                    } else {
                        std::printf("MISSILE: %.1f s from %.1f s ended, closest %.0f m at %.1f s\n", now,
                                    it->second.launch, it->second.best, it->second.at);
                        it->second.best = -1.0f;
                    }
                };
                std::vector<SCSimulatedObject *> listed;
                for (auto *actor : mission->actors) {
                    if (actor == nullptr || actor == player) continue;
                    for (auto *w : actor->weapons_shooted) { follow(w, actor->actor_name); listed.push_back(w); }
                    if (actor->plane != nullptr) {
                        for (auto *w : actor->plane->weaps_object) { follow(w, actor->actor_name); listed.push_back(w); }
                    }
                }
                // a missile taken off its owner's list has ended too (the pointer is only compared)
                for (auto &p : passes) {
                    if (p.second.best >= 0.0f && std::find(listed.begin(), listed.end(), p.first) == listed.end()) {
                        std::printf("MISSILE: %.1f s from %.1f s removed, closest %.0f m at %.1f s\n", now,
                                    p.second.launch, p.second.best, p.second.at);
                        p.second.best = -1.0f;
                    }
                }
            }
        }
        if (land_at < 0 && tick >= next_jump) {
            if (next_waypoint < mission->waypoints.size()) {
                SCMissionWaypoint *wp = mission->waypoints[next_waypoint];
                if (wp != nullptr && wp->spot != nullptr) {
                    std::string objective = wp->objective ? *wp->objective : "";
                    for (auto &ch : objective) {
                        if (ch == '\n' || ch == '\r') ch = ' ';
                    }
                    std::printf("CHECK: minute %.1f, nav point %zu/%zu \"%s\"\n", tick / (60.0f * TICKS_PER_SECOND), next_waypoint + 1,
                                mission->waypoints.size(), objective.c_str());
                    if (objective == "landing") {
                        landing = have_touchdown ? touchdown : wp->spot->position;
                    }
                    placePlane(mission, plane, wp->spot->position.x, wp->spot->position.y, wp->spot->position.z);
                }
                next_waypoint++;
                next_jump = tick + dwell_ticks;
            } else if (next_area < mission->mission->mission_data.areas.size()) {
                // Then every area of the mission: some targets are in an area that is not a nav point (the
                // briefing tells the player where to look).
                AREA *area = mission->mission->mission_data.areas[next_area];
                if (area != nullptr) {
                    std::printf("CHECK: minute %.1f, visiting area %zu \"%s\"\n", tick / (60.0f * TICKS_PER_SECOND), next_area,
                                area->AreaName);
                    placePlane(mission, plane, area->position.x, area->position.y, area->position.z);
                }
                next_area++;
                next_jump = tick + dwell_ticks;
            } else {
                // Every nav point done: hold over the landing spot (the mission may still be running, e.g. an
                // escorted aircraft still flying) until the result says success or time runs out.
                // The player orbits there (placed once, then a steady 3 deg/s turn): re-placing it every 20 s made
                // the formation wingmen chase a leader that jumped 4-5 km back each time, low over the field.
                if (!holding) {
                    std::printf("CHECK: minute %.1f, all nav points visited, holding over the landing spot\n",
                                tick / (60.0f * TICKS_PER_SECOND));
                    holding = true;
                    placePlane(mission, plane, landing.x, landing.y, landing.z);
                }
                next_jump = tick + ticks(20);
            }
        }

        if (land_at < 0 && tick % ticks(10) == 0 && tick > 0) {
            int peek = peekSuccess();
            if (peek > 0 && success_seen_at < 0) {
                success_seen_at = tick;
                std::printf("CHECK: minute %.1f, the mission would now report success\n", tick / (60.0f * TICKS_PER_SECOND));
            }
            bool all_points = next_waypoint >= mission->waypoints.size() &&
                              next_area >= mission->mission->mission_data.areas.size();
            if (success_seen_at >= 0 && all_points) {
                land_at = tick + ticks(5);
                placePlane(mission, plane, landing.x, landing.y, landing.z);
            }
        }
        // the automatic landing needs a few minutes (approach, glide path, roll-out)
        if (land_at < 0 && tick >= max_ticks - ticks(g_autoland ? 240.0f : 30.0f)) {
            land_at = tick + ticks(5);
            placePlane(mission, plane, landing.x, landing.y, landing.z);
        }
        // --autoland: instead of setting the plane down, run the game's automatic landing on the landing nav point
        if (g_autoland && land_at > 0 && land_at < INT_MAX && mission->player_autoland == nullptr) {
            for (auto wp : mission->waypoints) {
                if (wp->objective != nullptr && *wp->objective == "landing" && wp->spot_id != 0xFF) {
                    if (mission->startPlayerAutoland(wp->spot_id, wp->touchdown_spot)) {
                        land_at = INT_MAX;
                    }
                    break;
                }
            }
        }

        if (mission->player_autoland != nullptr && tick % ticks(10) == 0) {
            std::printf("AUTOLAND: minute %.1f pos %.0f %.0f %.0f ground %.0f speed %.0f on_ground %d landed %d\n",
                        tick / (60.0f * TICKS_PER_SECOND), plane->x, plane->y, plane->z, mission->area->getY(plane->x, plane->z),
                        plane->worldVelocity().Length(), (int) plane->on_ground, (int) plane->landed);
        }
        if (land_at < 0 && next_waypoint > 0 && mission->player_autoland == nullptr) {
            if (holding) {
                plane->yaw += 30.0f / (float) TICKS_PER_SECOND; // tenths of a degree: 3 deg/s
            }
            holdLevel(plane);
        }
        plane->Simulate();
        // Again after the flight model: a crash inside Simulate must never reach the mission as a dead player.
        player->health = max_player_health;
        player->object->alive = true;
        plane->crached = false;
        if (land_at > 0 && tick >= land_at) {
            // On the ground at the landing spot, stopped.
            plane->x = landing.x;
            plane->z = landing.z;
            plane->y = mission->area->getY(landing.x, landing.z);
            plane->landed = true;
        }
        // the game copies the player's plane position to its object every frame (SCStrike.cpp, after the camera);
        // without it every missile at the player steered at the take-off point (MISN-8A: an SA-2's target 210 km off)
        if (player->object != nullptr) {
            player->object->position = {plane->x, plane->y, plane->z};
        }
        mission->update();

        if (tick % 15 == 0) {
            for (auto e : mission->enemies) {
                if (e == nullptr || e->object == nullptr || !e->object->alive || !e->is_active) continue;
                // SCMission::enemies is every actor outside the player's flight, friendly objects included (the
                // objects a mission asks you to protect, your own base): only hostile actors (team 255) are shot.
                // Neutral (team 0) ground objects are mission targets too when their destruction runs a script
                // (e.g. MISN-4B: the depots that raise the success flag), so --strike runs hit those as well.
                bool scoring_target = g_strike_neutral && e->team_id == 0 && e->plane == nullptr &&
                                      !e->on_is_destroyed.empty();
                if (e->team_id != 255 && !scoring_target) continue;
                // SC_SPARE=NAME[,NAME...]: never shoot actors with those names (to watch them fly their orders, e.g.
                // MISN-5A's TU-20 ground attack, MISN-15A's aces)
                static const char *spare_env = std::getenv("SC_SPARE");
                if (spare_env != nullptr &&
                    ("," + std::string(spare_env) + ",").find("," + e->actor_name + ",") != std::string::npos) {
                    continue;
                }
                bool air = e->plane != nullptr;
                if (!air) {
                    // Ground objects only in --strike runs, and only near the player (at the nav point).
                    if (!strike || distance(e, plane) > KILL_RANGE) continue;
                    // Not before the take-off nav point: the player is still parked at the start and would "bomb"
                    // enemy-flagged buildings around its own airfield, whose blasts then hit the wingmen on the
                    // ramp (MISN-1A/1B/1C/3A lost a wingman to HANGB22 at minute 0).
                    if (next_waypoint <= 1 && e->object->position.Distance(&home) < 5000.0f) continue;
                }
                if (air && kill_round.obj != nullptr) {
                    // aircraft: the player's gun rounds through the normal hit path until it goes down. One 60000
                    // hit could leave an aircraft unkillable under GOG's damage spread (MISN-5A's TU-20s, sweeps
                    // 165-168), which real rounds never do (SC_GUN_TEST: a TU-20 takes 6-28 rounds)
                    for (int n = 0; n < 200 && e->object->alive; n++) {
                        e->hasBeenHit(&kill_round, player);
                    }
                } else {
                    e->hasBeenHit(&weapon, player);
                }
                if (!e->object->alive) {
                    if (air) kills_air++;
                    else kills_ground++;
                    std::printf("CHECK: minute %.1f, destroyed %s %s\n", tick / (60.0f * TICKS_PER_SECOND), air ? "aircraft" : "ground",
                                e->actor_name.c_str());
                }
            }
        }

        if (mission->mission_ended) {
            end_reason = (land_at > 0 && tick >= land_at) ? "landed"
                         : (mission->player_autoland != nullptr && plane->landed) ? "autolanded"
                                                                                  : "ended by mission script";
            break;
        }
    }

    MissionReport report = mission->buildReport(name);
    std::printf("CHECK: mission flags set:");
    {
        auto &flags = mission->mission->mission_data.flags;
        for (size_t i = 0; i < flags.size(); i++) {
            if (flags[i] != 0) std::printf(" %zu=%d", i, (int)flags[i]);
        }
    }
    std::printf("\n");
    int air_left = 0;
    int ground_left = 0;
    for (auto e : mission->enemies) {
        if (e == nullptr || e->object == nullptr || !e->object->alive || e->team_id != 255) continue;
        if (e->plane != nullptr) air_left++;
        else ground_left++;
    }
    int friendly_lost = 0;
    for (auto f : mission->friendlies) {
        if (f != nullptr && f != player && f->object != nullptr && !f->object->alive) friendly_lost++;
    }
    bool success = report.results[0] > 0;
    std::printf("RESULT %s mode=%s status=%s reg0=%d pay=%dk exit=%d end=\"%s\" sim_minutes=%.1f "
                "air_kills=%d/%d ground_kills=%d/%d air_left=%d ground_left=%d friendlies_lost=%d navpoints=%zu "
                "dry_run=%s stat2=%d player_shot_down=%d\n",
                name.c_str(), g_strike_neutral ? "neutral" : (strike ? "strike" : "air"), success ? "WON" : "NOT_WON", report.results[0],
                (int)static_cast<uint16_t>(report.results[1]), report.exit_code, end_reason.c_str(), tick / (60.0f * TICKS_PER_SECOND), kills_air, enemy_planes,
                kills_ground, enemy_ground, air_left, ground_left, friendly_lost, mission->waypoints.size(),
                result_progs.empty() ? "none" : (result_progs_pure ? "yes" : "impure"), (int)report.results[2], player_shot_down);
    if (fuel_speed > 1.0f) {
        // the checker's plane is teleported, not flown: use a 450 kt cruise (760 ft/s) for the flight time
        fuel_speed = 760.0f;
        std::printf("FUEL throttle=%d\n", (int) plane->getThrust());
        float need = route_length / fuel_speed * fuel_burn;
        std::printf("FUEL %s route=%.0f speed=%.0f burn=%.2f/s need=%.0f have=%.0f (%.0f%%)\n", name.c_str(),
                    route_length, fuel_speed, fuel_burn, need, fuel_start, fuel_start > 0 ? need * 100.0f / fuel_start : 0.0f);
    }
    std::fflush(stdout);
    return success ? 0 : 1;
}
