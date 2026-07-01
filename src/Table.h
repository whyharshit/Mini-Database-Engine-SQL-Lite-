// Table.h - Storage layer for one table.
//
// Owns the schema, the in-memory record slots, the on-disk binary file, and the
// B+ tree primary-key index. Slots are addressed by a stable row id (their index
// in the file); deletes tombstone a slot rather than shifting ids. The whole
// file is rewritten on flush(), which keeps the persistence path simple and
// crash-consistent enough for a mini engine.
#ifndef MDB_TABLE_H
#define MDB_TABLE_H

#include "Common.h"
#include "BPlusTree.h"
#include <string>
#include <vector>
#include <functional>

namespace mdb {

class Table {
public:
    struct Slot {
        bool   live;
        Record rec;
    };

    // Create a brand new table on disk. Throws if the pk column isn't INT.
    static Table create(const std::string& path, const std::string& name, const Schema& schema);
    // Open an existing table file, decoding records and rebuilding the index.
    static Table load(const std::string& path, const std::string& name);

    const std::string& name()   const { return name_; }
    const Schema&      schema() const { return schema_; }
    const std::string& path()   const { return path_; }

    // Insert a validated record. Enforces primary-key uniqueness via the index.
    // Returns the new row id.
    uint32_t insert(const Record& rec);

    // Replace the record at rowId, keeping the index consistent if the pk moved.
    void updateRow(uint32_t rowId, const Record& rec);

    // Tombstone a row and drop it from the index.
    void deleteRow(uint32_t rowId);

    // Fast path: find a row id by primary-key value. Returns false if absent or
    // if the table has no primary key.
    bool findByPk(int64_t key, uint32_t& rowId) const;

    bool hasPrimaryKey() const { return schema_.pkIndex >= 0; }

    // Visit every live row in row-id order. Callback: (rowId, record).
    void scan(const std::function<void(uint32_t, const Record&)>& fn) const;

    // Persist the current state to the binary file.
    void flush() const;

private:
    Table() = default;
    void rebuildIndex();
    int64_t pkOf(const Record& rec) const;

    std::string        name_;
    std::string        path_;
    Schema             schema_;
    std::vector<Slot>  slots_;
    BPlusTree          index_;   // pk -> rowId (only used when a pk exists)
};

} // namespace mdb

#endif // MDB_TABLE_H
