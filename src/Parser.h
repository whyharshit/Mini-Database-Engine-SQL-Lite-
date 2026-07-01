// Parser.h - Recursive-descent parser turning a token stream into a Statement.
#ifndef MDB_PARSER_H
#define MDB_PARSER_H

#include "Lexer.h"
#include "Statement.h"

namespace mdb {

class Parser {
public:
    explicit Parser(std::vector<Token> tokens) : toks_(std::move(tokens)) {}

    // Parse exactly one statement. Throws DBError on any syntax error.
    Statement parse();

private:
    std::vector<Token> toks_;
    size_t             pos_ = 0;

    const Token& peek() const { return toks_[pos_]; }
    const Token& next()       { return toks_[pos_++]; }
    bool isKeyword(const char* kw) const;
    bool acceptKeyword(const char* kw);
    void expectKeyword(const char* kw);
    bool acceptSymbol(const char* sym);
    void expectSymbol(const char* sym);
    std::string expectIdent();
    Value       parseLiteral();
    Type        parseType(uint32_t& size);
    std::vector<Condition> parseWhere();

    CreateStmt parseCreate();
    InsertStmt parseInsert();
    SelectStmt parseSelect();
    UpdateStmt parseUpdate();
    DeleteStmt parseDelete();
    DropStmt   parseDrop();
};

} // namespace mdb

#endif // MDB_PARSER_H
