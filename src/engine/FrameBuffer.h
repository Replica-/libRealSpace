#pragma once
#include "precomp.h"
#include "../realspace/RLEShape.h"


enum TextJustify {
    TEXT_JUSTIFY_LEFT = 0,
    TEXT_JUSTIFY_RIGHT = 1,
    TEXT_JUSTIFY_CENTER = 2
};

class FrameBuffer {
private:
    int textGlyphAdvance(RSFont *font, char c);
public:
    uint8_t *framebuffer{nullptr};
    int width{0};
    int height{0};

    FrameBuffer(int w, int h);
    ~FrameBuffer();	
    void clear();
    void fillWithColor(uint8_t color);
    bool drawShape(RLEShape *shape);
    bool drawShapeWithBox(RLEShape *shape, int bx1, int bx2, int by1, int by2);
    void fillLineColor(size_t lineIndex, uint8_t color);
    void plot_pixel(int x, int y, uint8_t color);
    void line(int x1, int y1, int x2, int y2, uint8_t color);
    void lineThick(int x1, int y1, int x2, int y2, uint8_t color, int thickness);
    void lineWithSkip(int x1, int y1, int x2, int y2, uint8_t color, int skip);
    void lineWithBox(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2);
    void lineWithBoxWithSkip(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2,
                             int skip);
    void lineWithBoxDashed(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2, int on,
                           int off);
    void rect_slow(int left, int top, int right, int bottom, uint8_t color);
    void circle_slow(int x, int y, int radius, uint8_t color);
    void ellipse(int x, int y, int rx, int ry, uint8_t color);
    void printText(RSFont *font, Point2D *coo, char *text, uint8_t color, size_t start, uint32_t size,
                   size_t interLetterSpace, size_t spaceSize, int justify = TEXT_JUSTIFY_LEFT,
                   int zoneWidth = 320);
    void printTextFixedWidth(
        RSFont *font, Point2D coo, std::string text, uint8_t color
    );
    void printText(RSFont *font, Point2D coo, std::string text, uint8_t color);
    void printText_SM(RSFont *font, Point2D *coo, char *text, uint8_t color, size_t start, uint32_t size,
                      size_t interLetterSpace, size_t spaceSize, bool isSmall, bool fixedWidth);
    void blit(uint8_t *srcBuffer, int x, int y, int width, int height);
    void blitWithMask(uint8_t *srcBuffer, int x, int y, int width, int height, uint8_t maxk);
    void blitWithMaskAndOffset(uint8_t *srcBuffer, int x, int y, int width, int height, uint8_t maxk, uint8_t offset);
    void blitLargeBuffer(uint8_t *srcBuffer, int srcWidth, int srcHeight, int srcX, int srcY, int destX, int destY,
                         int width, int height);
    Texel* getTexture(VGAPalette* palette);
    int32_t getTextWidth(RSFont *font, std::string &text);
    int32_t getJustifiedTextWidth(RSFont *font, const std::string &text, int interLetterSpace);
    // printText clips its glyphs to this box while it is set (inclusive pixel bounds), as the original's HUD tapes
    // print their numbers through a font clipped to the tape's window
    void setTextClip(int x1, int x2, int y1, int y2);
    void clearTextClip();
    int textAdvance(RSFont *font, char c) { return this->textGlyphAdvance(font, c); }

  private:
    bool text_clip{false};
    int text_clip_x1{0}, text_clip_x2{0}, text_clip_y1{0}, text_clip_y2{0};
};