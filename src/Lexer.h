// Lexer.h - Tokeniser for the SQL-like query language.
#ifndef MDB_LEXER_H
#define MDB_LEXER_H

#include "Common.h"
#include <string>
#include <vector>

namespace mdb {

enum class Tok {
    Ident,      // table/column names and bare keywords (case-insensitive)
    Number,     // integer literal
    String,     // 'quoted text'
    Symbol,     // ( ) , ; * = < > ! and multi-char <= >= != <>
    End
};

struct Token {
    Tok         kind = Tok::End;
    std::string text;   // for Ident/String/Symbol the literal text (Ident upper-cased)
    int64_t     number = 0;
};

// Splits a query string into tokens. Throws DBError on malformed input.
class Lexer {
public:
    explicit Lexer(const std::string& src) : src_(src) {}
    std::vector<Token> tokenize();

private:
    const std::string& src_;
    size_t pos_ = 0;
};

} // namespace mdb

#endif // MDB_LEXER_H
