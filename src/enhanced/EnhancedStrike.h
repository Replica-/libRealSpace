#pragma once
#include "../strike_commander/precomp.h"
#include <unordered_map>
#include <vector>
#include "../strike_commander/SCStrike.h"
#include "EnhancedOrbit.h"
#include "CockpitGlassEffect.h"
#include "EnhancedCockpit.h"
#include "DamageSmokeEffect.h"
#include "ExhaustEffect.h"
#include "GForceEffect.h"
#include "GameUI.h"
#include "WaterSplashEffect.h"
#include "WingVortexEffect.h"

// Flight activity with visual effects (engine exhaust, wing tip vortices, damage smoke/fire, cockpit glass), mouse orbit for
// the external cameras and the 3D cockpit as forward and side view.
class EnhancedStrike : public EnhancedOrbit<SCStrike> {
public:
    EnhancedStrike() = default;
    void init() override;
    /** QUIT MISSION of the options menu: ends the flight like the original ESC key. */
    void quitMission() { this->keyEndMission(); }
    /** GAMEPLAY / SOUND pages of the options menu: the flight in progress takes over the changed flight options. */
    void applyOptions() { this->applyGameOptions(); }

protected:
    SCMission *createMission(char const *missionName) override;
    SCCockpit *createCockpit() override;
    SCVirtualCockpit *createVirtualCockpit(SCCockpit *cockpit) override;
    void afterPlaneRendered(SCPlane *plane, Vector3D position, int thrust) override;
    void afterInput() override;
    void afterCameraPlaced() override;
    void afterCockpitSceneRendered() override;
    void keyViewCockpit() override;
    void afterFrameRendered() override;
    /** Takes the switches of the options menu (EnhancedSettings) that act inside a flight. */
    void syncSettings();
    /** Joystick throttle lever, rudder axis and pitch inversion (bound in the CONTROLS page). */
    void applyJoystickAxes();

private:
    struct SmokeTrail {
        std::vector<Vector3D> points;  // newest first
        float lastSample{-1.0f};
        float lastSeen{0.0f};
        int stage{0};                        // 0 none, 1 smoke, 2 fire
    };

    static const size_t SMOKE_POINTS;
    static const float SMOKE_MIN_DAMAGE;
    static const float FIRE_MIN_DAMAGE;

    void updateCockpit3D();
    void debugDamage();
    float damageLevel(SCPlane *plane) const;
    enhanced::Mat4 modelMatrix(SCPlane *plane, Vector3D position) const;
    void forgetOldTrails(float now);
    void updateSmoke(SCPlane *plane, Vector3D position, float now, const float *view);

    bool cockpit3d{false};
    float cockpitFov{45.0f};
    int engineVolume{100}; // [Sound] engine_volume: volume of the engine sound channel of the player aircraft, -1 = as the core (5 of 128)
    bool cockpitLookFixed{false};
    bool cockpitKeyPressed{false}; // posé par keyViewCockpit, lu par updateCockpit3D dans la même frame
    float cockpitLookYaw{0.0f};

    bool debugKeys{false};
    bool debugF12Down{false};
    int debugDamageStage{0};

    std::unordered_map<const SCPlane *, SmokeTrail> smoke;
    enhanced::ExhaustEffect exhaust;
    enhanced::WingVortexEffect vortices;
    enhanced::DamageSmokeEffect damageSmoke;
    enhanced::CockpitGlassEffect cockpitGlass;
    enhanced::WaterSplashEffect waterSplash;
    enhanced::GForceEffect gForce;
    bool gEffectsEnabled{false};
    bool waterSplashEnabled{false};
    bool glassEnabled{true};
    bool showFps{false};
    enhanced::GameUI fpsUi;
    uint32_t fpsStart{0};
    int fpsFrames{0};
    float fpsValue{0.0f};
    bool splashDrawnThisFrame{false};
    int appliedInfiniteAmmo{-1}; // last value of the menu switch given to the plane (-1 = not yet)
    float lastThrottleAxis{-2.0f};
};
