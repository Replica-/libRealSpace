#pragma once
#include "../engine/GameEngine.h"
#include "GameMenu.h"

class EnhancedStrike;

/**
 * Game engine of neosc_enhanced: the same activity loop as GameEngine, with the ESC options menu (GameMenu) on top of
 * every screen. ESC (or ALT+O, or a joystick button bound to OPTIONS MENU) freezes the current screen and opens the menu;
 * the activity below does not run until the menu is closed, so a mission is paused and a conversation waits.
 *
 * Opening takes two frames: in the frame of the key the activity does not run and the window is not swapped, so the last
 * picture stays on screen; in the next frame the activity runs once more (the key is no longer "just pressed", so it does
 * not act on it), the picture is copied into a texture and the menu is drawn over it.
 */
class EnhancedGameEngine : public GameEngine {
public:
    void init() override;
    void run() override;

protected:
    enum class State { Running, Opening, Open, Closing };

    /** Input of this frame for the menu; a test overrides it to play a script. */
    virtual enhanced::MenuInput readMenuInput() { return enhanced::GameMenu::readInput(); }
    /** Called before each swap of the window (a test reads the picture here). */
    virtual void beforeSwap() {}
    enhanced::GameMenu &getMenu() { return this->menu; }
    State getState() const { return this->state; }
    size_t activityCount() const { return this->activities.size(); }
    IActivity *topActivity() { return this->activities.empty() ? nullptr : this->activities.top(); }

private:
    void refresh();
    void captureFrame();
    void drawCapturedFrame();
    void openMenu();
    void closeMenu();
    void handleResult(enhanced::GameMenu::Result result);
    EnhancedStrike *findMission(bool &onTop);

    enhanced::GameMenu menu;
    State state{State::Running};
    enhanced::GameMenu::Page openPage{enhanced::GameMenu::Page::Main};
    bool injectEscape{false};
    bool relativeBefore{false};
    unsigned int frameTexture{0};
    int frameW{0};
    int frameH{0};
};
