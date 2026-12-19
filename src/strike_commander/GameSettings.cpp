#include "precomp.h"
#include "GameSettings.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include "../engine/EventManager.h"
#include "GameInput.h"
#include "SCFlightOptions.h"

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

namespace gamemenu {

namespace {
const char *CONFIG_PATH = "./assets/config.ini";

bool flag(Config &cfg, const char *section, const char *key, bool fallback) {
    std::string value = cfg.getString(section, key, fallback ? "1" : "0");
    return value == "1" || value == "true" || value == "TRUE" || value == "on";
}

int clampInt(int value, int low, int high) { return (std::min)(high, (std::max)(low, value)); }
}  // namespace

GameSettings &GameSettings::get() {
    static GameSettings settings;
    return settings;
}

const char *GameSettings::throttleRangeName(int range) {
    static const char *names[4] = {"AUTO", "WHOLE AXIS", "UPPER HALF", "LOWER HALF"};
    return names[(range % 4 + 4) % 4];
}

bool GameSettings::throttleLever(float &fraction) {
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

void GameSettings::load() {
    Config &cfg = Config::getInstance();
    this->fullscreen = flag(cfg, "Window", "fullscreen", true);
    this->musicVolume = clampInt(cfg.getInt("Sound", "music_volume", 100), 0, 100);
    this->effectsVolume = clampInt(cfg.getInt("Sound", "effects_volume", 100), 0, 100);
    this->engineVolume = clampInt(cfg.getInt("Sound", "engine_volume", 100), 0, 128);
    this->invertPitchAxis = flag(cfg, "Input", "invert_pitch_axis", false);
    this->throttleRange = clampInt(cfg.getInt("Input", "throttle_range", 0), 0, 3);
    // one unlimited ammunition switch: the game's own option (OPTIONS menu, GAMEPLAY) and the older [Gameplay] key are the same
    // on by default; applies to the guns only (not missiles or bombs)
    this->infiniteAmmo = flag(cfg, "Gameplay", "infinite_ammo", true);
    SCGameOptions::set(SCGameOptions::UNLIMITED_AMMO, this->infiniteAmmo);
}

void GameSettings::save() const {
    Config &cfg = Config::getInstance();
    auto onOff = [](bool v) { return std::string(v ? "1" : "0"); };
    cfg.setString("Window", "fullscreen", this->fullscreen ? "true" : "false");
    cfg.setString("Sound", "music_volume", std::to_string(this->musicVolume));
    cfg.setString("Sound", "effects_volume", std::to_string(this->effectsVolume));
    cfg.setString("Sound", "engine_volume", std::to_string(this->engineVolume));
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

void GameSettings::apply() const {
    // The original graphics at their highest, whatever config.ini holds: fog on, no clouds (the original has none), no terrain detail texture or
    // water waves (the renderer reads those keys at start), the original's longest view distance, vsync, 8x MSAA if the
    // window has it.
    SCRenderer &renderer = SCRenderer::getInstance();
    renderer.show_clouds = false; // the original has no clouds: the remake's random puffs are not in the game files
    renderer.show_fog = true;
    renderer.max_view_distance = 160000;
    renderer.water_waves = 0;
    renderer.terrain_detail = 0;

    RSScreen &screen = RSScreen::getInstance();
    screen.fx_scanlines = false;
    screen.fx_fxaa = false;
    int samples = 0;
    SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &samples);
    if (samples > 1) {
        glEnable(GL_MULTISAMPLE);
    }
    SDL_GL_SetSwapInterval(1);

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
                RSVGA::getInstance().setSize(drawableW, drawableH);
            }
            SDL_GetWindowSize(window, &screen.logical_width, &screen.logical_height);
            screen.openScreen();
        }
    }

    RSMixer &mixer = RSMixer::getInstance();
    mixer.setVolume(this->musicVolume * MIX_MAX_VOLUME / 100, -1);
    Mix_MasterVolume(this->effectsVolume * MIX_MAX_VOLUME / 100);
}

}  // namespace gamemenu
