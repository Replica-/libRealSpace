#include "precomp.h"
#include "SCAIBrain.h"
#include "../engine/gametimer.h"
#include <cstdarg>

// Goal_MoraleReaction_878F : vitesse voulue de la fuite, (250, 100, 0) en axes asm
static const Vector3D FLEE_VELOCITY(250.0f, 0.0f, -100.0f);

SCAIBrain::SCAIBrain(SCMissionActors *owner) {
    this->owner = owner;
    // AIEntity_CreateByType_12B4E : horloge decalee de 0x19 (24.8) par entite creee
    owner->mission->ai_clock_stagger += 25.0f / 256.0f;
    retarget.clock = owner->mission->ai_clock_stagger;
    // PilotProfile_LoadNUMSCompanionFile_73FB4 : masque +0x179 selon FL
    int flying = owner->profile->ai.atrb.FL;
    retarget.mask = flying < 4 ? 15 : flying < 11 ? 7 : 3;
}

// AIEntity_MasterTick_5ACC
void SCAIBrain::decide(const char *format, ...) {
    size_t length = strlen(decision);
    if (length > 0 && length + 3 < sizeof(decision)) {
        strcat(decision, " > ");
        length += 3;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(decision + length, sizeof(decision) - length, format, args);
    va_end(args);
}
std::string SCAIBrain::behaviorLabel() {
    if (behaviors.empty()) {
        return "aucun";
    }
    switch (behaviors.back()) {
        case BEHAVIOR_MANEUVER:
            return "manoeuvre ID " + std::to_string(maneuver.id);
        case BEHAVIOR_NAVIGATION:
            return "navigation ID 21";
        case BEHAVIOR_GROUND_ATTACK:
            return "attaque au sol";
        case BEHAVIOR_TAKEOFF:
            return "decollage";
        case BEHAVIOR_LANDING:
            return "atterrissage";
    }
    return "?";
}
void SCAIBrain::tick() {
    decision[0] = '\0';
    owner->pilot->ClearGuidance();
    selector_ran = false;
    // sub_BD3F (the six / missile warnings) runs at the end of the wingman's follow handler (sub_B953), after its
    // threat engage (loc_BAE2: forced 10h). The remake's leader calls run every frame from SCStrike, before the
    // mission update whose events run this think, so they would see a newly latched threat a frame before the think
    // and say a gated 10h first (MISN-2A: Janet's "Hostile at six o'clock!" queued twice; the original queues the
    // forced one, then gates the repeat out). They use the threat this think saw instead.
    tail_threat_thought = owner->mission->player_tail_threat;
    this->updateTimers();
    // GOG 4fbb (missile launch): a missile fired at an AI aircraft is stored at once in its pilot's +1ECh (44df:0235),
    // with no detection roll; the listing's build let acquireBestThreat find it with an FL roll
    if (std::getenv("SC_LISTING_COMBAT") == nullptr && missile_threat == nullptr) {
        SCSimulatedObject *missile = owner->weapon_shooted_at_me;
        if (missile != nullptr && missile->alive && missile->target == owner && missile->obj != nullptr &&
            missile->obj->entity_type == EntityType::missiles) {
            missile_threat = missile;
            reaction_level = REACT_MISSILE;
            printf("AI %s#%d missile threat %s\n", owner->actor_name.c_str(), owner->actor_id, missile->obj->name.c_str());
        }
    }
    // (aircraft placed in flight once had a calibrated 4 s "pause" here: GOG's stick controller, SCPilot::gogSteer,
    // gives the measured roll to the level's bank, the held bank and the rising nose by itself)
    if (!owner->plane->ejected) {
        this->topLevelThink();
    } else if (formation.active) {
        // pilote ejecte (flags_75 bit 5) en mode formation (bit 3 de +0x28B)
        this->decide("pilote ejecte : formation");
        this->followAllyExec(this->followLeader());
    } else {
        // AI_TriggerBehaviorUpdate : pilote ejecte, le comportement en cours est abandonne
        this->decide("pilote ejecte : abandon");
        this->abandonBehavior();
    }
    // GOG 488d:0016 runs the station tick (4922:11f9) in every aircraft's update
    if (std::getenv("SC_LISTING_COMBAT") == nullptr && !owner->plane->ejected) {
        this->stationTick();
    }
    just_hit = false;
    escort_leader_free = false;
}

void SCAIBrain::updateTimers() {
    if (!mood.home_set) {
        mood.home = owner->plane->position;
        mood.home_set = true;
        if (!owner->follow_slot_set) {
            // PilotProfile_LoadNUMSCompanionFile_73FB4 : entite+0x14A = NUMS (RSIntel range {x, z, y})
            Vector3D nums = owner->mission->intel.formation_offset;
            owner->follow_slot = Vector3D(nums.x, nums.z, nums.y);
        }
    }
    debug_ticks++;
    // horloge +0x175, fenetres de ciblage rearmees a leur fermeture
    retarget.advance(tick_dt);
    if (mood.mutiny) {
        air_target = this->playerActor();
    }
    morale = this->computeMorale();
    mood.discipline_timer -= tick_dt;
    if (mood.discipline_timer <= 0.0f) {
        static const int adjust[4] = {7, 4, -3, -5};
        mood.disciplined = this->loyalty() + adjust[morale - 2] > 7;
        mood.discipline_timer = 3.0f;
    }
    mood.timer -= tick_dt;
    ground_attack_active = false;
}

// AI_TopLevelThink (AI_TICK_CALL_GRAPH.md, "Ordre complet d'un tick")
void SCAIBrain::topLevelThink() {
    bool airborne = !owner->plane->on_ground;
    // GOG's think 1521:0006 has none of the listing's steps 1 (retarget after an air-to-air launch, sub_3314), 2 (the
    // ace's threat break, sub_5392) and the stall / ground reflexes of 3: its climb-out and slow recovery (types 0Eh /
    // 0Fh) are only scored by the maneuver selector, which `gogCombat` ports. The collision avoidance stays (1b55:026e).
    const bool listing = std::getenv("SC_LISTING_COMBAT") != nullptr;
    // 1. missile air-air tire au cycle precedent (byte_6E4D7) et FL >= 12
    if (listing && owner->mission->aa_missile_launched_last && owner->profile->ai.atrb.FL >= 12) {
        this->acquireBestThreat(false);
    }
    // 2. alerte de menace, sautee en decollage/atterrissage et au sol
    bool ground_order = owner->current_command == OP_SET_OBJ_TAKE_OFF || owner->current_command == OP_SET_OBJ_LAND;
    if (listing && airborne && !ground_order) {
        this->incomingThreatWarning();
    }
    // 3. reflexes : decrochage (niveau <= 5), sol (<= 4), collision entre avions (<= 3) ; si l'un reagit, fin
    if (airborne) {
        bool reacted = listing && !this->behaviorRunning() && this->runReflexes();
        if (reacted) {
            this->decide("reflexe : manoeuvre ID %d", maneuver.id);
        }
        if (!reacted && reaction_level <= REACT_COLLISION) {
            reacted = this->scanCollisionThreats();
            if (reacted) {
                this->decide("evitement de collision");
            }
        }
        if (reacted) {
            if (missile_threat != nullptr) {
                this->missileCountermeasures();
            }
            return;
        }
    }
    // 4. reactions prioritaires : esquive de missile (+0x281 pose, aucun comportement, niveau 2), entree en combat contre un attaquant
    // GOG 1521:0092: a pilot with no behaviour running evades; a level-2 pilot evades even while busy; a busy level-0
    // pilot does nothing; the others only drop decoys (1521:0aa4)
    if (missile_threat != nullptr) {
        bool busy = this->behaviorRunning();
        int level = this->pilotLevel();
        if ((!busy || level == 2) && reaction_level == REACT_MISSILE) {
            if (this->reactToMissile()) {
                this->decide("esquive de missile");
                return;
            }
        } else if (!(busy && level == 0) && retarget.fastWindow()) {
            // 1521:00d5: decoys (1521:0aa4) only when the fast window opens
            this->missileCountermeasures();
        }
    }
    if (airborne && reaction_level <= REACT_ENGAGED && this->engageAttackerReaction()) {
        this->decide("reaction a l'attaquant %s", air_target != nullptr ? air_target->actor_name.c_str() : "?");
        return;
    }
    // 5. pendant une reaction, le comportement en cours garde la main
    if (this->behaviorRunning() && reaction_level != REACT_NONE) {
        this->decide("reaction %d : %s en cours", reaction_level, this->behaviorLabel().c_str());
        this->tickBehavior();
        return;
    }
    // 6. GOAL
    this->runGoalSelectors();
    // loc_850B : rafale de canon en cours, selecteur pas passe ce tick
    if (burst_remaining > 0 && last_fired_weapon == 0x800 && !selector_ran) {
        burst_remaining--;
        owner->pilot->Fire(0x800, air_target);
    }
}

// GOG 1b55:0341 (doc/decomp/GOG_AI_BEHAVIOURS.md "Engage reaction"). The test runs only when hit, when the slow
// window opens (8 s for FL < 6, else 4 s; with a retarget by 1632:011e, air only) or to clear an engaged state; it
// needs GOAL 1 (+1F7h). A wingman (order AAh, +136h == 0) engages when its leader is not the player or when the
// attacker's own target is this plane; any other plane of class < 9 breaks off into the wander when idle without an
// order or flying to a waypoint; a fighter (class >= 9) fights. Then, when the leader is the player, radio call 6
// on a coin toss.
bool SCAIBrain::gogEngageReaction() {
    if (just_hit || retarget.slowWindow()) {
        SCMissionActors *picked = this->gogPickTarget();
        if (picked != nullptr) {
            air_target = picked;
        }
    } else if (reaction_level != REACT_ENGAGED) {
        return false;
    }
    bool was_engaged = reaction_level == REACT_ENGAGED;
    if (was_engaged) {
        reaction_level = REACT_NONE;
    }
    const std::vector<uint8_t> &goals = owner->profile->ai.goal;
    bool goal1 = std::find(goals.begin(), goals.end(), (uint8_t) 1) != goals.end();
    if (air_target == nullptr || air_target->plane == nullptr || reaction_level != REACT_NONE || !goal1) {
        return false;
    }
    if (!just_hit) {
        Vector3D to_target = air_target->plane->position - owner->plane->position;
        float heading_difference = owner->plane->forward.AngleBetween(air_target->plane->forward);
        float bearing = owner->plane->forward.AngleBetween(to_target);
        // 1499:0019 gives whole degrees: |bearing| >= 151, |heading difference| <= 29, distance < 4E39 (gun range)
        if (floorf(bearing) < 151.0f || floorf(heading_difference) > 29.0f ||
            to_target.Length() >= (float) owner->mission->intel.range_gun) {
            return false;
        }
    }
    reaction_level = REACT_ENGAGED;
    if (!was_engaged) {
        printf("AI %s#%d engage attacker=%s hit=%d command=%d formation.leader_state=%d\n", owner->actor_name.c_str(),
               owner->actor_id, air_target->actor_name.c_str(), just_hit ? 1 : 0, owner->current_command,
               formation.leader_state);
    }
    SCMissionActors *player = this->playerActor();
    SCMissionActors *leader = this->leaderActor();
    bool leader_is_player = player != nullptr && leader == player;
    bool fought = false;
    if (owner->current_command == OP_SET_OBJ_FOLLOW_ALLY && formation.leader_state == 0) {
        bool aims_at_me = air_target->brain != nullptr && air_target->brain->air_target == owner;
        if (!leader_is_player || aims_at_me) {
            formation.leader_state = 3;
            owner->target = air_target;
            engage_target = air_target;
            if (leader_is_player) {
                this->say(0x12);
            }
        }
    } else if (owner->current_command == OP_SET_OBJ_FOLLOW_ALLY || owner->object->entity->combat_class < 9) {
        if (!this->behaviorRunning() &&
            (owner->current_command == OP_NOOP || owner->current_command == OP_SET_OBJ_FLY_TO_WP)) {
            nav.reached = true;
            objective_locked = true;
            this->wander();
        }
    } else {
        fought = true;
        if (!behaviors.empty() && behaviors.back() == BEHAVIOR_NAVIGATION) {
            this->abandonNavigation();
        }
        this->combatStep(false);
    }
    if (leader_is_player && (std::rand() & 1) != 0) {
        this->say(6);
    }
    return fought;
}

bool SCAIBrain::engageAttackerReaction() {
    // AI_EngageAttackerReaction_E246 (1) : touche, ou fenetre rapide
    if (std::getenv("SC_LISTING_COMBAT") == nullptr) {
        return this->gogEngageReaction();
    } else if (just_hit || retarget.fastWindow()) {
        this->acquireBestThreat(false);
    }
    bool was_engaged = reaction_level == REACT_ENGAGED;
    if (reaction_level == REACT_ENGAGED) {
        reaction_level = REACT_NONE;
    }
    if (air_target == nullptr || air_target->plane == nullptr || reaction_level != REACT_NONE) {
        return false;
    }
    Vector3D to_target = air_target->plane->position - owner->plane->position;
    float nose_vs_target_nose = owner->plane->forward.AngleBetween(air_target->plane->forward);
    float nose_vs_direction = owner->plane->forward.AngleBetween(to_target);
    bool on_my_six = nose_vs_direction > 150.0f && nose_vs_target_nose < 30.0f && to_target.Length() < (float) owner->mission->intel.range_gun; // sub_E246: dword_7201C, the gun range
    if (!just_hit && !on_my_six) {
        return false;
    }
    reaction_level = REACT_ENGAGED;
    if (!was_engaged) printf("AI %s#%d engage attacker=%s hit=%d six=%d command=%d formation.leader_state=%d\n", owner->actor_name.c_str(), owner->actor_id, air_target->actor_name.c_str(), just_hit ? 1 : 0, on_my_six ? 1 : 0, owner->current_command, formation.leader_state);
    if (owner->current_command == OP_SET_OBJ_FOLLOW_ALLY) {
        if (formation.leader_state != 0) {
            return false;
        }
        bool leader_is_player = false;
        for (auto actor : owner->mission->actors) {
            if (actor->actor_id == owner->current_command_arg) {
                leader_is_player = actor->actor_name == "PLAYER";
                break;
            }
        }
        bool aims_at_me = air_target->brain != nullptr && air_target->brain->air_target == owner;
        if (!leader_is_player && !aims_at_me) {
            return false;
        }
        formation.leader_state = 3;
        if (owner->target != air_target) {
            printf("AI %s#%d switching engage airtarget target from %s#%d to %s#%d\n", owner->actor_name.c_str(), owner->actor_id,
                   owner->target ? owner->target->actor_name.c_str() : "none", owner->target ? owner->target->actor_id : -1,
                   air_target->actor_name.c_str(), air_target->actor_id);
        }
        owner->target = air_target;
        engage_target = air_target;
        if (leader_is_player) {
            this->say(0x12);  // gated, flag 0 as in the original
        }
        return false;
    }
    // (4b) chasseur (JINF +0x52 >= 9) : abandon d'une navigation ID21 en cours, combat, renvoie 1
    if (owner->object->entity->combat_class >= 9) {
        if (!behaviors.empty() && behaviors.back() == BEHAVIOR_NAVIGATION) {
            this->abandonNavigation();
        }
        this->combatStep(false);
        return true;
    }
    // (4c) rien en cours, sans ordre ou ordre de vol : errance, ordre verrouille
    if (!this->behaviorRunning() && (owner->current_command == OP_NOOP || owner->current_command == OP_SET_OBJ_FLY_TO_WP)) {
        nav.reached = true;
        objective_locked = true;
        this->wander();
    }
    return false;
}

bool SCAIBrain::followAllyOrder(uint8_t arg) {
    // Goal_SelectTransition
    SCMissionActors *leader = this->followLeader();
    // 07cd:02c8: FOLLOW ends when the leader has no sim any more (inactive: not yet activated, or its wreck is gone),
    // so escorts written as "FOLLOW(x) GOTO_IF_BUSY DESTROY_T(y)" move on when their leader dies
    if (leader != nullptr && leader != this->playerActor() && !leader->is_active) {
        formation.leader = nullptr;
        leader = nullptr;
    }
    bool formed = this->followAllyExec(leader);
    leader = formation.leader;
    if (!formed && leader == nullptr) {
        owner->current_command_executed = true;
        return false;
    }
    owner->current_command_executed = false;
    if (formation.leader_state == 2) {
        // Goal_SelectTransition, etat 2 : comportement en cours, sinon ID21 vers le point pose par Goal_MoraleReaction_878F
        objective_locked = true;
        if (this->behaviorRunning()) {
            this->tickBehavior();
        } else {
            this->applyNavigation(mood.destination, Vector3D(250.0f, 0.0f, 0.0f), 2.0f);
        }
        return true;
    }
    if (formation.leader_state == 3) {
        SCMissionActors *engaged = owner->target;
        if (engaged == nullptr || engaged->is_destroyed || (engaged->plane != nullptr && engaged->plane->object->alive == 0)) {
            formation.leader_state = 0;
            owner->target = nullptr;
            owner->current_target = SCMissionActors::NO_TARGET;
            printf("followAllyOrder l202 : AI %s#%d switching current target from %d to %d\n", owner->actor_name.c_str(), owner->actor_id, owner->current_target, SCMissionActors::NO_TARGET);
        }
    }
    if (formation.leader_state == 0) {
        objective_locked = false;
        SCMissionActors *threat = owner->mission->player_tail_threat;
        if (threat != nullptr && leader == this->playerActor() && mood.disciplined) {
            this->endManeuver(false);
            formation.leader_state = 3;
            if (owner->target != threat) {
                printf("AI %s#%d switching threat engage target from %s#%d to %s#%d (clock %.2f)\n", owner->actor_name.c_str(),
                       owner->actor_id, owner->target ? owner->target->actor_name.c_str() : "none",
                       owner->target ? owner->target->actor_id : -1, threat->actor_name.c_str(), threat->actor_id,
                       retarget.clock);
            }
            owner->target = threat;
            air_target = threat;
            engage_target = threat;
            objective_locked = true;
            // loc_BAE2: forced 10h now, and 12h ("I'll deal with this one") left in +15Bh for sub_BD3F
            this->say(0x10, true);
            pending_message = 0x12;
        } else if (!formation.active) {
            if (maneuver.id == 0 && reaction_level == REACT_MISSILE) {
                this->combatStep(false);
            } else {
                this->followWaypoints(leader);
            }
        }
    }
    if (formation.leader_state == 3 && formation.previous_state != 3) {
        formation.engage_step = 0;
        formation.engage_time = retarget.clock;
    }
    formation.previous_state = formation.leader_state;
    if (formation.leader_state == 3) {
        // Goal_SelectTransition etat 3 (loc_BC7E) : ordre verrouille
        objective_locked = true;
        bool ground = ground_target != nullptr && owner->target == ground_target;
        if (!ground && std::getenv("SC_LISTING_COMBAT") == nullptr) {
            this->gogWingmanEngaged(leader);
        } else {
            // a ground target given by the 'attack my target' radio command is attacked with the ground weapons
            this->combatStep(ground);
        }
    } else if (formation.leader_state == 1) {
        objective_locked = true;
        this->combatStep(!mood.mutiny);
    }
    return true;
}

// GOG 1911:090e, the air-engaged state (+136h == 3) of the follow order (doc/decomp/GOG_AI_BEHAVIOURS.md 2.8). Sub-state
// +14Dh: 0 -> fight at once (3) when the target is within 60 deg of the nose and its heading within 90 deg of mine,
// else break (1); 1 -> 4 s straight at full throttle (the type 14h maneuver) perpendicular to the leader -> me line,
// on the target's side; 2 -> until that maneuver ends; 3 -> the maneuver selector, until it has nothing to do or, for
// a plane not on the player's side, 60 s after the engagement began (+14Fh); 4 -> back to following (+136h = 0).
void SCAIBrain::gogWingmanEngaged(SCMissionActors *leader) {
    SCMissionActors *target = owner->target;
    auto back_to_formation = [&]() {
        formation.engage_step = 0;
        formation.leader_state = 0;
        formation.previous_state = 0;
        objective_locked = false;
    };
    if (leader == nullptr || target == nullptr || target->is_destroyed || target->object == nullptr ||
        !target->object->alive) {
        back_to_formation();
        return;
    }
    if (target->plane == nullptr) {
        return;  // 0943: only an aircraft is fought here
    }
    if (air_target == nullptr) {
        air_target = target;
    }
    auto horizontal = [](Vector3D v) {
        v.y = 0.0f;
        return v;
    };
    switch (formation.engage_step) {
    case 1: {
        // 1911:0a88: the leader's (+132h) heading (vtable +3Ch, +0Ch), horizontal and unit, turned 90 deg; flipped when
        // more than 90 deg (1499:0019, horizontal) from leader -> me (+D2h minus +132h), so the break goes outward on
        // this plane's side of the leader's track. (Was: leader -> me turned 90 deg, flipped toward the target, which
        // sent MISN-12A's Billy across the Goon's tail instead of away from it.)
        Vector3D heading = horizontal(leader->plane->forward);
        heading.Normalize();
        Vector3D side(heading.z, 0.0f, -heading.x);
        Vector3D from_leader = horizontal(owner->plane->position - leader->plane->position);
        if (side.AngleBetween(from_leader) > 90.0f) {
            side = Vector3D(-side.x, 0.0f, -side.z);
        }
        this->gogCancel();
        this->abandonBehavior();
        this->applyManeuver(20, nullptr, reaction_level);
        maneuver.segment = side;
        maneuver.segment_timer = 4.0f;
        formation.engage_step = 2;
        this->decide("ailier : degagement 4 s");
        this->tickBehavior();
        return;
    }
    case 2:
        if (this->behaviorRunning()) {
            this->tickBehavior();
            return;
        }
        formation.engage_step = 3;
        return;
    case 3: {
        if (!this->gogCombat()) {
            formation.engage_step = 4;
        } else if (owner->team_id != 1 && retarget.clock - formation.engage_time > 60.0f) {
            formation.engage_step = 4;
        }
        if (formation.engage_step == 4) {
            printf("AI %s#%d wingman back to formation after %.0f s\n", owner->actor_name.c_str(), owner->actor_id,
                   retarget.clock - formation.engage_time);
        }
        return;
    }
    case 4:
        back_to_formation();
        return;
    default: {
        Vector3D nose = horizontal(owner->plane->forward);
        Vector3D to_target = horizontal(target->plane->position - owner->plane->position);
        Vector3D target_nose = horizontal(target->plane->forward);
        float bearing = floorf(nose.AngleBetween(to_target));
        float heading_difference = floorf(nose.AngleBetween(target_nose));
        this->gogCancel();
        this->endManeuver(false);
        formation.engage_step = bearing < 60.0f && heading_difference < 90.0f ? 3 : 1;
        printf("AI %s#%d wingman engages %s: %s (bearing %.0f, heading difference %.0f)\n", owner->actor_name.c_str(),
               owner->actor_id, target->actor_name.c_str(), formation.engage_step == 3 ? "fights" : "breaks 4 s",
               bearing, heading_difference);
        return;
    }
    }
}

SCMissionActors *SCAIBrain::playerActor() {
    for (auto actor : owner->mission->actors) {
        if (actor->actor_name == "PLAYER") {
            return actor;
        }
    }
    return nullptr;
}

// STRIKE.EXE 0911:0cfd (file 0x1200D). Only the player is answered. A wingman busy with an order of its own (not
// FOLLOW, not state 1, not already under a radio order) refuses everything but the status request. Status replies
// with the morale (2-5). The other commands need the player as leader; g/h/i/k/l also need obedience
// (LY + {7,4,-3,-5}[morale-2] > 7), 'j' and 'm' do not.
int SCAIBrain::loyalty() const {
    return (int) owner->profile->ai.atrb.LY - ly_penalty;
}

int SCAIBrain::confidence() const {
    return (int) owner->profile->ai.atrb.CN - cn_penalty;
}

bool SCAIBrain::talkGate(uint8_t message) {
    // GOG 1911:1403 (the listing's sub_CC7A): the talk value is VB (pilot +B3h) for messages 6, 8, 10h, 11h, 13h and
    // 20h (table 1911:14bb), 16 for any other. The listing's list had 7 instead of 13h, and the remake read TH.
    int talk = 16;
    switch (message) {
    case 6:
    case 8:
    case 0x10:
    case 0x11:
    case 0x13:
    case 0x20:
        talk = owner->profile->ai.atrb.VB;
        break;
    default:
        break;
    }
    // the same message as last time is less likely
    if (last_message == message && message != 0xFF && talk > 3) {
        talk -= 3;
    }
    if (talk == 0 || formation.leader_state == 2) {
        return false;
    }
    if (talk > 14) {
        return true;
    }
    // seconds since the last message over 80 / 60 / 40 / 30 (1911:1486..14ab; the listing's last band was 20)
    int elapsed = (int) floorf(retarget.clock) - last_message_time;
    int limit = talk < 4 ? 80 : talk < 8 ? 60 : talk < 12 ? 40 : 30;    return elapsed > limit;
}

bool SCAIBrain::say(uint8_t message, bool forced) {
    bool said = false;
    if (!muted && (forced || this->talkGate(message))) {
        // sub_CB45: the generic enemy voice (radio +51h, the profile's SPCH, == 0Ch) turns 09 / 0Ah into one of its
        // cries on sub_70D & 7. 09: 0 -> 17h, 1 -> 18h, 2..5 -> 19h, 6..7 -> 09. 0Ah: 0 -> 00 when the roll's low six
        // bits are all 0, else 1Ah; 1..6 -> 1Bh; 7 -> 1Ah. The gate and the record keep the asked id.
        uint8_t spoken = message;
        if ((message == 9 || message == 0x0A) && owner->profile != nullptr && owner->profile->radi.spch == 0x0C) {
            int roll = std::rand();
            int r = roll & 7;
            if (message == 9) {
                spoken = r == 0 ? 0x17 : r == 1 ? 0x18 : r <= 5 ? 0x19 : 9;
            } else {
                spoken = r == 0 ? ((roll & 0x3F) == 0 ? 0 : 0x1A) : r <= 6 ? 0x1B : 0x1A;
            }
        }
        // GOG 1911:134e (not in the listing): a 3 or a 6, in any voice, is 1Fh one time in 64
        if ((spoken == 3 || spoken == 6) && (std::rand() & 0x3F) == 0) {
            spoken = 0x1F;
        }
        said = owner->setMessage(spoken);
        last_message_time = (int) floorf(retarget.clock);
        last_message = message;
        if (message == 6) {
            radio6_time = last_message_time;
        }
    }
    if (message == 9 || message == 0x0A) {
        muted = true;
    }
    return said;
}

void SCAIBrain::friendlyFireCall(SCMissionActors *player) {
    if (player == nullptr || owner == player || owner->is_destroyed || !owner->is_active ||
        owner->team_id != player->team_id || last_attacker != player) {
        return;
    }
    if (this->say(0x0E)) {
        cn_penalty += 3;
        printf("AI %s#%d friendly fire call, confidence %d\n", owner->actor_name.c_str(), owner->actor_id,
               this->confidence());
    }
}

void SCAIBrain::playerConductReaction(SCMissionActors *player, bool team_kill, bool targeted) {
    if (player == nullptr || owner == player || owner->is_destroyed || !owner->is_active ||
        owner->team_id != player->team_id) {
        return;
    }
    if (team_kill) {
        owner->mission->team_kill_pending = true;
        cn_penalty += 8;
        printf("AI %s#%d team kill by the player, confidence %d\n", owner->actor_name.c_str(), owner->actor_id,
               this->confidence());
    }
    // loc_C018: sub_CC7A(0Eh), then one chance in four, then forced
    if (owner->mission->team_kill_pending && this->talkGate(0x0E) && (std::rand() & 3) == 0) {
        this->say(0x0E, true);
        owner->mission->team_kill_pending = false;
    }
    // loc_C054
    if (targeted) {
        cn_penalty += 2;
        last_attacker = player;
        printf("AI %s#%d targeted by the player, confidence %d\n", owner->actor_name.c_str(), owner->actor_id,
               this->confidence());
    }
}

void SCAIBrain::leaderCalls(SCMissionActors *player, bool fired_at_player, bool gun_site_fire) {
    // sub_BD3F: only for an AI whose leader (+145h / +147h) is the player
    if (player == nullptr || owner->is_destroyed || !owner->is_active ||
        (formation.leader != player && this->leaderActor() != player)) {
        return;
    }
    // within 2000 (0x7D000 in 24.8) of the player, or under FOLLOW_ALLY (+11Dh == AAh) holding its slot (+149h == 0)
    Vector3D delta = player->object->position - owner->object->position;
    bool close = delta.Length() < 2000.0f;
    bool in_formation = owner->current_command == OP_SET_OBJ_FOLLOW_ALLY && formation.leader_state == 0;
    if ((close || in_formation) && tail_threat_thought != nullptr && this->say(0x10)) {
        printf("AI %s#%d six call (distance %.0f, formation %d)\n", owner->actor_name.c_str(), owner->actor_id,
               delta.Length(), in_formation ? 1 : 0);
    }
    if (fired_at_player && (close || in_formation) && this->say(0x11)) {
        printf("AI %s#%d incoming missile call (distance %.0f, formation %d)\n", owner->actor_name.c_str(),
               owner->actor_id, delta.Length(), in_formation ? 1 : 0);
    }
    // GOG 1911:05bc (not in the listing): 13h while a gun site fires at the player (DS:165Eh, the latch of 164Ch)
    if (gun_site_fire && (close || in_formation) && std::getenv("SC_LISTING_COMBAT") == nullptr && this->say(0x13)) {
        printf("AI %s#%d gun site call (distance %.0f, formation %d)\n", owner->actor_name.c_str(),
               owner->actor_id, delta.Length(), in_formation ? 1 : 0);
    }
    // loc_BE36: the pending reply is said (forced) once sub_5AB2C(1) finds the voice channel free (always with
    // SPEECH off), then cleared
    if (pending_message != 0xFF) {
        bool voice_busy = SCGameOptions::get(SCGameOptions::SPEECH) && owner->mission->radio_voice_left > 0.0f;
        if (!voice_busy) {
            uint8_t message = (uint8_t) pending_message;
            pending_message = 0xFF;
            if (this->say(message, true)) {
                printf("AI %s#%d pending call %02X\n", owner->actor_name.c_str(), owner->actor_id, message);
            }
        }
    }
}

// sub_BE76 loc_BF8E..loc_BFE9, for an AI whose leader (+145h) is the player: byte_6E4CB (a kill across sides, kill
// handler sub_53A94) with the killer word_722EC the player and byte_6E4D2 (the killing object's class, vtable +34h,
// is 0Dh: the TRCR instance, vtable 31A6h, built by the tracer model 255Ch, i.e. a gun round), then sub_70D & 3 == 0,
// then sub_CB45 with the talk gate (flag 0): message 0Fh
void SCAIBrain::gunKillCall(SCMissionActors *player, bool gun_kill, bool collided) {
    if (player == nullptr || owner->is_destroyed || !owner->is_active || owner->object == nullptr ||
        !owner->object->alive ||
        (formation.leader != player && this->leaderActor() != player)) {
        return;
    }
    // loc_BF9A: byte_6E4D1 set -> sub_CB45(1Ch, flag 0), the gun kill test is skipped
    if (collided) {
        if (this->say(0x1C)) {
            printf("AI %s#%d collision call\n", owner->actor_name.c_str(), owner->actor_id);
        }
        return;
    }
    if (gun_kill && (std::rand() & 3) == 0 && this->say(0x0F)) {
        printf("AI %s#%d gun kill call\n", owner->actor_name.c_str(), owner->actor_id);
    }
}

// each branch: the talk gate (sub_CC7A), then sub_70D & 3 == 0, then byte_6E4BA = 1 and sub_CB45 with flag 0 (the
// gate again)
void SCAIBrain::enemyActivityCall(bool enemy_air, bool enemy_ground) {
    SCMission *mission = owner->mission;
    if (mission == nullptr || owner->is_destroyed || !owner->is_active) {
        return;
    }
    int message = 0;
    if (!mission->enemy_call_done && enemy_air) {
        message = 0x0C;
    } else if (!mission->enemy_call_done && !enemy_air && enemy_ground) {
        message = 0x0B;
    }
    if (message == 0 || !this->talkGate(message) || (std::rand() & 3) != 0) {
        return;
    }
    mission->enemy_call_done = true;
    if (this->say(message)) {
        printf("AI %s#%d enemy activity call %02X\n", owner->actor_name.c_str(), owner->actor_id, message);
    }
}

// seg004 loc_A002 (the pilot's hit handler, vtable +18h), for a hit by something other than the player or the aircraft
// itself (those set byte_6E4BC / 6E4BD and the collision call). Only a pilot of the player's side (+50h == 1) speaks:
//   - shot by a ground object (shooter's object +11h == 2): 13h, gated, only while the player is within the order's
//     radius (+139h, 30000 by default) of this aircraft, else nothing;
//   - otherwise: 07 if the aircraft had already taken system damage (sub_43D0F sums the damage of its system
//     records, before this hit is applied) and the talk gate passes for 07; else 06 if the gate passes for 06. Both
//     are then said forced (flag 1).
void SCAIBrain::hitCall(SCMissionActors *shooter) {
    SCMissionActors *player = owner->mission != nullptr ? owner->mission->player : nullptr;
    if (player == nullptr || owner->team_id != 1 || owner->is_destroyed || owner->plane == nullptr) {
        return;
    }
    // GOG 1521:0ed2 has no ground-shooter branch (any shooter but the player gets 07 / 06 below); 13h is said from the
    // wingman's warning calls instead (1911:05bc)
    if (std::getenv("SC_LISTING_COMBAT") != nullptr && shooter != nullptr && shooter->object != nullptr &&
        shooter->object->entity != nullptr && shooter->object->entity->target_type == 2) {
        Vector3D player_position = player->plane != nullptr ? player->plane->position : player->object->position;
        float distance = (player_position - owner->plane->position).Length();
        if (nav.radius > distance && this->say(0x13)) {
            printf("AI %s#%d ground fire call\n", owner->actor_name.c_str(), owner->actor_id);
        }
        return;
    }
    bool damaged = false;
    auto &maxima = owner->object->entity->sysm;
    for (auto &zone : owner->plane->system_health) {
        auto mz = maxima.find(zone.first);
        if (mz == maxima.end()) {
            continue;
        }
        for (auto &sys : zone.second) {
            auto ms = mz->second.find(sys.first);
            if (ms != mz->second.end() && sys.second < (int) ms->second) {
                damaged = true;
            }
        }
    }
    uint8_t message = 0;
    if (damaged && this->talkGate(7)) {
        message = 7;
    } else if (this->talkGate(6)) {
        message = 6;
    }
    if (message != 0 && this->say(message, true)) {
        printf("AI %s#%d hit call %02X\n", owner->actor_name.c_str(), owner->actor_id, message);
    }
}

void SCAIBrain::killerCall() {
    if (owner->is_destroyed || !owner->is_active) {
        return;
    }
    if (this->say(0x0D)) {
        printf("AI %s#%d kill call\n", owner->actor_name.c_str(), owner->actor_id);
    }
}

bool SCAIBrain::wingmanStatus(SCMissionActors *player, bool &in_formation, bool &state2, bool &silent) {
    if (player == nullptr || owner->is_destroyed || !owner->is_active ||
        (formation.leader != player && this->leaderActor() != player) ||
        owner->current_command != OP_SET_OBJ_FOLLOW_ALLY) {
        return false;
    }
    in_formation = formation.leader_state == 0;
    state2 = formation.leader_state == 2;
    silent = this->muted;
    return true;
}

int SCAIBrain::radioCommand(char cmd, SCMissionActors *sender) {
    SCMissionActors *player = this->playerActor();
    if (sender == nullptr || sender != player) {
        return 0;
    }
    bool following = owner->current_command == OP_SET_OBJ_FOLLOW_ALLY;
    if (!following && owner->current_command != prog_op::OP_NOOP && formation.leader_state != 1 &&
        !objective_locked && cmd != 'd') {
        return 0;
    }
    if (cmd == 'd') {
        return morale;
    }
    bool led = formation.leader == sender || this->leaderActor() == sender;
    if (!led) {
        return 0;
    }
    bool obey = mood.disciplined;
    int LY = this->loyalty();
    switch (cmd) {
    case 'g':
        if (!obey) {
            return 0;
        }
        formation.leader_state = 1;
        objective_locked = true;
        return 1;
    case 'h':
        if (!obey) {
            return 0;
        }
        formation.leader_state = 0;
        objective_locked = false;
        return 1;
    case 'i': {
        if (!obey) {
            return 0;
        }
        SCMissionActors *t = sender->target;
        bool ok = false;
        if (t != nullptr && t->plane != nullptr) {
            ok = !(LY <= 14 && t->team_id == 1);
            if (ok) {
                air_target = t;
                engage_target = t;
                ground_target = nullptr;
            }
        } else if (t != nullptr && t != owner && !t->is_destroyed) {
            ok = LY > 14 || (int8_t) t->team_id == -(int8_t) owner->team_id;
            if (ok) {
                ground_target = t;
                air_target = nullptr;
                engage_target = nullptr;
            }
        }
        if (ok) {
            owner->target = t;
            formation.leader_state = 3;
        }
        objective_locked = ok;
        return ok ? 1 : 0;
    }
    case 'j':
        if (!following && formation.leader_state != 1) {
            return 0;
        }
        if (!(LY > 12 || morale == 4 || morale == 5)) {
            return 0;
        }
        // the original also lowers the pilot's LY by 4 (its own copy, byte arithmetic)
        this->ly_penalty += 4;
        this->leaveFight();   // reply 8, state 2, home + 1000
        return -1;
    case 'k': {
        if (!obey) {
            return 0;
        }
        SCMissionActors *a = owner->mission->player_tail_threat;
        if (a == nullptr) {
            a = sender->attacker;
        }
        if (a != nullptr && !a->is_destroyed) {
            formation.leader_state = 3;
            owner->target = a;
            air_target = a;
            engage_target = a;
            ground_target = nullptr;
            objective_locked = true;
        } else {
            formation.leader_state = 0;
            objective_locked = false;
        }
        return 1;
    }
    case 'l':
        if (!obey) {
            return 0;
        }
        this->say(1, true);
        owner->talkative = false;
        return -1;
    case 'm':
        owner->talkative = true;
        return 1;
    default:   // e, f
        return 0;
    }
}

SCMissionActors *SCAIBrain::leaderActor() {
    if (owner->current_command != OP_SET_OBJ_FOLLOW_ALLY) {
        return nullptr;
    }
    for (auto actor : owner->mission->actors) {
        if (actor->actor_id == owner->current_command_arg) {
            return actor;
        }
    }
    return nullptr;
}

bool SCAIBrain::canHoldOrder() {
    uint16_t loaded = this->loadedWeaponMask();
    if (owner->current_command == OP_SET_OBJ_DESTROY_TARGET) {
        SCMissionActors *target = owner->target;
        if (target == nullptr) {
            return true;
        }
        return (loaded & (target->plane == nullptr ? 0xFC : 0xF03)) != 0;
    }
    if (owner->current_command == OP_SET_OBJ_DEFEND_TARGET) {
        return (loaded & 0xF03) != 0;
    }
    return true;
}

int SCAIBrain::computeMorale() {
    int score = 100;
    bool damaged = false;
    for (auto &system : owner->object->entity->sysm) {
        auto health_system = owner->plane->system_health.find(system.first);
        if (health_system == owner->plane->system_health.end()) {
            continue;
        }
        for (auto &sub_system : system.second) {
            auto health = health_system->second.find(sub_system.first);
            if (health != health_system->second.end() && health->second < sub_system.second) {
                damaged = true;
            }
        }
    }
    if (damaged) {
        score -= 100;
    }
    float capacity = (float) owner->object->entity->jdyn->fuel_capacity;
    if (capacity > 0.0f) {
        score += (int) (51.0f * (float) owner->plane->GetFuel() / capacity) - 50;
    }
    if (!this->canHoldOrder()) {
        score -= 50;
    }
    mood.enemies_active = false;
    float radar_range = (float) owner->mission->intel.range_far;
    for (auto actor : owner->mission->actors) {
        if (actor->plane != nullptr && actor->team_id != owner->team_id && actor->team_id != 0 && actor->is_active &&
            !actor->is_destroyed && (actor->plane->position - owner->plane->position).Length() < radar_range) {
            mood.enemies_active = true;
        }
    }
    // sub_CD4A+17A..1F8: the unit term uses the camp counters (every mission part, aircraft or not, counted since
    // the player entered the current area). With no camp-1 part, or counters where more were destroyed than
    // activated, the morale is not recomputed and the previous value (+0xF5) is kept.
    SCMission *m = owner->mission;
    const bool gog = std::getenv("SC_LISTING_COMBAT") == nullptr;
    if (gog) {
        return this->gogMorale(score);
    }
    if (m->camp_activated[0] == 0 || m->camp_activated[0] < m->camp_destroyed[0] ||
        m->camp_activated[1] < m->camp_destroyed[1]) {
        return morale;
    }
    int own = SCMission::campIndex(owner->team_id);
    mood.enemies_alive = 0;
    mood.own_losses = 0;
    if (own >= 0) {
        mood.enemies_alive = m->camp_activated[1 - own] - m->camp_destroyed[1 - own];
        mood.own_losses = m->camp_destroyed[own];
    }
    if (mood.enemies_alive > 0) {
        score += -8 * mood.enemies_alive - 32 * mood.own_losses;
    }
    if (reaction_level != REACT_NONE) {
        score -= 50;
    }
    int confidence = this->confidence();
    score += confidence < 3 ? 0 : confidence < 6 ? 15 : confidence < 12 ? 30 : confidence < 15 ? 50 : 75;
    if (mood.enemies_alive > 0 && score >= 80) {
        score = 79;
    }
    if (confidence > 9 && score < 25) {
        score = 25;
    }
    if (confidence <= 0) {
        score = 0;
    }
    return score < 25 ? 5 : score < 50 ? 4 : score < 80 ? 3 : 2;
}

// GOG 1911:14d3 from the unit term on (doc/decomp/GOG_AI_BEHAVIOURS.md "Morale"). Differs from the listing's
// sub_CD4A: counters that fail the test only skip the unit term (the listing kept the old morale); the 79 cap and
// the 15 s rule depend on DS:1653, last frame's "an enemy (side FFh) AI pilot thought" flag (1521:0037), with no
// range test; within 15 s of the pilot's last radio call 6 (+F4h) the score is 49 (morale 4).
int SCAIBrain::gogMorale(int score) {
    SCMission *m = owner->mission;
    int own = SCMission::campIndex(owner->team_id);
    mood.enemies_alive = 0;
    mood.own_losses = 0;
    if (m->camp_activated[0] != 0 && m->camp_destroyed[0] <= m->camp_activated[0] &&
        m->camp_destroyed[1] <= m->camp_activated[1] && own >= 0) {
        mood.enemies_alive = m->camp_activated[1 - own] - m->camp_destroyed[1 - own];
        mood.own_losses = m->camp_destroyed[own];
        if (mood.enemies_alive > 0) {
            score += -8 * mood.enemies_alive - 32 * mood.own_losses;
        }
    }
    if (reaction_level != REACT_NONE) {
        score -= 50;
    }
    int confidence = this->confidence();
    score += confidence < 3 ? 0 : confidence < 6 ? 15 : confidence < 12 ? 30 : confidence < 15 ? 50 : 75;
    bool enemy_flying = false;
    for (auto actor : m->actors) {
        if (actor->team_id == 255 && actor->plane != nullptr && actor->brain != nullptr && actor->is_active &&
            !actor->is_destroyed && actor->object != nullptr && actor->object->alive) {
            enemy_flying = true;
            break;
        }
    }
    mood.enemies_active = enemy_flying;
    if (enemy_flying) {
        if ((int) floorf(retarget.clock) - radio6_time < 15) {
            score = 49;
        } else if (score > 79) {
            score = 79;
        }
    }
    if (confidence > 9 && score < 25) {
        score = 25;
    }
    if (confidence < 1) {
        score = 0;
    }
    return score < 25 ? 5 : score < 50 ? 4 : score < 80 ? 3 : 2;
}

void SCAIBrain::leaveFight() {
    this->say(8);  // gated, flag 0 as in the original
    formation.leader_state = 2;
    objective_locked = true;
    mood.destination = mood.home;
    mood.destination.y += 1000.0f;
    // Goal_MoraleReaction_878F (B2) : abandon, ID21 2 s, vitesse voulue (250, 0, 0)
    this->abandonBehavior();
    this->applyNavigation(mood.destination, Vector3D(250.0f, 0.0f, 0.0f), 2.0f);
    printf("AI %s#%d morale=%d leaves the fight\n", owner->actor_name.c_str(), owner->actor_id, morale);
}

bool SCAIBrain::moraleReaction() {
    if (mood.timer > 0.0f) {
        return false;
    }
    mood.timer = 5.0f;
    SCMissionActors *player = this->playerActor();
    bool player_side = player != nullptr && owner->team_id == player->team_id;
    SCMissionActors *leader = this->leaderActor();
    // 0521:0218: the player's wingman is a plane whose leader (+0x132) or escort target (+0x134, set by B5) is the player
    bool leader_is_player = player != nullptr && ((leader != nullptr && leader == player) || owner->escort_of == player);
    bool following = owner->current_command == OP_SET_OBJ_FOLLOW_ALLY;
    if (morale >= 4) {
        if (!player_side) {
            if (mood.fleeing) {
                return false;
            }
            this->say(8);  // gated, flag 0 as in the original
            mood.fleeing = true;
            objective_locked = true;
            mood.destination = mood.home;
            mood.destination.y += 1000.0f;
            // Goal_MoraleReaction_878F (A) : abandon, ID21 2 s, vitesse voulue (250, 100, 0), puis ordre 0xA5
            this->abandonBehavior();
            this->applyNavigation(mood.destination, FLEE_VELOCITY, 2.0f);
            printf("AI %s#%d morale=%d flees\n", owner->actor_name.c_str(), owner->actor_id, morale);
            return true;
        }
        if (leader_is_player && !mood.disciplined && following) {
            if (last_attacker != nullptr && last_attacker == player && !mood.enemies_active) {
                mood.mutiny = true;
                air_target = player;
                formation.leader_state = 1;
                objective_locked = true;
                this->say(0x20);  // gated, flag 0 as in the original
                printf("AI %s#%d morale=%d turns on the player\n", owner->actor_name.c_str(), owner->actor_id, morale);
                this->combatStep(false);
                return true;
            }
            if (formation.leader_state != 2) {
                this->leaveFight();
                return true;
            }
            return false;
        }
        if (leader_is_player && (reaction_level == REACT_ENGAGED || reaction_level == REACT_MISSILE)) {
            this->say(6);  // gated, flag 0 as in the original
        }
        return false;
    }
    if (player_side && leader_is_player && !mood.disciplined && formation.leader_state != 1 && formation.leader_state != 2 && following && mood.enemies_active) {
        this->say(0x12);  // gated, flag 0 as in the original
        formation.leader_state = 1;
        objective_locked = true;
        printf("AI %s#%d morale=%d engages on its own\n", owner->actor_name.c_str(), owner->actor_id, morale);
        return true;
    }
    return false;
}

bool SCAIBrain::combatStep(bool ground_allowed) {
    // AI_BehaviorStateMachine_WeightedOptionSelector_9D05 (1) : esquive de missile
    if (this->reactToMissile()) {
        this->gogCancel();
        this->decide("esquive de missile");
        return true;
    }
    // GOG 1521:0d8a: the maneuver selector replaces the listing's selector and tournament for air targets
    if (std::getenv("SC_LISTING_COMBAT") == nullptr) {
        if (this->gogCombat()) {
            return true;
        }
        air_target = nullptr;
        if (!ground_allowed) {
            this->decide("pas de cible aerienne");
            return false;
        }
        if (ground_target == nullptr && !this->acquireBestThreat(true)) {
            return false;
        }
        if (ground_target != nullptr) {
            air_target = nullptr;
            this->decide("attaque au sol de %s", ground_target->actor_name.c_str());
            this->updateGroundAttack(ground_target);
            return ground_attack_active;
        }
        return false;
    }
    // (2) ciblage
    if (air_target != nullptr) {
        if (air_target->plane != nullptr && air_target->plane->ejected && !this->acquireBestThreat(ground_allowed)) {
            return false;
        }
    } else if (missile_threat != nullptr || (ground_target != nullptr && ground_allowed)) {
        if (retarget.slowWindow() && !this->acquireBestThreat(ground_allowed)) {
            return false;
        }
    } else if (!this->acquireBestThreat(ground_allowed)) {
        this->decide("aucune cible");
        return false;
    }
    // (3) sans cible aerienne : esquive si menace missile, sinon attaque au sol si autorisee, sinon le GOAL suivant prend la main
    if (air_target == nullptr) {
        if (missile_threat != nullptr) {
            bool evaded = this->reactToMissile();
            this->decide(evaded ? "esquive de missile" : "missile retenu, pas d'esquive");
            return evaded;
        }
        if (ground_allowed && ground_target != nullptr) {
            this->decide("attaque au sol de %s", ground_target->actor_name.c_str());
            this->updateGroundAttack(ground_target);
            return ground_attack_active;
        }
        this->decide("pas de cible aerienne");
        return false;
    }
    // la cible aerienne (+0x287) ne remplace pas la cible de mission (+0x137)
    owner->current_target = air_target->actor_id;
    air_target->attacker = owner;
    // (4) AI_BehaviorSelector agit : le comportement en cours est abandonne
    if (reaction_level <= REACT_ENGAGED && this->behaviorSelector()) {
        this->decide("tir et poursuite sur %s", air_target->actor_name.c_str());
        this->abandonBehavior();
        return true;
    }
    // (5) comportement en cours, (6) tournoi
    if (this->behaviorRunning()) {
        this->decide("%s en cours contre %s", this->behaviorLabel().c_str(), air_target->actor_name.c_str());
        this->tickBehavior();
        return true;
    }
    bool won = this->runTournament();
    if (won) {
        this->decide("tournoi : ID %d contre %s (%s)", maneuver.id, air_target->actor_name.c_str(), tournament_scores);
    } else {
        this->decide("tournoi sans gagnant (%s)", tournament_scores);
    }
    return won;
}

void SCAIBrain::abandonNavigation() {
    if (this->isRunning(BEHAVIOR_NAVIGATION)) {
        owner->pilot->disengageAutopilot();
        this->endBehavior(BEHAVIOR_NAVIGATION, false);
    }
}

// MVRS_ID21_ApplyAutopilotNav_11AC4 : bloc de commandes (point, vitesse voulue), minuteur = scalaire du contexte
void SCAIBrain::applyNavigation(Vector3D point, Vector3D velocity, float duration) {
    nav.point = point;
    nav.velocity = velocity;
    nav.timer = duration;
    nav.reached = false;
    owner->pilot->target_waypoint = point;
    if (owner->pilot->autopilotActive()) {
        owner->pilot->setAutopilotTarget(point, velocity);
    }
    this->pushBehavior(BEHAVIOR_NAVIGATION);
    this->tickNavigation();
}

// MVRS_ID21_TickAutopilotNav_11B16
void SCAIBrain::tickNavigation() {
    nav.timer -= tick_dt;
    owner->pilot->target_waypoint = nav.point;
    if (!owner->pilot->autopilotActive()) {
        if (std::fabs(owner->pilot->NosePitch()) < 15.0f) {
            owner->pilot->engageAutopilot(nav.point, nav.velocity);
        } else {
            owner->pilot->SetPitchCommand(0.0f, 5.0f);
        }
    }
    nav.reached = owner->pilot->autopilotReached();
    if (nav.timer < 0.0f || nav.reached) {
        // JDYN+0x68 = 0xFF puis Behavior_PopFinished_75612
        owner->pilot->disengageAutopilot();
        this->endBehavior(BEHAVIOR_NAVIGATION, true);
    }
}

// Behavior_PushRunning_756A4
void SCAIBrain::pushBehavior(BehaviorKind kind) {
    if (behaviors.empty() || behaviors.back() != kind) {
        behaviors.push_back(kind);
    }
}

// Behavior_PopFinished_75612 (fin normale : le precedent reprend) / NotifiableRef_DetachTarget_75661 (abandon : pile videe)
void SCAIBrain::endBehavior(BehaviorKind kind, bool finished) {
    auto it = std::find(behaviors.begin(), behaviors.end(), kind);
    if (it == behaviors.end()) {
        return;
    }
    static const int ids[] = {0, 21, 19, 0x11, 0x12};
    if (kind != BEHAVIOR_MANEUVER) {
        last_finished_behavior = ids[kind];
    }
    if (finished) {
        behaviors.erase(it);
    } else {
        behaviors.clear();
    }
    if (!finished || behaviors.empty()) {
        this->onBehaviorEnded(finished);
    }
}

void SCAIBrain::abandonBehavior() {
    if (behaviors.empty()) {
        return;
    }
    switch (behaviors.back()) {
        case BEHAVIOR_MANEUVER:
            this->endManeuver(false);
        break;
        case BEHAVIOR_NAVIGATION:
            this->abandonNavigation();
        break;
        case BEHAVIOR_GROUND_ATTACK:
            this->resetGroundAttack(false);
        break;
        default:
            this->endBehavior(behaviors.back(), false);
        break;
    }
}

bool SCAIBrain::isRunning(BehaviorKind kind) {
    return std::find(behaviors.begin(), behaviors.end(), kind) != behaviors.end();
}

// entite+0x0D non nul : un comportement est en cours
bool SCAIBrain::behaviorRunning() {
    return !behaviors.empty();
}

// methode +0xC du comportement en cours (sommet de la pile)
void SCAIBrain::tickBehavior() {
    switch (behaviors.back()) {
        case BEHAVIOR_MANEUVER:
            this->tickManeuver();
        break;
        case BEHAVIOR_NAVIGATION:
            this->tickNavigation();
        break;
        case BEHAVIOR_GROUND_ATTACK:
            this->updateGroundAttack(ground.target);
        break;
        case BEHAVIOR_TAKEOFF:
            this->takeoffOrder();
        break;
        case BEHAVIOR_LANDING:
            this->landingOrder(owner->current_command_arg, owner->current_command_arg2);
        break;
    }
}


bool SCAIBrain::navSolutionToPoint() {
    if (this->behaviorRunning()) {
        return false;
    }
    SCPlane *plane = owner->plane;
    Vector3D point = nav.center;
    if (nav.reference != nullptr) {
        point = nav.reference->plane != nullptr ? nav.reference->plane->position : nav.reference->object->position;
    }
    point.y = owner->mission->aiGroundHeight(plane->position) + nav.altitude;
    Vector3D delta = point - plane->position;
    if (nav.radius >= delta.Length()) {
        this->decide("dans le rayon (d %.0f <= %.0f)", delta.Length(), nav.radius);
        return false;
    }
    this->decide("retour vers %s (d %.0f > %.0f)", nav.reference != nullptr ? nav.reference->actor_name.c_str() : "le centre", delta.Length(), nav.radius);
    delta.Normalize();
    this->applyNavigation(point, delta * nav.speed, 2.0f);
    return true;
}

// Goal_WanderRandom (gestionnaire GOAL 3)
void SCAIBrain::wander() {
    if (this->behaviorRunning()) {
        this->decide("errance : %s en cours", this->behaviorLabel().c_str());
        this->tickBehavior();
        return;
    }
    if (!nav.reached && last_finished_behavior == 21) {
        this->decide("errance : reprise du segment de navigation");
        this->applyNavigation(nav.point, nav.velocity, 30.0f);
        return;
    }
    // CRT_Rand % 20000 - 10000 sur les deux axes horizontaux (asm c0 = x, c1 = -z)
    float rx = (float) (std::rand() % 20000 - 10000);
    float ry = (float) (std::rand() % 20000 - 10000);
    Vector3D direction(rx, 0.0f, -ry);
    direction.Normalize();
    SCPlane *plane = owner->plane;
    float climb = owner->mission->aiGroundHeight(plane->position) + nav.altitude - plane->position.y;
    climb = (std::clamp)(climb, -1000.0f, 1000.0f);
    Vector3D point = plane->position + direction * 30000.0f + Vector3D(0.0f, climb, 0.0f);
    this->decide("errance : nouvelle direction (cap %.0f)", direction.Azimuth());
    this->applyNavigation(point, direction * nav.speed, 30.0f);
}

// Goal_IsComplete 0xA8/0xA9 : camp 1 -> word_706A7 - word_706A9, sinon word_706A3 - word_706A5
int SCAIBrain::opposingCampAlive() {
    // the original reads its camp counters (activated minus destroyed since the player entered the area)
    SCMission *m = owner->mission;
    int other = owner->team_id == 1 ? 1 : 0;
    return m->camp_activated[other] - m->camp_destroyed[other];
}

// Goal_ExecuteAction_A8AC, cas 0xA8/0xA9 (loc_A9DB)
bool SCAIBrain::defendExec() {
    if (this->navSolutionToPoint()) {
        return true;
    }
    if (this->combatStep(false)) {
        return true;
    }
    // GOG 17cd:068f: fly to the point (1521:01ae), else the selector (1521:0d8a), else 08f8: no action, the pilot's
    // next GOAL handler runs (the wander for most profiles). The listing wandered here itself.
    if (std::getenv("SC_LISTING_COMBAT") == nullptr) {
        return false;
    }
    this->wander();
    return true;
}

bool SCAIBrain::defendTargetOrder(uint8_t arg) {
    SCMissionActors *defended = nullptr;
    for (auto actor : owner->mission->actors) {
        if (actor->actor_id == arg) {
            defended = actor;
            break;
        }
    }
    // Goal_IsComplete 0xA8 : actif tant que la reference +0x137 existe
    // ... and a defended object without a sim (inactive) ends it too (0x56823)
    if (defended == nullptr || defended->is_destroyed || (defended->plane != nullptr && defended->plane->object->alive == 0) ||
        (defended != this->playerActor() && !defended->is_active)) {
        owner->current_command_executed = true;
        objective_locked = false;
        return false;
    }
    owner->current_command_executed = false;
    owner->current_objective = OP_SET_OBJ_DEFEND_TARGET;
    // Goal_SetObjective_A307 0xA8 : +0x10F = +0x137 = objet defendu
    nav.reference = defended;
    return this->defendExec();
}

bool SCAIBrain::defendAreaOrder(uint8_t arg) {
    // Goal_SetObjective_A307 0xA9 : +0x10F = nul, +0x111 = spot[param1]
    std::vector<SPOT *> &spots = owner->mission->mission->mission_data.spots;
    nav.reference = nullptr;
    nav.center = arg < spots.size() ? spots[arg]->position : Vector3D(0.0f, 0.0f, 0.0f);
    owner->current_objective = OP_SET_OBJ_DEFEND_AREA;
    // Goal_IsComplete 0xA9 : actif seulement si le camp adverse n'a plus d'unite vivante
    if (this->opposingCampAlive() != 0) {
        owner->current_command_executed = true;
        objective_locked = false;
        return false;
    }
    owner->current_command_executed = false;
    return this->defendExec();
}

// Goal_SetObjective_A307 0xAC: +0x111 = +0x11F = spot[param1] (no reference object). Goal_ExecuteAction_A8AC 0xAC:
// a running behaviour goes first; else the combat selector with ground attacks allowed (sub_9D05(1)), whose target
// becomes the order's reference (+0x137 = +0x283); with nothing to fight, the patrol around the centre (sub_8548,
// also the no-order behaviour). Goal_IsComplete 0xAC always answers "in progress".
// The second operand (opcode 9) names a spot whose three values are the patrol block (raw 0x100bb): +0x126 radius =
// c0, +0x12a altitude above ground = c2 (as PROG B1), +0x12e speed = c1 (as PROG B2). 6X: AC(3/6) OP9(19), C3: AC(2)
// OP9(11).
bool SCAIBrain::attackAreaOrder(uint8_t arg, uint8_t params_spot) {
    std::vector<SPOT *> &spots = owner->mission->mission->mission_data.spots;
    nav.reference = nullptr;
    nav.center = arg < spots.size() ? spots[arg]->position : Vector3D(0.0f, 0.0f, 0.0f);
    if (params_spot < spots.size()) {
        // spot position = (c0, c2, -c1) at scale 1
        Vector3D p = spots[params_spot]->position;
        nav.radius = p.x;
        nav.altitude = p.y;
        nav.speed = -p.z;
    }
    if (params_spot < spots.size() && !attack_area_params_logged) {
        attack_area_params_logged = true;
        printf("AC %s#%d: patrol radius %.0f, altitude %.0f, speed %.0f (spot %d)\n", owner->actor_name.c_str(),
               owner->actor_id, nav.radius, nav.altitude, nav.speed, params_spot);
    }
    owner->current_objective = OP_SET_OBJ_ATTACK_AREA;
    owner->current_command_executed = false;
    if (this->behaviorRunning()) {
        this->tickBehavior();
        return true;
    }
    if (this->combatStep(true)) {
        if (engage_target != nullptr) {
            owner->target = engage_target;
        }
        return true;
    }
    // GOG 17cd:06c5: only the selector (1521:0d8a), returning its result, so with nothing to fight the pilot's next
    // GOAL handler runs; the listing's patrol around the centre (sub_8548) is not in GOG's order handler
    if (std::getenv("SC_LISTING_COMBAT") == nullptr) {
        return false;
    }
    if (!this->navSolutionToPoint()) {
        this->wander();
    }
    return true;
}

bool SCAIBrain::flyToWaypointOrder(uint8_t point_spot, uint8_t velocity_spot) {
    // Goal_SetObjective_A307 0xA5 : +0x11F = spot[param1], +0x12B = spot[param2] (absent -> (0, 0, 0))
    std::vector<SPOT *> &spots = owner->mission->mission->mission_data.spots;
    Vector3D point = point_spot < spots.size() ? spots[point_spot]->position : Vector3D(0.0f, 0.0f, 0.0f);
    Vector3D velocity = velocity_spot < spots.size() ? spots[velocity_spot]->position : Vector3D(0.0f, 0.0f, 0.0f);
    owner->current_objective = OP_SET_OBJ_FLY_TO_WP;
    return this->returnToBase(point, velocity);
}

// Goal_IsComplete 0xA4/0xA5 (distance horizontale <= 500 m) puis Goal_ReturnToBase
bool SCAIBrain::returnToBase(Vector3D point, Vector3D velocity) {
    Vector3D delta = point - owner->plane->position;
    delta.y = 0.0f;
    if (delta.Length() <= 500.0f) {
        owner->current_command_executed = true;
        objective_locked = false;
        return false;
    }
    owner->current_command_executed = false;
    if (this->behaviorRunning()) {
        this->tickBehavior();
        return true;
    }
    this->applyNavigation(point, velocity, 2.0f);
    return true;
}

bool SCAIBrain::destroyTargetOrder(uint8_t arg) {
    owner->current_command_executed = false;
    if (owner->is_destroyed || owner->plane == nullptr || owner->plane->object->alive == 0) {
        owner->current_command_executed = true;
        return false;
    }
    // +0x137 est pose par SCMissionActors::setObjective (Goal_SetObjective_A307) ; nul -> Goal_IsComplete 0xA7 : termine
    SCMissionActors *target = owner->target;
    // Goal_IsComplete 0xA7 (0x10415): done when the reference is gone (no sim) or no loaded weapon can attack it
    if (target == nullptr || (target != this->playerActor() && !target->is_active) || !this->canHoldOrder()) {
        owner->current_command_executed = true;
        objective_locked = false;
        return false;
    }
    bool is_new_target = announced_target != target;
    if (is_new_target) {
        announced_target = target;
        target->attacker = owner;
        // no radio call here: STRIKE.EXE says 0Bh / 0Ch only from sub_BE76, once per mission (enemyActivityCall)
    }
    if (target->is_destroyed || (target->plane != nullptr && target->plane->object->alive == 0)) {
        if (owner->current_target != SCMissionActors::NO_TARGET) {
            printf("destroytargetorder l721 : AI %s#%d switching current target from %d to %d\n", owner->actor_name.c_str(), owner->actor_id, owner->current_target, SCMissionActors::NO_TARGET);
            owner->target = nullptr;
        }
        owner->current_target = SCMissionActors::NO_TARGET;
        target->attacker = nullptr;
        owner->target = nullptr;
        // no radio call here: 0Dh comes from the killer itself (sub_BE76 loc_C14E, killerCall)
        owner->current_command_executed = true;
        return false;
    }
    owner->current_objective = OP_SET_OBJ_DESTROY_TARGET;
    // Goal_ExecuteAction_A8AC 0xA7 : un comportement en cours passe avant tout
    if (this->behaviorRunning()) {
        this->decide("%s en cours", this->behaviorLabel().c_str());
        this->tickBehavior();
        return true;
    }
    if (target->plane == nullptr) {
        // Goal_ExecuteAction_A8AC 0xA7 : noeud d'attaque au sol, ou GOAL suivant sans arme sol
        this->updateGroundAttack(target);
        return ground_attack_active;
    }
    // Goal_ExecuteAction_A8AC 0xA7 : renvoie 1 (Goal_IsComplete), quel que soit le resultat du combat
    // GOG 17cd:06c5 (dispatch table 17cd:090a): A7 returns the selector's result (1521:0d8a), so with no target (all
    // behind the 140 deg cutoff below level 2) the next GOAL runs, normally the wander
    bool fought = this->combatStep(false);
    return std::getenv("SC_LISTING_COMBAT") == nullptr ? fought : true;
}

bool SCAIBrain::acquireBestThreat(bool allow_new_target) {
    int air_candidates = 0;
    int ground_candidates = 0;
    int missile_candidates = 0;
    int missile_threshold = 0;
    std::string air_names;
    int best_score = -5000;
    SCMissionActors *best_candidate = nullptr;
    SCSimulatedObject *best_missile = nullptr;
    if (reaction_level == REACT_MISSILE) {
        reaction_level = REACT_NONE;
    }
    if (air_target != nullptr && air_target->is_destroyed) {
        air_target = nullptr;
    }
    if (ground_target != nullptr && ground_target->is_destroyed) {
        ground_target = nullptr;
    }
    uint16_t weapon_mask = this->loadedWeaponMask();
    int weight_a = owner->profile->ai.atrb.AR - owner->profile->ai.atrb.FL + 16;
    int weight_b = owner->profile->ai.atrb.FL - owner->profile->ai.atrb.AR + 16;
    for (auto actor : owner->mission->actors) {
        if (actor == owner || actor->is_destroyed) {
            continue;
        }
        if (!actor->is_active && actor != owner->mission->player) {
            continue;
        }
        if (actor->team_id == owner->team_id) {
            continue;
        }
        if (actor->object == nullptr || actor->object->entity == nullptr) {
            continue;
        }
        Vector3D candidate_position = actor->object->position;
        if (actor->plane != nullptr) {
            candidate_position = actor->plane->position;
        }
        Vector3D delta = candidate_position - owner->plane->position;
        char geometry[192];
        if (actor->object->entity->entity_type == EntityType::jet) {
            air_candidates++;
            // loc_3623 : avion candidat seulement si ma classe >= 6 et son pilote non ejecte
            // GOG 1632:035e: a pilot below level 2 ignores an aircraft more than 140 deg off his nose (flag +161h, which
            // lifts this, is clear in nearly every state and is not modelled)
            bool out_of_view = this->pilotLevel() != 2 && owner->plane->forward.AngleBetween(delta) > 140.0f;
            if (actor->plane != nullptr && this->canTargetAircraft() && !actor->plane->ejected && !out_of_view) {
                ThreatScore score = this->scoreAirCandidate(actor, delta);
                bool accepted = this->skillCheck(owner->profile->ai.atrb.FL, score.aptitude);
                int total = weight_a * score.a + weight_b * score.b;
                if (accepted && total > best_score) {
                    best_score = total;
                    best_candidate = actor;
                    best_missile = nullptr;
                }
                snprintf(geometry, sizeof(geometry), " d=%.0f ahead=%.0f aims=%.0f heading=%.0f A=%d B=%d si=%d score=%d %s", delta.Length(), owner->plane->forward.AngleBetween(delta), actor->plane->forward.AngleBetween(-delta), owner->plane->forward.AngleBetween(actor->plane->forward), score.a, score.b, score.aptitude, total, accepted ? "ok" : "skip");
            } else {
                snprintf(geometry, sizeof(geometry), " d=%.0f ahead=%.0f", delta.Length(), owner->plane->forward.AngleBetween(delta));
            }
            air_names += " " + actor->actor_name + "#" + std::to_string(actor->actor_id) + "(" + std::to_string(actor->team_id) + geometry + ")";
        } else if (allow_new_target && actor->object->entity->target_type == 2 && (weapon_mask & 0x83C) != 0) {
            ground_candidates++;
            ThreatScore score = this->scoreGroundCandidate(actor, delta);
            bool accepted = this->skillCheck(owner->profile->ai.atrb.FL, score.aptitude);
            int total = weight_a * score.a + weight_b * score.b;
            if (accepted && total > best_score) {
                best_score = total;
                best_candidate = actor;
                best_missile = nullptr;
            }
        }
    }
    SCSimulatedObject *missile = owner->weapon_shooted_at_me;
    if (missile != nullptr && missile->alive && missile->target == owner && missile->obj->entity_type == EntityType::missiles && missile->obj->wdat->target_domain == 1) {
        missile_candidates++;
        ThreatScore score = this->scoreMissile(missile);
        missile_threshold = owner->profile->ai.atrb.FL + score.aptitude;
        bool accepted = this->skillCheck(owner->profile->ai.atrb.FL, score.aptitude);
        int total = weight_a * score.a + weight_b * score.b;
        if (accepted) {
            missile_threat = missile;
            if (total > best_score) {
                best_score = total;
                best_candidate = nullptr;
                best_missile = missile;
            }
        }
    }
    if (best_missile != nullptr) {
        missile_threat = best_missile;
        air_target = nullptr;
        ground_target = nullptr;
        reaction_level = REACT_MISSILE;
    } else if (best_candidate != nullptr) {
        if (best_candidate->object->entity->target_type == 2) {
            ground_target = best_candidate;
            air_target = nullptr;
        } else {
            air_target = best_candidate;
            ground_target = nullptr;
        }
    }
    if (debug_ticks % 100 == 0 || air_candidates != last_air_candidates || ground_candidates != last_ground_candidates || missile_candidates != last_missile_candidates) {
        const char *target_name = "none";
        if (air_target != nullptr) {
            target_name = air_target->actor_name.c_str();
        } else if (ground_target != nullptr) {
            target_name = ground_target->actor_name.c_str();
        }
        printf("AI %s#%d(team %d) command=%d current_target=%d candidates: air=%d ground=%d missile=%d target=%s reaction=%d\n  air:%s\n", owner->actor_name.c_str(), owner->actor_id, owner->team_id, (int) owner->current_command, owner->current_target, air_candidates, ground_candidates, missile_candidates, target_name, (int) reaction_level, air_names.c_str());
        last_air_candidates = air_candidates;
        last_ground_candidates = ground_candidates;
        last_missile_candidates = missile_candidates;
    }
    if (best_missile != nullptr) {
        this->decide("ciblage : missile gagnant (%d avions, %d missile)", air_candidates, missile_candidates);
    } else if (best_candidate != nullptr) {
        if (missile_candidates == 0) {
            this->decide("ciblage : %s (%d avions, 0 missile)", best_candidate->actor_name.c_str(), air_candidates);
        } else {
            this->decide("ciblage : %s (%d avions, %d missile, %s, seuil %d)", best_candidate->actor_name.c_str(), air_candidates, missile_candidates,
                         missile_threat != nullptr ? "missile vu non gagnant" : "missile refuse au jet", missile_threshold);
        }
    } else {
        this->decide("ciblage : rien (%d avions, %d missile, seuil %d)", air_candidates, missile_candidates, missile_threshold);
    }
    return best_candidate != nullptr || best_missile != nullptr;
}

bool SCAIBrain::canTargetAircraft() {
    return owner->object->entity->combat_class >= 6;
}

bool SCAIBrain::skillCheck(uint8_t stat, int modifier) {
    int roll = (std::rand() & 15) + 1;
    return roll <= stat + modifier;
}

// GOG 1521:08e3: random(6) three times (rand * 6 / 8000h, 0..5) plus 1, against AA (plane +B7h); true when AA is higher
bool SCAIBrain::aaRoll() {
    int roll = std::rand() % 6 + std::rand() % 6 + std::rand() % 6 + 1;
    return (int) owner->profile->ai.atrb.AA > roll;
}

// GOG plane +B0h (pilot record +96h): set from FL by the ATRB loader (FUN_1bbe_051b) and again after the difficulty
// shift (FUN_1bbe_06cc): FL over 12 gives 2, over 6 gives 1, else 0. MISN-1A: STERN FL 15 -> 2, MiG-21R FL 6 -> 0, as
// read in the original's RAM.
int SCAIBrain::pilotLevel() {
    int flying = owner->profile->ai.atrb.FL;
    return flying > 12 ? 2 : (flying > 6 ? 1 : 0);
}

// GOG's INTL loader (FUN_a000_068f) keeps its built-in tables, as the CD's INTEL.IFF is not VERS 6; read in the
// original's RAM (MISN-1A): DS:4E5E = 1000 / 660 / 400, DS:4E64 = 150 / 175 / 250 by pilot level
float SCAIBrain::levelFloor() {
    static const float floors[3] = {1000.0f, 660.0f, 400.0f};
    return floors[this->pilotLevel()];
}

float SCAIBrain::levelTurnSpeed() {
    static const float speeds[3] = {150.0f, 175.0f, 250.0f};
    return speeds[this->pilotLevel()];
}

// GOG 176FA: may the attack window fire again? By TH (plane +B2h): the gun's thinks per window, or the time a
// missile needs since the last launch (own clock, from 0 at the window's start)
bool SCAIBrain::attackMayFire(bool gun) {
    int th = owner->profile->ai.atrb.TH;
    int band = th < 5 ? 0 : (th < 10 ? 1 : (th < 14 ? 2 : 3));
    static const int gun_frames[4] = {3, 6, 12, 20};
    static const float missile_gap[4] = {30.0f, 12.0f, 4.0f, 2.0f};
    if (gun) {
        return attack.gun_frames < gun_frames[band];
    }
    return retarget.clock - attack.last_missile > missile_gap[band];
}

uint16_t SCAIBrain::loadedWeaponMask() {
    uint16_t mask = 0;
    for (auto weap : owner->plane->weaps_load) {
        if (weap == nullptr || weap->nb_weap <= 0) {
            continue;
        }
        int weapon_id = weap->objct->wdat->weapon_id;
        if (weapon_id >= 1) {
            mask |= (1 << (weapon_id - 1));
        }
    }
    return mask;
}

ThreatScore SCAIBrain::scoreAirCandidate(SCMissionActors *candidate, Vector3D delta) {
    ThreatScore score;
    float distance = delta.Length();
    uint16_t mask = this->loadedWeaponMask();
    bool has_short_missile = (mask & 0x1) != 0;
    bool has_ir_missile = (mask & 0x3) != 0;
    bool has_long_missile = (mask & 0x700) != 0;
    int ahead = (int) owner->plane->forward.AngleBetween(delta);
    int aims = (int) candidate->plane->forward.AngleBetween(-delta);
    int heading = (int) owner->plane->forward.AngleBetween(candidate->plane->forward);

    if (ahead > 135) {
        if (!escort_leader_free) {
            score.aptitude -= 4;
        }
        score.a -= 4;
        score.b += (aims < 45) ? 8 : 2;
    } else if (ahead > 90) {
        if (!escort_leader_free) {
            score.aptitude -= 1;
        }
        score.a -= 2;
        if (aims < 60) {
            score.b += 5;
        }
    } else if (ahead > 30) {
        if (aims < 60) {
            score.b += 4;
        }
        score.aptitude += 2;
        score.a += 2;
    } else {
        if (aims < 60) {
            score.b += 4;
        }
        score.aptitude += 4;
        score.a += 4;
        if (heading < 30) {
            score.a += 4;
        }
    }

    // cible nettement sous moi : dot(D, mon axe haut) < -0,70 (0FFFFFF4Ch)
    Vector3D down_check = delta;
    down_check.Normalize();
    Vector3D own_up(owner->plane->ptw.v[1][0], owner->plane->ptw.v[1][1], owner->plane->ptw.v[1][2]);
    if (down_check.DotProduct(&own_up) < -180.0f / 256.0f && !escort_leader_free) {
        score.aptitude -= 4;
    }
    if (heading > 80 && heading < 100) {
        score.a -= 5;
    } else if (heading > 60 && heading < 120) {
        score.a -= 3;
    }

    RSIntel &intel = owner->mission->intel;
    if (distance > intel.range_far) {
        score.aptitude -= 3;
        score.a -= 5;
    } else if (distance > intel.range_medium && has_long_missile) {
        score.aptitude -= 1;
        score.a += 3;
    } else if (has_ir_missile) {
        if (distance > intel.range_long) {
            score.a -= 2;
            score.aptitude -= 1;
        } else if (distance < intel.range_close) {
            score.a -= 1;
            score.b += 4;
        }
        if (!has_short_missile) {
            if (heading > 150) {
                score.a -= 3;
            } else if (heading > 60) {
                score.a -= 1;
            }
        }
    }

    if (candidate == this->air_target) {
        score.a += 3;
        score.aptitude += 5;
    }
    if (candidate == owner->target) {
        score.a += 2;
        score.aptitude += 4;
    }
    // entite+0x289 : le dernier qui m'a touche
    if (candidate == last_attacker) {
        score.aptitude += 3;
        score.b += 5;
    }
    if (candidate->target == owner) {
        score.aptitude += 2;
        score.b += 1;
    }
    // loc_3CCF : classe du candidat c, la mienne m, reference byte_72038 = 6 (PilotProfile_LoadNUMSCompanionFile_73FB4)
    static const int CLASS_REFERENCE = 6;
    int candidate_class = candidate->object->entity->combat_class;
    int own_class = owner->object->entity->combat_class;
    if (candidate_class <= CLASS_REFERENCE) {
        score.b = 0;
    } else {
        int bonus = candidate_class - 2 <= own_class ? candidate_class - CLASS_REFERENCE : own_class - candidate_class;
        score.a += bonus;
        score.aptitude += bonus;
    }
    if (escort_leader_free) {
        score.aptitude += 4;
    }
    // entite+0x285 : cible designee
    if (candidate == engage_target) {
        score.a += 10;
        score.aptitude += 5;
    }
    return score;
}
// Goal_ExecuteAction_A8AC (gestionnaire GOAL 2)
bool SCAIBrain::executeGoalAction() {
    if (mood.fleeing) {
        this->decide("fuite");
        return this->returnToBase(mood.destination, FLEE_VELOCITY);
    }
    auto name = prog_op_names.find(owner->current_command);
    this->decide("ordre %s %d", name != prog_op_names.end() ? name->second.c_str() : "?", owner->current_command_arg);
    switch (owner->current_command) {
        case OP_SET_OBJ_TAKE_OFF:
            // Goal_IsComplete 0xA1 (sub_A6D3): once the take-off behaviour has ended and the aircraft is in the air
            // the order is over, and Goal_ExecuteAction returns 0 without acting: the next GOAL handler runs, which
            // for the MISN-1A wingman is the wander (Goal_WanderRandom). Its navigation then keeps running under
            // the next order (FOLLOW_ALLY ticks a running behaviour), as in the original's RAM after take-off.
            if (ground_ops.takeoff_done && ground_ops.kind != GROUND_OP_TAKEOFF && !owner->plane->on_ground) {
                owner->current_command_executed = true;
                return false;
            }
            owner->current_command_executed = this->takeoffOrder();
        break;
        case OP_SET_OBJ_LAND:
            owner->current_command_executed = this->landingOrder(owner->current_command_arg, owner->current_command_arg2);
        break;
        case OP_SET_OBJ_FLY_TO_WP:
            return this->flyToWaypointOrder(owner->current_command_arg, owner->current_command_arg2);
        case OP_SET_OBJ_FOLLOW_ALLY:
            return this->followAllyOrder(owner->current_command_arg);
        case OP_SET_OBJ_DESTROY_TARGET:
            return this->destroyTargetOrder(owner->current_command_arg);
        case OP_SET_OBJ_DEFEND_TARGET:
            return this->defendTargetOrder(owner->current_command_arg);
        case OP_SET_OBJ_DEFEND_AREA:
            return this->defendAreaOrder(owner->current_command_arg);
        case OP_SET_OBJ_ATTACK_AREA:
            return this->attackAreaOrder(owner->current_command_arg, owner->current_command_arg2);
        case OP_SET_OBJ_PATROL_POSITION:
            owner->current_command_executed = false;
            if (!this->navSolutionToPoint()) {
                this->wander();
            }
            return true;
        case OP_NOOP:
            // GOG 17cd:05e8: "no order" (+10Ah = FFFFh) is an entry of the order table (17cd:090a). Its completion
            // test (05bc -> 05a0) holds while airborne, and its handler 17cd:066b flies to the station point
            // (1521:01ae) or else wanders (08f8 -> 17cd:0936), and returns "acted". The combat goal behind it is never
            // reached: such a pilot fights only through the engage reaction. MISN-2A's Learjet (no order, goals
            // 2 1 4 3) flies the navigate maneuver (15h) from its spawn to its kill in the original (maneuver_watch.py);
            // the remake's fell through to combat and pursued the player.
            if (std::getenv("SC_LISTING_COMBAT") != nullptr) {
                return false;
            }
            if (!this->navSolutionToPoint()) {
                this->wander();
            }
            return true;
        default:
            return false;
    }
    return true;
}
bool SCAIBrain::tryWanderRandom() {
    // Goal_WanderRandom renvoie toujours 1
    this->wander();
    return true;
}
// AI_TopLevelThink, etape 6 : au sol Goal_ExecuteAction_A8AC, en vol les gestionnaires GOAL du profil (2, 3, 4, 5)
bool SCAIBrain::runGoalSelectors() {
    if (owner->plane->on_ground) {
        this->decide("au sol");
        return this->executeGoalAction();
    }
    for (uint8_t rawSelector : owner->profile->ai.goal) {
        size_t mark = strlen(decision);
        bool acted = false;
        switch ((GoalSelector) rawSelector) {
            case GOAL_EMPTY:
                continue;
            case GOAL_EXECUTE_ACTION:
                this->decide("GOAL %d action", rawSelector);
                acted = this->executeGoalAction();
                break;
            case GOAL_WANDER_RANDOM:
                this->decide("GOAL %d errance", rawSelector);
                acted = this->tryWanderRandom();
                break;
            case GOAL_BEHAVIOR_STATE_MACHINE:
                this->decide("GOAL %d combat", rawSelector);
                acted = this->combatStep(false);
                break;
            case GOAL_ACTIVE_WINGMAN:
                this->decide("GOAL %d moral", rawSelector);
                acted = this->moraleReaction();
                break;
            default:
                continue;
        }
        if (acted) {
            return true;
        }
        // un gestionnaire qui n'agit pas laisse une seule mention, le suivant prend la main
        decision[mark] = '\0';
        this->decide("GOAL %d sans effet", rawSelector);
    }
    return false;
}

ThreatScore SCAIBrain::scoreGroundCandidate(SCMissionActors *candidate, Vector3D delta) {
    ThreatScore score;
    float distance = delta.Length();
    int ahead = (int) owner->plane->forward.AngleBetween(delta);
    RSIntel &intel = owner->mission->intel;
    RSEntity *entity = candidate->object->entity;

    if (candidate == owner->target) {
        score.aptitude += 3;
        score.a += 6;
    }
    if (entity->entity_type == EntityType::swpn && entity->swpn_data != nullptr && entity->swpn_data->weapons_round > 0) {
        float range = (float) entity->swpn_data->effective_range;
        if (range > 0.0f && distance <= range) {
            score.b = (int) (10.0f * (1.0f - distance / range)) + 5;
        }
    }
    if (distance > intel.range_ground) {
        score.aptitude -= 4;
    } else if (ahead < 45) {
        score.aptitude += 5;
        score.a += 6;
    } else if (ahead < 90) {
        score.aptitude += 3;
        score.a += 3;
    }
    if (escort_leader_free) {
        score.aptitude += 4;
    }
    if (candidate == engage_target) {
        score.a += 10;
        score.aptitude += 5;
    }
    return score;
}

ThreatScore SCAIBrain::scoreMissile(SCSimulatedObject *missile) {
    ThreatScore score;
    Vector3D missile_position = {missile->x, missile->y, missile->z};
    Vector3D missile_forward = {missile->vx, missile->vy, missile->vz};
    Vector3D delta = missile_position - owner->plane->position;
    float distance = delta.Length();
    int ahead = (int) owner->plane->forward.AngleBetween(delta);
    int aims = (int) missile_forward.AngleBetween(-delta);
    RSIntel &intel = owner->mission->intel;
    int trigger_happy = owner->profile->ai.atrb.FL;

    if (aims <= 90 && distance < intel.range_far) {
        bool long_range = (missile->obj->wdat->weapon_id >= 1) && ((1 << (missile->obj->wdat->weapon_id - 1)) & 0x700) != 0;
        if (long_range || distance <= intel.range_long) {
            float range = long_range ? (float) intel.range_far : (float) intel.range_long;
            score.b += (int) (16.0f * (1.0f - distance / range)) + 24;
            score.aptitude += (trigger_happy * trigger_happy) / 16 - 8;
            // le tireur est ma cible aerienne ou ma cible au sol
            if (missile->shooter != nullptr && (missile->shooter == air_target || missile->shooter == ground_target)) {
                score.aptitude += 4;
            }
            if (ahead > 135 && !escort_leader_free) {
                score.aptitude -= 4;
            }
            Vector3D down_check = delta;
            down_check.Normalize();
            Vector3D own_up(owner->plane->ptw.v[1][0], owner->plane->ptw.v[1][1], owner->plane->ptw.v[1][2]);
            if (down_check.DotProduct(&own_up) < -180.0f / 256.0f && !escort_leader_free) {
                score.aptitude -= 4;
            }
        }
    }
    if (escort_leader_free) {
        score.aptitude += 4;
    }
    return score;
}

uint16_t SCAIBrain::selectWeaponMask() {
    if (air_target == nullptr || air_target->plane == nullptr) {
        return 0;
    }
    Vector3D delta = air_target->plane->position - owner->plane->position;
    float distance = delta.Length();
    int ahead = (int) owner->plane->forward.AngleBetween(delta);
    int tail_aspect = (int) air_target->plane->forward.AngleBetween(delta);
    bool crossing = tail_aspect > 40 && tail_aspect < 140;
    RSIntel &intel = owner->mission->intel;
    // AI_SelectWeaponMask_9665 : ennemi dans les six heures du joueur -> word_722EA
    if (air_target == this->playerActor() && ahead < 30 && tail_aspect < 30 && distance < (float) intel.range_long) {
        owner->mission->player_tail_seen = owner;
    }
    uint16_t loaded = this->loadedWeaponMask();
    bool has_gun = (loaded & 0x800) != 0;
    bool has_short_missile = false;
    bool has_ir_missile = false;
    bool has_long_missile = false;
    if (intel.status_flag) {
        has_short_missile = (loaded & 0x1) != 0;
        has_ir_missile = (loaded & 0x3) != 0;
        has_long_missile = (loaded & 0x700) != 0;
    }

    if (ahead >= 90) {
        return 0;
    }
    if (distance < intel.range_gun && has_gun) {
        return 0x800;
    }
    if (distance > intel.range_medium && has_long_missile) {
        return 0x700;
    }
    if (has_ir_missile && distance < intel.range_long) {
        return (crossing && has_short_missile) ? 0x1 : 0x3;
    }
    return 0;
}

int SCAIBrain::computeFireSolutionQuality() {
    if (air_target == nullptr || air_target->plane == nullptr) {
        return 0;
    }
    Vector3D delta = air_target->plane->position - owner->plane->position;
    float distance = delta.Length();
    int ahead = (int) owner->plane->forward.AngleBetween(delta);
    int tail_aspect = (int) air_target->plane->forward.AngleBetween(delta);
    bool crossing = tail_aspect > 50 && tail_aspect < 130;
    RSIntel &intel = owner->mission->intel;
    if (ahead >= 90) {
        return 0;
    }
    int quality = 10 - (ahead * 10) / 35;
    if (weapon_mask == 0x800) {
        if (distance >= intel.range_gun) {
            return 0;
        }
        // erreur de visee : caps et elevations monde de D et de W (sub_91DF -> sub_6469 : la ligne de tir predite),
        // ecart de cap non ramene a +/-180
        Vector3D nose = this->gunAim(air_target);
        float d_elevation = delta.Elevation() - nose.Elevation();
        float d_heading = delta.Azimuth() - nose.Azimuth();
        float error = sqrtf(d_heading * d_heading + d_elevation * d_elevation);
        // tolerance = arctan(vitesse de la cible / d), 90 deg si d <= 0
        float tolerance = distance > 0.0f ? radToDegree(atanf(air_target->plane->worldVelocity().Length() / distance)) : 90.0f;
        if (tolerance <= 0.0f) {
            return 0;
        }
        float difference = error - tolerance;
        if (difference < 0.0f) {
            quality = (int) floorf(8.0f - 2.0f * difference / tolerance);
        } else {
            quality = (int) floorf(8.0f - 4.0f * difference / tolerance);
        }
        if (crossing) {
            quality -= 4;
        }
    } else {
        if (crossing) {
            quality -= 4;
        }
        switch (weapon_mask) {
            case 0x1:
            case 0x2:
            case 0x3:
                if (distance >= intel.range_long) {
                    quality -= 10;
                } else if (distance < intel.range_close) {
                    quality -= crossing ? 10 : 3;
                }
                break;
            case 0x100:
            case 0x700:
                if (distance >= intel.range_far) {
                    quality -= 10;
                } else if (distance < intel.range_medium) {
                    quality -= crossing ? 10 : 3;
                }
                break;
            default:
                quality = 0;
                break;
        }
    }
    if (quality > 10) {
        return 10;
    }
    if (quality < 0) {
        return 0;
    }
    return quality;
}

bool SCAIBrain::reactionThreshold(int quality) {
    return 2 * quality >= owner->profile->ai.atrb.AA;
}

RSEntity *SCAIBrain::loadedMissile(uint16_t mask) {
    for (auto weap : owner->plane->weaps_load) {
        if (weap == nullptr || weap->nb_weap <= 0) {
            continue;
        }
        int weapon_id = weap->objct->wdat->weapon_id;
        if (weapon_id >= 1 && (mask & (1 << (weapon_id - 1))) != 0) {
            return weap->objct;
        }
    }
    return nullptr;
}

bool SCAIBrain::testMissileLock(RSEntity *missile) {
    SCMissionActors *locked = owner->plane->seekerSelect(missile, air_target, owner->mission);
    if (locked != air_target && debug_ticks % 25 == 0) {
        Vector3D delta = air_target->plane->position - owner->plane->position;
        Vector3D target_velocity = air_target->plane->worldVelocity();
        float same_direction = owner->plane->worldVelocity().DotProduct(&target_velocity);
        printf("AI %s#%d seeker aspec=%d no lock on %s (seeker holds %s) d=%.0f range=%u angle=%.0f cone=%d signature=%d sees=%d same_direction=%d\n",
               owner->actor_name.c_str(), owner->actor_id, missile->wdat->weapon_aspec, air_target->actor_name.c_str(), locked != nullptr ? locked->actor_name.c_str() : "nothing",
               delta.Length(), missile->wdat->target_range, owner->plane->forward.AngleBetween(delta), missile->wdat->tracking_cone,
               SCPlane::SeekerSignature(missile, air_target, owner->plane->worldVelocity()), owner->plane->seekerSees(missile, air_target) ? 1 : 0, same_direction >= 0.0f ? 1 : 0);
    }
    return locked == air_target;
}

// AI_WeaponRecoveryBusy_9027 : delai apres un tir, t = secondes depuis le dernier tir (horloge +0x175 - +0x109)
bool SCAIBrain::weaponRecoveryBusy() {
    float elapsed = retarget.clock - (float) last_fire_second;
    int flying = owner->profile->ai.atrb.FL;
    if (elapsed < (float) (flying - 13) && last_fired_weapon != 0x800 && last_fired_weapon != 0) {
        // missile encore en vol (categorie 8, lance par moi) ; Pilot_SkillCheck_B1 : un seul tolere
        bool tolerate = this->skillCheck(owner->profile->ai.atrb.TH, 0);
        bool tolerated = false;
        for (auto weapon : owner->weapons_shooted) {
            if (weapon == nullptr || !weapon->alive || weapon->obj->entity_type != EntityType::missiles) {
                continue;
            }
            if (!tolerated && tolerate) {
                tolerated = true;
                continue;
            }
            return true;
        }
        return false;
    }
    if (last_fired_weapon == 0x800) {
        return elapsed < (float) (16 - owner->profile->ai.atrb.TH) / 8.0f;
    }
    if (last_fired_weapon == 0) {
        return elapsed < (float) (16 - flying) / 8.0f + 0.5f;
    }
    return false;
}

// AI_BehaviorSelector : tir puis poursuite pure de la cible aerienne ; vrai = agit (le comportement en cours est abandonne)
bool SCAIBrain::behaviorSelector() {
    if (air_target == nullptr || air_target->plane == nullptr) {
        return false;
    }
    SCPilot *pilot = owner->pilot;
    Vector3D direction = air_target->plane->position - owner->plane->position;
    selector_ran = true;
    pilot->BeginManual();
    bool busy = false;
    bool trigger = false;
    bool snapped = false;
    bool in_cone = false;
    // GOG attack object (1724A): a new 4 s window when the target changes or the last one ran out
    if (attack.target != air_target || attack.timer <= 0.0f) {
        attack = AttackWindow();
        attack.target = air_target;
        attack.timer = 4.0f;
    }
    attack.timer -= tick_dt;
    weapon_mask = this->selectWeaponMask();
    if (weapon_mask != last_weapon_mask) {
        printf("AI %s#%d weapon_mask=0x%X\n", owner->actor_name.c_str(), owner->actor_id, weapon_mask);
        last_weapon_mask = weapon_mask;
    }
    // the aim test runs every think, whatever the weapon (sub_6977 is called before the weapon branches)
    snapped = this->gunSnap(air_target, &in_cone);
    // quality only decides whether the selector keeps the plane (pursuit); GOG's trigger does not use it
    int quality = this->computeFireSolutionQuality();
    fire_solution_quality = quality;
    if (weapon_mask == 0x800) {
        this->selected_mask = 0x800;  // loc_8E48: sub_6F3B selects the gun before the trigger test
        // gun: within the window's budget, held when aimed, during a burst, or when the AA roll fails (unaimed fire)
        if (this->attackMayFire(true) && (in_cone || attack.gun_frames > 0 || !this->aaRoll())) {
            trigger = true;
            attack.gun_frames++;
        }
    } else if (weapon_mask != 0) {
        this->selected_mask = weapon_mask;  // loc_8ECE: sub_6F3B selects the missile station
        // GOG 167c:0d22: a level-2 pilot gets no missile window beyond twice the gun range (2800 ft)
        bool ace_too_far = this->pilotLevel() == 2 && direction.Length() > 2.0f * owner->mission->intel.range_gun;
        if (!ace_too_far && this->attackMayFire(false)) {
            // AI_FireWeaponTrigger : point d'emport compatible engage
            RSEntity *missile = this->loadedMissile(weapon_mask);
            if (missile != nullptr) {
                if (station_tracked == air_target) {
                    trigger = this->testMissileLock(missile);
                    if (trigger) {
                        attack.missiles++;
                        attack.last_missile = retarget.clock;
                    }
                } else {
                    // bit 6 de +0x1B : demande de suivi, pas de tir ce tick
                    station_tracked = air_target;
                    printf("AI %s#%d seeker tracking target=%s weapon_id=%d aspec=%d cone=%d range=%u\n", owner->actor_name.c_str(), owner->actor_id, air_target->actor_name.c_str(), missile->wdat->weapon_id, missile->wdat->weapon_aspec, missile->wdat->tracking_cone, missile->wdat->target_range);
                }
            }
        }
    }
    if (debug_ticks % 25 == 0) {
        RSIntel &intel = owner->mission->intel;
        printf("AI %s#%d selector target=%s d=%.0f ahead=%.0f busy=%d elapsed=%.1f last_fired=0x%X loaded=0x%X missiles_allowed=%d mask=0x%X quality=%d snapped=%d tracked=%s trigger=%d (gun<%.0f long>%.0f short<%.0f)\n",
               owner->actor_name.c_str(), owner->actor_id, air_target->actor_name.c_str(), direction.Length(), owner->plane->forward.AngleBetween(direction),
               busy ? 1 : 0, retarget.clock - (float) last_fire_second, last_fired_weapon, this->loadedWeaponMask(), intel.status_flag ? 1 : 0,
               busy ? 0 : weapon_mask, quality, snapped ? 1 : 0, station_tracked != nullptr ? station_tracked->actor_name.c_str() : "none", trigger ? 1 : 0,
               (float) intel.range_gun, (float) intel.range_medium, (float) intel.range_long);
    }
    if (trigger) {
        last_fired_weapon = weapon_mask;
        last_fire_second = (int) floorf(retarget.clock);
        pilot->Fire(weapon_mask, air_target);
        printf("AI %s#%d fire weapon=0x%X quality=%d aimed=%d window_gun=%d window_missiles=%d\n", owner->actor_name.c_str(),
               owner->actor_id, weapon_mask, quality, in_cone ? 1 : 0, attack.gun_frames, attack.missiles);
    }
    if (!trigger && quality <= 0) {
        return false;
    }
    // sub_8D30 end: sub_6469 then sub_702A(plane, D, W), W = the predicted gun line (the nose without a gun)
    if (!snapped) {
        pilot->CmdGuidance(direction, this->gunAim(air_target));
    }
    return true;
}

void SCAIBrain::resetGroundAttack(bool finished) {
    bool running = ground.target != nullptr;
    if (ground.phase == 3) {
        owner->pilot->disengageAutopilot();
    }
    ground.phase = 0;
    ground.weapon = nullptr;
    ground.released = nullptr;
    ground.target = nullptr;
    ground_attack_active = false;
    // le noeud ID19 lance par le tournoi se termine par endManeuver
    if (running && maneuver.id != 19) {
        this->endBehavior(BEHAVIOR_GROUND_ATTACK, finished);
    }
}

// AIEntity_OnBehaviorEnded_A1DF : methode +0x1C de l'entite, fin (1) ou abandon (0) du comportement en cours
void SCAIBrain::onBehaviorEnded(bool finished) {
    SCPilot *pilot = owner->pilot;
    pilot->CmdGearUp();
    pilot->disengageAutopilot();
    if (finished) {
        this->acquireBestThreat(false);
    }
    if (formation.active && reaction_level != REACT_NONE) {
        this->followAllyExec(this->followLeader());
    }
    // objet +0x59 = 0 : la physique reprend
    pilot->CmdKinematic(false, owner->plane->worldVelocity(), owner->plane->forward, pilot->NosePitch());
}

float SCAIBrain::headingDelta(Vector3D direction) {
    return std::fabs(signed180(owner->plane->forward.Azimuth() - direction.Azimuth()));
}

// methode +0x14 du modele d'arme : BombModel_TestGuidedLockCone_41735 (GBU-15), loc_42F71 (MISS, AGM-65D)
bool SCAIBrain::guidedWeaponLock(RSEntity *weapon, SCMissionActors *target) {
    Vector3D to_target = target->object->position - owner->plane->position;
    float distance = to_target.Length();
    if (weapon->entity_type != EntityType::bomb && weapon->entity_type != EntityType::torp &&
        weapon->entity_type != EntityType::nplm) {
        return distance < (float) weapon->wdat->effective_range;
    }
    if (weapon->bomb_guided == 0) {
        return false;
    }
    float speed = owner->plane->worldVelocity().Length();
    float flight_time = speed != 0.0f ? distance / speed : 0.0f;
    float cone = cosf(degreeToRad(fmodf((float) weapon->bomb_lock_cone_rate * flight_time, 360.0f)));
    to_target.Normalize();
    return to_target.DotProduct(&owner->plane->forward) > cone;
}

RSEntity *SCAIBrain::selectGroundWeapon() {
    static const int order[] = {ID_AGM65D, ID_GBU15, ID_MK20, ID_MK82, ID_DURANDAL, ID_LAU3};
    for (int weapon_id : order) {
        for (auto weap : owner->plane->weaps_load) {
            if (weap != nullptr && weap->nb_weap > 0 && weap->objct->wdat->weapon_id == weapon_id) {
                return weap->objct;
            }
        }
    }
    return nullptr;
}

Vector3D SCAIBrain::predictBombImpact(RSEntity *bomb) {
    GunSimulatedObject *simulated = new GunSimulatedObject();
    Vector3D initial_thrust = owner->plane->getWeaponIntialVector(1.0f);
    simulated->obj = bomb;
    simulated->x = owner->plane->x;
    simulated->y = owner->plane->y;
    simulated->z = owner->plane->z;
    simulated->vx = initial_thrust.x;
    simulated->vy = initial_thrust.y;
    simulated->vz = initial_thrust.z;
    simulated->weight = bomb->weight_in_kg;
    simulated->azimuthf = owner->plane->yaw;
    simulated->elevationf = owner->plane->pitch;
    simulated->target = nullptr;
    simulated->mission = owner->mission;
    Vector3D impact{0.0f, 0.0f, 0.0f};
    Vector3D velocity{0.0f, 0.0f, 0.0f};
    std::tie(impact, velocity) = simulated->ComputeTrajectoryUntilGround(owner->plane->tps);
    delete simulated;
    return impact;
}

void SCAIBrain::updateGroundAttack(SCMissionActors *target) {
    bool is_ground = target != nullptr && target->is_active && !target->is_destroyed && target->object != nullptr && target->object->entity != nullptr && target->object->entity->target_type == 2;
    if (!is_ground || reaction_level == REACT_MISSILE || owner->plane->on_ground) {
        if (!is_ground) {
            this->decide("attaque au sol impossible : cible non sol");
        }
        this->resetGroundAttack(false);
        return;
    }
    if (ground.target != target) {
        this->resetGroundAttack(false);
        // GroundAttack_CanEngage_77000 : une arme sol chargee (id 3 a 8), sinon GOAL suivant
        if (this->selectGroundWeapon() == nullptr) {
            this->decide("attaque au sol impossible : aucune arme sol");
            return;
        }
        ground.target = target;
        ground.lifetime = 2.0f;
        // GroundAttack_Start_7709A ; lance par le tournoi, c'est la manoeuvre 19 qui est empilee
        if (maneuver.id != 19) {
            this->pushBehavior(BEHAVIOR_GROUND_ATTACK);
        }
    }
    Vector3D own_position = owner->plane->position;
    Vector3D own_velocity = owner->plane->worldVelocity();
    float own_speed = own_velocity.Length();
    Vector3D target_position = target->object->position;
    // la cible au sol (+0x283) ne remplace pas la cible de mission (+0x137)
    owner->current_target = target->actor_id;
    owner->pilot->target_waypoint = target_position;
    Vector3D aim_point = target_position;
    aim_point.y += 1000.0f;
    Vector3D away = own_position - aim_point;
    float horizontal_distance = sqrtf(away.x * away.x + away.z * away.z);
    float angle = this->headingDelta(away);
    int previous_phase = ground.phase;
    float heading_error = 0.0f;
    float pitch_error = 0.0f;
    float ground_y = owner->plane->groundlevel;
    float nose_elevation = owner->pilot->NosePitch();

    if (ground.phase != 3) {
        owner->pilot->disengageAutopilot();
    }
    if (ground.phase == 4) {
        if (ground.released == nullptr) {
            for (auto weapon : owner->plane->weaps_object) {
                if ((weapon->obj == ground.weapon || ground.weapon->wdat->weapon_id == ID_LAU3) && std::find(ground.known_objects.begin(), ground.known_objects.end(), weapon) == ground.known_objects.end()) {
                    ground.released = weapon;
                    printf("AI %s#%d bomb released weapon=%d\n", owner->actor_name.c_str(), owner->actor_id, ground.weapon->wdat->weapon_id);
                    break;
                }
            }
            if (ground.released == nullptr && --ground.release_wait <= 0) {
                printf("AI %s#%d bomb release not seen, attack restarts\n", owner->actor_name.c_str(), owner->actor_id);
                this->resetGroundAttack(false);
                return;
            }
        } else if (std::find(owner->plane->weaps_object.begin(), owner->plane->weaps_object.end(), ground.released) == owner->plane->weaps_object.end()) {
            this->resetGroundAttack(true);
            return;
        }
        owner->pilot->SetPitchCommand(5.0f, 5.0f);
        // GOG state 4 (85A9:00B9): 4E89 = 5 (pitch) and 4E85 = the flight block's cruise speed (+A5h), flown by the
        // speed hold 13fc:0740 with its speed brake; TO MISN-B1's A-10s fire a Maverick at once and slow from 244
        // to 114 m/s in 8 s in the original, 40 s to 140 with the listing's notch (no brake)
        if (std::getenv("SC_LISTING_COMBAT") == nullptr) {
            owner->pilot->CmdGogSpeed((float) owner->object->entity->jdyn->ai_speed_cruise);
        } else {
            this->speedThrottle((float) owner->object->entity->jdyn->ai_speed_cruise);
        }
        ground_attack_active = true;
        return;
    }

    bool wings_level = false;
    if (ground.phase <= 1) {
        // sub_77282: the behaviour's 2 s lifetime runs out in the inbound phases; it ends (finished) so the
        // stall / ground / collision reflexes, skipped while a behaviour runs, are checked before it restarts
        ground.lifetime -= tick_dt;
        if (ground.lifetime < 0.0f) {
            this->resetGroundAttack(true);
            return;
        }
    }
    // GOG overlay 3, 85A9:01A1 (states 0 / 1): aligned = the aim point (1000 above the target) within 30 deg of the
    // nose (0297), close = under 2000 horizontal (029e); state 0 flies the whole reversed line until 3000 (02fb..0327),
    // speed 300 beyond 4000 or in state 0, else 100 (032e..0343); no pitch commands. The listing (sub_77282): within
    // 10 deg, 5000 / 8000 / 9000, level extend leg, 0 / -40 deg pitch commands, cruise speed.
    const bool gog_attack = std::getenv("SC_LISTING_COMBAT") == nullptr;
    if (ground.phase <= 1) {
        bool aligned = gog_attack ? 180.0f - angle < 30.0f : angle > 170.0f;
        bool close = horizontal_distance < (gog_attack ? 2000.0f : 5000.0f);
        if (!aligned && close) {
            ground.phase = 0;
        } else if (aligned && close) {
            wings_level = true;
            owner->pilot->BeginManual();
            owner->pilot->CmdThrottle(5);
            if (owner->pilot->CmdRollTo(0.0f, 5.0f)) {
                owner->pilot->CmdThrottle(3);
                ground.phase = 2;
            }
        } else if (horizontal_distance > (gog_attack ? 3000.0f : 8000.0f) || aligned) {
            ground.phase = 1;
        }
    }

    if (ground.phase == 2) {
        Vector3D autopilot_velocity = aim_point - own_position;
        autopilot_velocity.Normalize();
        owner->pilot->engageAutopilot(aim_point, autopilot_velocity * 100.0f);
        ground.autopilot_target = target_position;
        ground.phase3_time = 0.0f;
        ground.phase = 3;
    } else if (ground.phase == 3) {
        if (target_position.x != ground.autopilot_target.x || target_position.y != ground.autopilot_target.y || target_position.z != ground.autopilot_target.z) {
            Vector3D autopilot_velocity = aim_point - own_position;
            autopilot_velocity.Normalize();
            owner->pilot->setAutopilotTarget(aim_point, autopilot_velocity * 100.0f);
            ground.autopilot_target = target_position;
        }
    } else if (!wings_level) {
        Vector3D direction = ground.phase == 0 ? away : -away;
        if (ground.phase == 0 && !gog_attack) {
            direction.y = 0.0f;
        }
        this->computeAttitudeError(direction, heading_error, pitch_error);
        if (gog_attack) {
            owner->pilot->SetGuidanceDirection(direction);
        } else if (angle > 169.0f && horizontal_distance > 9000.0f) {
            owner->pilot->SetPitchCommand(0.0f, 5.0f);
        } else if (ground.phase == 1 && angle > 169.0f && own_position.y - aim_point.y > 2000.0f) {
            owner->pilot->SetPitchCommand(-40.0f, 5.0f);
        } else {
            owner->pilot->SetGuidanceDirection(direction);
        }
    }
    if (!wings_level) {
        float wanted = (float) owner->object->entity->jdyn->ai_speed_cruise;
        if (gog_attack && ground.phase <= 1) {
            wanted = horizontal_distance > 4000.0f || ground.phase == 0 ? 300.0f : 100.0f;
            // 85A9:0343 writes the behaviour's wanted speed 4E85, which the controller's speed hold 13fc:0740 flies
            // as for every GOG manoeuvre, speed brake included (error under -70). The listing's throttle notch
            // (speedThrottle) has no brake: TO MISN-B1's A-10s took 40 s to slow from 244 to 140 m/s, the
            // original's 8 s to 114.
            owner->pilot->CmdGogSpeed(wanted);
        } else {
            this->speedThrottle(wanted);
        }
    }
    ground_attack_active = true;

    if (ground.phase == 3) {
        if (ground.weapon == nullptr) {
            ground.weapon = this->selectGroundWeapon();
        }
        // WeaponStation_FindLoadedCompatible : plus d'arme -> phase 6, fin de l'attaque
        bool loaded = false;
        for (auto weap : owner->plane->weaps_load) {
            if (weap != nullptr && weap->nb_weap > 0 && weap->objct == ground.weapon) {
                loaded = true;
            }
        }
        if (!loaded) {
            this->resetGroundAttack(true);
            return;
        }
        if (ground.weapon->wdat->weapon_id == ID_AGM65D || ground.weapon->wdat->weapon_id == ID_GBU15) {
            if (this->guidedWeaponLock(ground.weapon, target)) {
                ground.known_objects = owner->plane->weaps_object;
                owner->pilot->Fire(1 << (ground.weapon->wdat->weapon_id - 1), target);
                owner->pilot->disengageAutopilot();
                ground.released = nullptr;
                ground.release_wait = 25;
                ground.phase = 4;
                printf("AI %s#%d guided weapon=%d fired d=%.0f\n", owner->actor_name.c_str(), owner->actor_id, ground.weapon->wdat->weapon_id, (target_position - own_position).Length());
            } else if (owner->pilot->autopilotReached()) {
                owner->pilot->disengageAutopilot();
                ground.phase = 0;
            }
            return;
        }
        if (ground.weapon->wdat->weapon_id == ID_LAU3) {
            ground.phase3_time += tick_dt;
            if (ground.phase3_time >= 3.0f) {
                ground.known_objects = owner->plane->weaps_object;
                owner->pilot->Fire(1 << (ground.weapon->wdat->weapon_id - 1), target);
                owner->pilot->disengageAutopilot();
                ground.released = nullptr;
                ground.release_wait = 25;
                ground.phase = 4;
                printf("AI %s#%d rockets fired d=%.0f own_y=%.0f\n", owner->actor_name.c_str(), owner->actor_id, horizontal_distance, own_position.y);
            } else if (owner->pilot->autopilotReached()) {
                owner->pilot->disengageAutopilot();
                ground.phase = 0;
            }
            return;
        }
        Vector3D impact;
        if (ground.weapon->wdat->weapon_id == ID_DURANDAL) {
            // BombModel_PredictImpact_41311, n = 5 : 2500 m devant, direction horizontale de la vitesse
            Vector3D ahead = own_velocity;
            ahead.y = 0.0f;
            ahead.Normalize();
            impact = own_position + ahead * 2500.0f;
        } else if (gog_attack) {
            // GOG 85A9:085b..08f3 -> the bomb model's +18h, loc_41311 (the same code in GOG), mode 3 for Mk-20 / Mk-82.
            // The AI passes h = own height - target height, and loc_41311 takes X = own height - h for any mode
            // but 0, so X is the target's own height above sea level, not the drop height (GOG's quirk: bombs fall
            // short of the predicted point over high ground). Fall time t = (vz + sqrt(vz^2 + 2 g X)) / g, no drag
            // (when the root is imaginary, t = (disc - vz) / g as the code does), less X / ((2000 - own height) x
            // 3 / 256 + 290) (mode 3); the impact is the position plus the horizontal velocity times t.
            const float G = 9.797f;
            float x_height = target_position.y;
            float vz = own_velocity.y;
            float disc = vz * vz + 2.0f * G * x_height;
            float root = disc >= 0.0f ? sqrtf(disc) : -disc;
            float t = (root + vz) / G;
            t -= x_height / ((2000.0f - own_position.y) * 3.0f / 256.0f + 290.0f);
            impact = own_position;
            impact.x += own_velocity.x * t;
            impact.z += own_velocity.z * t;
        } else {
            impact = this->predictBombImpact(ground.weapon);
        }
        float drop_height = own_position.y - target_position.y;
        float descent_speed = -own_velocity.y;
        float ballistic_time = drop_height > 0.0f ? (-descent_speed + sqrtf(descent_speed * descent_speed + 2.0f * 9.8f * drop_height)) / 9.8f : 0.0f;
        float ballistic_range = sqrtf(own_velocity.x * own_velocity.x + own_velocity.z * own_velocity.z) * ballistic_time;
        float miss = sqrtf((impact.x - target_position.x) * (impact.x - target_position.x) + (impact.z - target_position.z) * (impact.z - target_position.z));
        float tolerance = 20.0f + own_speed * tick_dt;
        bool failed_roll = (std::rand() & 0xF) > owner->profile->ai.atrb.AG;
        if (gog_attack) {
            // GOG 85A9:0a2f..0ac7: 20 + (33 v - 3200) dt, the (v - 100) << 5 term a zero-extended 16-bit word (so below
            // 100 the tolerance is huge and the bomb drops at once); +150 when 1 + three random(6) is over AG
            int speed = (int) own_speed;
            int wrapped = (32 * (speed - 100)) & 0xFFFF;
            tolerance = 20.0f + (float) (speed + wrapped) * tick_dt;
            failed_roll = 1 + std::rand() % 6 + std::rand() % 6 + std::rand() % 6 > owner->profile->ai.atrb.AG;
        }
        if (failed_roll) {
            tolerance += 150.0f;
        }
        if (miss <= tolerance) {
            ground.known_objects = owner->plane->weaps_object;
            owner->pilot->Fire(1 << (ground.weapon->wdat->weapon_id - 1), target);
            owner->pilot->disengageAutopilot();
            ground.released = nullptr;
            ground.release_wait = 25;
            ground.phase = 4;
            printf("AI %s#%d bomb release requested weapon=%d miss=%.0f tolerance=%.0f d=%.0f own_y=%.0f speed=%.0f\n", owner->actor_name.c_str(), owner->actor_id, ground.weapon->wdat->weapon_id, miss, tolerance, horizontal_distance, own_position.y, own_speed);
        } else if (owner->pilot->autopilotReached()) {
            owner->pilot->disengageAutopilot();
            ground.phase = 0;
        }
        if (debug_ticks % 25 == 0) {
            printf("AI %s#%d ground attack phase=%d target=%s d=%.0f angle=%.0f miss=%.0f tolerance=%.0f impact=(%.0f,%.0f) impact_y=%.0f target_y=%.0f range=%.0f ballistic_range=%.0f own_y=%.0f speed=%.0f autopilot=%d reached=%d\n", owner->actor_name.c_str(), owner->actor_id, ground.phase, target->actor_name.c_str(), horizontal_distance, angle, miss, tolerance, impact.x, impact.z, impact.y, target_position.y, sqrtf((impact.x - own_position.x) * (impact.x - own_position.x) + (impact.z - own_position.z) * (impact.z - own_position.z)), ballistic_range, own_position.y, own_speed, owner->pilot->autopilotActive() ? 1 : 0, owner->pilot->autopilotReached() ? 1 : 0);
        }
    } else if (debug_ticks % 25 == 0) {
        printf("AI %s#%d ground attack phase=%d target=%s d=%.0f angle=%.0f heading_err=%.1f pitch_err=%.1f own_y=%.0f speed=%.0f\n", owner->actor_name.c_str(), owner->actor_id, ground.phase, target->actor_name.c_str(), horizontal_distance, angle, heading_error, pitch_error, own_position.y, own_speed);
    }
    if (ground.phase != previous_phase) {
        printf("AI %s#%d ground attack phase %d -> %d\n", owner->actor_name.c_str(), owner->actor_id, previous_phase, ground.phase);
    }
}

int SCAIBrain::missileDistanceBand() {
    Vector3D missile_position = {missile_threat->x, missile_threat->y, missile_threat->z};
    float distance = (missile_position - owner->plane->position).Length();
    int weapon_id = missile_threat->obj->wdat->weapon_id;
    int missile_mask = weapon_id >= 1 ? (1 << (weapon_id - 1)) : 0;
    RSIntel &intel = owner->mission->intel;
    if ((missile_mask & 0x700) != 0) {
        if (distance < intel.range_medium) {
            return 1;
        }
        return distance < intel.range_far ? 2 : 3;
    }
    if ((missile_mask & 0x3) != 0) {
        if (distance < intel.range_close) {
            return 1;
        }
        return distance < intel.range_long ? 2 : 3;
    }
    return 0;
}

// AI_MissileEvasionReaction_9A77
bool SCAIBrain::reactToMissile() {
    bool aims_me = missile_threat != nullptr && missile_threat->alive && missile_threat->target == owner;
    if (!aims_me) {
        if (reaction_level == REACT_MISSILE) {
            reaction_level = REACT_NONE;
        }
        missile_threat = nullptr;
        return false;
    }
    if (reaction_level != REACT_MISSILE) {
        return false;
    }
    int band = this->missileDistanceBand();
    if (band == 0) {
        return false;
    }
    // GOG 1521:0b05. "Low" is a height above the ground under three times the pilot level's floor (1521:0bbe); a low
    // pilot evades level. The escape is the missile's direction turned 90 deg in the horizontal plane (1499:011c,
    // keeping its vertical part) and away from the tail, or straight away from it in the far band; speed demand 300.
    Vector3D own_position = owner->plane->position;
    Vector3D missile_position = {missile_threat->x, missile_threat->y, missile_threat->z};
    Vector3D to_missile = missile_position - own_position;
    bool low = this->gogHeight() < 3.0f * this->levelFloor(); // 4E91, the AI's height
    if (band == 1 && !low && this->pilotLevel() == 2) {
        // 1521:0ccd: a level-2 pilot dives from a close missile: pitch demand -45 deg, speed demand 0, throttle cut
        this->missileCountermeasures();
        Vector3D dive = {owner->plane->forward.x, 0.0f, owner->plane->forward.z};
        float horizontal = dive.Length();
        dive = horizontal > 0.0f ? dive * (1.0f / horizontal) : Vector3D{0.0f, 0.0f, 1.0f};
        dive.y = -1.0f;
        owner->pilot->BeginManual();
        owner->pilot->CmdGuidance(dive);
        this->speedThrottle(0.0f);
        if (debug_ticks % 25 == 0) {
            printf("AI %s#%d evade dive missile_d=%.0f\n", owner->actor_name.c_str(), owner->actor_id, to_missile.Length());
        }
        return true;
    }
    Vector3D escape = -to_missile;
    if (band != 3) {
        SCMissionActors *player = this->playerActor();
        if (missile_threat != complained_missile && missile_threat->shooter != nullptr && missile_threat->shooter == player && player->team_id == owner->team_id) {
            this->say(0x0E);
            complained_missile = missile_threat;
        }
        // 1521:0c46: band 1 drops every think, band 2 only when the fast window opens (1521:10d8)
        if (band == 1 || retarget.fastWindow()) {
            this->missileCountermeasures();
        }
        escape = {to_missile.z, to_missile.y, -to_missile.x};
        Vector3D forward_horizontal = {owner->plane->forward.x, 0.0f, owner->plane->forward.z};
        if (escape.DotProduct(&forward_horizontal) < 0.0f) {
            escape.x = -escape.x;
            escape.z = -escape.z;
        }
    }
    if (low) {
        escape.y = 0.0f;
    }
    owner->pilot->BeginManual();
    owner->pilot->CmdGuidance(escape);
    this->speedThrottle(300.0f);
    if (debug_ticks % 25 == 0) {
        printf("AI %s#%d evade band=%d missile_d=%.0f\n", owner->actor_name.c_str(), owner->actor_id, band, (missile_position - own_position).Length());
    }
    return true;
}

void SCAIBrain::missileCountermeasures() {
    bool aims_me = missile_threat != nullptr && missile_threat->alive && missile_threat->target == owner;
    if (!aims_me) {
        if (reaction_level == REACT_MISSILE) {
            reaction_level = REACT_NONE;
        }
        missile_threat = nullptr;
        return;
    }
    // GOG 1521:0a02: under 20 decoys out (DS:3249) and the FL roll 1521:0833; 1521:0922, which the listing's
    // weapon-recovery delay stood in for, always passes. Chaff against a radar missile (mask 700h), else flares.
    int active_decoys = 0;
    for (auto actor : owner->mission->actors) {
        if (actor->plane == nullptr) {
            continue;
        }
        for (auto weapon : actor->plane->weaps_object) {
            if (weapon != nullptr && weapon->alive && dynamic_cast<DumbSimulatedObject *>(weapon) != nullptr) {
                active_decoys++;
            }
        }
    }
    if (active_decoys < 20 && this->skillCheck(owner->profile->ai.atrb.FL, 0)) {
        int weapon_id = missile_threat->obj->wdat->weapon_id;
        int missile_mask = weapon_id >= 1 ? (1 << (weapon_id - 1)) : 0;
        bool chaff = (missile_mask & 0x700) != 0;
        owner->plane->DeployCountermeasure(chaff);
        printf("AI %s#%d decoy %s t=%.2f\n", owner->actor_name.c_str(), owner->actor_id, chaff ? "chaff" : "flare", retarget.clock);
        this->decide(chaff ? "leurre : paillettes" : "leurre : fusees");
    }
}

void SCAIBrain::computeAttitudeError(Vector3D direction, float &heading_error, float &pitch_error) {
    heading_error = -signed1800(SCPilot::YawOf(direction) - owner->plane->yaw) / 10.0f;
    pitch_error = direction.Elevation() - owner->pilot->NosePitch();
}

Vector3D SCAIBrain::runwayAxis(Vector3D direction) {
    const float zero = 1.0f / 256.0f;
    if (fabsf(direction.x) < zero && fabsf(direction.z) >= zero) {
        return Vector3D(0.0f, 0.0f, direction.z > 0.0f ? 1.0f : -1.0f);
    }
    if (fabsf(direction.z) < zero && fabsf(direction.x) >= zero) {
        return Vector3D(direction.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f);
    }
    printf("AI %s#%d runway not axial (%.3f, %.3f), using the nose direction\n", owner->actor_name.c_str(), owner->actor_id, direction.x, direction.z);
    Vector3D horizontal(direction.x, 0.0f, direction.z);
    horizontal.Normalize();
    return horizontal;
}

void SCAIBrain::endGroundOp() {
    owner->pilot->EndGroundOps();
    BehaviorKind kind = ground_ops.kind == GROUND_OP_TAKEOFF ? BEHAVIOR_TAKEOFF : BEHAVIOR_LANDING;
    ground_ops.kind = GROUND_OP_NONE;
    this->endBehavior(kind, true);
}

bool SCAIBrain::takeoffOrder() {
    SCPlane *plane = owner->plane;
    SCPilot *pilot = owner->pilot;
    RSEntity *entity = plane->object->entity;
    if (ground_ops.kind != GROUND_OP_TAKEOFF) {
        if (owner->taken_off || plane->worldVelocity().Length() > 10.0f) {
            owner->taken_off = true;
            return true;
        }
        ground_ops.kind = GROUND_OP_TAKEOFF;
        ground_ops.takeoff_done = false;
        this->pushBehavior(BEHAVIOR_TAKEOFF);
        ground_ops.phase = 0;
        ground_ops.time = 0.0f;
        ground_ops.stick = 0.0f;
        ground_ops.landing_done = false;
        ground_ops.axis = this->runwayAxis(plane->forward);
        pilot->BeginGroundOps();
        printf("AI %s#%d takeoff accel=%d rotate=%d pitch=%d gain=%d\n", owner->actor_name.c_str(), owner->actor_id, entity->takeoff_roll_accel, entity->takeoff_rotate_speed, entity->takeoff_climb_pitch, entity->takeoff_pitch_gain);
    }
    switch (ground_ops.phase) {
        case 0: {
            pilot->CmdGroundControls(0.0f, 10, plane->GetFlaps(), 1, 0);
            ground_ops.time += tick_dt;
            float speed = entity->takeoff_roll_accel * ground_ops.time;
            if (speed > entity->takeoff_rotate_speed) {
                pilot->CmdKinematic(false, ground_ops.axis * speed, ground_ops.axis, 0.0f);
                ground_ops.phase = 1;
            } else {
                pilot->CmdKinematic(true, ground_ops.axis * speed, ground_ops.axis, 0.0f);
            }
            break;
        }
        case 1: {
            if (plane->y - owner->mission->aiGroundHeight(plane->position) > 300.0f) {
                pilot->CmdGroundControls(ground_ops.stick, 5, 1, 1, 0);
                ground_ops.phase = 2;
                break;
            }
            // AI_PitchAttitudeHold_126CC
            float gain = (float) entity->takeoff_pitch_gain;
            float error = (float) entity->takeoff_climb_pitch - pilot->NosePitch();
            ground_ops.stick = floorf((std::clamp)(error * gain / 8.0f, -gain, gain));
            pilot->CmdGroundControls(ground_ops.stick, 10, 1, 1, 0);
            break;
        }
        case 2:
            pilot->CmdGroundControls(ground_ops.stick, 5, 0, 0, 0);
            ground_ops.phase = 3;
            break;
        case 3:
            if (pilot->NosePitch() > 17.0f) {
                ground_ops.stick = -16.0f;
            } else {
                ground_ops.stick = 8.0f;
                ground_ops.phase = 4;
            }
            pilot->CmdGroundControls(ground_ops.stick, 5, 0, 0, 0);
            break;
        default:
            // sub_6AB45 ends the behaviour; the order stays "in progress" for this think (Goal_IsComplete read it
            // before), and the next one finds it complete (executeGoalAction)
            this->endGroundOp();
            owner->taken_off = true;
            ground_ops.takeoff_done = true;
            printf("AI %s#%d takeoff done\n", owner->actor_name.c_str(), owner->actor_id);
            return false;
    }
    return false;
}

bool SCAIBrain::skipLanding(uint8_t approach_spot, uint8_t touchdown_spot) {
    if (ground_ops.landing_done) {
        return true;
    }
    if (ground_ops.kind != GROUND_OP_LANDING) {
        // the behaviour was started by the key (sub_75746) before its first tick here
        this->landingOrder(approach_spot, touchdown_spot);
    }
    ground_ops.phase = 5;
    return this->landingOrder(approach_spot, touchdown_spot);
}

bool SCAIBrain::landingOrder(uint8_t approach_spot, uint8_t touchdown_spot) {
    if (ground_ops.landing_done) {
        return true;
    }
    SCPlane *plane = owner->plane;
    SCPilot *pilot = owner->pilot;
    RSEntity *entity = plane->object->entity;
    std::vector<SPOT *> &spots = owner->mission->mission->mission_data.spots;
    if (ground_ops.kind != GROUND_OP_LANDING) {
        // Player_ResolveAttachPointN_5305A : index hors table -> (0, 0, 0)
        Vector3D approach(0.0f, 0.0f, 0.0f);
        Vector3D touchdown(0.0f, 0.0f, 0.0f);
        if (approach_spot < spots.size()) {
            approach = spots[approach_spot]->position;
        }
        if (touchdown_spot < spots.size()) {
            touchdown = spots[touchdown_spot]->position;
        }
        // LandingBehavior_Start_75746 : l'IA est teleportee au point d'approche
        ground_ops.origin = approach;
        // Landing_Phase1_SetupApproach_75D51
        ground_ops.landing_target = touchdown + Vector3D(0.0f, (float) entity->landing_aim_height, 0.0f);
        Vector3D delta = ground_ops.landing_target - ground_ops.origin;
        ground_ops.axis = this->runwayAxis(delta);
        ground_ops.landing_speed = (float) entity->landing_speed;
        ground_ops.landing_duration = delta.Length() / ground_ops.landing_speed;
        ground_ops.landing_dir = delta;
        ground_ops.landing_dir.Normalize();
        ground_ops.landing_counter = 0;
        ground_ops.landing_pitch = 0.0f;
        ground_ops.landing_leveled = false;
        ground_ops.time = 0.0f;
        ground_ops.kind = GROUND_OP_LANDING;
        this->pushBehavior(BEHAVIOR_LANDING);
        ground_ops.phase = 2;
        pilot->BeginGroundOps();
        pilot->CmdGroundControls(0.0f, plane->GetThrottle() / 10, plane->GetFlaps(), 1, 0);
        pilot->CmdPlaceAt(ground_ops.origin, ground_ops.axis, 0.0f);
        pilot->target_waypoint = ground_ops.landing_target;
        printf("AI %s#%d landing approach=%d touchdown=%d speed=%d aim=%d steps=%d glide %.0f m in %.0f s, from (%.0f %.0f %.0f) to (%.0f %.0f %.0f)\n", owner->actor_name.c_str(), owner->actor_id, approach_spot, touchdown_spot, entity->landing_speed, entity->landing_aim_height, entity->landing_pitch_steps, delta.Length(), ground_ops.landing_duration, approach.x, approach.y, approach.z, touchdown.x, touchdown.y, touchdown.z);
        return false;
    }
    switch (ground_ops.phase) {
        case 2: {
            // Landing_Phase2_Approach_76325
            ground_ops.time += tick_dt;
            ground_ops.landing_counter -= 1;
            if (ground_ops.landing_counter < entity->landing_pitch_steps) {
                ground_ops.landing_counter = entity->landing_pitch_steps;
            } else {
                ground_ops.landing_pitch += 1.0f;
            }
            pilot->CmdKinematic(true, ground_ops.landing_dir * ground_ops.landing_speed, ground_ops.axis, ground_ops.landing_pitch);
            if (ground_ops.time >= ground_ops.landing_duration) {
                ground_ops.time = 0.0f;
                ground_ops.phase = 3;
            }
            break;
        }
        case 3: {
            // Landing_Phase3_TouchdownRoll_765B2
            if (ground_ops.time == 0.0f) {
                pilot->CmdPlaceAt(ground_ops.landing_target, ground_ops.axis, ground_ops.landing_pitch);
            }
            ground_ops.landing_counter += 1;
            if (ground_ops.landing_counter >= entity->landing_pitch_steps / 6) {
                ground_ops.landing_counter = 0;
            } else {
                ground_ops.landing_pitch -= 1.0f;
            }
            ground_ops.time += tick_dt;
            if (ground_ops.landing_counter == 0 && !ground_ops.landing_leveled) {
                ground_ops.landing_pitch = 0.0f;
                ground_ops.landing_leveled = true;
                ground_ops.time = 0.0f;
                ground_ops.phase = 4;
            }
            pilot->CmdKinematic(true, ground_ops.axis * ground_ops.landing_speed, ground_ops.axis, ground_ops.landing_pitch);
            break;
        }
        case 4: {
            // Landing_Phase4_Braking_76C09 : la vitesse baisse par secondes entieres
            ground_ops.time += tick_dt;
            int speed = (int) ground_ops.landing_speed - 2 * (int) ground_ops.time;
            pilot->CmdKinematic(true, ground_ops.axis * (float) speed, ground_ops.axis, 0.0f);
            if (speed <= 0) {
                ground_ops.phase = 5;
            }
            break;
        }
        default: {
            // Landing_Phase5_Stop_76E67
            Vector3D parked(plane->x, plane->groundlevel, plane->z);
            pilot->CmdGroundControls(0.0f, -1, 0, 1, 0);
            pilot->CmdPlaceAt(parked, ground_ops.axis, 0.0f);
            ground_ops.landing_done = true;
            this->endGroundOp();
            printf("AI %s#%d landed\n", owner->actor_name.c_str(), owner->actor_id);
            return true;
        }
    }
    return false;
}

// Goal_SetObjective_A307 : cas 0xAA (etat d'ailier +0x149 = 0) si l'ordre a ete pose, puis queue commune :
// ordre autre que 0xAA et formation tenue -> Goal_FollowAllyExec (sortie de formation)
void SCAIBrain::onObjectiveSet(bool assigned) {
    if (assigned && owner->current_command == OP_SET_OBJ_FOLLOW_ALLY) {
        formation.leader_state = 0;
    }
    if (assigned && owner->current_command == OP_SET_OBJ_PATROL_POSITION) {
        nav.reference = nullptr;
        if (owner->plane != nullptr) {
            nav.center = owner->plane->position;
        }
    }
    if (owner->current_command != OP_SET_OBJ_FOLLOW_ALLY && formation.active) {
        this->followAllyExec(this->followLeader());
    }
}

SCMissionActors *SCAIBrain::followLeader() {
    if (owner->current_command != OP_SET_OBJ_FOLLOW_ALLY) {
        formation.leader = nullptr;
        formation.leader_arg = 0xFF;
        return nullptr;
    }
    if (owner->current_command_arg != formation.leader_arg) {
        formation.leader_arg = owner->current_command_arg;
        formation.leader = this->leaderActor();
    }
    return formation.leader;
}

int SCAIBrain::escortQueryLeader(SCMissionActors *leader, SCMissionActors *&engage) {
    // Escort_QueryLeaderValid : d'apres la reaction en cours du leader
    SCAIBrain *lead = leader->brain;
    int result = 0;
    if (lead->reaction_level == REACT_ENGAGED && lead->air_target != nullptr) {
        engage = lead->air_target;
        result = 3;
    } else if (lead->reaction_level == REACT_MISSILE && lead->missile_threat != nullptr) {
        SCMissionActors *shooter = lead->missile_threat->shooter;
        if (shooter != nullptr && shooter->plane != nullptr) {
            engage = shooter;
            result = 3;
        }
    }
    lead->escort_leader_free = result == 0;
    return result;
}

bool SCAIBrain::followAllyExec(SCMissionActors *leader) {
    // Goal_FollowAllyExec
    bool held_elsewhere = ground_ops.kind != GROUND_OP_NONE || ground_ops.landing_done;
    bool may_hold = formation.active || !held_elsewhere;
    // a leader who ejected or was shot down (falling wreck) is no longer followed: wingmen copied the wreck's
    // nose and flew into the ground with it
    if (leader != nullptr && leader->plane != nullptr &&
        (leader->plane->ejected || leader->is_destroyed || leader->plane->object->alive == 0)) {
        formation.leader = nullptr;
        leader = nullptr;
    }
    bool result = false;
    if (leader != nullptr && leader->plane != nullptr && owner->current_command == OP_SET_OBJ_FOLLOW_ALLY && may_hold &&
        formation.leader_state == 0 && !owner->plane->ejected && !leader->plane->on_ground && reaction_level == REACT_NONE) {
        // A maneuver left running when the formation starts is dropped: live in MISN-1C the original's Stern flies the
        // navigate maneuver (15h) after his take-off, then "none" (pilot+0D = 0) once in formation. The remake kept the
        // wander's 30 s segment on the stack, and after the order changed to DEFEND (the formation's own exit) the
        // selector (1521:0d8a ticks a running maneuver) flew it south, away from the MiGs, for its remaining time.
        if (this->behaviorRunning()) {
            this->abandonBehavior();
        }
        if (leader->brain != nullptr) {
            SCMissionActors *engage = nullptr;
            formation.leader_state = (uint8_t) this->escortQueryLeader(leader, engage);
            if (formation.leader_state == 3) {
                if (engage != owner->target) {
                    printf("AI %s#%d switching engage target from %s#%d to %s#%d\n", owner->actor_name.c_str(), owner->actor_id,
                           owner->target ? owner->target->actor_name.c_str() : "none", owner->target ? owner->target->actor_id : -1,
                           engage->actor_name.c_str(), engage->actor_id);
                }
                owner->target = engage;
                air_target = engage;
                engage_target = engage;
            } else {
                result = this->formationGuidance(leader);
            }
        } else {
            result = this->formationGuidance(leader);
        }
    }
    if (formation.active && !result) {
        if (std::getenv("SC_FORM_LOG") != nullptr) {
            printf("FORM %s#%d leaves formation (leader state %d, may_hold %d, reaction %d, leader on ground %d, "
                   "distance to leader %.0f, own (%.0f %.0f) leader (%.0f %.0f))\n",
                   owner->actor_name.c_str(), owner->actor_id, (int) formation.leader_state, may_hold ? 1 : 0,
                   (int) reaction_level, leader != nullptr && leader->plane != nullptr && leader->plane->on_ground ? 1 : 0,
                   leader != nullptr && leader->plane != nullptr ? (leader->plane->position - owner->plane->position).Length() : -1.0f,
                   owner->plane->position.x, owner->plane->position.z, leader != nullptr && leader->plane != nullptr ? leader->plane->position.x : 0.0f,
                   leader != nullptr && leader->plane != nullptr ? leader->plane->position.z : 0.0f);
        }
        formation.history_ready = false;
        owner->pilot->EndGroundOps();
        owner->pilot->CmdKinematic(false, owner->plane->worldVelocity(), owner->plane->forward, owner->pilot->NosePitch());
    }
    formation.active = result;
    return result;
}

Vector3D SCAIBrain::formationSlot(SCMissionActors *leader) {
    // Goal_FollowAllyFormation : poste = cote * S + avant * N + haut * U dans le repere du leader
    SCPlane *lead = leader->plane;
    Vector3D nose = lead->forward;
    Vector3D slot = owner->follow_slot;
    SCMissionActors *player = this->playerActor();
    bool player_side = player != nullptr && owner->team_id == player->team_id;
    if (owner->profile->radi.spch != 9 && player_side && !mood.enemies_active) {
        slot = Vector3D(300.0f, -200.0f, 50.0f);
    }
    Vector3D side(nose.z, 0.0f, -nose.x);
    side.Normalize();
    Vector3D up = side.CrossProduct(&nose);
    if (up.y < 0.0f) {
        up = up * -1.0f;
    }
    Vector3D rel = owner->plane->position - lead->position;
    float lateral = fabsf(slot.x);
    if (rel.x * side.x + rel.z * side.z < 0.0f) {
        lateral = -lateral;
    }
    // 17cd:108f builds the slot on the leader's frame vectors as they are: after an autopilot jump the player's are
    // short (SCPlane::frame_nose_scale s), the side and nose by s and the up (their cross product) by s^2. Read in
    // the original after MISN-3C's second jump: offset (236, -246, 45), 341 m across = 360.6 x 0.945 and 45 m up =
    // 50 x 0.945^2 (MISN-3C.md).
    const float s = lead->frame_nose_scale;
    Vector3D offset = side * (lateral * s) + nose * (slot.y * s) + up * (slot.z * s * s);
    float leader_height = lead->y - owner->mission->aiGroundHeight(lead->position);
    // GOG 17cd:108f: under 500 ft the slot height becomes the wingman's level floor (DS:4E5E: 1000 / 660 / 400)
    if (leader_height + offset.y < 500.0f) {
        offset.y = this->levelFloor();
    }
    return offset;
}

bool SCAIBrain::formationGuidance(SCMissionActors *leader) {
    // Formation_GuidanceSolution : l'ailier est deplace en cinematique (physique suspendue, objet +0x59)
    SCPlane *plane = owner->plane;
    SCPlane *lead = leader->plane;
    const float dt = tick_dt;
    bool active = formation.active;
    Vector3D lead_nose = lead->forward;
    Vector3D own_nose = plane->forward;
    Vector3D lead_span(lead->ptw.v[0][0], lead->ptw.v[0][1], lead->ptw.v[0][2]);
    Vector3D own_span(plane->ptw.v[0][0], plane->ptw.v[0][1], plane->ptw.v[0][2]);
    float step = lead->worldVelocity().Length() * dt;
    Vector3D offset = this->formationSlot(leader);
    float offset_length = offset.Length();
    Vector3D to_slot = lead->position + offset - plane->position;
    float slot_distance = to_slot.Length();
    Vector3D own_flat(own_nose.x, 0.0f, own_nose.z);
    Vector3D slot_flat(to_slot.x, 0.0f, to_slot.z);
    bool behind = own_flat.AngleBetween(slot_flat) > 160.0f;
    if (slot_distance > 4.0f * offset_length) {
        active = false;
    } else if (!active) {
        Vector3D lead_flat(lead_nose.x, 0.0f, lead_nose.z);
        if ((int) lead_flat.AngleBetween(own_flat) < 15) {
            active = true;
        }
    }
    if (!active) {
        return false;
    }
    owner->pilot->target_waypoint = lead->position + offset;
    if (!formation.active || !formation.history_ready) {
        for (int i = 0; i < 32; i++) {
            formation.nose[i] = own_nose;
            formation.span[i] = own_span;
        }
        formation.index = 0;
        formation.clock = 0.0f;
        formation.history_ready = true;
    }
    if (step < slot_distance) {
        float extra = slot_distance - step;
        float cap = (slot_distance > 3000.0f && behind ? 50.0f : 20.0f) * dt;
        step += (std::min)(extra, cap);
    } else {
        step = slot_distance;
    }
    float lead_stick = fabsf(lead->elevator) * 16.0f;
    owner->pilot->BeginGroundOps();
    owner->pilot->CmdGroundControls(0.0f, lead->GetThrottle() / 10, plane->GetFlaps(), 0, 0);
    float correction = step * (behind ? 76.0f / 256.0f : 25.0f / 256.0f);
    step -= correction;
    while (formation.clock >= 0.125f) {
        // 1911:1cba stores the leader's frame nose as it is: after an autopilot jump the player's is short
        // (SCPlane::frame_nose_scale), and the mean nose x step falls behind the leader by as much
        formation.nose[formation.index] = lead_nose * lead->frame_nose_scale;
        if (lead_stick > 2.0f) {
            formation.span[formation.index] = (formation.span[formation.index] + lead_span) * 0.5f;
        } else {
            Matrix level;
            level.Identity();
            level.rotateM(degreeToRad((-own_nose).Azimuth()), 0, 1, 0);
            formation.span[formation.index] = Vector3D(level.v[0][0], level.v[0][1], level.v[0][2]);
        }
        formation.index = (formation.index + 1) & 31;
        formation.clock -= 0.125f;
    }
    formation.clock += dt;
    Vector3D mean_nose(0.0f, 0.0f, 0.0f);
    Vector3D mean_span(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 32; i++) {
        mean_nose = mean_nose + formation.nose[i];
        mean_span = mean_span + formation.span[i];
    }
    mean_nose = mean_nose * (1.0f / 32.0f);
    mean_span = mean_span * (1.0f / 32.0f);
    Vector3D motion = mean_nose * step;
    Vector3D toward = to_slot - motion;
    // a wingman placed exactly on its slot (scene placement next to a leader that is not moving yet) has nothing to
    // correct; normalising the zero vector gave a NaN velocity that stuck to the aircraft for the rest of the mission
    if (toward.Length() > 1e-3f) {
        toward.Normalize();
        motion = motion + toward * correction;
    }
    // orientation : nez du leader, envergure moyenne
    PlaneKinematicEvent event;
    event.plane = plane;
    event.engaged = true;
    // 1911:214c: velocity = motion x DS:322B, the frame rate clamped to 25 (5b34:07b2), while the frame lasts DS:322F.
    // The simulation ticks 10/256 s and 322B is the original's average frame rate (GameTimer::ORIGINAL_FPS), so the
    // wingman keeps 24.75 x 10/256 = 0.967 of the motion, as the original does on average (MISN-3C.md)
    event.velocity = motion * (std::min)(1.0f / dt, GameTimer::ORIGINAL_FPS);
    if (std::getenv("SC_FORM_LOG") != nullptr) {
        // the numbers scripts/dosbox_x/form_probe.py reads inside GOG's 1911:17f2, per tick
        printf("FORM %s#%d step %.3f slotdist %.1f corr %.3f behind %d |lead vel| %.2f |lead nose| %.4f "
               "|mean nose| %.4f |motion| %.3f new vel %.2f nose_scale %.4f offset (%.0f %.0f %.0f) |offset| %.0f "
               "spch %d enemies_active %d\n",
               owner->actor_name.c_str(), owner->actor_id, step, slot_distance, correction, behind ? 1 : 0,
               lead->worldVelocity().Length(), lead_nose.Length() * lead->frame_nose_scale, mean_nose.Length(),
               motion.Length(), event.velocity.Length(), lead->frame_nose_scale, offset.x, offset.y, offset.z,
               offset_length, (int) owner->profile->radi.spch, mood.enemies_active ? 1 : 0);
        // the wingman and his slot in the leader's horizontal frame (along the nose, across to the right), as
        // scripts/dosbox_x/form_probe.py's output gives them for the original
        Vector3D flat_nose(lead_nose.x, 0.0f, lead_nose.z);
        flat_nose.Normalize();
        Vector3D flat_right(-flat_nose.z, 0.0f, flat_nose.x);
        Vector3D rel = plane->position - lead->position;
        printf("FORMREL %s#%d wing along %.1f across %.1f | slot along %.1f across %.1f | d lead %.1f | mean nose along %.4f across %.4f\n",
               owner->actor_name.c_str(), owner->actor_id, rel.DotProduct(&flat_nose), rel.DotProduct(&flat_right),
               offset.DotProduct(&flat_nose), offset.DotProduct(&flat_right), rel.Length(), mean_nose.DotProduct(&flat_nose),
               mean_nose.DotProduct(&flat_right));
        if (mood.enemies_active) {
            for (auto actor : owner->mission->actors) {
                if (actor->team_id == 255 && actor->plane != nullptr && actor->brain != nullptr && actor->is_active &&
                    !actor->is_destroyed && actor->object != nullptr && actor->object->alive) {
                    printf("FORM   enemy active: %s#%d on_ground %d\n", actor->actor_name.c_str(), actor->actor_id,
                           actor->plane->on_ground ? 1 : 0);
                }
            }
        }
    }
    SCPilot::AttitudeFromAxes(lead_nose, mean_span, event.yaw, event.pitch, event.roll);
    MessageBus::getInstance().publish(std::make_unique<PlaneKinematicEvent>(event));
    return true;
}

void SCAIBrain::followWaypoints(SCMissionActors *leader) {
    // Goal_FollowWaypoints
    if (this->behaviorRunning()) {
        this->tickBehavior();
        return;
    }
    if (leader == nullptr || leader->plane == nullptr) {
        return;
    }
    if (leader->plane->ejected) {
        formation.leader = nullptr;
        return;
    }
    SCPlane *lead = leader->plane;
    if (lead->y - owner->mission->aiGroundHeight(lead->position) > 333.0f) {
        // noeud entite+0xD5 = ID7 (poursuite du leader)
        this->scoreManeuver(7, leader);
        this->applyManeuver(7, leader, REACT_NONE);
        this->tickManeuver();
        return;
    }
    // noeud entite+0xD1 = ID21 : 1000 m au-dessus du leader, vitesse = nez * 200 + vitesse du leader
    Vector3D point = lead->position + Vector3D(0.0f, 1000.0f, 0.0f);
    Vector3D velocity = lead->forward * 200.0f + lead->worldVelocity();
    this->applyNavigation(point, velocity, 2.0f);
}
