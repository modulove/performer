#pragma once

#include "Project.h"
#include "Settings.h"
#include "CcLabels.h"
#include "ClipBoard.h"
#include "MatrixRouter.h"
#include "UndoManager.h"
#include "Serialize.h"

#include "os/os.h"

class Model {
public:
    //----------------------------------------
    // Types
    //----------------------------------------

    class WriteLock : public os::InterruptLock {};

    class ConfigLock {
    public:
        ConfigLock() {
        }

        ~ConfigLock() {
        }
    };

    //----------------------------------------
    // Properties
    //----------------------------------------

    const Project &project() const { return _project; }
          Project &project()       { return _project; }

    const Settings &settings() const { return _settings; }
          Settings &settings()       { return _settings; }

    const CcLabels &ccLabels() const { return _ccLabels; }
          CcLabels &ccLabels()       { return _ccLabels; }

    const MatrixRouter &matrixRouter() const { return _matrixRouter; }
          MatrixRouter &matrixRouter()       { return _matrixRouter; }

    const ClipBoard &clipBoard() const { return _clipBoard; }
          ClipBoard &clipBoard()       { return _clipBoard; }

    const UndoManager &undoManager() const { return _undoManager; }
          UndoManager &undoManager()       { return _undoManager; }

    //----------------------------------------
    // Methods
    //----------------------------------------

    Model();

    void init();

private:
    Project _project;
    Settings _settings;
    CcLabels _ccLabels;
    MatrixRouter _matrixRouter;
    ClipBoard _clipBoard;
    UndoManager _undoManager;
};
