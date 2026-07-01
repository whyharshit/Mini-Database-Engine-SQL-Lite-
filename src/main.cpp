// main.cpp - Interactive REPL for the Mini Database Engine.
//
// Reads SQL statements (terminated by ';') and dot-prefixed meta commands from
// stdin, executes them against a persistent on-disk database, and pretty-prints
// results. Works both interactively and when a script is piped in.
#include "Database.h"
#include "Executor.h"
#include "Lexer.h"
#include "Parser.h"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#if defined(_WIN32)
#  include <io.h>
#  define MDB_ISATTY _isatty(0)   // fd 0 == stdin
#else
#  include <unistd.h>
#  define MDB_ISATTY isatty(0)
#endif

using namespace mdb;

// Render a SELECT result as an aligned ASCII table.
static void printTable(const Result& r) {
    if (r.columns.empty()) { std::cout << "(no columns)\n"; return; }
    std::vector<size_t> width(r.columns.size());
    for (size_t c = 0; c < r.columns.size(); ++c) width[c] = r.columns[c].size();
    for (const auto& row : r.rows)
        for (size_t c = 0; c < row.size(); ++c)
            width[c] = std::max(width[c], row[c].size());

    auto sep = [&]() {
        std::cout << "+";
        for (size_t c = 0; c < width.size(); ++c) {
            std::cout << std::string(width[c] + 2, '-') << "+";
        }
        std::cout << "\n";
    };
    auto printRow = [&](const std::vector<std::string>& cells) {
        std::cout << "|";
        for (size_t c = 0; c < cells.size(); ++c) {
            std::cout << " " << cells[c]
                      << std::string(width[c] - cells[c].size(), ' ') << " |";
        }
        std::cout << "\n";
    };

    sep();
    printRow(r.columns);
    sep();
    for (const auto& row : r.rows) printRow(row);
    sep();
    std::cout << r.rows.size() << " row(s)"
              << (r.usedIndex ? "  [index lookup]" : "  [table scan]") << "\n";
}

static void printSchema(Table* t) {
    const Schema& sc = t->schema();
    std::cout << "TABLE " << t->name() << " (\n";
    for (size_t c = 0; c < sc.columns.size(); ++c) {
        const Column& col = sc.columns[c];
        std::cout << "  " << col.name << " " << typeName(col.type);
        if (col.type == Type::TEXT) std::cout << "(" << col.size << ")";
        if (static_cast<int>(c) == sc.pkIndex) std::cout << " PRIMARY KEY";
        std::cout << (c + 1 < sc.columns.size() ? "," : "") << "\n";
    }
    std::cout << ")\n";
}

// Returns false to signal exit.
static bool handleMeta(const std::string& line, Database& db) {
    std::istringstream iss(line);
    std::string cmd; iss >> cmd;
    if (cmd == ".exit" || cmd == ".quit") return false;
    if (cmd == ".help") {
        std::cout <<
            "Meta commands:\n"
            "  .tables            list tables\n"
            "  .schema [table]    show schema of a table (or all)\n"
            "  .help              this help\n"
            "  .exit              quit\n\n"
            "SQL: CREATE TABLE, INSERT, SELECT, UPDATE, DELETE, DROP TABLE\n";
    } else if (cmd == ".tables") {
        auto names = db.tableNames();
        if (names.empty()) std::cout << "(no tables)\n";
        for (const auto& n : names) std::cout << n << "\n";
    } else if (cmd == ".schema") {
        std::string name; iss >> name;
        if (!name.empty()) {
            for (char& ch : name) ch = static_cast<char>(toupper((unsigned char)ch));
            Table* t = db.getTable(name);
            if (!t) std::cout << "no such table: " << name << "\n";
            else printSchema(t);
        } else {
            for (const auto& n : db.tableNames()) printSchema(db.getTable(n));
        }
    } else {
        std::cout << "unknown meta command: " << cmd << " (try .help)\n";
    }
    return true;
}

static void runStatement(const std::string& sql, Executor& exec) {
    try {
        Lexer lex(sql);
        Parser parser(lex.tokenize());
        Statement stmt = parser.parse();
        Result r = exec.execute(stmt);
        if (r.isQuery) printTable(r);
        else std::cout << r.message << "\n";
    } catch (const std::exception& e) {
        std::cout << "Error: " << e.what() << "\n";
    }
}

int main(int argc, char** argv) {
    std::string dataDir = (argc > 1) ? argv[1] : "data";
    Database db(dataDir);
    Executor exec(db);

    const bool interactive = MDB_ISATTY != 0;
    std::cout << "Mini Database Engine (SQL-Lite).  Data dir: " << dataDir << "\n"
              << "Type .help for commands, .exit to quit.\n";

    std::string buffer;
    std::string line;
    while (true) {
        if (interactive) std::cout << (buffer.empty() ? "mdb> " : "  ..> ") << std::flush;
        if (!std::getline(std::cin, line)) break;

        // Meta commands are single-line and only valid at a statement boundary.
        if (buffer.empty()) {
            size_t f = line.find_first_not_of(" \t");
            if (f != std::string::npos && line[f] == '.') {
                if (!handleMeta(line, db)) break;
                continue;
            }
        }

        buffer += line;
        buffer += '\n'; // keep newlines so -- line comments terminate correctly
        // Execute every complete (semicolon-terminated) statement in the buffer.
        size_t semi;
        while ((semi = buffer.find(';')) != std::string::npos) {
            std::string sql = buffer.substr(0, semi + 1);
            buffer.erase(0, semi + 1);
            // Skip whitespace-only fragments.
            if (sql.find_first_not_of(" \t\r\n;") != std::string::npos)
                runStatement(sql, exec);
        }
        // Drop any whitespace-only remainder so the next line is seen as a
        // fresh statement boundary (needed for meta commands after a ';').
        if (buffer.find_first_not_of(" \t\r\n") == std::string::npos)
            buffer.clear();
    }
    std::cout << "Bye.\n";
    return 0;
}
