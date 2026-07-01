# Mini Database Engine (SQL-Lite)

A lightweight relational database engine written from scratch in C++14. It
supports SQL-like CRUD operations over persistent, binary-serialised records,
with a B+ tree primary-key index for low-latency lookups — no external
dependencies, just the standard library.

```
mdb> SELECT id, name, city FROM users WHERE id = 3;
+----+---------+--------+
| ID | NAME    | CITY   |
+----+---------+--------+
| 3  | Charlie | Berlin |
+----+---------+--------+
1 row(s)  [index lookup]
```

## Features

- **SQL front-end** — `CREATE TABLE`, `INSERT`, `SELECT`, `UPDATE`, `DELETE`,
  `DROP TABLE`, with `WHERE` clauses (`=  !=  <  <=  >  >=`, combined with `AND`),
  positional or named inserts, and `PRIMARY KEY` constraints.
- **Persistent binary storage** — each table is a self-describing binary file of
  fixed-width record slots; data survives across restarts.
- **Record serialisation** — a dedicated codec packs/unpacks values to a compact
  little-endian byte layout.
- **B+ tree index** — primary-key equality lookups run in O(log n) via the index
  instead of an O(n) table scan; the planner reports which path it used.
- **Interactive REPL** — plus meta commands (`.tables`, `.schema`, `.help`,
  `.exit`) and script piping.

## Build

Requires a C++14 compiler (tested with MinGW `g++` 6.3.0 on Windows).

```sh
make            # produces ./mdb (mdb.exe on Windows)
make demo       # build and run demo.sql
```

On Windows without `make`:

```powershell
.\build.ps1          # build mdb.exe
.\build.ps1 -Demo    # build and run demo.sql
.\build.ps1 -Run     # build and start the REPL
```

Or directly: `g++ -std=c++14 -O2 -Wall src/*.cpp -o mdb.exe`

## Usage

```sh
./mdb.exe mydata        # opens/creates the data directory "mydata"
```

```sql
CREATE TABLE users (id INT PRIMARY KEY, name TEXT(32), age INT);
INSERT INTO users VALUES (1, 'Alice', 30);
INSERT INTO users (id, name) VALUES (2, 'Bob');
SELECT * FROM users WHERE age > 20 AND name = 'Alice';
UPDATE users SET age = 31 WHERE id = 1;
DELETE FROM users WHERE id = 2;
```

Data types: `INT` (64-bit signed) and `TEXT(n)` / `VARCHAR(n)` (default capacity
64). A primary key must be an `INT` column.

## Architecture

The engine is split into cleanly separated, individually testable layers:

| Layer            | Files                       | Responsibility                                   |
|------------------|-----------------------------|--------------------------------------------------|
| Common model     | `Common.h`                  | `Value`, `Type`, `Column`, `Schema`              |
| Query parsing    | `Lexer.*`, `Parser.*`, `Statement.h` | SQL text → tokens → statement AST       |
| Serialisation    | `Serializer.h`              | record ⇄ fixed-width binary bytes                |
| Indexing         | `BPlusTree.h`               | pk → row id, O(log n) lookup & ordered scan      |
| Storage          | `Table.*`                   | binary file, record slots, index maintenance     |
| Catalog          | `Database.*`                | data directory, table catalog, file management   |
| Execution        | `Executor.*`                | query planning & statement execution             |
| CLI              | `main.cpp`                  | REPL, result rendering, meta commands            |

```
SQL text ─▶ Lexer ─▶ Parser ─▶ Statement ─▶ Executor ─▶ Table ─▶ Serializer ─▶ .tbl file
                                                │
                                                └─▶ BPlusTree (pk index)
```

## On-disk format

Each table lives in `<datadir>/<name>.tbl`:

```
Header:  magic "MDBT" | version | pkIndex | columnCount
         per column: nameLen | name | type | textCapacity
         recordCount
Records: recordCount fixed-size slots, each:
         [tombstone:1][field0][field1]...
         INT  -> 8 bytes little-endian
         TEXT -> 4-byte length + capacity-sized buffer
```

Because slots are fixed-width, a row id is simply its slot index, giving direct
`offset = dataStart + rowId * recordSize` addressing. Deletes tombstone a slot
(keeping row ids stable); the file is rewritten atomically on each mutation. A
plain-text `catalog.mdb` lists the tables in the directory.

## Design notes & trade-offs

- **Index persistence.** The B+ tree is derived state: it is rebuilt from the
  persistent record file when a table is opened. This guarantees the index can
  never drift out of sync with the data.
- **Lazy deletion in the B+ tree.** Deletes remove a key from its leaf without
  merging nodes. Stale internal separators remain valid *routing guides*, so
  lookups stay correct while keeping the delete path simple.
- **Whole-file flush.** Each mutating statement rewrites the table file. This
  trades write throughput for simplicity and crash-consistency — appropriate for
  a teaching-scale engine and easily upgraded to a page-cache/WAL design later.

## Extending

The layered design makes common extensions localised: add a type in
`Common.h`/`Serializer.h`; add SQL syntax in `Lexer`/`Parser`; add secondary
indexes by giving `Table` more `BPlusTree` instances; add `OR`/joins in the
`Executor`.
