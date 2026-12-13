//
//  SCPlane.h
//  libRealSpace
//
//  Created by Rémi LEONARD on 31/08/2024.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//
#pragma once
#ifndef __libRealSpace__SCPlane__
#define __libRealSpace__SCPlane__

#define NAME_LENGTH 8
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
static float ro[75] = {
    .0023081f,                                                  /* 1000 feet	*/
    .0022409f,  .0021752f,  .0021110f,  .0020482f,              /* 5000 feet	*/
    .0019869f,  .0019270f,  .0018685f,  .0018113f,  .0017556f,  /* 10000 feet	*/
    .0017011f,  .0016480f,  .0015961f,  .0015455f,  .0014962f,  /* 15000 feet	*/
    .0014480f,  .0014011f,  .0013553f,  .0013107f,  .0012673f,  /* 20000 feet	*/
    .0012249f,  .0011836f,  .0011435f,  .0011043f,  .0010663f,  /* 25000 feet	*/
    .0010292f,  .00099311f, .00095801f, .00092387f, .00089068f, /* 30000 feet	*/
    .00085841f, .00082704f, .00079656f, .00076696f, .00073820f, /* 35000 feet	*/
    .00071028f, .00067800f, .00064629f, .00061608f, .00058727f, /* 40000 feet	*/
    .00055982f, .00053365f, .00050871f, .00048493f, .00046227f, /* 45000 feet	*/
    .00044067f, .00042008f, .00040045f, .00038175f, .00036391f, /* 50000 feet	*/
    .00034692f, .00033072f, .00031527f, .00030055f, .00028652f, /* 55000 feet	*/
    .00027314f, .00026039f, .00024824f, .00023665f, .00022561f, /* 60000 feet	*/
    .00021508f, .00020505f, .00019548f, .00018336f, .00017767f, /* 65000 feet	*/
    .00016938f, .00016148f, .00015395f, .00014678f, .00013993f, /* 70000 feet	*/
    .00013341f, .00012719f, .00012126f, .00011561f, .00011022f, /* 75000 feet	*/
};

#define MEXPLODE 0
#define TPS 20
#define MAX_TURNRATE (600 / TPS)
#define DELAY_FACTOR 4
#define DDELAY TPS / 4
#define DDELAYF TPS / 4.0f

#define G_ACC 32.17f

#define COORD_SCALE 1.0f

class SCMissionActors;
class SCMission;
class SCWeaponPredictor;
class PlaneControlEvent;
class PlaneKinematicEvent;
class PlaneFireEvent;
class PlaneWreckEvent;

struct SCWeaponLoadoutHardPoint {
    RSEntity *objct;
    int nb_weap;
    int hpts_type;
    Point2D hud_pos;
    Vector3D position;
    std::string name;
};

class SCPlane {
    friend class DebugStrike;

protected:
    int thrust{0};
    float ELEVF_CSTE{0.0f};
    float ROLLFF_CSTE{0.0f};
    float LminDEF{0.0f};
    float LmaxDEF{0.0f};
    /* maximum flap deflection	*/
    float Fmax{0.0f};
    float Smax{0.0f};


    float fuel_rate{0.0f};

    float gefy{0.0f};
    float Splf{0.0f};
    float Spdf{0.0f};

    float fuel_weight{0.0f};
    
    float ipi_AR{0.0f};
    

    float ELEVF{0.0f};
    float ROLLF{0.0f};

    /* TRUE if wing g-limit is hit	*/
    short g_limit{0};
    /* fuel (0 - 12800)		*/
    
    /* upper limit on engines	*/
    short max_throttle{0};
    /* lower limit on engines	*/
    short min_throttle{0};

    /* minimum lift-up speed fps	*/
    short MIN_LIFT_SPEED{0};
    short climbspeed{0};

    /* fps to knots conversion factor */
    float fps_knots{0.0f};
    

    int nocrash{1};
    
    int IN_BOX(int llx, int urx, int llz, int urz);
    int report_card(int descent, float roll, int vx, int vz, int wheels);
    
    float fuel_consump(float f, float b);

    uint32_t last_time{0};
    uint32_t tick_counter{0};
    uint32_t last_tick{0};

    /* TRUE if the wheels are down	*/
    short wheels{0};
    /* flap and spoiler settings	*/
    int flaps{0};
    int spoilers{0};
    int wheel_index{0};
    int wheel_anim{10};
    
    SCSmokeSet *smoke_set{nullptr};
    bool smoke_falling{ false };
    void updateSmoke();

    Vector3D thrust_vector {0.0f, 0.0f, 0.0f};
    Vector3D lift_vector {0.0f, 0.0f, 0.0f};
    Vector3D gravity_vector {0.0f, 0.0f, 0.0f};
    Vector3D drag_vector {0.0f, 0.0f, 0.0f};


    Vector3D acceleration {0.0f, 0.0f, 0.0f};
    


    float airspeed_in_ms {0.0f};
    virtual void updatePosition();
    virtual void updateAcceleration();
    virtual void updateVelocity();
    virtual void updateForces();
    virtual void updateSpeedOfSound();
    virtual void checkStatus();
    virtual void computeLift();
    virtual void computeDrag();
    virtual void computeGravity();
    virtual void computeThrust();
    virtual void processInput();
    virtual void updatePlaneStatus();
    bool stick_normalized{false};
    float stick_norm_x{0.0f};
    float stick_norm_y{0.0f};
    bool kinematic_mode{false};
    Vector3D kinematic_velocity{0.0f, 0.0f, 0.0f};
    float kinematic_yaw{0.0f};
    float kinematic_pitch{0.0f};
    float kinematic_roll{0.0f};
    void simulateKinematic(float dt);
    virtual void syncKinematicVelocity(float dt);
    void onPlaneKinematic(const PlaneKinematicEvent &event);
    void onPlaneFire(const PlaneFireEvent &event);
    virtual void onPlaneWreck(const PlaneWreckEvent &event);
    SCRenderer &Renderer = SCRenderer::getInstance();
    RSMixer &Mixer = RSMixer::getInstance();
     // Stocke le prédicteur de trajectoire
    SCWeaponPredictor* weapon_predictor = nullptr;
    Vector3D applyGunSpread(Vector3D velocity, float spreadDeg);
    // Trajectoire actuellement affichée
    bool is_showing_trajectory{false};
    int trajectory_display_counter{0};

    MessageBus &messageBus = MessageBus::getInstance();
    void onEvent(const EventMessage &event);
    void onPlaneControl(const PlaneControlEvent &event);
    MessageBus::SubscriptionId subscription_id{-1};
    bool gun_firing{false};
public:
    std::unordered_map<std::string, std::unordered_map<std::string, uint16_t>> system_health;
    // IDA sub_43D9B: the named system has taken all its points (false when the aircraft has no such system)
    bool systemDestroyed(const std::string &name) const;
    // IDA sub_43D43: the named system has taken any damage
    bool systemDamaged(const std::string &name) const;
    short alive;
    unsigned int status;
    float flare_timer{0.0f};
    float chaff_timer{0.0f};
    int chaffs{30};
    int flares{30};
    int fuel{0};
    void DeployCountermeasure(bool chaff);
    // WeaponSystem_FrameUpdate_3F8C0 : minuteurs +0x24 missiles, +0x28 bombes, +0x30 paniers, +0x2C canons
    float weapon_timers[4]{0.0f, 0.0f, 0.0f, 0.0f};
    int weaponTimerSlot(RSEntity *weapon);
    void alignVelocityToNose();
    static int SeekerSignature(RSEntity *weapon, SCMissionActors *candidate, Vector3D reference_velocity);
    bool seekerSees(RSEntity *weapon, SCMissionActors *candidate);
    SCMissionActors *seekerSelect(RSEntity *weapon, SCMissionActors *desired, SCMission *mission);
    static SCMissionActors *SeekerChoose(RSEntity *weapon, SCMissionActors *current, SCSimulatedObject *current_decoy,
                                         SCMission *mission, Vector3D reference_position, Vector3D reference_nose,
                                         Vector3D reference_velocity, SCSimulatedObject **chosen_decoy);
    bool seekerAspectAllows(RSEntity *weapon, SCMissionActors *target);
    bool seekerLocks(RSEntity *weapon, SCMissionActors *target);
    void updateWeaponTimers(float dt);
    float mach{0.0f};
    float mcc{0.0f};
    float mratio{0.0f};
    float ie_pi_AR{0.0f};
    float g_load{0.0f};
    float Cdp{0.0f};
    float Lmax{0.0f};
    float Lmin{0.0f};
    float groundlevel{0.0f};
    float s{0.0f};
    float b{0.0f};
    float W{0.0f};
    float Mthrust{0.0f};
    float inverse_mass{0.0f};
    float elevation_speedf{0.0f};
    float azimuth_speedf{0.0f};


    float m_old_yaw{0.0f};
    float m_old_pitch{0.0f};

    float m_yaw_var{0.0f};
    float m_pitch_var{0.0f};

    float lift_force {0.0f};
    float drag_force {0.0f};
    float gravity_drag_force {0.0f};
    float lift_drag_force {0.0f};
    float gravity_force {0.0f};

    float tps{0.0f};
    int fps{0};
    /* plane velocity */
    float vx{0.0f};
    float vy{0.0f};
    float vz{0.0f};

        /* angle of attack for wing		*/
    float ae{0.0f};
    /* max and min coefficient of lift	*/
    float max_cl{0.0f};
    float min_cl{0.0f};
    /* wing angle tilt due to flaps		*/
    float tilt_factor{0.0f};

    /* last plane position	*/
    float last_px{0.0f};
    float last_py{0.0f};
    float last_pz{0.0f};

    float x{0.0f};
    float y{0.0f};
    float z{0.0f};

    /* plane acceleration	*/
    float ax{0.0f};
    float ay{0.0f};
    float az{0.0f};

    /* the effect of gravity realtive to tps */
    float gravity{0.0f};
    float drag{0.0f};
    float thrust_force{0.0f};
    
    /* coefficients of lift and drag	*/
    float uCl{0.0f};
    float Cl{0.0f};
    float Cd{0.0f};
    float Cdc{0.0f};
    float kl{0.0f};
    /* ground effect, ro/2*Vz*s		*/
    float qs{0.0f};
    /* TRUE if wing is stalling	*/
    short wing_stall{0};
    /* air density / 2.0, speed of sound	*/
    float ro2{0.0f};
    float sos{0.0f};

    int control_stick_x{0};
    int control_stick_y{0};
    // Length of the nose row of the original's orientation frame (object +2Ch, what vtable +3Ch gives the formation
    // guidance). The autopilot jump (sub_49242) builds it from the jump direction normalized with the approximate
    // length (sub_5593A -> sub_5828E), which is up to ~6% long, so the nose comes out short; the player's flight
    // model leaves the frame alone until the stick moves (seen live in MISN-3B: (68, 232, 0)/256, |0.944|, for 100 s
    // of hands-off flight; the first roll gave |0.998|). Wingmen of the player step along that nose and slip back.
    float frame_nose_scale{1.0f};
    // The player's hit shake (GOG's plane update 488d:0368, listing seg087 loc_3E115, after the motion step): a hit on
    // the player sets a 1 s timer (object +68h, 8.8 s); each frame it runs, the 8.8 orientation frame turns by
    // sign x timer degrees about the pitch axis and then the up axis, each turn over 38h followed by an
    // orthonormalise, and the sign (word +6Dh, +-1, read live as -1 before the first hit) flips. The frame's 8.8
    // rounding makes the alternate turns add up: MISN-4A, a missile hit left the nose 5 deg down (22/256), read live.
    // Set by SCMissionActorsPlayer::hasBeenHit, run by SCJetpPlane::hitShake.
    int32_t hit_shake_timer88{0};
    int hit_shake_sign{-1};

    float pitch_speed{0.0f};
    float yaw_speed{0.0f};
    float roll_speed{0.0f};

    short on_ground{1};

    int airspeed{0};
    float twist{0.0f};
    float azimuthf{0.0f};
    float elevationf{0.0f};

    float rollers{0.0f};
    float rudder{0.0f};
    float elevator{0.0f};
    RSArea *area{nullptr};
    bool infinite_ammo{false};
    // SHOW WEAPONS option (byte_72357, sub_9F92A): the player's stores are drawn on the hardpoints only when it is on
    bool show_stores{true};
    float lift{0.0f};
    std::vector <SCWeaponLoadoutHardPoint *> weaps_load;
    std::vector <SCSimulatedObject *> weaps_object;
    int selected_weapon{0};
    // sub_9EDD4: the weapon system's store list ends with an empty entry ("000 NONE" on the HUD), where the player's
    // selection starts (+18h null): nothing fires, the target keys do nothing, until W picks the first store.
    // selected_weapon is then meaningless.
    bool no_store{false};
    MISN_PART *object{nullptr};
    SCMissionActors *pilot {nullptr};
    bool takeoff{false};
    bool landed{false};
    // end-of-flight check sub_53586: flight object +19h, set once the aircraft has been more than 300 m (12C00h) above
    // the terrain; only then does a stop on the ground (under 5 m/s, on the wheels) end the flight
    bool flown_high{false};
    bool crached{false};
    // damage at 80% of the JINF destruction threshold: the plane trails smoke while it still flies (sub_9D910)
    bool damaged_smoking{false};
    // the aircraft blew up at once when it was destroyed (JINF explode chance): no fall, no ejection
    bool blown_up{false};
    bool ejected{false};
    float pitch{0.0f};
    float roll{0.0f};
    float yaw{0.0f};
    Vector3D velocity {0.0f, 0.0f, 0.0f};
    Vector3D position {0.0f, 0.0f, 0.0f};
    Vector3D forward = {0, 0, -1};
    Vector3D angular_velocity {0.0f, 0.0f, 0.0f};
    bool simple_simulation{true};
    /* my ptw matrix, temp matrix	*/
    Matrix ptw;
    Matrix incremental;
    bool disable_azimuth{false};
    int getThrust() const { return thrust; }
    SCPlane();
    SCPlane(float LmaxDEF, float LminDEF, float Fmax, float Smax, float ELEVF_CSTE, float ROLLFF_CSTE, float s, float W,
            float fuel_weight, float Mthrust, float b, float ie_pi_AR, int MIN_LIFT_SPEED,
            RSArea *area, float x, float y, float z);
    ~SCPlane();
    virtual void init();
    virtual Vector3D worldVelocity();
    // fuel the current throttle would burn in this many seconds (autopilot jump, IDA sub_49242)
    virtual void burnFuelFor(float seconds) { (void) seconds; }
    float indicatedAirspeed();
    // load factor needed to pull out of the current dive before the ground (sub_46889 / sub_466BC):
    // v^2 (1 - cos g) / (9.8 h) + cos g, g = dive angle; 0 when climbing, 2000 at or under the ground
    float pullOutLoadFactor();
    virtual int isOnRunWay();
    void SetThrottle(int throttle);
    int GetThrottle();
    void SetFlaps();
    void SetSpoilers();
    void SetWheel();
    short GetWheel();
    // gear up and its retract animation already finished (autopilot jump)
    void StowGear() { this->wheels = 0; this->wheel_index = 0; }
    int GetFlaps();
    int GetSpoilers();

    void SetControlStick(int x, int y);
    virtual void Simulate();
    virtual void getPosition(Point3D *position);
    virtual void Render();
    virtual void RenderSimulatedObject();
    virtual void RenderSmoke(); 
    virtual void Shoot(int weapon_hard_point_id, SCMissionActors *target, SCMission *mission);
    virtual void ShootDirect(int weapon_hard_point_id, SCMissionActors *target, SCMission *mission);
    virtual void InitLoadout();
    void renderPlaneLined();
    // Nouvelle méthode pour simuler un tir
    Vector3D PredictShot(int weapon_hard_point_id, SCMissionActors *target);
    
    // Méthode pour tirer avec ajustement basé sur la prédiction
    void ShootWithPrediction(int weapon_hard_point_id, SCMissionActors *target, SCMission *mission);
    void fireStation(int weapon_hard_point_id, SCMissionActors *target, SCMission *mission, bool allow_prediction);
    void launchOne(int weapon_hard_point_id, SCMissionActors *target, SCMission *mission, bool allow_prediction);
    void launchDirect(int weapon_hard_point_id, SCMissionActors *target, SCMission *mission);
    int fullestHardpoint(uint8_t weapon_id);
    
    // Visualisation de la trajectoire projetée
    void RenderWeaponTrajectories();
    Vector3D getWeaponIntialVector(float speedFactor);
    // gun predict, weapon model vtable +18h mode 0 (loc_4D770): the unit world direction in which a round fired
    // along the nose now is seen, in the target's moving frame, once it has covered the target's range along the
    // nose (shared by the AI aim, sub_6469, and the HUD LCOS, loc_175BC). False when there is no loaded gun or no
    // positive time of flight (the original's zero result).
    bool gunPredict(const Vector3D &target_position, const Vector3D &target_velocity, Vector3D &line);
    // world velocity from the last step's displacement, and the nose-up axis of the ptw matrix
    Vector3D worldVelocity() const {
        return {(this->x - this->last_px) * this->tps, (this->y - this->last_py) * this->tps,
                (this->z - this->last_pz) * this->tps};
    }
    Vector3D upAxis() const { return {this->ptw.v[1][0], this->ptw.v[1][1], this->ptw.v[1][2]}; }
    bool kinematicMode() const { return kinematic_mode; }
    int GetFuel() const { return fuel; }
    virtual float forwardSpeedPerTick() { return vz; }
    virtual float maxRollRate() { return object->entity->jdyn->max_turn_rate_dps; }
};

#endif