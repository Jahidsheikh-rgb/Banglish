#ifndef LEXER_H
#define LEXER_H

/**
 * lexer.h — Token types, Token struct, and tokenize() declaration.
 *
 * Rules:
 *   - ALL token/lexer kinds live here and ONLY here.
 *   - AST node kinds belong in ast.h — never here.
 *   - Every .cpp that uses Token or tokenize() includes this header;
 *     no translation unit should forward-declare anything from here.
 */

#include <string>
#include <vector>

/* =========================================================================
   TOKEN TYPE
   ========================================================================= */

enum TokenType
{
    /* ---- Literals ------------------------------------------------------- */
    NUM,            ///< Integer or float literal          42  3.14
    STRING,         ///< String literal                    "hello"

    /* ---- Identifiers ---------------------------------------------------- */
    ID,             ///< User-defined identifier           foo  _bar

    /* ---- Type keywords -------------------------------------------------- */
    INT,            ///< 'int'
    FLOAT,          ///< 'float'
    STRING_KW,      ///< 'string'  (keyword — distinct from a STRING literal)

    /* ---- Control-flow keywords ----------------------------------------- */
    IF,             ///< 'if'
    ELSE,           ///< 'else'
    WHILE,          ///< 'while'
    FOR,            ///< 'for'
    RETURN,         ///< 'return'

    /* ---- Function keyword ---------------------------------------------- */
    FUNC,           ///< 'func'

    /* ---- Built-in keywords --------------------------------------------- */
    PRINT,          ///< 'print'
    INPUT,          ///< 'input'

    /* ---- Arithmetic operators ------------------------------------------ */
    PLUS,           ///< +
    MINUS,          ///< -
    MUL,            ///< *
    DIV,            ///< /
    MOD,            ///< %

    /* ---- Compound-assignment operators ---------------------------------- */
    PLUS_ASSIGN,    ///< +=
    MINUS_ASSIGN,   ///< -=
    MUL_ASSIGN,     ///< *=
    DIV_ASSIGN,     ///< /=
    MOD_ASSIGN,     ///< %=

    /* ---- Increment / Decrement ----------------------------------------- */
    PLUSPLUS,       ///< ++
    MINUSMINUS,     ///< --

    /* ---- Relational operators ------------------------------------------ */
    LESS,           ///< <
    GREATER,        ///< >
    LE,             ///< <=
    GE,             ///< >=
    EQ,             ///< ==
    NEQ,            ///< !=

    /* ---- Logical operators --------------------------------------------- */
    AND,            ///< &&
    OR,             ///< ||
    NOT,            ///< !

    /* ---- Bitwise operators --------------------------------------------- */
    BIT_AND,        ///< &
    BIT_OR,         ///< |
    BIT_XOR,        ///< ^
    BIT_NOT,        ///< ~
    SHL,            ///< <<
    SHR,            ///< >>

    /* ---- Assignment ----------------------------------------------------- */
    ASSIGN,         ///< =

    /* ---- Delimiters & punctuation -------------------------------------- */
    LPAREN,         ///< (
    RPAREN,         ///< )
    LBRACE,         ///< {
    RBRACE,         ///< }
    LBRACKET,       ///< [
    RBRACKET,       ///< ]
    SEMICOLON,      ///< ;
    COMMA,          ///< ,
    DOT,            ///< .
    COLON,          ///< :

    /* ---- Sentinel ------------------------------------------------------- */
    END,            ///< End-of-file / end-of-token-stream
    UNKNOWN,        ///< Unrecognised character (lexer error)
};

/* =========================================================================
   TOKEN STRUCT
   ========================================================================= */

struct Token
{
    TokenType   type;
    std::string value;  ///< Raw source text of the token
    int         line;   ///< 1-based source line number (0 = synthetic/EOF)

    /* Default constructor — produces an END sentinel */
    Token()
        : type(END), value(""), line(0)
    {}

    Token(TokenType t, std::string v, int ln = 0)
        : type(t), value(std::move(v)), line(ln)
    {}
};

/* =========================================================================
   LEXER INTERFACE
   ========================================================================= */

/**
 * tokenize() — convert raw source text into a flat token stream.
 *
 * @param source   Complete source-file text (UTF-8 / ASCII).
 * @return         Token stream terminated by a single END token.
 *                 On lexer errors the offending character is skipped and
 *                 an error is printed to stderr; parsing can still continue.
 */
std::vector<Token> tokenize(const std::string& source);

#endif // LEXER_H