#include "CcLabels.h"

#include "core/fs/File.h"
#include "core/fs/Directory.h"

#include <cstdlib>
#include <cstring>

void CcLabels::clear() {
    for (int i = 0; i < MaxCC; ++i) {
        _labels[i][0] = '\0';
    }
    _loaded = false;
    _currentTitle[0] = '\0';
}

bool CcLabels::load() {
    _currentTitle[0] = '\0';
    return loadFromPath(Filename);
}

bool CcLabels::loadFromPath(const char *path) {
    // Clear labels but preserve _mapCount / _maps (scan results)
    for (int i = 0; i < MaxCC; ++i) {
        _labels[i][0] = '\0';
    }
    _loaded = false;

    fs::File file;
    if (file.open(path, fs::File::Read) != fs::OK) {
        return false;
    }

    char lineBuf[32];
    int lineLen = 0;

    while (!file.eof()) {
        char c;
        size_t bytesRead = 0;
        file.read(&c, 1, &bytesRead);
        if (bytesRead == 0) break;

        if (c == '\n' || c == '\r') {
            if (lineLen > 0) {
                lineBuf[lineLen] = '\0';
                parseLine(lineBuf);
                lineLen = 0;
            }
        } else if (lineLen < (int)sizeof(lineBuf) - 1) {
            lineBuf[lineLen++] = c;
        }
    }

    // Handle last line without trailing newline
    if (lineLen > 0) {
        lineBuf[lineLen] = '\0';
        parseLine(lineBuf);
    }

    _loaded = true;
    return true;
}

// case-insensitive ".txt" extension check (FatFS may return 8.3 uppercase
// names or mixed-case long filenames depending on LFN configuration)
static bool hasTxtExtension(const char *name, int len) {
    if (len < 5) return false;
    const char *ext = name + len - 4;
    return ext[0] == '.' &&
           (ext[1] == 'T' || ext[1] == 't') &&
           (ext[2] == 'X' || ext[2] == 'x') &&
           (ext[3] == 'T' || ext[3] == 't');
}

int CcLabels::scanMaps() {
    _mapCount = 0;
    fs::Directory dir(MapsFolder);
    while (dir.next() && _mapCount < MaxMaps) {
        const char *name = dir.info().name();
        int len = strlen(name);
        if (!hasTxtExtension(name, len)) continue;

        strncpy(_maps[_mapCount].filename, name, MaxFilenameLen);
        _maps[_mapCount].filename[MaxFilenameLen] = '\0';
        filenameToTitle(_maps[_mapCount].filename, _maps[_mapCount].title);
        ++_mapCount;
    }
    return _mapCount;
}

bool CcLabels::loadMap(int index) {
    if (index < 0 || index >= _mapCount) return false;

    // Build path: CCMAPS/FILENAME.TXT
    char path[8 + MaxFilenameLen + 1];
    int flen = strlen(MapsFolder);
    strcpy(path, MapsFolder);
    path[flen] = '/';
    strcpy(path + flen + 1, _maps[index].filename);

    bool ok = loadFromPath(path);
    if (ok) {
        strncpy(_currentTitle, _maps[index].title, MaxTitleLen);
        _currentTitle[MaxTitleLen] = '\0';
    }
    return ok;
}

void CcLabels::filenameToTitle(const char *filename, char *titleOut) {
    // Strip .txt extension (any case), replace underscores with spaces
    int len = strlen(filename);
    int titleLen = hasTxtExtension(filename, len) ? len - 4 : len;
    if (titleLen > MaxTitleLen) titleLen = MaxTitleLen;
    for (int i = 0; i < titleLen; ++i) {
        titleOut[i] = (filename[i] == '_') ? ' ' : filename[i];
    }
    titleOut[titleLen] = '\0';
}

int CcLabels::nextLabeledCC(int current, int dir) const {
    for (int step = 1; step < MaxCC; ++step) {
        int candidate = (current + dir * step + MaxCC * 2) % MaxCC;
        if (_labels[candidate][0] != '\0') return candidate;
    }
    return current;
}

void CcLabels::parseLine(const char *line) {
    if (line[0] == '#' || line[0] == '\0') return;

    const char *comma = strchr(line, ',');
    if (!comma) return;

    int cc = atoi(line);
    if (cc < 0 || cc >= MaxCC) return;

    const char *src = comma + 1;
    while (*src == ' ') src++;

    strncpy(_labels[cc], src, MaxLabelLen);
    _labels[cc][MaxLabelLen] = '\0';

    // Trim trailing whitespace / CR / LF
    int len = strlen(_labels[cc]);
    while (len > 0 && _labels[cc][len - 1] <= ' ') {
        _labels[cc][--len] = '\0';
    }
}
