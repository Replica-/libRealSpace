// menu_check: headless test of the ESC options menu of neosc.
//
// Runs the real game loop (SCGameEngine, SCMainMenu, a real SCStrike flight) in a hidden window with the
// dummy audio driver. The player's input is replaced by a script (ESC, clicks on menu buttons, key presses); after each
// step the script checks the state of the menu, the settings, the key bindings and the activity stack. Screenshots of the
// menu pages are written to ./menu_shots/*.bmp. Exit code 0 = all checks passed.
//
// Run from a folder with ./SC.DAT and ./assets (like neosc). The test changes ./assets/config.ini and
// ./assets/bindings.cfg of that folder.

#include "../../strike_commander/precomp.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include "../../engine/desktoptimer.h"
#include "../../engine/gametimer.h"
#include "../../strike_commander/SCGameEngine.h"
#include "../../strike_commander/GameInput.h"
#include "../../strike_commander/SCMainMenu.h"
#include "../../strike_commander/GameSettings.h"
#include "../../strike_commander/SCStrike.h"
#include "../../strike_commander/SCFlightOptions.h"

using gamemenu::GameSettings;
using gamemenu::GameMenu;
using gamemenu::MenuInput;

namespace {

InputAction sim(SimActionOfst offset) { return CreateAction(InputAction::SIM_START, offset); }

bool hasBinding(InputAction action, InputType type, int code) {
    const std::vector<InputBinding> *list = InputActionSystem::getInstance().getBindings(action);
    if (list == nullptr) {
        return false;
    }
    for (const InputBinding &b : *list) {
        if (b.type == type && (code < 0 || b.code == code)) {
            return true;
        }
    }
    return false;
}

bool hasDeviceBinding(InputAction action) {
    return hasBinding(action, InputType::GAMEPAD_BUTTON, -1) || hasBinding(action, InputType::GAMEPAD_AXIS, -1) ||
           hasBinding(action, InputType::JOYSTICK_BUTTON, -1) || hasBinding(action, InputType::JOYSTICK_AXIS, -1) ||
           hasBinding(action, InputType::JOYSTICK_HAT, -1);
}

void saveBmp(const std::string &path, int w, int h, const std::vector<unsigned char> &bgr) {
    const int rowSize = (w * 3 + 3) & ~3;
    const uint32_t dataSize = (uint32_t)rowSize * h;
    std::ofstream out(path, std::ios::binary);
    auto u16 = [&](uint16_t v) { out.write((const char *)&v, 2); };
    auto u32 = [&](uint32_t v) { out.write((const char *)&v, 4); };
    out.write("BM", 2);
    u32(54 + dataSize);
    u32(0);
    u32(54);
    u32(40);
    u32((uint32_t)w);
    u32((uint32_t)h); // bottom-up, like glReadPixels
    u16(1);
    u16(24);
    u32(0);
    u32(dataSize);
    u32(2835);
    u32(2835);
    u32(0);
    u32(0);
    std::vector<char> pad(rowSize - w * 3, 0);
    for (int y = 0; y < h; y++) {
        out.write((const char *)&bgr[(size_t)y * w * 3], w * 3);
        if (!pad.empty()) {
            out.write(pad.data(), pad.size());
        }
    }
}

}  // namespace

// a flight whose automatic landing the test can start with the autopilot key, as the player does on the LAND nav point
class LandingStrike : public SCStrike {
public:
    void startLanding() {
        for (size_t i = 0; i < this->current_mission->waypoints.size(); i++) {
            SCMissionWaypoint *wp = this->current_mission->waypoints[i];
            if (wp->objective != nullptr && *wp->objective == "landing") {
                this->nav_point_id = (uint8_t) i;
                this->keyAutopilot();
                return;
            }
        }
    }
};

class MenuTestEngine : public SCGameEngine {
public:
    void buildScript();

protected:
    MenuInput readMenuInput() override;
    void beforeSwap() override;

private:
    struct Step {
        std::string name;
        int wait{0};
        std::function<void(MenuInput &)> input;
        std::function<void()> action;
    };

    void step(const std::string &name, int wait, std::function<void(MenuInput &)> input, std::function<void()> action = nullptr) {
        this->steps.push_back({name, wait, input, action});
    }
    void check(const std::string &name, int wait, std::function<bool()> condition) {
        this->steps.push_back({name, wait, nullptr, [this, name, condition]() { this->expect(condition(), name); }});
    }
    void shot(const std::string &name) {
        this->steps.push_back({"shot " + name, 0, nullptr, [this, name]() { this->shotName = name; }});
    }
    void click(const std::string &name, int ux, int uy, bool right = false) {
        this->step(name + " (press)", 2, [this, ux, uy, right](MenuInput &in) {
            this->uiToWindow(ux, uy, in.mouseX, in.mouseY);
            (right ? in.rightDown : in.leftDown) = true;
            (right ? in.rightPressed : in.leftPressed) = true;
        });
        this->step(name + " (release)", 0, [this, ux, uy](MenuInput &in) { this->uiToWindow(ux, uy, in.mouseX, in.mouseY); });
    }
    void key(const std::string &name, int scancode) {
        this->step(name, 2, [scancode](MenuInput &in) {
            in.keysPressed.push_back(scancode);
            in.escape = scancode == SDL_SCANCODE_ESCAPE;
            in.enter = scancode == SDL_SCANCODE_RETURN;
        });
    }
    void expect(bool ok, const std::string &what) {
        printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        fflush(stdout);
        (ok ? this->passed : this->failed)++;
    }
    void uiToWindow(int ux, int uy, int &wx, int &wy) const;
    void finish();

    template <class T> bool topIs() { return dynamic_cast<T *>(this->topActivity()) != nullptr; }

    std::vector<Step> steps;
    size_t index{0};
    int waited{0};
    int frames{0};
    int lastX{0};
    int lastY{0};
    std::string shotName;
    int passed{0};
    int failed{0};
    bool savedFps{false};
    int savedMusic{0};
    bool savedAmmo{false};
    int savedRange{0};
};

void MenuTestEngine::uiToWindow(int ux, int uy, int &wx, int &wy) const {
    int dw = 0;
    int dh = 0;
    SDL_GL_GetDrawableSize(Screen->getSDLWindow(), &dw, &dh);
    const float scale = gamemenu::GameUI::menuScale((float)dh);
    const float ox = std::floor(((float)dw - (float)gamemenu::GameUI::UI_W * scale) * 0.5f);
    const float oy = std::floor(((float)dh - (float)gamemenu::GameUI::UI_H * scale) * 0.5f);
    const float px = ox + ((float)ux + 0.5f) * scale;
    const float py = oy + ((float)uy + 0.5f) * scale;
    wx = (int)(px * (float)Screen->logical_width / (float)dw);
    wy = (int)(py * (float)Screen->logical_height / (float)dh);
}

MenuInput MenuTestEngine::readMenuInput() {
    this->frames++;
    MenuInput in;
    in.mouseX = this->lastX;
    in.mouseY = this->lastY;
    if (this->frames > 30000) {
        this->expect(false, "script finished in time (stuck at step " + std::to_string(this->index) + ")");
        this->finish();
    }
    if (this->index >= this->steps.size()) {
        this->finish();
    }
    Step &s = this->steps[this->index];
    if (this->waited < s.wait) {
        this->waited++;
        return in;
    }
    this->waited = 0;
    this->index++;
    if (s.action) {
        s.action();
    }
    if (s.input) {
        s.input(in);
        this->lastX = in.mouseX;
        this->lastY = in.mouseY;
        printf("step  %s\n", s.name.c_str());
    }
    return in;
}

void MenuTestEngine::beforeSwap() {
    if (this->shotName.empty()) {
        return;
    }
    int w = 0;
    int h = 0;
    SDL_GL_GetDrawableSize(Screen->getSDLWindow(), &w, &h);
    std::vector<unsigned char> pixels((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, 0x80E0 /* GL_BGR */, GL_UNSIGNED_BYTE, pixels.data());
    std::filesystem::create_directories("menu_shots");
    const std::string path = "menu_shots/" + this->shotName + ".bmp";
    saveBmp(path, w, h, pixels);
    printf("shot  %s (%dx%d)\n", path.c_str(), w, h);
    this->shotName.clear();
}

void MenuTestEngine::finish() {
    printf("\nmenu_check: %d passed, %d failed\n", this->passed, this->failed);
    fflush(stdout);
    exit(this->failed == 0 ? 0 : 1);
}

void MenuTestEngine::buildScript() {
    GameSettings &s = GameSettings::get();
    const InputAction fire = sim(SimActionOfst::FIRE_PRIMARY);
    const InputAction flaps = sim(SimActionOfst::TOGGLE_FLAPS);

    // ---- main menu of the game
    check("game starts on the main menu", 90, [this]() { return this->topIs<SCMainMenu>() && this->getState() == State::Running; });
    key("ESC on the main menu", SDL_SCANCODE_ESCAPE);
    check("ESC opens the options menu", 3, [this]() {
        return this->getState() == State::Open && this->getMenu().currentPage() == GameMenu::Page::Main;
    });
    shot("01_options_on_main_menu");

    // RESUME (main menu layout: 6 buttons of 22 high, step 27, panel top 38, first button center y 95; the picture is 480x300)
    click("click RESUME", 240, 95);
    check("RESUME closes the menu", 3, [this]() { return this->getState() == State::Running; });
    check("the main menu is still there and running after RESUME", 5,
          [this]() { return this->topIs<SCMainMenu>() && this->topActivity()->isRunning(); });

    // DISPLAY (only FULLSCREEN is left; the graphics themselves have no options)
    key("ESC again", SDL_SCANCODE_ESCAPE);
    check("menu open again", 3, [this]() { return this->getState() == State::Open; });
    click("click DISPLAY", 240, 149);
    check("DISPLAY page shown", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::Graphics; });
    shot("02_display");
    check("the original graphics are on", 0, []() {
        return !SCRenderer::getInstance().show_clouds && SCRenderer::getInstance().show_fog;
    });
    click("click BACK", 240, 193);
    check("BACK returns to the first page", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::Main; });

    // SOUND
    click("click SOUND", 240, 176);
    check("SOUND page shown", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::Sound; });
    shot("04_sound");
    step("remember music volume", 0, nullptr, [this, &s]() { this->savedMusic = s.musicVolume; });
    click("click left arrow of MUSIC", 83, 121);
    check("music volume 10 lower", 2, [this, &s]() { return s.musicVolume == (std::max)(0, this->savedMusic - 10); });
    click("click right arrow of MUSIC", 397, 121);
    check("music volume back", 2, [this, &s]() { return s.musicVolume == this->savedMusic || this->savedMusic == 0; });
    step("remember the music switch", 0, nullptr, [this]() { this->savedFps = SCGameOptions::get(SCGameOptions::MUSIC); });
    click("click the MUSIC switch", 127, 89);
    check("the MUSIC switch changed, and the flight is told", 2, [this]() {
        return SCGameOptions::get(SCGameOptions::MUSIC) != this->savedFps && this->getMenu().takeGameOptionsChanged();
    });
    click("click the MUSIC switch again", 127, 89);
    click("click BACK", 240, 201);

    // GAMEPLAY: five tabs (DIFFICULTY, FLIGHT, WEAPONS, COCKPIT, CAMERAS)
    click("click GAMEPLAY", 240, 203);
    check("GAMEPLAY page shown", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::Gameplay; });
    shot("05_gameplay_difficulty");
    click("click the WEAPONS tab", 239, 78);
    shot("05a_gameplay_weapons");
    step("remember unlimited ammunition", 0, nullptr, [this, &s]() { this->savedAmmo = s.infiniteAmmo; });
    click("click UNLIMITED AMMUNITION", 136, 112);
    check("UNLIMITED AMMUNITION switched", 2, [this, &s]() { return s.infiniteAmmo != this->savedAmmo; });
    click("click UNLIMITED AMMUNITION again", 136, 112);
    check("UNLIMITED AMMUNITION back", 2, [this, &s]() { return s.infiniteAmmo == this->savedAmmo; });
    click("click the FLIGHT tab", 157, 78);
    step("remember throttle range", 0, nullptr, [this, &s]() { this->savedRange = s.throttleRange; });
    click("click right arrow of THROTTLE RANGE", 434, 164);
    check("THROTTLE RANGE next choice, written to config.ini", 2, [this, &s]() {
        return s.throttleRange == (this->savedRange + 1) % 4 &&
               Config::getInstance().getInt("Input", "throttle_range", -1) == s.throttleRange;
    });
    shot("05b_gameplay_throttle_range");
    click("click left arrow of THROTTLE RANGE", 254, 164);
    check("THROTTLE RANGE back", 2, [this, &s]() { return s.throttleRange == this->savedRange; });
    click("click BACK", 240, 249);

    // CONTROLS: assign F to FIRE WEAPON (row 6), clear its joystick, defaults
    click("click CONTROLS", 240, 122);
    check("CONTROLS page shown", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::Controls; });
    check("FIRE WEAPON starts on SPACE", 0, [fire]() { return hasBinding(fire, InputType::KEYBOARD, SDL_SCANCODE_SPACE); });
    shot("06_controls");
    click("click keyboard cell of FIRE WEAPON", 256, 180);
    check("waiting for a key", 2, [this]() { return this->getMenu().capturing(); });
    shot("07_controls_waiting_for_key");
    key("press F", SDL_SCANCODE_F);
    check("FIRE WEAPON is now F (and no longer SPACE)", 2, [this, fire]() {
        return !this->getMenu().capturing() && hasBinding(fire, InputType::KEYBOARD, SDL_SCANCODE_F) &&
               !hasBinding(fire, InputType::KEYBOARD, SDL_SCANCODE_SPACE);
    });
    check("F was taken away from FLAPS", 0, [flaps]() { return !hasBinding(flaps, InputType::KEYBOARD, SDL_SCANCODE_F); });
    check("bindings written to ./assets/bindings.cfg", 0, []() {
        return std::filesystem::exists(gamemenu::USER_BINDINGS_FILE) &&
               Config::getInstance().getString("Input", "bindings_file", "") == gamemenu::USER_BINDINGS_FILE;
    });
    shot("08_controls_fire_on_f");
    click("right click joystick cell of FIRE WEAPON", 389, 180, true);
    check("right click cleared the gamepad button of FIRE WEAPON", 2, [fire]() { return !hasDeviceBinding(fire); });
    click("click DEFAULTS", 284, 269);
    check("DEFAULTS: FIRE WEAPON back on SPACE and pad A, FLAPS back on F", 2, [fire, flaps]() {
        return hasBinding(fire, InputType::KEYBOARD, SDL_SCANCODE_SPACE) && hasBinding(fire, InputType::GAMEPAD_BUTTON, -1) &&
               hasBinding(flaps, InputType::KEYBOARD, SDL_SCANCODE_F) && !hasBinding(fire, InputType::KEYBOARD, SDL_SCANCODE_F);
    });
    step("scroll the list down", 2, [](MenuInput &in) { in.wheel = -5; });
    shot("09_controls_scrolled");
    key("ESC on CONTROLS", SDL_SCANCODE_ESCAPE);
    check("ESC goes back to the first page", 2, [this]() {
        return this->getState() == State::Open && this->getMenu().currentPage() == GameMenu::Page::Main;
    });
    key("ESC on the first page", SDL_SCANCODE_ESCAPE);
    check("ESC closes the menu", 3, [this]() { return this->getState() == State::Running; });

    // ALT+O opens the menu on GRAPHICS
    step("ALT+O", 2, [](MenuInput &in) { in.altO = true; });
    check("ALT+O opens the menu on GRAPHICS", 3, [this]() {
        return this->getState() == State::Open && this->getMenu().currentPage() == GameMenu::Page::Graphics;
    });
    key("ESC", SDL_SCANCODE_ESCAPE);
    key("ESC", SDL_SCANCODE_ESCAPE);
    check("closed again", 3, [this]() { return this->getState() == State::Running; });

    // ---- a real flight
    step("start mission MISN-1A", 0, nullptr, [this]() {
        SCStrike *strike = new SCStrike();
        strike->init();
        strike->setMission("MISN-1A.IFF");
        this->addActivity(strike);
    });
    check("flying MISN-1A", 120, [this]() { return this->topIs<SCStrike>(); });
    key("ESC in flight", SDL_SCANCODE_ESCAPE);
    check("ESC in flight opens the menu (flight frozen below)", 3, [this]() {
        return this->getState() == State::Open && this->getMenu().currentPage() == GameMenu::Page::Main;
    });
    shot("10_options_in_flight");
    // flight layout: 7 buttons (RESUME .. GAMEPLAY, QUIT MISSION, QUIT GAME) in a panel on the left (x 8..208, the
    // objectives on the right), panel top 24, first center y 81, step 27
    click("click RESUME in flight", 108, 81);
    check("RESUME returns to the flight", 3, [this]() { return this->getState() == State::Running && this->topIs<SCStrike>(); });
    check("still flying 60 frames later", 60, [this]() { return this->topIs<SCStrike>(); });
    shot("11_flight_after_resume");
    key("ESC in flight", SDL_SCANCODE_ESCAPE);
    check("menu open again in flight", 3, [this]() { return this->getState() == State::Open; });
    click("click QUIT MISSION", 108, 216);
    check("QUIT MISSION asks first", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::ConfirmQuitMission; });
    shot("12_quit_mission_question");
    click("click YES", 177, 147);
    check("the mission ended and the main menu is back", 90, [this]() { return this->topIs<SCMainMenu>() && this->getState() == State::Running; });

    // ---- SKIP LANDING during the automatic landing
    static LandingStrike *landing = nullptr;
    step("start mission MISN-1A for the landing", 0, nullptr, [this]() {
        landing = new LandingStrike();
        landing->init();
        landing->setMission("MISN-1A.IFF");
        this->addActivity(landing);
    });
    step("autopilot on the LAND nav point", 120, nullptr, []() { landing->startLanding(); });
    check("the automatic landing is under way", 60, []() { return landing->canSkipLanding(); });
    key("ESC during the landing", SDL_SCANCODE_ESCAPE);
    check("menu open during the landing", 3, [this]() { return this->getState() == State::Open; });
    shot("14_options_during_landing");
    // 8 buttons (SKIP LANDING added after GAMEPLAY): panel top 11, first center y 68, step 27
    click("click SKIP LANDING", 108, 203);
    check("SKIP LANDING ends the flight landed, main menu back", 120,
          [this]() { return this->topIs<SCMainMenu>() && this->getState() == State::Running; });

    // QUIT GAME asks, NO keeps the game
    key("ESC", SDL_SCANCODE_ESCAPE);
    click("click QUIT GAME", 240, 230);
    check("QUIT GAME asks first", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::ConfirmQuitGame; });
    shot("13_quit_game_question");
    click("click NO", 302, 147);
    check("NO returns to the first page", 2, [this]() { return this->getMenu().currentPage() == GameMenu::Page::Main; });
    key("ESC", SDL_SCANCODE_ESCAPE);
    check("game still running after NO", 3, [this]() { return this->getState() == State::Running && this->topIs<SCMainMenu>(); });
}

int main(int argc, char *argv[]) {
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    Config &config = Config::getInstance();
    config.load("./assets/config.ini");
    GameTimer::getInstance().setTimer(std::make_unique<DesktopTimer>());
    SCRenderer::setInstance(std::make_unique<SCRenderer>());
    RSScreen::setInstance(std::make_unique<RSScreen>());
    GameEngine::setInstance(std::make_unique<MenuTestEngine>());

    RSScreen &screen = RSScreen::instance();
    Loader &loader = Loader::getInstance();
    AssetManager &assets = AssetManager::getInstance();
    config.setString("Window", "fullscreen", "false");
    screen.init(1280, 800, false);
    SDL_HideWindow(screen.getSDLWindow());
    config.setInt("Window", "width", screen.width);
    config.setInt("Window", "height", screen.height);
    screen.is_spfx_finished = true;
    assets.SetBase("./assets");
    loader.init();
    loader.startLoading([](Loader *loader) {
        AssetManager &assets = AssetManager::getInstance();
        std::vector<std::string> cdTreFiles = {"BIGTRE.TRE", "LILTRE.TRE", "VOCLIST.TRE"};
        assets.ReadISOImage("./SC.DAT");
        assets.init(cdTreFiles);
        assets.intel_root_path = "..\\..\\DATA\\INTEL\\";
        assets.mission_root_path = "..\\..\\DATA\\MISSIONS\\";
        assets.object_root_path = "..\\..\\DATA\\OBJECTS\\";
        assets.sound_root_path = "..\\..\\DATA\\SOUND\\";
        assets.texture_root_path = "..\\..\\DATA\\TXM\\";
        assets.gameflow_root_path = "..\\..\\DATA\\GAMEFLOW\\";
        assets.gameflow_filename = assets.gameflow_root_path + "GAMEFLOW.IFF";
        assets.optshps_filename = assets.gameflow_root_path + "OPTSHPS.PAK";
        assets.optpals_filename = assets.gameflow_root_path + "OPTPALS.PAK";
        assets.optfont_filename = assets.gameflow_root_path + "OPTFONT.IFF";
        assets.navmap_filename = "..\\..\\DATA\\COCKPITS\\NAVMAP.IFF";
        assets.conv_pak_filename = assets.gameflow_root_path + "CONVSHPS.PAK";
        assets.option_filename = assets.gameflow_root_path + "OPTIONS.IFF";
        assets.conv_data_filename = assets.gameflow_root_path + "CONVDATA.IFF";
        assets.conv_pal_filename = assets.gameflow_root_path + "CONVPALS.PAK";
        assets.txm_filename = assets.texture_root_path + "TXMPACK.PAK";
        assets.acc_filename = assets.texture_root_path + "ACCPACK.PAK";
        assets.convpak_filename = assets.gameflow_root_path + "CONV.PAK";
        RSMixer::getInstance().init();
        RSFontManager::getInstance().init();
        ConvAssetManager::getInstance().init();
        RSSound::getInstance().init();
        loader->setProgress(100.0f);
    });
    while (!loader.isLoadingComplete()) {
        loader.runFrame();
        screen.refresh();
        SDL_PumpEvents();
    }
    MenuTestEngine *game = static_cast<MenuTestEngine *>(&GameEngine::instance());
    game->let_mouse_escape = true; // never grab or move the real mouse pointer
    game->init();
    SDL_JoystickUpdate();
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        SDL_Joystick *joy = SDL_JoystickFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        printf("joystick J%d: %s, gamepad %s, %d axes, %d buttons, %d hats", i + 1, SDL_JoystickNameForIndex(i),
               SDL_IsGameController(i) ? "yes" : "no", joy ? SDL_JoystickNumAxes(joy) : -1, joy ? SDL_JoystickNumButtons(joy) : -1,
               joy ? SDL_JoystickNumHats(joy) : -1);
        if (joy != nullptr) {
            printf(", axis values");
            for (int a = 0; a < SDL_JoystickNumAxes(joy); a++) {
                printf(" %d", (int)SDL_JoystickGetAxis(joy, a));
            }
        }
        printf("\n");
    }
    game->buildScript();
    SCMainMenu *mainMenu = new SCMainMenu();
    mainMenu->init();
    game->addActivity(mainMenu);
    game->run();
    printf("menu_check: the game loop ended before the script\n");
    return 2;
}
