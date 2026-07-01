#include "Lexer.h"
#include <cctype>

namespace mdb {

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> out;
    while (pos_ < src_.size()) {
        char c = src_[pos_];
        if (std::isspace(static_cast<unsigned char>(c))) { ++pos_; continue; }

        // SQL line comment: -- ... to end of line.
        if (c == '-' && pos_ + 1 < src_.size() && src_[pos_ + 1] == '-') {
            pos_ += 2;
            while (pos_ < src_.size() && src_[pos_] != '\n') ++pos_;
            continue;
        }

        // String literal: single-quoted, with '' as an escaped quote.
        if (c == '\'') {
            ++pos_;
            std::string s;
            bool closed = false;
            while (pos_ < src_.size()) {
                char d = src_[pos_++];
                if (d == '\'') {
                    if (pos_ < src_.size() && src_[pos_] == '\'') { s.push_back('\''); ++pos_; }
                    else { closed = true; break; }
                } else {
                    s.push_back(d);
                }
            }
            if (!closed) throw DBError("unterminated string literal");
            Token t; t.kind = Tok::String; t.text = s; out.push_back(t);
            continue;
        }

        // Number (optionally negative when it is a standalone literal).
        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c == '-' && pos_ + 1 < src_.size() &&
             std::isdigit(static_cast<unsigned char>(src_[pos_ + 1])))) {
            size_t start = pos_;
            if (c == '-') ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
            Token t; t.kind = Tok::Number;
            t.text = src_.substr(start, pos_ - start);
            t.number = std::stoll(t.text);
            out.push_back(t);
            continue;
        }

        // Identifier / keyword.
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            size_t start = pos_;
            while (pos_ < src_.size() &&
                   (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_'))
                ++pos_;
            Token t; t.kind = Tok::Ident;
            t.text = src_.substr(start, pos_ - start);
            for (char& ch : t.text) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            out.push_back(t);
            continue;
        }

        // Multi-character comparison operators.
        if (c == '<' || c == '>' || c == '!' || c == '=') {
            std::string sym(1, c);
            char n = (pos_ + 1 < src_.size()) ? src_[pos_ + 1] : '\0';
            if ((c == '<' && (n == '=' || n == '>')) ||
                (c == '>' && n == '=') ||
                (c == '!' && n == '=')) {
                sym.push_back(n);
                ++pos_;
            }
            ++pos_;
            Token t; t.kind = Tok::Symbol; t.text = sym; out.push_back(t);
            continue;
        }

        // Single-character punctuation.
        if (c == '(' || c == ')' || c == ',' || c == ';' || c == '*') {
            ++pos_;
            Token t; t.kind = Tok::Symbol; t.text = std::string(1, c); out.push_back(t);
            continue;
        }

        throw DBError(std::string("unexpected character '") + c + "'");
    }
    Token e; e.kind = Tok::End; out.push_back(e);
    return out;
}

} // namespace mdb
