#include "UserScale.h"
#include "ProjectVersion.h"

#include <algorithm>

UserScale::Array UserScale::userScales;

UserScale::UserScale() :
    Scale("")
{
    clear();
}

void UserScale::clear() {
    StringUtils::copy(_name, "INIT", sizeof(_name));
    setMode(Mode::Chromatic);
    clearItems();
}

void UserScale::clearItems() {
    setSize(1);
    _items.fill(0);
    if (_mode == Mode::Voltage) {
        _items[1] = 1000;
    }
}

void UserScale::write(VersionedSerializedWriter &writer) const {
    writer.write(_name, NameLength + 1);
    writer.write(_mode);
    writer.write(_size);

    for (int i = 0; i < _size; ++i) {
        writer.write(_items[i]);
    }

    writer.writeHash();
}

bool UserScale::read(VersionedSerializedReader &reader) {
    clear();

    reader.read(_name, NameLength + 1, ProjectVersion::Version5);
    reader.read(_mode);
    reader.read(_size);

    // files from firmware with larger scales: keep what fits, consume the rest
    int fileSize = _size;
    _size = std::min<int>(_size, CONFIG_USER_SCALE_SIZE);
    for (int i = 0; i < fileSize; ++i) {
        if (i < _size) {
            reader.read(_items[i]);
        } else {
            auto dummy = _items[0];
            reader.read(dummy);
        }
    }

    bool success = reader.checkHash();
    if (!success) {
        clear();
    }

    return success;
}
