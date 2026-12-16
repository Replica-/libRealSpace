#include "precomp.h"
#include <string>

void RSSound::init() {
    if (initialized) return;
    initialized = true;
    TreEntry *tre = Assets.GetEntryByName(Assets.intel_root_path + "SPEECH.PAK");
    if (tre != nullptr) {
        PakArchive *pak = new PakArchive();
        pak->InitFromRAM("SPEECH.PAK", tre->data, tre->size);
        if (pak->IsReady()) {
            for (size_t i = 0; i < pak->GetNumEntries(); ++i) {
                PakEntry *entry = pak->GetEntry(i);
                
                if (entry != nullptr) {
                    InGameVoice *voice = new InGameVoice();
                    voice->id = i;
                    PakArchive *subPak = new PakArchive();
                    std::string subPakName = "voice"+std::to_string(i);
                    subPak->InitFromRAM(subPakName.c_str(), entry->data, entry->size);
                    for (size_t j = 0; j < subPak->GetNumEntries(); ++j) {
                        PakEntry *subEntry = subPak->GetEntry(j);
                        if (subEntry != nullptr) {
                            MemSound *mem_sound = new MemSound();
                            mem_sound->data = subEntry->data;
                            mem_sound->size = subEntry->size;
                            mem_sound->id = j; // Assign an ID based on the entry index
                            voice->messages[mem_sound->id] = mem_sound;
                        }
                    }
                    delete subPak;
                    inGameVoices[voice->id] = voice;                   
                }
            }
        }
    }
    
    tre = Assets.GetEntryByName(Assets.sound_root_path + "DSOUNDFX.PAK");
    if (tre != nullptr) {
        PakArchive *pak = new PakArchive();
        pak->InitFromRAM("DSOUNDFX.PAK", tre->data, tre->size);
        if (pak->IsReady()) {
            for (size_t i = 0; i < pak->GetNumEntries(); ++i) {
                PakEntry *entry = pak->GetEntry(i);
                PakArchive *subPak = new PakArchive();
                std::string subPakName = "soundfx"+std::to_string(i);
                subPak->InitFromRAM(subPakName.c_str(), entry->data, entry->size);
                if (subPak->IsReady()) {
                    for (size_t j = 0; j < subPak->GetNumEntries(); ++j) {
                        PakEntry *subEntry = subPak->GetEntry(j);
                        if (subEntry != nullptr) {
                            MemSound *mem_sound = new MemSound();
                            mem_sound->data = subEntry->data;
                            mem_sound->size = subEntry->size;
                            mem_sound->id = j; // Assign an ID based on the entry index
                            sounds.push_back(mem_sound);
                        }
                    }
                }
            }
        }
    }
    // Cockpit voice warnings (STRIKE.EXE sub_15155): DATA\COCKPITS\BETTY.PAK holds one PAK of three VOC clips,
    // played as entry 0, clip n.
    tre = Assets.GetEntryByName("..\\..\\DATA\\COCKPITS\\BETTY.PAK");
    if (tre != nullptr) {
        PakArchive *pak = new PakArchive();
        pak->InitFromRAM("BETTY.PAK", tre->data, tre->size);
        if (pak->IsReady() && pak->GetNumEntries() > 0 && pak->GetEntry(0) != nullptr) {
            PakArchive *subPak = new PakArchive();
            subPak->InitFromRAM("betty0", pak->GetEntry(0)->data, pak->GetEntry(0)->size);
            if (subPak->IsReady()) {
                for (size_t j = 0; j < subPak->GetNumEntries(); ++j) {
                    PakEntry *subEntry = subPak->GetEntry(j);
                    if (subEntry != nullptr) {
                        MemSound *mem_sound = new MemSound();
                        mem_sound->data = subEntry->data;
                        mem_sound->size = subEntry->size;
                        mem_sound->id = (uint8_t) j;
                        this->betty.push_back(mem_sound);
                    }
                }
            }
            delete subPak;
        }
    }
    this->initEffects();
}

// Strike Commander : l'effet n (jusqu'à GUN_HIT) est le n-ième son de DSOUNDFX.PAK mis à plat ; le joueur touché et la chute dans l'eau
// reprennent l'impact et l'explosion.
void RSSound::initEffects() {
    for (size_t i = 0; i < this->sounds.size() && i <= SoundEffectIds::GUN_HIT; i++) {
        this->effects[(int)i].push_back(this->sounds[i]);
    }
    if (this->sounds.size() > SoundEffectIds::GUN_IMPACT_1) {
        this->effects[SoundEffectIds::PLAYER_HIT].push_back(this->sounds[SoundEffectIds::GUN_IMPACT_1]);
        this->effects[SoundEffectIds::WATER_SPLASH].push_back(this->sounds[SoundEffectIds::EXPLOSION_1]);
    }
    this->fx_effects[SoundEffectIds::GUN_FIRE] = 2;
    // GOG's take table, as the running game holds it (GAUNTLET, DS:D4F2, 24 entries of slot / flags; flag 4 = far
    // take): bomb release 8 (clip 0 far, 1 near), explosion 3 (2 far, 3 and 4 near), clips 5-9 never (the remake's
    // EXPLOSION_4 and missile launch clips), aircraft gun hits 10 (10-12), the player hit 9 (13-15), fly-by 11 (16
    // and 17 far, 18 near), gear up 4 (19), down 5 (20), touchdown 12 (21), 22 never, 23 slot 13 (flags 3)
    static const uint8_t take_slot[24] = {8, 8, 3, 3, 3, 255, 255, 255, 255, 255, 10, 10,
                                          10, 9, 9, 9, 11, 11, 11, 4, 5, 12, 255, 13};
    static const bool take_far[24] = {true, false, true, false, false, false, true, false, true, false, false, false,
                                      false, false, false, false, true, true, false, false, false, false, false, false};
    this->gog_take_slot.assign(take_slot, take_slot + 24);
    this->gog_take_far.assign(take_far, take_far + 24);
    // fly-by of another aircraft near the camera (sub_59B10 plays slot 0Bh): the digitized set has three takes,
    // clips 16..18, one picked at random for each pass
    if (this->sounds.size() > SoundEffectIds::PLANE_PASS_BY_3) {
        this->effects[SoundEffectIds::PLANE_PASS_BY_1].push_back(this->sounds[SoundEffectIds::PLANE_PASS_BY_2]);
        this->effects[SoundEffectIds::PLANE_PASS_BY_1].push_back(this->sounds[SoundEffectIds::PLANE_PASS_BY_3]);
    }
    this->fx_effects[SoundEffectIds::PLANE_PASS_BY_1] = 11;
    // the player's touchdown (sub_9D910 -> slot 0Ch)
    this->fx_effects[SoundEffectIds::TOUCH_DOWN] = 12;
    // STRIKE.EXE loads SOUND\SOUNDFX.ADL / .ROL (sub_AB592: 14 sequences, entry i in slot i) and plays an effect by
    // its slot (sub_59902), so effect n is sequence n. The seeker tones are effects 6 and 7 (sub_15FD3); they have no
    // digitized clip, so they always use the sequence.
    this->fx_effects[SoundEffectIds::SEEKER_SEARCH] = 6;
    this->fx_effects[SoundEffectIds::SEEKER_LOCK] = 7;
}

// Numéro de la séquence XMIDI de l'effet ; -1 si le jeu n'en a pas.
int RSSound::fxEffect(SoundEffectIds id) {
    auto found = this->fx_effects.find(id);
    if (found == this->fx_effects.end()) {
        return -1;
    }
    return found->second;
}

// Un des sons de l'effet, tiré au hasard quand il y en a plusieurs ; nul si le jeu n'en a pas.
MemSound *RSSound::gogTake(int slot, float distance) {
    bool want_far = distance > 1000.0f;
    std::vector<size_t> found;
    for (size_t i = 0; i < this->gog_take_slot.size() && i < this->sounds.size(); i++) {
        if (this->gog_take_slot[i] == slot && this->gog_take_far[i] == want_far) {
            found.push_back(i);
        }
    }
    if (found.empty()) {
        return nullptr;
    }
    return this->sounds[found[(size_t) std::rand() % found.size()]];
}

MemSound *RSSound::effect(SoundEffectIds id) {
    auto found = this->effects.find(id);
    if (found == this->effects.end() || found->second.empty()) {
        return nullptr;
    }
    return found->second[std::rand() % found->second.size()];
}
