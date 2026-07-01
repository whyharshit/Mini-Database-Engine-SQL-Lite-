// Serializer.h - Fixed-width binary (de)serialisation of records.
//
// Records are stored on disk as fixed-size slots so a row id maps directly to a
// byte offset (offset = dataStart + rowId * recordSize). Each slot begins with a
// 1-byte tombstone flag (1 = live, 0 = deleted) followed by one field per column:
//   INT  -> 8 bytes, little-endian, two's complement
//   TEXT -> 4-byte length prefix + `size` bytes of buffer (null padded)
#ifndef MDB_SERIALIZER_H
#define MDB_SERIALIZER_H

#include "Common.h"
#include <cstring>

namespace mdb {

class Serializer {
public:
    // On-disk byte width of a single column's field.
    static uint32_t fieldSize(const Column& col) {
        return col.type == Type::INT ? 8u : (4u + col.size);
    }

    // Total slot size for a schema, including the leading tombstone byte.
    static uint32_t recordSize(const Schema& schema) {
        uint32_t sz = 1; // tombstone
        for (const auto& col : schema.columns) sz += fieldSize(col);
        return sz;
    }

    // Encode a full record into `out` (which must be recordSize bytes). `live`
    // sets the tombstone flag.
    static void encode(const Schema& schema, const Record& rec, bool live,
                       std::vector<uint8_t>& out) {
        out.assign(recordSize(schema), 0);
        size_t off = 0;
        out[off++] = live ? 1 : 0;
        for (size_t c = 0; c < schema.columns.size(); ++c) {
            const Column& col = schema.columns[c];
            const Value&  v   = rec[c];
            if (col.type == Type::INT) {
                putInt(&out[off], v.i);
                off += 8;
            } else {
                std::string s = v.s;
                if (s.size() > col.size) s.resize(col.size); // truncate to capacity
                putU32(&out[off], static_cast<uint32_t>(s.size()));
                std::memcpy(&out[off + 4], s.data(), s.size());
                off += 4 + col.size;
            }
        }
    }

    // Decode a slot. Returns false if the tombstone marks it deleted.
    static bool decode(const Schema& schema, const uint8_t* buf, Record& rec) {
        size_t off = 0;
        bool live = buf[off++] != 0;
        if (!live) return false;
        rec.resize(schema.columns.size());
        for (size_t c = 0; c < schema.columns.size(); ++c) {
            const Column& col = schema.columns[c];
            if (col.type == Type::INT) {
                rec[c] = Value::makeInt(getInt(&buf[off]));
                off += 8;
            } else {
                uint32_t len = getU32(&buf[off]);
                if (len > col.size) len = col.size;
                rec[c] = Value::makeText(std::string(
                    reinterpret_cast<const char*>(&buf[off + 4]), len));
                off += 4 + col.size;
            }
        }
        return true;
    }

    // --- little-endian primitives ---
    static void putU32(uint8_t* p, uint32_t v) {
        for (int b = 0; b < 4; ++b) p[b] = static_cast<uint8_t>((v >> (8 * b)) & 0xFF);
    }
    static uint32_t getU32(const uint8_t* p) {
        uint32_t v = 0;
        for (int b = 0; b < 4; ++b) v |= static_cast<uint32_t>(p[b]) << (8 * b);
        return v;
    }
    static void putInt(uint8_t* p, int64_t v) {
        uint64_t u = static_cast<uint64_t>(v);
        for (int b = 0; b < 8; ++b) p[b] = static_cast<uint8_t>((u >> (8 * b)) & 0xFF);
    }
    static int64_t getInt(const uint8_t* p) {
        uint64_t u = 0;
        for (int b = 0; b < 8; ++b) u |= static_cast<uint64_t>(p[b]) << (8 * b);
        return static_cast<int64_t>(u);
    }
};

} // namespace mdb

#endif // MDB_SERIALIZER_H
