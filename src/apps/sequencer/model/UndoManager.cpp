#include "UndoManager.h"

#include "Project.h"

#include "os/os.h"
#include <cstring>

UndoManager::UndoManager() {
    clear();
}

void UndoManager::copyDescription(Snapshot &snapshot, const char *description) {
    if (description) {
        strncpy(snapshot.description, description, sizeof(snapshot.description) - 1);
        snapshot.description[sizeof(snapshot.description) - 1] = '\0';
    } else {
        snapshot.description[0] = '\0';
    }
}

int UndoManager::appendSlot() {
    if (_count >= HistorySize) {
        // Shift history down, losing the oldest entry
        for (int i = 1; i < HistorySize; ++i) {
            _history[i - 1] = _history[i];
        }
        --_count;
        --_currentIndex;
    }
    return _count++;
}

void UndoManager::snapshot(int trackIndex, int patternIndex, const NoteSequence &sequence, const char *description) {
    // If we're not at the end of history, discard redo history
    if (_currentIndex < _count - 1) {
        _count = _currentIndex + 1;
    }

    // After an undo/redo the live sequence equals _history[_currentIndex], so
    // the pre-edit state is already captured: just mark the live state as
    // diverged instead of storing a duplicate snapshot.
    if (!_diverged && _currentIndex >= 0 && _currentIndex == _count - 1 &&
        _history[_currentIndex].trackIndex == trackIndex &&
        _history[_currentIndex].patternIndex == patternIndex) {
        // refresh the head: the sequence may have changed through a path that
        // doesn't snapshot (e.g. live recording), and the next undo should
        // revert exactly this edit
        _history[_currentIndex].sequence = sequence;
        _history[_currentIndex].timestamp = os::ticks();
        copyDescription(_history[_currentIndex], description);
        _diverged = true;
        _lastSnapshotTime = os::ticks();
        return;
    }

    int index = appendSlot();
    auto &snapshot = _history[index];
    snapshot.trackIndex = trackIndex;
    snapshot.patternIndex = patternIndex;
    snapshot.sequence = sequence;
    snapshot.timestamp = os::ticks();
    copyDescription(snapshot, description);

    _currentIndex = index;
    _diverged = true;
    _lastSnapshotTime = os::ticks();
}

bool UndoManager::undo(Project &project, int &trackIndex, int &patternIndex, NoteSequence &sequence, const char *&description) {
    if (!canUndo()) {
        return false;
    }

    if (_diverged) {
        // First undo after an edit: capture the live (post-edit) state so a
        // later redo can come back to it. The edit happened at the head
        // snapshot's track/pattern (snapshot() stored the pre-edit state).
        int liveTrack = _history[_currentIndex].trackIndex;
        int livePattern = _history[_currentIndex].patternIndex;
        char liveDescription[sizeof(_history[0].description)];
        memcpy(liveDescription, _history[_currentIndex].description, sizeof(liveDescription));

        if (project.track(liveTrack).trackMode() == Track::TrackMode::Note) {
            int index = appendSlot();  // may shift the array and _currentIndex
            auto &live = _history[index];
            live.trackIndex = liveTrack;
            live.patternIndex = livePattern;
            live.sequence = project.track(liveTrack).noteTrack().sequence(livePattern);
            live.timestamp = os::ticks();
            memcpy(live.description, liveDescription, sizeof(liveDescription));
        }
        _diverged = false;
        // _currentIndex still points at the pre-edit snapshot to restore
    } else {
        --_currentIndex;
    }

    trackIndex = _history[_currentIndex].trackIndex;
    patternIndex = _history[_currentIndex].patternIndex;
    sequence = _history[_currentIndex].sequence;
    description = _history[_currentIndex].description;

    return true;
}

bool UndoManager::redo(int &trackIndex, int &patternIndex, NoteSequence &sequence, const char *&description) {
    if (!canRedo()) {
        return false;
    }

    // Move forward one step
    _currentIndex++;

    // Restore snapshot
    trackIndex = _history[_currentIndex].trackIndex;
    patternIndex = _history[_currentIndex].patternIndex;
    sequence = _history[_currentIndex].sequence;
    description = _history[_currentIndex].description;

    return true;
}

int UndoManager::undoTrackIndex() const {
    if (!canUndo()) {
        return -1;
    }
    return _history[_diverged ? _currentIndex : _currentIndex - 1].trackIndex;
}

int UndoManager::redoTrackIndex() const {
    if (!canRedo()) {
        return -1;
    }
    return _history[_currentIndex + 1].trackIndex;
}

void UndoManager::clear() {
    _currentIndex = -1;
    _count = 0;
    _diverged = false;
    _lastSnapshotTime = 0;
}

bool UndoManager::shouldSnapshot(uint32_t currentTicks) const {
    // Always allow first snapshot
    if (_count == 0) {
        return true;
    }

    // Check debounce time
    uint32_t elapsed = currentTicks - _lastSnapshotTime;
    return elapsed >= os::time::ms(SnapshotDebounceMs);
}
