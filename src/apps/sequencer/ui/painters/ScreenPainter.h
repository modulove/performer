#pragma once

#include "core/gfx/Canvas.h"

class ScreenPainter {
public:
    explicit ScreenPainter(Canvas &canvas);

    void setFont(Font font) { _canvas.setFont(font); }

    void setOffset(int x, int y);
    void addOffset(int dx, int dy);
    void resetOffset();

    int offsetX() const { return _offsetX; }
    int offsetY() const { return _offsetY; }

    Canvas &canvas() { return _canvas; }
    const Canvas &canvas() const { return _canvas; }

    int textWidth(const char *str) const { return _canvas.textWidth(str); }
    int textHeight(const char *str) const { return _canvas.textHeight(str); }

    void drawTextBaseline(int x, int baselineY, const char *str);
    void drawTextTopLeft(int x, int y, const char *str);
    void drawTextAligned(int x, int y, int w, int h, HorizontalAlign hAlign, VerticalAlign vAlign, const char *str);

private:
    Canvas &_canvas;
    int _offsetX = 0;
    int _offsetY = 0;
};
