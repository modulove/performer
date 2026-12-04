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

    // owned by the project (saved/loaded with it); kept here for UI convenience
    const MatrixRouter &matrixRouter() const { return _project.matrixRouter(); }
          MatrixRouter &matrixRouter()       { return _project.matrixRouter(); }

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
    ClipBoard _clipBoard;
    UndoManager _undoManager;
};
