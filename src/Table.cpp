#include "Table.h"
#include "Serializer.h"
#include <fstream>
#include <cstring>

namespace mdb {

static const char    MAGIC[4] = {'M', 'D', 'B', 'T'};
static const uint32_t VERSION = 1;

// --- small binary write/read helpers over std::fstream ---
static void wU32(std::ostream& os, uint32_t v) {
    uint8_t b[4]; Serializer::putU32(b, v); os.write(reinterpret_cast<char*>(b), 4);
}
static void wI32(std::ostream& os, int32_t v) { wU32(os, static_cast<uint32_t>(v)); }
static uint32_t rU32(std::istream& is) {
    uint8_t b[4]; is.read(reinterpret_cast<char*>(b), 4); return Serializer::getU32(b);
}
static int32_t rI32(std::istream& is) { return static_cast<int32_t>(rU32(is)); }

int64_t Table::pkOf(const Record& rec) const {
    return rec[schema_.pkIndex].i;
}

Table Table::create(const std::string& path, const std::string& name, const Schema& schema) {
    if (schema.pkIndex >= 0 && schema.columns[schema.pkIndex].type != Type::INT)
        throw DBError("primary key column must be of type INT");
    Table t;
    t.name_ = name;
    t.path_ = path;
    t.schema_ = schema;
    t.flush();
    return t;
}

Table Table::load(const std::string& path, const std::string& name) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw DBError("cannot open table file: " + path);

    char magic[4];
    in.read(magic, 4);
    if (std::memcmp(magic, MAGIC, 4) != 0) throw DBError("bad table file (magic): " + path);
    uint32_t ver = rU32(in);
    if (ver != VERSION) throw DBError("unsupported table file version");

    Table t;
    t.name_ = name;
    t.path_ = path;
    t.schema_.pkIndex = rI32(in);
    uint32_t colCount = rU32(in);
    for (uint32_t c = 0; c < colCount; ++c) {
        Column col;
        uint32_t nameLen = rU32(in);
        col.name.resize(nameLen);
        in.read(&col.name[0], nameLen);
        uint8_t ty; in.read(reinterpret_cast<char*>(&ty), 1);
        col.type = static_cast<Type>(ty);
        col.size = rU32(in);
        t.schema_.columns.push_back(col);
    }

    uint32_t recordCount = rU32(in);
    uint32_t recSize = Serializer::recordSize(t.schema_);
    std::vector<uint8_t> buf(recSize);
    for (uint32_t r = 0; r < recordCount; ++r) {
        in.read(reinterpret_cast<char*>(buf.data()), recSize);
        if (!in) throw DBError("truncated table file: " + path);
        Slot slot;
        slot.live = Serializer::decode(t.schema_, buf.data(), slot.rec);
        t.slots_.push_back(std::move(slot));
    }
    t.rebuildIndex();
    return t;
}

void Table::flush() const {
    std::ofstream out(path_, std::ios::binary | std::ios::trunc);
    if (!out) throw DBError("cannot write table file: " + path_);

    out.write(MAGIC, 4);
    wU32(out, VERSION);
    wI32(out, schema_.pkIndex);
    wU32(out, static_cast<uint32_t>(schema_.columns.size()));
    for (const auto& col : schema_.columns) {
        wU32(out, static_cast<uint32_t>(col.name.size()));
        out.write(col.name.data(), col.name.size());
        uint8_t ty = static_cast<uint8_t>(col.type);
        out.write(reinterpret_cast<char*>(&ty), 1);
        wU32(out, col.size);
    }
    wU32(out, static_cast<uint32_t>(slots_.size()));

    std::vector<uint8_t> buf;
    for (const auto& slot : slots_) {
        Serializer::encode(schema_, slot.rec, slot.live, buf);
        out.write(reinterpret_cast<char*>(buf.data()), buf.size());
    }
}

void Table::rebuildIndex() {
    index_.clear();
    if (schema_.pkIndex < 0) return;
    for (uint32_t rid = 0; rid < slots_.size(); ++rid)
        if (slots_[rid].live)
            index_.insert(pkOf(slots_[rid].rec), rid);
}

uint32_t Table::insert(const Record& rec) {
    if (hasPrimaryKey()) {
        uint32_t existing;
        if (index_.find(pkOf(rec), existing))
            throw DBError("duplicate primary key: " + rec[schema_.pkIndex].toString());
    }
    uint32_t rowId = static_cast<uint32_t>(slots_.size());
    Slot slot; slot.live = true; slot.rec = rec;
    slots_.push_back(std::move(slot));
    if (hasPrimaryKey()) index_.insert(pkOf(rec), rowId);
    flush();
    return rowId;
}

void Table::updateRow(uint32_t rowId, const Record& rec) {
    Slot& slot = slots_[rowId];
    if (hasPrimaryKey()) {
        int64_t oldKey = pkOf(slot.rec);
        int64_t newKey = pkOf(rec);
        if (oldKey != newKey) {
            uint32_t existing;
            if (index_.find(newKey, existing))
                throw DBError("duplicate primary key: " + rec[schema_.pkIndex].toString());
            index_.erase(oldKey);
            index_.insert(newKey, rowId);
        }
    }
    slot.rec = rec;
    flush();
}

void Table::deleteRow(uint32_t rowId) {
    Slot& slot = slots_[rowId];
    if (!slot.live) return;
    if (hasPrimaryKey()) index_.erase(pkOf(slot.rec));
    slot.live = false;
    slot.rec.clear();
    flush();
}

bool Table::findByPk(int64_t key, uint32_t& rowId) const {
    if (!hasPrimaryKey()) return false;
    return index_.find(key, rowId);
}

void Table::scan(const std::function<void(uint32_t, const Record&)>& fn) const {
    for (uint32_t rid = 0; rid < slots_.size(); ++rid)
        if (slots_[rid].live) fn(rid, slots_[rid].rec);
}

} // namespace mdb
