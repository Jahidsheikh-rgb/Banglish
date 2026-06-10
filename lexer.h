#ifndef LEXER_H
#define LEXER_H

#include <string>
#include <vector>

enum TokenType {
    INT, FLOAT, STRING, PRINT, IF, ELSE, FOR, ID, NUM,
    PLUS, MINUS, MUL, DIV, ASSIGN, SEMICOLON,
    LPAREN, RPAREN, LBRACE, RBRACE, GREATER, LESS, 
    EQ, PLUSPLUS, MINUSMINUS, END
};

struct Token {
    TokenType type;
    std::string value;
};

std::vector<Token> tokenize(const std::string &source);

#endif