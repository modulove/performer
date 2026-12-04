#include "CcMapSelectPage.h"

#include "ui/painters/WindowPainter.h"

static const char *functionNames[] = { nullptr, nullptr, nullptr, "CANCEL", "LOAD" };

CcMapSelectPage::CcMapSelectPage(PageManager &manager, PageContext &context) :
    ListPage(manager, context, _listModel),
    _listModel(context.model.ccLabels())
{}

void CcMapSelectPage::show(ResultCallback callback) {
    _callback = callback;
    _model.ccLabels().scanMaps();
    setSelectedRow(0);
    ListPage::show();
}

void CcMapSelectPage::enter() {}

void CcMapSelectPage::exit() {}

void CcMapSelectPage::draw(Canvas &canvas) {
    WindowPainter::clear(canvas);

    int count = _model.ccLabels().mapCount();
    WindowPainter::drawHeader(canvas, _model, _engine,
        count > 0 ? "SELECT CC MAP" : "NO MAPS IN CCMAPS/");
    WindowPainter::drawFooter(canvas, functionNames, pageKeyState());

    ListPage::draw(canvas);
}

void CcMapSelectPage::updateLeds(Leds &leds) {}

void CcMapSelectPage::keyPress(KeyPressEvent &event) {
    const auto &key = event.key();

    if (key.isFunction()) {
        switch (key.function()) {
        case 3:  // F4 — Cancel
            closeWithResult(false);
            event.consume();
            return;
        case 4:  // F5 — Load
            closeWithResult(true);
            event.consume();
            return;
        }
    }

    if (key.is(Key::Encoder)) {
        closeWithResult(true);
        event.consume();
        return;
    }

    ListPage::keyPress(event);
}

void CcMapSelectPage::closeWithResult(bool result) {
    int index = selectedRow();
    Page::close();
    if (_callback) {
        _callback(result, index);
    }
}
