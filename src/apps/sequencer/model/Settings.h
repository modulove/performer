#pragma once

#include "Calibration.h"
#include "Serialize.h"
#include "UserSettings.h"

class Settings {
public:
    // 1: calibration + 4 user settings (<= v0.1.0)
    // 2: + CV input range/mode user settings
    static constexpr uint32_t Version = 2;

    static const char *Filename;

    Settings();

    const Calibration &calibration() const { return _calibration; }
          Calibration &calibration()       { return _calibration; }

    const UserSettings &userSettings() const { return _userSettings; }
          UserSettings &userSettings()       { return _userSettings; }

    void clear();

    void write(VersionedSerializedWriter &writer) const;
    bool read(VersionedSerializedReader &reader);

    void writeToFlash() const;
    bool readFromFlash();

private:
    Calibration _calibration;
    UserSettings _userSettings;
};
