// Common.h - Shared types for the Mini Database Engine.
// Defines the value model (Type / Value), the schema model (Column / Schema),
// and small helpers used across the parser, storage and execution layers.
#ifndef MDB_COMMON_H
#define MDB_COMMON_H

#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>

namespace mdb {

// Supported column/value types. Kept intentionally small: a mini engine only
// needs a signed integer and a variable-but-capacity-bounded text type.
enum class Type : uint8_t {
    INT  = 1,   // stored on disk as a fixed 8-byte little-endian integer
    TEXT = 2    // stored as a 4-byte length prefix + a fixed capacity buffer
};

inline const char* typeName(Type t) {
    switch (t) {
        case Type::INT:  return "INT";
        case Type::TEXT: return "TEXT";
    }
    return "?";
}

// A single dynamically-typed value. This is deliberately a plain tagged struct
// (rather than std::variant, unavailable in C++14) so it serialises trivially.
struct Value {
    Type        type = Type::INT;
    int64_t     i    = 0;    // valid when type == INT
    std::string s;           // valid when type == TEXT

    Value() = default;
    static Value makeInt(int64_t v)              { Value x; x.type = Type::INT;  x.i = v; return x; }
    static Value makeText(const std::string& v)  { Value x; x.type = Type::TEXT; x.s = v; return x; }

    // Rendered form used by the CLI when printing result rows.
    std::string toString() const {
        return type == Type::INT ? std::to_string(i) : s;
    }
};

// A column definition. `size` is the on-disk capacity in bytes for TEXT columns
// (ignored for INT, which is always 8 bytes).
struct Column {
    std::string name;
    Type        type = Type::INT;
    uint32_t    size = 0;   // TEXT capacity (number of chars); 0 for INT
};

// The layout of a table: its ordered columns and which one (if any) is the
// primary key that the B+ tree index is built on.
struct Schema {
    std::vector<Column> columns;
    int32_t             pkIndex = -1;   // index into `columns`, or -1 if none

    int columnIndex(const std::string& name) const {
        for (size_t c = 0; c < columns.size(); ++c)
            if (columns[c].name == name) return static_cast<int>(c);
        return -1;
    }
};

// A record is just an ordered list of values, one per column.
using Record = std::vector<Value>;

// Error type surfaced to the REPL for any user-facing failure (parse errors,
// missing tables, type mismatches, constraint violations, ...).
struct DBError : std::runtime_error {
    explicit DBError(const std::string& msg) : std::runtime_error(msg) {}
};

} // namespace mdb

#endif // MDB_COMMON_H
