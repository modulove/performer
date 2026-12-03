#include "ScreenPainter.h"

ScreenPainter::ScreenPainter(Canvas &canvas) :
    _canvas(canvas)
{
}

void ScreenPainter::setOffset(int x, int y) {
    _offsetX = x;
    _offsetY = y;
}

void ScreenPainter::addOffset(int dx, int dy) {
    _offsetX += dx;
    _offsetY += dy;
}

void ScreenPainter::resetOffset() {
    _offsetX = 0;
    _offsetY = 0;
}

void ScreenPainter::drawTextBaseline(int x, int baselineY, const char *str) {
    _canvas.drawText(x + _offsetX, baselineY + _offsetY, str);
}

void ScreenPainter::drawTextTopLeft(int x, int y, const char *str) {
    _canvas.drawTextTopLeft(x + _offsetX, y + _offsetY, str);
}

void ScreenPainter::drawTextAligned(int x, int y, int w, int h, HorizontalAlign hAlign, VerticalAlign vAlign, const char *str) {
    _canvas.drawTextAligned(x + _offsetX, y + _offsetY, w, h, hAlign, vAlign, str);
}
