#include "MatrixRouter.h"

#include "Serialize.h"

void MatrixRouter::clear() {
    for (int i = 0; i < MaxConnections; ++i) {
        _connections[i].srcType = EmptySlot;
    }
}

int MatrixRouter::find(uint8_t srcType, uint8_t srcIndex, uint8_t dstCC, uint8_t dstCh) const {
    for (int i = 0; i < MaxConnections; ++i) {
        const auto &c = _connections[i];
        if (!c.isEmpty() &&
            c.srcType  == srcType  &&
            c.srcIndex == srcIndex &&
            c.dstCC    == dstCC    &&
            c.dstCh    == dstCh) {
            return i;
        }
    }
    return -1;
}

int MatrixRouter::addOrUpdate(uint8_t srcType, uint8_t srcIndex,
                               uint8_t dstCC, uint8_t dstCh, int8_t amount) {
    // Update existing
    int idx = find(srcType, srcIndex, dstCC, dstCh);
    if (idx >= 0) {
        _connections[idx].amount = amount;
        return idx;
    }
    // Find empty slot
    for (int i = 0; i < MaxConnections; ++i) {
        if (_connections[i].isEmpty()) {
            auto &c = _connections[i];
            // fill the fields first, publish srcType last: the engine task skips
            // EmptySlot entries, so it never sees a half-written connection
            c.srcIndex = srcIndex;
            c.dstCC = dstCC;
            c.dstCh = dstCh;
            c.amount = amount;
            c.srcType = srcType;
            return i;
        }
    }
    return -1; // No room
}

void MatrixRouter::remove(int index) {
    if (index >= 0 && index < MaxConnections) {
        _connections[index].srcType = EmptySlot;
    }
}

void MatrixRouter::write(VersionedSerializedWriter &writer) const {
    for (int i = 0; i < MaxConnections; ++i) {
        const auto &c = _connections[i];
        writer.write(c.srcType);
        writer.write(c.srcIndex);
        writer.write(c.dstCC);
        writer.write(c.dstCh);
        writer.write(c.amount);
    }
}

void MatrixRouter::read(VersionedSerializedReader &reader) {
    for (int i = 0; i < MaxConnections; ++i) {
        auto &c = _connections[i];
        reader.read(c.srcType);
        reader.read(c.srcIndex);
        reader.read(c.dstCC);
        reader.read(c.dstCh);
        reader.read(c.amount);
    }
    validate();
}

void MatrixRouter::validate() {
    for (int i = 0; i < MaxConnections; ++i) {
        auto &c = _connections[i];
        if (c.isEmpty()) continue;
        bool ok = (c.srcType == SrcMod  && c.srcIndex < 8)  ||  // CONFIG_MODULATOR_COUNT
                  (c.srcType == SrcCVIn && c.srcIndex < 4)  ||  // CONFIG_CV_INPUT_CHANNELS
                  (c.srcType == SrcNote && c.srcIndex < 16);    // CONFIG_TRACK_COUNT
        ok = ok && c.dstCC <= 127 && c.amount >= -100 && c.amount <= 100;
        if (!ok) {
            c.srcType = EmptySlot;
        }
    }
}
