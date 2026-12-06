#pragma once
#include <string>

namespace enhanced {

/**
 * All switches of the ESC options menu in one place. They are read from config.ini at start, changed by the menu and
 * written back at once. apply() pushes the ones that live outside a mission (renderer, window, sound) to the engine; the
 * flight activity (EnhancedStrike) reads the mission ones every frame, so a change shows at once wherever ESC was pressed.
 */
struct EnhancedSettings {
    static EnhancedSettings &get();

    // graphics
    bool fullscreen{false};
    bool vsync{true};
    bool msaaOn{true};
    int msaaSamples{0}; // takes effect after a restart
    bool showFps{false};
    bool scanlines{false};
    bool fxaa{false};
    bool clouds{true};
    bool litClouds{false};
    int cloudStrength{70};
    bool fog{true};
    int viewDistance{160000};
    bool water{false};
    int waveStrength{25};
    bool terrainDetail{false};
    int detailStrength{25};
    bool hdRunway{false};
    int runwaySize{2048};
    bool cockpit3d{false};
    int cockpitFov{45};
    bool hdModel{true};
    bool gEffects{false};

    // sound, 0..100
    int musicVolume{100};
    int effectsVolume{100};
    int engineVolume{100}; // 0..128 like [Sound] engine_volume

    // gameplay
    int difficulty{0}; // 0 = enemy pilots as in the files, 1 = half, 2 = quarter skill (next mission)
    bool infiniteAmmo{false};
    bool cameraOrbit{true};
    bool cameraInvertY{true};
    bool invertPitchAxis{false};
    // how the throttle axis travel maps to idle..full: 0 auto (learns the ends while it moves), 1 whole axis (-1..1),
    // 2 upper half (0..1), 3 lower half (-1..0)
    int throttleRange{0};
    static const char *throttleRangeName(int range);

    /**
     * Position of the throttle lever bound in CONTROLS, 0 = idle .. 1 = full, from the raw axis (no dead zone in the middle).
     * False if no throttle axis is bound, or (auto range) the lever has not been moved over enough of its travel yet.
     */
    bool throttleLever(float &fraction);

    void load();
    void save() const;
    /** Pushes the global switches to renderer, screen, window and mixer. */
    void apply() const;

private:
    EnhancedSettings() = default;
    float autoMin{2.0f}; // ends of the travel seen so far (auto range)
    float autoMax{-2.0f};
};

}  // namespace enhanced
