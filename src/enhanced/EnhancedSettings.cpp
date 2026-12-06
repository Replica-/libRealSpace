#include "../strike_commander/precomp.h"
#include "EnhancedSettings.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include "../engine/EventManager.h"
#include "EnhancedEntity.h"
#include "EnhancedInput.h"
#include "EnhancedRenderer.h"
#include "../strike_commander/SCFlightOptions.h"

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

namespace enhanced {

namespace {
const char *CONFIG_PATH = "./assets/config.ini";

bool flag(Config &cfg, const char *section, const char *key, bool fallback) {
    std::string value = cfg.getString(section, key, fallback ? "1" : "0");
    return value == "1" || value == "true" || value == "TRUE" || value == "on";
}

int clampInt(int value, int low, int high) { return (std::min)(high, (std::max)(low, value)); }
}  // namespace

EnhancedSettings &EnhancedSettings::get() {
    static EnhancedSettings settings;
    return settings;
}

const char *EnhancedSettings::throttleRangeName(int range) {
    static const char *names[4] = {"AUTO", "WHOLE AXIS", "UPPER HALF", "LOWER HALF"};
    return names[(range % 4 + 4) % 4];
}

bool EnhancedSettings::throttleLever(float &fraction) {
    const std::vector<InputBinding> *bindings = InputActionSystem::getInstance().getBindings(ACTION_THROTTLE_AXIS);
    if (bindings == nullptr) {
        return false;
    }
    bool found = false;
    float value = 0.0f;
    for (const InputBinding &b : *bindings) {
        const int index = b.deviceId >= 0 ? b.deviceId : 0;
        if (b.type == InputType::JOYSTICK_AXIS && index < SDL_NumJoysticks()) {
            SDL_Joystick *joy = SDL_JoystickFromInstanceID(SDL_JoystickGetDeviceInstanceID(index));
            if (joy != nullptr) {
                value = (float)SDL_JoystickGetAxis(joy, b.code) / 32767.0f * b.scale;
                found = true;
                break;
            }
        } else if (b.type == InputType::GAMEPAD_AXIS) {
            value = EventManager::getInstance().getGamepadAxisValue(index, (SDL_GameControllerAxis)b.code) * b.scale;
            found = true;
            break;
        }
    }
    if (!found) {
        return false;
    }
    value = (std::min)(1.0f, (std::max)(-1.0f, value));
    switch (this->throttleRange) {
    case 1:
        fraction = (value + 1.0f) * 0.5f;
        return true;
    case 2:
        fraction = (std::max)(0.0f, value);
        return true;
    case 3:
        fraction = (std::min)(1.0f, value + 1.0f);
        return true;
    default:
        // auto: map the travel seen so far; until it covers a quarter of the axis the lever is not trusted
        this->autoMin = (std::min)(this->autoMin, value);
        this->autoMax = (std::max)(this->autoMax, value);
        if (this->autoMax - this->autoMin < 0.5f) {
            return false;
        }
        fraction = (value - this->autoMin) / (this->autoMax - this->autoMin);
        return true;
    }
}

void EnhancedSettings::load() {
    Config &cfg = Config::getInstance();
    this->fullscreen = flag(cfg, "Window", "fullscreen", true);
    this->vsync = flag(cfg, "Video", "vsync", true);
    this->msaaOn = flag(cfg, "Video", "msaa_on", true);
    this->msaaSamples = cfg.getInt("Video", "msaa", 0);
    this->showFps = flag(cfg, "Video", "show_fps", false);
    this->scanlines = flag(cfg, "Video", "fx_scanlines", false);
    this->fxaa = flag(cfg, "Video", "fx_fxaa", false);
    this->clouds = flag(cfg, "Game", "clouds_enabled", true);
    const int cloudShading = cfg.getInt("Video", "cloud_shading", 0);
    this->litClouds = cloudShading > 0;
    this->cloudStrength = cloudShading > 0 ? cloudShading : 70;
    this->fog = flag(cfg, "Game", "show_fog", true);
    this->viewDistance = clampInt(cfg.getInt("Game", "max_view_distance", 160000), 20000, 640000);
    const int waves = cfg.getInt("Video", "water_waves", 0);
    this->water = waves > 0 || flag(cfg, "Video", "water_splash", false);
    this->waveStrength = waves > 0 ? waves : 25;
    const int detail = cfg.getInt("Video", "terrain_detail", 0);
    this->terrainDetail = detail > 0;
    this->detailStrength = detail > 0 ? detail : 25;
    const int runway = cfg.getInt("Video", "runway_texture", 0);
    this->hdRunway = runway >= 128;
    this->runwaySize = runway >= 128 ? runway : 2048;
    this->cockpit3d = cfg.getString("Video", "cockpit", "2d") == "3d";
    this->cockpitFov = clampInt(atoi(cfg.getString("Video", "cockpit_fov", "45").c_str()), 30, 100);
    this->hdModel = cfg.getString("Video", "enhanced_f16_model", "1") != "0";
    this->gEffects = flag(cfg, "Video", "g_effects", false);
    this->musicVolume = clampInt(cfg.getInt("Sound", "music_volume", 100), 0, 100);
    this->effectsVolume = clampInt(cfg.getInt("Sound", "effects_volume", 100), 0, 100);
    this->engineVolume = clampInt(cfg.getInt("Sound", "engine_volume", 100), 0, 128);
    this->difficulty = clampInt(cfg.getInt("Gameplay", "difficulty", 0), 0, 2);
    this->infiniteAmmo = flag(cfg, "Gameplay", "infinite_ammo", false);
    this->cameraOrbit = flag(cfg, "Video", "camera_mouse_orbit", true);
    this->cameraInvertY = flag(cfg, "Video", "camera_mouse_invert_y", true);
    this->invertPitchAxis = flag(cfg, "Input", "invert_pitch_axis", false);
    this->throttleRange = clampInt(cfg.getInt("Input", "throttle_range", 0), 0, 3);

    // The original game's graphics at their highest: there are no options for them any more, whatever config.ini holds.
    // The remake's own HD additions (HD F-16 model with its thrust flame, HD runways, terrain detail, water waves, lit clouds,
    // 3D cockpit) are all off.
    this->vsync = true;
    this->msaaOn = true;
    this->msaaSamples = 8;
    this->showFps = false;
    this->scanlines = false;
    this->fxaa = false;
    this->clouds = true;
    this->litClouds = false;
    this->fog = true;
    this->viewDistance = 160000;
    this->water = false;
    this->terrainDetail = false;
    this->hdRunway = false;
    this->cockpit3d = false;
    this->hdModel = false;
    // one unlimited ammunition switch: the game's own option (OPTIONS menu, GAMEPLAY) and the older [Gameplay] key are the same
    this->infiniteAmmo = this->infiniteAmmo || SCGameOptions::get(SCGameOptions::UNLIMITED_AMMO);
    SCGameOptions::set(SCGameOptions::UNLIMITED_AMMO, this->infiniteAmmo);
}

void EnhancedSettings::save() const {
    Config &cfg = Config::getInstance();
    auto onOff = [](bool v) { return std::string(v ? "1" : "0"); };
    cfg.setString("Window", "fullscreen", this->fullscreen ? "true" : "false");
    cfg.setString("Video", "vsync", onOff(this->vsync));
    cfg.setString("Video", "msaa_on", onOff(this->msaaOn));
    cfg.setString("Video", "msaa", std::to_string(this->msaaSamples));
    cfg.setString("Video", "show_fps", onOff(this->showFps));
    cfg.setString("Video", "fx_scanlines", this->scanlines ? "true" : "false");
    cfg.setString("Video", "fx_fxaa", this->fxaa ? "true" : "false");
    cfg.setString("Game", "clouds_enabled", this->clouds ? "true" : "false");
    cfg.setString("Video", "cloud_shading", std::to_string(this->litClouds ? this->cloudStrength : 0));
    cfg.setString("Game", "show_fog", this->fog ? "true" : "false");
    cfg.setString("Game", "max_view_distance", std::to_string(this->viewDistance));
    cfg.setString("Video", "water_splash", onOff(this->water));
    cfg.setString("Video", "water_waves", std::to_string(this->water ? this->waveStrength : 0));
    cfg.setString("Video", "terrain_detail", std::to_string(this->terrainDetail ? this->detailStrength : 0));
    cfg.setString("Video", "runway_texture", std::to_string(this->hdRunway ? this->runwaySize : 0));
    cfg.setString("Video", "cockpit", this->cockpit3d ? "3d" : "2d");
    cfg.setString("Video", "cockpit_fov", std::to_string(this->cockpitFov));
    cfg.setString("Video", "enhanced_f16_model", onOff(this->hdModel));
    cfg.setString("Video", "g_effects", onOff(this->gEffects));
    cfg.setString("Video", "camera_mouse_orbit", onOff(this->cameraOrbit));
    cfg.setString("Video", "camera_mouse_invert_y", onOff(this->cameraInvertY));
    cfg.setString("Sound", "music_volume", std::to_string(this->musicVolume));
    cfg.setString("Sound", "effects_volume", std::to_string(this->effectsVolume));
    cfg.setString("Sound", "engine_volume", std::to_string(this->engineVolume));
    cfg.setString("Gameplay", "difficulty", std::to_string(this->difficulty));
    cfg.setString("Gameplay", "infinite_ammo", onOff(this->infiniteAmmo));
    cfg.setString("Input", "invert_pitch_axis", onOff(this->invertPitchAxis));
    cfg.setString("Input", "throttle_range", std::to_string(this->throttleRange));
    static bool backedUp = false;
    if (!backedUp) {
        backedUp = true;
        std::ifstream in(CONFIG_PATH, std::ios::binary);
        std::ofstream out("./assets/config.ini.bak", std::ios::binary);
        out << in.rdbuf();
    }
    cfg.save(CONFIG_PATH);
}

void EnhancedSettings::apply() const {
    SCRenderer &renderer = SCRenderer::getInstance();
    renderer.show_clouds = this->clouds;
    renderer.show_fog = this->fog;
    renderer.max_view_distance = this->viewDistance;
    renderer.water_waves = this->water ? this->waveStrength : 0;
    renderer.terrain_detail = this->terrainDetail ? this->detailStrength : 0;
    EnhancedRenderer *enhancedRenderer = dynamic_cast<EnhancedRenderer *>(&renderer);
    if (enhancedRenderer != nullptr) {
        enhancedRenderer->cloud_shading = this->litClouds ? this->cloudStrength : 0;
        enhancedRenderer->runway_texture = this->hdRunway ? this->runwaySize : 0;
    }
    EnhancedEntity::setReplacementsActive(this->hdModel);

    RSScreen &screen = RSScreen::getInstance();
    screen.fx_scanlines = this->scanlines;
    screen.fx_fxaa = this->fxaa;
    int samples = 0;
    SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &samples);
    if (samples > 1) {
        if (this->msaaOn) {
            glEnable(GL_MULTISAMPLE);
        } else {
            glDisable(GL_MULTISAMPLE);
        }
    }
    SDL_GL_SetSwapInterval(this->vsync ? 1 : 0);

    SDL_Window *window = screen.getSDLWindow();
    if (window != nullptr) {
        const bool isFullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
        if (isFullscreen != this->fullscreen) {
            SDL_SetWindowFullscreen(window, this->fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            if (!this->fullscreen) {
                // back to a window: three quarters of the desktop, centered (not a borderless desktop-sized window)
                SDL_DisplayMode mode;
                if (SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) == 0) {
                    SDL_SetWindowSize(window, mode.w * 3 / 4, mode.h * 3 / 4);
                    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                }
            }
            int drawableW = 0;
            int drawableH = 0;
            SDL_GL_GetDrawableSize(window, &drawableW, &drawableH);
            if (drawableW > 0 && drawableH > 0) {
                screen.width = drawableW;
                screen.height = drawableH;
            }
            SDL_GetWindowSize(window, &screen.logical_width, &screen.logical_height);
            screen.openScreen();
        }
    }

    RSMixer &mixer = RSMixer::getInstance();
    mixer.setVolume(this->musicVolume * MIX_MAX_VOLUME / 100, -1);
    Mix_MasterVolume(this->effectsVolume * MIX_MAX_VOLUME / 100);
}

}  // namespace enhanced
