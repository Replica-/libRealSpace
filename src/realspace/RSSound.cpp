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
MemSound *RSSound::effect(SoundEffectIds id) {
    auto found = this->effects.find(id);
    if (found == this->effects.end() || found->second.empty()) {
        return nullptr;
    }
    return found->second[std::rand() % found->second.size()];
}
