#pragma once

#include <core/io/VersionedSerializedWriter.h>
#include <core/io/VersionedSerializedReader.h>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <string>

#define SettingBrightness "brightness"
#define SettingScreensaver "screensaver"
#define SettingWakeMode "wakemode"
#define SettingDimSequence "dimsequence"

class BaseSetting {
public:
    virtual std::string getKey() = 0;
    virtual void shiftValue(int shift) = 0;
    virtual void setValue(int value) = 0;
    virtual std::string getMenuItem() = 0;
    virtual std::string getMenuItemKey() = 0;
    virtual void read(VersionedSerializedReader &writer) = 0;
    virtual void write(VersionedSerializedWriter &writer) = 0;
    virtual void reset() = 0;
};

template<typename T>
class Setting : public BaseSetting {
public:
    Setting(
        std::string key,
        std::string menuItem,
        std::vector<std::string> menuItemKeys,
        std::vector<T> menuItemValues,
        T defaultValue
    ) :
        _value(defaultValue),
        _key(std::move(key)),
        _menuItem(std::move(menuItem)),
        _menuItemKeys(std::move(menuItemKeys)),
        _menuItemValues(std::move(menuItemValues)),
        _defaultValue(defaultValue)
    {}

    std::string getKey() override {
        return _key;
    }

    std::string getMenuItem() override {
        return _menuItem;
    }

    std::string getMenuItemKey() override {
        return _menuItemKeys[getCurrentIndex()];
    }

    void setValue(int index) override {
        unsigned int validIndex = (index >= 0) ? index : 0;
        if (validIndex > _menuItemValues.size() - 1) validIndex = _menuItemValues.size() - 1;
        _value = _menuItemValues[validIndex];
    };

    void shiftValue(int shift) override {
        setValue(getCurrentIndex() + shift);
    };

    T &getValue() {
        return _value;
    };

    const T &getValue() const {
        return _value;
    }

    void reset() override {
        _value = _defaultValue;
    };

    void read(VersionedSerializedReader &reader) override {
        reader.read(getValue());
        // only accept values from the table (the UI indexes the menu by value)
        if (indexOf(_value) < 0) {
            reset();
        }
    };

    void write(VersionedSerializedWriter &writer) override {
        writer.write(getValue());
    };

private:
    __attribute__((noinline)) int indexOf(const T &value) const {
        for (size_t i = 0; i < _menuItemValues.size(); ++i) {
            if (_menuItemValues[i] == value) return int(i);
        }
        return -1;
    }

    int getCurrentIndex() {
        // never index past the menu tables
        int index = indexOf(_value);
        if (index < 0) index = indexOf(_defaultValue);
        return index < 0 ? 0 : index;
    }

    T _value;

    std::string _key;
    std::string _menuItem;
    std::vector<std::string> _menuItemKeys;
    std::vector<T> _menuItemValues;
    T _defaultValue;
};

class BrightnessSetting : public Setting<float> {
public:
    BrightnessSetting() : Setting(
            SettingBrightness,
            "Brightness",
            {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10"},
            {0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0},
            1.0
    ) {}
};

class ScreensaverSetting : public Setting<uint32_t> {
public:
    ScreensaverSetting() : Setting(
            SettingScreensaver,
            "Screensaver",
            {"off", "3s", "5s", "10s", "30s", "1m", "10m", "30m"},
            {0, 3000,  5000,  10000, 30000, 60000, 600000, 1800000},
            0
    ) {}
};

class WakeModeSetting : public Setting<int> {
public:
    WakeModeSetting() : Setting(
            SettingWakeMode,
            "Wake Mode",
            {"always", "required"},
            {0, 1},
            0
    ) {}
};

class DimSequenceSetting : public Setting<bool> {
public:
    DimSequenceSetting() : Setting(
            SettingDimSequence,
            "Dim Sequence",
            {"off", "on"},
            {false, true},
            false
    ) {}
};

class CvInputRangeSetting : public Setting<float> {
public:
    CvInputRangeSetting(const std::string &key, const std::string &label) : Setting(
            key,
            label,
            {"2.5V", "5V", "10V"},
            {2.5f, 5.0f, 10.0f},
            5.0f
    ) {}
};

class CvInputModeSetting : public Setting<int> {
public:
    CvInputModeSetting(const std::string &key, const std::string &label) : Setting(
            key,
            label,
            {"Bipolar", "Unipolar"},
            {0, 1},
            0
    ) {}
};

class UserSettings {
public:
    UserSettings() {
        addSetting(new BrightnessSetting());
        addSetting(new ScreensaverSetting());
        addSetting(new WakeModeSetting());
        addSetting(new DimSequenceSetting());
        for (int i = 1; i <= 4; ++i) {
            std::string n = std::string(1, '0' + i);
            addSetting(new CvInputRangeSetting("cvinrange" + n, "CV In " + n + " Range"));
            addSetting(new CvInputModeSetting("cvinmode" + n,   "CV In " + n + " Mode"));
        }
    }

    //----------------------------------------
    // Methods
    //----------------------------------------

    void set(int key, int value);
    void shift(int key, int shift);
    BaseSetting *get(int key);
    template<typename S>
    S *get(std::string key) { return dynamic_cast<S *>(_get(key)); }
    const std::vector<BaseSetting *> &all() const { return _settings; }

    void clear();
    void write(VersionedSerializedWriter &writer) const;
    void read(VersionedSerializedReader &reader);

    // Settings::Version 1 (<= v0.1.0) stored only the first LegacyCount settings.
    // Settings appended later must only be read from version 2 data onwards.
    static constexpr int LegacyCount = 4;

private:
    std::vector<BaseSetting *> _settings;

    template<typename T>
    void addSetting(Setting<T> *setting) {
        _settings.push_back(setting);
    }
    BaseSetting *_get(const std::string &key);
};
