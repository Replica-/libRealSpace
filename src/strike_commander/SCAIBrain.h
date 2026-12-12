#pragma once
#include "precomp.h"

class SCMissionActors;
class SCSimulatedObject;

enum ReactionLevel : uint8_t {
    REACT_NONE = 0,
    REACT_ENGAGED = 1,
    REACT_MISSILE = 2,
    REACT_COLLISION = 3,
    REACT_GROUND_AVOID = 4,
    REACT_STALL_RECOVERY = 5
};

struct CombatContext {
    SCMissionActors *target{nullptr};
    bool aircraft{true};
    float my_speed{0.0f};
    float cruise{0.0f};
    float min_speed{0.0f};
    float ias{0.0f};
    Vector3D D{0.0f, 0.0f, 0.0f};
    Vector3D future_rel{0.0f, 0.0f, 0.0f};
    float dist{0.0f};
    float nose_angle{0.0f};
    float future_angle{0.0f};
    float target_vel_angle{0.0f};
    float aspect{0.0f};
    float target_speed{0.0f};
    float side{0.0f};
    bool behind{false};
    bool head_on{false};
};

struct ThreatScore {
    int a{0};
    int b{0};
    int aptitude{0};
};

// entite+0x174..0x179 : horloge de ciblage, masque M selon FL, fenetres lente et rapide
struct RetargetClock {
    float clock{0.0f};
    uint8_t mask{3};
    bool slow_fired{false};
    bool fast_fired{false};
    // AIEntity_MasterTick_5ACC : avance, fenetres rearmees a leur fermeture
    void advance(float dt) {
        clock += dt;
        int t = (int) floorf(clock);
        if (slow_fired && (t & mask) != 0) {
            slow_fired = false;
        }
        if (fast_fired && (t & (mask >> 1)) != 0) {
            fast_fired = false;
        }
    }
    // AI_RetargetWindowSlow_A288
    bool slowWindow() {
        if (slow_fired || ((int) floorf(clock) & mask) != 0) {
            return false;
        }
        slow_fired = true;
        return true;
    }
    // AI_RetargetWindowFast_A2BD
    bool fastWindow() {
        if (fast_fired || ((int) floorf(clock) & (mask >> 1)) != 0) {
            return false;
        }
        fast_fired = true;
        return true;
    }
};

struct ManeuverState {
    int id{0};
    SCMissionActors *target{nullptr};
    uint8_t level{0};
    float timer{0.0f};
    int phase{0};
    int phase_hint{0};
    int segments{0};
    int side{0};
    uint8_t bits{0};
    Vector3D point{0.0f, 0.0f, 0.0f};
    Vector3D segment{0.0f, 0.0f, 0.0f};
    float segment_timer{0.0f};
    float start_heading{0.0f};
    int uses[32]{};
    bool jink_flip{false};
    float pursuit_aspect{0.0f};     // word_72097, angle (D, vitesse de la cible) memorise par ID7
    const char *end_reason{""};     // raison de la derniere fin de manoeuvre (banc de DebugStrike)
};

// entite+0x10F/+0x111/+0x139/+0x13D/+0x141 et bloc de commandes du noeud ID21
struct NavigationState {
    SCMissionActors *reference{nullptr};
    Vector3D center{0.0f, 1000.0f, 0.0f};
    float radius{30000.0f};
    float altitude{2000.0f};
    float speed{250.0f};
    Vector3D point{0.0f, 0.0f, 0.0f};
    Vector3D velocity{0.0f, 0.0f, 0.0f};
    float timer{0.0f};
    bool reached{false};
};

// noeud ID19 (GroundAttack_*)
struct GroundAttackState {
    SCMissionActors *target{nullptr};
    int phase{0};
    RSEntity *weapon{nullptr};
    SCSimulatedObject *released{nullptr};
    Vector3D autopilot_target{0.0f, 0.0f, 0.0f};
    std::vector<SCSimulatedObject *> known_objects;
    int release_wait{0};
    float phase3_time{0.0f};
    // behaviour object +0x0D: 2.0 s at the start (sub_7709A), counted down in phases 0-1 (sub_77282); at 0 the
    // behaviour ends and the reflexes get a tick before the goal starts the attack again
    float lifetime{0.0f};
};

enum GroundOp { GROUND_OP_NONE, GROUND_OP_TAKEOFF, GROUND_OP_LANDING };

// decollage (TOFF) et atterrissage (LAND)
struct GroundOpsState {
    GroundOp kind{GROUND_OP_NONE};
    int phase{0};
    float time{0.0f};
    float stick{0.0f};
    Vector3D axis{0.0f, 0.0f, 1.0f};
    Vector3D origin{0.0f, 0.0f, 0.0f};
    Vector3D landing_target{0.0f, 0.0f, 0.0f};
    Vector3D landing_dir{0.0f, 0.0f, 0.0f};
    float landing_speed{0.0f};
    float landing_duration{0.0f};
    float landing_pitch{0.0f};
    int landing_counter{0};
    bool landing_leveled{false};
    bool landing_done{false};
    // the take-off behaviour ran to its end (the original keeps it in +15h): Goal_IsComplete 0xA1 then answers 0
    bool takeoff_done{false};
};

// FOLLOW_ALLY : leader, etat de l'ailier +0x149, historique du leader
struct FormationState {
    SCMissionActors *leader{nullptr};
    uint8_t leader_arg{0xFF};
    uint8_t leader_state{0};
    // GOG pilot +14Dh (the air-engaged sub-state of 1911:090e) and +14Fh (the clock when the engagement began)
    int engage_step{0};
    float engage_time{0.0f};
    uint8_t previous_state{0};
    bool active{false};
    bool history_ready{false};
    Vector3D nose[32];
    Vector3D span[32];
    int index{0};
    float clock{0.0f};
};

// moral, discipline, fuite
struct MoodState {
    bool disciplined{true};
    float discipline_timer{0.0f};
    float timer{0.0f};
    bool mutiny{false};
    bool fleeing{false};
    Vector3D destination{0.0f, 0.0f, 0.0f};
    Vector3D home{0.0f, 0.0f, 0.0f};
    bool home_set{false};
    int enemies_alive{0};
    int own_losses{0};
    bool enemies_active{false};
};

class SCAIBrain {
    friend class DebugStrike;
    friend class SCPilot;
public:
    static constexpr float TICK_DURATION = 10.0f / 256.0f;  // one simulation tick, GameTimer::SIM_DT
    // the time this think stands for: STRIKE.EXE thinks once per drawn frame (at most 25 a second) and its timers
    // add the frame time (dword_70458), which time compression or a time burst stretches by 2, 4 or 6
    float tick_dt{TICK_DURATION};
    SCAIBrain(SCMissionActors *owner);
    virtual ~SCAIBrain() = default;
    void tick();
    void updateTimers();
    virtual void topLevelThink();
    virtual bool runGoalSelectors();

    SCMissionActors *air_target{nullptr};
    SCMissionActors *ground_target{nullptr};
    SCSimulatedObject *missile_threat{nullptr};
    uint16_t weapon_mask{0};
    bool ground_attack_active{false};
    uint8_t reaction_level{REACT_NONE};
    bool just_hit{false};
    SCMissionActors *last_attacker{nullptr};
    bool objective_locked{false};
    int morale{2};
    // the original lowers the actor's own copy of LY (+0xb5) by 4 each time it accepts "go home"; the engine's
    // profile can be shared between actors, so the change is kept here
    int ly_penalty{0};
    int loyalty() const;
    int fire_solution_quality{0};

    virtual bool acquireBestThreat(bool allow_new_target);
    void onObjectiveSet(bool assigned);
    char decision[480]{};           // chemin de decision du dernier tick (trace de DebugStrike)
    char tournament_scores[160]{};  // dernier tournoi : identifiant:note des candidats retenus
    void decide(const char *format, ...);
    std::string behaviorLabel();
    // result of the discipline test (LY + morale adjustment > 7), used by the radio commands
    bool isDisciplined() const { return mood.disciplined; }
    // the AI clock (+175h) and the formation state (+149h), for the debug scripts
    float aiClock() const { return retarget.clock; }
    int leaderState() const { return formation.leader_state; }
    // PROG B1 / B2 (STRIKE.EXE 0x56868 / 0x56974): patrol altitude above ground (+0x12a) and speed (+0x12e)
    void setPatrolAltitude(float altitude) { nav.altitude = altitude; }
    void setPatrolSpeed(float speed) { nav.speed = speed; }
    // Wingman radio command (STRIKE.EXE 0911:0cfd): returns the reply message to send, or -1 when the command already
    // sent its own reply
    int radioCommand(char cmd, SCMissionActors *sender);
    // sub_BD3F, every update of an AI led by the player: within 2000 or holding formation, "Watch your six!" (10h)
    // while an enemy is on the player's tail (word_722EE) and "Incoming missile!" (11h) on byte_6E4CC (a store other
    // than the gun fired at the player this frame); then the pending reply (+15Bh), once the voice channel is free
    void leaderCalls(SCMissionActors *player, bool fired_at_player, bool gun_site_fire = false);
    // +15Bh: a message said later by sub_BD3F (sub_B953 sets 12h after its forced 10h), FFh for none
    int pending_message{0xFF};
    // sub_BE76 loc_BFA9: the player killed an enemy with the gun; his wingman, one time in four, "Damn, that was
    // impressive!" (0Fh)
    // byte_6E4D1 first (the player's aircraft itself struck something this frame: a collision): "How you doing
    // partner?" (1Ch), and then no 0Fh
    void gunKillCall(SCMissionActors *player, bool gun_kill, bool collided);
    // sub_BE76 loc_BEFB / loc_BF40, for a friendly AI: once per mission (byte_6E4BA), "Bandits inbound" (0Ch) when an
    // enemy aircraft is up (byte_6E4CD), else "Target ahead" (0Bh) when an enemy ground weapon is searching
    // (byte_6E4CE)
    void enemyActivityCall(bool enemy_air, bool enemy_ground);
    // sub_BE76 loc_C14E, any AI: its aircraft made this frame's kill across sides (byte_6E4CB, word_722EC): 0Dh
    void killerCall();
    // seg004 loc_A002, hit by a weapon not the player's: 13h (ground fire, player within the radius), else 07 / 06
    void hitCall(SCMissionActors *shooter);
    // sub_BE76 loc_C0E4..loc_C14E: an AI led by the player (+145h) under FOLLOW_ALLY (+11Dh == AAh) publishes
    // byte_6E4D4 = slot held (+149h == 0), byte_6E4D5 = +149h == 2 and byte_6E4D6 = muted (+28Bh bit 4), read by
    // the comm menu. Returns false (bytes left as they are) for any other AI.
    bool wingmanStatus(SCMissionActors *player, bool &in_formation, bool &state2, bool &silent);
    // sub_BE76, event byte_6E4C9 (the player's weapon hit a friendly this frame): the friendly whose last attacker
    // (+289h) is the player says "What th...!" (message 0Eh) and loses 3 confidence (+0B3h)
    void friendlyFireCall(SCMissionActors *player);
    // sub_BE76, the rest of the player's-side section: a team kill by the player (byte_6E4CA) costs every friendly 8
    // confidence and leaves a "What th...!" pending (byte_6E4BB); the trigger pulled (byte_6E4D8) with a store other
    // than the gun on this friendly as the player's target costs 2 confidence and makes the player its attacker
    void playerConductReaction(SCMissionActors *player, bool team_kill, bool targeted);
    // sub_CB45: say a message, through the talk gate sub_CC7A unless forced; records the message (+15Ah) and the
    // time (+156h); after message 9 or 0Ah the pilot never talks again (+28Bh bit 4)
    bool say(uint8_t message, bool forced = false);
    bool talkGate(uint8_t message);
    int last_message{-1};
    // +156h, set to -100 at the pilot's reset (loc_BB4D area, raw 0x5FA4B): the first gated call needs no wait
    int last_message_time{-100};
    // the player's tail threat as this brain's last think saw it: the leader calls (sub_BD3F) read this one, see
    // SCAIBrain::tick
    SCMissionActors *tail_threat_thought{nullptr};
    // GOG pilot +F4h: the time of the last radio call 6 that passed the gate (1911:129a, 13ba-13c8; -100 at the
    // pilot's reset, ovr000 a000:0dfa). GOG's morale (1911:14d3) is 49 for 15 s after it while an enemy flies.
    int radio6_time{-100};
    int gogMorale(int score);
    bool gogEngageReaction();
    void gogWingmanEngaged(SCMissionActors *leader);
    bool muted{false};
    // confidence (CN, +0B3h) lowered in this actor's own copy (the profile can be shared)
    int cn_penalty{0};
    int confidence() const;
    // the player's automatic landing runs the same landing behaviour (LandingBehavior_Start_75746 / tick 75C18)
    bool runLanding(uint8_t approach_spot, uint8_t touchdown_spot) { return this->landingOrder(approach_spot, touchdown_spot); }
    // LandingBehavior tick sub_75C18, player only: with Esc pressed (byte_722D1, this frame's scancode, == 1) it runs
    // the stop phase Landing_Phase5_Stop_76E67 at once (the aircraft is set on the ground where it is, controls
    // cleared, byte_706AF = 1) and ends the behaviour (sub_6AB45)
    bool skipLanding(uint8_t approach_spot, uint8_t touchdown_spot);

protected:
    SCMissionActors *owner{nullptr};
    RetargetClock retarget;
    ManeuverState maneuver;
    NavigationState nav;
    GroundAttackState ground;
    GroundOpsState ground_ops;
    FormationState formation;
    MoodState mood;
    int last_air_candidates{-1};
    int last_ground_candidates{-1};
    int last_missile_candidates{-1};
    int debug_ticks{0};
    int last_weapon_mask{-1};
    int burst_remaining{0};                      // entite+0x280
    uint16_t last_fired_weapon{0};               // entite+0x10D
    int last_fire_second{-100};                  // entite+0x109, -100 at the pilot's reset like +156h
    SCMissionActors *station_tracked{nullptr};   // point d'emport engage +0x0D : objet suivi
    bool station_request{false};                 // GOG controls +21h: the AI asks the station for the next lock
    void stationTick();
    bool selector_ran{false};                    // bit 2 de +0x28B
    bool escort_leader_free{false};              // bit 1 de +0x28B : pose par l'ailier, leader non engage
    SCMissionActors *engage_target{nullptr};     // entite+0x285
    SCMissionActors *announced_target{nullptr};
    // GOG STRIKE.EXE attack object (method at Ghidra 1724A, doc/decomp/GOG_BUILD.md "AI weapon firing"): one 4 s
    // window after another while there is an air target; the gun and missile budgets count per window
    struct AttackWindow {
        SCMissionActors *target{nullptr};
        float timer{0.0f};          // +16h, 4 s, minus dt each think
        int gun_frames{0};          // +13h, thinks with the gun trigger held
        int missiles{0};            // +12h
        float last_missile{0.0f};   // +1Ah, own clock at the last launch (0 at the window's start)
    } attack;
    // GOG's air combat (doc/decomp/GOG_AI_BEHAVIOURS.md): maneuver objects scored by 1521:0d8a when none runs, each
    // run to its own timer. Off with SC_LISTING_COMBAT (the listing's behaviorSelector and tournament).
    struct GogGeometry {           // 13fc:0803
        SCMissionActors *target{nullptr};
        Vector3D rel{0.0f, 0.0f, 0.0f};   // 4E1D
        float distance{0.0f};             // 4E33
        int bearing{0};                   // 4E2D: heading of the line of sight minus own heading
        int heading_diff{0};              // 4E2F: own forward against the target's forward
        int aspect{0};                    // 4E31: target's forward against target -> me (0: it points at me)
        float target_speed{0.0f};         // 4E37
        bool aircraft{false};             // 4E1C == 6
    };
    struct GogManeuver {
        int type{-1};              // pilot +0D's type, -1 none
        int last_type{-1};         // pilot +19
        float timer{0.0f};
        int state{0};
        SCMissionActors *target{nullptr};
        uint16_t weapon{0};        // attack +14
        int quality{0};            // attack +1E
        char scores[96]{};
    } gog;
    float last_missile_launch{0.0f};   // attack +1Ah: kept across attacks (the object is built once per pilot)
    bool gogCombat();
    SCMissionActors *gogPickTarget();
    GogGeometry gogGeometry(SCMissionActors *target);
    int gogEvaluate(int type, const GogGeometry &g);
    void gogStart(int type, const GogGeometry &g);
    bool gogTick();
    void gogEnd();
    void gogCancel();
    bool gogDamaged() const;
    void gogEject();
    uint16_t gogWeapon(const GogGeometry &g);
    int gogQuality(const GogGeometry &g, uint16_t weapon);
    bool gogMayFire(uint16_t weapon);
    void gogAttackTick(const GogGeometry &g);
    float gogHeight();
    bool skillCheck(uint8_t stat, int modifier);
    // 1521:08e3: three draws of 0..5 plus 1 against AA; true = the pilot holds fire when not aimed
    bool aaRoll();
    // plane +B0h (GOG): 0..2 from FL (over 12: 2, over 6: 1); gates the gun snap
    int pilotLevel();
    // GOG DS:4E5E[level] (built-in, read in the original's RAM): the pilot's minimum height above ground, in feet
    float levelFloor();
    // GOG DS:4E64[level]: speed demand while jinking or with the target 30 deg or more off the nose
    float levelTurnSpeed();
    bool attackMayFire(bool gun);
    uint16_t loadedWeaponMask();
    uint16_t selectWeaponMask();
    int computeFireSolutionQuality();
    RSEntity *loadedMissile(uint16_t mask);
    bool testMissileLock(RSEntity *missile);
    bool reactionThreshold(int quality);
    bool weaponRecoveryBusy();
    bool behaviorSelector();
    virtual void updateGroundAttack(SCMissionActors *target);
    virtual bool combatStep(bool ground_allowed);
    bool destroyTargetOrder(uint8_t arg);
    bool takeoffOrder();
    bool landingOrder(uint8_t approach_spot, uint8_t touchdown_spot);
    bool defendTargetOrder(uint8_t arg);
    bool followAllyOrder(uint8_t arg);
    CombatContext ctx;
    bool threat_alerted{false};
    SCSimulatedObject *complained_missile{nullptr};
    float floorAltitude();
    bool tooSlow();
    bool tooLow();
    int decisionWeight();
    void buildCombatContext(SCMissionActors *target);
    int scoreManeuver(int id, SCMissionActors *target);
    virtual bool runTournament();
    void applyManeuver(int id, SCMissionActors *target, uint8_t level);
    void endManeuver(bool finished);
    void onBehaviorEnded(bool finished);
    virtual bool tickManeuver();
    bool tickSegment();
    void maneuverSpeed(float wanted);
    virtual void speedThrottle(float wanted);
    bool ejectDecision(int mode);
    virtual bool runReflexes();
    bool scanCollisionThreats();
    virtual bool collisionCourse(SCMissionActors *other);
    float referenceSpeed();
    void interceptSpeed(SCMissionActors *target, float threshold);
    // AI_Weapon_PredictDirection_6469 with the gun's predict (loc_4D770 mode 0): the world direction W in which a
    // round fired along the nose now will be seen from the target when it has covered the target's range along the
    // nose; the nose when there is no gun or no solution
    Vector3D gunAim(SCMissionActors *target);
    // the weapon system's selected station (+104h), as the last sub_6F3B call left it: the gun (mask 800h) or a
    // missile mask. Only the gun's predict gives a line; a missile model's (loc_42E80) returns zero, so W = the nose.
    int selected_mask{0x800};
    // GOG sub_6977 (14EA7): in_cone = the target within 7 deg of the gun line in heading and pitch and inside gun
    // range; the nose is turned onto it only when pilotLevel() != 0. Returns whether it snapped.
    bool gunSnap(SCMissionActors *target, bool *in_cone = nullptr);
    bool interceptDispatcher(SCMissionActors *target);
    void incomingThreatWarning();
    int computeMorale();
    bool canHoldOrder();
    virtual bool moraleReaction();
    virtual bool canTargetAircraft();
    void leaveFight();
    SCMissionActors *playerActor();
    SCMissionActors *leaderActor();
    bool engageAttackerReaction();
    void abandonNavigation();
    void wander();
    void resetGroundAttack(bool finished);
    RSEntity *selectGroundWeapon();
    Vector3D predictBombImpact(RSEntity *bomb);
    bool guidedWeaponLock(RSEntity *weapon, SCMissionActors *target);
    float headingDelta(Vector3D direction);
    void computeAttitudeError(Vector3D direction, float &heading_error, float &pitch_error);
    int missileDistanceBand();
    bool reactToMissile();
    void missileCountermeasures();
    ThreatScore scoreAirCandidate(SCMissionActors *candidate, Vector3D delta);
    ThreatScore scoreGroundCandidate(SCMissionActors *candidate, Vector3D delta);
    ThreatScore scoreMissile(SCSimulatedObject *missile);
    bool executeGoalAction();
    bool tryWanderRandom();
    Vector3D runwayAxis(Vector3D direction);
    void endGroundOp();
    SCMissionActors *followLeader();
    bool followAllyExec(SCMissionActors *leader);
    int escortQueryLeader(SCMissionActors *leader, SCMissionActors *&engage);
    bool formationGuidance(SCMissionActors *leader);
    Vector3D formationSlot(SCMissionActors *leader);
    void followWaypoints(SCMissionActors *leader);
    int last_finished_behavior{0};
    void applyNavigation(Vector3D point, Vector3D velocity, float duration);
    virtual void tickNavigation();
    enum BehaviorKind : uint8_t { BEHAVIOR_MANEUVER, BEHAVIOR_NAVIGATION, BEHAVIOR_GROUND_ATTACK, BEHAVIOR_TAKEOFF, BEHAVIOR_LANDING };
    std::vector<BehaviorKind> behaviors;               // entite+0x0D
    void pushBehavior(BehaviorKind kind);
    void endBehavior(BehaviorKind kind, bool finished);
    void abandonBehavior();
    bool isRunning(BehaviorKind kind);
    bool behaviorRunning();
    void tickBehavior();
    bool returnToBase(Vector3D point, Vector3D velocity);
    bool navSolutionToPoint();
    bool flyToWaypointOrder(uint8_t point_spot, uint8_t velocity_spot);
    bool defendAreaOrder(uint8_t arg);
    bool attackAreaOrder(uint8_t arg, uint8_t params_spot);
    bool attack_area_params_logged{false};
    bool defendExec();
    int opposingCampAlive();
};
