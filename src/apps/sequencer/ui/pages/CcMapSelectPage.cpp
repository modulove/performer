#include "CcMapSelectPage.h"

#include "model/FileManager.h"

#include "ui/painters/WindowPainter.h"

static const char *functionNames[] = { nullptr, nullptr, nullptr, "CANCEL", "LOAD" };

CcMapSelectPage::CcMapSelectPage(PageManager &manager, PageContext &context) :
    ListPage(manager, context, _listModel),
    _listModel(context.model.ccLabels())
{}

void CcMapSelectPage::show(ResultCallback callback) {
    _callback = callback;
    setSelectedRow(0);
    auto &labels = _model.ccLabels();
    _scanning = true;
    if (!FileManager::task([&labels] () {
        labels.scanMaps();
        return fs::OK;
    }, [this] (fs::Error) {
        _scanning = false;
    })) {
        showMessage("SD CARD BUSY");
    }
    ListPage::show();
}

void CcMapSelectPage::enter() {}

void CcMapSelectPage::exit() {}

void CcMapSelectPage::draw(Canvas &canvas) {
    WindowPainter::clear(canvas);

    int count = _model.ccLabels().mapCount();
    WindowPainter::drawHeader(canvas, _model, _engine,
        _scanning ? "SCANNING ..." : count > 0 ? "SELECT CC MAP" : "NO MAPS IN CCMAPS/");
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
    if (result && (_scanning || selectedRow() >= _model.ccLabels().mapCount())) {
        return;  // nothing (yet) to load
    }
    int index = selectedRow();
    Page::close();
    if (_callback) {
        _callback(result, index);
    }
}
