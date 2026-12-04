#include "MatrixRouterPage.h"

#include "Pages.h"

#include "ui/painters/WindowPainter.h"
#include "ui/LedPainter.h"

#include "core/utils/StringBuilder.h"

#include "model/MatrixRouter.h"
#include "engine/ModulatorEngine.h"

#include <cstring>

// ── Layout constants ──────────────────────────────────────────────────────────
// Screen: 256 × 64 px
// Y  0- 9  Header
// Y 13-27  Source nodes (rounded rect 10×10, centre y=20, ring top y=13)
// Y 27-37  Routing zone (bezier curves)
// Y 37-51  Dest nodes   (rounded rect 9×9, centre y=44, ring bottom y=51)
// Y 55-63  Footer tabs

static constexpr int kSrcCY    = 20;
static constexpr int kSrcNodeW = 10;
static constexpr int kSrcNodeH = 10;
static constexpr int kSrcSlotW = 32;  // 256/8

static constexpr int kBezSrcY  = 27;
static constexpr int kBezDstY  = 37;

static constexpr int kDstCY    = 44;
static constexpr int kDstNodeW = 9;
static constexpr int kDstNodeH = 9;
static constexpr int kDstSlotW = 16;  // 256/16

// Popup: covers most of screen (header stays visible), matches other pages' style
static constexpr int kPopupW   = 240;
static constexpr int kPopupH   = 48;
static constexpr int kPopupX   = (256 - kPopupW) / 2;  // = 8
static constexpr int kPopupY   = 11;

static constexpr uint8_t kLabelFrames    = 60;  // ~1 s at 60 fps
static constexpr uint8_t kHoldFrames     = 60;  // 1 s hold to open popup
static constexpr uint8_t kDoubleTapFrames = 30; // 0.5 s double-tap window

// ── SEQ parameter table (stored in flash) ─────────────────────────────────────
static const char * const kSeqParamNames[MatrixRouterPage::SeqParamCount] = {
    "GATE%",    // 0  GateProbabilityBias
    "RETRIG",   // 1  RetriggerProbabilityBias
    "LEN%",     // 2  LengthBias
    "NOTE%",    // 3  NoteProbabilityBias
    "SHAPE%",   // 4  ShapeProbabilityBias
    "OCTAVE",   // 5  Octave
    "TRANS",    // 6  Transpose
    "ROTATE",   // 7  Rotate
    "SLIDE",    // 8  SlideTime
    "1STEP",    // 9  FirstStep
    "LSTEP",    // 10 LastStep
    "DIV",      // 11 Divisor
    "SCALE",    // 12 Scale
    "ROOT",     // 13 RootNote
    "TEMPO",    // 14 Tempo
    "SWING",    // 15 Swing
};

const char *MatrixRouterPage::seqParamName(int idx) {
    if (idx < 0 || idx >= SeqParamCount) return "?";
    return kSeqParamNames[idx];
}

// ── Simple xorshift32 RNG (file-static, 4 bytes BSS) ─────────────────────────
static uint32_t s_rng = 0xdeadbeef;
static uint32_t nextRand() {
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

// ── Rounded rect node helpers ─────────────────────────────────────────────────
// Corner radius = 2 pixels. Row skip: 2 on top/bottom, 1 on next-to-edge, 0 elsewhere.

static void fillRoundRect(Canvas &canvas, int cx, int cy, int w, int h) {
    int x0 = cx - w / 2;
    int y0 = cy - h / 2;
    for (int r = 0; r < h; ++r) {
        int skip = (r == 0 || r == h - 1) ? 2 : (r == 1 || r == h - 2) ? 1 : 0;
        canvas.hline(x0 + skip, y0 + r, w - 2 * skip);
    }
}

static void outlineRoundRect(Canvas &canvas, int cx, int cy, int w, int h) {
    int x0 = cx - w / 2;
    int y0 = cy - h / 2;
    for (int r = 0; r < h; ++r) {
        int skip = (r == 0 || r == h - 1) ? 2 : (r == 1 || r == h - 2) ? 1 : 0;
        int rw = w - 2 * skip;
        int rx = x0 + skip;
        if (r == 0 || r == h - 1) {
            canvas.hline(rx, y0 + r, rw);
        } else {
            canvas.point(rx, y0 + r);
            canvas.point(rx + rw - 1, y0 + r);
        }
    }
}

// ── MatrixRouterPage ──────────────────────────────────────────────────────────

MatrixRouterPage::MatrixRouterPage(PageManager &manager, PageContext &context)
    : BasePage(manager, context)
{
    _labelText[0] = '\0';
}

void MatrixRouterPage::enter() {
    _popupOpen       = false;
    _labelTimer      = 0;
    _holdTimer       = 0;
    _holdStep        = -1;
    _holdSrc         = -1;
    _tapTimer        = 0;
    _tapStep         = -1;
    _shiftTapTimer   = 0;
    _contextMenuOpen = false;
    _selectedDstMask = 0;
}

void MatrixRouterPage::exit() {
    _popupOpen       = false;
    _labelTimer      = 0;
    _holdTimer       = 0;
    _holdStep        = -1;
    _holdSrc         = -1;
    _contextMenuOpen = false;
}

// ── Geometry ──────────────────────────────────────────────────────────────────

int MatrixRouterPage::srcCount() const {
    return (_srcTab == 1) ? 4 : 8;  // CVIN=4, MOD/NOTE=8
}

int MatrixRouterPage::srcNodeX(int idx) const {
    // CVIN: 4 inputs centered in 8 slots (slots 2-5 = T3-T6)
    if (_srcTab == 1) return kSrcSlotW * (idx + 2) + kSrcSlotW / 2;
    return kSrcSlotW * idx + kSrcSlotW / 2;
}

int MatrixRouterPage::dstNodeX(int idx) const {
    if (_destTab == 2) return 32 * idx + 16;  // 8 CV outs: 32px each
    return kDstSlotW * idx + kDstSlotW / 2;   // 16 CC/SEQ: 16px each
}

// ── Labels ────────────────────────────────────────────────────────────────────

void MatrixRouterPage::getSrcLabel(int idx, char *out, int maxLen) const {
    FixedStringBuilder<24> sb;
    switch (_srcTab) {
    case 0: sb("MOD %d",   idx + 1); break;
    case 1: sb("CV IN %d", idx + 1); break;
    case 2: sb("TRACK %d", _srcPage * 8 + idx + 1); break;
    default: sb("SRC %d",  idx + 1); break;
    }
    strncpy(out, sb, maxLen - 1);
    out[maxLen - 1] = '\0';
}

void MatrixRouterPage::getDstLabel(int idx, char *out, int maxLen) const {
    FixedStringBuilder<24> sb;
    if (_destTab == 0) {
        int cc = _ccBank * 16 + idx;
        const char *lbl = _model.ccLabels().label(cc);
        if (lbl) sb("CC%d %s", cc, lbl);
        else      sb("CC %d",   cc);
    } else if (_destTab == 1) {
        sb("T%d %s", idx + 1, seqParamName(_seqParam));
    } else {
        sb("CV OUT %d", idx + 1);
    }
    strncpy(out, sb, maxLen - 1);
    out[maxLen - 1] = '\0';
}

// ── Connection helpers ────────────────────────────────────────────────────────

static inline uint8_t toSrcIndex(uint8_t tab, uint8_t page, int8_t sel) {
    return (tab == 2) ? (uint8_t)(page * 8 + sel) : (uint8_t)sel;
}

int8_t MatrixRouterPage::currentConnectionAmount() const {
    if (_selectedSrc < 0 || !_selectedDstMask) return 0;
    // Find first selected destination
    int firstDst = -1;
    for (int d = 0; d < 16; ++d) {
        if ((_selectedDstMask >> d) & 1) { firstDst = d; break; }
    }
    if (firstDst < 0) return 0;
    uint8_t si = toSrcIndex(_srcTab, _srcPage, _selectedSrc);
    uint8_t dcc, dch;
    if (_destTab == 0) {
        dcc = _ccBank * 16 + (uint8_t)firstDst;
        dch = _midiCh;
    } else if (_destTab == 1) {
        dcc = (uint8_t)firstDst;
        dch = kSeqChBase | _seqParam;
    } else {
        dcc = (uint8_t)firstDst;
        dch = kCVChBase;
    }
    int i = _model.matrixRouter().find(_srcTab, si, dcc, dch);
    return (i >= 0) ? _model.matrixRouter().connection(i).amount : 0;
}

// ── Bezier ────────────────────────────────────────────────────────────────────

void MatrixRouterPage::drawBezier(Canvas &canvas, int x0, int y0, int x1, int y1) {
    int midY = (y0 + y1) / 2;
    int px = x0, py = y0;
    for (int s = 1; s <= 8; ++s) {
        int it = 8 - s;
        int xn = (x0 * it * it * (8 + 2*s) + x1 * s * s * (24 - 2*s)) / 512;
        int yn = (y0 * it * it * it + 24 * midY * it * s + y1 * s * s * s) / 512;
        canvas.line((float)px, (float)py, (float)xn, (float)yn);
        px = xn; py = yn;
    }
}

// ── Draw: source nodes ────────────────────────────────────────────────────────

void MatrixRouterPage::drawSourceNodes(Canvas &canvas) const {
    int count = srcCount();
    for (int i = 0; i < count; ++i) {
        int cx = srcNodeX(i);
        bool sel = (i == (int)_selectedSrc);

        uint8_t si = toSrcIndex(_srcTab, _srcPage, (int8_t)i);
        bool hasConn = false;
        for (int j = 0; j < MatrixRouter::MaxConnections && !hasConn; ++j) {
            const auto &c = _model.matrixRouter().connection(j);
            hasConn = (!c.isEmpty() && c.srcType == _srcTab && c.srcIndex == si);
        }

        // Live modulation color (independent of selection)
        Color modCol = Color::Low;
        if (_srcTab == 0) {
            int val = _engine.modulatorEngine().currentValue(i);
            if      (val < 32) modCol = Color::Low;
            else if (val < 64) modCol = Color::Medium;
            else if (val < 96) modCol = Color::MediumBright;
            else               modCol = Color::Bright;
        } else if (_srcTab == 1) {
            float v = _engine.cvInput().channel(i);
            float absV = v < 0.f ? -v : v;
            if      (absV < 1.25f) modCol = Color::Low;
            else if (absV < 2.5f)  modCol = Color::Medium;
            else if (absV < 3.75f) modCol = Color::MediumBright;
            else                   modCol = Color::Bright;
        } else {
            // NOTE tab: gate output bitmask (tracks 8-15 have no gate out)
            int trackIdx = _srcPage * 8 + i;
            if (trackIdx < 8)
                modCol = ((_engine.gateOutput() >> trackIdx) & 1) ? Color::Bright : Color::Low;
        }
        if (hasConn && modCol < Color::Medium)
            modCol = Color::Medium;

        canvas.setBlendMode(BlendMode::Set);

        if (sel) {
            // Centre: live modulation; ring: selection indicator (1px gap)
            canvas.setColor(modCol);
            fillRoundRect(canvas, cx, kSrcCY, kSrcNodeW, kSrcNodeH);
            canvas.setColor(Color::Bright);
            outlineRoundRect(canvas, cx, kSrcCY, kSrcNodeW + 4, kSrcNodeH + 4);
        } else {
            canvas.setColor(modCol);
            if (hasConn || modCol > Color::Low)
                fillRoundRect(canvas, cx, kSrcCY, kSrcNodeW, kSrcNodeH);
            else
                outlineRoundRect(canvas, cx, kSrcCY, kSrcNodeW, kSrcNodeH);
        }
    }
}

// ── Draw: dest nodes ──────────────────────────────────────────────────────────

void MatrixRouterPage::drawDestNodes(Canvas &canvas) const {
    uint8_t selSi = (_selectedSrc >= 0)
        ? toSrcIndex(_srcTab, _srcPage, _selectedSrc) : 0xFF;
    uint8_t activeDch = (_destTab == 0) ? _midiCh
                      : (_destTab == 1) ? (kSeqChBase | _seqParam)
                      : kCVChBase;
    int dstCount = (_destTab == 2) ? 8 : 16;

    for (int i = 0; i < dstCount; ++i) {
        int cx = dstNodeX(i);
        bool sel = (_selectedDstMask >> i) & 1;

        uint8_t dcc = (_destTab == 0) ? (uint8_t)(_ccBank * 16 + i) : (uint8_t)i;

        bool hasConnSrc = false;
        bool hasConnAny = false;
        for (int j = 0; j < MatrixRouter::MaxConnections; ++j) {
            const auto &c = _model.matrixRouter().connection(j);
            if (c.isEmpty() || c.dstCC != dcc || c.dstCh != activeDch) continue;
            hasConnAny = true;
            if (c.srcType == _srcTab && c.srcIndex == selSi) hasConnSrc = true;
        }

        canvas.setBlendMode(BlendMode::Set);
        Color fillCol = hasConnSrc ? Color::MediumBright
                      : hasConnAny ? Color::Medium
                      : Color::Low;
        canvas.setColor(fillCol);
        if (hasConnSrc || hasConnAny)
            fillRoundRect(canvas, cx, kDstCY, kDstNodeW, kDstNodeH);
        else
            outlineRoundRect(canvas, cx, kDstCY, kDstNodeW, kDstNodeH);
        if (sel) {
            canvas.setColor(Color::Bright);
            outlineRoundRect(canvas, cx, kDstCY, kDstNodeW + 4, kDstNodeH + 4);
        }
    }
}

// ── Draw: connections (bezier curves) ────────────────────────────────────────

void MatrixRouterPage::drawConnections(Canvas &canvas) const {
    int count = srcCount();
    uint8_t activeDch = (_destTab == 0) ? _midiCh
                      : (_destTab == 1) ? (kSeqChBase | _seqParam)
                      : kCVChBase;
    int bankBase = (_destTab == 0) ? _ccBank * 16 : 0;

    for (int j = 0; j < MatrixRouter::MaxConnections; ++j) {
        const auto &c = _model.matrixRouter().connection(j);
        if (c.isEmpty() || c.srcType != _srcTab || c.dstCh != activeDch) continue;

        // Source must be visible on current page
        int visibleSrc;
        if (_srcTab == 2) {
            int base = _srcPage * 8;
            if (c.srcIndex < base || c.srcIndex >= base + 8) continue;
            visibleSrc = c.srcIndex - base;
        } else {
            visibleSrc = c.srcIndex;
        }
        if (visibleSrc < 0 || visibleSrc >= count) continue;

        // Dest must be in current bank/range
        int dstLocal;
        if (_destTab == 0) {
            if (c.dstCC < bankBase || c.dstCC >= bankBase + 16) continue;
            dstLocal = c.dstCC - bankBase;
        } else if (_destTab == 1) {
            dstLocal = c.dstCC;  // track 0-15, always visible
        } else {
            dstLocal = c.dstCC;  // cv out 0-7
            if (dstLocal >= 8) continue;
        }

        bool srcSel = (visibleSrc == (int)_selectedSrc);
        bool dstSel = (_selectedDstMask >> dstLocal) & 1;
        bool anySelected = (_selectedSrc >= 0 || _selectedDstMask != 0);

        // Only draw connections touching the selected node; if nothing selected show all
        if (anySelected && !srcSel && !dstSel) continue;

        Color col;
        if (srcSel || dstSel) col = Color::Bright;
        else if (c.amount > 0)  col = Color::MediumBright;
        else if (c.amount < 0)  col = Color::Medium;
        else                    col = Color::Low;

        canvas.setBlendMode(BlendMode::Set);
        canvas.setColor(col);
        int sx = srcNodeX(visibleSrc), dx = dstNodeX(dstLocal);
        drawBezier(canvas, sx, kBezSrcY,     dx, kBezDstY);
        drawBezier(canvas, sx, kBezSrcY + 1, dx, kBezDstY + 1);
    }
}

// ── Draw: amount popup ────────────────────────────────────────────────────────

void MatrixRouterPage::drawAmountPopup(Canvas &canvas) const {
    WindowPainter::drawFrame(canvas, kPopupX, kPopupY, kPopupW, kPopupH);

    // Count selected destinations and find first
    int dstCount = 0;
    int firstDst = -1;
    for (int d = 0; d < 16; ++d) {
        if ((_selectedDstMask >> d) & 1) { ++dstCount; if (firstDst < 0) firstDst = d; }
    }

    // Title row: "SRC -> DST" or "SRC -> N DSTS"
    char srcLbl[24];
    getSrcLabel(_selectedSrc, srcLbl, sizeof(srcLbl));
    FixedStringBuilder<48> title;
    if (dstCount == 1 && firstDst >= 0) {
        char dstLbl[24];
        getDstLabel(firstDst, dstLbl, sizeof(dstLbl));
        title("%s -> %s", srcLbl, dstLbl);
    } else {
        title("%s -> %d DSTS", srcLbl, dstCount);
    }

    canvas.setBlendMode(BlendMode::Set);
    canvas.setFont(Font::Tiny);
    canvas.setColor(Color::Bright);
    canvas.drawTextCentered(kPopupX + 4, kPopupY + 3, kPopupW - 8, 7, title);

    // Divider
    canvas.setColor(Color::Low);
    canvas.hline(kPopupX + 4, kPopupY + 12, kPopupW - 8);

    // Amount bar (triple-height for visibility)
    int barY  = kPopupY + 20;
    int barCX = kPopupX + kPopupW / 2;
    static constexpr int kBarHW = 90;

    canvas.setColor(Color::Low);
    for (int r = 0; r < 3; ++r) canvas.hline(barCX - kBarHW, barY + r, kBarHW * 2);
    canvas.setColor(Color::Medium);
    canvas.vline(barCX, barY - 2, 7);  // centre tick

    int fill = (_popupAmount * kBarHW) / 100;
    canvas.setColor(Color::Bright);
    if      (fill > 0) { for (int r = 0; r < 3; ++r) canvas.hline(barCX,        barY + r, fill); }
    else if (fill < 0) { for (int r = 0; r < 3; ++r) canvas.hline(barCX + fill, barY + r, -fill); }

    // Value centred below bar
    FixedStringBuilder<8> val;
    if      (_popupAmount > 0) val("+%d%%", (int)_popupAmount);
    else if (_popupAmount < 0) val("%d%%",  (int)_popupAmount);
    else                       val("0%%");

    canvas.setFont(Font::Tiny);
    canvas.setColor(Color::Bright);
    canvas.drawTextCentered(kPopupX + 4, kPopupY + 32, kPopupW - 8, 7, val);
}

// ── Draw: label popup ─────────────────────────────────────────────────────────

void MatrixRouterPage::drawLabelPopup(Canvas &canvas) const {
    // Same large frame as amount popup
    WindowPainter::drawFrame(canvas, kPopupX, kPopupY, kPopupW, kPopupH);
    canvas.setBlendMode(BlendMode::Set);
    canvas.setFont(Font::Tiny);
    canvas.setColor(Color::Bright);
    canvas.drawTextCentered(kPopupX + 4, kPopupY + (kPopupH / 2) - 3,
                            kPopupW - 8, 7, _labelText);
}

// ── Draw: context menu ────────────────────────────────────────────────────────

void MatrixRouterPage::drawContextMenu(Canvas &canvas) const {
    static const char * const kMenuItems[] = { "CLR ALL", "RNDM", "SAVE", "LOAD" };
    static constexpr int kCnt  = 4;
    static constexpr int kMW   = 80;
    static constexpr int kMH   = 4 + kCnt * 9;
    static constexpr int kMX   = (256 - kMW) / 2;
    static constexpr int kMY   = (64  - kMH) / 2;

    canvas.setBlendMode(BlendMode::Set);
    canvas.setColor(Color::None);
    canvas.fillRect(kMX - 1, kMY - 1, kMW + 2, kMH + 2);
    WindowPainter::drawFrame(canvas, kMX, kMY, kMW, kMH);

    canvas.setFont(Font::Tiny);
    for (int i = 0; i < kCnt; ++i) {
        int iy = kMY + 3 + i * 9;
        bool sel = (i == (int)_contextMenuSel);
        canvas.setColor(sel ? Color::Bright : Color::Medium);
        if (sel) canvas.drawText(kMX + 3, iy + 6, ">");
        canvas.drawText(kMX + 11, iy + 6, kMenuItems[i]);
    }
}

// ── Context menu actions ──────────────────────────────────────────────────────

void MatrixRouterPage::executeContextMenuItem(int idx) {
    switch (idx) {
    case 0:  // CLR ALL
        _model.matrixRouter().clear();
        _selectedDstMask = 0;
        _popupOpen       = false;
        showMessage("CLEARED");
        break;
    case 1:  // RNDM
        randomizeRouting();
        showMessage("RANDOMIZED");
        break;
    case 2:  // SAVE
        showMessage("NOT YET");
        break;
    case 3:  // LOAD
        showMessage("NOT YET");
        break;
    }
    _contextMenuOpen = false;
}

void MatrixRouterPage::randomizeRouting() {
    auto &router = _model.matrixRouter();
    router.clear();
    // randomize within the current view (source tab, dest tab, CC bank, MIDI
    // channel) so every generated connection is visible and editable
    for (int i = 0; i < 8; ++i) {
        uint8_t srcIndex;
        if (_srcTab == 1)      srcIndex = nextRand() % 4;   // CV in
        else if (_srcTab == 2) srcIndex = nextRand() % 16;  // tracks
        else                   srcIndex = nextRand() % 8;   // modulators
        uint8_t dstCC, dstCh;
        if (_destTab == 0)      { dstCC = _ccBank * 16 + nextRand() % 16; dstCh = _midiCh; }
        else if (_destTab == 1) { dstCC = nextRand() % 16; dstCh = kSeqChBase | _seqParam; }
        else                    { dstCC = nextRand() % 8;  dstCh = kCVChBase; }
        int8_t  amount   = (int8_t)(((int)(nextRand() % 201)) - 100);
        router.addOrUpdate(_srcTab, srcIndex, dstCC, dstCh, amount);
    }
}

// ── draw() ────────────────────────────────────────────────────────────────────

void MatrixRouterPage::draw(Canvas &canvas) {
    // Tick hold / double-tap timers
    if (_holdTimer > 0) {
        if (--_holdTimer == 0) {
            if (_holdStep >= 0 && ((_selectedDstMask >> _holdStep) & 1)) {
                if (_selectedSrc >= 0) {
                    // src + dst held: open amount popup
                    _popupAmount = currentConnectionAmount();
                    _popupOpen   = true;
                } else {
                    // dst only held: show label popup
                    getDstLabel(_holdStep, _labelText, sizeof(_labelText));
                    _labelTimer = kLabelFrames;
                }
            } else if (_holdSrc >= 0) {
                // src held: show label popup
                getSrcLabel(_holdSrc, _labelText, sizeof(_labelText));
                _labelTimer = kLabelFrames;
            }
            _holdStep = -1;
            _holdSrc  = -1;
        }
    }
    if (_tapTimer       > 0) --_tapTimer;
    if (_shiftTapTimer  > 0) --_shiftTapTimer;

    WindowPainter::clear(canvas);

    // Header: show NOTE page range when in NOTE source tab
    char srcBuf[12];
    const char *srcName;
    if (_srcTab == 2) {
        int base = _srcPage * 8 + 1;
        FixedStringBuilder<12> sb;
        sb("N%d-%d", base, base + 7);
        strncpy(srcBuf, sb, sizeof(srcBuf) - 1);
        srcBuf[sizeof(srcBuf) - 1] = '\0';
        srcName = srcBuf;
    } else {
        srcName = (_srcTab == 0) ? "MOD" : "CV";
    }
    FixedStringBuilder<28> modeStr;
    if (_destTab == 0) {
        modeStr("%s>CC%d-%d CH%d", srcName,
                _ccBank * 16, _ccBank * 16 + 15, _midiCh + 1);
    } else if (_destTab == 1) {
        modeStr("%s>SEQ:%s", srcName, seqParamName(_seqParam));
    } else {
        modeStr("%s>CV OUT", srcName);
    }
    WindowPainter::drawHeader(canvas, _model, _engine, modeStr);

    drawSourceNodes(canvas);
    drawConnections(canvas);
    drawDestNodes(canvas);

    // Footer: SRCE | DEST | PAGE | CHNL | MENU
    const char *tabs[5] = {
        "SRCE", "DEST", "PAGE",
        (_destTab == 0) ? "CHNL" : nullptr,
        "MENU"
    };
    WindowPainter::drawFooter(canvas, tabs, pageKeyState(), -1);

    if (_contextMenuOpen) {
        drawContextMenu(canvas);
    } else if (_popupOpen) {
        drawAmountPopup(canvas);
    } else if (_labelTimer > 0) {
        --_labelTimer;
        drawLabelPopup(canvas);
    }
}

// ── updateLeds() ─────────────────────────────────────────────────────────────

void MatrixRouterPage::updateLeds(Leds &leds) {
    int count = srcCount();
    uint8_t activeDch = (_destTab == 0) ? _midiCh
                      : (_destTab == 1) ? (kSeqChBase | _seqParam)
                      : kCVChBase;

    // Track buttons T0-T7: source nodes
    // CVIN uses T2-T5 (0-indexed 2-5); other tabs use T0-T7 (0-indexed 0-7)
    for (int i = 0; i < 8; ++i) {
        int srcIdx;
        if (_srcTab == 1) {
            if (i < 2 || i > 5) { leds.set(MatrixMap::fromTrack(i), false, false); continue; }
            srcIdx = i - 2;
        } else {
            if (i >= count) { leds.set(MatrixMap::fromTrack(i), false, false); continue; }
            srcIdx = i;
        }
        bool sel = (srcIdx == (int)_selectedSrc);
        bool hasConn = false;
        uint8_t si = toSrcIndex(_srcTab, _srcPage, (int8_t)srcIdx);
        for (int j = 0; j < MatrixRouter::MaxConnections && !hasConn; ++j) {
            const auto &c = _model.matrixRouter().connection(j);
            hasConn = (!c.isEmpty() && c.srcType == _srcTab && c.srcIndex == si);
        }
        leds.set(MatrixMap::fromTrack(i), sel, sel || hasConn);
    }

    // Step buttons S0-S15: destination nodes (S8-S15 dark in CV out mode)
    uint8_t selSi = (_selectedSrc >= 0)
        ? toSrcIndex(_srcTab, _srcPage, _selectedSrc) : 0xFF;
    int dstCount = (_destTab == 2) ? 8 : 16;

    for (int i = 0; i < 16; ++i) {
        if (i >= dstCount) {
            leds.set(MatrixMap::fromStep(i), false, false);
            continue;
        }
        bool sel = (_selectedDstMask >> i) & 1;
        uint8_t dcc = (_destTab == 0) ? (uint8_t)(_ccBank * 16 + i) : (uint8_t)i;
        bool hasConnSrc = false;
        if (_selectedSrc >= 0) {
            for (int j = 0; j < MatrixRouter::MaxConnections && !hasConnSrc; ++j) {
                const auto &c = _model.matrixRouter().connection(j);
                hasConnSrc = (!c.isEmpty() && c.srcType == _srcTab
                    && c.srcIndex == selSi && c.dstCC == dcc
                    && c.dstCh == activeDch);
            }
        }
        leds.set(MatrixMap::fromStep(i), sel, sel || hasConnSrc);
    }
}

// ── keyPress() ────────────────────────────────────────────────────────────────

void MatrixRouterPage::keyPress(KeyPressEvent &event) {
    const auto &key = event.key();

    // PAGE+SHIFT: toggle context menu
    if (key.isContextMenu()) {
        _contextMenuOpen = !_contextMenuOpen;
        _contextMenuSel  = 0;
        event.consume();
        return;
    }

    // Context menu: encoder press executes the selected item; everything else
    // is consumed while the menu is open (encoder rotation navigates)
    if (_contextMenuOpen) {
        if (key.isEncoder()) {
            executeContextMenuItem(_contextMenuSel);
        }
        event.consume();
        return;
    }

    // SHIFT double-tap: deselect all sources and destinations
    if (key.isShift()) {
        if (_shiftTapTimer > 0) {
            _selectedSrc     = -1;
            _selectedDstMask = 0;
            _popupOpen       = false;
            _holdStep        = -1;
            _holdSrc         = -1;
            _holdTimer       = 0;
            _shiftTapTimer   = 0;
            showMessage("DESELECTED");
        } else {
            _shiftTapTimer = kDoubleTapFrames;
        }
        event.consume();
        return;
    }

    // Encoder button: confirm amount popup
    if (key.isEncoder()) {
        if (_popupOpen && _selectedSrc >= 0 && _selectedDstMask != 0) {
            uint8_t si = toSrcIndex(_srcTab, _srcPage, _selectedSrc);
            auto &router = _model.matrixRouter();
            int dstTotal = (_destTab == 2) ? 8 : 16;
            for (int d = 0; d < dstTotal; ++d) {
                if (!(_selectedDstMask >> d & 1)) continue;
                uint8_t dcc = (_destTab == 0) ? (uint8_t)(_ccBank * 16 + d) : (uint8_t)d;
                uint8_t dch = (_destTab == 0) ? _midiCh
                            : (_destTab == 1) ? (kSeqChBase | _seqParam)
                            : kCVChBase;
                if (_popupAmount == 0) {
                    int idx = router.find(_srcTab, si, dcc, dch);
                    if (idx >= 0) router.remove(idx);
                } else {
                    router.addOrUpdate(_srcTab, si, dcc, dch, _popupAmount);
                }
            }
        }
        _popupOpen = false;
        _holdStep  = -1;
        _holdTimer = 0;
        event.consume();
        return;
    }

    // F-button presses: cycle respective setting for one-handed operation
    if (key.isFunction()) {
        switch (key.function()) {
        case 0:  // SRCE: cycle MOD → CV IN → NOTE 1-8 → NOTE 9-16 → MOD
            if (_srcTab == 2 && _srcPage == 0) {
                _srcPage = 1;
                showMessage("SRCE: NOTE 9-16");
            } else if (_srcTab == 2 && _srcPage == 1) {
                _srcTab = 0; _srcPage = 0;
                showMessage("SRCE: MOD");
            } else {
                _srcTab = (_srcTab + 1) % 3;
                _srcPage = 0;
                const char *names[] = { "SRCE: MOD", "SRCE: CV IN", "SRCE: NOTE 1-8" };
                showMessage(names[_srcTab]);
            }
            _selectedSrc     = -1;
            _selectedDstMask = 0;
            break;
        case 1:  // DEST: cycle dest tab
            _destTab = (_destTab + 1) % 3;
            _selectedDstMask = 0;
            _popupOpen       = false;
            {
                const char *names[] = { "DEST: MIDI CC", "DEST: SEQ PARAM", "DEST: CV OUT" };
                showMessage(names[_destTab]);
            }
            break;
        case 2:  // PAGE: cycle CC bank or SEQ parameter
            if (_destTab == 0) {
                _ccBank = (_ccBank + 1) % 8;
                _selectedDstMask = 0;
                {
                    FixedStringBuilder<16> msg;
                    msg("CC %d-%d", _ccBank * 16, _ccBank * 16 + 15);
                    showMessage(msg);
                }
            } else if (_destTab == 1) {
                _seqParam = (_seqParam + 1) % SeqParamCount;
                _selectedDstMask = 0;
                showMessage(seqParamName(_seqParam));
            }
            break;
        case 3:  // CHNL: cycle MIDI channel (CC mode only)
            if (_destTab == 0) {
                _midiCh = (_midiCh + 1) % 16;
                _selectedDstMask = 0;
                {
                    FixedStringBuilder<16> msg;
                    msg("MIDI CH %d", _midiCh + 1);
                    showMessage(msg);
                }
            }
            break;
        case 4:  // MENU: toggle context menu
            _contextMenuOpen = !_contextMenuOpen;
            _contextMenuSel  = 0;
            break;
        }
        event.consume();
        return;
    }

    // Track buttons: select source node
    if (key.isTrack() && !key.pageModifier()) {
        int t = key.track();
        int srcIdx;
        if (_srcTab == 1) {
            // CVIN: T2-T5 (0-indexed 2-5) mapped to CV in 0-3
            if (t < 2 || t > 5) { event.consume(); return; }
            srcIdx = t - 2;
        } else {
            if (t >= srcCount()) { event.consume(); return; }
            srcIdx = t;
        }

        bool wasSrcSelected = (srcIdx == (int)_selectedSrc);
        _selectedSrc = wasSrcSelected ? (int8_t)-1 : (int8_t)srcIdx;
        _popupOpen   = false;
        _holdStep    = -1;
        _holdSrc     = -1;
        _holdTimer   = 0;

        // Start hold timer for label popup
        if (!wasSrcSelected) {
            _holdSrc   = (int8_t)srcIdx;
            _holdTimer = kHoldFrames;
        }

        event.consume();
        return;
    }

    // Step buttons: select/deselect destinations; double-tap = disconnect; hold = popup
    if (key.isStep() && !key.pageModifier()) {
        int s = key.step();
        int maxDst = (_destTab == 2) ? 8 : 16;
        if (s >= maxDst) { event.consume(); return; }

        uint8_t dcc = (_destTab == 0) ? (uint8_t)(_ccBank * 16 + s) : (uint8_t)s;
        uint8_t dch = (_destTab == 0) ? _midiCh
                    : (_destTab == 1) ? (kSeqChBase | _seqParam)
                    : kCVChBase;

        // Double-tap: disconnect routing for current source
        if (_tapTimer > 0 && s == (int)_tapStep && _selectedSrc >= 0) {
            uint8_t si = toSrcIndex(_srcTab, _srcPage, _selectedSrc);
            int idx = _model.matrixRouter().find(_srcTab, si, dcc, dch);
            if (idx >= 0) {
                _model.matrixRouter().remove(idx);
                showMessage("REMOVED");
            }
            _selectedDstMask &= ~(1u << s);
            _tapStep   = -1;
            _tapTimer  = 0;
            _holdStep  = -1;
            _holdSrc   = -1;
            _holdTimer = 0;
            event.consume();
            return;
        }

        bool wasSelected = (_selectedDstMask >> s) & 1;
        if (key.shiftModifier()) {
            // SHIFT: toggle this dest in/out of multi-selection mask
            _selectedDstMask ^= (1u << s);
        } else {
            // No SHIFT: exclusive selection (deselect all, select only this)
            if (wasSelected && _selectedDstMask == (1u << s)) {
                _selectedDstMask = 0;  // re-press the only selected → deselect
            } else {
                _selectedDstMask = (1u << s);
            }
        }
        bool nowSelected = (_selectedDstMask >> s) & 1;

        // Create connection (amount=0) if src selected and dst just added
        if (nowSelected && !wasSelected && _selectedSrc >= 0) {
            uint8_t si = toSrcIndex(_srcTab, _srcPage, _selectedSrc);
            auto &router = _model.matrixRouter();
            if (router.find(_srcTab, si, dcc, dch) < 0) {
                router.addOrUpdate(_srcTab, si, dcc, dch, 0);
            }
        }

        // Start hold timer for label/amount popup when dst is selected
        if (nowSelected) {
            _holdStep  = (int8_t)s;
            _holdSrc   = -1;
            _holdTimer = kHoldFrames;
        } else {
            if (_holdStep == s) { _holdStep = -1; _holdTimer = 0; }
        }

        // Double-tap tracking
        _tapStep   = (int8_t)s;
        _tapTimer  = kDoubleTapFrames;
        _popupOpen = false;

        event.consume();
        return;
    }
}

// ── encoder() ─────────────────────────────────────────────────────────────────

void MatrixRouterPage::encoder(EncoderEvent &event) {
    int delta = event.value();

    // Context menu navigation
    if (_contextMenuOpen) {
        static constexpr int kMenuCount = 4;
        if (delta > 0) _contextMenuSel = (_contextMenuSel + 1) % kMenuCount;
        else           _contextMenuSel = (_contextMenuSel + kMenuCount - 1) % kMenuCount;
        event.consume();
        return;
    }

    // Popup open: adjust amount
    if (_popupOpen) {
        int amt = (int)_popupAmount + delta;
        if (amt < -100) amt = -100;
        if (amt > 100)  amt = 100;
        _popupAmount = (int8_t)amt;
        event.consume();
        return;
    }

    // F0 (SRCE) + encoder → cycle MOD → CV IN → NOTE 1-8 → NOTE 9-16 → MOD
    if (pageKeyState()[Key::F0]) {
        if (delta > 0) {
            if      (_srcTab == 2 && _srcPage == 0) { _srcPage = 1; }
            else if (_srcTab == 2 && _srcPage == 1) { _srcTab = 0; _srcPage = 0; }
            else { _srcTab = (_srcTab + 1) % 3; _srcPage = 0; }
        } else {
            if      (_srcTab == 2 && _srcPage == 1) { _srcPage = 0; }
            else if (_srcTab == 2 && _srcPage == 0) { _srcTab = 1; _srcPage = 0; }
            else if (_srcTab == 0)                  { _srcTab = 2; _srcPage = 1; }
            else { _srcTab = (_srcTab + 2) % 3; _srcPage = 0; }
        }
        _selectedSrc     = -1;
        _selectedDstMask = 0;
        event.consume();
        return;
    }

    // F1 (DEST) + encoder → cycle dest tab
    if (pageKeyState()[Key::F1]) {
        if (delta > 0) _destTab = (_destTab + 1) % 3;
        else           _destTab = (_destTab + 2) % 3;
        _selectedDstMask = 0;
        _popupOpen       = false;
        const char *msg = (_destTab == 0) ? "DEST: MIDI CC"
                        : (_destTab == 1) ? "DEST: SEQ PARAM"
                        : "DEST: CV OUT";
        showMessage(msg);
        event.consume();
        return;
    }

    // F2 (PAGE) + encoder → cycle CC bank or SEQ parameter
    if (pageKeyState()[Key::F2]) {
        if (_destTab == 0) {
            if (delta > 0) _ccBank = (_ccBank + 1) % 8;
            else           _ccBank = (_ccBank + 7) % 8;
            _selectedDstMask = 0;
            FixedStringBuilder<16> msg;
            msg("CC %d-%d", _ccBank * 16, _ccBank * 16 + 15);
            showMessage(msg);
        } else if (_destTab == 1) {
            if (delta > 0) _seqParam = (_seqParam + 1) % SeqParamCount;
            else           _seqParam = (_seqParam + SeqParamCount - 1) % SeqParamCount;
            _selectedDstMask = 0;
            showMessage(seqParamName(_seqParam));
        }
        event.consume();
        return;
    }

    // F3 (CHNL) + encoder → cycle MIDI channel (CC mode only)
    if (pageKeyState()[Key::F3] && _destTab == 0) {
        if (delta > 0) _midiCh = (_midiCh + 1)  % 16;
        else           _midiCh = (_midiCh + 15) % 16;
        _selectedDstMask = 0;
        FixedStringBuilder<16> msg;
        msg("MIDI CH %d", _midiCh + 1);
        showMessage(msg);
        event.consume();
        return;
    }

    event.consume();
}
