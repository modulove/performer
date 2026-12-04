#pragma once

#include "BasePage.h"

class MatrixRouterPage : public BasePage {
public:
    MatrixRouterPage(PageManager &manager, PageContext &context);

    virtual void enter() override;
    virtual void exit() override;

    virtual void draw(Canvas &canvas) override;
    virtual void updateLeds(Leds &leds) override;

    virtual void keyPress(KeyPressEvent &event) override;
    virtual void encoder(EncoderEvent &event) override;

    static constexpr int SeqParamCount = 16;

private:
    // ── Navigation state ─────────────────────────────────────────────────
    uint8_t _srcTab   = 0;   // 0=MOD, 1=CVIN, 2=NOTE
    uint8_t _srcPage  = 0;   // 0 or 1 (NOTE has 16 tracks, 8 per page)
    uint8_t _destTab  = 0;   // 0=MIDI CC, 1=SEQ parameters, 2=CV OUT
    uint8_t _ccBank   = 0;   // CC bank 0-7 → CC 0-15 … 112-127
    uint8_t _midiCh   = 0;   // MIDI channel 0-15
    uint8_t _seqParam = 0;   // SEQ param index 0-15

    // ── Selection ────────────────────────────────────────────────────────
    int8_t   _selectedSrc     = -1;  // source index within current tab (-1 = none)
    uint16_t _selectedDstMask =  0;  // bitmask of selected destinations (bits 0-15)

    // ── Amount popup ─────────────────────────────────────────────────────
    bool   _popupOpen   = false;
    int8_t _popupAmount = 0;

    // ── Label popup ──────────────────────────────────────────────────────
    uint8_t _labelTimer = 0;
    char    _labelText[24];

    // ── Hold / double-tap state ───────────────────────────────────────────────
    uint8_t _holdTimer = 0;   // countdown to label/amount popup (hold for 1 s)
    int8_t  _holdStep  = -1;  // dest step being held (-1 = none)
    int8_t  _holdSrc   = -1;  // source node being held (-1 = none)
    uint8_t _tapTimer      = 0;   // double-tap detection window countdown
    int8_t  _tapStep       = -1;  // step from previous tap
    uint8_t _shiftTapTimer = 0;   // double-tap SHIFT → deselect all

    // ── Context menu ──────────────────────────────────────────────────────────
    bool    _contextMenuOpen = false;
    uint8_t _contextMenuSel  = 0;

    // ── Helpers ──────────────────────────────────────────────────────────
    int  srcCount() const;
    int  srcNodeX(int idx) const;
    int  dstNodeX(int idx) const;

    // SEQ destination encoding: dstCh = 0x80 | seqParamIndex, dstCC = trackIndex
    static constexpr uint8_t kSeqChBase = 0x80;
    // CV out destination encoding: dstCh = 0x90, dstCC = cvOutIndex (0-7)
    static constexpr uint8_t kCVChBase  = 0x90;
    static const char *seqParamName(int idx);

    void drawSourceNodes(Canvas &canvas) const;
    void drawDestNodes(Canvas &canvas) const;
    void drawConnections(Canvas &canvas) const;
    void drawAmountPopup(Canvas &canvas) const;
    void drawLabelPopup(Canvas &canvas) const;

    static void drawBezier(Canvas &canvas, int x0, int y0, int x1, int y1);

    void    getSrcLabel(int idx, char *out, int maxLen) const;
    void    getDstLabel(int idx, char *out, int maxLen) const;
    int8_t  currentConnectionAmount() const;
    void    drawContextMenu(Canvas &canvas) const;
    void    executeContextMenuItem(int idx);
    void    randomizeRouting();
};
