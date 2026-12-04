#pragma once

#include "Config.h"
#include "NoteSequence.h"

#include "core/utils/StringBuilder.h"

#include <cstdint>

class Project;

// Linear undo/redo history for note sequence edits.
//
// Pages call snapshot() with the PRE-edit sequence before modifying it. The
// post-edit (live) state is not in the history yet; _diverged marks that.
// The first undo() captures the live state into the history so redo() can
// return all the way to the newest edit (without this, redo was off by one
// and the final edit state was unreachable).
//
// Invariant: when !_diverged, the live sequence at the current snapshot's
// track/pattern equals _history[_currentIndex].sequence.
class UndoManager {
public:
    UndoManager();

    // Snapshot management
    void snapshot(int trackIndex, int patternIndex, const NoteSequence &sequence, const char *description = nullptr);
    bool undo(Project &project, int &trackIndex, int &patternIndex, NoteSequence &sequence, const char *&description);
    bool redo(int &trackIndex, int &patternIndex, NoteSequence &sequence, const char *&description);

    // State queries
    bool canUndo() const { return _diverged ? _currentIndex >= 0 : _currentIndex > 0; }
    bool canRedo() const { return !_diverged && _currentIndex < _count - 1; }

    // Track index the next undo/redo would restore onto (-1 if none), so the
    // caller can check the track is still a note track BEFORE consuming history.
    int undoTrackIndex() const;
    int redoTrackIndex() const;

    // Clear history (e.g., when loading a project)
    void clear();

    // Debouncing: check if enough time has passed since last snapshot
    bool shouldSnapshot(uint32_t currentTicks) const;

private:
    struct Snapshot {
        int trackIndex;
        int patternIndex;
        NoteSequence sequence;
        uint32_t timestamp;
        char description[16];  // Short description of what was changed
    };

    static constexpr int HistorySize = 16;

    // Reserve the next free slot, evicting the oldest entry when full
    // (shifts the array down and adjusts _currentIndex). Returns the slot index.
    int appendSlot();
    static void copyDescription(Snapshot &snapshot, const char *description);

    Snapshot _history[HistorySize];
    int _currentIndex;      // Snapshot matching the live state (-1 if empty)
    int _count;             // Number of valid snapshots (0 to HistorySize)
    bool _diverged;         // Live sequence has edits newer than _history[_currentIndex]
    uint32_t _lastSnapshotTime;

    static constexpr uint32_t SnapshotDebounceMs = 500;  // Minimum time between snapshots
};
