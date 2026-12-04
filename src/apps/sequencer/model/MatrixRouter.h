#pragma once

#include <cstdint>
#include <cstring>

class VersionedSerializedWriter;
class VersionedSerializedReader;

// Visual patch-bay data model.
//
// Stores up to MaxConnections source→destination pairs, each with a
// bipolar amount (-100..+100).  A slot is free when srcType == EmptySlot.
//
// Source types:
//   0 = MOD   (Modulator 1-8,  srcIndex 0-7)
//   1 = CVIN  (CV Input 1-4,   srcIndex 0-3)
//   2 = NOTE  (Track notes,    srcIndex 0-15)
//
// Destination (Phase 1): MIDI CC, dstCC 0-127, dstCh 0-15.

class MatrixRouter {
public:
    static constexpr int MaxConnections = 48;

    static constexpr uint8_t SrcMod  = 0;
    static constexpr uint8_t SrcCVIn = 1;
    static constexpr uint8_t SrcNote = 2;
    static constexpr uint8_t EmptySlot = 0xFF;

    struct Connection {
        uint8_t srcType;   // SrcMod / SrcCVIn / SrcNote / EmptySlot
        uint8_t srcIndex;  // 0-based within type
        uint8_t dstCC;     // 0-127
        uint8_t dstCh;     // 0-15
        int8_t  amount;    // -100..+100  (0 = transparent)

        bool isEmpty() const { return srcType == EmptySlot; }
    };

    MatrixRouter() { clear(); }

    // Reset all connections.
    void clear();

    // Find an existing connection.  Returns slot index or -1.
    int find(uint8_t srcType, uint8_t srcIndex, uint8_t dstCC, uint8_t dstCh) const;

    // Add a new connection or update amount of an existing one.
    // Returns slot index, or -1 if full.
    int addOrUpdate(uint8_t srcType, uint8_t srcIndex, uint8_t dstCC, uint8_t dstCh, int8_t amount);

    // Remove the connection at slot index.
    void remove(int index);

    // Slot access (all MaxConnections slots, including empty ones).
    const Connection &connection(int i) const { return _connections[i]; }
          Connection &connection(int i)       { return _connections[i]; }

    // Serialization (saved as part of the project, ProjectVersion37+).
    void write(VersionedSerializedWriter &writer) const;
    void read(VersionedSerializedReader &reader);

private:
    // Mark connections with out-of-range fields (corrupt/foreign files) as empty.
    void validate();

    Connection _connections[MaxConnections];  // 48 × 5 = 240 bytes
};
