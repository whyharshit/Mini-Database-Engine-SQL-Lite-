#include "Parser.h"

namespace mdb {

bool Parser::isKeyword(const char* kw) const {
    return peek().kind == Tok::Ident && peek().text == kw;
}

bool Parser::acceptKeyword(const char* kw) {
    if (isKeyword(kw)) { ++pos_; return true; }
    return false;
}

void Parser::expectKeyword(const char* kw) {
    if (!acceptKeyword(kw)) throw DBError(std::string("expected keyword ") + kw +
                                          " but found '" + peek().text + "'");
}

bool Parser::acceptSymbol(const char* sym) {
    if (peek().kind == Tok::Symbol && peek().text == sym) { ++pos_; return true; }
    return false;
}

void Parser::expectSymbol(const char* sym) {
    if (!acceptSymbol(sym)) throw DBError(std::string("expected '") + sym +
                                          "' but found '" + peek().text + "'");
}

std::string Parser::expectIdent() {
    if (peek().kind != Tok::Ident)
        throw DBError("expected identifier but found '" + peek().text + "'");
    return next().text;
}

Value Parser::parseLiteral() {
    const Token& t = peek();
    if (t.kind == Tok::Number) { ++pos_; return Value::makeInt(t.number); }
    if (t.kind == Tok::String) { ++pos_; return Value::makeText(t.text); }
    throw DBError("expected a literal value but found '" + t.text + "'");
}

Type Parser::parseType(uint32_t& size) {
    std::string t = expectIdent();
    if (t == "INT" || t == "INTEGER") { size = 0; return Type::INT; }
    if (t == "TEXT" || t == "VARCHAR" || t == "CHAR") {
        size = 64; // default capacity
        if (acceptSymbol("(")) {
            if (peek().kind != Tok::Number) throw DBError("expected size in TEXT(n)");
            size = static_cast<uint32_t>(next().number);
            expectSymbol(")");
        }
        return Type::TEXT;
    }
    throw DBError("unknown column type '" + t + "'");
}

std::vector<Condition> Parser::parseWhere() {
    std::vector<Condition> conds;
    if (!acceptKeyword("WHERE")) return conds;
    while (true) {
        Condition c;
        c.column = expectIdent();
        const Token& op = peek();
        if (op.kind != Tok::Symbol) throw DBError("expected comparison operator");
        if      (op.text == "=")            c.op = CompOp::EQ;
        else if (op.text == "!=" || op.text == "<>") c.op = CompOp::NE;
        else if (op.text == "<")            c.op = CompOp::LT;
        else if (op.text == "<=")           c.op = CompOp::LE;
        else if (op.text == ">")            c.op = CompOp::GT;
        else if (op.text == ">=")           c.op = CompOp::GE;
        else throw DBError("invalid comparison operator '" + op.text + "'");
        ++pos_;
        c.value = parseLiteral();
        conds.push_back(c);
        if (!acceptKeyword("AND")) break;
    }
    return conds;
}

CreateStmt Parser::parseCreate() {
    expectKeyword("TABLE");
    CreateStmt s;
    s.table = expectIdent();
    expectSymbol("(");
    do {
        Column col;
        col.name = expectIdent();
        col.type = parseType(col.size);
        // Optional column constraints: PRIMARY KEY.
        if (acceptKeyword("PRIMARY")) {
            expectKeyword("KEY");
            if (s.pkIndex >= 0) throw DBError("multiple primary keys defined");
            s.pkIndex = static_cast<int32_t>(s.columns.size());
        }
        s.columns.push_back(col);
    } while (acceptSymbol(","));
    expectSymbol(")");
    if (s.columns.empty()) throw DBError("table must have at least one column");
    return s;
}

InsertStmt Parser::parseInsert() {
    expectKeyword("INTO");
    InsertStmt s;
    s.table = expectIdent();
    // Optional explicit column list.
    if (acceptSymbol("(")) {
        do { s.columns.push_back(expectIdent()); } while (acceptSymbol(","));
        expectSymbol(")");
    }
    expectKeyword("VALUES");
    expectSymbol("(");
    do { s.values.push_back(parseLiteral()); } while (acceptSymbol(","));
    expectSymbol(")");
    return s;
}

SelectStmt Parser::parseSelect() {
    SelectStmt s;
    if (!acceptSymbol("*")) {
        do { s.columns.push_back(expectIdent()); } while (acceptSymbol(","));
    }
    expectKeyword("FROM");
    s.table = expectIdent();
    s.where = parseWhere();
    return s;
}

UpdateStmt Parser::parseUpdate() {
    UpdateStmt s;
    s.table = expectIdent();
    expectKeyword("SET");
    do {
        std::string col = expectIdent();
        expectSymbol("=");
        Value v = parseLiteral();
        s.assignments.emplace_back(col, v);
    } while (acceptSymbol(","));
    s.where = parseWhere();
    return s;
}

DeleteStmt Parser::parseDelete() {
    expectKeyword("FROM");
    DeleteStmt s;
    s.table = expectIdent();
    s.where = parseWhere();
    return s;
}

DropStmt Parser::parseDrop() {
    expectKeyword("TABLE");
    DropStmt s;
    s.table = expectIdent();
    return s;
}

Statement Parser::parse() {
    Statement stmt;
    if (acceptKeyword("CREATE"))      { stmt.kind = StmtKind::Create; stmt.create = parseCreate(); }
    else if (acceptKeyword("INSERT")) { stmt.kind = StmtKind::Insert; stmt.insert = parseInsert(); }
    else if (acceptKeyword("SELECT")) { stmt.kind = StmtKind::Select; stmt.select = parseSelect(); }
    else if (acceptKeyword("UPDATE")) { stmt.kind = StmtKind::Update; stmt.update = parseUpdate(); }
    else if (acceptKeyword("DELETE")) { stmt.kind = StmtKind::Delete; stmt.del    = parseDelete(); }
    else if (acceptKeyword("DROP"))   { stmt.kind = StmtKind::Drop;   stmt.drop   = parseDrop(); }
    else throw DBError("unrecognised statement '" + peek().text + "'");

    acceptSymbol(";");
    if (peek().kind != Tok::End) throw DBError("unexpected trailing input '" + peek().text + "'");
    return stmt;
}

} // namespace mdb
