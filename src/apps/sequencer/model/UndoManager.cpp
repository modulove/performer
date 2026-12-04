#include "UndoManager.h"

#include "os/os.h"
#include <cstring>

UndoManager::UndoManager() :
    _currentIndex(-1),
    _count(0),
    _lastSnapshotTime(0)
{
}

void UndoManager::snapshot(int trackIndex, int patternIndex, const NoteSequence &sequence, const char *description) {
    // If we're not at the end of history, discard redo history
    if (_currentIndex < _count - 1) {
        _count = _currentIndex + 1;
    }

    // Move to next slot (circular buffer)
    _currentIndex++;
    if (_currentIndex >= HistorySize) {
        // Shift history down, losing oldest entry
        for (int i = 1; i < HistorySize; ++i) {
            _history[i - 1] = _history[i];
        }
        _currentIndex = HistorySize - 1;
    }

    // Store snapshot
    _history[_currentIndex].trackIndex = trackIndex;
    _history[_currentIndex].patternIndex = patternIndex;
    _history[_currentIndex].sequence = sequence;
    _history[_currentIndex].timestamp = os::ticks();

    // Store description (or empty if null)
    if (description) {
        strncpy(_history[_currentIndex].description, description, sizeof(_history[_currentIndex].description) - 1);
        _history[_currentIndex].description[sizeof(_history[_currentIndex].description) - 1] = '\0';
    } else {
        _history[_currentIndex].description[0] = '\0';
    }

    // Update count
    if (_count < HistorySize) {
        _count = _currentIndex + 1;
    }

    _lastSnapshotTime = os::ticks();
}

bool UndoManager::undo(int &trackIndex, int &patternIndex, NoteSequence &sequence, const char *&description) {
    if (!canUndo()) {
        return false;
    }

    // Restore snapshot at current index
    trackIndex = _history[_currentIndex].trackIndex;
    patternIndex = _history[_currentIndex].patternIndex;
    sequence = _history[_currentIndex].sequence;
    description = _history[_currentIndex].description;

    // Move back one step for next undo
    _currentIndex--;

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

void UndoManager::clear() {
    _currentIndex = -1;
    _count = 0;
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
