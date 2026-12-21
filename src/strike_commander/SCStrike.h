#pragma once
//
//  SCStrike.h
//  libRealSpace
//
//  Created by fabien sanglard on 1/28/2014.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//
#include "precomp.h"
#include <map>

#ifndef __libRealSpace__SCStrike__
#define __libRealSpace__SCStrike__

#define SCSTRIKE_MAX_MISSIONS 47
static const char *mission_list[] = {
    "MISN-1A.IFF",  "MISN-1B.IFF",  "MISN-1C.IFF",  "MISN-2A.IFF",  "MISN-3A.IFF",  "MISN-3B.IFF",  "MISN-3C.IFF",
    "MISN-4A.IFF",  "MISN-4B.IFF",  "MISN-4C.IFF",  "MISN-5A.IFF",  "MISN-5B.IFF",  "MISN-5BB.IFF", "MISN-5C.IFF",
    "MISN-6A.IFF",  "MISN-6B.IFF",  "MISN-6C.IFF",  "MISN-6D.IFF",  "MISN-7A.IFF",  "MISN-7B.IFF",  "MISN-7C.IFF",
    "MISN-7D.IFF",  "MISN-8A.IFF",  "MISN-8B.IFF",  "MISN-8C.IFF",  "MISN-9AA.IFF", "MISN-9A.IFF",  "MISN-9B.IFF",
    "MISN-10A.IFF", "MISN-10B.IFF", "MISN-10C.IFF", "MISN-10D.IFF", "MISN-11A.IFF", "MISN-11B.IFF", "MISN-11C.IFF",
    "MISN-12A.IFF", "MISN-12B.IFF", "MISN-13A.IFF", "MISN-13B.IFF", "MISN-14A.IFF", "MISN-14B.IFF", "MISN-15A.IFF",
    "MISN-6X.IFF",  "MISN-8X.IFF",  "MISN-10X.IFF", "MISN-11X.IFF", "TEMPLATE.IFF"
};
static int mission_idx = 0;

/**
 * @class SCStrike
 * @brief Implements the main game logic for Strike Commander
 *
 * This class implements the main game logic for Strike Commander. It handles
 * mission selection, keyboard input, game simulation, and rendering.
 */
class SCStrike : public IActivity {
protected:
    /**
     * @brief Hook, empty by default: called right after an aircraft has been drawn, with the world camera active.
     * @param plane the aircraft
     * @param position its world position
     * @param thrust its throttle, 0..100
     */
    virtual void afterPlaneRendered(SCPlane *plane, Vector3D position, int thrust) {}

    /**
     * @brief Hook, empty by default: called each frame right after the keyboard/mouse input has been processed and before the
     *        simulation step.
     */
    virtual void afterInput();

    /** Volume (0..128) that runFrame() gives the engine sound channel (5) at the start of every frame; derived activities may raise it. */
    int engine_channel_volume{5};
    // updateEngineSound (GOG 6865:0564): engine sound on channel 5 ([+8Eh], -1 none), its time (DS:3A5D x 322F),
    // the notch (3A5A) and aircraft (3A5B) of the last update
    int engine_sound{-1};
    float engine_sound_time{0.0f};
    int engine_last_stage{0};
    const void *engine_last_plane{nullptr};

    /**
     * @brief Hook, empty by default: called each frame once the camera of the current view has been placed, before the scene
     *        is rendered.
     */
    virtual void afterCameraPlaced() {}

    /**
     * @brief Hook, empty by default: called in every cockpit view once the 3D scene (and the 3D cockpit model, if used) has
     *        been drawn and before the 2D cockpit overlay, with the camera matrices of the view active.
     */
    virtual void afterCockpitSceneRendered() {}

    /**
     * @brief Hook, returns true by default: called when the player presses the end-mission key. The mission only ends
     *        if it returns true.
     */
    virtual bool confirmEndMission() { return true; }

    /**
     * @brief Hook, empty by default: called once the complete frame (3D scene and 2D cockpit) has been drawn, for 2D overlays.
     */
    virtual void afterFrameRendered() {}

    bool air_weapons_mode{false};
    /**
     * @brief Path to current mission file
     */
    std::string miss_file_name;
    /**
     * @brief Current camera mode
     */
    uint8_t camera_mode;
    /**
     * @brief Whether to control the plane with the mouse
     */
    bool mouse_control;
    /**
     * @brief Whether to pause the simulation
     */
    bool pause_simu{false};
    // word_7046E: Shift+Tab time compression factor (1, 2, 4)
    int time_compression{1};
    // Time Burst (sub_4FBF1 / sub_500F6): Tab held without Shift runs the simulation at 6x (dword_70468 = 600h)
    bool time_burst{false};          // byte_7046C
    bool time_burst_message{false};  // byte_7046D: show "Time Burst" when the burst (re)starts
    float burst_window{0.0f};        // dword_72A65: seconds of burst left before the short pause
    float burst_pause{0.0f};         // dword_72A69: the burst is allowed only while this is negative
    int burst_hold{0};               // timer 59B0h (mode 1, frames): keeps the burst one frame after Tab is let go
    bool tab_was_down{false};
    int compression_frame{0};        // word_70495: frame counter 0..12 of the time compression pacing
    int tab_hold_override{0};        // debugger: frames during which Tab counts as held
    void updateTimeBurstKeys();
    void updateTimeBurstFrame();
    void endTimeBurst();
    // G EFFECTS (byte_72364, sub_15B67): the pilot's G tolerance and the blackout / redout it gives
    float g_tolerance{100.0f};
    float g_load_override{0.0f};
    // WEAPON CAMERA / VICTIM VIEW / AUTO SWITCHING (byte_72367 / 72368 / 7236A, camera switcher sub_22F53)
    SCSimulatedObject *weapon_cam_object{nullptr};
    SCMissionActors *weapon_cam_target{nullptr};
    SCMissionActors *victim_actor{nullptr};
    float victim_timer{0.0f};
    View view_before_weapon_cam{View::FRONT};
    bool weapon_cam_active{false};
    void onPlayerWeaponLaunched(SCSimulatedObject *weapon, SCMissionActors *aimed_at);
    void updateWeaponCamera(float dt); // debugger only: a G load used instead of the flight model's when not 0
    bool g_blackout{false};
    bool g_redout{false};
    void updateGEffects(float dt);
    void renderGEffects();
    // SUN GLARE (byte_72365, sub_15B67 loc_15E83): how much of the screen is washed out by the sun, 0..1
    float sun_glare{0.0f};
    void setTimeCompression(int factor, bool announce);
    /**
     * @brief Panneau CONFIGURATION (ALT+O), créé à la première ouverture
     */
    SCFlightOptions *flight_options{ nullptr };
    bool options_pause_before{ false };
    bool options_mouse_before{ false };
    // exit_confirm: the Alt+X "exit to DOS?" dialog (sub_27F9E) instead of the Alt+O panel
    void openFlightOptions(bool exit_confirm = false);
    // options record -> the flight in progress: enemy skill (word_7235F), unlimited ammo (byte_72358), stalls (byte_72354)
    void applyGameOptions();
    void closeFlightOptions();
    void renderFlightOptions();
    void renderPauseBox();
    void renderViewLabel();
    /**
     * @brief The main game camera
     */
    Camera *camera{nullptr};
    // sub_59B10: the view of the last frame (word_7087D); no fly-by sound on the frame the view changes
    int pass_by_view{-1};
    unsigned pass_by_frame{0};  // the original tests on every 4th frame (frame counter & 3 == 0)
    void updatePassBySound();
    // sub_9D910: the player's on-ground state of the last frame, for the touchdown sound
    bool touchdown_on_ground{true};
    void updateTouchdownSound();
    /**
     * @brief The current position of the camera
     */
    Point3D camera_pos;
    /**
     * @brief The target position of the camera
     */
    Point3D target_camera_pos;
    Point3D light{4.0f, 4.0f, 4.0f};
    /**
     * @brief The yaw of the camera
     */
    float yaw;
    /**
     * @brief The new position of the plane
     */
    Point3D new_position;
    /**
     * @brief The current lookat position of the pilot
     */
    Point2D pilote_lookat;
    int eye_y{3};
    /**
     * @brief The new orientation of the plane
     */
    Quaternion new_orientation;
    /**
     * @brief The current area
     */
    RSArea *area;
    /**
     * @brief The navigation screen
     */
    SCNavMap *nav_screen{nullptr};
    /**
     * @brief The player plane
     */
    SCPlane *player_plane{nullptr};

    /**
     * @brief The cockpit
     */
    SCCockpit *cockpit{nullptr};

    /**
     * @brief Whether to use autopilot
     */
    bool autopilot{false};
    int autopilot_timeout{0};
    // the AUTOPILT fly-by before the jump: frames shown so far, -1 when none runs
    int autopilot_flyby_frames{-1};
    bool autopilot_flyby_shown{false};
    // the AUTOPILT line-up: each wingman's offset from the player and the line-up heading, held through the fly-by
    std::vector<std::pair<SCMissionActors *, Vector3D>> autopilot_lineup;
    float autopilot_lineup_azimuth{0};
    void holdAutopilotLineUp();
    void releaseAutopilotLineUp();
    void endAutopilotFlyby();
    float autopilot_target_azimuth{0};
    // the last autopilot jump got into the nav point's scene without live enemies there (sub_7A054 var_4B)
    bool autopilot_reached{false};
    /**
     * @brief The pilot AI
     */
    SCPilot pilot;
    /**
     * @brief The player profile
     */
    RSProf *player_prof;
    /**
     * @brief A counter
     */
    float counter;
    /**
     * @brief The current navigation point
     */
    uint8_t nav_point_id{0};
    /**
     * @brief The current target
     */
    uint8_t current_target{0};
    /**
     * @brief A cache of objects
     */
    std::unordered_map<std::string, RSEntity *> object_cache;
    /**
     * @brief The AI planes
     */
    std::vector<SCAiPlane *> ai_planes;
    /**
     * @brief The MFD timeout
     */
    int32_t mfd_timeout{0};

    uint8_t current_object_to_view{0};

    SCMissionActors *target{nullptr};

    SCMission *current_mission{nullptr};
    int radio_mission_timer{0};
    bool show_bbox{false};
    bool follow_dynamic{false};
    int music{2};
    RSEntity * loadWeapon(std::string name);
    void registerSimulatorInputs();
    Keyboard *m_keyboard{nullptr};

    // Dernière vue vue chez le directeur de caméra : quand elle change (début /
    // fin de séquence scriptée), on recopie dans camera_mode.
    View last_director_view{View::FRONT};


    void autopilotCompute();
    std::vector<SCMissionActors *> autopilotFlight();
    void autopilotLineUp();
    void autopilotLeaveScene();
    // after the jump: the flight takes its end heading and the player is back in the cockpit view
    void settleAfterAutopilotJump();
    const char *autopilotRefusal(bool landing = false);
    void findTarget(int direction = 1);
    void advanceNavPoint();
    void updateNavPoint();
    int targetSearchMode(RSEntity **weapon_out);
    void syncTargetMode();
    // target kept for the other search mode (STRIKE.EXE weapon system +0x0F) and the current mode (1 air, 2 ground)
    SCMissionActors *other_mode_target{nullptr};
    int target_mode{1};

    float mouseAxisAccumX = 0.0f;
    float mouseAxisAccumY = 0.0f;
    SCState &GameState = SCState::getInstance();
    /**
     * @brief The 3D cockpit, created by createVirtualCockpit once the cockpit is initialized
     */
    SCVirtualCockpit *virtual_cockpit{nullptr};
    void renderVirtualCockpit();
    /**
     * @brief Creates and initializes the cockpit and its virtual cockpit for the current mission and player plane
     */
    void initCockpit();
    Vector2D gunsight_hud_offset{0.0f, -0.077f};
    bool zoom_cockpit{false};
    int world_lod{BLOCK_LOD_MAX};
    std::vector<SCSimulatedObject*> simulated_objects;
    // the state drawn between two simulation ticks (SCRenderInterp.h)
    SCRenderInterp render_interp;
    SCSimulatedObject* ejected_object{nullptr};
    bool restart_pending{false};
    void endFlightFromDialog(int choice);
    int max_stick_x{0};
    int max_stick_y{0};
    int stick_sensitivity{1};

    // the debugger's "stick X Y" (percent of full deflection, +Y pulls up): held every frame in place of the keys
    bool script_stick{false};
    int script_stick_x{0};
    int script_stick_y{0};
    // Touches du simulateur : action (SimActionOfst) → fonction membre, table construite une seule fois et partagée,
    // parcourue par checkKeyboard dans l'ordre des actions. Une autre version du jeu redéfinit keyCommandTable pour rendre
    // sa propre table, ou seulement la fonction d'une touche (elles sont virtuelles).
    typedef void (SCStrike::*KeyHandler)();
    struct KeyCommand {
        KeyHandler handler;
        bool held{false};         // vrai : chaque frame tant que la touche est enfoncée, sinon à l'appui seulement
        bool when_disabled{false}; // vrai : aussi après un écrasement ou une éjection
    };
    virtual const std::map<int, KeyCommand> &keyCommandTable();
    static std::map<int, KeyCommand> buildKeyCommandTable();
    // Posé par keyRudderLeft / keyRudderRight pendant le parcours de la table ; sans palonnier, il revient au centre.
    bool rudder_pressed{false};

    void setThrottlePreset(int throttle);
    void applyJoystickAxes();
    float lastThrottleAxis{-1.0f};
    int appliedInfiniteAmmo{-1};
    void sendCommRadioMessage(int message);

    virtual void keyEndMission();
    virtual void keyRudderLeft();
    virtual void keyRudderRight();
    virtual void keyThrottleUp();
    virtual void keyThrottleDown();
    virtual void keyFirePrimary();
    virtual void keyFireGun();
    virtual void keyFireMissile();
    virtual void keyTargetClosest();
    void fireFromStation(int station);
    virtual void keyToggleMouse();
    void keyEngineSoundToggle();
    void updateEngineSound();
    virtual void keyAutopilot();
    virtual void keyLandingGear();
    virtual void keyToggleBrakes();
    virtual void keyToggleFlaps();
    virtual void keyTargetNearest();
    virtual void keyMfdRadar();
    virtual void keyMfdDamage();
    virtual void keyMfdWeapons();
    virtual void keyShowNavMap();
    virtual void keyChaff();
    virtual void keyFlare();
    virtual void keyRadarZoomIn();
    virtual void keyRadarZoomOut();
    virtual void keyCommRadio();
    virtual void keyEject();
    virtual void keyViewTarget();
    virtual void keyViewBehind();
    virtual void keyViewCockpit();
    virtual void keyRadarModeToggle();
    virtual void keyViewWeapons();
    virtual void keyLookForward();
    virtual void keyLookLeft();
    virtual void keyLookRight();
    virtual void keyLookBehind();
    virtual void keyMfdTargetCamera();
    virtual void keyWeaponModeToggle();
    virtual void keyInfiniteAmmoToggle();
    virtual void keySingleTargetMode();
    virtual void keyAirspeedMode();
    void jettisonStores(bool ground);
    // CCRP bombing (decoded from loc_185EC, loc_41311, sub_9E027, sub_3E744, sub_3F8C0)
    SCWeaponLoadoutHardPoint *ccrpStation();
    Vector3D ccrpPredict(RSEntity *store, int mode, float target_y);
    bool ccrpTrigger();
    void ccrpUpdate();
    bool playerInverted();
    Vector3D ccrp_last_check_pos{0.0f, 0.0f, 0.0f};
    virtual void keyThrottle0();
    virtual void keyVictimViewToggle();
    virtual void keyWeaponCameraToggle();
    void showCockpitText(const std::string &text);
    void autoSwitchOnHit();
    // cockpit voice warnings (sub_15FD3), latches byte_6D8AD..byte_6D8B0
    void updateBetty();
    // AIM-9 seeker tones (sub_15FD3 tail); the effect playing now, -1 none (debugger log)
    int seeker_tone{-1};
    void updateSeekerTone(bool active);
    void toggleAudioOption(SCGameOptions::Id id);
    bool betty_missile{false}, betty_pullup{false}, betty_stall{false}, betty_fuel{false};
    int betty_frames{0};
    virtual void keyThrottle10();
    virtual void keyThrottle20();
    virtual void keyThrottle30();
    virtual void keyThrottle40();
    virtual void keyThrottle50();
    virtual void keyThrottle60();
    virtual void keyThrottle70();
    virtual void keyThrottle80();
    virtual void keyThrottle90();
    virtual void keyThrottle100();
    virtual void keyCommRadioM1();
    virtual void keyCommRadioM2();
    virtual void keyCommRadioM3();
    virtual void keyCommRadioM4();
    virtual void keyCommRadioM5();
    virtual void keyCommRadioM6();
    virtual void keyCommRadioM7();
    virtual void keyCommRadioM8();
    virtual void keyPause();
    virtual void keyTimeCompression();
    virtual void keyPitchUp();
    virtual void keyPitchDown();
    virtual void keyRollLeft();
    virtual void keyRollRight();
    virtual void keyEyesOnTarget();
    virtual void keySpecKey1();
    virtual void keySpecKey2();
public:
    /** Test scripts: mission flag N = V, as the original's flag words are written under the debugger. */
    bool setMissionFlag(int n, int v);
    // end the flight with that exit code (tests: 3 = the player killed, as the original's byte DS:3701)
    bool endMissionWithCode(uint8_t code);
    /** QUIT MISSION of the ESC menu: ends the flight like the original ESC key. */
    void quitMission() { this->keyEndMission(); }
    // true while the player's automatic landing is flying the aircraft
    bool canSkipLanding() const;
    void skipLanding();
    /** ESC menu (a remake addition): the player's nav points with their orders and texts, as the nav map shows them
     *  one at a time; state 0 still to fly, 1 the current one, 2 flown. */
    struct MissionObjective {
        std::string order;
        std::string text;
        int state{0};
    };
    std::vector<MissionObjective> missionObjectives() const;
    /** ESC menu: the mission's progress (nav point, kills, losses), one line each. */
    std::vector<std::string> missionProgress() const;
    /** GAMEPLAY / SOUND pages of the ESC menu: the flight in progress takes over the changed flight options. */
    void applyOptions() { this->applyGameOptions(); }
    float verticalOffset{0.45f};
    // the projection centre of this frame's view, as an offset in normalised device coordinates
    float proj_offset_x{0.0f};
    float proj_offset_y{0.45f};
    // Chunk PLYR d'OP2MISN.IFF : chargement choisi par le joueur (départ par l'écran d'armement).
    bool player_loadout{false};
    /**
     * @brief Constructor
     */
    SCStrike();
    /**
     * @brief Destructor
     */
    ~SCStrike();
    /**
     * @brief Initializes the game
     */
    void init() override;
    void start(void) override;
    /**
     * @brief Sets the current mission
     * @param missionName The name of the mission to load
     */
    void setMission(char const *missionName);
    /**
     * @brief Creates the mission object for setMission, derived activities return their own mission type
     */
    virtual SCMission *createMission(char const *missionName);
    /**
     * @brief Creates the cockpit object for setMission, derived activities return their own cockpit type
     */
    virtual SCCockpit *createCockpit();
    /**
     * @brief Creates the 3D cockpit of an initialized cockpit, derived activities return their own virtual cockpits
     */
    virtual SCVirtualCockpit *createVirtualCockpit(SCCockpit *cockpit);
    virtual void firePrimary();
    virtual void selectNextWeapon();
    Vector3D cockpitEye();
    void setCameraFront();
    void setCameraFollow(SCPlane *plane);
    void setCameraRLR();
    void setCameraRLRUpDown();
    void setCameraLookat(Vector3D obj_pos);
    void setCameraLookat(Vector3D obj_pos, Vector3D offset);
    /**
     * @brief Checks for keyboard input
     */
    void checkKeyboard(void);
    /**
     * @brief Runs the game simulation
     */
    void runFrame(void) override;
};

#endif /* defined(__libRealSpace__SCStrike__) */
