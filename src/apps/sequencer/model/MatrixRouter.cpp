#include "MatrixRouter.h"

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
            _connections[i] = { srcType, srcIndex, dstCC, dstCh, amount };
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
