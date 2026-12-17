// GOG STRIKE.EXE's air combat: the maneuver selector 1521:0d8a, its target choice 1632:011e and the combat maneuvers
// (types 22 attack, 14 climb-out, 15 slow recovery, 7 pursuit, and the profile's MVRS codes 3-6), read from GOG's code
// (doc/decomp/GOG_AI_BEHAVIOURS.md). The behaviours write steering targets for the stick controller 13fc:031c
// (SCPilot::gogSteer / CmdGogTargets / CmdGogSpeed); they never move the stick themselves except the Immelmann and
// split-S pulls.
#include "precomp.h"
#include "SCAIBrain.h"

namespace {
const int GOG_PULL[3] = {8, 12, 16};   // DS:4E55

bool gogEnabled() {
    static const bool enabled = std::getenv("SC_LISTING_COMBAT") == nullptr;
    return enabled;
}

int wholeDegrees(float degrees) {
    return (int) (degrees < 0.0f ? ceilf(degrees) : floorf(degrees));
}
} // namespace

// GOG 4E91 (13fc:018e): the pilot's z less the ground from 422c:038d, which is the block's AVG height (3d32:02df, PAK
// entry 6, the block's highest ground) while the aircraft is above it, and the surface under it only below that: the
// AI's ground of SCMission::aiGroundHeight. Read live: 3920 for every aircraft of MISN-1A's MiG fight, the AVG of its
// block, where the terrain is 3350-3460.
float SCAIBrain::gogHeight() {
    return owner->plane->y - owner->mission->aiGroundHeight(owner->plane->position);
}

// 13fc:0803
SCAIBrain::GogGeometry SCAIBrain::gogGeometry(SCMissionActors *target) {
    GogGeometry g;
    g.target = target;
    if (target == nullptr || target->is_destroyed || target->plane == nullptr) {
        g.target = nullptr;
        return g;
    }
    Vector3D forward = owner->plane->forward;
    Vector3D target_forward = target->plane->forward;
    g.aircraft = !target->plane->ejected;
    g.rel = target->plane->position - owner->plane->position;
    g.distance = g.rel.Length();
    g.bearing = wholeDegrees(signed180(g.rel.Azimuth() - forward.Azimuth()));
    g.heading_diff = wholeDegrees(signed180(forward.Azimuth() - target_forward.Azimuth()));
    g.aspect = (int) target_forward.AngleBetween(-g.rel);
    g.target_speed = target->plane->worldVelocity().Length();
    return g;
}

// 1632:011e(pilot, allowGround = 1), the air part: additive scores, no skill roll; the highest strictly wins
SCMissionActors *SCAIBrain::gogPickTarget() {
    RSIntel &intel = owner->mission->intel;
    SCMissionActors *best = nullptr;
    int best_score = -100;
    // debug: SC_PICKLOG=NAME#ID prints every aircraft this pilot weighs, with its bearing, distance and score
    static const char *pick_log = std::getenv("SC_PICKLOG");
    bool logging = pick_log != nullptr && owner->actor_name + "#" + std::to_string(owner->actor_id) == pick_log;
    for (auto actor : owner->mission->actors) {
        if (actor == owner || actor->is_destroyed || actor->plane == nullptr || actor->plane->ejected) {
            continue;
        }
        if (!actor->is_active && actor != owner->mission->player) {
            continue;
        }
        if (actor->team_id == owner->team_id || actor->object == nullptr || actor->object->entity == nullptr ||
            actor->object->entity->entity_type != EntityType::jet) {
            continue;
        }
        GogGeometry g = this->gogGeometry(actor);
        // 1632:035e: below level 2 an aircraft more than 140 deg off the heading is not seen (+161h not modelled)
        if (this->pilotLevel() != 2 && std::abs(g.bearing) > 140) {
            if (logging) {
                printf("PICK %s: %s#%d bearing %d d %.0f not seen\n", pick_log, actor->actor_name.c_str(),
                       actor->actor_id, g.bearing, g.distance);
            }
            continue;
        }
        int score = 0;
        if (actor->object->entity->combat_class > 6) {
            score += 25;
            if (g.distance < (float) intel.range_gun) {
                score += 10;
                if (g.aspect < 30) {
                    score += 50;
                }
            }
        }
        if (g.distance < (float) intel.range_medium) {
            score += 2;
        }
        if (g.distance < (float) intel.range_far) {
            score += 2;
        }
        if (actor == last_attacker) {
            score += 10;
        }
        if (actor == air_target) {
            score += 15;
        }
        if (actor == owner->target) {
            score += 25;
        }
        if (logging) {
            printf("PICK %s: %s#%d class %d bearing %d d %.0f score %d\n", pick_log, actor->actor_name.c_str(),
                   actor->actor_id, actor->object->entity->combat_class, g.bearing, g.distance, score);
        }
        if (score > best_score) {
            best_score = score;
            best = actor;
        }
    }
    // 1632:0427: nothing seen and an enemy of the player: the player
    if (best == nullptr && owner->mission->player != nullptr && owner->team_id != owner->mission->player->team_id) {
        SCMissionActors *player = owner->mission->player;
        if (!player->is_destroyed && player->plane != nullptr && !player->plane->ejected) {
            best = player;
        }
    }
    return best;
}

// 167c:0e19 (only with the target under 90 deg; missiles only when the INTL allows them, pilot +1F6)
uint16_t SCAIBrain::gogWeapon(const GogGeometry &g) {
    if (std::abs(g.bearing) >= 90) {
        return 0;
    }
    RSIntel &intel = owner->mission->intel;
    uint16_t loaded = this->loadedWeaponMask();
    bool missiles = intel.status_flag;
    if (g.distance < (float) intel.range_gun && (loaded & 0x800) != 0) {
        return 0x800;
    }
    if (missiles && g.distance > (float) intel.range_gun && (loaded & 0x700) != 0) {
        return 0x700;
    }
    if (missiles && (loaded & 0x3) != 0 && g.distance < (float) intel.range_long) {
        bool beam = std::abs(g.heading_diff) > 40 && std::abs(g.heading_diff) < 140;
        return beam && (loaded & 0x1) != 0 ? 0x1 : 0x3;
    }
    return 0;
}

// 167c:0f3a: the gun's frames per attack, or the seconds a missile needs since the last launch, by TH
bool SCAIBrain::gogMayFire(uint16_t weapon) {
    return this->attackMayFire(weapon == 0x800);
}

// 167c:0cf6: 10 or 0
int SCAIBrain::gogQuality(const GogGeometry &g, uint16_t weapon) {
    RSIntel &intel = owner->mission->intel;
    if (!this->gogMayFire(weapon)) {
        return 0;
    }
    if (this->pilotLevel() == 2 && g.distance > 2.0f * (float) intel.range_gun) {
        return 0;
    }
    if (std::abs(g.bearing) > 25) {
        return 0;
    }
    if (std::fabs(g.rel.Elevation()) > 12.0f) {
        return 0;
    }
    float range = 0.0f;
    if (weapon == 0x800) {
        range = (float) intel.range_gun;
    } else if (weapon == 0x700) {
        range = (float) intel.range_far;
    } else if (weapon == 0x3 || weapon == 0x1) {
        range = (float) intel.range_long;
    }
    if (range > 0.0f && g.distance > range) {
        return 0;
    }
    bool beam = std::abs(g.heading_diff) > 40 && std::abs(g.heading_diff) < 140;
    if (beam && weapon != 0x1 && weapon != 0x800) {
        return 0;
    }
    return 10;
}

// the evaluate methods (vtable +4); 0 = not a candidate
int SCAIBrain::gogEvaluate(int type, const GogGeometry &g) {
    if (!g.aircraft) {
        return 0;
    }
    RSIntel &intel = owner->mission->intel;
    float gun = (float) intel.range_gun;
    float height = this->gogHeight();
    float floor = this->levelFloor();
    float pitch = owner->pilot->NosePitch();
    float speed = owner->plane->worldVelocity().Length();
    int level = this->pilotLevel();
    switch (type) {
    case 22: {  // 167c:0965 attack
        if (!(pitch >= 0.0f || height >= floor)) {
            return 0;
        }
        attack = AttackWindow();
        attack.target = g.target;
        attack.last_missile = last_missile_launch;
        gog.weapon = this->gogWeapon(g);
        gog.quality = this->gogQuality(g, gog.weapon);
        bool loaded = gog.weapon != 0 && (this->loadedWeaponMask() & gog.weapon) != 0;
        return this->gogMayFire(gog.weapon) && loaded && gog.quality > 7 ? 9 : 0;
    }
    case 14:  // 1797:0161 climb-out
        return gog.last_type != 19 && height <= floor && pitch < 0.0f ? 10 : 0;
    case 15:  // 1797:01bb slow recovery; its other trigger, flight +96h bit 6, is "the player's wing stalled", set only
              // for the player's own flight (5401:020e..023d), so always 0 for an AI plane
        return speed < 80.0f && pitch > 0.0f ? 10 : 0;
    case 7:   // 1797:014f pursuit
        return 5;
    case 3: { // 1797:0005 jink: a bandit on my six in gun range pointing at me
        if (g.aspect > 30 || std::abs(g.bearing) < 150 || g.distance > gun) {
            return 0;
        }
        if (level == 2) {
            return gog.last_type == 3 ? 0 : (g.distance < gun / 2.0f ? 4 : 0);
        }
        return g.distance < gun / 2.0f ? 5 : 4;
    }
    case 4: { // 1797:020e zoom climb
        if (height > 8333.0f) {
            return 0;
        }
        if (gog.last_type == 6) {
            return 9;
        }
        if (std::abs(g.bearing) <= 89 || !(g.aspect > 89 || g.distance >= gun)) {
            return 0;
        }
        // 1797:025d..02ba: the score starts at 0; only a zoom climb right after another one gets 9 (low) or +3,
        // and the floor / 1000 tests read the height above ground (4E91), not the distance
        int score = 0;
        if (gog.last_type == 4) {
            if (height < 1000.0f) {
                return 9;
            }
            score += 3;
        }
        score += g.aspect < 155 ? 1 : 3;
        if (height < floor) {
            score += 4;
        } else if (height < 1000.0f) {
            score += 2;
        }
        return (std::min)(score, 8);
    }
    case 5: { // 1797:0086 Immelmann
        if (height > 8333.0f || speed < 200.0f || pitch < -10.0f || pitch > 20.0f || this->gogDamaged()) {
            // 1797:00c4: a damaged aircraft (504e:002e) does not loop
            return 0;
        }
        if (g.distance < 2.0f * gun && std::abs(g.bearing) < 20 && std::abs(g.heading_diff) > 160) {
            return 7;
        }
        int score = height < 1000.0f ? 3 : 0;  // 1797:0108: the height above ground (4E91), not the distance
        if (std::abs(g.bearing) >= 151) {
            score += 3;
        } else if (std::abs(g.bearing) >= 91) {
            score += 1;
        }
        return score;
    }
    case 6: { // 1797:02ca split-S, only right after a pursuit
        if (g.aspect >= 31 || g.distance > 1800.0f || pitch < -12.0f || pitch > 20.0f || gog.last_type != 7 ||
            height < 2.0f * floor) {
            return 0;
        }
        int score = speed < 130.0f ? 2 : 0;
        if (std::abs(g.bearing) > 135) {
            score += 2;
        }
        if (g.distance < 2.0f * gun) {
            score += 5;
        }
        return (std::min)(score, 8);
    }
    default:
        return 0;
    }
}

// the start methods (vtable +8); the attack and the pursuit act at once
void SCAIBrain::gogStart(int type, const GogGeometry &g) {
    gog.type = type;
    gog.target = g.target;
    gog.state = 0;
    switch (type) {
    case 22:
        gog.timer = 4.0f;
        break;
    case 14:
        gog.timer = 4.0f;
        break;
    case 15:
    case 5:
    case 6:
        gog.timer = 8.0f;
        break;
    case 3:
        gog.timer = 2.0f;
        gog.state = std::rand() % (this->gogHeight() < this->levelFloor() ? 5 : 8);
        break;
    default:
        gog.timer = 2.0f;
        break;
    }
    printf("AI %s#%d gog maneuver %d starts on %s (%s) weapon=0x%X quality=%d d=%.0f bearing=%d elev=%.0f hdiff=%d aspect=%d h=%.0f pitch=%.0f floor=%.0f vy=%.0f\n",owner->actor_name.c_str(),
           owner->actor_id, type, g.target != nullptr ? g.target->actor_name.c_str() : "none", gog.scores, gog.weapon,
           gog.quality, g.distance, g.bearing, g.rel.Elevation(), g.heading_diff, g.aspect, this->gogHeight(),
           owner->pilot->NosePitch(), this->levelFloor(), owner->plane->worldVelocity().y);
}

// 167c:0061: pop, the type is remembered as the last one
void SCAIBrain::gogEnd() {
    gog.last_type = gog.type;
    gog.type = -1;
    gog.target = nullptr;
}

// 167c:00ab
// GOG 504e:002e: the sum of the damage of the 23 system slots (flight +D8); non-zero = the aircraft is damaged
bool SCAIBrain::gogDamaged() const {
    auto &maxima = owner->object->entity->sysm;
    for (auto &zone : owner->plane->system_health) {
        auto mz = maxima.find(zone.first);
        if (mz == maxima.end()) {
            continue;
        }
        for (auto &sys : zone.second) {
            auto ms = mz->second.find(sys.first);
            if (ms != mz->second.end() && sys.second < ms->second) {
                return true;
            }
        }
    }
    return false;
}

// GOG 1499:0188, called by the climb-out and slow-recovery ticks below 200 with damage: no decision of its own. With a
// player in the mission (else nothing): an aircraft with a seat (+63h) says 09 (forced), bails out and is killed with
// no killer (4c6a:3166) and flight +96h bit 5 set; without one it says 0Ah (forced). No same-side test (the
// listing's sub_50FF had one, and its own damage / stall rule).
void SCAIBrain::gogEject() {
    if (this->playerActor() == nullptr || owner->plane->ejected) {
        return;
    }
    if (!owner->object->entity->can_eject) {
        if (this->say(0x0A, true)) {
            printf("AI %s#%d cannot eject (low and damaged)\n", owner->actor_name.c_str(), owner->actor_id);
        }
        return;
    }
    this->say(9, true);
    printf("AI %s#%d ejects (low and damaged)\n", owner->actor_name.c_str(), owner->actor_id);
    owner->plane->ejected = true;
    owner->plane->object->alive = false;
}

void SCAIBrain::gogCancel() {
    if (gog.type >= 0) {
        this->gogEnd();
    }
}

// 167c:0a8a, the attack's tick: aim (1499:0517) at the target's present position, its speed, fire
void SCAIBrain::gogAttackTick(const GogGeometry &g) {
    SCPilot *pilot = owner->pilot;
    RSIntel &intel = owner->mission->intel;
    Vector3D nose = owner->plane->forward;
    Vector3D direction = g.rel;
    direction.Normalize();
    // 1720:00a0 -> 1499:0517 (the listing's sub_6977), first step of every attack tick with a target: an enemy
    // whose nose is within 30 deg of the player and of the player's velocity is on the player's six (DS:5096, the
    // tail threat behind the wingman's 10h call and music 9), at any distance
    if (g.target == owner->mission->player && owner->team_id == 255 && g.target->plane != nullptr &&
        nose.AngleBetween(g.rel) < 30.0f && nose.AngleBetween(g.target->plane->worldVelocity()) < 30.0f) {
        owner->mission->player_tail_seen = owner;
    }
    // W = the selected station's predict (1499:03c0 -> weapon vtable +18h with the target, as the listing's sub_6469):
    // the gun's lead line (`gunPredict`), the nose for a missile (its predict is the zero vector) or no solution. W
    // only enters the 7 deg window (e / h between D and W); the snap and the steering use the line of sight D
    // (1499:0814 / 0862: 4E6B = 4E1D)
    Vector3D aim = this->gunAim(g.target);
    float e = direction.Elevation() - aim.Elevation();
    float h = signed180(aim.Azimuth() - direction.Azimuth());
    bool in_window = std::fabs(h) < 7.0f && std::fabs(e) < 7.0f && g.distance < (float) intel.range_gun;
    if (in_window && this->pilotLevel() != 0) {
        // 1499:0839: the matrix is set to the aim direction at once (orthonormalised keeping the nose)
        Vector3D span(owner->plane->ptw.v[0][0], owner->plane->ptw.v[0][1], owner->plane->ptw.v[0][2]);
        PlaneAttitudeEvent event;
        event.plane = owner->plane;
        SCPilot::AttitudeFromAxes(direction, span, event.yaw, event.pitch, event.roll);
        MessageBus::getInstance().publish(std::make_unique<PlaneAttitudeEvent>(event));
    } else {
        pilot->CmdGogSteer(g.rel, nose);
    }
    pilot->CmdGogSpeed(g.target_speed);
    station_request = false;  // 167c:0ab5
    uint16_t weapon = gog.weapon;
    if (weapon == 0 || !this->gogMayFire(weapon) || (this->loadedWeaponMask() & weapon) == 0) {
        return;
    }
    bool trigger = false;
    if (weapon == 0x800) {
        this->selected_mask = 0x800;
        if (in_window || attack.gun_frames > 0 || !this->aaRoll()) {
            trigger = true;
            attack.gun_frames++;
        }
    } else if (gog.quality > 0) {
        this->selected_mask = weapon;
        RSEntity *missile = this->loadedMissile(weapon);
        if (missile != nullptr) {
            if (station_tracked == g.target) {
                // 167c:0bfc: 4922:10fe(slot, target) != 0, the weapon's seeker choice (a decoy too)
                SCSimulatedObject *decoy = nullptr;
                SCMissionActors *seen = SCPlane::SeekerChoose(missile, g.target, nullptr, owner->mission,
                                                              owner->plane->position, owner->plane->forward,
                                                              owner->plane->worldVelocity(), &decoy);
                trigger = seen != nullptr || decoy != nullptr;
                if (trigger) {
                    attack.missiles++;
                    attack.last_missile = retarget.clock;
                    last_missile_launch = retarget.clock;
                }
            } else {
                // 167c:0c47: ask the station for the next lock (controls +21h); the station tick steps it
                station_request = true;
            }
        }
    }
    if (trigger) {
        last_fired_weapon = weapon;
        last_fire_second = (int) floorf(retarget.clock);
        pilot->Fire(weapon, g.target);
        printf("AI %s#%d fire weapon=0x%X d=%.0f bearing=%d aimed=%d window_gun=%d window_missiles=%d\n",
               owner->actor_name.c_str(), owner->actor_id, weapon, g.distance, g.bearing, in_window ? 1 : 0,
               attack.gun_frames, attack.missiles);
    }
}

// the tick methods (vtable +0Ch); false when the maneuver ended
bool SCAIBrain::gogTick() {
    SCPilot *pilot = owner->pilot;
    pilot->BeginManual();
    GogGeometry g = this->gogGeometry(gog.target);
    int level = this->pilotLevel();
    float speed = owner->plane->worldVelocity().Length();
    int pitch = (int) floorf(pilot->NosePitch());
    int bank = (int) floorf(pilot->BankAngle());
    gog.timer -= tick_dt;
    // the attack tick 1724A counts an enemy's tick in DS:164E before it tests its target (music 6)
    if (gog.type == 22 && owner->team_id == 255) {
        owner->mission->enemy_attack_seen = true;
    }
    bool needs_target = gog.type == 22 || gog.type == 7 || gog.type == 3;
    if (gog.timer < 0.0f || (needs_target && g.target == nullptr)) {
        this->gogEnd();
        pilot->CmdGogSpeed(speed);
        return false;
    }
    switch (gog.type) {
    case 22:
        this->gogAttackTick(g);
        break;
    case 7: {  // 167c:06c4 pursuit: straight at the target's present position
        RSIntel &intel = owner->mission->intel;
        float wanted;
        if (std::abs(g.bearing) < 30) {
            wanted = g.distance < (float) intel.range_gun / 2.0f && level != 0 ? g.target_speed : g.target_speed + 100.0f;
        } else {
            wanted = this->levelTurnSpeed();
        }
        if (g.target == owner->mission->player && owner->team_id != g.target->team_id && g.distance < (float) intel.range_gun &&
            std::abs(g.bearing) < 30 && std::abs(g.heading_diff) < 30) {
            owner->mission->player_tail_seen = owner;
        }
        // 16e0:0108: an enemy chasing the player, in gun range, with the player's nose on it (4E31 < 30): DS:164D
        if (g.target == owner->mission->player && owner->team_id == 255 && g.distance < (float) intel.range_gun &&
            g.aspect < 30) {
            owner->mission->player_on_enemy_tail_seen = true;
        }
        pilot->CmdGogSteer(g.rel, owner->plane->forward);
        pilot->CmdGogSpeed(wanted);
        break;
    }
    case 14:  // 167c:0846 climb-out
        if (this->gogHeight() < 200.0f && this->gogDamaged()) {
            this->gogEject();
        }
        pilot->CmdGogTargets(0, 20, 0, true);
        pilot->CmdGogSpeed(300.0f);
        break;
    case 15:  // 167c:08f1 slow recovery
        if (this->gogHeight() < 200.0f && this->gogDamaged()) {
            this->gogEject();
        }
        pilot->CmdGogTargets(0, 5, 0, true);
        pilot->CmdGogSpeed(300.0f);
        break;
    case 3: { // 167c:01e3 jink, table 167c:0297
        static const int pitches[8] = {30, 30, 30, 0, 0, -30, -30, -30};
        static const int turns[8] = {-30, 0, 30, -30, -30, -30, 0, 30};
        // 1690:00ce: an enemy jinking away from the player (+17h, set at the start when its target is the player)
        if (owner->team_id == 255 && gog.target == owner->mission->player) {
            owner->mission->player_on_enemy_tail_seen = true;
        }
        pilot->CmdGogTargets(turns[gog.state], pitches[gog.state], bank, false);
        pilot->CmdGogSpeed(this->levelTurnSpeed());
        break;
    }
    case 4:   // 167c:103f zoom climb
        pilot->CmdGogTargets(0, speed < 100.0f ? 0 : 30, bank, false);
        pilot->CmdGogSpeed(400.0f);
        break;
    case 5:   // 167c:02e4 Immelmann, table 03c0
        if (gog.state == 0) {
            pilot->CmdGogTargets(0, pitch, 0, false);
            if (std::abs(bank) < 20) {
                gog.state = 1;
            }
        } else if (gog.state == 1) {
            pilot->CmdGogTargets(0, pitch, 0, false);
            pilot->CmdPitchStick((float) GOG_PULL[level]);
            if (pitch > 35) {
                gog.state = 2;
            }
        } else if (gog.state == 2) {
            pilot->CmdPitchStick((float) GOG_PULL[level]);
            if (pitch < 30) {
                gog.state = 3;
            }
        } else {
            pilot->CmdGogTargets(0, 0, bank, false);
            if (pitch < 15) {
                pilot->CmdGogSpeed(400.0f);
                this->gogEnd();
                return false;
            }
        }
        pilot->CmdGogSpeed(400.0f);
        break;
    case 6:   // 167c:10c2 split-S, table 11ad
        if (gog.state == 0) {
            pilot->CmdGogTargets(0, pitch, 180, false);
            pilot->CmdGogSpeed(300.0f);
            if (std::abs(bank) > 160) {
                gog.state = 1;
            }
        } else if (gog.state == 1) {
            pilot->CmdGogTargets(0, pitch, 180, false);
            pilot->CmdGogSpeed(150.0f);
            pilot->CmdPitchStick((float) GOG_PULL[level]);
            if (pitch < -35) {
                gog.state = 2;
            }
        } else if (gog.state == 2) {
            pilot->CmdGogSpeed(150.0f);
            pilot->CmdPitchStick((float) GOG_PULL[level]);
            if (pitch > -35) {
                gog.state = 3;
            }
        } else {
            pilot->CmdGogTargets(0, 0, bank, false);
            pilot->CmdGogSpeed(300.0f);
        }
        break;
    default:
        this->gogEnd();
        return false;
    }
    return true;
}

// 1521:0d8a: tick the running maneuver, or choose a target and the best-scoring maneuver
bool SCAIBrain::gogCombat() {
    if (!gogEnabled()) {
        return false;
    }
    // SC_SPLITS_TEST=NAME#ID:CALL:X:Z:Y:HEADING:SPEED (GAPS 71, scripts/dosbox_x/splits_force.py in the original): at
    // its CALL-th selector call the named aircraft is put at X, Z, absolute height Y, wings level on HEADING (deg),
    // and on the next call given SPEED m/s along its nose and started on the split-S, as after a pursuit
    static const char *splits_spec = std::getenv("SC_SPLITS_TEST");
    if (splits_spec != nullptr) {
        static int splits_calls = 0;
        char who[64] = {0};
        int at = 0;
        float sx = 0.0f, sz = 0.0f, sy = 0.0f, heading = 0.0f, speed = 0.0f;
        char me[80];
        snprintf(me, sizeof(me), "%s#%d", owner->actor_name.c_str(), owner->actor_id);
        if (sscanf(splits_spec, "%63[^:]:%d:%f:%f:%f:%f:%f", who, &at, &sx, &sz, &sy, &heading, &speed) == 7 &&
            strcmp(who, me) == 0) {
            splits_calls++;
            if (splits_calls == at) {
                owner->plane->x = owner->plane->last_px = sx;
                owner->plane->y = owner->plane->last_py = sy;
                owner->plane->z = owner->plane->last_pz = sz;
                owner->plane->pitch = 0;
                owner->plane->roll = 0;
                owner->plane->yaw = (int) (heading * 10.0f);
                printf("SPLITS_TEST %s placed at %.0f %.0f %.0f heading %.0f\n", me, sx, sy, sz, heading);
            } else if (splits_calls == at + 1) {
                owner->plane->velocity = owner->plane->forward * speed;
                if (this->behaviorRunning()) {
                    this->abandonBehavior();
                }
                gog.last_type = 7;
                this->gogStart(6, this->gogGeometry(air_target));
                owner->pilot->BeginManual();
                owner->pilot->CmdGogSpeed(speed);
                printf("SPLITS_TEST %s split-S started: h %.0f (ground %.0f) speed %.0f pitch %.1f\n", me,
                       this->gogHeight(), owner->plane->groundlevel, speed, owner->pilot->NosePitch());
                return true;
            }
        }
    }
    // 1521:0d92: a running maneuver (pilot+0D, any type: the navigate 15h of the wander or of an order included) is
    // ticked and the selector returns 1. Only the engage reaction (1b55:0341) cancels a nav maneuver before it calls
    // 0d8a (gogEngageReaction does). Cancelling it here on every call left a plane with no air target and no order
    // (MISN-1B's Stern after his bombs, goals 5 2 4 3) restarting the wander's segment each think with nothing
    // steering: it dived through the ground, where the original's Stern flies the navigate maneuver level.
    if (this->behaviorRunning()) {
        this->decide("%s en cours", this->behaviorLabel().c_str());
        this->tickBehavior();
        return true;
    }
    if (gog.type >= 0) {
        if (this->gogTick()) {
            this->decide("gog %d en cours contre %s (%.1f s)", gog.type,
                         gog.target != nullptr ? gog.target->actor_name.c_str() : "?", gog.timer);
            return true;
        }
    }
    SCMissionActors *target = this->gogPickTarget();
    if (target == nullptr) {
        return false;
    }
    air_target = target;
    ground_target = nullptr;
    owner->current_target = target->actor_id;
    target->attacker = owner;
    GogGeometry g = this->gogGeometry(target);
    // list order: ground attack (19, no air score), attack 22, climb-out 14, slow recovery 15, pursuit 7, then the
    // MVRS codes 3-6 with their weights (a000:0548; other codes create nothing)
    int types[14] = {22, 14, 15, 7};
    int weights[14] = {0, 0, 0, 0};
    int count = 4;
    for (auto &entry : owner->profile->ai.mvrs) {
        if (entry.node_id >= 3 && entry.node_id <= 6 && count < 10) {
            types[count] = entry.node_id;
            weights[count] = entry.value;
            count++;
        }
    }
    int best = -1000;
    int pick = -1;
    gog.scores[0] = '\0';
    for (int i = 0; i < count; i++) {
        if (types[i] == 22 && gog.last_type == 22) {
            continue;
        }
        int s = this->gogEvaluate(types[i], g);
        if (s == 0) {
            continue;
        }
        int total = s + weights[i] + ((std::rand() & 1) ? 1 : -1);
        size_t used = strlen(gog.scores);
        snprintf(gog.scores + used, sizeof(gog.scores) - used, "%s%d:%d", used > 0 ? " " : "", types[i], total);
        if (total > best) {
            best = total;
            pick = types[i];
        }
    }
    if (pick < 0) {
        return false;
    }
    if (pick == 22) {
        // the evaluate of the attack fills its weapon and quality; another candidate's evaluate does not touch them
        this->gogEvaluate(22, g);
    }
    this->gogStart(pick, g);
    if (pick == 22 || pick == 7) {
        this->gogTick();
    } else {
        owner->pilot->BeginManual();
        owner->pilot->CmdGogSpeed(owner->plane->worldVelocity().Length());
    }
    this->decide("gog : %d contre %s (%s)", pick, target->actor_name.c_str(), gog.scores);
    return true;
}

// 4922:11f9, the weapon station's lock (doc/decomp/GOG_AI_BEHAVIOURS.md "AI missile lock"), run every frame. Air
// mode: candidates are the aircraft within the station's range and cone, +3Eh / +42h, from the aircraft's WEAP INFO
// chunk (4be1:123e; 20000 / 60 deg without one, 4be1:0e2x). Read live in MISN-1A: F-16 80000 / 90, MiG-21 20000 /
// 30. The AI's own side is included (option DS:510A off). A request (controls +21h) steps the lock two distance ranks
// (2ec2:08a0 twice: next farther, wrapping to the nearest) and never keeps the old lock; without a request the lock
// is dropped when it leaves the range or the cone (4f54:0002).
void SCAIBrain::stationTick() {
    RSEntity *jet = owner->object != nullptr ? owner->object->entity : nullptr;
    const bool has_info = jet != nullptr && jet->air_target_range > 0;
    const float range = has_info ? (float) jet->air_target_range : 20000.0f;
    const int cone_deg = has_info ? jet->air_target_cone : 60;
    // 08a0 skips the cone test at 180 deg
    const float cos_cone = cone_deg >= 180 ? -2.0f : cosf((float) cone_deg * (float) M_PI / 180.0f);
    Vector3D own = owner->plane->position;
    Vector3D nose = owner->plane->forward;
    auto inside = [&](SCMissionActors *actor, float &distance) {
        if (actor == nullptr || actor == owner || actor->is_destroyed || actor->plane == nullptr ||
            actor->object == nullptr || !actor->object->alive || (!actor->is_active && actor != owner->mission->player)) {
            return false;
        }
        Vector3D rel = actor->plane->position - own;
        distance = rel.Length();
        if (distance <= 0.0f || distance >= range) {
            return false;
        }
        rel.Normalize();
        return rel.DotProduct(&nose) >= cos_cone;
    };
    float d = 0.0f;
    if (!station_request) {
        if (station_tracked != nullptr && !inside(station_tracked, d)) {
            station_tracked = nullptr;
        }
        return;
    }
    // 2ec2:08a0(current, dir 1): the nearest candidate farther than current, else the nearest, else current
    auto step = [&](SCMissionActors *current) {
        float current_d = 0.0f;
        if (current != nullptr && current->plane != nullptr) {
            current_d = (current->plane->position - own).Length();
        }
        SCMissionActors *next = nullptr;
        SCMissionActors *nearest = nullptr;
        float next_d = 0.0f;
        float nearest_d = 0.0f;
        for (auto actor : owner->mission->actors) {
            float ad = 0.0f;
            if (actor == current || !inside(actor, ad)) {
                continue;
            }
            if (nearest == nullptr || ad < nearest_d) {
                nearest = actor;
                nearest_d = ad;
            }
            if (ad > current_d && (next == nullptr || ad < next_d)) {
                next = actor;
                next_d = ad;
            }
        }
        return next != nullptr ? next : (nearest != nullptr ? nearest : current);
    };
    // 4922:1de5: the request search
    SCMissionActors *old = station_tracked;
    SCMissionActors *first = step(old);
    SCMissionActors *lock = step(first);
    bool accepted = false;
    for (int guard = 0; guard < 64; guard++) {
        accepted = lock != old;  // 510A off: any candidate, never the old lock
        if (accepted || lock == first) {
            break;
        }
        lock = step(lock);
    }
    station_tracked = accepted ? lock : old;
}
