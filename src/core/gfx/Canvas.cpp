#include "Canvas.h"
#include "Blit.h"

#include <stdio.h>

// Font definitions
#include "fonts/tiny5x5.h"
#include "fonts/ati8x8.h"
#include "fonts/miracode_tiny.h"
#include "fonts/miracode_bold.h"

static const BitmapFont &bitmapFont(Font font) {
    switch (font) {
    case Font::Tiny: return miracode_tiny;
    case Font::Small: return miracode_bold;
    case Font::Miracode: return miracode_tiny;
    default: return miracode_tiny;
    }
}

static int fontIndex(Font font) {
    switch (font) {
    case Font::Tiny: return 0;
    case Font::Small: return 1;
    case Font::Miracode: return 2;
    default: return 0;
    }
}

struct MetricsCacheEntry {
    bool computed = false;
    Canvas::Metrics metrics = {0, 0, 0};
};

static MetricsCacheEntry fontMetricsCache[3];

static const Canvas::Metrics &cachedFontMetrics(Font font) {
    int index = fontIndex(font);
    auto &entry = fontMetricsCache[index];
    if (!entry.computed) {
        const auto &fontData = bitmapFont(font);
        int ascent = 0;
        int descent = 0;

        for (int i = 0; i <= fontData.last - fontData.first; ++i) {
            const auto &glyph = fontData.glyphs[i];
            if (glyph.width == 0 && glyph.height == 0) {
                continue;
            }

            int glyphTop = -static_cast<int>(glyph.yOffset);
            int glyphBottom = static_cast<int>(glyph.yOffset) + static_cast<int>(glyph.height);

            if (glyphTop > ascent) {
                ascent = glyphTop;
            }
            if (glyphBottom > descent) {
                descent = std::max(glyphBottom, 0);
            }
        }

        int lineHeight = static_cast<int>(fontData.yAdvance);
        if (lineHeight <= 0) {
            lineHeight = ascent + descent;
        } else {
            lineHeight = std::max(lineHeight, ascent + descent);
        }

        entry.metrics = { ascent, descent, lineHeight };
        entry.computed = true;
    }
    return entry.metrics;
}

Canvas::Metrics Canvas::fontMetrics(Font font) {
    return cachedFontMetrics(font);
}


void Canvas::fill() {
    _frameBuffer.fill(_color);
}

void Canvas::screensaver() {
    _frameBuffer.fill(0x0);
}

void Canvas::point(int x, int y) {
    switch (_blendMode) {
    case BlendMode::Set: point<blit::set>(x, y); break;
    case BlendMode::Add: point<blit::add>(x, y); break;
    case BlendMode::Sub: point<blit::sub>(x, y); break;
    }
}

void Canvas::hline(int x, int y, int w) {
    switch (_blendMode) {
    case BlendMode::Set: hline<blit::set>(x, y, w); break;
    case BlendMode::Add: hline<blit::add>(x, y, w); break;
    case BlendMode::Sub: hline<blit::sub>(x, y, w); break;
    }
}

void Canvas::vline(int x, int y, int h) {
    switch (_blendMode) {
    case BlendMode::Set: vline<blit::set>(x, y, h); break;
    case BlendMode::Add: vline<blit::add>(x, y, h); break;
    case BlendMode::Sub: vline<blit::sub>(x, y, h); break;
    }
}

void Canvas::line(float x0, float y0, float x1, float y1) {
    switch (_blendMode) {
    case BlendMode::Set: line<blit::set>(x0, y0, x1, y1); break;
    case BlendMode::Add: line<blit::add>(x0, y0, x1, y1); break;
    case BlendMode::Sub: line<blit::sub>(x0, y0, x1, y1); break;
    }
}

void Canvas::drawRect(int x, int y, int w, int h) {
    switch (_blendMode) {
    case BlendMode::Set: drawRect<blit::set>(x, y, w, h); break;
    case BlendMode::Add: drawRect<blit::add>(x, y, w, h); break;
    case BlendMode::Sub: drawRect<blit::sub>(x, y, w, h); break;
    }
}

void Canvas::fillRect(int x, int y, int w, int h) {
    switch (_blendMode) {
    case BlendMode::Set: fillRect<blit::set>(x, y, w, h); break;
    case BlendMode::Add: fillRect<blit::add>(x, y, w, h); break;
    case BlendMode::Sub: fillRect<blit::sub>(x, y, w, h); break;
    }
}

void Canvas::drawBitmap1bit(int x, int y, int w, int h, const uint8_t *bitmap) {
    switch (_blendMode) {
    case BlendMode::Set: drawBitmap<blit::set, 1>(x, y, w, h, bitmap); break;
    case BlendMode::Add: drawBitmap<blit::add, 1>(x, y, w, h, bitmap); break;
    case BlendMode::Sub: drawBitmap<blit::sub, 1>(x, y, w, h, bitmap); break;
    }
}

void Canvas::drawBitmap4bit(int x, int y, int w, int h, const uint8_t *bitmap) {
    switch (_blendMode) {
    case BlendMode::Set: drawBitmap<blit::set, 4>(x, y, w, h, bitmap); break;
    case BlendMode::Add: drawBitmap<blit::add, 4>(x, y, w, h, bitmap); break;
    case BlendMode::Sub: drawBitmap<blit::sub, 4>(x, y, w, h, bitmap); break;
    }
}

void Canvas::drawText(int x, int y, const char *str) {
    const auto &font = bitmapFont(_font);

    int ox = x;
    while (*str != '\0') {
        auto c = *str++;
        if (c == '\n') {
            x = ox;
            y += font.yAdvance;
            continue;
        }
        if (c < font.first || c > font.last) {
            continue;
        }
        const auto &g = font.glyphs[c - font.first];
        const uint8_t *bitmap = &font.bitmap[g.offset];
        switch (font.bpp) {
        case 1: drawBitmap1bit(x + g.xOffset, y + g.yOffset, g.width, g.height, bitmap); break;
        case 4: drawBitmap4bit(x + g.xOffset, y + g.yOffset, g.width, g.height, bitmap); break;
        }
        x += g.xAdvance;
    }
}

void Canvas::drawTextTopLeft(int x, int y, const char *str) {
    const auto metrics = fontMetrics();
    drawText(x, y + metrics.ascent, str);
}

void Canvas::drawTextCentered(int x, int y, int w, int h, const char *str) {
    drawTextAligned(x, y, w, h, HorizontalAlign::Center, VerticalAlign::Center, str);
}

void Canvas::drawTextAligned(int x, int y, int w, int h, HorizontalAlign horizontalAlign, VerticalAlign verticalAlign, const char *str) {
    int width = textWidth(str);
    int height = textHeight(str);
    const auto metrics = fontMetrics();

    switch (horizontalAlign) {
    case HorizontalAlign::Left:
        break;
    case HorizontalAlign::Right:
        x += w - width;
        break;
    case HorizontalAlign::Center:
        x += (w - width + 1) / 2;
        break;
    }

    switch (verticalAlign) {
    case VerticalAlign::Top:
        break;
    case VerticalAlign::Bottom:
        y += h - height;
        break;
    case VerticalAlign::Center:
        y += (h - height + 1) / 2;
        break;
    }
    y += metrics.ascent;

    drawText(x, y, str);
}

void Canvas::drawTextMultiline(int x, int y, int w, const char *str) {
    const auto &font = bitmapFont(_font);

    int ox = x;
    while (*str != '\0') {
        auto c = *str++;
        if (c == '\n') {
            x = ox;
            y += font.yAdvance;
            continue;
        }
        if (c < font.first || c > font.last) {
            continue;
        }
        const auto &g = font.glyphs[c - font.first];
        if (x + g.xAdvance >= ox + w) {
            x = ox;
            y += font.yAdvance;
            str--;
            continue;
        }
        const uint8_t *bitmap = &font.bitmap[g.offset];
        switch (font.bpp) {
        case 1: drawBitmap1bit(x + g.xOffset, y + g.yOffset, g.width, g.height, bitmap); break;
        case 4: drawBitmap4bit(x + g.xOffset, y + g.yOffset, g.width, g.height, bitmap); break;
        }
        x += g.xAdvance;
    }
}

int Canvas::textWidth(const char *str) {
    const auto &font = bitmapFont(_font);
    int width = 0;

    while (*str != '\0') {
        auto c = *str++;
        if (c < font.first || c > font.last) {
            continue;
        }
        const auto &g = font.glyphs[c - font.first];
        width += g.xAdvance;
    }

    return width;
}

int Canvas::textHeight(const char *str) {
    const auto &font = bitmapFont(_font);
    const auto metrics = fontMetrics();
    int lines = 1;

    while (*str != '\0') {
        auto c = *str++;
        if (c == '\n') {
            ++lines;
        }
    }

    int height = metrics.ascent + metrics.descent;
    if (lines > 1) {
        height += (lines - 1) * static_cast<int>(font.yAdvance);
    }

    return height;
}
