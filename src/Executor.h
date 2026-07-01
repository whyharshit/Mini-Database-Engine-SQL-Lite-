// Executor.h - The query execution layer.
//
// Takes a parsed Statement plus a Database and carries it out, returning a
// Result the CLI can render. This layer owns query planning decisions such as
// "use the primary-key index for an equality lookup vs. fall back to a scan".
#ifndef MDB_EXECUTOR_H
#define MDB_EXECUTOR_H

#include "Database.h"
#include "Statement.h"

namespace mdb {

struct Result {
    bool                                  isQuery = false; // true for SELECT
    std::vector<std::string>              columns;         // header for queries
    std::vector<std::vector<std::string>> rows;            // query result rows
    std::string                           message;         // for writes/DDL
    bool                                  usedIndex = false; // planner note
};

class Executor {
public:
    explicit Executor(Database& db) : db_(db) {}
    Result execute(const Statement& stmt);

private:
    Database& db_;

    Result execCreate(const CreateStmt& s);
    Result execInsert(const InsertStmt& s);
    Result execSelect(const SelectStmt& s);
    Result execUpdate(const UpdateStmt& s);
    Result execDelete(const DeleteStmt& s);
    Result execDrop(const DropStmt& s);
};

} // namespace mdb

#endif // MDB_EXECUTOR_H
