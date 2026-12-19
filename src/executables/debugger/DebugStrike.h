#pragma once
#include "../../strike_commander/precomp.h"

class DebugStrike : public SCStrike {
protected:
    virtual void radar();
    virtual void simInfo();
    virtual void simConfig();
    virtual void loadPlane();
    virtual void showActorDetails(SCMissionActors* actor);
    void renderAreaShape(AREA *area);
    virtual void showOffCamera();
    virtual void showTextures();
    virtual void renderMissionLoadingDialog(bool &show_mission);
    virtual void playerAIConfig();
    void enablePlayerAI(RSProf *profile);
    void disablePlayerAI();
    void playerAIOrders();
    void restoreDebugOrder();
    void giveDebugOrder(prog_op command, uint8_t arg, uint8_t arg2);
    void playerAIControls();
    void brainState(SCMissionActors *actor);
    void aiOverview();
    void evaluateTournament();
    void maneuverTestConfig();
    void maneuverTestTick();
    SCMissionActors *testManeuverTarget();
    void targetGeometry();
    void decisionTraceWindow();
    void decisionTracePoll();
    SCMissionActors *decisionActor();
    void decisionSelect(int actor_id);
    void benchConfig();
    void benchStart();
    void benchTick();
    void benchRecord(const char *label);
    bool spotCombo(const char *label, uint8_t &spot, bool allow_none);
    bool actorCombo(const char *label, uint8_t &actor_id);
    enum class DebugEntityMode { None, Actor, Scene, Area, Spot, Entity };
    DebugEntityMode debug_entity_mode{DebugEntityMode::Actor};
    RSEntity* debug_entity{nullptr};
    MISN_SCEN* debug_scene{nullptr};
    AREA* debug_area{nullptr};
    SPOT* debug_spot{nullptr};
    SCState &GameState = SCState::getInstance();
    RSProf *player_profile_saved{nullptr};
    float player_ai_accumulator{0.0f};
    prog_op debug_order_command{prog_op::OP_NOOP};
    uint8_t debug_order_arg{0};
    uint8_t debug_order_arg2{0xFF};
    bool debug_order_executed{false};
    SCMissionActors *debug_order_target{nullptr};
    prog_op saved_command{prog_op::OP_NOOP};
    uint8_t saved_command_arg{0};
    uint8_t saved_command_arg2{0xFF};
    bool saved_command_executed{false};
    SCMissionActors *saved_target{nullptr};
    std::vector<std::tuple<int, int, int>> tournament_scores;
    int test_maneuver_index{6};
    uint8_t test_maneuver_target{0xFF};
    bool maneuver_test{false};
    int maneuver_test_policy{0};
    bool maneuver_test_reflexes{true};
    int maneuver_test_runs{0};
    bool bench_active{false};
    bool bench_use_score{false};
    bool bench_repeat{false};
    int bench_runs{0};
    float bench_run_start{0.0f};
    void benchApply();
    int bench_last_bits{-1};
    float bench_next_sample{0.0f};
    int bench_start_phase{0};
    int bench_situation{0};
    void benchSituation();
    float bench_time{0.0f};
    int bench_last_phase{-1};
    std::vector<std::string> bench_trace;
    bool decision_trace_active{false};
    int decision_actor_id{-1};
    float decision_time{0.0f};
    std::string decision_last;
    float steer_last{-1.0f};
    static std::string decisionKey(const std::string &path);
    std::vector<std::string> decision_lines;
    // mission bot (autotest `bot`): flies a whole mission for the player. The game's autopilot does the travel and the
    // landing; when it refuses (ENEMIES NEAR, STAY ON TARGET) or for the take-off, the AI pilot takes the jet
    enum class BotState { Off, Cruise, TakeOff, Fight, Strike, Wait, Transit };
    int bot_transit_nav{-1};
    BotState bot_state{BotState::Off};
    int bot_next_frame{0};
    int bot_frame{0};
    SCMissionActors *bot_strike_target{nullptr};
    // following the objectives: the scene the jet is in and the bot frame it got there, the aircraft it was sent at
    SCMissionScene *bot_scene{nullptr};
    int bot_scene_frame{0};
    bool bot_scene_known{false};
    bool bot_scene_arrived{false};
    SCMissionActors *bot_air_target{nullptr};
    int bot_strike_since{0};
    int bot_busy_frame{-1000};
    int bot_down_frame{-1};
    // the missile the bot is beaming and its last chaff and flare
    SCSimulatedObject *bot_evading{nullptr};
    int bot_last_decoy{-1000};
    int bot_last_fight_log{-100000};
    // attack passes on bot_pass_target that ended without a release (three give up the Mavericks on it)
    SCMissionActors *bot_pass_target{nullptr};
    int bot_dry_passes{0};
    bool bot_pass_fired{false};
    // botSteer: the side of the big turn in progress (+1 right, -1 left, 0 none)
    float bot_turn_side{0.0f};
    // +1 or -1: which way the heading turned by 90 deg ({-fz, 0, fx}) points against the right axis
    float bot_right_sense{1.0f};
    // where the jet was at the last autopilot press and for which nav point; the end of a flight over the nav area
    int bot_ap_nav{-1};
    Vector3D bot_ap_pos{0.0f, 0.0f, 0.0f};
    int bot_area_until{0};
    std::vector<SCMissionActors *> botSceneHostiles();
    bool botObjective(bool landing);
    void botTick();
    void botTakeJet(prog_op order, uint8_t arg, const char *why);
    void botReleaseJet();
    SCMissionActors *botGroundTarget();
    void botAssist();
    bool bot_recovering{false};
    int bot_last_shot_log{-1000};
    int bot_last_missile{-1000};
    int bot_last_aim_log{-1000};
    bool bot_strike_run{false};
    bool bot_extend{false};
    int bot_last_release{-1000};
    int botGroundStation();
    void botSteer(Vector3D want, float throttle);
    void botStrikeRun(SCMissionActors *target, float d, float agl);
public:
    DebugStrike();
    ~DebugStrike();
    void init() override;
    virtual void setMission(std::string mission_name);
    virtual void renderMenu() override;
    virtual void renderUI() override;
    virtual void renderWorkingRegisters();
    void runFrame(void) override;

    // --autotest SCRIPT MISSION: commands run at given frame numbers (see DebugAutotest in DebugStrike.cpp)
    inline static std::string autotest_script{};
    inline static std::string autotest_mission{};
    inline static std::string pending_shot{};
    std::vector<std::pair<int, std::string>> autotest;
    int autotest_frame{0};
    // tail NAME: the actor reported on the player's six every frame (word_722EE); "tail none" stops
    SCMissionActors *debug_tail{nullptr};
    bool autotest_loaded{false};
    // hold D N: an enemy aircraft held D m ahead for N frames while the gun fires (gun hit test)
    float hold_distance{0.0f};
    int hold_frames{0};
    SCMissionActors *hold_actor{nullptr};
    float hold_offset{0.0f};
    bool hold_point_set{false};
    Vector3D hold_point{0.0f, 0.0f, 0.0f};
    // gunat DIST FRAMES NAME: the live gun test of scripts/dosbox_x/tu20_hits.py (the named aircraft put DIST m
    // ahead along the player's flight path every 18 frames, its own heading kept, the gun held)
    SCMissionActors *gunat_actor{nullptr};
    float gunat_distance{300.0f};
    int gunat_frames{0};
    int gunat_start{0};
    // gunat ... astern: the player's pitch / yaw / roll copied onto the target at every placement (rounds from dead
    // astern; tu20_hits.py --astern copies the original's matrix +2Ch the same way)
    bool gunat_astern{false};
    // gunat ... track: as astern, and the target's velocity turned onto the player's track (its own speed)
    bool gunat_track{false};
    void autotestTick();
    // the nav map runs as its own activity over the flight: the debugger's map keeps the script going while it is
    // open ("map" opens it, "map" again closes it)
    class DebugNavMap *open_map{nullptr};
    void keyShowNavMap() override;
    // pull N / push N: the stick held back (Down arrow) / forward (Up arrow) for N frames
    void afterInput() override;
    int stick_frames{0};
    int stick_dir{0};
    int roll_frames{0};
    int roll_dir{0};
};