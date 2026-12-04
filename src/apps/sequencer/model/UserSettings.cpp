#include "UserSettings.h"

void UserSettings::set(int key, int value) {
    if (auto *s = get(key)) s->setValue(value);
}

void UserSettings::shift(int key, int shift) {
    if (auto *s = get(key)) s->shiftValue(shift);
}

BaseSetting *UserSettings::_get(const std::string& key) {
    for (auto &setting : _settings) {
        if (setting->getKey() == key) {
            return setting;
        }
    }
    return nullptr;
}

BaseSetting *UserSettings::get(int key) {
    if (key < 0 || key >= int(_settings.size())) return nullptr;
    return _settings[key];
}

void UserSettings::clear() {
    for (auto &setting : _settings) {
        setting->reset();
    }
}

void UserSettings::write(VersionedSerializedWriter &writer) const {
    for (auto &setting : _settings) {
        setting->write(writer);
    }
}

void UserSettings::read(VersionedSerializedReader &reader) {
    int count = reader.dataVersion() >= 2 ? int(_settings.size()) : LegacyCount;
    for (int i = 0; i < count && i < int(_settings.size()); ++i) {
        _settings[i]->read(reader);
    }
}