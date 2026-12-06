#pragma once
#include <string>

namespace gamemenu {

/**
 * The settings of the ESC options menu that are not the game's own flight options (SCGameOptions): window mode, sound
 * volumes, unlimited ammunition, the joystick pitch inversion and the throttle axis range. Read from config.ini at start
 * (load), pushed to the window and the mixer by apply, and written back by save. The graphics have no settings: the
 * original graphics are always at their highest detail.
 */
class GameSettings {
public:
    static GameSettings &get();

    bool fullscreen{false};

    // sound, 0..100
    int musicVolume{100};
    int effectsVolume{100};
    int engineVolume{100}; // 0..128 like [Sound] engine_volume

    bool infiniteAmmo{false};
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
    /** Pushes the settings to window and mixer. */
    void apply() const;

private:
    GameSettings() = default;
    float autoMin{2.0f}; // ends of the travel seen so far (auto range)
    float autoMax{-2.0f};
};

}  // namespace gamemenu
