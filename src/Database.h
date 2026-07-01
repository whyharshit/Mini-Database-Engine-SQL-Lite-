// Database.h - The catalog: owns every Table and the on-disk data directory.
//
// A plain-text catalog file lists the table names; each table lives in its own
// "<name>.tbl" binary file inside the data directory. On open the catalog is
// read and every table is loaded (which rebuilds its index).
#ifndef MDB_DATABASE_H
#define MDB_DATABASE_H

#include "Table.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace mdb {

class Database {
public:
    // Opens (creating if needed) the data directory and loads all tables.
    explicit Database(const std::string& dataDir);

    Table& createTable(const std::string& name, const Schema& schema);
    void   dropTable(const std::string& name);

    // Returns nullptr if no such table.
    Table* getTable(const std::string& name);

    std::vector<std::string> tableNames() const;

private:
    std::string tablePath(const std::string& name) const;
    std::string catalogPath() const;
    void        loadCatalog();
    void        saveCatalog() const;

    std::string dataDir_;
    std::map<std::string, std::unique_ptr<Table>> tables_;
};

} // namespace mdb

#endif // MDB_DATABASE_H
