#pragma once
#include "precomp.h"

struct SCAiPlane {
    SCPlane *plane{nullptr};
    SCPilot *pilot{nullptr};
    MISN_PART *object{nullptr};
    RSProf *ai{nullptr};
    std::string name;
};

struct SCMissionWaypoint {
    SPOT *spot{nullptr};
    std::string *message{nullptr};
    std::string *objective{nullptr};
    uint8_t spot_id{0xFF};          // OBJ_LAND: approach spot (the nav point itself)
    uint8_t touchdown_spot{0xFF};   // OBJ_LAND: touchdown spot (SPOT_DATA after the order)
    uint8_t order{0};               // the order's opcode: 0xA1 take off, 0xA2 land, 0xA5 fly to waypoint, 0xA6 area
};

struct RadioMessages {
    std::string message;
    MemSound *sound{nullptr};
    bool radio{true}; // false for cockpit text (autopilot refusals), shown even with RADIO damaged
    float life{8.0f}; // time left in the queue (sub_1EAC5: 800h), counted down from posting (sub_1EA36)
    bool voiced{false}; // its voice was started when it went on show
};


class SCProg;
class EjectionSeatSimulatedObject;
class SCCameraDirector;

class SCMission {
    
protected:
    MessageBus::SubscriptionId subscription_id{-1};
    std::string mission_name;
    std::unordered_map<std::string, RSEntity *> *obj_cache{nullptr};
    
    RSProf * LoadProfile(std::string name);
    uint32_t last_time{0};
    uint32_t last_tick{0};
    uint32_t tick_counter{0};
    
    float ai_refresh_accumulator{0.0f};
    static constexpr float AI_REFRESH_INTERVAL = 10.0f / 256.0f;  // one think per simulation tick (GameTimer::SIM_DT)
    float music_accumulator{0.0f};
    static constexpr float MUSIC_UPDATE_INTERVAL = 16.0f * 10.0f / 256.0f;  // 16 frames
    bool music_combat_happened{false};
    uint8_t music_enemy_flags{0};
    int music_resume_tune{-1};
    bool music_end_played{false};
    bool music_eject_requested{false};
    bool music_shot_down_requested{false};
    bool music_landing_requested{false};
    // GOG's selector state (6519:0004 / 6502:0061; reset at mission start by D6FB1): mission clock (frames x dt,
    // DS:323D / 322F), time of the last request other than 20 (38E8), 20 requested once (38E3), time of the last
    // enemy attack tick (38E6), the damage total last sampled (38E1), the clock's second last seen (38EA, 36FB), the
    // "mission won" latch and its time (38EB / 38E4)
    float music_clock{0.0f};
    float music_request_time{0.0f};
    bool music_landing_asked{false};
    float music_attack_time{0.0f};
    int music_damage_ref{0};
    int music_last_second{0};
    bool music_won_latch{false};
    float music_won_time{0.0f};
    bool gogMusicFallback(bool from_kill);
    int playerDamagePoints();
    virtual void onMusicUpdate();
    virtual void onActorDestroyed(SCMissionActors *actor);
    void musicPollEvents();
    void musicRequest(int tune, const char *reason);
    virtual uint8_t musicScanEnemies(SCMissionActors *excluded);
    virtual bool musicFallback();
    virtual bool musicIsPunctuation(int tune);
    float playerDamage();
    bool enemyOnPlayerSix();
    
    SCState &GameState = SCState::getInstance();
    AssetManager &Assets = AssetManager::getInstance();
    SCRenderer &Renderer = SCRenderer::getInstance();
    RSMixer &Mixer = RSMixer::getInstance();
    MessageBus &messageBus = MessageBus::getInstance();
    void onEvent(const EventMessage &event);
public:
    // GOG's REALISTIC option (ovr109 d10a:0953): the entity's dynamics from <first 7 letters>H.IFF when on and
    // the file exists, else from its own file. True if the H file was used.
    bool loadEntityDynamics(RSEntity *entity, const std::string &name, bool realistic);
    // simulation steps in the frame being drawn: 2 / 4 under time compression, 6 in a time burst (SCStrike).
    // STRIKE.EXE draws at most 25 frames/s and scales one frame's time instead.
    int frame_steps{1};
    void startMusic();
    std::vector<SCMissionScene *> scenes;
    SCMissionScene *global_scene{nullptr};
    SCMissionScene *current_scene{nullptr};
    std::vector<SCMissionActors *> actors;
    std::vector<SCMissionActors *> enemies;
    std::vector<SCMissionActors *> friendlies;
    std::vector<SCMissionWaypoint *> waypoints;
    std::vector<SCExplosion *> explosions;
    std::unordered_map<uint16_t, int16_t> gameflow_registers;
    std::unordered_map<uint8_t, std::vector<uint8_t>> progs_traces;
    bool success{false};
    bool failure{false};
    bool mission_ended{false};
    uint8_t exit_code{ 0 };
    std::vector<SCMissionActors *> team;
    std::unordered_map<uint8_t, int16_t> stock_left;
    bool stock_taken{false};
    uint8_t current_area_id{0};
    // Camp counters of STRIKE.EXE (word_706A3/A5 for camp 1, word_706A7/A9 for camp 0xFF): parts activated and
    // destroyed since the player entered the current area (sub_544DC resets them). They feed the AI morale
    // (sub_CD4A) and the alive-count condition.
    int camp_activated[2]{0, 0};
    int camp_destroyed[2]{0, 0};
    bool camp_counters_ready{false};
    static int campIndex(int team) { return team == 1 ? 0 : (team == 0xFF ? 1 : -1); }
    void updateCampCounters(bool reset);
    void checkPlayerCollision();
    void checkAICollisions();
    // a non-mobile object struck by an aircraft takes the aircraft's ramming damage (generic hit handler loc_383DF
    // calling the striker's slot +84h, sub_38210) and is destroyed, the aircraft as its killer, once its damage
    // reaches its DAMG
    void ramObject(SCMissionActors *object_actor, SCMissionActors *aircraft, const Vector3D &aircraft_velocity);
    // point a (moving a0 -> a1) inside b's box shrunk by k (b moving b0 -> b1), at the end of the step or at the
    // closest approach within it
    // The collision pass's broad phase (sub_44B39 / sub_4479D / sub_44917): whether the original ever tests the pair
    // of objects at a and b (radii ra, rb, the models' EXTE radii) this frame. See the definition.
    bool broadPhasePair(const Vector3D &a, float ra, const Vector3D &b, float rb) const;
    // a model's collision radius: its EXTE radius, or its box's largest extent without one
    static float collisionRadius(RSEntity *model);
    static bool sweptInsideBox(const Vector3D &a0, const Vector3D &a1, const Vector3D &b0, const Vector3D &b1,
                               BoudingBox *bb, float k);
    // EXPL blast (STRIKE.EXE destroy handler 3310:02c3 + blast object IDA loc_4BE51): every live actor in range takes
    // damage x (R - d) / R, d = distance - its radius; no team filter. skip is left out (the object that blew up).
    // weapon_type is the class the kill is scored under: a missile's own warhead blast scores as MISS (x1.0), the
    // EXPL of an object that blew up keeps the BOMB factor.
    void areaBlast(const Vector3D &center, int radius, int damage, SCMissionActors *attacker,
                   SCMissionActors *skip = nullptr, EntityType weapon_type = EntityType::bomb,
                   RSEntity *expl_obj = nullptr);
    // PROG D0 (byte [0x4cd]): autopilot allowed while air-to-ground stores remain
    bool autopilot_with_ordnance{true};
    SCMissionActors *player{nullptr};
    RSArea *area{nullptr};
    RSMission *mission{nullptr};
    RSIntel intel;
    SCMissionActors *player_tail_seen{nullptr};
    SCMissionActors *player_tail_threat{nullptr};
    // GOG DS:164D -> 165F: an enemy AI has the player as its target and the player's nose on it, within gun range
    // (pursuit tick 167c:06c4, aspect 4E31 < 30) or jinking away from it (jink tick 167c:01e3): music 5
    bool player_on_enemy_tail_seen{false};
    bool player_on_enemy_tail{false};
    // GOG DS:164E -> 1660: an enemy AI ran its attack tick (1724A, before its target test): music 6 for 20 s
    bool enemy_attack_seen{false};
    bool enemy_attack{false};
    // GOG DS:1647 -> 1654: an enemy gun / SAM site ticked (4fbb:0097 entry, every tick); the listing's
    // enemy_ground_active is its 10-tick search only. GOG DS:165E: the gun-site fire latched for the frame
    bool enemy_site_tick{false};
    bool enemy_ground_up{false};
    bool gun_site_fire_latched{false};
    bool aa_missile_launched{false};               
    bool aa_missile_launched_last{false};          
    float ai_clock_stagger{0.0f};                  
    void onWeaponSpawned(SCSimulatedObject *weapon);
    void playOrUpdateEffect(SoundEffectIds id, const void *emitter, float distance);
    void playEffect(SoundEffectIds id, Vector3D position);
    // GOG's slot for an effect (its callers of 67d1:003d / 00d6), 255 for one GOG never plays, -1 for one it plays
    // another way (kept as the remake had it)
    static int gogSlot(SoundEffectIds id);
    // the view is the F1 cockpit (GOG byte DS:572E == 4), set by SCStrike every frame: the player-hit sound plays
    // only there
    bool cockpit_view{true};
    void stopEffect(SoundEffectIds id, const void *emitter);
    // sub_59B10: another aircraft passes the camera (one fly-by sound at a time)
    // close_pass: the line of sight turned more than 80 deg (GOG code 1, "distance" 750), else 30..80 deg (code 2, 1500)
    void playPassBy(bool close_pass);
    char pass_by_emitter{0};
    bool digital_fx{false};
    // AUDIO options (byte_7236B / 7236C): the last tune asked for, and the music / sound states last applied
    int last_music_tune{-1};
    bool music_applied{true};
    bool sound_applied{true};
    void applyAudioOptions();
    void onWeaponRemoved(SCSimulatedObject *weapon);
    RSWorld *world{nullptr};
    SCCameraDirector *camera_director{nullptr};
    RSSound &sound = RSSound::getInstance();
    bool in_combat{false};
    // Radio messages (sub_1EAC5 queue, sub_1EA36 aging, sub_1EC46 delivery, sub_1EE5B / sub_1EFFE display): at most
    // 8 wait in the queue, each dropped 8 s after it was posted; when the queue is full the one with the least time
    // left is replaced. When nothing is on show and the voice channel is free, the player's queued message with the
    // least time left is taken out of the queue and shown for 4.0 s with its voice.
    std::vector<RadioMessages*> radio_messages;
    RadioMessages *radio_on_show{nullptr};
    float radio_show_left{0.0f};
    float radio_voice_left{0.0f};
    float radio_clock{0.0f};  // game seconds summed by updateRadio, only for the RADIO log lines
    void queueRadio(RadioMessages *msg);
    // aging, display time and delivery for one frame (not run while the game is paused); RADIO damaged stops the
    // delivery, not the aging (loc_1F328)
    void updateRadio(float dt, bool radio_out);
    // Cockpit text (word_72A94, sub_6AEF3 -> sub_80467, timed by sub_146A8): one slot, replaced by each new text,
    // shown for the caller's duration (2 s for views and flaps/brakes, 5 s for autopilot refusals, 3600 s for Time
    // Burst, which is cleared when the burst ends)
    std::string cockpit_text;
    float cockpit_text_duration{0.0f};
    float cockpit_text_elapsed{0.0f};
    bool cockpit_text_active{false};
    void showCockpitText(const std::string &text, float seconds);
    void clearCockpitText();
    // byte_6E4CF: set by the damage routine (sub_9D910) when the player is hit; ends time compression
    bool player_hit{false};
    // byte_6E4C0 (sub_8D30): an AI pulled the trigger on a store other than the gun with the player as its target;
    // read and cleared once per frame (sub_28F08 copies it to byte_6E4CC)
    bool fired_at_player{false};
    // GOG DS:164Ch / 295Ah: a gun site fired at the player from within 2000 (4fbb:0673), held for 16 site ticks
    bool gun_site_fire_at_player{false};
    int gun_site_fire_hold{0};
    // byte_6E4BD (pilot hit handler seg004 loc_A002): a weapon of the player hit an aircraft of the player's side
    bool player_hit_friendly{false};
    // byte_6E4C7 (sub_13100): the player pulled the trigger this frame
    bool player_fired{false};
    // byte_6E4BE with word_722EC == player (kill handler sub_53A94): the player destroyed something of his own side
    bool player_team_kill{false};
    // byte_6E4BF + byte_6E4C4 with word_722EC == player: the player killed something of another side with the gun
    bool player_gun_kill{false};
    // byte_6E4C3: the player's aircraft itself was the striking object this frame (kill handler sub_53A94 with
    // owner == object == player, or the pilot hit handler loc_A002 with the object the player's aircraft): a collision
    bool player_collided{false};
    // byte_6E4C2: an enemy (team FFh) ground weapon ran its target search this frame (SWPN tick loc_43491, with its
    // reload timer +57h run out and +63h set)
    bool enemy_ground_active{false};
    // byte_6E4BA: the once-per-mission "bandits inbound" / "target ahead" call was made (cleared at mission start)
    bool enemy_call_done{false};
    // byte_6E4BF / word_722EC: the killer of this frame's kill across sides (sub_BE76 loc_C14E: it says 0Dh)
    SCMissionActors *cross_side_killer{nullptr};
    // byte_6E4D4 / D5 / D6 (the player's following wingman: slot held, +149h == 2, muted) and byte_6E4CD (an enemy
    // aircraft up this frame), read by the comm menu (seg016:0x2AC)
    bool wing_in_formation{false};
    bool wing_state2{false};
    bool wing_silent{false};
    bool enemy_air_up{false};
    // byte_6E4BB: a friendly still has to say "What th...!" about the player's team kill (cleared by the next kill)
    bool team_kill_pending{false};
    // Test harness only (campaign_check): a hit that would destroy the player's aircraft is counted and repaired
    // instead, before the kill can run the player's "on destroyed" program or score the kill. Never set by the game.
    bool invulnerable_player{false};
    int player_saved_from_kill{0};
    bool mission_over{false};
    bool mission_won{false};
    // mission score in points ([0x36fd], 8.8 in STRIKE.EXE): 50 at the start of the flight (raw 0xb0f2a), kill points
    // by the player, -35 for the automatic landing, halved when the flight is quit in the air, +350 / -100 at the end
    float kill_score{50.0f};
    void scoreKill(SCMissionActors *victim, SCMissionActors *attacker, SCSimulatedObject *weapon);
    // AI pilots who bailed out: the seat, then the parachute (simulated and drawn by SCStrike)
    struct AIEjection {
        EjectionSeatSimulatedObject *seat{nullptr};
        SCSimulatedObject *chute{nullptr};
    };
    std::vector<AIEjection> ai_ejections;
    void spawnEjection(Vector3D position, Vector3D velocity, Vector3D up);
    void updateEjections(float tps, bool render);
    // draws the debris, seats and chutes as they are (stepped by updateEjections in the simulation tick)
    void renderEjections();
    // sub_3844F: throw count pieces picked at random from model's DEBR table around position, each with
    // 0.6 x velocity (0x99 / 256) plus its entry's base velocity and spreads; simulated and drawn with the ejections
    std::vector<SCSimulatedObject *> debris;
    void spawnDebris(RSEntity *model, Vector3D position, Vector3D velocity, int count);
    // player's automatic landing (autopilot on an OBJ_LAND nav point, STRIKE.EXE sub_7A054 mode 1 -> sub_75746)
    SCAIBrain *player_autoland{nullptr};
    uint8_t autoland_approach{0xFF};
    uint8_t autoland_touchdown{0xFF};
    bool startPlayerAutoland(uint8_t approach, uint8_t touchdown);
    SCMission();
    SCMission(std::string mission_name, std::unordered_map<std::string, RSEntity *> *objCache);
    ~SCMission();
    virtual void loadMission();
    void cleanup();
    virtual void update();
    virtual SCProg *createProg(SCMissionActors *actor, std::vector<PROG> prog, uint8_t prog_id);
    void executeProg(std::vector<PROG> *prog);
    uint8_t getAreaID(Vector3D position);
    // sub_378CA: the ground height the AI (autopilot, wander, formation, take-off) reads under a point
    float aiGroundHeight(Vector3D position);
    virtual RSEntity *createEntity();
    SCMissionScene *findSceneAt(Vector3D position);
    void startScenes();
    void placeRelativeToPlayer(SCMissionActors *actor);
    void respawnActor(SCMissionActors *actor);
    virtual void createAiPlane(SCMissionActors *actor);
    virtual void finishScenes();
    RSEntity * LoadEntity(std::string name);
    void applyDifficulty();
    void setExitCode(uint8_t code, const char *reason);
    void takeTeamWeaponsFromStock(bool take_from_stock);
    MissionReport buildReport(const std::string &report_name);
    float tps{0.0f};
    float scene_wait_timer{0.0f};
    int32_t difficulty{0};
};


