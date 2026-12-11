//
//  SCFlightOptions.cpp
//  libRealSpace
//
//  Panneau CONFIGURATION du vol (ALT+O) : écrans, boutons et navigation (SCFlightOptions.h).
//

#include "precomp.h"

namespace {
struct OptionInfo {
    const char *section;
    const char *key;
    int default_value; // OPTDFLT.CFG
};
const OptionInfo OPTION_INFO[SCGameOptions::COUNT] = {
    {"Options", "stalls", 1},
    {"Gameplay", "easy_landings", 0},
    {"Options", "midair_collisions", 0},
    {"Options", "show_weapons", 1}, // OPTDFLT.CFG has 0; on by default here at the user's request
    {"Options", "unlimited_ammo", 0},
    {"Options", "easy_gun_hits", 0},
    {"Options", "smart_targeting", 0},
    {"Options", "aa_radar_360", 0},
    {"Options", "smart_radar", 0},
    {"Options", "target_lock_360", 0},
    {"Options", "smart_raw_scope", 0},
    {"Options", "ladder", 1},
    {"Options", "tapes", 1},
    {"Options", "auto_target", 0},
    {"Options", "g_effects", 1},
    {"Options", "sun_glare", 1},
    {"Options", "weapon_camera", 0},
    {"Options", "victim_view", 0},
    {"Options", "terrain_gun_camera", 1},
    {"Options", "auto_switching", 1},
    {"Options", "calibrated_airspeed", 0},
    {"Sound", "music", 1},
    {"Sound", "sound_fx", 1},
    {"Sound", "speech", 1},
    {"Sound", "digital_fx", 0},
    {"Options", "realistic_flight", 0},
    {"Sound", "engine", 1}, // OPTDFLT.CFG has 0
};
}

bool SCGameOptions::get(Id id) {
    if (id == DIGITAL_FX) {
        // DOS sound card choice (digitized effects or the FM sequences): always the digitized effects, no option
        return true;
    }
    const OptionInfo &o = OPTION_INFO[id];
    return Config::getInstance().getInt(o.section, o.key, o.default_value) != 0;
}

void SCGameOptions::set(Id id, bool value) {
    const OptionInfo &o = OPTION_INFO[id];
    Config::getInstance().setInt(o.section, o.key, value ? 1 : 0);
}

int SCGameOptions::difficulty() {
    return (std::clamp)(Config::getInstance().getInt("Gameplay", "difficulty", 0), 0, 2);
}

void SCGameOptions::setDifficulty(int level) {
    Config::getInstance().setInt("Gameplay", "difficulty", (std::clamp)(level, 0, 2));
}

void SCGameOptions::applyPreset(int level) {
    // sub_91AA6 (ACE), sub_91AE9 (VETERAN), sub_91B2C (ROOKIE); the other options are left as they are
    struct Preset {
        Id id;
        bool value[3]; // ace, veteran, rookie
    };
    static const Preset presets[] = {
        {STALLS, {true, true, false}},
        {EASY_LANDINGS, {false, true, true}},
        {MIDAIR_COLLISIONS, {true, true, false}},
        {UNLIMITED_AMMO, {false, false, true}},
        {EASY_GUN_HITS, {false, true, true}},
        {SMART_TARGETING, {false, true, true}},
        {TARGET_LOCK_360, {false, true, true}},
        {AA_RADAR_360, {false, false, true}},
        {SMART_RADAR, {false, false, true}},
        {SMART_RAW_SCOPE, {false, false, true}},
        {AUTO_TARGET, {false, true, true}},
        {G_EFFECTS, {true, true, false}},
        {SUN_GLARE, {true, true, false}},
    };
    level = (std::clamp)(level, 0, 2);
    for (const Preset &p : presets) {
        set(p.id, p.value[level]);
    }
    setDifficulty(level);
}

void SCGameOptions::resetDefaults() {
    for (int k = 0; k < MUSIC; k++) {
        set((Id)k, OPTION_INFO[k].default_value != 0);
    }
    // GOG's OPTDFLT.CFG also holds REALISTIC (byte 17h), after the audio bytes here
    set(REALISTIC_FLIGHT, OPTION_INFO[REALISTIC_FLIGHT].default_value != 0);
    setDifficulty(0);
}

// GOG 5FB0:01C1..029F (the listing's sub_53D92 differs on four options: it penalised mid-air collisions, G effects and
// sun glare when on, and the 360 AA radar by 200h, which zeroed the factor). GOG also takes 0FDh for unlimited ammo
// when the mission has a GNTM chunk (DS:400h, B976:0035); no shipped Strike Commander mission has one.
int SCGameOptions::realism() {
    int r = 256;
    if (!get(STALLS)) {
        r -= 1;
    }
    if (get(EASY_LANDINGS)) {
        r -= 1;
    }
    if (!get(MIDAIR_COLLISIONS)) {
        r -= 2;
    }
    if (get(UNLIMITED_AMMO)) {
        r -= 0x33;
    }
    if (get(EASY_GUN_HITS)) {
        r -= 0x0C;
    }
    if (get(SMART_TARGETING)) {
        r -= 2;
    }
    if (get(TARGET_LOCK_360)) {
        r -= 5;
    }
    if (get(AA_RADAR_360)) {
        r -= 2;
    }
    if (get(SMART_RADAR)) {
        r -= 3;
    }
    if (get(SMART_RAW_SCOPE)) {
        r -= 2;
    }
    int d = difficulty();
    if (d == 1) {
        r -= 0x0C;
    } else if (d == 2) {
        r -= 0x19;
    }
    if (get(AUTO_TARGET)) {
        r -= 1;
    }
    if (!get(G_EFFECTS)) {
        r -= 1;
    }
    if (!get(SUN_GLARE)) {
        r -= 1;
    }
    return r < 0 ? 0 : r;
}

SCFlightOptions::SCFlightOptions() {
}

SCFlightOptions::~SCFlightOptions() {
}

// Options_DrawPanel_8FA4C : titre en (5, 4), fond en (5, 39).
void SCFlightOptions::loadScreen(Screen screen, const char *file) {
    OptionsScreen &target = this->screens[screen];
    std::string path = std::string("..\\..\\DATA\\FONTS\\") + file;
    TreEntry *entry = Assets.GetEntryByName(path.c_str());
    if (entry == nullptr) {
        printf("OPTIONS: %s absent\n", path.c_str());
        return;
    }
    target.pack.InitFromRAM(file, entry->data, entry->size);
    PakEntry *title = target.pack.GetEntry(IMAGE_TITLE);
    target.title.init(title->data, title->size);
    Point2D title_position;
    title_position.x = 5;
    title_position.y = 4;
    target.title.SetPosition(&title_position);
    Point2D panel_position;
    panel_position.x = 5;
    panel_position.y = 39;
    target.panel.init(target.pack.GetEntry(IMAGE_BACKGROUND), panel_position);
    target.loaded = true;
}

// sub_27F9E (Alt+X): FONTS\CHKEXIT.SHP. Image 0 is drawn at (5, 135) (sub_61F52 with 870005h) into the view, then
// two buttons (sub_6C76C, x / y then width / height): (91, 175) 49 x 11 with image 1, value 1, hotkey 15h (Y), and
// (164, 175) 49 x 11 with image 3, value 0, hotkeys 31h (N) and 1 (Esc). The pressed image is the next one.
void SCFlightOptions::loadExitConfirm() {
    OptionsScreen &target = this->screens[SCREEN_CHKEXIT];
    const char *file = "CHKEXIT.SHP";
    std::string path = std::string("..\\..\\DATA\\FONTS\\") + file;
    TreEntry *entry = Assets.GetEntryByName(path.c_str());
    if (entry == nullptr) {
        printf("OPTIONS: %s absent\n", path.c_str());
        return;
    }
    target.pack.InitFromRAM(file, entry->data, entry->size);
    if (target.pack.GetNumEntries() < 5) {
        printf("OPTIONS: %s has %zu images\n", path.c_str(), target.pack.GetNumEntries());
        return;
    }
    Point2D panel_position;
    panel_position.x = 5;
    panel_position.y = 135;
    target.panel.init(target.pack.GetEntry(0), panel_position);
    target.has_title = false;
    target.loaded = true;
    this->addButton(SCREEN_CHKEXIT, 91, 175, 49, 11, 1, 2, std::bind(&SCFlightOptions::chooseExit, this, EXIT_TO_DOS));
    this->addButton(SCREEN_CHKEXIT, 164, 175, 49, 11, 3, 4, std::bind(&SCFlightOptions::chooseExit, this, 0));
}

void SCFlightOptions::openExitConfirm() {
    if (!this->screens[SCREEN_CHKEXIT].loaded) {
        return;
    }
    this->current = SCREEN_CHKEXIT;
    this->screen_pending = false;
    this->close_pending = false;
    this->exit_choice = 0;
    this->is_open = true;
}

void SCFlightOptions::checkKeys(Keyboard *keyboard) {
    if (!this->is_open || keyboard == nullptr) {
        return;
    }
    if (this->current != SCREEN_CHKEXIT) {
        // Escape: from a sub-screen back to the main panel, from the main panel back to the flight
        if (keyboard->isKeyJustPressed(SDL_SCANCODE_ESCAPE)) {
            if (this->current == SCREEN_MAIN) {
                this->requestClose();
            } else {
                this->goTo(SCREEN_MAIN);
            }
        }
        return;
    }
    if (keyboard->isKeyJustPressed(SDL_SCANCODE_Y)) {
        this->answerExitConfirm(true);
    } else if (keyboard->isKeyJustPressed(SDL_SCANCODE_N) || keyboard->isKeyJustPressed(SDL_SCANCODE_ESCAPE)) {
        this->answerExitConfirm(false);
    }
}

void SCFlightOptions::answerExitConfirm(bool yes) {
    if (this->is_open && this->current == SCREEN_CHKEXIT) {
        this->chooseExit(yes ? EXIT_TO_DOS : 0);
    }
}

// Distances de vue des cinq cases HAZING, de FAR à NEAR (m).
const int SCFlightOptions::HAZING_DISTANCES[5] = {
    160000,
    130000,
    100000,
    70000,
    40000,
};

const int SCFlightOptions::LOD_UP_IMAGES[3] = {
    DETAIL_LOD_HI_UP,
    DETAIL_LOD_MEDIUM_UP,
    DETAIL_LOD_LO_UP,
};

const int SCFlightOptions::LOD_DOWN_IMAGES[3] = {
    DETAIL_LOD_HI_DOWN,
    DETAIL_LOD_MEDIUM_DOWN,
    DETAIL_LOD_LO_DOWN,
};

const int SCFlightOptions::HAZING_UP_IMAGES[5] = {
    DETAIL_HAZING_FAR_UP,
    DETAIL_HAZING_2_UP,
    DETAIL_HAZING_3_UP,
    DETAIL_HAZING_4_UP,
    DETAIL_HAZING_NEAR_UP,
};

const int SCFlightOptions::HAZING_DOWN_IMAGES[5] = {
    DETAIL_HAZING_FAR_DOWN,
    DETAIL_HAZING_2_DOWN,
    DETAIL_HAZING_3_DOWN,
    DETAIL_HAZING_4_DOWN,
    DETAIL_HAZING_NEAR_DOWN,
};

// Position (x, y) à l'écran, comme dans le code du jeu : ramenée au coin du panneau (5, 39).
SCButton *SCFlightOptions::addButton(Screen screen, int x, int y, int width, int height, int up, int down,
                                     std::function<void()> action) {
    OptionsScreen &target = this->screens[screen];
    if (!target.loaded) {
        return nullptr;
    }
    return target.panel.addButton(x - target.panel.position.x, y - target.panel.position.y, width, height,
                                  target.pack.GetEntry(up), target.pack.GetEntry(down), action);
}

SCToggleButton *SCFlightOptions::addToggleButton(Screen screen, int x, int y, int width, int height, int up, int down,
                                                 std::function<void()> action) {
    OptionsScreen &target = this->screens[screen];
    if (!target.loaded) {
        return nullptr;
    }
    return target.panel.addToggleButton(x - target.panel.position.x, y - target.panel.position.y, width, height,
                                        target.pack.GetEntry(up), target.pack.GetEntry(down), action);
}

// Boutons d'Options_ConfigurationScreen_90D20 et des sept sous-écrans (OPTIONS_SCREEN.md § 5.2). Les boutons à image
// dynamique prennent leur paire par défaut (§ 5.4).
void SCFlightOptions::init() {
    this->loadScreen(SCREEN_MAIN, "MAINOPT.SHP");
    this->loadScreen(SCREEN_DETAIL, "DETLOPT.SHP");
    this->loadScreen(SCREEN_FLIGHT, "FLITOPT.SHP");
    this->loadScreen(SCREEN_GAMEPLAY, "GAMEOPT.SHP");
    this->loadScreen(SCREEN_COCKPIT, "COCKOPT.SHP");
    this->loadScreen(SCREEN_CAMERAS, "CAMROPT.SHP");
    this->loadScreen(SCREEN_AUDIO, "AUDIOPT.SHP");
    this->loadScreen(SCREEN_EXIT_GAME, "RESTART.SHP");
    this->loadExitConfirm();

    std::function<void()> none = std::bind(&SCFlightOptions::noAction, this);
    std::function<void()> back = std::bind(&SCFlightOptions::goTo, this, SCREEN_MAIN);

    // CONFIGURATION (MAINOPT.SHP)
    // No DETAIL button: the graphics are always at their highest (SCRenderer::init, RSArea::InitFromRam)
    this->addButton(SCREEN_MAIN, 106, 61, 66, 11, MAIN_FLIGHT_UP, MAIN_FLIGHT_DOWN,
                    std::bind(&SCFlightOptions::goTo, this, SCREEN_FLIGHT));
    this->addButton(SCREEN_MAIN, 36, 74, 66, 11, MAIN_GAMEPLAY_UP, MAIN_GAMEPLAY_DOWN,
                    std::bind(&SCFlightOptions::goTo, this, SCREEN_GAMEPLAY));
    this->addButton(SCREEN_MAIN, 106, 74, 66, 11, MAIN_COCKPIT_UP, MAIN_COCKPIT_DOWN,
                    std::bind(&SCFlightOptions::goTo, this, SCREEN_COCKPIT));
    this->addButton(SCREEN_MAIN, 36, 87, 66, 11, MAIN_CAMERAS_UP, MAIN_CAMERAS_DOWN,
                    std::bind(&SCFlightOptions::goTo, this, SCREEN_CAMERAS));
    this->addButton(SCREEN_MAIN, 106, 87, 66, 11, MAIN_AUDIO_UP, MAIN_AUDIO_DOWN,
                    std::bind(&SCFlightOptions::goTo, this, SCREEN_AUDIO));
    // ROOKIE / VETERAN / ACE (sub_90D20 flags [bp-1Eh] / [bp-20h] / [bp-22h]): presets of the options record
    this->preset_buttons.push_back(this->addToggleButton(SCREEN_MAIN, 211, 87, 66, 11, MAIN_ACE_UP, MAIN_ACE_DOWN,
                                                         std::bind(&SCFlightOptions::onPreset, this, 0)));
    this->preset_buttons.push_back(this->addToggleButton(SCREEN_MAIN, 211, 74, 66, 11, MAIN_VETERAN_UP,
                                                         MAIN_VETERAN_DOWN,
                                                         std::bind(&SCFlightOptions::onPreset, this, 1)));
    this->preset_buttons.push_back(this->addToggleButton(SCREEN_MAIN, 211, 61, 66, 11, MAIN_ROOKIE_UP,
                                                         MAIN_ROOKIE_DOWN,
                                                         std::bind(&SCFlightOptions::onPreset, this, 2)));
    this->addButton(SCREEN_MAIN, 18, 114, 48, 11, MAIN_SAVE_UP, MAIN_SAVE_DOWN,
                    std::bind(&SCFlightOptions::onSave, this));
    this->addButton(SCREEN_MAIN, 73, 114, 59, 11, MAIN_DEFAULT_UP, MAIN_DEFAULT_DOWN,
                    std::bind(&SCFlightOptions::onDefault, this));
    this->addButton(SCREEN_MAIN, 139, 114, 49, 11, MAIN_EXIT_UP, MAIN_EXIT_DOWN,
                    std::bind(&SCFlightOptions::requestClose, this));
    this->addButton(SCREEN_MAIN, 211, 114, 66, 11, MAIN_EXIT_GAME_UP, MAIN_EXIT_GAME_DOWN,
                    std::bind(&SCFlightOptions::goTo, this, SCREEN_EXIT_GAME));

    // DETAIL (DETLOPT.SHP)
    this->terrain_gouraud_button =
        this->addToggleButton(SCREEN_DETAIL, 22, 67, 73, 11, DETAIL_TERRAIN_GOURAUD_UP, DETAIL_TERRAIN_GOURAUD_DOWN,
                              std::bind(&SCFlightOptions::onTerrainGouraud, this));
    this->addButton(SCREEN_DETAIL, 22, 80, 73, 11, DETAIL_TRANSITION_UP, DETAIL_TRANSITION_DOWN, none);
    this->addButton(SCREEN_DETAIL, 22, 93, 73, 11, DETAIL_INTEREST_UP, DETAIL_INTEREST_DOWN, none);
    this->addButton(SCREEN_DETAIL, 22, 106, 73, 11, DETAIL_RIVERS_UP, DETAIL_RIVERS_DOWN, none);
    this->addButton(SCREEN_DETAIL, 22, 119, 73, 11, DETAIL_FIELDS_UP, DETAIL_FIELDS_DOWN, none);
    this->addButton(SCREEN_DETAIL, 22, 132, 73, 11, DETAIL_CITIES_UP, DETAIL_CITIES_DOWN, none);
    this->addButton(SCREEN_DETAIL, 22, 145, 73, 11, DETAIL_RUNWAYS_UP, DETAIL_RUNWAYS_DOWN, none);
    this->object_gouraud_button =
        this->addToggleButton(SCREEN_DETAIL, 226, 67, 73, 11, DETAIL_OBJECT_GOURAUD_UP, DETAIL_OBJECT_GOURAUD_DOWN,
                              std::bind(&SCFlightOptions::onObjectGouraud, this));
    this->texture_button = this->addToggleButton(SCREEN_DETAIL, 226, 80, 73, 11, DETAIL_TEXTURE_UP, DETAIL_TEXTURE_DOWN,
                                                 std::bind(&SCFlightOptions::onTexture, this));
    // Cases HI à LO en (243 + 14 × k, 93) ; FAR à NEAR en (127 + 14 × k, 159).
    for (int k = 0; k < 3; k++) {
        this->lod_buttons.push_back(this->addToggleButton(SCREEN_DETAIL, 243 + 14 * k, 93, 13, 12, LOD_UP_IMAGES[k],
                                                          LOD_DOWN_IMAGES[k], std::bind(&SCFlightOptions::onLod, this, k)));
    }
    for (int k = 0; k < 5; k++) {
        this->hazing_buttons.push_back(this->addToggleButton(SCREEN_DETAIL, 127 + 14 * k, 159, 13, 12, HAZING_UP_IMAGES[k],
                                                             HAZING_DOWN_IMAGES[k],
                                                             std::bind(&SCFlightOptions::onHazing, this, k)));
    }
    this->addButton(SCREEN_DETAIL, 244, 132, 38, 11, DETAIL_EXIT_UP, DETAIL_EXIT_DOWN, back);

    // FLIGHT (FLITOPT.SHP). No CALIBRATE JOYSTICK button: the joystick calibration was removed, and its plate in the
    // background is covered by coverJoystickPlate.
    this->addOptionButton(SCREEN_FLIGHT, 121, 62, 76, 17, FLIGHT_MIDAIR_COLLISIONS_UP, FLIGHT_MIDAIR_COLLISIONS_DOWN,
                          SCGameOptions::MIDAIR_COLLISIONS);
    this->addOptionButton(SCREEN_FLIGHT, 121, 81, 76, 17, FLIGHT_EASY_LANDINGS_UP, FLIGHT_EASY_LANDINGS_DOWN,
                          SCGameOptions::EASY_LANDINGS);
    this->addOptionButton(SCREEN_FLIGHT, 121, 100, 76, 17, FLIGHT_SHOW_WEAPONS_UP, FLIGHT_SHOW_WEAPONS_DOWN,
                          SCGameOptions::SHOW_WEAPONS);
    this->addOptionButton(SCREEN_FLIGHT, 121, 119, 76, 11, FLIGHT_STALLS_UP, FLIGHT_STALLS_DOWN, SCGameOptions::STALLS);
    // GOG be7e:0995 +0795: REALISTIC at (122, 132), 73 x 10, NEWBUTNS.SHP images 3 / 4, record +68h. (Its RUDDER
    // button at (17, 131) is the rudder-pedal joystick axis, not ported.)
    {
        TreEntry *entry = Assets.GetEntryByName("..\\..\\DATA\\FONTS\\NEWBUTNS.SHP");
        if (entry != nullptr) {
            this->new_buttons.InitFromRAM("NEWBUTNS.SHP", entry->data, entry->size);
            this->new_buttons_loaded = true;
        }
        OptionsScreen &flight = this->screens[SCREEN_FLIGHT];
        if (this->new_buttons_loaded && flight.loaded) {
            SCToggleButton *button = flight.panel.addToggleButton(
                122 - flight.panel.position.x, 132 - flight.panel.position.y, 73, 10, this->new_buttons.GetEntry(3),
                this->new_buttons.GetEntry(4),
                std::bind(&SCFlightOptions::onOption, this, SCGameOptions::REALISTIC_FLIGHT));
            this->option_buttons.push_back({button, SCGameOptions::REALISTIC_FLIGHT});
        }
    }
    this->addButton(SCREEN_FLIGHT, 131, 176, 59, 11, FLIGHT_EXIT_UP, FLIGHT_EXIT_DOWN, back);

    // GAMEPLAY (GAMEOPT.SHP)
    this->addOptionButton(SCREEN_GAMEPLAY, 48, 70, 73, 17, GAMEPLAY_UNLIMITED_AMMO_UP, GAMEPLAY_UNLIMITED_AMMO_DOWN,
                          SCGameOptions::UNLIMITED_AMMO);
    this->addOptionButton(SCREEN_GAMEPLAY, 48, 90, 73, 17, GAMEPLAY_EASY_GUN_HITS_UP, GAMEPLAY_EASY_GUN_HITS_DOWN,
                          SCGameOptions::EASY_GUN_HITS);
    this->addButton(SCREEN_GAMEPLAY, 129, 122, 59, 11, GAMEPLAY_EXIT_UP, GAMEPLAY_EXIT_DOWN, back);

    // COCKPIT (COCKOPT.SHP)
    this->addOptionButton(SCREEN_COCKPIT, 45, 62, 111, 11, COCKPIT_LADDER_UP, COCKPIT_LADDER_DOWN, SCGameOptions::LADDER);
    this->addOptionButton(SCREEN_COCKPIT, 45, 75, 111, 11, COCKPIT_TAPES_UP, COCKPIT_TAPES_DOWN, SCGameOptions::TAPES);
    this->addOptionButton(SCREEN_COCKPIT, 45, 88, 111, 11, COCKPIT_AUTO_TARGET_UP, COCKPIT_AUTO_TARGET_DOWN,
                          SCGameOptions::AUTO_TARGET);
    this->addOptionButton(SCREEN_COCKPIT, 45, 101, 111, 11, COCKPIT_360_TARGET_LOCK_UP, COCKPIT_360_TARGET_LOCK_DOWN,
                          SCGameOptions::TARGET_LOCK_360);
    this->addOptionButton(SCREEN_COCKPIT, 45, 114, 111, 11, COCKPIT_SMART_TARGETING_UP, COCKPIT_SMART_TARGETING_DOWN,
                          SCGameOptions::SMART_TARGETING);
    this->addOptionButton(SCREEN_COCKPIT, 162, 62, 111, 11, COCKPIT_SUN_GLARE_UP, COCKPIT_SUN_GLARE_DOWN,
                          SCGameOptions::SUN_GLARE);
    this->addOptionButton(SCREEN_COCKPIT, 162, 75, 111, 11, COCKPIT_G_EFFECTS_UP, COCKPIT_G_EFFECTS_DOWN,
                          SCGameOptions::G_EFFECTS);
    this->addOptionButton(SCREEN_COCKPIT, 162, 88, 111, 11, COCKPIT_SMART_RADAR_UP, COCKPIT_SMART_RADAR_DOWN,
                          SCGameOptions::SMART_RADAR);
    this->addOptionButton(SCREEN_COCKPIT, 162, 101, 111, 11, COCKPIT_360_AA_RADAR_UP, COCKPIT_360_AA_RADAR_DOWN,
                          SCGameOptions::AA_RADAR_360);
    this->addOptionButton(SCREEN_COCKPIT, 162, 114, 111, 11, COCKPIT_SMART_RAW_SCOPE_UP, COCKPIT_SMART_RAW_SCOPE_DOWN,
                          SCGameOptions::SMART_RAW_SCOPE);
    this->addButton(SCREEN_COCKPIT, 129, 142, 59, 11, COCKPIT_EXIT_UP, COCKPIT_EXIT_DOWN, back);

    // CAMERAS (CAMROPT.SHP) : TERRAIN IN GUN CAMERA prend sa paire par défaut.
    this->addOptionButton(SCREEN_CAMERAS, 22, 60, 136, 11, CAMERAS_AUTO_SWITCHING_UP, CAMERAS_AUTO_SWITCHING_DOWN,
                          SCGameOptions::AUTO_SWITCHING);
    this->addOptionButton(SCREEN_CAMERAS, 164, 60, 136, 11, CAMERAS_VICTIM_VIEW_UP, CAMERAS_VICTIM_VIEW_DOWN,
                          SCGameOptions::VICTIM_VIEW);
    this->addOptionButton(SCREEN_CAMERAS, 22, 73, 136, 11, CAMERAS_WEAPON_CAMERA_UP, CAMERAS_WEAPON_CAMERA_DOWN,
                          SCGameOptions::WEAPON_CAMERA);
    this->addOptionButton(SCREEN_CAMERAS, 164, 73, 136, 11, CAMERAS_TERRAIN_IN_GUN_CAMERA_UP,
                          CAMERAS_TERRAIN_IN_GUN_CAMERA_DOWN, SCGameOptions::TERRAIN_GUN_CAMERA);
    this->addButton(SCREEN_CAMERAS, 129, 124, 59, 11, CAMERAS_EXIT_UP, CAMERAS_EXIT_DOWN, back);

    // AUDIO (AUDIOPT.SHP), sub_9416A: MUSIC (88,63) +7Bh, SOUND FX (88,76) +7Ch, SPEECH (165,63) +7Dh,
    // DIGITAL FX (165,76) +7Eh.
    this->addOptionButton(SCREEN_AUDIO, 88, 63, 72, 11, AUDIO_MUSIC_UP, AUDIO_MUSIC_DOWN, SCGameOptions::MUSIC);
    this->addOptionButton(SCREEN_AUDIO, 88, 76, 72, 11, AUDIO_SOUND_FX_UP, AUDIO_SOUND_FX_DOWN, SCGameOptions::SOUND_FX);
    this->addOptionButton(SCREEN_AUDIO, 165, 63, 72, 11, AUDIO_SPEECH_UP, AUDIO_SPEECH_DOWN, SCGameOptions::SPEECH);
    // GOG A6E2:0555: ENGINE at (126, 89), 71 x 9, NEWBUTNS.SHP images 5 / 6 (7, greyed, with no sound driver),
    // record +82h
    {
        OptionsScreen &audio = this->screens[SCREEN_AUDIO];
        if (this->new_buttons_loaded && audio.loaded) {
            SCToggleButton *button = audio.panel.addToggleButton(
                126 - audio.panel.position.x, 89 - audio.panel.position.y, 71, 9, this->new_buttons.GetEntry(5),
                this->new_buttons.GetEntry(6), std::bind(&SCFlightOptions::onOption, this, SCGameOptions::ENGINE_SOUND));
            this->option_buttons.push_back({button, SCGameOptions::ENGINE_SOUND});
        }
    }
    this->addButton(SCREEN_AUDIO, 129, 101, 59, 11, AUDIO_EXIT_UP, AUDIO_EXIT_DOWN, back);

    // EXIT GAME (RESTART.SHP) : élément vertical en mode 0.
    // Buttons of the end-of-flight dialog (raw 0x9d678 / 0x9d73d / 0x9d802): image 2 RESTART sets [bp-4] (exit 6),
    // image 4 ABORT sets [bp-8] (exit 4), image 6 CONTINUE sets [bp-6] (exit 1).
    this->addButton(SCREEN_EXIT_GAME, 54, 80, 66, 11, EXIT_GAME_RESTART_UP, EXIT_GAME_RESTART_DOWN,
                    std::bind(&SCFlightOptions::chooseExit, this, 6));
    this->addButton(SCREEN_EXIT_GAME, 126, 80, 66, 11, EXIT_GAME_ABORT_UP, EXIT_GAME_ABORT_DOWN,
                    std::bind(&SCFlightOptions::chooseExit, this, 4));
    this->addButton(SCREEN_EXIT_GAME, 198, 80, 69, 11, EXIT_GAME_CONTINUE_UP, EXIT_GAME_CONTINUE_DOWN,
                    std::bind(&SCFlightOptions::chooseExit, this, 1));
    this->addButton(SCREEN_EXIT_GAME, 290, 55, 11, 29, EXIT_GAME_VERTICAL_UP, EXIT_GAME_VERTICAL_DOWN, none);
}

void SCFlightOptions::open() {
    this->refreshDetail();
    this->refreshOptions();
    this->current = SCREEN_MAIN;
    this->screen_pending = false;
    this->close_pending = false;
    this->is_open = true;
    printf("OPTIONS: panneau ouvert\n");
}

void SCFlightOptions::checkButtons() {
    this->screens[this->current].panel.checkButtons();
}

void SCFlightOptions::draw(FrameBuffer *frameBuffer) {
    OptionsScreen &target = this->screens[this->current];
    if (!target.loaded) {
        return;
    }
    if (target.has_title) {
        frameBuffer->drawShape(&target.title);
    }
    if (this->current == SCREEN_FLIGHT) {
        // the cover copies bare background rows that the REALISTIC button now sits on: cover before the buttons
        frameBuffer->drawShape(&target.panel.background);
        this->coverJoystickPlate(frameBuffer);
        for (auto button : target.panel.buttons) {
            frameBuffer->drawShape(&button->appearance[button->getAppearance()]);
        }
        return;
    }
    target.panel.draw(frameBuffer);
    if (this->current == SCREEN_DETAIL) {
        this->drawDetailPreview(frameBuffer);
    }
}

// The joystick calibration was removed (SDL calibrates the device itself). Its "CALIBRATE JOYSTICK" plate is painted
// into FLITOPT.SHP's background (x 96..222 with its shadow, rows 146..158), so it is covered with the blank brushed
// metal just above it, same columns: the panel's shading runs across the columns, so copying columns keeps it, and
// the grain runs along the rows. Up to x 208 the 13 rows above (133..145) are bare metal; further right the NONE
// plate comes down to row 143, so those columns repeat the two bare rows 144..145.
void SCFlightOptions::coverJoystickPlate(FrameBuffer *frameBuffer) {
    const int left = 94;
    const int split = 209;
    const int right = 224;   // exclusive
    const int top = 146;
    const int bottom = 159;  // exclusive
    const int shift = bottom - top;
    if (frameBuffer == nullptr || frameBuffer->framebuffer == nullptr || frameBuffer->width < right ||
        frameBuffer->height < bottom) {
        return;
    }
    uint8_t *fb = frameBuffer->framebuffer;
    const int w = frameBuffer->width;
    for (int y = top; y < bottom; y++) {
        uint8_t *row = fb + y * w;
        memcpy(row + left, fb + (y - shift) * w + left, split - left);
        memcpy(row + split, fb + (144 + ((y - top) & 1)) * w + split, right - split);
    }
}

// Image de DETLOPT.SHP en coordonnées locales, origine en (114, 69) : coin de la zone vide au centre du fond.
void SCFlightOptions::drawPreviewImage(FrameBuffer *frameBuffer, int image) {
    PakEntry *entry = this->screens[SCREEN_DETAIL].pack.GetEntry(image);
    if (entry == nullptr) {
        return;
    }
    RLEShape shape;
    shape.init(entry->data, entry->size);
    Point2D position;
    position.x = 114 - shape.leftDist;
    position.y = 69 - shape.topDist;
    shape.SetPosition(&position);
    frameBuffer->drawShape(&shape);
}

// Options_DetailPreview_Draw_91B70 : images dessinées l'une sur l'autre, dans cet ordre.
void SCFlightOptions::drawDetailPreview(FrameBuffer *frameBuffer) {
    if (!this->screens[SCREEN_DETAIL].loaded) {
        return;
    }
    const DetailPreview &p = this->detail_preview;
    this->drawPreviewImage(frameBuffer, p.terrain_gouraud ? DETAIL_PREVIEW_TERRAIN_GOURAUD : DETAIL_PREVIEW_TERRAIN_FLAT);
    if (p.transition) {
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_TRANSITION);
    }
    if (p.rivers) {
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_RIVERS);
    }
    if (p.interest) {
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_INTEREST);
    }
    if (p.fields) {
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_FIELDS);
    }
    if (p.cities) {
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_CITIES);
    }
    this->drawPreviewImage(frameBuffer, p.runways ? DETAIL_PREVIEW_RUNWAYS : DETAIL_PREVIEW_NO_RUNWAYS);
    this->drawPreviewImage(frameBuffer, p.object_gouraud ? DETAIL_PREVIEW_OBJECT_GOURAUD : DETAIL_PREVIEW_OBJECT_FLAT);
    if (p.texture) {
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_TEXTURED);
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_OBJECT_TEXTURE);
    } else {
        this->drawPreviewImage(frameBuffer, DETAIL_PREVIEW_UNTEXTURED);
    }
}

void SCFlightOptions::applyPending() {
    if (this->close_pending) {
        this->close_pending = false;
        this->screen_pending = false;
        this->is_open = false;
        printf("OPTIONS: panneau fermé\n");
        return;
    }
    if (this->screen_pending) {
        this->screen_pending = false;
        this->current = this->pending_screen;
        printf("OPTIONS: écran %d\n", (int)this->current);
    }
}

void SCFlightOptions::goTo(Screen screen) {
    this->pending_screen = screen;
    this->screen_pending = true;
}

void SCFlightOptions::requestClose() {
    this->close_pending = true;
}

void SCFlightOptions::chooseExit(int code) {
    this->exit_choice = code;
    this->close_pending = true;
}

void SCFlightOptions::noAction() {
}

void SCFlightOptions::addOptionButton(Screen screen, int x, int y, int width, int height, int up, int down,
                                      SCGameOptions::Id id) {
    SCToggleButton *button =
        this->addToggleButton(screen, x, y, width, height, up, down, std::bind(&SCFlightOptions::onOption, this, id));
    this->option_buttons.push_back({button, id});
}

// An option button flips its byte of the options record (the original's toggle object, [button+1Eh] ^= 1).
void SCFlightOptions::onOption(SCGameOptions::Id id) {
    SCGameOptions::set(id, !SCGameOptions::get(id));
    this->refreshOptions();
    if (this->on_options_changed) {
        this->on_options_changed();
    }
    printf("OPTIONS: option %d = %d, realism %d/256\n", (int)id, SCGameOptions::get(id) ? 1 : 0,
           SCGameOptions::realism());
}

void SCFlightOptions::onDefault() {
    SCGameOptions::resetDefaults();
    this->refreshOptions();
    if (this->on_options_changed) {
        this->on_options_changed();
    }
    printf("OPTIONS: defaults, realism %d/256\n", SCGameOptions::realism());
}

void SCFlightOptions::onPreset(int level) {
    SCGameOptions::applyPreset(level);
    this->refreshOptions();
    if (this->on_options_changed) {
        this->on_options_changed();
    }
    printf("OPTIONS: preset %s, realism %d/256\n", level == 0 ? "ACE" : (level == 1 ? "VETERAN" : "ROOKIE"),
           SCGameOptions::realism());
}

void SCFlightOptions::refreshOptions() {
    for (auto &entry : this->option_buttons) {
        this->showState(entry.first, SCGameOptions::get(entry.second));
    }
    this->showSelected(this->preset_buttons, SCGameOptions::difficulty());
}

// Bouton qui porte l'état d'un réglage : enfoncé si le réglage est actif, relevé sinon.
void SCFlightOptions::showState(SCToggleButton *button, bool active) {
    if (button == nullptr) {
        return;
    }
    button->setActive(active);
}

void SCFlightOptions::showSelected(std::vector<SCToggleButton *> &boxes, int selected) {
    for (int k = 0; k < (int)boxes.size(); k++) {
        this->showState(boxes[k], k == selected);
    }
}

void SCFlightOptions::refreshDetail() {
    this->detail_preview.terrain_gouraud = !this->area->isTerrainFlat();
    this->showState(this->terrain_gouraud_button, !this->area->isTerrainFlat());
    this->detail_preview.object_gouraud = Renderer.object_gouraud;
    this->showState(this->object_gouraud_button, Renderer.object_gouraud);
    this->detail_preview.texture = Renderer.show_textured;
    this->showState(this->texture_button, Renderer.show_textured);
    int lod = Renderer.lodLevel;
    if (lod < 0) {
        lod = 0;
    }
    if (lod > 2) {
        lod = 2;
    }
    this->showSelected(this->lod_buttons, lod);
    int hazing = 0;
    for (int k = 1; k < 5; k++) {
        if (std::abs(HAZING_DISTANCES[k] - Renderer.max_view_distance) <
            std::abs(HAZING_DISTANCES[hazing] - Renderer.max_view_distance)) {
            hazing = k;
        }
    }
    this->showSelected(this->hazing_buttons, hazing);
}

// SAVE : écrit les réglages dans le fichier lu au démarrage par les main.cpp (config.load("./assets/config.ini")).
void SCFlightOptions::onSave() {
    config.save("./assets/config.ini");
    printf("OPTIONS: réglages enregistrés dans ./assets/config.ini\n");
}

// TERRAIN GOURAUD : teintes du terrain dégradées entre les sommets, ou une teinte par triangle (RSArea::terrain_flat,
// [Game] terrain_flat). Les couleurs des triangles sont recalculées tout de suite.
void SCFlightOptions::onTerrainGouraud() {
    this->area->setTerrainFlat(!this->area->isTerrainFlat());
    config.setBool("Game", "terrain_flat", this->area->isTerrainFlat());
    this->refreshDetail();
    printf("OPTIONS: terrain gouraud %s\n", this->area->isTerrainFlat() ? "non" : "oui");
}

// OBJECTS GOURAUD : objets éclairés par les normales des sommets, ou par celle de la face (SCRenderer::object_gouraud,
// [Game] object_gouraud).
void SCFlightOptions::onObjectGouraud() {
    Renderer.object_gouraud = !Renderer.object_gouraud;
    config.setBool("Game", "object_gouraud", Renderer.object_gouraud);
    this->refreshDetail();
    printf("OPTIONS: objets gouraud %s\n", Renderer.object_gouraud ? "oui" : "non");
}

// TEXTURE : textures des objets (SCRenderer::show_textured, [Game] show_texture).
void SCFlightOptions::onTexture() {
    Renderer.show_textured = !Renderer.show_textured;
    config.setBool("Game", "show_texture", Renderer.show_textured);
    this->refreshDetail();
    printf("OPTIONS: textures %s\n", Renderer.show_textured ? "oui" : "non");
}

// HI à LO : niveau de détail des objets (SCRenderer::lodLevel, [Game] object_detail ; 0 = le plus détaillé).
void SCFlightOptions::onLod(int level) {
    Renderer.lodLevel = level;
    config.setInt("Game", "object_detail", level);
    this->refreshDetail();
    printf("OPTIONS: niveau de détail %d\n", level);
}

// FAR à NEAR : distance de vue (SCRenderer::max_view_distance, [Game] max_view_distance).
void SCFlightOptions::onHazing(int box) {
    Renderer.max_view_distance = HAZING_DISTANCES[box];
    Renderer.resetCameraPerspective();
    config.setInt("Game", "max_view_distance", HAZING_DISTANCES[box]);
    this->refreshDetail();
    printf("OPTIONS: distance de vue %d m\n", HAZING_DISTANCES[box]);
}
