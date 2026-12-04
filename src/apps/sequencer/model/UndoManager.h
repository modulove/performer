#pragma once

#include "Config.h"
#include "NoteSequence.h"

#include "core/utils/StringBuilder.h"

#include <cstdint>

class UndoManager {
public:
    UndoManager();

    // Snapshot management
    void snapshot(int trackIndex, int patternIndex, const NoteSequence &sequence, const char *description = nullptr);
    bool undo(int &trackIndex, int &patternIndex, NoteSequence &sequence, const char *&description);
    bool redo(int &trackIndex, int &patternIndex, NoteSequence &sequence, const char *&description);

    // State queries
    bool canUndo() const { return _currentIndex >= 0; }
    bool canRedo() const { return _currentIndex < _count - 1; }

    // Clear history (e.g., when changing tracks/patterns)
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

    Snapshot _history[HistorySize];
    int _currentIndex;      // Points to current state (-1 if empty)
    int _count;             // Number of valid snapshots (0 to HistorySize)
    uint32_t _lastSnapshotTime;

    static constexpr uint32_t SnapshotDebounceMs = 500;  // Minimum time between snapshots
};
