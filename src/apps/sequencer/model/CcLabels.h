#pragma once

#include <cstring>

// Loads a CC number → label mapping from the SD card.
//
// Single-file mode: place CCMAP.TXT in the SD root, call load().
// Multi-file mode:  place .TXT files in a CCMAPS/ folder, call
//                   scanMaps() then loadMap(index).
//
// File format (one entry per line):
//   # Comment lines are ignored
//   1,CUTOFF
//   2,RESO
//   11,HARMO
//
// Numbers are MIDI CC numbers (0-127). Labels are trimmed to 5 characters.
// A dot may be used as a word separator, e.g. "F.ENV", "A.ATK", "D.TIM".

class CcLabels {
public:
    static constexpr int MaxCC          = 128;
    static constexpr int MaxLabelLen    = 5;
    static constexpr int MaxMaps        = 16;
    static constexpr int MaxFilenameLen = 24;
    static constexpr int MaxTitleLen    = 16;
    static constexpr const char *Filename   = "CCMAP.TXT";
    static constexpr const char *MapsFolder = "CCMAPS";

    struct MapInfo {
        char filename[MaxFilenameLen + 1];
        char title[MaxTitleLen + 1];
    };

    CcLabels() { clear(); }

    // Label access
    const char *label(int cc) const {
        if (cc < 0 || cc >= MaxCC || _labels[cc][0] == '\0') return nullptr;
        return _labels[cc];
    }
    bool hasLabel(int cc) const { return label(cc) != nullptr; }
    bool isLoaded() const { return _loaded; }

    // Single-file load (root CCMAP.TXT)
    void clear();
    bool load();

    // Multi-file: scan CCMAPS/ folder, then load by index
    int  scanMaps();
    bool loadMap(int index);

    int            mapCount()     const { return _mapCount; }
    const MapInfo &mapInfo(int i) const { return _maps[i]; }
    // Returns display title of the currently loaded map, or nullptr if none
    const char    *currentTitle() const { return _currentTitle[0] ? _currentTitle : nullptr; }

    // When a map is loaded, find the next CC with a label in direction +1 or -1.
    // Falls back to plain increment if no other labeled CC exists.
    int nextLabeledCC(int current, int dir) const;

private:
    void parseLine(const char *line);
    bool loadFromPath(const char *path);
    void filenameToTitle(const char *filename, char *titleOut);

    char    _labels[MaxCC][MaxLabelLen + 1];  // 128 × 6 = 768 bytes
    bool    _loaded = false;

    MapInfo _maps[MaxMaps];                   // up to 16 map files
    int     _mapCount = 0;
    char    _currentTitle[MaxTitleLen + 1] = {};
};
