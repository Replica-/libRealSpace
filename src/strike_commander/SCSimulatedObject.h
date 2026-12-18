#pragma once
#include "precomp.h"
#include "../realspace/RSAirdens.h"
#include "SCMissFixed.h"

class SCMissionActors;
class SCMission;
class SCSimulatedObject {

protected:

    float last_px{0.0f};
    float last_py{0.0f};
    float last_pz{0.0f};

    float tps{30.0f};
    SCSmokeSet smoke_set;
    int run_iterations{0};
    SCRenderer &Renderer = SCRenderer::getInstance();
    RSMixer &Mixer = RSMixer::getInstance();
    float missile_roll{0.0f};
    // MISS dynamics in the original's integers (SCMissFixed): 8.8 matrix, 24.8 velocity in the original's axes,
    // stepped at its frame rate
    SCMissFixed::Matrix miss_matrix{};
    int32_t miss_velocity[3]{0, 0, 0};
    bool miss_fixed_ready{false};
    float miss_fixed_time{0.0f};
    // one frame of the original's MISS update; answers the engine's velocity (m/s) and sets nose / up
    Vector3D stepMissFixed(Vector3D velocity, Vector3D &nose, Vector3D &up, float delta_time, bool steering,
                           const Vector3D &aim_delta, const Vector3D &aim_velocity);
public:
    size_t smokeParticleCount() const { return this->smoke_set.getParticles().size(); }
    bool is_simulated{false};
    bool guidance{true};
    bool no_gravity{true};
    bool no_thrust{false};
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    float vx{0.0f};
    float vy{0.0f};
    float vz{0.0f};

    float azimuthf{0.0f};
    float elevationf{0.0f};

    float weight{1.0f};
    float distance{0.0f};
    bool alive{true};
    // weapon class a kill is scored under when it differs from obj's (a missile's warhead blast), 0 = obj's own
    int score_type{0};
    // a blast's reach in the collision part test (its explosion object's EXTE radius), -1 when not a blast
    float part_radius{-1.0f};
    // the EXTE part a gun round touched in its own part test (CheckGunHit); "" = the BIGSPHER split
    bool hit_part_known{false};
    std::string hit_part;
    RSEntity *obj;
    SCMissionActors *target{nullptr};
    // log only: the target at launch, kept after the seeker drops it (the Maverick's impact line)
    SCMissionActors *launch_target{nullptr};
    SCSimulatedObject *decoy_target{nullptr};
    SCMissionActors *shooter{nullptr};
    SCMission *mission{nullptr};
    SCSimulatedObject();
    ~SCSimulatedObject();

    void GetPosition(Vector3D *position);
    virtual void Simulate(float tps);
    virtual void Render();
    virtual std::tuple<Vector3D, Vector3D> ComputeTrajectory(float tps);
    bool CheckCollision(SCMissionActors *entity);
    // missile contact (collision pass sub_441DC): the two EXTE spheres (missile and object, model +10h) overlap at the
    // end of the step or at the closest approach of the two moves within it (p0 -> p1 for the missile)
    bool contactWith(SCMissionActors *entity, const Vector3D &p0, const Vector3D &p1, float dt);
    // the original's object pair test for a store: EXTE spheres, then parts against parts (box / box both ways);
    // sets hit_part to the object's part touched
    bool partContact(SCMissionActors *entity, const Vector3D &position, const Vector3D &velocity);
    // A store's orientation, as the original's store update keeps it (sub_419E4 -> sub_57660): each frame the nose
    // is set along the velocity, up = right x nose, right = nose x up, so the right axis carries over from the
    // previous frame (at release, the launcher's). Model frame of the parts: x nose, y up, z right.
    Vector3D store_nose{0.0f, -1.0f, 0.0f};
    Vector3D store_up{1.0f, 0.0f, 0.0f};
    Vector3D store_right{0.0f, 0.0f, 1.0f};
    bool store_frame_set{false};
    void updateStoreFrame(const Vector3D &velocity);
    // MISS update (loc_42B29..loc_42C0C): once the missile is more than 4 x (launcher radius + missile radius) from
    // its launcher it sets its object's collision bit (+4 bit 2) and takes part in the collision pass with every
    // object, the launcher and its side included. Returns the actor it struck this frame, if any.
    bool launcher_clear{false};
    SCMissionActors *clearedCollision();
    // a missile that blows up sets off its EXPL blast once (STRIKE.EXE generic destroy handler 3310:02c3)
    bool blast_done{false};
    void detonateBlast(const Vector3D &at);
};

class GunSimulatedObject : public SCSimulatedObject {

public:
    // Durandal (DURD dynamics, loc_421A7): state of its scripted profile, set on the first step
    bool durd_started{false};
    bool durd_phase2{false};
    float flight_time{0.0f};   // seconds since release (bomb arming timer, DATA byte 1)
    // a gun round is drawn once where it was fired before its first move (see Simulate)
    bool tracer_launch_frame{true};
    // debug (SC_ROUNDLOG=1): an AI gun round's closest approach to its shooter's target, printed when it ends
    SCMissionActors *round_target{nullptr};
    float round_min{1e9f};
    float round_min_time{0.0f};  // flight time at the closest pass
    bool round_logged{false};
    // GOG's gun round (TRCR, vtable 3032h): think 58D5:0F6A (life timer +3Ch, jitter +40h growing by the dynamics'
    // +6Eh, velocity step 58D5:0E4C) then move 58D5:1116 (velocity x step plus +-jitter on each axis)
    bool trcr_started{false};
    float trcr_timer{0.0f};    // s left (+3Ch)
    float trcr_jitter{0.0f};   // 1/256 m (+40h)
    float trcr_growth{0.0f};   // 1/256 m a second ((end - start) / life; the dynamics' +6Eh a frame)
    Vector3D round_off{0.0f, 0.0f, 0.0f};  // where it passed closest, in the target's frame (right, up, nose)
    float round_fire_range{-1.0f};         // shooter to target as the round started
    Vector3D round_fire_err{0.0f, 0.0f, 0.0f};  // at the start, nose and round rel. vel. deg above the line of sight, shooter's rel. climb m/s
    float durd_time{0.0f};
    float durd_t1{0.0f};
    float durd_ah{0.0f};
    float durd_av1{0.0f};
    float durd_av2{0.0f};
    float durd_dir_x{0.0f};
    float durd_dir_z{0.0f};
    void Simulate(float tps);
    void Render();
    std::tuple<Vector3D, Vector3D> ComputeTrajectory(float tps);
    std::tuple<Vector3D, Vector3D> ComputeTrajectoryUntilGround(float tps);
    bool CheckGunHit(SCMissionActors *entity);
    bool partTest(SCMissionActors *entity, Vector3D a, Vector3D b);
};

class DumbSimulatedObject : public SCSimulatedObject {
    int fps{0};
    int current_frame{0};
public:
    void Simulate(float tps);
    void Render();
};

class AgravSimulatedObject : public DumbSimulatedObject {
    RSAirdens airdens;

public:
    float lifetime_left{0.0f};
    void Simulate(float tps);
    int seekerSignature(int aspec);
};

// DEBR piece (debris model vtable 23CCh, instance 2F9Eh, update loc_4BA94): the generic gravity/drag dynamics of its
// DYNM, removed when its INFO lifetime has run out or when the dynamics stop it on the ground (sub_3CF1D)
class DebrisSimulatedObject : public AgravSimulatedObject {
public:
    void Simulate(float tps);
    void Render();
};

class GuidedBombSimulatedObject : public SCSimulatedObject {
    Vector3D nose{0.0f, 0.0f, -1.0f};
    Vector3D up{0.0f, 1.0f, 0.0f};
    bool launch_speed_set{false};
    float guided_speed{0.0f};
    RSAirdens airdens;

public:
    void Simulate(float tps);
    std::tuple<Vector3D, Vector3D> ComputeTrajectory(float tps);
};

// AGM-65D : instance MISS (Missile_UpdateSeekerAndFuse_42458) et corps MISS (MissileBody_GuidanceTick_42A4E).
class AgmSimulatedObject : public SCSimulatedObject {
    void dropTarget(const char *reason);
    void explode(Vector3D position);

public:
    void Simulate(float tps);
    std::tuple<Vector3D, Vector3D> ComputeTrajectory(float tps);
};

// EJEC object (EJECSEAT.IFF, class vtable 32F6h). Its EJEC DATA record (parsed by sub_A6CA0) holds the launch speed
// (def+46h, 30.0), the chute timer (def+57h, 3.0 s), the height under which the chute may open (def+53h, 10000) and
// the chute object's name (def+4Ah, "CHUTE").
class EjectionSeatSimulatedObject : public SCSimulatedObject {
    RSEntity *ejection_seat_obj{nullptr};
    RSEntity *pilot_obj{nullptr};
public:
    float launch_speed{30.0f};
    float chute_timer{3.0f};
    float chute_ceiling{10000.0f};
    std::string chute_name{"CHUTE"};
    float tumble{0.0f};
    EjectionSeatSimulatedObject();
    ~EjectionSeatSimulatedObject();
    // sub_A6DF2: the seat starts above the jet along its up axis, with the jet's velocity plus launch_speed along
    // that axis
    void launch(Vector3D position, Vector3D jet_velocity, Vector3D up);
    // loc_4F351: the chute replaces the seat once the timer has run out and the seat is under chute_ceiling above
    // the ground
    bool readyForChute();
    void Simulate(float tps);
    void Render();
};

class EjectedPilotSimulatedObject : public SCSimulatedObject {
    RSEntity *ejected_pilot_obj{nullptr};
    // STBL weathervane (sub_4791E / sub_4696C): the canopy's body frame (nose along the model's +X, drawn pointing
    // down along the fall) and its two angular rates in deg/s (STBL +4: the nose-up loop, +0Ch: the sideways loop)
    Vector3D canopy_nose{0.0f, -1.0f, 0.0f};
    Vector3D canopy_up{1.0f, 0.0f, 0.0f};
    float stbl_rate1{0.0f};
    float stbl_rate2{0.0f};
    void stabilise(const Vector3D &velocity, float rho, float dt);
public:
    EjectedPilotSimulatedObject();
    ~EjectedPilotSimulatedObject();
    void Simulate(float tps);
    void Render();
};