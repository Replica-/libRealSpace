#include "../strike_commander/precomp.h"
#include "SCGameEngine.h"
#include <fstream>
#include "../engine/EventManager.h"
#include "../engine/gametimer.h"
#include "GameInput.h"
#include "GameSettings.h"
#include "SCStrike.h"

using gamemenu::GameMenu;

namespace {

// std::stack keeps its container protected; a derived class may name it
template <class S> const typename S::container_type &containerOf(const S &s) {
    struct Access : S {
        static const typename S::container_type &get(const S &stack) { return stack.*(&Access::c); }
    };
    return Access::get(s);
}

bool fileExists(const std::string &path) {
    std::ifstream f(path);
    return f.good();
}

// Ready-made setup for the player's VKB sticks, found by the name SDL gives them, so it does not matter in which order
// Windows lists them:
// - VKB Space Gunfighter: axis 0 (X) rolls, axis 1 (Y) pitches, axis 5 (Rot Z, the twist, its last axis) is the rudder
//   (strafe left / right);
// - VKB Sim Gladiator NXT: axis 1 (Y) is the throttle; its axis 0 (X) is the rudder only without a Gunfighter.
// It is applied at every start over what the bindings file says for these four axes, until one of them is assigned by hand
// in CONTROLS (that sets [Input] joystick_profile = custom). Pushing forward gives a negative raw value, hence scale -1 for
// pitch and throttle, like the default gamepad bindings.
void applyVkbProfile() {
    Config &cfg = Config::getInstance();
    if (cfg.getString("Input", "joystick_profile", "auto") == "custom") {
        return;
    }
    int gunfighter = -1;
    int gladiator = -1;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        const char *raw = SDL_JoystickNameForIndex(i);
        std::string name = raw != nullptr ? raw : "";
        for (char &c : name) {
            c = (char)toupper((unsigned char)c);
        }
        if (name.find("GUNFIGHTER") != std::string::npos && gunfighter < 0) {
            gunfighter = i;
        } else if (name.find("GLADIATOR") != std::string::npos && gladiator < 0) {
            gladiator = i;
        }
    }
    if (gunfighter < 0 && gladiator < 0) {
        return;
    }
    InputActionSystem &input = InputActionSystem::getInstance();
    auto bindAxis = [&](InputAction action, int device, int axis, float scale) {
        input.registerAction(action);
        if (const std::vector<InputBinding> *existing = input.getBindings(action)) {
            const std::vector<InputBinding> copy = *existing;
            for (const InputBinding &b : copy) {
                if (b.type == InputType::JOYSTICK_AXIS || b.type == InputType::GAMEPAD_AXIS) {
                    input.unbindInput(action, b);
                }
            }
        }
        input.bindInput(action, InputBinding(InputType::JOYSTICK_AXIS, device, axis, scale));
    };
    // stick buttons: VKB button N is SDL button N-1; bound in addition to what the action already has
    auto bindButton = [&](InputAction action, int device, int button) {
        input.registerAction(action);
        InputBinding binding(InputType::JOYSTICK_BUTTON, device, button);
        if (const std::vector<InputBinding> *existing = input.getBindings(action)) {
            for (const InputBinding &b : *existing) {
                if (b.type == binding.type && b.deviceId == binding.deviceId && b.code == binding.code) {
                    return;
                }
            }
        }
        input.bindInput(action, binding);
        // a FIRE WEAPON binding on the same button would fire the selected store as well
        InputAction fire = CreateAction(InputAction::SIM_START, SimActionOfst::FIRE_PRIMARY);
        if (action != fire) {
            if (const std::vector<InputBinding> *fb = input.getBindings(fire)) {
                const std::vector<InputBinding> copy = *fb;
                for (const InputBinding &b : copy) {
                    if (b.type == binding.type && b.deviceId == binding.deviceId && b.code == binding.code) {
                        input.unbindInput(fire, b);
                    }
                }
            }
        }
    };
    if (gunfighter >= 0) {
        bindAxis(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_LEFT_X), gunfighter, 0, 1.0f);
        bindAxis(CreateAction(InputAction::SIM_START, SimActionOfst::CONTROLLER_STICK_LEFT_Y), gunfighter, 1, -1.0f);
        bindAxis(gamemenu::ACTION_RUDDER_AXIS, gunfighter, 5, 1.0f);
        bindButton(CreateAction(InputAction::SIM_START, SimActionOfst::FIRE_GUN), gunfighter, 0);
        bindButton(CreateAction(InputAction::SIM_START, SimActionOfst::FIRE_MISSILE), gunfighter, 1);
        bindButton(CreateAction(InputAction::SIM_START, SimActionOfst::TARGET_CLOSEST), gunfighter, 2);
        printf("[menu] VKB Gunfighter (joystick %d): roll axis 0, pitch axis 1, rudder axis 5 (Rot Z), button 1 gun, button 2 missile, "
               "button 3 nearest target\n", gunfighter + 1);
    }
    if (gladiator >= 0) {
        bindAxis(gamemenu::ACTION_THROTTLE_AXIS, gladiator, 1, -1.0f);
        if (gunfighter < 0) {
            bindAxis(gamemenu::ACTION_RUDDER_AXIS, gladiator, 0, 1.0f);
        }
        printf("[menu] VKB Gladiator NXT (joystick %d): throttle axis 1%s\n", gladiator + 1,
               gunfighter < 0 ? ", rudder axis 0" : "");
    }
}

}  // namespace

void SCGameEngine::init() {
    // The core binds its default keys only when no bindings file is configured and writes them to default_bindings.cfg.
    // Let it do that at every start, so DEFAULTS in the CONTROLS page always has the current defaults, then load the
    // player's own file on top.
    Config &cfg = Config::getInstance();
    const std::string userFile = cfg.getString("Input", "bindings_file", "none");
    cfg.setString("Input", "bindings_file", "none");
    GameEngine::init();
    cfg.setString("Input", "bindings_file", userFile);
    // the CONTROLS page always saves to USER_BINDINGS_FILE: load it whenever it is there, even if config.ini was reset
    std::string bindings = userFile;
    if (fileExists(gamemenu::USER_BINDINGS_FILE)) {
        bindings = gamemenu::USER_BINDINGS_FILE;
        cfg.setString("Input", "bindings_file", bindings);
    }
    if (bindings != "none" && bindings != gamemenu::DEFAULT_BINDINGS_FILE && fileExists(bindings)) {
        m_keyboard->loadActionBindings(bindings);
        printf("[menu] controls loaded from %s\n", bindings.c_str());
    }
    m_keyboard->registerAction(gamemenu::ACTION_THROTTLE_AXIS);
    m_keyboard->registerAction(gamemenu::ACTION_RUDDER_AXIS);
    m_keyboard->registerAction(gamemenu::ACTION_OPEN_MENU);
    applyVkbProfile();
    gamemenu::GameSettings &settings = gamemenu::GameSettings::get();
    settings.load();
    settings.apply();
}

void SCGameEngine::refresh() {
    this->beforeSwap();
    Screen->refresh();
}

SCStrike *SCGameEngine::findMission(bool &onTop) {
    const auto &list = containerOf(this->activities);
    onTop = false;
    for (size_t i = list.size(); i-- > 0;) {
        SCStrike *strike = dynamic_cast<SCStrike *>(list[i]);
        if (strike != nullptr) {
            onTop = i + 1 == list.size();
            return strike;
        }
    }
    return nullptr;
}

void SCGameEngine::captureFrame() {
    int w = 0;
    int h = 0;
    SDL_GL_GetDrawableSize(Screen->getSDLWindow(), &w, &h);
    if (w <= 0 || h <= 0) {
        return;
    }
    if (this->frameTexture == 0) {
        glGenTextures(1, &this->frameTexture);
    }
    glBindTexture(GL_TEXTURE_2D, this->frameTexture);
    if (w != this->frameW || h != this->frameH) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        this->frameW = w;
        this->frameH = h;
    }
    glReadBuffer(GL_BACK);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void SCGameEngine::drawCapturedFrame() {
    int w = 0;
    int h = 0;
    SDL_GL_GetDrawableSize(Screen->getSDLWindow(), &w, &h);
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glViewport(0, 0, w, h);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (this->frameTexture != 0) {
        glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0.0, 1.0, 0.0, 1.0, -1.0, 1.0);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, this->frameTexture);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f);
        glVertex2f(0.0f, 0.0f);
        glTexCoord2f(1.0f, 0.0f);
        glVertex2f(1.0f, 0.0f);
        glTexCoord2f(1.0f, 1.0f);
        glVertex2f(1.0f, 1.0f);
        glTexCoord2f(0.0f, 1.0f);
        glVertex2f(0.0f, 1.0f);
        glEnd();
        glBindTexture(GL_TEXTURE_2D, 0);
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
    }
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void SCGameEngine::openMenu() {
    GameMenu::Context context;
    bool onTop = false;
    SCStrike *mission = this->findMission(onTop);
    context.inMission = mission != nullptr;
    context.autoLanding = mission != nullptr && onTop && mission->canSkipLanding();
    if (mission != nullptr) {
        for (const SCStrike::MissionObjective &o : mission->missionObjectives()) {
            context.objectives.push_back({o.order, o.text, o.state});
        }
        context.progress = mission->missionProgress();
        printf("[menu] objectives:\n");
        for (const auto &o : context.objectives) {
            printf("  %s %s | %s\n", o.state == 2 ? "[X]" : (o.state == 1 ? ">>" : "[ ]"), o.order.c_str(), o.text.c_str());
        }
        for (const auto &line : context.progress) {
            printf("  %s\n", line.c_str());
        }
    }
    IActivity *top = this->activities.empty() ? nullptr : this->activities.top();
    if (dynamic_cast<SCConvPlayer *>(top) != nullptr) {
        context.escapeLabel = "SKIP CONVERSATION";
    } else if (dynamic_cast<SCShot *>(top) != nullptr || dynamic_cast<SCFlicPlayer *>(top) != nullptr ||
               dynamic_cast<SCAnimationPlayer *>(top) != nullptr || dynamic_cast<SCCredit *>(top) != nullptr) {
        context.escapeLabel = "SKIP SCENE";
    } else if (dynamic_cast<SCNavMap *>(top) != nullptr) {
        context.escapeLabel = "CLOSE NAV MAP";
    } else if (dynamic_cast<SCGameFlow *>(top) != nullptr) {
        context.escapeLabel = "EXIT TO MAIN MENU";
    }
    this->menu.open(context, this->openPage);
    this->relativeBefore = SDL_GetRelativeMouseMode() == SDL_TRUE;
    if (!this->let_mouse_escape) {
        // the menu uses the normal pointer, starting in the middle of the window
        SDL_SetRelativeMouseMode(SDL_FALSE);
        SDL_WarpMouseInWindow(Screen->getSDLWindow(), Screen->logical_width / 2, Screen->logical_height / 2);
    }
    Mix_Pause(-1);
    printf("[menu] options menu opened%s\n", context.inMission ? " (mission paused)" : "");
}

void SCGameEngine::closeMenu() {
    if (this->menu.takeGameOptionsChanged()) {
        // the flight options changed in GAMEPLAY / SOUND: the flight in progress takes them over (skill, ammunition, stalls, audio)
        bool onTop = false;
        SCStrike *strike = this->findMission(onTop);
        if (strike != nullptr) {
            strike->applyOptions();
        }
    }
    if (!this->let_mouse_escape) {
        SDL_SetRelativeMouseMode(this->relativeBefore ? SDL_TRUE : SDL_FALSE);
    }
    Mix_Resume(-1);
    printf("[menu] options menu closed\n");
}

void SCGameEngine::handleResult(GameMenu::Result result) {
    bool onTop = false;
    SCStrike *strike = this->findMission(onTop);
    switch (result) {
    case GameMenu::Result::None:
        return;
    case GameMenu::Result::QuitMission:
        if (strike != nullptr) {
            // screens opened from the flight (nav map) close first, the flight ends in its next frame
            const auto &list = containerOf(this->activities);
            bool above = false;
            for (IActivity *activity : list) {
                if (above) {
                    activity->stop();
                }
                above = above || activity == strike;
            }
            strike->quitMission();
            printf("[menu] mission quit from the options menu\n");
        }
        break;
    case GameMenu::Result::QuitGame:
        this->closeMenu();
        this->terminate("Quit from the options menu.");
        return;
    case GameMenu::Result::SkipLanding:
        if (strike != nullptr) {
            strike->skipLanding();
        }
        break;
    case GameMenu::Result::SkipScene:
        this->injectEscape = true;
        break;
    default:
        break;
    }
    this->state = State::Closing;
}

void SCGameEngine::run() {
    while (!this->activities.empty()) {
        if (this->state == State::Running || this->state == State::Opening) {
            GameTimer::getInstance().update();
        }
        this->pumpEvents();
        const gamemenu::MenuInput input = this->readMenuInput();

        IActivity *current = this->activities.top();
        if (!current->isRunning()) {
            this->activities.pop();
            delete current;
            this->refresh();
            Mouse.flushEvents();
            continue;
        }

        if (this->state == State::Running) {
            const bool textInput = EventManager::getInstance().isTextInputActive();
            // in the original ESC skips a cutscene, the CD movie or a conversation: there it reaches the scene
            // (Alt+O and the menu button still open the options menu)
            const bool escapeSkips = dynamic_cast<SCConvPlayer *>(current) != nullptr ||
                                     dynamic_cast<SCShot *>(current) != nullptr ||
                                     dynamic_cast<SCFlicPlayer *>(current) != nullptr ||
                                     dynamic_cast<SCAnimationPlayer *>(current) != nullptr ||
                                     dynamic_cast<SCCredit *>(current) != nullptr;
            SCGameFlow *flow = dynamic_cast<SCGameFlow *>(current);
            if (!textInput && input.escape && flow != nullptr && flow->escapeLeavesScene()) {
                Mouse.flushEvents();
                continue;
            }
            const bool escapeOpens = input.escape && !escapeSkips;
            if (!textInput && (escapeOpens || input.altO || input.menuButton) && this->menu.available()) {
                // keep the last picture on screen (no swap); the activity runs once more in the next frame
                this->openPage = input.altO ? GameMenu::Page::Graphics : GameMenu::Page::Main;
                this->state = State::Opening;
                Mouse.flushEvents();
                continue;
            }
        }

        if (this->state == State::Open) {
            this->drawCapturedFrame();
            const GameMenu::Result result = this->menu.frame(input);
            this->refresh();
            Mouse.flushEvents();
            this->handleResult(result);
            continue;
        }

        if (this->state == State::Closing) {
            // wait until the mouse buttons are up, so the click that closed the menu does not reach the screen below
            if (input.leftDown || input.rightDown) {
                this->drawCapturedFrame();
                this->refresh();
                Mouse.flushEvents();
                continue;
            }
            this->closeMenu();
            this->state = State::Running;
            for (int i = 0; i < 3; i++) {
                Mouse.buttons[i].event = MouseButton::NONE;
            }
        }

        if (this->injectEscape) {
            this->injectEscape = false;
            InputActionSystem::getInstance().forceActionPressed(InputAction::KEY_ESCAPE);
            // SCNavMap::NAV_ESCAPE (private enum of the nav map, value 1)
            InputActionSystem::getInstance().forceActionPressed(CreateAction(InputAction::NAVMAP_START, 1));
        }

        current->focus();
        current->runFrame();

        if (this->state == State::Opening) {
            this->captureFrame();
            this->openMenu();
            this->state = State::Open;
            this->menu.frame(gamemenu::MenuInput{input.mouseX, input.mouseY});
        }

        this->refresh();
        Mouse.flushEvents();
    }
}
