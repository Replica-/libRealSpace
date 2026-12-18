#pragma once
#include <string>
#include <vector>
#include "../engine/InputActionSystem.h"
#include "GameUI.h"

namespace gamemenu {

/** What the menu reads from the player in one frame (filled from EventManager, or by a test script). */
struct MenuInput {
    int mouseX{0}; // window (logical) coordinates
    int mouseY{0};
    bool leftDown{false};
    bool leftPressed{false};
    bool rightDown{false};
    bool rightPressed{false};
    int wheel{0};
    bool escape{false};
    bool enter{false};
    bool altO{false};
    bool menuButton{false};          // joystick button bound to OPTIONS MENU
    std::vector<int> keysPressed;    // scancodes that went down in this frame (for key assignment)
};

/**
 * The ESC menu of the game, the same on every screen of the game (main menu, gameflow, conversations, flight).
 * Pages: CONTROLS (keyboard and joystick assignment), DISPLAY, SOUND, GAMEPLAY (the game's own flight options in five tabs)
 * and the actions that depend on where it was opened (skip a scene, quit the mission). Drawn with GameUI in the look of the
 * game's menus; SCGameEngine owns it, freezes the screen below it and carries out the returned action.
 */
class GameMenu {
public:
    enum class Page { Main, Controls, Graphics, Sound, Gameplay, ConfirmQuitMission, ConfirmQuitGame };
    enum class Result { None, Close, QuitMission, QuitGame, SkipScene, SkipLanding };
    // tabs of the GAMEPLAY page
    enum class Tab { Difficulty, Flight, Weapons, Cockpit, Cameras };

    /** What the screen below the menu allows. */
    struct Context {
        bool inMission{false};
        // the player's automatic landing is under way: offer to skip it
        bool autoLanding{false};
        // text of a button that does what ESC did on that screen before (skip a scene, leave the nav map, ...); null = none
        const char *escapeLabel{nullptr};
        // in a mission: the player's nav points (state 0 to fly, 1 current, 2 flown) and the progress lines, shown
        // beside the main page
        struct Objective {
            std::string order;
            std::string text;
            int state{0};
        };
        std::vector<Objective> objectives;
        std::vector<std::string> progress;
    };

    /** False if the game menu assets are missing. */
    bool available() { return this->ui.init(); }
    void open(const Context &context, Page page = Page::Main);
    bool isOpen() const { return this->opened; }
    void close() { this->opened = false; }
    /** Handles input and draws the menu over the current frame. */
    Result frame(const MenuInput &input);
    Page currentPage() const { return this->page; }
    /** True once after a flight option (stalls, ammunition, skill, sound...) was changed: the flight takes it over. */
    bool takeGameOptionsChanged() {
        const bool changed = this->gameOptionsChanged;
        this->gameOptionsChanged = false;
        return changed;
    }
    bool capturing() const { return this->capture.active; }
    const std::string &statusText() const { return this->status; }
    /** Reads the input of this frame from EventManager. */
    static MenuInput readInput();

private:
    struct BindRow {
        const char *name;
        InputAction action;
        bool axis;
        const char *hint; // axis rows: which way to move
        bool keyAllowed;
    };
    struct Capture {
        bool active{false};
        int row{-1};
        bool joystick{false};
        uint32_t started{0};
        // joystick state when the capture started, per device: buttons, axes, hats
        std::vector<std::vector<uint8_t>> buttons;
        std::vector<std::vector<int16_t>> axes;
        std::vector<std::vector<uint8_t>> hats;
    };

    Result mainPage();
    // the OBJECTIVES panel beside the main page in a mission
    void objectivesPanel(int x, int y, int w, int h);
    void controlsPage();
    void graphicsPage();
    void soundPage();
    void gameplayPage();
    void gameplayTab(int x, int y, int w);
    bool option(int x, int y, int w, int h, const char *text, int id);
    Result confirmPage(const char *question, Result yes, const MenuInput &input);

    void startCapture(int row, bool joystick);
    void updateCapture(const MenuInput &input);
    void assign(const BindRow &row, const InputBinding &binding);
    void clearBindings(const BindRow &row, bool joystick);
    void saveBindings();
    void markJoystickCustom();
    void resetBindings();
    std::string describe(const BindRow &row, bool joystick) const;
    void changed();

    static const std::vector<BindRow> &rows();

    GameUI ui;
    bool opened{false};
    Page page{Page::Main};
    Context context;
    int scroll{0};
    Capture capture;
    std::string status;
    bool escapeHandled{false};
    Tab tab{Tab::Difficulty};
    bool gameOptionsChanged{false};
};

}  // namespace gamemenu
