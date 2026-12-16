#pragma once
#include "precomp.h"
#include <cstdint>
#include <vector>
#include <unordered_map>

// Effets que le jeu veut jouer ; chaque jeu associe à chacun ses sons (RSSound::initEffects).
enum SoundEffectIds {
    MK82_DROP = 0,
    MK20_DROP = 1,
    EXPLOSION_1 = 2,
    EXPLOSION_2 = 3,
    EXPLOSION_3 = 4,
    EXPLOSION_4 = 5,
    AIM9_SHOOT = 6,
    AIM120_SHOOT = 7,
    POD_SHOOT = 8,
    MAVERICK_SHOOT = 9,
    GUN_IMPACT_1 = 10,
    GUN_IMPACT_2 = 11,
    GUN_IMPACT_3 = 12,
    GUN_IMPACT_4 = 13,
    GUN_IMPACT_5 = 14,
    GUN_IMPACT_6 = 15,
    PLANE_PASS_BY_1 = 16,
    PLANE_PASS_BY_2 = 17,
    PLANE_PASS_BY_3 = 18,
    GEARS_UP = 19,
    GEARS_DOWN = 20,
    TOUCH_DOWN = 21,
    ENGINE_MIL = 23,
    ENGINE_AFB = 24,
    ENGINE_START_MIL = 25,
    ENGINE_START_AFB = 26,
    ENGINE_SHUT_DOWN = 27,
    ENGINE_MIL_TO_AFB = 28, // GOG 6865:0564 plays it from MIL when the throttle reaches the afterburner
    ENGINE_AFB_SHUT_DOWN = 29,
    ENGINE_AFB_TO_MIL = 30,
    GUN_HIT = 31,
    PLAYER_HIT = 32,
    WATER_SPLASH = 33,
    GUN_FIRE = 34,
    TURRET_FIRE = 35,
    // AIM-9 seeker tones (STRIKE.EXE sub_15FD3 tail): SOUNDFX.ADL sequences 6 (search) and 7 (lock)
    SEEKER_SEARCH = 36,
    SEEKER_LOCK = 37
};

struct MemSound {
    uint8_t *data;
    size_t size;
    uint8_t id{0};
};
struct InGameVoice {
    std::unordered_map<uint8_t, MemSound *> messages;
    uint8_t id{0};
};

class RSSound {
private:
    AssetManager &Assets = AssetManager::instance();
    inline static std::unique_ptr<RSSound> s_instance{};
    bool initialized{false};
public:
    std::unordered_map<uint8_t, InGameVoice *> inGameVoices;
    std::vector<MemSound *> sounds;
    std::vector<MemSound *> betty; // DATA\COCKPITS\BETTY.PAK voice warnings, clips 0..2
    std::unordered_map<int, std::vector<MemSound *>> effects;
    // Effets joués en séquence XMIDI (SOUNDFX.ADL) : numéro de la séquence de chaque effet.
    std::unordered_map<int, int> fx_effects;
    virtual ~RSSound() = default;
    void init();
    MemSound *effect(SoundEffectIds id);
    // GOG's digitized take table (DS:D4F2, its handle DS:3A37; read from the running game): clip i of DSOUNDFX plays
    // for slot gog_take_slot[i] (255: never), as a take for distances over 1000 m when gog_take_far[i]. Empty for a
    // game without one (Tactical Operations keeps the per-effect clips).
    std::vector<uint8_t> gog_take_slot;
    std::vector<bool> gog_take_far;
    // 6865:0139: a random take of the slot among those of the distance's kind (far over 1000 m), nul if none
    MemSound *gogTake(int slot, float distance);
    // the n-th digitized clip itself (nul if the game has none)
    MemSound *clip(SoundEffectIds id) { return (size_t) id < this->sounds.size() ? this->sounds[(size_t) id] : nullptr; }
    int fxEffect(SoundEffectIds id);
    static RSSound& getInstance() {
        if (!RSSound::hasInstance()) {
            RSSound::setInstance(std::make_unique<RSSound>());
        }
        RSSound& instance = RSSound::instance();
        return instance;
    };
    static RSSound& instance() {
        return *s_instance;
    }
    static void setInstance(std::unique_ptr<RSSound> inst) {
        s_instance = std::move(inst);
    }
    static bool hasInstance() { return (bool)s_instance; }

protected:
    virtual void initEffects();

};