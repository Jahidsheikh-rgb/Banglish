/**
 * lexer.cpp — Hand-written maximal-munch lexer
 *
 * Converts a raw source string into a flat vector<Token>.
 * Rules:
 *   - Always include lexer.h first; never use naked "using namespace std"
 *     at file scope in a header — only in .cpp files.
 *   - Maximal munch: always consume the longest matching token.
 *     e.g. "+=" beats "+", "<<" beats "<".
 *   - Line numbers are tracked so every Token carries a 1-based line.
 *   - Unterminated strings and unknown characters are diagnosed but the
 *     lexer keeps going so the parser can report further errors.
 */

#include "lexer.h"

#include <cctype>
#include <iostream>
#include <string>
#include <vector>

/* =========================================================================
   INTERNAL HELPERS
   ========================================================================= */

namespace {

/** True if c can start an identifier  (letter or underscore). */
inline bool isIdStart(char c) { return std::isalpha((unsigned char)c) || c == '_'; }

/** True if c can continue an identifier (letter, digit, or underscore). */
inline bool isIdPart(char c)  { return std::isalnum((unsigned char)c) || c == '_'; }

/** Resolve an identifier string to its keyword TokenType, or ID. */
TokenType keywordOrId(const std::string& word)
{
    if (word == "int")    return INT;
    if (word == "float")  return FLOAT;
    if (word == "string") return STRING_KW;
    if (word == "if")     return IF;
    if (word == "else")   return ELSE;
    if (word == "while")  return WHILE;
    if (word == "for")    return FOR;
    if (word == "return") return RETURN;
    if (word == "func")   return FUNC;
    if (word == "print")  return PRINT;
    if (word == "input")  return INPUT;
    return ID;
}

} // namespace

/* =========================================================================
   TOKENIZE
   ========================================================================= */

std::vector<Token> tokenize(const std::string& source)
{
    std::vector<Token> tokens;
    const std::size_t  n = source.size();
    std::size_t        i = 0;
    int                line = 1;        // 1-based line counter

    // Reserve a reasonable amount to avoid repeated reallocations
    tokens.reserve(256);

    while (i < n) {

        /* ------------------------------------------------------------------
           WHITESPACE  (track newlines for line numbers)
           ------------------------------------------------------------------ */
        if (std::isspace((unsigned char)source[i])) {
            if (source[i] == '\n') ++line;
            ++i;
            continue;
        }

        /* ------------------------------------------------------------------
           SINGLE-LINE COMMENT  //
           ------------------------------------------------------------------ */
        if (source[i] == '/' && i + 1 < n && source[i + 1] == '/') {
            i += 2;
            while (i < n && source[i] != '\n') ++i;
            // newline itself will be consumed on the next whitespace pass
            continue;
        }

        /* ------------------------------------------------------------------
           MULTI-LINE COMMENT   opening: slash-star   closing: star-slash
           ------------------------------------------------------------------ */
        if (source[i] == '/' && i + 1 < n && source[i + 1] == '*') {
            i += 2;
            while (i + 1 < n) {
                if (source[i] == '\n') ++line;
                if (source[i] == '*' && source[i + 1] == '/') { i += 2; break; }
                ++i;
            }
            if (i >= n) {
                std::cerr << "[Line " << line
                          << "] Lexer error: unterminated block comment\n";
            }
            continue;
        }

        /* ------------------------------------------------------------------
           STRING LITERAL  "..."
           ------------------------------------------------------------------ */
        if (source[i] == '"') {
            int startLine = line;
            ++i; // consume opening quote
            std::string s;

            while (i < n && source[i] != '"') {
                if (source[i] == '\n') {
                    // Multiline strings: track lines but keep going
                    ++line;
                    s += source[i++];
                    continue;
                }
                if (source[i] == '\\') {
                    ++i;
                    if (i >= n) break;
                    switch (source[i]) {
                        case 'n':  s += '\n'; break;
                        case 't':  s += '\t'; break;
                        case 'r':  s += '\r'; break;
                        case '"':  s += '"';  break;
                        case '\\': s += '\\'; break;
                        case '0':  s += '\0'; break;
                        default:
                            // Unknown escape: emit as-is (lenient)
                            s += '\\';
                            s += source[i];
                            break;
                    }
                    ++i;
                    continue;
                }
                s += source[i++];
            }

            if (i >= n) {
                std::cerr << "[Line " << startLine
                          << "] Lexer error: unterminated string literal\n";
            } else {
                ++i; // consume closing quote
            }

            tokens.push_back(Token(STRING, s, startLine));
            continue;
        }

        /* ------------------------------------------------------------------
           IDENTIFIERS & KEYWORDS
           ------------------------------------------------------------------ */
        if (isIdStart(source[i])) {
            int startLine = line;
            std::string id;
            while (i < n && isIdPart(source[i]))
                id += source[i++];

            tokens.push_back(Token(keywordOrId(id), id, startLine));
            continue;
        }

        /* ------------------------------------------------------------------
           NUMERIC LITERALS  (integer and float; hex 0x… prefix)
           ------------------------------------------------------------------ */
        if (std::isdigit((unsigned char)source[i])) {
            int startLine = line;
            std::string num;
            bool hasDot = false;

            // Hexadecimal  0x…
            if (source[i] == '0' && i + 1 < n &&
                (source[i + 1] == 'x' || source[i + 1] == 'X'))
            {
                num += source[i++]; // '0'
                num += source[i++]; // 'x'
                while (i < n && std::isxdigit((unsigned char)source[i]))
                    num += source[i++];
            }
            else {
                while (i < n &&
                       (std::isdigit((unsigned char)source[i]) || source[i] == '.'))
                {
                    if (source[i] == '.') {
                        if (hasDot) break; // second dot → stop
                        hasDot = true;
                    }
                    num += source[i++];
                }
                // Optional exponent: e/E [+/-] digits
                if (i < n && (source[i] == 'e' || source[i] == 'E')) {
                    num += source[i++];
                    if (i < n && (source[i] == '+' || source[i] == '-'))
                        num += source[i++];
                    while (i < n && std::isdigit((unsigned char)source[i]))
                        num += source[i++];
                }
            }

            tokens.push_back(Token(NUM, num, startLine));
            continue;
        }

        /* ------------------------------------------------------------------
           OPERATORS & PUNCTUATION  (maximal munch via nested look-ahead)
           ------------------------------------------------------------------ */
        int startLine = line;
        char c = source[i];

        switch (c) {

            /* ---- + ++ += ----------------------------------------------- */
            case '+':
                if (i + 1 < n && source[i + 1] == '+') {
                    tokens.push_back(Token(PLUSPLUS,     "++", startLine)); ++i;
                } else if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(PLUS_ASSIGN,  "+=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(PLUS,         "+",  startLine));
                }
                break;

            /* ---- - -- -= ----------------------------------------------- */
            case '-':
                if (i + 1 < n && source[i + 1] == '-') {
                    tokens.push_back(Token(MINUSMINUS,   "--", startLine)); ++i;
                } else if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(MINUS_ASSIGN, "-=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(MINUS,        "-",  startLine));
                }
                break;

            /* ---- * *= -------------------------------------------------- */
            case '*':
                if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(MUL_ASSIGN,   "*=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(MUL,          "*",  startLine));
                }
                break;

            /* ---- / /= (comments already handled above) ----------------- */
            case '/':
                if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(DIV_ASSIGN,   "/=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(DIV,          "/",  startLine));
                }
                break;

            /* ---- % %= -------------------------------------------------- */
            case '%':
                if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(MOD_ASSIGN,   "%=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(MOD,          "%",  startLine));
                }
                break;

            /* ---- = == -------------------------------------------------- */
            case '=':
                if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(EQ,    "==", startLine)); ++i;
                } else {
                    tokens.push_back(Token(ASSIGN, "=", startLine));
                }
                break;

            /* ---- ! != -------------------------------------------------- */
            case '!':
                if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(NEQ, "!=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(NOT, "!",  startLine));
                }
                break;

            /* ---- < <= << ----------------------------------------------- */
            case '<':
                if (i + 1 < n && source[i + 1] == '<') {
                    tokens.push_back(Token(SHL,  "<<", startLine)); ++i;
                } else if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(LE,   "<=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(LESS, "<",  startLine));
                }
                break;

            /* ---- > >= >> ----------------------------------------------- */
            case '>':
                if (i + 1 < n && source[i + 1] == '>') {
                    tokens.push_back(Token(SHR,     ">>", startLine)); ++i;
                } else if (i + 1 < n && source[i + 1] == '=') {
                    tokens.push_back(Token(GE,      ">=", startLine)); ++i;
                } else {
                    tokens.push_back(Token(GREATER, ">",  startLine));
                }
                break;

            /* ---- & && -------------------------------------------------- */
            case '&':
                if (i + 1 < n && source[i + 1] == '&') {
                    tokens.push_back(Token(AND,     "&&", startLine)); ++i;
                } else {
                    tokens.push_back(Token(BIT_AND, "&",  startLine));
                }
                break;

            /* ---- | || -------------------------------------------------- */
            case '|':
                if (i + 1 < n && source[i + 1] == '|') {
                    tokens.push_back(Token(OR,     "||", startLine)); ++i;
                } else {
                    tokens.push_back(Token(BIT_OR, "|",  startLine));
                }
                break;

            /* ---- single-char bitwise ----------------------------------- */
            case '^': tokens.push_back(Token(BIT_XOR, "^", startLine)); break;
            case '~': tokens.push_back(Token(BIT_NOT, "~", startLine)); break;

            /* ---- punctuation ------------------------------------------ */
            case ';': tokens.push_back(Token(SEMICOLON, ";", startLine)); break;
            case ',': tokens.push_back(Token(COMMA,     ",", startLine)); break;
            case '(': tokens.push_back(Token(LPAREN,    "(", startLine)); break;
            case ')': tokens.push_back(Token(RPAREN,    ")", startLine)); break;
            case '{': tokens.push_back(Token(LBRACE,    "{", startLine)); break;
            case '}': tokens.push_back(Token(RBRACE,    "}", startLine)); break;
            case '[': tokens.push_back(Token(LBRACKET,  "[", startLine)); break;
            case ']': tokens.push_back(Token(RBRACKET,  "]", startLine)); break;
            case ':': tokens.push_back(Token(COLON,     ":", startLine)); break;
            case '.': tokens.push_back(Token(DOT,       ".", startLine)); break;

            /* ---- unknown character ------------------------------------- */
            default:
                std::cerr << "[Line " << line
                          << "] Lexer error: unknown character '"
                          << c << "' (0x" << std::hex << (int)(unsigned char)c
                          << std::dec << ")\n";
                tokens.push_back(Token(UNKNOWN, std::string(1, c), startLine));
                break;
        }

        ++i; // advance past the character handled by the switch
    }

    tokens.push_back(Token(END, "", line));
    return tokens;
}