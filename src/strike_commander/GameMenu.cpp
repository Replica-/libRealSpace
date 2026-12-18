#include "../strike_commander/precomp.h"
#include "GameMenu.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include "../engine/EventManager.h"
#include "GameInput.h"
#include "GameSettings.h"
#include "../strike_commander/SCFlightOptions.h"

namespace gamemenu {

namespace {

const int ROW_H = 18;
const int ROW_STEP = 24;
const int LIST_ROWS = 10;
const uint32_t CAPTURE_TIMEOUT_MS = 20000;
const int AXIS_THRESHOLD = 10000; // about a third of the travel of a full axis

InputAction sim(SimActionOfst offset) { return CreateAction(InputAction::SIM_START, offset); }

std::string upper(std::string text) {
    for (char &c : text) {
        c = (char)toupper((unsigned char)c);
    }
    return text;
}

SDL_Joystick *joystickAt(int index) {
    if (index < 0 || index >= SDL_NumJoysticks()) {
        return nullptr;
    }
    return SDL_JoystickFromInstanceID(SDL_JoystickGetDeviceInstanceID(index));
}

bool isDeviceBinding(const InputBinding &b) {
    return b.type == InputType::GAMEPAD_BUTTON || b.type == InputType::GAMEPAD_AXIS || b.type == InputType::JOYSTICK_BUTTON ||
           b.type == InputType::JOYSTICK_AXIS || b.type == InputType::JOYSTICK_HAT;
}

bool sameBinding(const InputBinding &a, const InputBinding &b) {
    return a.type == b.type && a.deviceId == b.deviceId && a.code == b.code && a.modifiers == b.modifiers;
}

std::string bindingName(const InputBinding &b) {
    static const char *hatNames[4] = {"UP", "RIGHT", "DOWN", "LEFT"};
    const std::string joy = "J" + std::to_string((b.deviceId >= 0 ? b.deviceId : 0) + 1) + " ";
    switch (b.type) {
    case InputType::KEYBOARD: {
        std::string name;
        if (b.modifiers & KEY_MOD_CTRL) {
            name += "CTRL ";
        }
        if (b.modifiers & KEY_MOD_SHIFT) {
            name += "SHIFT ";
        }
        if (b.modifiers & KEY_MOD_ALT) {
            name += "ALT ";
        }
        return name + upper(SDL_GetScancodeName((SDL_Scancode)b.code));
    }
    case InputType::MOUSE_BUTTON:
        return "MOUSE " + std::to_string(b.code);
    case InputType::GAMEPAD_BUTTON: {
        const char *name = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)b.code);
        return "PAD " + upper(name != nullptr ? name : std::to_string(b.code));
    }
    case InputType::GAMEPAD_AXIS: {
        const char *name = SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)b.code);
        return "PAD " + upper(name != nullptr ? name : std::to_string(b.code));
    }
    case InputType::JOYSTICK_BUTTON:
        return joy + "BUTTON " + std::to_string(b.code + 1);
    case InputType::JOYSTICK_AXIS:
        return joy + "AXIS " + std::to_string(b.code + 1) + (b.scale < 0 ? " INV" : "");
    case InputType::JOYSTICK_HAT:
        return joy + "HAT " + hatNames[b.code % 4];
    default:
        return "?";
    }
}

}  // namespace

const std::vector<GameMenu::BindRow> &GameMenu::rows() {
    static const std::vector<BindRow> list = {
        {"ROLL AXIS", sim(SimActionOfst::CONTROLLER_STICK_LEFT_X), true, "MOVE THE STICK RIGHT", false},
        {"PITCH AXIS", sim(SimActionOfst::CONTROLLER_STICK_LEFT_Y), true, "PUSH THE STICK FORWARD", false},
        {"THROTTLE AXIS", ACTION_THROTTLE_AXIS, true, "PUSH THROTTLE TO FULL", false},
        {"RUDDER AXIS", ACTION_RUDDER_AXIS, true, "RIGHT PEDAL OR TWIST RIGHT", false},
        {"LOOK SIDE AXIS", sim(SimActionOfst::CONTROLLER_STICK_RIGHT_X), true, "MOVE IT TO THE RIGHT", false},
        {"LOOK UP AXIS", sim(SimActionOfst::CONTROLLER_STICK_RIGHT_Y), true, "MOVE IT UP", false},
        {"FIRE WEAPON", sim(SimActionOfst::FIRE_PRIMARY), false, "", true},
        {"FIRE GUN", sim(SimActionOfst::FIRE_GUN), false, "", true},
        {"FIRE MISSILE", sim(SimActionOfst::FIRE_MISSILE), false, "", true},
        {"TARGET CLOSEST", sim(SimActionOfst::TARGET_CLOSEST), false, "", true},
        {"SELECT WEAPON", sim(SimActionOfst::MDFS_WEAPONS), false, "", true},
        {"TARGET NEAREST", sim(SimActionOfst::TARGET_NEAREST), false, "", true},
        {"RADAR DISPLAY", sim(SimActionOfst::MDFS_RADAR), false, "", true},
        {"RADAR MODE", sim(SimActionOfst::RADAR_MODE_TOGGLE), false, "", true},
        {"DAMAGE DISPLAY", sim(SimActionOfst::MDFS_DAMAGE), false, "", true},
        {"WEAPON MODE", sim(SimActionOfst::WEAPON_MODE_TOGGLE), false, "", true},
        {"CHAFF", sim(SimActionOfst::CHAFF), false, "", true},
        {"FLARE", sim(SimActionOfst::FLARE), false, "", true},
        {"THROTTLE UP", sim(SimActionOfst::THROTTLE_UP), false, "", true},
        {"THROTTLE DOWN", sim(SimActionOfst::THROTTLE_DOWN), false, "", true},
        {"THROTTLE IDLE", sim(SimActionOfst::THROTTLE_10), false, "", true},
        {"AFTERBURNER", sim(SimActionOfst::THROTTLE_100), false, "", true},
        {"STICK FORWARD", sim(SimActionOfst::PITCH_UP), false, "", true},
        {"STICK BACK", sim(SimActionOfst::PITCH_DOWN), false, "", true},
        {"ROLL LEFT", sim(SimActionOfst::ROLL_LEFT), false, "", true},
        {"ROLL RIGHT", sim(SimActionOfst::ROLL_RIGHT), false, "", true},
        {"RUDDER LEFT", sim(SimActionOfst::RUDDER_LEFT), false, "", true},
        {"RUDDER RIGHT", sim(SimActionOfst::RUDDER_RIGHT), false, "", true},
        {"LANDING GEAR", sim(SimActionOfst::LANDING_GEAR), false, "", true},
        {"BRAKES", sim(SimActionOfst::TOGGLE_BRAKES), false, "", true},
        {"FLAPS", sim(SimActionOfst::TOGGLE_FLAPS), false, "", true},
        {"AUTOPILOT", sim(SimActionOfst::AUTOPILOT), false, "", true},
        {"NAV MAP", sim(SimActionOfst::SHOW_NAVMAP), false, "", true},
        {"RADIO", sim(SimActionOfst::COMM_RADIO), false, "", true},
        {"EJECT", sim(SimActionOfst::EJECT), false, "", true},
        {"PAUSE", sim(SimActionOfst::PAUSE), false, "", true},
        {"MOUSE FLIGHT", sim(SimActionOfst::TOGGLE_MOUSE), false, "", true},
        {"COCKPIT VIEW", sim(SimActionOfst::LOOK_FORWARD), false, "", true},
        {"LOOK LEFT", sim(SimActionOfst::LOOK_LEFT), false, "", true},
        {"LOOK RIGHT", sim(SimActionOfst::LOOK_RIGHT), false, "", true},
        {"LOOK BEHIND", sim(SimActionOfst::LOOK_BEHIND), false, "", true},
        {"FREE COCKPIT LOOK", sim(SimActionOfst::VIEW_COCKPIT), false, "", true},
        {"CHASE CAMERA", sim(SimActionOfst::VIEW_BEHIND), false, "", true},
        {"TARGET CAMERA", sim(SimActionOfst::VIEW_TARGET), false, "", true},
        {"WEAPON CAMERA", sim(SimActionOfst::VIEW_WEAPONS), false, "", true},
        {"EYES ON TARGET", sim(SimActionOfst::EYES_ON_TARGET), false, "", true},
        {"RADAR ZOOM IN", sim(SimActionOfst::RADAR_ZOOM_IN), false, "", true},
        {"RADAR ZOOM OUT", sim(SimActionOfst::RADAR_ZOOM_OUT), false, "", true},
        {"OPTIONS MENU", ACTION_OPEN_MENU, false, "", false},
    };
    return list;
}

void GameMenu::open(const Context &ctx, Page startPage) {
    this->context = ctx;
    this->page = startPage;
    this->opened = true;
    this->capture.active = false;
    this->status.clear();
}

MenuInput GameMenu::readInput() {
    EventManager &em = EventManager::getInstance();
    MenuInput in;
    em.getMousePosition(in.mouseX, in.mouseY);
    in.leftDown = em.isMouseButtonPressed(SDL_BUTTON_LEFT);
    in.leftPressed = em.isMouseButtonJustPressed(SDL_BUTTON_LEFT);
    in.rightDown = em.isMouseButtonPressed(SDL_BUTTON_RIGHT);
    in.rightPressed = em.isMouseButtonJustPressed(SDL_BUTTON_RIGHT);
    in.wheel = em.getMouseWheel();
    in.escape = em.isKeyJustPressed(SDL_SCANCODE_ESCAPE);
    in.enter = em.isKeyJustPressed(SDL_SCANCODE_RETURN) || em.isKeyJustPressed(SDL_SCANCODE_KP_ENTER);
    const bool alt = em.isKeyPressed(SDL_SCANCODE_LALT) || em.isKeyPressed(SDL_SCANCODE_RALT);
    in.altO = alt && em.isKeyJustPressed(SDL_SCANCODE_O);
    in.menuButton = InputActionSystem::getInstance().isActionJustPressed(ACTION_OPEN_MENU);
    for (int code = SDL_SCANCODE_A; code < SDL_NUM_SCANCODES; code++) {
        if (em.isKeyJustPressed((SDL_Scancode)code)) {
            in.keysPressed.push_back(code);
        }
    }
    return in;
}

GameMenu::Result GameMenu::frame(const MenuInput &input) {
    if (!this->opened || !this->ui.init()) {
        return Result::None;
    }
    RSScreen &screen = RSScreen::getInstance();
    const bool captureBefore = this->capture.active;
    if (this->capture.active) {
        this->updateCapture(input);
    }
    const bool escape = input.escape;

    GLint savedViewport[4];
    glGetIntegerv(GL_VIEWPORT, savedViewport);
    int drawableW = screen.width;
    int drawableH = screen.height;
    if (screen.getSDLWindow() != nullptr) {
        SDL_GL_GetDrawableSize(screen.getSDLWindow(), &drawableW, &drawableH);
    }
    glViewport(0, 0, drawableW, drawableH);

    const bool blocked = captureBefore || this->capture.active;
    this->ui.begin((float)input.mouseX, (float)input.mouseY, (float)screen.logical_width, (float)screen.logical_height,
                   !blocked && input.leftDown, !blocked && input.leftPressed);
    this->ui.setRightPressed(!blocked && input.rightPressed);
    if (this->page == Page::Controls && !blocked && input.wheel != 0) {
        this->scroll -= input.wheel * 2;
    }

    const bool wasFullscreen = GameSettings::get().fullscreen;
    Result result = Result::None;
    switch (this->page) {
    case Page::Main:
        result = this->mainPage();
        break;
    case Page::Controls:
        this->controlsPage();
        break;
    case Page::Graphics:
        this->graphicsPage();
        break;
    case Page::Sound:
        this->soundPage();
        break;
    case Page::Gameplay:
        this->gameplayPage();
        break;
    case Page::ConfirmQuitMission:
        result = this->confirmPage("QUIT THIS MISSION", Result::QuitMission, input);
        break;
    case Page::ConfirmQuitGame:
        result = this->confirmPage("QUIT TO DESKTOP", Result::QuitGame, input);
        break;
    }
    this->ui.end();
    glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
    if (wasFullscreen != GameSettings::get().fullscreen) {
        // the window changed size: let the screen place its viewport again
        screen.openScreen();
    }

    // ESC: cancels an assignment, then goes back to the first page, then closes the menu
    if (escape && !captureBefore && result == Result::None) {
        if (this->page == Page::Main) {
            result = Result::Close;
        } else {
            this->page = Page::Main;
            this->status.clear();
        }
    }
    if (result != Result::None) {
        this->opened = false;
    }
    return result;
}

GameMenu::Result GameMenu::mainPage() {
    struct Item {
        const char *text;
        int id;
    };
    std::vector<Item> items = {{"RESUME", 0}, {"CONTROLS", 1}, {"DISPLAY", 2}, {"SOUND", 3}, {"GAMEPLAY", 4}};
    if (this->context.escapeLabel != nullptr) {
        items.push_back({this->context.escapeLabel, 5});
    }
    if (this->context.autoLanding) {
        items.push_back({"SKIP LANDING", 6});
    }
    if (this->context.inMission) {
        items.push_back({"QUIT MISSION", 7});
    }
    items.push_back({"QUIT GAME", 8});
    const int buttonH = 22;
    const int buttonStep = 27;
    // in a mission the objectives take the right side and the options move left
    const bool objectives = this->context.inMission && (!this->context.objectives.empty() || !this->context.progress.empty());
    const int panelW = objectives ? 228 : 300;
    const int margin = objectives ? 14 : 28;
    const int panelH = 56 + (int)items.size() * buttonStep + 6;
    const int panelX = objectives ? 8 : (GameUI::UI_W - panelW) / 2;
    const int panelY = (GameUI::UI_H - panelH) / 2;
    this->ui.panel(panelX, panelY, panelW, panelH);
    this->ui.label("OPTIONS", panelX + panelW / 2, panelY + 14, 2);
    if (objectives) {
        const int x = panelX + panelW + 8;
        const int h = (std::max)(panelH, 200);
        this->objectivesPanel(x, (GameUI::UI_H - h) / 2, GameUI::UI_W - 8 - x, h);
    }
    int y = panelY + 46;
    Result result = Result::None;
    this->ui.setButtonTextScale(2);
    for (const Item &item : items) {
        if (this->ui.button(panelX + margin, y, panelW - 2 * margin, buttonH, item.text)) {
            switch (item.id) {
            case 0:
                result = Result::Close;
                break;
            case 1:
                this->page = Page::Controls;
                break;
            case 2:
                this->page = Page::Graphics;
                break;
            case 3:
                this->page = Page::Sound;
                break;
            case 4:
                this->page = Page::Gameplay;
                break;
            case 5:
                result = Result::SkipScene;
                break;
            case 6:
                result = Result::SkipLanding;
                break;
            case 7:
                this->page = Page::ConfirmQuitMission;
                break;
            case 8:
                this->page = Page::ConfirmQuitGame;
                break;
            }
        }
        y += buttonStep;
    }
    this->ui.setButtonTextScale(1);
    return result;
}

// The mission's nav points in order, flown ones ticked and the current one marked, each with the text the nav map
// shows for it, then the progress lines. Words wrap to the panel; what does not fit is left out.
void GameMenu::objectivesPanel(int x, int y, int w, int h) {
    this->ui.panel(x, y, w, h);
    this->ui.label("OBJECTIVES", x + w / 2, y + 14, 2);
    const int lineH = 10;
    const int left = x + 12;
    const int right = x + w - 12;
    const int bottom = y + h - 10;
    int ty = y + 42;
    // word wrap from column `from`; false once the panel is full
    auto put = [&](const std::string &text, int from) -> bool {
        std::string line;
        size_t pos = 0;
        while (pos <= text.size()) {
            size_t end = text.find(' ', pos);
            if (end == std::string::npos) {
                end = text.size();
            }
            std::string word = text.substr(pos, end - pos);
            pos = end + 1;
            if (word.empty()) {
                continue;
            }
            std::string attempt = line.empty() ? word : line + " " + word;
            if (!line.empty() && from + this->ui.measure(attempt.c_str()) > right) {
                if (ty + lineH > bottom) {
                    return false;
                }
                this->ui.text(line.c_str(), from, ty);
                ty += lineH;
                line = word;
            } else {
                line = attempt;
            }
        }
        if (!line.empty()) {
            if (ty + lineH > bottom) {
                return false;
            }
            this->ui.text(line.c_str(), from, ty);
            ty += lineH;
        }
        return true;
    };
    // the menu font has no brackets or arrows: a small box marks each nav point, lit green once flown, raised for
    // the current one, sunken and empty for those still to fly
    const int box = 8;
    const int indent = box + 6;
    bool room = true;
    for (size_t i = 0; i < this->context.objectives.size() && room; i++) {
        const Context::Objective &o = this->context.objectives[i];
        if (ty + lineH > bottom) {
            room = false;
            break;
        }
        if (o.state == 2) {
            this->ui.toggle(left, ty - 1, box, box, "", true);
        } else if (o.state == 1) {
            this->ui.toggle(left, ty - 1, box, box, "", false);
        } else {
            this->ui.well(left, ty - 1, box, box);
        }
        // the nav point's own text ("RENDEZVOUS WITH CARGO") says more than its order ("FLY TO WAY POINT")
        const std::string &what = !o.text.empty() ? o.text : (!o.order.empty() ? o.order : std::string("NAV POINT"));
        room = put(std::to_string(i + 1) + ". " + what, left + indent);
        ty += 1;
    }
    if (!this->context.progress.empty() && ty + lineH * 2 <= bottom) {
        ty += 4;
        this->ui.label("PROGRESS", x + w / 2, ty, 1);
        ty += lineH + 2;
        for (const std::string &line : this->context.progress) {
            if (!put(line, left)) {
                break;
            }
        }
    }
}

GameMenu::Result GameMenu::confirmPage(const char *question, Result yes, const MenuInput &input) {
    const int panelW = 320;
    const int panelH = 132;
    const int panelX = (GameUI::UI_W - panelW) / 2;
    const int panelY = (GameUI::UI_H - panelH) / 2;
    this->ui.panel(panelX, panelY, panelW, panelH);
    this->ui.label(question, GameUI::UI_W / 2, panelY + 16, 2);
    Result result = Result::None;
    this->ui.setButtonTextScale(2);
    if (this->ui.button(panelX + 40, panelY + 50, (panelW - 90) / 2, 26, "YES")) {
        result = yes;
    }
    if (this->ui.button(panelX + panelW - 40 - (panelW - 90) / 2, panelY + 50, (panelW - 90) / 2, 26, "NO")) {
        this->page = Page::Main;
    }
    this->ui.setButtonTextScale(1);
    this->ui.label("ENTER CONFIRMS   ESC GOES BACK", GameUI::UI_W / 2, panelY + 96, 1);
    if (input.enter) {
        return yes;
    }
    return result;
}

void GameMenu::changed() {
    GameSettings &s = GameSettings::get();
    s.apply();
    s.save();
}

// DISPLAY: the original game's graphics are always at their highest, only the window is left to choose from.
void GameMenu::graphicsPage() {
    GameSettings &s = GameSettings::get();
    const int panelW = 360;
    const int panelH = 145;
    const int panelX = (GameUI::UI_W - panelW) / 2;
    const int panelY = (GameUI::UI_H - panelH) / 2;
    this->ui.panel(panelX, panelY, panelW, panelH);
    this->ui.label("DISPLAY", GameUI::UI_W / 2, panelY + 12, 2);
    const int x = panelX + 28;
    const int w = panelW - 56;
    int y = panelY + 46;
    bool dirty = false;
    if (this->ui.toggle(x, y, w, ROW_H, "FULLSCREEN", s.fullscreen)) {
        s.fullscreen = !s.fullscreen;
        dirty = true;
    }
    y += ROW_STEP + 2;
    this->ui.label("ORIGINAL GRAPHICS AT THEIR", GameUI::UI_W / 2, y, 1);
    this->ui.label("HIGHEST DETAIL, NO OPTIONS", GameUI::UI_W / 2, y + 11, 1);
    y += 30;
    if (this->ui.button(GameUI::UI_W / 2 - 60, y, 120, ROW_H, "BACK")) {
        this->page = Page::Main;
        this->status.clear();
    }
    if (dirty) {
        this->changed();
    }
}

void GameMenu::soundPage() {
    GameSettings &s = GameSettings::get();
    const int panelW = 380;
    const int panelH = 232;
    const int panelX = (GameUI::UI_W - panelW) / 2;
    const int panelY = (GameUI::UI_H - panelH) / 2;
    this->ui.panel(panelX, panelY, panelW, panelH);
    this->ui.label("SOUND", GameUI::UI_W / 2, panelY + 12, 2);
    const int x = panelX + 24;
    const int w = panelW - 48;
    int y = panelY + 46;
    bool dirty = false;
    // the three switches of the game's own AUDIO screen (Alt+M music, Alt+S sound effects)
    const int third = (w - 2 * 6) / 3;
    this->option(x, y, third, ROW_H, "MUSIC", (int)SCGameOptions::MUSIC);
    this->option(x + third + 6, y, third, ROW_H, "EFFECTS", (int)SCGameOptions::SOUND_FX);
    this->option(x + 2 * (third + 6), y, third, ROW_H, "SPEECH", (int)SCGameOptions::SPEECH);
    y += ROW_STEP + 8;
    auto volume = [&](const char *name, int &value) {
        const int step = this->ui.stepper(x, y, w, ROW_H, (std::string(name) + " VOLUME " + std::to_string(value)).c_str());
        if (step != 0) {
            value = (std::min)(100, (std::max)(0, (value + 5) / 10 * 10 + step * 10));
            dirty = true;
        }
        y += ROW_STEP;
    };
    volume("MUSIC", s.musicVolume);
    volume("EFFECTS", s.effectsVolume);
    int engine = (s.engineVolume * 100 + 64) / 128;
    volume("ENGINE", engine);
    s.engineVolume = (std::min)(128, engine * 128 / 100);
    y += 8;
    if (this->ui.button(GameUI::UI_W / 2 - 60, y, 120, ROW_H, "BACK")) {
        this->page = Page::Main;
    }
    if (dirty) {
        this->changed();
    }
}

// One of the game's flight options (SCGameOptions): a switch that is kept in config.ini and reaches the flight in progress.
bool GameMenu::option(int x, int y, int w, int h, const char *text, int id) {
    const SCGameOptions::Id option = (SCGameOptions::Id)id;
    const bool on = SCGameOptions::get(option);
    if (!this->ui.toggle(x, y, w, h, text, on)) {
        return false;
    }
    SCGameOptions::set(option, !on);
    if (option == SCGameOptions::UNLIMITED_AMMO) {
        GameSettings::get().infiniteAmmo = !on;
    }
    this->gameOptionsChanged = true;
    this->changed();
    return true;
}

void GameMenu::gameplayTab(int x, int y, int w) {
    GameSettings &s = GameSettings::get();
    const int colW = (w - 8) / 2;
    const int x2 = x + colW + 8;
    const int rowH = 20;
    const int rowStep = 26;
    auto left = [&](int row, const char *text, SCGameOptions::Id id) { this->option(x, y + row * rowStep, colW, rowH, text, (int)id); };
    auto right = [&](int row, const char *text, SCGameOptions::Id id) { this->option(x2, y + row * rowStep, colW, rowH, text, (int)id); };
    bool dirty = false;
    switch (this->tab) {
    case Tab::Difficulty: {
        static const char *names[3] = {"ACE", "VETERAN", "ROOKIE"};
        static const char *notes[3] = {"ENEMY PILOTS AT FULL SKILL",
                                       "HALF SKILL, SOME HELP SWITCHED ON",
                                       "QUARTER SKILL, ALL HELP SWITCHED ON"};
        const int third = (w - 2 * 6) / 3;
        for (int i = 0; i < 3; i++) {
            // the presets are listed ROOKIE, VETERAN, ACE from the left, level 2, 1, 0
            const int level = 2 - i;
            if (this->ui.toggle(x + i * (third + 6), y, third, 22, names[level], SCGameOptions::difficulty() == level)) {
                SCGameOptions::applyPreset(level);
                s.infiniteAmmo = SCGameOptions::get(SCGameOptions::UNLIMITED_AMMO);
                this->gameOptionsChanged = true;
                this->status = "ENEMY SKILL AND OPTIONS CHANGED AT ONCE";
                dirty = true;
            }
        }
        this->ui.text(notes[SCGameOptions::difficulty()], x + 2, y + 34);
        if (this->ui.button(x, y + 62, w, 20, "RESET FLIGHT OPTIONS TO ORIGINAL")) {
            SCGameOptions::resetDefaults();
            s.infiniteAmmo = SCGameOptions::get(SCGameOptions::UNLIMITED_AMMO);
            this->gameOptionsChanged = true;
            this->status = "FLIGHT OPTIONS RESET";
            dirty = true;
        }
        break;
    }
    case Tab::Flight: {
        left(0, "REALISTIC STALLS", SCGameOptions::STALLS);
        right(0, "EASY LANDINGS", SCGameOptions::EASY_LANDINGS);
        left(1, "MIDAIR COLLISIONS", SCGameOptions::MIDAIR_COLLISIONS);
        right(1, "SHOW WEAPONS ON JET", SCGameOptions::SHOW_WEAPONS);
        if (this->ui.toggle(x, y + 2 * rowStep, colW, rowH, "INVERT STICK PITCH", s.invertPitchAxis)) {
            s.invertPitchAxis = !s.invertPitchAxis;
            dirty = true;
        }
        const std::string text = std::string("THROTTLE RANGE ") + GameSettings::throttleRangeName(s.throttleRange);
        const int step = this->ui.stepper(x2, y + 2 * rowStep, colW, rowH, text.c_str());
        if (step != 0) {
            s.throttleRange = (s.throttleRange + step + 4) % 4;
            dirty = true;
        }
        // live position of the lever, so the range can be checked without flying
        float lever = 0.0f;
        std::string reading;
        const std::vector<InputBinding> *bound = InputActionSystem::getInstance().getBindings(ACTION_THROTTLE_AXIS);
        if (bound == nullptr || bound->empty()) {
            reading = "NO THROTTLE AXIS ASSIGNED";
        } else if (s.throttleLever(lever)) {
            reading = "THROTTLE LEVER AT " + std::to_string((int)std::lround(10.0f + lever * 90.0f)) + " PERCENT";
        } else {
            reading = "MOVE THROTTLE END TO END";
        }
        this->ui.label(reading.c_str(), x2 + colW / 2, y + 3 * rowStep + 2, 1);
        break;
    }
    case Tab::Weapons:
        left(0, "UNLIMITED AMMUNITION", SCGameOptions::UNLIMITED_AMMO);
        right(0, "EASY GUN HITS", SCGameOptions::EASY_GUN_HITS);
        left(1, "AUTOMATIC TARGETING", SCGameOptions::AUTO_TARGET);
        right(1, "SMART TARGETING", SCGameOptions::SMART_TARGETING);
        left(2, "360 TARGET LOCK", SCGameOptions::TARGET_LOCK_360);
        break;
    case Tab::Cockpit:
        left(0, "PITCH LADDER", SCGameOptions::LADDER);
        right(0, "SMART RADAR", SCGameOptions::SMART_RADAR);
        left(1, "SPEED AND ALT TAPES", SCGameOptions::TAPES);
        right(1, "360 DEGREE AIR RADAR", SCGameOptions::AA_RADAR_360);
        left(2, "SUN GLARE", SCGameOptions::SUN_GLARE);
        right(2, "SMART GROUND RADAR", SCGameOptions::SMART_RAW_SCOPE);
        left(3, "G EFFECTS", SCGameOptions::G_EFFECTS);
        break;
    case Tab::Cameras:
        left(0, "AUTO CAMERA SWITCH", SCGameOptions::AUTO_SWITCHING);
        right(0, "VICTIM VIEW", SCGameOptions::VICTIM_VIEW);
        left(1, "WEAPON CAMERA", SCGameOptions::WEAPON_CAMERA);
        right(1, "TERRAIN IN GUN CAM", SCGameOptions::TERRAIN_GUN_CAMERA);
        break;
    }
    if (dirty) {
        this->changed();
    }
}

void GameMenu::gameplayPage() {
    const int panelW = 440;
    const int panelH = 252;
    const int panelX = (GameUI::UI_W - panelW) / 2;
    const int panelY = (GameUI::UI_H - panelH) / 2;
    this->ui.panel(panelX, panelY, panelW, panelH);
    this->ui.label("GAMEPLAY", GameUI::UI_W / 2, panelY + 12, 2);
    const int x = panelX + 16;
    const int w = panelW - 32;
    static const struct {
        const char *name;
        Tab tab;
    } tabs[5] = {{"SKILL", Tab::Difficulty}, {"FLIGHT", Tab::Flight}, {"WEAPONS", Tab::Weapons},
                 {"COCKPIT", Tab::Cockpit}, {"CAMERAS", Tab::Cameras}};
    const int tabW = (w - 4 * 4) / 5;
    for (int i = 0; i < 5; i++) {
        if (this->ui.toggle(x + i * (tabW + 4), panelY + 44, tabW, 20, tabs[i].name, this->tab == tabs[i].tab)) {
            this->tab = tabs[i].tab;
            this->status.clear();
        }
    }
    this->gameplayTab(x, panelY + 78, w);
    if (!this->status.empty()) {
        this->ui.label(this->status.c_str(), GameUI::UI_W / 2, panelY + panelH - 52, 1);
    }
    if (this->ui.button(GameUI::UI_W / 2 - 60, panelY + panelH - 36, 120, ROW_H, "BACK")) {
        this->page = Page::Main;
        this->status.clear();
    }
}

void GameMenu::controlsPage() {
    const std::vector<BindRow> &list = rows();
    const int panelX = 8;
    const int panelY = 6;
    const int panelW = GameUI::UI_W - 16;
    const int panelH = GameUI::UI_H - 12;
    this->ui.panel(panelX, panelY, panelW, panelH);
    this->ui.label("CONTROLS", GameUI::UI_W / 2, panelY + 8, 2);
    const int nameX = panelX + 14;
    const int keyX = panelX + 188;
    const int keyW = 120;
    const int joyX = keyX + keyW + 4;
    const int joyW = panelX + panelW - 14 - joyX;
    const int headerY = panelY + 30;
    this->ui.text("ACTION", nameX, headerY);
    this->ui.label("KEYBOARD", keyX + keyW / 2, headerY, 1);
    this->ui.label("JOYSTICK", joyX + joyW / 2, headerY, 1);
    const int listY = headerY + 16;
    const int rowStep = 20;
    const int maxScroll = (std::max)(0, (int)list.size() - LIST_ROWS);
    this->scroll = (std::min)(maxScroll, (std::max)(0, this->scroll));
    this->ui.well(panelX + 8, listY - 2, panelW - 16, LIST_ROWS * rowStep + 3);
    for (int i = 0; i < LIST_ROWS && this->scroll + i < (int)list.size(); i++) {
        const int index = this->scroll + i;
        const BindRow &row = list[index];
        const int y = listY + i * rowStep;
        this->ui.text(row.name, nameX, y + 5);
        const bool capturingKey = this->capture.active && this->capture.row == index && !this->capture.joystick;
        const bool capturingJoy = this->capture.active && this->capture.row == index && this->capture.joystick;
        // keyboard cell
        if (row.axis) {
            bool off = false;
            this->ui.toggle(keyX, y, keyW, 17, "-", off);
        } else if (!row.keyAllowed) {
            bool off = false;
            this->ui.toggle(keyX, y, keyW, 17, "ESCAPE", off);
        } else {
            const std::string text = capturingKey ? "PRESS A KEY" : this->describe(row, false);
            if (this->ui.toggle(keyX, y, keyW, 17, text.c_str(), capturingKey)) {
                this->startCapture(index, false);
            } else if (this->ui.rightClicked(keyX, y, keyW, 18)) {
                this->clearBindings(row, false);
            }
        }
        // joystick cell
        const std::string joyText = capturingJoy ? (row.axis ? "MOVE THE AXIS" : "PRESS A BUTTON") : this->describe(row, true);
        if (this->ui.toggle(joyX, y, joyW, 17, joyText.c_str(), capturingJoy)) {
            this->startCapture(index, true);
        } else if (this->ui.rightClicked(joyX, y, joyW, 18)) {
            this->clearBindings(row, true);
        }
    }
    const int buttonsY = listY + LIST_ROWS * rowStep + 8;
    const int bw = 100;
    int bx = panelX + 14;
    if (this->ui.button(bx, buttonsY, bw, 18, "UP")) {
        this->scroll -= LIST_ROWS - 1;
    }
    bx += bw + 6;
    if (this->ui.button(bx, buttonsY, bw, 18, "DOWN")) {
        this->scroll += LIST_ROWS - 1;
    }
    bx += bw + 6;
    if (this->ui.button(bx, buttonsY, bw, 18, "DEFAULTS")) {
        this->resetBindings();
    }
    bx += bw + 6;
    if (this->ui.button(bx, buttonsY, panelX + panelW - 14 - bx, 18, "BACK")) {
        this->capture.active = false;
        this->page = Page::Main;
        this->status.clear();
    }
    std::string hint;
    if (this->capture.active) {
        const BindRow &row = list[this->capture.row];
        hint = this->capture.joystick ? (row.axis ? std::string(row.hint) : std::string("PRESS A JOYSTICK BUTTON OR HAT"))
                                      : std::string("PRESS A KEY");
        hint += "  ESC CANCELS";
    } else if (!this->status.empty()) {
        hint = this->status;
    } else {
        const int joysticks = SDL_NumJoysticks();
        hint = "CLICK SETS  RIGHT CLICK CLEARS  " +
               (joysticks == 0 ? std::string("NO JOYSTICK") : std::to_string(joysticks) + (joysticks == 1 ? " JOYSTICK" : " JOYSTICKS"));
    }
    this->ui.label(hint.c_str(), GameUI::UI_W / 2, buttonsY + 22, 1);
}

void GameMenu::startCapture(int row, bool joystick) {
    this->capture = Capture();
    this->capture.active = true;
    this->capture.row = row;
    this->capture.joystick = joystick;
    this->capture.started = SDL_GetTicks();
    this->status.clear();
    const int count = SDL_NumJoysticks();
    for (int d = 0; d < count; d++) {
        SDL_Joystick *joy = joystickAt(d);
        std::vector<uint8_t> buttons;
        std::vector<int16_t> axes;
        std::vector<uint8_t> hats;
        if (joy != nullptr) {
            for (int b = 0; b < SDL_JoystickNumButtons(joy); b++) {
                buttons.push_back(SDL_JoystickGetButton(joy, b));
            }
            for (int a = 0; a < SDL_JoystickNumAxes(joy); a++) {
                axes.push_back(SDL_JoystickGetAxis(joy, a));
            }
            for (int h = 0; h < SDL_JoystickNumHats(joy); h++) {
                hats.push_back(SDL_JoystickGetHat(joy, h));
            }
        }
        this->capture.buttons.push_back(buttons);
        this->capture.axes.push_back(axes);
        this->capture.hats.push_back(hats);
    }
}

void GameMenu::updateCapture(const MenuInput &input) {
    const BindRow &row = rows()[this->capture.row];
    if (input.escape) {
        this->capture.active = false;
        return;
    }
    if (SDL_GetTicks() - this->capture.started > CAPTURE_TIMEOUT_MS) {
        this->capture.active = false;
        this->status = this->capture.joystick ? (SDL_NumJoysticks() == 0 ? "NO JOYSTICK FOUND" : "NOTHING MOVED  CLICK TO TRY AGAIN")
                                              : "NO KEY PRESSED";
        return;
    }
    if (!this->capture.joystick) {
        for (int code : input.keysPressed) {
            if (code == SDL_SCANCODE_ESCAPE) {
                continue;
            }
            this->capture.active = false;
            this->assign(row, InputBinding(InputType::KEYBOARD, -1, code, 1.0f, KEY_MOD_NONE));
            return;
        }
        return;
    }
    const int count = (std::min)(SDL_NumJoysticks(), (int)this->capture.buttons.size());
    if (row.axis) {
        // the axis that moved furthest from where it was when the capture started, on any device
        int bestDevice = -1;
        int bestAxis = -1;
        int bestDelta = 0;
        for (int d = 0; d < count; d++) {
            SDL_Joystick *joy = joystickAt(d);
            if (joy == nullptr) {
                continue;
            }
            for (int a = 0; a < (int)this->capture.axes[d].size(); a++) {
                const int delta = (int)SDL_JoystickGetAxis(joy, a) - (int)this->capture.axes[d][a];
                if (std::abs(delta) > std::abs(bestDelta)) {
                    bestDelta = delta;
                    bestDevice = d;
                    bestAxis = a;
                }
            }
        }
        if (bestDevice >= 0 && std::abs(bestDelta) > AXIS_THRESHOLD) {
            this->capture.active = false;
            this->assign(row, InputBinding(InputType::JOYSTICK_AXIS, bestDevice, bestAxis, bestDelta > 0 ? 1.0f : -1.0f));
        }
        return;
    }
    for (int d = 0; d < count; d++) {
        SDL_Joystick *joy = joystickAt(d);
        if (joy == nullptr) {
            continue;
        }
        for (int b = 0; b < (int)this->capture.buttons[d].size(); b++) {
            if (SDL_JoystickGetButton(joy, b) && !this->capture.buttons[d][b]) {
                this->capture.active = false;
                this->assign(row, InputBinding(InputType::JOYSTICK_BUTTON, d, b));
                return;
            }
        }
        static const Uint8 masks[4] = {SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT};
        for (int h = 0; h < (int)this->capture.hats[d].size(); h++) {
            const Uint8 now = SDL_JoystickGetHat(joy, h);
            for (int dir = 0; dir < 4; dir++) {
                if ((now & masks[dir]) && !(this->capture.hats[d][h] & masks[dir])) {
                    this->capture.active = false;
                    this->assign(row, InputBinding(InputType::JOYSTICK_HAT, d, h * 4 + dir));
                    return;
                }
            }
        }
    }
}

// The new binding replaces the row's bindings of the same kind (keyboard, or joystick and gamepad), and is taken away
// from any other action of the list that had it, so one button does one thing.
void GameMenu::assign(const BindRow &row, const InputBinding &binding) {
    InputActionSystem &input = InputActionSystem::getInstance();
    const bool joystick = binding.type != InputType::KEYBOARD;
    if (joystick && row.axis) {
        this->markJoystickCustom();
    }
    this->clearBindings(row, joystick);
    for (const BindRow &other : rows()) {
        if (other.action == row.action) {
            continue;
        }
        const std::vector<InputBinding> *existing = input.getBindings(other.action);
        if (existing == nullptr) {
            continue;
        }
        const std::vector<InputBinding> copy = *existing;
        for (const InputBinding &b : copy) {
            if (sameBinding(b, binding)) {
                input.unbindInput(other.action, b);
                this->status = bindingName(binding) + " MOVED FROM " + other.name;
            }
        }
    }
    input.registerAction(row.action);
    input.bindInput(row.action, binding);
    printf("[menu] controls: %s = %s\n", row.name, bindingName(binding).c_str());
    this->saveBindings();
}

// An axis assigned or cleared by hand: the ready-made VKB setup (SCGameEngine) stops being applied at the start.
void GameMenu::markJoystickCustom() {
    Config &cfg = Config::getInstance();
    if (cfg.getString("Input", "joystick_profile", "auto") != "custom") {
        cfg.setString("Input", "joystick_profile", "custom");
        GameSettings::get().save();
    }
}

void GameMenu::clearBindings(const BindRow &row, bool joystick) {
    if (joystick && row.axis) {
        this->markJoystickCustom();
    }
    InputActionSystem &input = InputActionSystem::getInstance();
    const std::vector<InputBinding> *existing = input.getBindings(row.action);
    if (existing == nullptr) {
        return;
    }
    const std::vector<InputBinding> copy = *existing;
    for (const InputBinding &b : copy) {
        if (joystick ? isDeviceBinding(b) : b.type == InputType::KEYBOARD) {
            input.unbindInput(row.action, b);
        }
    }
    this->saveBindings();
}

void GameMenu::saveBindings() {
    Keyboard *keyboard = GameEngine::getInstance().getKeyboard();
    if (keyboard == nullptr) {
        return;
    }
    keyboard->saveActionBindings(USER_BINDINGS_FILE);
    Config &cfg = Config::getInstance();
    if (cfg.getString("Input", "bindings_file", "") != USER_BINDINGS_FILE) {
        cfg.setString("Input", "bindings_file", USER_BINDINGS_FILE);
        GameSettings::get().save();
    }
}

void GameMenu::resetBindings() {
    Keyboard *keyboard = GameEngine::getInstance().getKeyboard();
    if (keyboard == nullptr || !keyboard->loadActionBindings(DEFAULT_BINDINGS_FILE)) {
        this->status = "DEFAULT CONTROLS NOT FOUND";
        return;
    }
    this->saveBindings();
    Config::getInstance().setString("Input", "joystick_profile", "auto");
    GameSettings::get().save();
    this->status = "CONTROLS RESET TO THE DEFAULTS";
}

std::string GameMenu::describe(const BindRow &row, bool joystick) const {
    const std::vector<InputBinding> *existing = InputActionSystem::getInstance().getBindings(row.action);
    if (existing != nullptr) {
        for (const InputBinding &b : *existing) {
            if (joystick ? isDeviceBinding(b) : b.type == InputType::KEYBOARD) {
                return bindingName(b);
            }
        }
    }
    return "-";
}

}  // namespace gamemenu
