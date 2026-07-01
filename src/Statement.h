// Statement.h - The parsed AST produced by the Parser and consumed by the
// Executor. One struct per SQL statement kind, wrapped in a tagged Statement.
#ifndef MDB_STATEMENT_H
#define MDB_STATEMENT_H

#include "Common.h"
#include <string>
#include <vector>

namespace mdb {

// Comparison operators allowed in a WHERE clause.
enum class CompOp { EQ, NE, LT, LE, GT, GE };

// A single "column OP value" predicate. WHERE clauses are a conjunction (AND)
// of these.
struct Condition {
    std::string column;
    CompOp      op = CompOp::EQ;
    Value       value;
};

enum class StmtKind { Create, Insert, Select, Update, Delete, Drop };

struct CreateStmt {
    std::string        table;
    std::vector<Column> columns;
    int32_t            pkIndex = -1;
};

struct InsertStmt {
    std::string              table;
    std::vector<std::string> columns; // empty => positional, all columns in order
    std::vector<Value>       values;
};

struct SelectStmt {
    std::string              table;
    std::vector<std::string> columns; // empty => SELECT *
    std::vector<Condition>   where;
};

struct UpdateStmt {
    std::string                                    table;
    std::vector<std::pair<std::string, Value>>     assignments;
    std::vector<Condition>                         where;
};

struct DeleteStmt {
    std::string            table;
    std::vector<Condition> where;
};

struct DropStmt {
    std::string table;
};

// Tagged union of all statement kinds. Only the field matching `kind` is valid.
struct Statement {
    StmtKind    kind;
    CreateStmt  create;
    InsertStmt  insert;
    SelectStmt  select;
    UpdateStmt  update;
    DeleteStmt  del;
    DropStmt    drop;
};

} // namespace mdb

#endif // MDB_STATEMENT_H
