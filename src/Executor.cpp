#include "Executor.h"

namespace mdb {

// Three-way compare of two values of the *same* logical type.
static int compareValues(const Value& a, const Value& b) {
    if (a.type != b.type) throw DBError("type mismatch in comparison");
    if (a.type == Type::INT)
        return (a.i < b.i) ? -1 : (a.i > b.i) ? 1 : 0;
    return a.s.compare(b.s) < 0 ? -1 : (a.s.compare(b.s) > 0 ? 1 : 0);
}

static bool applyOp(CompOp op, int cmp) {
    switch (op) {
        case CompOp::EQ: return cmp == 0;
        case CompOp::NE: return cmp != 0;
        case CompOp::LT: return cmp < 0;
        case CompOp::LE: return cmp <= 0;
        case CompOp::GT: return cmp > 0;
        case CompOp::GE: return cmp >= 0;
    }
    return false;
}

// Does a record satisfy every condition (AND semantics)?
static bool matches(const Schema& schema, const Record& rec,
                    const std::vector<Condition>& conds) {
    for (const auto& c : conds) {
        int col = schema.columnIndex(c.column);
        if (col < 0) throw DBError("no such column: " + c.column);
        if (!applyOp(c.op, compareValues(rec[col], c.value))) return false;
    }
    return true;
}

// Validate that a value is compatible with a column, coercing where sensible.
static Value coerce(const Column& col, const Value& v) {
    if (col.type == v.type) return v;
    throw DBError("value '" + v.toString() + "' is not compatible with column '" +
                  col.name + "' of type " + typeName(col.type));
}

Result Executor::execCreate(const CreateStmt& s) {
    Schema schema;
    schema.columns = s.columns;
    schema.pkIndex = s.pkIndex;
    db_.createTable(s.table, schema);
    Result r; r.message = "Table '" + s.table + "' created.";
    return r;
}

Result Executor::execInsert(const InsertStmt& s) {
    Table* t = db_.getTable(s.table);
    if (!t) throw DBError("no such table: " + s.table);
    const Schema& sc = t->schema();

    Record rec(sc.columns.size());
    if (s.columns.empty()) {
        // Positional: values must line up with the full column list.
        if (s.values.size() != sc.columns.size())
            throw DBError("column count mismatch: expected " +
                          std::to_string(sc.columns.size()) + ", got " +
                          std::to_string(s.values.size()));
        for (size_t c = 0; c < sc.columns.size(); ++c)
            rec[c] = coerce(sc.columns[c], s.values[c]);
    } else {
        // Named columns: fill provided ones, default the rest (0 / empty text).
        if (s.columns.size() != s.values.size())
            throw DBError("column/value count mismatch in INSERT");
        std::vector<bool> set(sc.columns.size(), false);
        for (size_t c = 0; c < sc.columns.size(); ++c)
            rec[c] = sc.columns[c].type == Type::INT ? Value::makeInt(0) : Value::makeText("");
        for (size_t k = 0; k < s.columns.size(); ++k) {
            int col = sc.columnIndex(s.columns[k]);
            if (col < 0) throw DBError("no such column: " + s.columns[k]);
            rec[col] = coerce(sc.columns[col], s.values[k]);
            set[col] = true;
        }
        if (sc.pkIndex >= 0 && !set[sc.pkIndex])
            throw DBError("primary key column '" + sc.columns[sc.pkIndex].name +
                          "' must be provided");
    }

    t->insert(rec);
    Result r; r.message = "1 row inserted.";
    return r;
}

// Decide which rows to visit. If there is a single equality predicate on the
// primary key, use the B+ tree for an O(log n) lookup; otherwise scan.
static void collectRows(Table* t, const std::vector<Condition>& where,
                        std::vector<std::pair<uint32_t, Record>>& outRows,
                        bool& usedIndex) {
    const Schema& sc = t->schema();
    usedIndex = false;

    if (t->hasPrimaryKey() && where.size() == 1 &&
        where[0].op == CompOp::EQ &&
        sc.columnIndex(where[0].column) == sc.pkIndex &&
        where[0].value.type == Type::INT) {
        uint32_t rowId;
        if (t->findByPk(where[0].value.i, rowId)) {
            // Re-read the row via a scan match to keep a single code path for the
            // record contents.
            t->scan([&](uint32_t rid, const Record& rec) {
                if (rid == rowId) outRows.emplace_back(rid, rec);
            });
        }
        usedIndex = true;
        return;
    }

    t->scan([&](uint32_t rid, const Record& rec) {
        if (matches(sc, rec, where)) outRows.emplace_back(rid, rec);
    });
}

Result Executor::execSelect(const SelectStmt& s) {
    Table* t = db_.getTable(s.table);
    if (!t) throw DBError("no such table: " + s.table);
    const Schema& sc = t->schema();

    // Resolve projection column indices (empty => all columns).
    std::vector<int> proj;
    if (s.columns.empty()) {
        for (size_t c = 0; c < sc.columns.size(); ++c) proj.push_back(static_cast<int>(c));
    } else {
        for (const auto& name : s.columns) {
            int col = sc.columnIndex(name);
            if (col < 0) throw DBError("no such column: " + name);
            proj.push_back(col);
        }
    }

    std::vector<std::pair<uint32_t, Record>> rows;
    Result r;
    collectRows(t, s.where, rows, r.usedIndex);

    r.isQuery = true;
    for (int c : proj) r.columns.push_back(sc.columns[c].name);
    for (const auto& pr : rows) {
        std::vector<std::string> row;
        for (int c : proj) row.push_back(pr.second[c].toString());
        r.rows.push_back(std::move(row));
    }
    return r;
}

Result Executor::execUpdate(const UpdateStmt& s) {
    Table* t = db_.getTable(s.table);
    if (!t) throw DBError("no such table: " + s.table);
    const Schema& sc = t->schema();

    std::vector<std::pair<uint32_t, Record>> rows;
    bool usedIndex;
    collectRows(t, s.where, rows, usedIndex);

    size_t n = 0;
    for (auto& pr : rows) {
        Record updated = pr.second;
        for (const auto& asg : s.assignments) {
            int col = sc.columnIndex(asg.first);
            if (col < 0) throw DBError("no such column: " + asg.first);
            updated[col] = coerce(sc.columns[col], asg.second);
        }
        t->updateRow(pr.first, updated);
        ++n;
    }
    Result r; r.message = std::to_string(n) + " row(s) updated.";
    if (usedIndex) r.usedIndex = true;
    return r;
}

Result Executor::execDelete(const DeleteStmt& s) {
    Table* t = db_.getTable(s.table);
    if (!t) throw DBError("no such table: " + s.table);

    std::vector<std::pair<uint32_t, Record>> rows;
    bool usedIndex;
    collectRows(t, s.where, rows, usedIndex);

    for (auto& pr : rows) t->deleteRow(pr.first);
    Result r; r.message = std::to_string(rows.size()) + " row(s) deleted.";
    if (usedIndex) r.usedIndex = true;
    return r;
}

Result Executor::execDrop(const DropStmt& s) {
    db_.dropTable(s.table);
    Result r; r.message = "Table '" + s.table + "' dropped.";
    return r;
}

Result Executor::execute(const Statement& stmt) {
    switch (stmt.kind) {
        case StmtKind::Create: return execCreate(stmt.create);
        case StmtKind::Insert: return execInsert(stmt.insert);
        case StmtKind::Select: return execSelect(stmt.select);
        case StmtKind::Update: return execUpdate(stmt.update);
        case StmtKind::Delete: return execDelete(stmt.del);
        case StmtKind::Drop:   return execDrop(stmt.drop);
    }
    throw DBError("unhandled statement");
}

} // namespace mdb
