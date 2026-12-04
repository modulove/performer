#pragma once

#include "ListPage.h"

#include "ui/model/CcMapListModel.h"

#include <functional>

// Modal page for selecting a CC label map file from the CCMAPS/ folder.
// show() scans CCMAPS/ on the file task (FatFS is not reentrant).
// F4 = Cancel, F5 = Load (or press encoder to load).
class CcMapSelectPage : public ListPage {
public:
    CcMapSelectPage(PageManager &manager, PageContext &context);

    using ResultCallback = std::function<void(bool, int)>;

    void show(ResultCallback callback);

    virtual void enter() override;
    virtual void exit() override;

    virtual void draw(Canvas &canvas) override;
    virtual void updateLeds(Leds &leds) override;

    virtual bool isModal() const override { return true; }

    virtual void keyPress(KeyPressEvent &event) override;

private:
    void closeWithResult(bool result);

    ResultCallback  _callback;
    volatile bool   _scanning = false;  // set while the file task scans CCMAPS/
    CcMapListModel  _listModel;
};
