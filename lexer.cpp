#include "lexer.h"
#include <cctype>

std::vector<Token> tokenize(const std::string &source) {
    std::vector<Token> tokens;
    size_t i = 0;

    while (i < source.size()) {
        if (isspace(source[i])) { i++; continue; }

        // String literal
        if (source[i] == '"') {
            i++;
            std::string strVal;
            while (i < source.size() && source[i] != '"') strVal += source[i++];
            if (i < source.size() && source[i] == '"') i++;
            tokens.push_back({STRING, strVal});
            continue;
        }

        // Identifier / keyword
        if (isalpha(source[i])) {
            std::string id;
            while (i < source.size() && (isalnum(source[i]) || source[i]=='_'))
                id += source[i++];
            if (id == "int") tokens.push_back({INT, id});
            else if (id == "float") tokens.push_back({FLOAT, id});
            else if (id == "print") tokens.push_back({PRINT, id});
            else if (id == "if") tokens.push_back({IF, id});
            else if (id == "else") tokens.push_back({ELSE, id});
            else if (id == "for") tokens.push_back({FOR, id});
            else tokens.push_back({ID, id});
            continue;
        }

        // Number
        if (isdigit(source[i])) {
            std::string num;
            bool dot = false;
            while (i < source.size() && (isdigit(source[i]) || source[i]=='.')) {
                if (source[i] == '.') {
                    if (dot) break;
                    dot = true;
                }
                num += source[i++];
            }
            tokens.push_back({NUM, num});
            continue;
        }

        // Operators / punctuation (Updated with multi-character lookahead)
        switch (source[i]) {
            case '+': 
                if (i + 1 < source.size() && source[i+1] == '+') {
                    tokens.push_back({PLUSPLUS, "++"});
                    i++; 
                } else {
                    tokens.push_back({PLUS, "+"}); 
                }
                break;
            case '-': 
                if (i + 1 < source.size() && source[i+1] == '--') {
                    tokens.push_back({MINUSMINUS, "--"});
                    i++; 
                } else {
                    tokens.push_back({MINUS, "-"}); 
                }
                break;
            case '*': tokens.push_back({MUL, "*"}); break;
            case '/': tokens.push_back({DIV, "/"}); break;
            case '=': 
                if (i + 1 < source.size() && source[i+1] == '=') {
                    tokens.push_back({EQ, "=="});
                    i++; 
                } else {
                    tokens.push_back({ASSIGN, "="}); 
                }
                break;
            case ';': tokens.push_back({SEMICOLON, ";"}); break;
            case '(': tokens.push_back({LPAREN, "("}); break;
            case ')': tokens.push_back({RPAREN, ")"}); break;
            case '{': tokens.push_back({LBRACE, "{"}); break;
            case '}': tokens.push_back({RBRACE, "}"}); break;
            case '>': tokens.push_back({GREATER, ">"}); break;
            case '<': tokens.push_back({LESS, "<"}); break;
            default: i++; continue; // Ignore unrecognized symbols gracefully
        }
        i++;
    }

    tokens.push_back({END, ""});
    return tokens;
}