/**
 * codegen.cpp — C++ code generator
 *
 * Walks the AST and emits valid C++17 source to the provided ostream.
 *
 * Signature matches the forward declaration in main.cpp:
 *   void generate(ASTNode* root, std::ostream& out);
 *
 * Output structure:
 *   - Standard C++ headers
 *   - Helper runtime (print, input)
 *   - All top-level function definitions
 *   - A main() that runs the top-level statements
 */

#include "codegen.h"
#include "ast.h"

#include <iostream>
#include <ostream>
#include <stdexcept>
#include <string>

/* =========================================================================
   INTERNAL HELPERS
   ========================================================================= */

namespace {

/* -------------------------------------------------------------------------
   Indentation helper
   ------------------------------------------------------------------------- */
struct Indent {
    int level = 0;
    void push() { ++level; }
    void pop()  { if (level > 0) --level; }
    std::string str() const { return std::string(level * 4, ' '); }
};

/* -------------------------------------------------------------------------
   Forward declaration
   ------------------------------------------------------------------------- */
void emit(ASTNode* node, std::ostream& out, Indent& ind, bool isToplevel = false);

/* -------------------------------------------------------------------------
   emitBlock — emit every statement in a BLOCK / PROGRAM node
   ------------------------------------------------------------------------- */
void emitBlock(ASTNode* node, std::ostream& out, Indent& ind)
{
    if (!node) return;
    // A block node stores its statements in children[]
    for (ASTNode* child : node->children)
        emit(child, out, ind);
    if (node->left)  emit(node->left,  out, ind);
    if (node->right) emit(node->right, out, ind);
}

/* -------------------------------------------------------------------------
   emitExpr — emit an expression (no trailing semicolon or newline)
   ------------------------------------------------------------------------- */
void emitExpr(ASTNode* node, std::ostream& out)
{
    if (!node) return;

    switch (node->type)
    {
        case NUMBER_NODE:
            out << node->value;
            break;

        case STRING_NODE:
            // Re-escape for C++ string literal output
            out << '"';
            for (char c : node->value) {
                switch (c) {
                    case '"':  out << "\\\""; break;
                    case '\\': out << "\\\\"; break;
                    case '\n': out << "\\n";  break;
                    case '\t': out << "\\t";  break;
                    case '\r': out << "\\r";  break;
                    default:   out << c;      break;
                }
            }
            out << '"';
            break;

        case ID_NODE:
            out << node->value;
            break;

        case INPUT_NODE:
            // input() → runtime helper __banglish_input()
            out << "__banglish_input()";
            break;

        case BINARY_NODE:
            out << "(";
            emitExpr(node->left,  out);
            out << " " << node->value << " ";
            emitExpr(node->right, out);
            out << ")";
            break;

        case UNARY_NODE:
            out << "(" << node->value;
            emitExpr(node->left, out);
            out << ")";
            break;

        case LOGICAL_NODE:
            out << "(";
            emitExpr(node->left,  out);
            out << " " << node->value << " ";
            emitExpr(node->right, out);
            out << ")";
            break;

        case PRE_INC:
            out << "(++";
            emitExpr(node->left, out);
            out << ")";
            break;

        case PRE_DEC:
            out << "(-—";
            emitExpr(node->left, out);
            out << ")";
            break;

        case POST_INC:
            out << "(";
            emitExpr(node->left, out);
            out << "++)";
            break;

        case POST_DEC:
            out << "(";
            emitExpr(node->left, out);
            out << "--)";
            break;

        case CALL_NODE:
        {
            out << node->value << "(";
            for (std::size_t i = 0; i < node->children.size(); ++i) {
                if (i > 0) out << ", ";
                emitExpr(node->children[i], out);
            }
            out << ")";
            break;
        }

        case ARRAY_NODE:
        {
            out << "{";
            for (std::size_t i = 0; i < node->children.size(); ++i) {
                if (i > 0) out << ", ";
                emitExpr(node->children[i], out);
            }
            out << "}";
            break;
        }

        case INDEX_NODE:
            emitExpr(node->left, out);
            out << "[";
            emitExpr(node->right, out);
            out << "]";
            break;

        default:
            // Fallback: try to emit as a sub-statement (shouldn't happen in
            // well-formed trees, but prevents a silent empty output)
            out << "/* unsupported expr node: " << nodeTypeName(node->type) << " */";
            break;
    }
}

/* -------------------------------------------------------------------------
   emit — emit one statement node
   ------------------------------------------------------------------------- */
void emit(ASTNode* node, std::ostream& out, Indent& ind, bool /*isToplevel*/)
{
    if (!node) return;

    switch (node->type)
    {
        /* ---- Program root: emit children, not wrapped in braces --------- */
        case PROGRAM_NODE:
            for (ASTNode* c : node->children)
                emit(c, out, ind);
            break;

        /* ---- Variable declaration --------------------------------------- */
        case DECLARE_NODE:
        {
            // value = "type name", e.g. "int x" or "float y"
            std::string val  = node->value;
            std::size_t sp   = val.find(' ');
            std::string type = (sp != std::string::npos) ? val.substr(0, sp) : "auto";
            std::string name = (sp != std::string::npos) ? val.substr(sp + 1) : val;

            // Map Banglish types to C++ types
            if (type == "string") type = "std::string";

            out << ind.str() << type << " " << name;
            if (node->left) {
                out << " = ";
                emitExpr(node->left, out);
            }
            out << ";\n";
            break;
        }

        /* ---- Assignment ------------------------------------------------- */
        case ASSIGN_NODE:
            out << ind.str() << node->value << " = ";
            emitExpr(node->left, out);
            out << ";\n";
            break;

        /* ---- Compound assignment (desugared by parser, kept for safety) - */
        case COMPOUND_ASSIGN:
            out << ind.str();
            emitExpr(node->left,  out);
            out << " " << node->value << " ";
            emitExpr(node->right, out);
            out << ";\n";
            break;

        /* ---- Print ------------------------------------------------------ */
        case PRINT_NODE:
            out << ind.str() << "std::cout << ";
            emitExpr(node->left, out);
            out << " << '\\n';\n";
            break;

        /* ---- If / else if / else ---------------------------------------- */
        case IF_NODE:
            out << ind.str() << "if (";
            emitExpr(node->left, out);
            out << ") {\n";
            ind.push();
            emitBlock(node->right, out, ind);
            ind.pop();
            out << ind.str() << "}";

            // children[] holds optional ELSE_IF_NODE / ELSE_NODE chains
            for (ASTNode* c : node->children) {
                if (c->type == ELSE_IF_NODE) {
                    out << " else if (";
                    emitExpr(c->left, out);
                    out << ") {\n";
                    ind.push();
                    emitBlock(c->right, out, ind);
                    ind.pop();
                    out << ind.str() << "}";
                } else if (c->type == ELSE_NODE) {
                    out << " else {\n";
                    ind.push();
                    emitBlock(c->left, out, ind);
                    ind.pop();
                    out << ind.str() << "}";
                }
            }
            out << "\n";
            break;

        /* ---- While loop ------------------------------------------------- */
        case WHILE_NODE:
            out << ind.str() << "while (";
            emitExpr(node->left, out);
            out << ") {\n";
            ind.push();
            emitBlock(node->right, out, ind);
            ind.pop();
            out << ind.str() << "}\n";
            break;

        /* ---- For loop --------------------------------------------------- */
        case FOR_NODE:
        {
            // children[0]=init  children[1]=cond  children[2]=update
            // left = body block
            out << ind.str() << "for (";

            // init (ASSIGN_NODE or DECLARE_NODE) — emit without indent/newline
            if (node->children.size() > 0) {
                ASTNode* init = node->children[0];
                if (init->type == DECLARE_NODE) {
                    std::string val  = init->value;
                    std::size_t sp   = val.find(' ');
                    std::string type = (sp != std::string::npos) ? val.substr(0, sp) : "auto";
                    std::string name = (sp != std::string::npos) ? val.substr(sp + 1) : val;
                    if (type == "string") type = "std::string";
                    out << type << " " << name << " = ";
                    emitExpr(init->left, out);
                } else if (init->type == ASSIGN_NODE) {
                    out << init->value << " = ";
                    emitExpr(init->left, out);
                }
            }
            out << "; ";

            // condition
            if (node->children.size() > 1)
                emitExpr(node->children[1], out);
            out << "; ";

            // update
            if (node->children.size() > 2)
                emitExpr(node->children[2], out);
            out << ") {\n";

            ind.push();
            emitBlock(node->left, out, ind);
            ind.pop();
            out << ind.str() << "}\n";
            break;
        }

        /* ---- Function definition ---------------------------------------- */
        case FUNCTION_NODE:
        {
            // Emit as: auto name(auto p1, auto p2, ...) { ... }
            // Using 'auto' parameters requires C++20; use template or explicit
            // types for C++17. We use a simple approach: emit as a regular
            // function returning 'auto' with untyped params cast to auto.
            out << ind.str() << "auto " << node->value << "(";
            bool first = true;
            for (ASTNode* c : node->children) {
                if (c->type != PARAM_NODE) continue;
                if (!first) out << ", ";
                out << "auto " << c->value;
                first = false;
            }
            out << ") {\n";
            ind.push();
            emitBlock(node->left, out, ind);
            ind.pop();
            out << ind.str() << "}\n\n";
            break;
        }

        /* ---- Return ----------------------------------------------------- */
        case RETURN_NODE:
            out << ind.str() << "return";
            if (node->left) {
                out << " ";
                emitExpr(node->left, out);
            }
            out << ";\n";
            break;

        /* ---- Bare expression statement (e.g. function call, i++) -------- */
        case CALL_NODE:
        case POST_INC:
        case POST_DEC:
        case PRE_INC:
        case PRE_DEC:
            out << ind.str();
            emitExpr(node, out);
            out << ";\n";
            break;

        /* ---- Block (used as a nested scope) ----------------------------- */
        case BLOCK_NODE:
            out << ind.str() << "{\n";
            ind.push();
            emitBlock(node, out, ind);
            ind.pop();
            out << ind.str() << "}\n";
            break;

        default:
            // Could be a bare expression statement
            out << ind.str();
            emitExpr(node, out);
            out << ";\n";
            break;
    }
}

/* -------------------------------------------------------------------------
   emitRuntime — the small C++ runtime every Banglish program needs
   ------------------------------------------------------------------------- */
void emitRuntime(std::ostream& out)
{
    out <<
        "// ---------------------------------------------------------------\n"
        "// Banglish runtime helpers\n"
        "// ---------------------------------------------------------------\n"
        "#include <iostream>\n"
        "#include <string>\n"
        "\n"
        "static std::string __banglish_input() {\n"
        "    std::string __s;\n"
        "    std::getline(std::cin, __s);\n"
        "    return __s;\n"
        "}\n\n";
}

/* -------------------------------------------------------------------------
   splitTopLevel — separate function declarations from other statements
   ------------------------------------------------------------------------- */
struct TopLevel {
    std::vector<ASTNode*> functions;
    std::vector<ASTNode*> statements;
};

TopLevel splitTopLevel(ASTNode* root)
{
    TopLevel tl;
    if (!root) return tl;
    for (ASTNode* c : root->children) {
        if (c && c->type == FUNCTION_NODE)
            tl.functions.push_back(c);
        else if (c)
            tl.statements.push_back(c);
    }
    return tl;
}

} // anonymous namespace

/* =========================================================================
   PUBLIC API
   ========================================================================= */

void generate(ASTNode* root, std::ostream& out)
{
    if (!root) {
        std::cerr << "[Codegen] Warning: null AST root — nothing to emit\n";
        return;
    }

    Indent ind;

    // 1. Runtime header
    emitRuntime(out);

    // 2. Separate top-level functions from executable statements
    TopLevel tl = splitTopLevel(root);

    // 3. Emit user-defined functions first (so main() can call them)
    for (ASTNode* fn : tl.functions)
        emit(fn, out, ind);

    // 4. Wrap top-level statements in main()
    out << "int main() {\n";
    ind.push();

    for (ASTNode* stmt : tl.statements)
        emit(stmt, out, ind);

    out << "    return 0;\n";
    ind.pop();
    out << "}\n";
}