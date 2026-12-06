#pragma once
#include <algorithm>
#include <string>
#include <vector>
#include "../engine/Texture.h"

class RSFont;
class FrameBuffer;

namespace gamemenu {

/**
 * Small immediate-mode UI in the look of the game's main menu: a panel of any size cut from the silver board, buttons with
 * bevel and free text, and a mouse cursor. Everything is drawn into a 400x250 palette picture, uploaded as one texture and
 * drawn over the finished frame.
 */
class GameUI {
public:
    static constexpr int UI_W = 480;
    static constexpr int UI_H = 300;

    /** Whole-number enlargement of the menu picture for a window of that height (in pixels). */
    static float menuScale(float viewHeight);
    /** Loads board, palette and font from the game data once; false if they are not available. */
    bool init();
    /**
     * Starts a frame. The mouse is given in logical screen coordinates with the size of that logical screen.
     * @param down    left button is held
     * @param pressed left button went down in this frame
     */
    void begin(float mouseX, float mouseY, float logicalWidth, float logicalHeight, bool down, bool pressed);
    void panel(int x, int y, int w, int h);
    /** @param scale whole-number enlargement of the text (1 = font size) */
    void label(const char *text, int centerX, int y, int scale = 1);
    /** Whole-number enlargement of the text of the buttons, toggles and steppers that follow (1 = font size). */
    void setButtonTextScale(int scale) { this->buttonTextScale = (std::max)(1, scale); }
    /** @return true if the button was clicked in this frame */
    bool button(int x, int y, int w, int h, const char *text);
    /** Debug aid: draws all images of a game .SHP file (fonts, buttons, dialogs) as a sheet, e.g. "CHKEXIT". */
    void sheet(const char *name);
    /** A button that stays pressed (sunken, green) while @p on is set. @return true if it was clicked in this frame */
    bool toggle(int x, int y, int w, int h, const char *text, bool on);
    /** Left aligned text at font size. */
    void text(const char *text, int x, int y);
    /** Width of a text at font size. */
    int measure(const char *text) const;
    /** A value with arrow buttons at both ends. @return -1 (left arrow), +1 (right arrow or the middle) or 0 */
    int stepper(int x, int y, int w, int h, const char *text);
    /** Sunken frame without text (background of a list). */
    void well(int x, int y, int w, int h);
    /** True while the mouse is over the rectangle. */
    bool hovered(int x, int y, int w, int h) const;
    /** Right button went down in this frame (set after begin). */
    void setRightPressed(bool pressed) { this->rightPressed = pressed; }
    bool rightClicked(int x, int y, int w, int h) const { return this->rightPressed && this->hovered(x, y, w, h); }
    /** Uploads the picture and draws it with the cursor over the current frame. */
    void end(bool menu = true);
    /** Small text box in the top left corner of the screen, no menu around it (drawn and uploaded at once, e.g. FPS counter). */
    void hud(const char *text);

private:
    void fillRect(int x, int y, int w, int h, uint8_t color);
    uint8_t nearestColor(int r, int g, int b) const;
    bool drawButton(int x, int y, int w, int h, const char *text, bool pressed, uint8_t fill);
    void drawCursor(float scale) const;
    int textWidth(const std::string &text) const;
    void drawText(FrameBuffer *target, int x, int y, const std::string &text);
    void drawScaledText(const std::string &text, int centerX, int y, int scale);

    int buttonTextScale{1};
    bool tried{false};
    bool ready{false};
    RSFont *font{nullptr};
    VGAPalette *palette{nullptr};
    FrameBuffer *picture{nullptr};
    std::vector<uint8_t> plate;
    int plateW{0};
    int plateH{0};
    uint8_t light{0};
    uint8_t dark{0};
    uint8_t body{0};
    int capHeight{7};
    uint8_t onBody{0};
    uint8_t onHover{0};
    unsigned int texture{0};

    float viewW{1.0f};
    float viewH{1.0f};
    float scale{1.0f};
    float originX{0.0f};
    float originY{0.0f};
    float cursorX{0.0f};
    float cursorY{0.0f};
    int mouseX{-1};
    int mouseY{-1};
    bool mouseDown{false};
    bool mousePressed{false};
    bool rightPressed{false};
    void arrow(int x, int y, int size, bool right);
};

}  // namespace gamemenu
