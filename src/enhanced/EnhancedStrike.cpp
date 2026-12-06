#include "../strike_commander/precomp.h"
#include "EnhancedStrike.h"
#include "EnhancedMission.h"
#include "EnhancedVirtualCockpit.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include "../engine/EventManager.h"
#include <fstream>
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif
#include "EnhancedEntity.h"
#include "../engine/SCRenderer.h"
#include "EnhancedRenderer.h"
#include "../realspace/RSEntity.h"
#include "../realspace/RSMission.h"
#include "../strike_commander/SCPlane.h"
#include "EnhancedInput.h"
#include "EnhancedSettings.h"

using namespace enhanced;

SCCockpit *EnhancedStrike::createCockpit() {
    return new EnhancedCockpit();
}

SCVirtualCockpit *EnhancedStrike::createVirtualCockpit(SCCockpit *cockpit) {
    return new EnhancedVirtualCockpit(
        cockpit, cockpit->is_f16_cockpit ? SCJetVirtualCockpit::f16Layout() : SCJetVirtualCockpit::f22Layout());
}

SCMission *EnhancedStrike::createMission(char const *missionName) {
    return new EnhancedMission(missionName, &object_cache);
}

const size_t EnhancedStrike::SMOKE_POINTS = 17;
const float EnhancedStrike::SMOKE_MIN_DAMAGE = 0.2f;
const float EnhancedStrike::FIRE_MIN_DAMAGE = 0.7f;

float EnhancedStrike::damageLevel(SCPlane *plane) const {
    float total = 0.0f;
    float lost = 0.0f;
    for (const auto &sys : plane->object->entity->sysm) {
        auto health = plane->system_health.find(sys.first);
        if (health == plane->system_health.end()) {
            continue;
        }
        for (const auto &sub : sys.second) {
            auto current = health->second.find(sub.first);
            if (current == health->second.end() || sub.second == 0) {
                continue;
            }
            total += (float)sub.second;
            lost += (float)(sub.second - std::min<uint16_t>(sub.second, current->second));
        }
    }
    return total > 0.0f ? (std::min)(1.0f, lost / total) : 0.0f;
}

// Same composition as SCRenderer::drawModelWithChilds: translate * yaw * pitch * roll
Mat4 EnhancedStrike::modelMatrix(SCPlane *plane, Vector3D position) const {
    Mat4 model;
    glPushMatrix();
    glLoadIdentity();
    glTranslatef(position.x, position.y, position.z);
    glRotatef((plane->yaw + 900.0f) / 10.0f, 0.0f, 1.0f, 0.0f);
    glRotatef(plane->pitch / 10.0f, 0.0f, 0.0f, 1.0f);
    glRotatef(-plane->roll / 10.0f, 1.0f, 0.0f, 0.0f);
    glGetFloatv(GL_MODELVIEW_MATRIX, model.m);
    glPopMatrix();
    return model;
}

void EnhancedStrike::forgetOldTrails(float now) {
    for (auto it = this->smoke.begin(); it != this->smoke.end();) {
        if (now - it->second.lastSeen > 6.0f) {
            it = this->smoke.erase(it);
        } else {
            ++it;
        }
    }
}

// The original only smokes destroyed aircraft; here damaged ones leave a trail too, burning when badly hit.
void EnhancedStrike::updateSmoke(SCPlane *plane, Vector3D position, float now, const float *view) {
    const float damage = plane->object->alive ? this->damageLevel(plane) : 0.0f;
    SmokeTrail &trail = this->smoke[plane];
    trail.lastSeen = now;
    const bool emitting = damage >= SMOKE_MIN_DAMAGE && !plane->crached;
    int stage = 0;
    if (emitting) {
        stage = damage >= FIRE_MIN_DAMAGE ? 2 : 1;
    }
    if (stage != trail.stage) {
        printf("[enhanced] smoke %p: %s (damage %.2f)\n", (const void *)plane, stage == 2 ? "fire" : stage == 1 ? "smoke" : "off", damage);
        trail.stage = stage;
    }
    if (now - trail.lastSample >= 1.0f / 30.0f) {
        trail.lastSample = now;
        if (emitting) {
            const Vector3D &p = position;
            if (!trail.points.empty() && (trail.points.front() - p).Length() > 60.0f) {
                trail.points.clear();
            }
            trail.points.insert(trail.points.begin(), p);
            if (trail.points.size() > SMOKE_POINTS) {
                trail.points.pop_back();
            }
        } else if (!trail.points.empty()) {
            trail.points.pop_back();
        }
    }
    if (emitting) {
        this->damageSmoke.draw(trail.points, damage, damage >= FIRE_MIN_DAMAGE, view);
    } else {
        this->damageSmoke.draw(trail.points, SMOKE_MIN_DAMAGE, false, view);
    }
}

void EnhancedStrike::afterPlaneRendered(SCPlane *plane, Vector3D position, int thrust) {
    if (plane->object == nullptr || plane->object->entity == nullptr) {
        return;
    }
    RSEntity *entity = plane->object->entity;
    const float now = effectTime();
    float view[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, view);
    const Mat4 model = this->modelMatrix(plane, position);

    this->forgetOldTrails(now);
    if (EnhancedSettings::get().hdModel && plane->object->alive && !entity->chld.empty()) {
        Vector3D nozzle(entity->chld[0]->z, entity->chld[0]->y, entity->chld[0]->x);
        this->exhaust.draw(plane, model, nozzle, thrust, view);
    }
    this->vortices.draw(plane, entity, model, view, plane->g_load);
    if (this->waterSplashEnabled && !this->splashDrawnThisFrame) {
        this->splashDrawnThisFrame = true;
        this->waterSplash.draw(view);
    }
    this->updateSmoke(plane, position, now, view);
}

void EnhancedStrike::init() {
    SCStrike::init();
    Config &cfg = Config::getInstance();
    this->exhaust.strength = (std::min)(300, (std::max)(50, cfg.getInt("Video", "exhaust_strength", 100))) / 100.0f;
    this->orbitInit();
    this->gForce.configure((float)atof(cfg.getString("Video", "g_effects_threshold", "6").c_str()),
                           (float)atof(cfg.getString("Video", "g_effects_strength", "0.6").c_str()));
    // the switches themselves come from the options menu (EnhancedSettings), also while flying
    this->syncSettings();
    printf("[enhanced] cockpit: %s, fov %.0f, water %s, G effects %s, engine volume %d of 128\n",
           this->cockpit3d ? "3d" : "2d", this->cockpitFov, this->waterSplashEnabled ? "on" : "off",
           this->gEffectsEnabled ? "on" : "off", this->engineVolume);
    this->debugKeys = getenv("NEOSC_DEBUG_KEYS") != nullptr;
    printf("[enhanced] debug keys (F12 damage stages): %s\n", this->debugKeys ? "on" : "off (set NEOSC_DEBUG_KEYS=1)");
}

// F12 steps the player's aircraft through damage stages (repaired, light, heavy), never destroyed
void EnhancedStrike::debugDamage() {
    static const float remaining[3] = {1.0f, 0.65f, 0.25f};
    const bool down = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_F12] != 0;
    const bool pressed = down && !this->debugF12Down;
    this->debugF12Down = down;
    if (!pressed) {
        return;
    }
    this->debugDamageStage = (this->debugDamageStage + 1) % 3;
    const float keep = remaining[this->debugDamageStage];
    for (auto &sys : this->player_plane->object->entity->sysm) {
        for (auto &sub : sys.second) {
            this->player_plane->system_health[sys.first][sub.first] = (uint16_t)(sub.second * keep);
        }
    }
    if (keep >= 1.0f) {
        this->player_plane->damaged_smoking = false;
    }
    printf("[enhanced] debug damage stage %d (remaining health %.2f)\n", this->debugDamageStage, keep);
}

void EnhancedStrike::keyViewCockpit() {
    SCStrike::keyViewCockpit();
    this->cockpitKeyPressed = true;
}

// [Video] cockpit = 3d: the forward and the left/right/rear views use the 3D virtual cockpit with the head fixed in that
// direction (the mouse keeps flying the aircraft). The explicit cockpit key keeps the classic free mouse look.
void EnhancedStrike::updateCockpit3D() {
    const bool cockpitKey = this->cockpitKeyPressed;
    this->cockpitKeyPressed = false;
    if (!this->cockpit3d || this->cockpit == nullptr) {
        return;
    }
    if (cockpitKey) {
        this->cockpitLookFixed = false;
        return;
    }
    float yaw = -1.0f;
    switch (this->camera_mode) {
    case View::FRONT:
        yaw = 0.0f;
        break;
    case View::LEFT:
        yaw = 270.0f;
        break;
    case View::RIGHT:
        yaw = 90.0f;
        break;
    case View::REAR:
        yaw = 180.0f;
        break;
    default:
        break;
    }
    if (yaw >= 0.0f) {
        if (!this->cockpitLookFixed || this->cockpitLookYaw != yaw) {
            printf("[enhanced] 3D cockpit view, head yaw %.0f\n", yaw);
        }
        this->camera_mode = View::REAL;
        this->cockpit->is_3d_cockpit = true;
        this->cockpitLookFixed = true;
        this->cockpitLookYaw = yaw;
    } else if (this->camera_mode != View::REAL) {
        this->cockpitLookFixed = false;
    }
    if (this->camera_mode == View::REAL && this->cockpitLookFixed) {
        this->pilote_lookat.x = this->cockpitLookYaw;
        this->pilote_lookat.y = 0;
    }
}

void EnhancedStrike::afterInput() {
    this->syncSettings();
    const bool setupOpen = this->flight_options != nullptr && this->flight_options->is_open;
    if (!setupOpen) {
        this->applyJoystickAxes();
    }
    if (this->debugKeys) {
        this->debugDamage();
    }
    this->updateCockpit3D();
    this->orbitAfterInput(setupOpen);
}

void EnhancedStrike::syncSettings() {
    const EnhancedSettings &s = EnhancedSettings::get();
    if (this->cockpit3d && !s.cockpit3d) {
        this->cockpitLookFixed = false;
    }
    this->cockpit3d = s.cockpit3d;
    this->glassEnabled = s.cockpit3d;
    this->cockpitFov = (float)s.cockpitFov;
    this->waterSplashEnabled = s.water;
    this->gEffectsEnabled = s.gEffects;
    this->showFps = s.showFps;
    this->orbitEnabled = s.cameraOrbit;
    this->orbitInvertY = s.cameraInvertY;
    this->engineVolume = s.engineVolume;
    this->engine_channel_volume = s.engineVolume;
    // only when the switch changes, so the I key still toggles it during a flight
    if (this->player_plane != nullptr && this->appliedInfiniteAmmo != (s.infiniteAmmo ? 1 : 0)) {
        this->player_plane->infinite_ammo = s.infiniteAmmo;
        this->appliedInfiniteAmmo = s.infiniteAmmo ? 1 : 0;
    }
}

// Runs after SCStrike::checkKeyboard, so an axis that moves wins over the keys of the same frame.
void EnhancedStrike::applyJoystickAxes() {
    SCPlane *plane = this->player_plane;
    if (plane == nullptr || plane->crached || plane->ejected || this->autopilot || this->camera_mode == View::AUTO_PILOT) {
        return;
    }
    float lever = 0.0f;
    if (EnhancedSettings::get().throttleLever(lever)) {
        // lever 0..1 -> 10 (idle, like the idle key) .. 100 (full afterburner); only when it moves, so the keys still work
        if (std::fabs(lever - this->lastThrottleAxis) > 0.01f) {
            this->lastThrottleAxis = lever;
            const int target = (std::min)(100, (std::max)(10, (int)std::lround(10.0f + lever * 90.0f)));
            const int old = plane->GetThrottle();
            if (target != old) {
                if (old == 0 || (old < 60) != (target < 60)) {
                    this->setThrottlePreset(target); // also switches the engine sound (military / afterburner)
                } else {
                    plane->SetThrottle(target);
                }
                printf("[enhanced] throttle axis: lever %.2f -> throttle %d\n", lever, target);
            }
        }
    }
    const float rudder = m_keyboard->getActionValue(ACTION_RUDDER_AXIS);
    if (std::fabs(rudder) > 0.05f) {
        plane->rudder = rudder * 10.0f;
    }
    if (EnhancedSettings::get().invertPitchAxis) {
        const float ly = m_keyboard->getActionValue(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_LEFT_Y));
        if (std::fabs(ly) > 0.1f) {
            plane->control_stick_y = static_cast<int>(ly * (Screen->height / 2.5f));
        }
    }
}

void EnhancedStrike::afterCameraPlaced() {
    this->splashDrawnThisFrame = false;
    if (this->waterSplashEnabled) {
        this->waterSplash.scan(this->current_mission);
    }
    if (!this->zoom_cockpit && (this->camera_mode == View::REAL || this->camera_mode == View::CONTROLLER_LOOK ||
                                this->camera_mode == View::EYE_ON_TARGET)) {
        Renderer.camera.fovy = this->cockpitFov;
        Renderer.camera.update();
    }
    this->orbitAfterCameraPlaced();
}

void EnhancedStrike::afterCockpitSceneRendered() {
    if (this->player_plane == nullptr || this->player_plane->object == nullptr || this->player_plane->object->entity == nullptr) {
        return;
    }
    float view[16];
    float proj[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, view);
    glGetFloatv(GL_PROJECTION_MATRIX, proj);
    const Vector3D &light = SCRenderer::getInstance().object_light_direction;
    if (!this->glassEnabled) {
        return;
    }
    this->cockpitGlass.draw(view, proj, light, this->damageLevel(this->player_plane));
}

void EnhancedStrike::afterFrameRendered() {
    if (this->gEffectsEnabled) {
        // only in the first person views and while the pilot is on board
        const bool firstPerson = this->camera_mode == View::REAL || this->camera_mode == View::FRONT ||
                                 this->camera_mode == View::LEFT || this->camera_mode == View::RIGHT ||
                                 this->camera_mode == View::REAR;
        const bool onBoard = this->player_plane && !this->player_plane->crached && !this->player_plane->ejected;
        this->gForce.update(onBoard ? this->player_plane->g_load : 1.0f, firstPerson && onBoard);
        this->gForce.draw();
    }
    this->fpsFrames++;
    const uint32_t now = SDL_GetTicks();
    if (now - this->fpsStart >= 500) {
        this->fpsValue = this->fpsFrames * 1000.0f / (float)(now - this->fpsStart);
        this->fpsFrames = 0;
        this->fpsStart = now;
    }
    if (this->showFps && this->fpsValue > 0.0f && this->fpsUi.init()) {
        char text[48];
        snprintf(text, sizeof(text), "%d FPS  %d MS", (int)(this->fpsValue + 0.5f), (int)(1000.0f / this->fpsValue + 0.5f));
        this->fpsUi.hud(text);
    }
}
