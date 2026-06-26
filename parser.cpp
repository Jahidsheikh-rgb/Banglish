/**
 * parser.cpp — Recursive-Descent Parser
 *
 * Grammar (simplified EBNF):
 *
 *   program      ::= stmt* EOF
 *   stmt         ::= funcDecl
 *                  | returnStmt
 *                  | forStmt
 *                  | whileStmt
 *                  | ifStmt
 *                  | printStmt
 *                  | varDecl
 *                  | exprStmt
 *   funcDecl     ::= FUNC ID '(' paramList ')' block
 *   paramList    ::= (ID (',' ID)*)?
 *   returnStmt   ::= RETURN expr ';'
 *   forStmt      ::= FOR '(' assignStmt expr ';' expr ')' block
 *   whileStmt    ::= WHILE '(' expr ')' block
 *   ifStmt       ::= IF '(' expr ')' block (ELSE (ifStmt | block))?
 *   printStmt    ::= PRINT expr ';'
 *   varDecl      ::= (INT | FLOAT | STRING_KW) ID ('=' expr)? ';'
 *   assignStmt   ::= ID '=' expr ';'
 *   exprStmt     ::= expr ';'
 *   block        ::= '{' stmt* '}'
 *
 *   expr         ::= logical
 *   logical      ::= comparison (('&&' | '||') comparison)*
 *   comparison   ::= additive (('<'|'>'|'<='|'>='|'=='|'!=') additive)*
 *   additive     ::= multiplicative (('+' | '-') multiplicative)*
 *   multiplicative ::= unary (('*' | '/' | '%') unary)*
 *   unary        ::= ('!' | '-') unary | postfix
 *   postfix      ::= primary ('++' | '--')*
 *   primary      ::= NUMBER | STRING_LIT | INPUT '(' ')' | ID '(' argList ')'
 *                  | ID | '(' expr ')'
 *   argList      ::= (expr (',' expr)*)?
 */

#include "parser.h"
#include "ast.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;

/* =========================================================================
   PARSER ERROR
   ========================================================================= */

/**
 * ParseError is thrown on unrecoverable syntax errors.
 * It carries the offending token and a human-readable message.
 */
class ParseError : public runtime_error {
public:
    Token token;
    int   line;

    ParseError(const Token& tok, int ln, const string& msg)
        : runtime_error(buildMessage(tok, ln, msg)),
          token(tok),
          line(ln)
    {}

private:
    static string buildMessage(const Token& tok, int ln, const string& msg) {
        ostringstream oss;
        oss << "[Line " << ln << "] Parse error";
        if (!tok.value.empty())
            oss << " near '" << tok.value << "'";
        oss << ": " << msg;
        return oss.str();
    }
};

/* =========================================================================
   SYMBOL TABLE (scoped)
   ========================================================================= */

/**
 * ScopeStack maintains a stack of hash-maps for nested scopes.
 * Variables are looked up from innermost to outermost scope.
 */
class ScopeStack {
    using Scope = unordered_map<string, string>; // name → type
    vector<Scope> stack_;

public:
    void push() { stack_.emplace_back(); }
    void pop()  { assert(!stack_.empty()); stack_.pop_back(); }

    /** Declare a name in the current (innermost) scope. */
    bool declare(const string& name, const string& type) {
        if (stack_.empty()) return false;
        auto& top = stack_.back();
        if (top.count(name)) return false; // already declared in this scope
        top[name] = type;
        return true;
    }

    /**
     * Look up a name. Returns the type string on success, empty string if
     * not found.
     */
    string lookup(const string& name) const {
        for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
            auto found = it->find(name);
            if (found != it->end())
                return found->second;
        }
        return {};
    }

    bool inScope() const { return !stack_.empty(); }
};

/* =========================================================================
   PARSER STATE
   ========================================================================= */

namespace {

vector<Token>  g_tokens;
size_t         g_pos    = 0;
int            g_line   = 1;       // simple line tracking (increment on NEWLINE/SEMICOLON)
ScopeStack     g_scope;
bool           g_hadError = false;

/* -------------------------------------------------------------------------
   Helpers: peek / advance / match / expect
   ------------------------------------------------------------------------- */

/** Return the current token without consuming it. */
inline const Token& peek() {
    static Token eofToken;  // END, "", line 0
    return (g_pos < g_tokens.size()) ? g_tokens[g_pos] : eofToken;
}

/** Return the token N positions ahead (0 = current). */
inline const Token& peekAhead(size_t offset = 0) {
    static Token eofToken;  // END, "", line 0
    size_t idx = g_pos + offset;
    return (idx < g_tokens.size()) ? g_tokens[idx] : eofToken;
}

/** Consume and return the current token. */
inline Token advance() {
    Token t = peek();
    if (g_pos < g_tokens.size()) ++g_pos;
    return t;
}

/** Return true and advance if the current token matches t. */
inline bool match(TokenType t) {
    if (peek().type == t) { advance(); return true; }
    return false;
}

/**
 * Consume a token of the expected type or throw ParseError.
 * Returns the consumed token for value extraction.
 */
inline Token expect(TokenType t, const string& msg) {
    if (peek().type != t) {
        throw ParseError(peek(), g_line, msg);
    }
    return advance();
}

/** Factory: allocate an ASTNode on the heap. */
inline ASTNode* make(NodeType type, const string& value = "") {
    return new ASTNode(type, value);
}

/* -------------------------------------------------------------------------
   Error-recovery helpers
   ------------------------------------------------------------------------- */

/**
 * Emit a non-fatal diagnostic and set the error flag.
 * Parsing continues to collect more errors.
 */
void diagnose(const string& msg) {
    cerr << "[Line " << g_line << "] Warning: " << msg << "\n";
    g_hadError = true;
}

/**
 * Synchronise after an error: skip tokens until a statement boundary
 * (semicolon, closing brace, or keyword that begins a new statement).
 */
void synchronise() {
    while (peek().type != END) {
        TokenType t = peek().type;
        if (t == SEMICOLON) { advance(); return; }
        if (t == RBRACE    ||
            t == IF        ||
            t == WHILE     ||
            t == FOR       ||
            t == FUNC      ||
            t == RETURN    ||
            t == PRINT)    { return; }
        advance();
    }
}

/* -------------------------------------------------------------------------
   Forward declarations
   ------------------------------------------------------------------------- */

static ASTNode* expr();
static ASTNode* stmt();
static ASTNode* block();
static ASTNode* ifStmt();
static ASTNode* whileStmt();
static ASTNode* forStmt();
static ASTNode* functionStmt();
static ASTNode* returnStmt();
static ASTNode* printStmt();
static ASTNode* varDecl(TokenType /*keyword*/);
static ASTNode* assignStmt();
static ASTNode* exprStmt();

/* =========================================================================
   EXPRESSION HIERARCHY
   =========================================================================
   expr → logical → comparison → additive → multiplicative → unary
        → postfix → primary
   ========================================================================= */

/* ---- primary ------------------------------------------------------------ */

static ASTNode* primary() {
    Token t = peek();

    // Numeric literal
    if (t.type == NUM) {
        advance();
        return make(NUMBER_NODE, t.value);
    }

    // String literal
    if (t.type == STRING) {
        advance();
        return make(STRING_NODE, t.value);
    }

    // Built-in: input()
    if (t.type == INPUT) {
        advance();
        expect(LPAREN, "Expected '(' after 'input'");
        expect(RPAREN, "Expected ')' after 'input('");
        return make(INPUT_NODE, "input");
    }

    // Identifier: variable reference or function call
    if (t.type == ID) {
        string name = t.value;
        advance();

        if (match(LPAREN)) {
            // Function call — parse argument list
            ASTNode* call = make(CALL_NODE, name);

            while (peek().type != RPAREN && peek().type != END) {
                call->children.push_back(expr());

                if (peek().type == COMMA)
                    advance();
                else
                    break;
            }

            expect(RPAREN, "Expected ')' to close argument list of '" + name + "'");
            return call;
        }

        return make(ID_NODE, name);
    }

    // Grouped expression: ( expr )
    if (t.type == LPAREN) {
        advance();
        ASTNode* inner = expr();
        expect(RPAREN, "Expected ')' to close grouped expression");
        return inner;
    }

    // Nothing matched — hard error
    throw ParseError(t, g_line,
        "Unexpected token '" + t.value + "'; expected an expression");
}

/* ---- postfix  (x++, x--) ----------------------------------------------- */

static ASTNode* postfix() {
    ASTNode* node = primary();

    while (true) {
        if (match(PLUSPLUS)) {
            ASTNode* n = make(POST_INC);
            n->left = node;
            node = n;
        } else if (match(MINUSMINUS)) {
            ASTNode* n = make(POST_DEC);
            n->left = node;
            node = n;
        } else {
            break;
        }
    }

    return node;
}

/* ---- unary  (!x, -x, ++x, --x) ---------------------------------------- */

static ASTNode* unary() {
    // Logical NOT
    if (peek().type == NOT) {
        Token op = advance();
        ASTNode* n = make(UNARY_NODE, op.value);
        n->left = unary();
        return n;
    }
    // Unary minus
    if (peek().type == MINUS) {
        Token op = advance();
        ASTNode* n = make(UNARY_NODE, "-");
        n->left = unary();
        return n;
    }
    // Prefix increment / decrement
    if (peek().type == PLUSPLUS) {
        advance();
        ASTNode* n = make(PRE_INC);
        n->left = unary();
        return n;
    }
    if (peek().type == MINUSMINUS) {
        advance();
        ASTNode* n = make(PRE_DEC);
        n->left = unary();
        return n;
    }

    return postfix();
}

/* ---- multiplicative  (*, /, %) ----------------------------------------- */

static ASTNode* multiplicative() {
    ASTNode* left = unary();

    while (peek().type == MUL ||
           peek().type == DIV ||
           peek().type == MOD)
    {
        string op = peek().value;
        advance();

        ASTNode* right = unary();
        ASTNode* node  = make(BINARY_NODE, op);
        node->left  = left;
        node->right = right;
        left = node;
    }

    return left;
}

/* ---- additive  (+, -) -------------------------------------------------- */

static ASTNode* additive() {
    ASTNode* left = multiplicative();

    while (peek().type == PLUS || peek().type == MINUS) {
        string op = peek().value;
        advance();

        ASTNode* right = multiplicative();
        ASTNode* node  = make(BINARY_NODE, op);
        node->left  = left;
        node->right = right;
        left = node;
    }

    return left;
}

/* ---- comparison  (<, >, <=, >=, ==, !=) -------------------------------- */

static ASTNode* comparison() {
    ASTNode* left = additive();

    while (peek().type == LESS    ||
           peek().type == GREATER ||
           peek().type == LE      ||
           peek().type == GE      ||
           peek().type == EQ      ||
           peek().type == NEQ)
    {
        string op = peek().value;
        advance();

        ASTNode* right = additive();
        ASTNode* node  = make(BINARY_NODE, op);
        node->left  = left;
        node->right = right;
        left = node;
    }

    return left;
}

/* ---- logical  (&&, ||) ------------------------------------------------- */

static ASTNode* logical() {
    ASTNode* left = comparison();

    while (peek().type == AND || peek().type == OR) {
        string op = peek().value;
        advance();

        ASTNode* right = comparison();
        ASTNode* node  = make(BINARY_NODE, op);
        node->left  = left;
        node->right = right;
        left = node;
    }

    return left;
}

/* ---- expr (top of expression hierarchy) -------------------------------- */

static ASTNode* expr() {
    return logical();
}

/* =========================================================================
   STATEMENTS
   ========================================================================= */

/* ---- block -------------------------------------------------------------- */

static ASTNode* block() {
    expect(LBRACE, "Expected '{' to open block");

    ASTNode* node = make(PROGRAM_NODE, "block");
    g_scope.push();

    while (peek().type != RBRACE && peek().type != END) {
        try {
            ASTNode* s = stmt();
            if (s) node->children.push_back(s);
        } catch (const ParseError& e) {
            cerr << e.what() << "\n";
            g_hadError = true;
            synchronise();
        }
    }

    g_scope.pop();
    expect(RBRACE, "Expected '}' to close block");
    return node;
}

/* ---- variable declaration ---------------------------------------------- */

static ASTNode* varDecl(TokenType /*keyword*/) {
    // Consume the type keyword (INT / FLOAT / STRING_KW)
    string typeName = peek().value;
    advance();

    Token nameTok = expect(ID, "Expected variable name after '" + typeName + "'");
    string varName = nameTok.value;

    if (!g_scope.declare(varName, typeName)) {
        diagnose("Variable '" + varName + "' already declared in this scope");
    }

    ASTNode* node = make(DECLARE_NODE, typeName + " " + varName);

    // Optional initializer: int x = expr;
    if (match(ASSIGN)) {
        node->left = expr();
    }

    if (!match(SEMICOLON))
        throw ParseError(peek(), g_line, "Expected ';' after variable declaration");

    return node;
}

/* ---- assignment statement ---------------------------------------------- */

static ASTNode* assignStmt() {
    // Caller has already verified: tokens[pos]=ID, tokens[pos+1]=ASSIGN
    string varName = peek().value;
    advance();          // consume ID
    advance();          // consume '='

    ASTNode* value = expr();

    if (!match(SEMICOLON))
        throw ParseError(peek(), g_line,
            "Expected ';' after assignment to '" + varName + "'");

    ASTNode* node = make(ASSIGN_NODE, varName);
    node->left = value;
    return node;
}

/* ---- compound assignment (+= -= *= /= %=) ------------------------------ */

static ASTNode* compoundAssign() {
    // tokens[pos]=ID, tokens[pos+1]=compound-assign op
    string varName = peek().value;
    advance();

    string op = peek().value; // e.g. "+="
    advance();

    // Desugar: x += e  →  x = x + e
    ASTNode* lhs  = make(ID_NODE, varName);
    ASTNode* rhs  = expr();

    // Map "+=" → "+"
    string binOp = string(1, op[0]);   // first char: +, -, *, /, %

    ASTNode* binNode  = make(BINARY_NODE, binOp);
    binNode->left  = lhs;
    binNode->right = rhs;

    if (!match(SEMICOLON))
        throw ParseError(peek(), g_line,
            "Expected ';' after compound assignment to '" + varName + "'");

    ASTNode* assign = make(ASSIGN_NODE, varName);
    assign->left = binNode;
    return assign;
}

/* ---- expression statement ---------------------------------------------- */

static ASTNode* exprStmt() {
    ASTNode* e = expr();

    if (!match(SEMICOLON))
        throw ParseError(peek(), g_line, "Expected ';' after expression");

    return e;
}

/* ---- print statement --------------------------------------------------- */

static ASTNode* printStmt() {
    advance(); // consume PRINT
    ASTNode* val = expr();

    if (!match(SEMICOLON))
        throw ParseError(peek(), g_line, "Expected ';' after print statement");

    ASTNode* node = make(PRINT_NODE);
    node->left = val;
    return node;
}

/* ---- while statement --------------------------------------------------- */

static ASTNode* whileStmt() {
    advance(); // consume WHILE
    expect(LPAREN, "Expected '(' after 'while'");

    ASTNode* cond = expr();

    expect(RPAREN, "Expected ')' after while condition");

    ASTNode* node  = make(WHILE_NODE);
    node->left  = cond;
    node->right = block();
    return node;
}

/* ---- for statement ----------------------------------------------------- */

static ASTNode* forStmt() {
    advance(); // consume FOR
    expect(LPAREN, "Expected '(' after 'for'");

    /* Initialiser — must be an assignment */
    if (peek().type != ID || peekAhead(1).type != ASSIGN)
        throw ParseError(peek(), g_line,
            "Expected assignment as for-loop initialiser");
    ASTNode* init = assignStmt();

    /* Condition expression */
    ASTNode* cond = expr();
    expect(SEMICOLON, "Expected ';' after for-loop condition");

    /* Update expression (no semicolon — closed by ')') */
    ASTNode* update = expr();

    expect(RPAREN, "Expected ')' to close for-loop header");

    ASTNode* body = block();

    ASTNode* node = make(FOR_NODE);
    node->children.push_back(init);
    node->children.push_back(cond);
    node->children.push_back(update);
    node->left = body;
    return node;
}

/* ---- if / else statement ----------------------------------------------- */

static ASTNode* ifStmt() {
    advance(); // consume IF
    expect(LPAREN, "Expected '(' after 'if'");

    ASTNode* cond = expr();

    expect(RPAREN, "Expected ')' after if condition");

    ASTNode* node  = make(IF_NODE);
    node->left  = cond;
    node->right = block();

    // Handle else-if and else chains
    if (match(ELSE)) {
        if (peek().type == IF) {
            // else-if: treat as nested if inside an ELSE_NODE
            ASTNode* elseIfNode = make(ELSE_NODE);
            elseIfNode->left = ifStmt();
            node->children.push_back(elseIfNode);
        } else {
            ASTNode* elseNode = make(ELSE_NODE);
            elseNode->left = block();
            node->children.push_back(elseNode);
        }
    }

    return node;
}

/* ---- function declaration ---------------------------------------------- */

static ASTNode* functionStmt() {
    advance(); // consume FUNC

    Token nameTok = expect(ID, "Expected function name after 'func'");
    string name = nameTok.value;

    ASTNode* fn = make(FUNCTION_NODE, name);

    expect(LPAREN, "Expected '(' after function name '" + name + "'");

    // Parameter list
    while (peek().type != RPAREN && peek().type != END) {
        Token paramTok = expect(ID, "Expected parameter name");
        fn->children.push_back(make(PARAM_NODE, paramTok.value));

        if (peek().type == COMMA)
            advance();
        else
            break;
    }

    expect(RPAREN, "Expected ')' to close parameter list of '" + name + "'");

    fn->left = block();
    return fn;
}

/* ---- return statement -------------------------------------------------- */

static ASTNode* returnStmt() {
    advance(); // consume RETURN

    ASTNode* node = make(RETURN_NODE);

    // Allow bare return; (no value)
    if (peek().type != SEMICOLON)
        node->left = expr();

    if (!match(SEMICOLON))
        throw ParseError(peek(), g_line, "Expected ';' after return statement");

    return node;
}

/* =========================================================================
   STATEMENT ROUTER
   ========================================================================= */

static ASTNode* stmt() {
    if (g_pos >= g_tokens.size()) return nullptr;

    // Keep line tracking alive: if a token carries line info, sync here.
    // (Assumes Token has a `line` field; if not, this is a no-op.)
    // g_line = peek().line;

    TokenType t = peek().type;

    // ---- declarations
    if (t == FUNC)                    return functionStmt();
    if (t == RETURN)                  return returnStmt();
    if (t == FOR)                     return forStmt();
    if (t == WHILE)                   return whileStmt();
    if (t == IF)                      return ifStmt();
    if (t == PRINT)                   return printStmt();
    if (t == INT || t == FLOAT || t == STRING_KW)
                                      return varDecl(t);

    // ---- ID-led statements: assignment, compound-assign, or expression
    if (t == ID) {
        TokenType next = peekAhead(1).type;

        if (next == ASSIGN)
            return assignStmt();

        // Compound assignment operators: += -= *= /= %=
        if (next == PLUS_ASSIGN  ||
            next == MINUS_ASSIGN ||
            next == MUL_ASSIGN   ||
            next == DIV_ASSIGN   ||
            next == MOD_ASSIGN)
            return compoundAssign();

        // Bare expression (e.g. function call as statement, postfix i++)
        return exprStmt();
    }

    // ---- Standalone expression statement (rare but valid, e.g. a++ ; )
    if (t == NUM || t == STRING || t == LPAREN || t == NOT || t == MINUS)
        return exprStmt();

    // Unknown token — emit error, skip, continue
    throw ParseError(peek(), g_line,
        "Unexpected token '" + peek().value + "'; expected a statement");
}

} // anonymous namespace

/* =========================================================================
   PUBLIC API
   ========================================================================= */

/**
 * parse() — entry point.
 *
 * Returns the root PROGRAM_NODE of the AST, or nullptr if the token
 * stream was empty. Sets *outHadError to true if any parse error was
 * encountered (even after recovery). Caller owns the returned tree.
 */
ASTNode* parse(const vector<Token>& inputTokens, bool* outHadError) {
    // ---- Reset global state ----
    g_tokens   = inputTokens;
    g_pos      = 0;
    g_line     = 1;
    g_hadError = false;

    // Global scope for top-level declarations
    g_scope.push();

    ASTNode* root = new ASTNode(PROGRAM_NODE, "program");

    while (peek().type != END) {
        try {
            ASTNode* s = stmt();
            if (s) root->children.push_back(s);
        } catch (const ParseError& e) {
            cerr << e.what() << "\n";
            g_hadError = true;
            synchronise();
        }
    }

    g_scope.pop();

    if (outHadError) *outHadError = g_hadError;
    return root;
}

/**
 * Convenience overload: legacy signature without error-flag out-param.
 */
ASTNode* parse(const vector<Token>& inputTokens) {
    return parse(inputTokens, nullptr);
}