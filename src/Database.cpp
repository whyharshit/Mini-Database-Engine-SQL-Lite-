#include "Database.h"
#include <fstream>
#include <cstdio>
#include <sys/stat.h>
#if defined(_WIN32)
#  include <direct.h>
#  define MDB_MKDIR(p) _mkdir(p)
#else
#  include <sys/types.h>
#  define MDB_MKDIR(p) mkdir(p, 0755)
#endif

namespace mdb {

static bool dirExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && (st.st_mode & S_IFDIR);
}

Database::Database(const std::string& dataDir) : dataDir_(dataDir) {
    if (!dirExists(dataDir_)) MDB_MKDIR(dataDir_.c_str());
    loadCatalog();
}

std::string Database::tablePath(const std::string& name) const {
    return dataDir_ + "/" + name + ".tbl";
}

std::string Database::catalogPath() const {
    return dataDir_ + "/catalog.mdb";
}

void Database::loadCatalog() {
    std::ifstream in(catalogPath());
    if (!in) return; // fresh database
    std::string name;
    while (std::getline(in, name)) {
        if (name.empty()) continue;
        tables_[name] = std::unique_ptr<Table>(
            new Table(Table::load(tablePath(name), name)));
    }
}

void Database::saveCatalog() const {
    std::ofstream out(catalogPath(), std::ios::trunc);
    for (const auto& kv : tables_) out << kv.first << "\n";
}

Table& Database::createTable(const std::string& name, const Schema& schema) {
    if (tables_.count(name)) throw DBError("table already exists: " + name);
    tables_[name] = std::unique_ptr<Table>(
        new Table(Table::create(tablePath(name), name, schema)));
    saveCatalog();
    return *tables_[name];
}

void Database::dropTable(const std::string& name) {
    auto it = tables_.find(name);
    if (it == tables_.end()) throw DBError("no such table: " + name);
    std::string path = it->second->path();
    tables_.erase(it);
    std::remove(path.c_str());
    saveCatalog();
}

Table* Database::getTable(const std::string& name) {
    auto it = tables_.find(name);
    return it == tables_.end() ? nullptr : it->second.get();
}

std::vector<std::string> Database::tableNames() const {
    std::vector<std::string> names;
    for (const auto& kv : tables_) names.push_back(kv.first);
    return names;
}

} // namespace mdb
