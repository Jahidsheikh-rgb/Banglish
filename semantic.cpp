/**
 * semantic.cpp — Semantic analysis pass
 *
 * Walks the AST produced by the parser and enforces rules that go beyond
 * pure syntax:
 *   - Variable used before declaration
 *   - Variable declared more than once in the same scope
 *   - Return statement outside a function
 *   - Function called with wrong number of arguments
 *
 * Returns true  if the tree is semantically valid.
 * Returns false if one or more errors were found (all errors are reported
 * before returning so the user sees everything at once).
 */

#include "semantic.h"
#include "ast.h"

#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

/* =========================================================================
   INTERNAL STATE
   ========================================================================= */

namespace {

/* -------------------------------------------------------------------------
   Scoped symbol table
   ------------------------------------------------------------------------- */
struct Symbol {
    std::string type;       ///< "int", "float", "string", …
    int         declLine;   ///< source line of declaration (for error msgs)
};

class SymbolTable {
    using Scope = std::unordered_map<std::string, Symbol>;
    std::vector<Scope> stack_;

public:
    void pushScope() { stack_.emplace_back(); }
    void popScope()  { if (!stack_.empty()) stack_.pop_back(); }

    /** Declare in current scope. Returns false if already declared here. */
    bool declare(const std::string& name, const std::string& type, int line) {
        if (stack_.empty()) return false;
        auto& top = stack_.back();
        if (top.count(name)) return false;
        top[name] = { type, line };
        return true;
    }

    /** Look up name in all scopes (inner → outer). nullptr if not found. */
    const Symbol* lookup(const std::string& name) const {
        for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
            auto f = it->find(name);
            if (f != it->end()) return &f->second;
        }
        return nullptr;
    }
};

/* -------------------------------------------------------------------------
   Function registry  name → parameter count
   ------------------------------------------------------------------------- */
using FuncTable = std::unordered_map<std::string, int>;

/* -------------------------------------------------------------------------
   Analyser state
   ------------------------------------------------------------------------- */
struct Analyser {
    SymbolTable syms;
    FuncTable   funcs;
    bool        hadError    = false;
    int         funcDepth   = 0;    ///< >0 when inside a function body

    void error(const std::string& msg, int line = 0) {
        hadError = true;
        std::cerr << "[Semantic";
        if (line > 0) std::cerr << " line " << line;
        std::cerr << "] Error: " << msg << "\n";
    }

    void warn(const std::string& msg, int line = 0) {
        std::cerr << "[Semantic";
        if (line > 0) std::cerr << " line " << line;
        std::cerr << "] Warning: " << msg << "\n";
    }
};

/* =========================================================================
   RECURSIVE WALK
   ========================================================================= */

void analyse(ASTNode* node, Analyser& a);

void analyseChildren(ASTNode* node, Analyser& a) {
    if (!node) return;
    analyse(node->left,  a);
    analyse(node->right, a);
    for (ASTNode* c : node->children) analyse(c, a);
}

void analyse(ASTNode* node, Analyser& a)
{
    if (!node) return;

    switch (node->type)
    {
        /* ---- Program / block: push a new scope ------------------------- */
        case PROGRAM_NODE:
        case BLOCK_NODE:
        {
            a.syms.pushScope();
            for (ASTNode* c : node->children) analyse(c, a);
            analyse(node->left,  a);
            analyse(node->right, a);
            a.syms.popScope();
            break;
        }

        /* ---- Variable declaration --------------------------------------- */
        case DECLARE_NODE:
        {
            // value is "type name", e.g. "int x"
            std::string val  = node->value;
            std::size_t sp   = val.find(' ');
            std::string type = (sp != std::string::npos) ? val.substr(0, sp) : val;
            std::string name = (sp != std::string::npos) ? val.substr(sp + 1) : val;

            if (!a.syms.declare(name, type, 0)) {
                a.error("Variable '" + name + "' already declared in this scope");
            }

            // Analyse the optional initialiser
            analyse(node->left, a);
            break;
        }

        /* ---- Assignment ------------------------------------------------- */
        case ASSIGN_NODE:
        {
            if (!a.syms.lookup(node->value)) {
                a.error("Assignment to undeclared variable '" + node->value + "'");
            }
            analyse(node->left, a);
            break;
        }

        /* ---- Identifier reference --------------------------------------- */
        case ID_NODE:
        {
            if (!a.syms.lookup(node->value)) {
                a.error("Use of undeclared variable '" + node->value + "'");
            }
            break;
        }

        /* ---- Function declaration --------------------------------------- */
        case FUNCTION_NODE:
        {
            int paramCount = 0;
            for (ASTNode* c : node->children)
                if (c->type == PARAM_NODE) ++paramCount;

            a.funcs[node->value] = paramCount;

            // Function body gets its own scope with params pre-declared
            a.syms.pushScope();
            ++a.funcDepth;

            for (ASTNode* c : node->children) {
                if (c->type == PARAM_NODE)
                    a.syms.declare(c->value, "auto", 0);
            }

            analyse(node->left, a);  // body block

            --a.funcDepth;
            a.syms.popScope();
            break;
        }

        /* ---- Function call ---------------------------------------------- */
        case CALL_NODE:
        {
            auto it = a.funcs.find(node->value);
            if (it != a.funcs.end()) {
                int got      = static_cast<int>(node->children.size());
                int expected = it->second;
                if (got != expected) {
                    a.error("Function '" + node->value + "' expects " +
                            std::to_string(expected) + " argument(s) but got " +
                            std::to_string(got));
                }
            }
            // Unknown function: forward declaration may exist; warn, don't error
            for (ASTNode* c : node->children) analyse(c, a);
            break;
        }

        /* ---- Return outside function ------------------------------------ */
        case RETURN_NODE:
        {
            if (a.funcDepth == 0)
                a.error("'return' statement outside of a function");
            analyse(node->left, a);
            break;
        }

        /* ---- Nodes with no special semantic rules — just walk children - */
        default:
            analyseChildren(node, a);
            break;
    }
}

} // anonymous namespace

/* =========================================================================
   PUBLIC API
   ========================================================================= */

bool semanticCheck(ASTNode* root)
{
    if (!root) return true;

    Analyser a;
    a.syms.pushScope(); // global scope
    analyse(root, a);
    a.syms.popScope();

    return !a.hadError;
}