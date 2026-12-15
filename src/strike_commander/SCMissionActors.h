#pragma once
#include "precomp.h"

class SCMission;
class SCAIBrain;


class SCMissionActors {
public:
    bool talkative{true};
    int score{0};
    bool kill_credited{false}; // scoreKill already ran for this actor's death
    int plane_down{0};
    int ground_down{0};
    std::string actor_name;
    uint8_t actor_id{0};
    RSProf *profile{nullptr};
    std::vector<PROG> prog;
    std::vector<PROG> on_mission_start;
    std::vector<PROG> on_is_activated;
    std::vector<PROG> on_is_destroyed;
    std::vector<PROG> on_update;
    std::vector<PROG> override_progs;
    std::vector<SCSimulatedObject *> weapons_shooted;
    MISN_PART *object{nullptr};
    MISN_PART creation_part; // PART tel qu'il est au chargement de la mission
    SCPlane *plane{nullptr};
    SCPilot *pilot{nullptr};
    SCAIBrain *brain{nullptr};
    SCMission *mission{nullptr};
    SCMissionActors *target{nullptr};
    SCMissionActors *attacker{nullptr};
    // PROG B5 (STRIKE.EXE 0x568f3, plane +0x134): the actor this one escorts; a plane escorting the player counts as
    // the player's wingman in the morale reaction, like one that follows him
    SCMissionActors *escort_of{nullptr};
    SCMissionActors *last_hit_by{nullptr};
    SCSimulatedObject *weapon_shooted_at_me{nullptr};
    prog_op current_objective;
    bool is_active{false};
    bool is_hidden{true};
    // GOG's part +52h (the part's object) is set: the part was spawned once, by its scene (SCMissionScene::spawnCast)
    // or ACTIVATE_OBJ. Only the part loader (sub_A9DFD) zeroes +52h; deactivation (sub_5242A) and death keep it, and
    // the spawn (sub_51EDC) does nothing for a part that has it, so a spawned part never comes back.
    bool spawned{false};
    bool on_nav_map{false};   // bit 4 de +0x39 (opcodes 0xB6 / 0xB7) : trace sur la carte de navigation
    bool taken_off{false};
    // held on its autopilot line-up during the fly-by (SCStrike::holdAutopilotLineUp): its AI does not think then
    bool autopilot_held{false};
    bool is_destroyed{false};
    bool prog_executed{false};
    bool area_object{false};
    bool pilot_ejected{false};        // the AI pilot bailed out when the aircraft was destroyed          // created from the area's own objects, not a mission PART
    bool camp_counted{false};         // counted in mission->camp_activated
    bool camp_destroy_counted{false}; // counted in mission->camp_destroyed (part bit1 already set)
    int health{0};
    int team_id{0};
    static constexpr int NO_TARGET = -1;
    int current_target{NO_TARGET};
    bool current_command_executed{false};
    prog_op current_command{prog_op::OP_NOOP};
    uint8_t current_command_arg;
    uint8_t current_command_arg2{0xFF};
    Vector3D follow_slot{0.0f, 0.0f, 0.0f};   // poste en formation (cote, avant, haut), entite+0x14A
    bool follow_slot_set{false};
    Vector3D aiming_vector{0.0f, 0.0f, 0.0f};
    // GRND vehicles (STRIKE.EXE object type 2408h, instance vtable 2B56h): driven kinematically by their own tick
    Vector3D ground_velocity{0.0f, 0.0f, 0.0f};
    Vector3D ground_point{0.0f, 0.0f, 0.0f};
    int ai_ticks{0};              // AI steps since the last think (one per drawn frame, see onAIRefresh)
    int ground_ticks{0};          // AI ticks since the last vehicle tick (one per drawn frame, see groundTick)
    bool ground_driving{false};   // order +55h == A5h (FLY_TO_WP) and not yet within 100 m of its point
    bool isGroundVehicle() const;
    bool groundSetObjective(prog_op command, uint8_t arg);
    void groundTick(float dt);
    std::vector<uint8_t> executed_opcodes;
    float wait_timer{0.0f};   // objet de mission +0x3A (opcode WAIT)
    SCSmokeSet *smoke{ nullptr }; // générateur SMKG de l'épave posée à la destruction
    void startSmokeGenerator();
    void updateSmoke(float dt);
    virtual bool deactivate(uint8_t arg);
    virtual bool setMessage(uint8_t arg);
    virtual bool ifTargetInSameArea(uint8_t arg);
    virtual bool respondToRadioMessage(int message_id, SCMission *mission, SCMissionActors *sender=nullptr);
    virtual bool activateTarget(uint8_t arg);
    virtual bool setObjective(prog_op command, uint8_t arg);
    virtual int getDistanceToTarget(uint8_t arg);
    virtual int getDistanceToSpot(uint8_t arg);
    virtual void hasBeenHit(SCSimulatedObject *weapon, SCMissionActors *attacker);
    // kill with credit to `attacker`; `weapon` null for a collision
    void destroyedBy(SCMissionActors *attacker, SCSimulatedObject *weapon);
    // Damage a weapon deals to this actor (STRIKE.EXE): gun rounds WDAT damage x TRCR damage factor, falling from
    // 100% to 50% over the round's life; blast weapons WDAT damage with a linear falloff over the blast radius.
    int weaponDamage(SCSimulatedObject *weapon);
    // Aircraft damage model (STRIKE.EXE sub_9C9A0 / sub_9D910): spreads the damage over the systems of one zone and
    // returns true when the damaged share reaches the aircraft's JINF threshold.
    // part is the EXTE part that was touched (its name is the zone); empty for a target without parts (BIGSPHER:
    // FUSELAGE 50%, LWING 25%, RWING 25%)
    bool damageAircraft(int damage, bool blast, const std::string &part = "");
    // GOG's 23 system slots (names at raw 71030) and its 7 zone names (raw 70FC0)
    static const char *const SYSTEM_SLOTS[23];
    static const char *const SYSTEM_ZONES[7];
    // Rebuild entity->sysm from its SYSM records the way GOG's loader (ovr080 +48h, file A5488) fills the aircraft's
    // 47h-byte system record: once per entity, before system_health is copied from it.
    static void applyGogSystemTable(RSEntity *entity);
    // the EXTE part a weapon touched (collision pass sub_44071 / sub_38DE6, zone pick sub_9C9A0): a missile always
    // gives FUSELAGE (sub_9D910, weapon type 8); a round the first part, in file order, its point touches; blasts and
    // bombs "" (the BIGSPHER split, see hitPart)
    std::string hitPart(SCSimulatedObject *weapon);
    // A destroyed object's EXPL (x = radius, y = damage) is a blast that damages everything around it with a linear
    // falloff, whatever its camp, so destroying one object can set off its neighbours (STRIKE.EXE).
    void explodeBlast(SCMissionActors *attacker);
    SCMissionActors();
    ~SCMissionActors();
private:
    
    AssetManager &Assets = AssetManager::getInstance();
    MessageBus &messageBus = MessageBus::getInstance();
    void onEvent(const EventMessage &event);
    void onGettingHit(const MissionEventActorHit &event);
    void onAIRefresh(const AIRefreshEvent &event);
    void onActorDestroyed(const MissionEventActorDestroyed &event);
    MessageBus::SubscriptionId subscription_id{-1};

protected:
    virtual void onMissionUpdate(const MissionUpdateEvent &event);
};

class SCMissionActorsPlayer : public SCMissionActors {
public:
    bool takeOff(uint8_t arg);
    bool land(uint8_t arg);
    bool flyToWaypoint(uint8_t arg);
    bool flyToArea(uint8_t arg);
    bool setMessage(uint8_t arg) override;
    void hasBeenHit(SCSimulatedObject *weapon, SCMissionActors *attacker) override;
    bool setObjective(prog_op command, uint8_t arg) override;
};

class SCMissionActorsSwpn : public SCMissionActors {
    int frames{0};
    float fire_delay{0.0f};
    SCMissionActors *findTarget();
    void fireMissile();
    void fireGun();
    void updateFire();

protected:
    virtual bool inFiringArc(const Vector3D &to_target);

public:
    void onMissionUpdate(const MissionUpdateEvent &event) override;
};

class SCMissionActorsStrikeBase : public SCMissionActors {
public:
    bool setMessage(uint8_t arg) override;
};