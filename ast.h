#ifndef AST_H
#define AST_H

/**
 * ast.h — Abstract Syntax Tree node definitions
 *
 * Design rules:
 *   - NodeType contains ONLY AST node kinds — never token/lexer kinds.
 *   - Every node owns its subtree: the destructor recursively frees children,
 *     left, and right so the caller only needs to delete the root.
 *   - left/right hold the primary one or two sub-expressions of a node.
 *     Additional sub-trees (arg list, param list, elif/else chain) live in
 *     children[].
 */

#include <iostream>   // std::cerr  — required by dumpAST
#include <string>
#include <vector>

/* =========================================================================
   NODE TYPE ENUM
   =========================================================================
   Naming convention:
     _NODE  — structural / statement node
     (no suffix) — expression-level node (kept short intentionally)
   ========================================================================= */

enum NodeType
{
    /* ---- Program structure --------------------------------------------- */
    PROGRAM_NODE,       ///< Root of the whole translation unit
    BLOCK_NODE,         ///< Braced statement list  { ... }

    /* ---- Literals ------------------------------------------------------- */
    NUMBER_NODE,        ///< Integer or floating-point literal
    STRING_NODE,        ///< String literal  "..."

    /* ---- Identifiers & parameters -------------------------------------- */
    ID_NODE,            ///< Variable / function reference
    PARAM_NODE,         ///< Formal parameter in a function declaration

    /* ---- Expressions ---------------------------------------------------- */
    BINARY_NODE,        ///< Binary op: + - * / % < > <= >= == !=
    UNARY_NODE,         ///< Unary prefix:  -x  !x
    LOGICAL_NODE,       ///< Short-circuit logical:  &&  ||

    /* ---- Increment / Decrement ----------------------------------------- */
    PRE_INC,            ///< Prefix  ++x
    PRE_DEC,            ///< Prefix  --x
    POST_INC,           ///< Postfix x++
    POST_DEC,           ///< Postfix x--

    /* ---- Assignment ----------------------------------------------------- */
    ASSIGN_NODE,        ///< Simple assignment     x = expr
    COMPOUND_ASSIGN,    ///< Compound assignment   x += expr  (desugared by parser)

    /* ---- Declarations --------------------------------------------------- */
    DECLARE_NODE,       ///< Variable declaration  int x  /  int x = expr

    /* ---- Statements ----------------------------------------------------- */
    PRINT_NODE,         ///< print expr ;
    INPUT_NODE,         ///< input()
    RETURN_NODE,        ///< return [expr] ;

    /* ---- Control flow -------------------------------------------------- */
    IF_NODE,            ///< if ( cond ) block
    ELSE_IF_NODE,       ///< else if ( cond ) block   — child of IF_NODE
    ELSE_NODE,          ///< else block               — child of IF_NODE
    FOR_NODE,           ///< for ( init ; cond ; update ) block
    WHILE_NODE,         ///< while ( cond ) block

    /* ---- Functions ----------------------------------------------------- */
    FUNCTION_NODE,      ///< func name ( params ) block
    CALL_NODE,          ///< name ( args )

    /* ---- Arrays -------------------------------------------------------- */
    ARRAY_NODE,         ///< Array literal  [ e1, e2, ... ]
    INDEX_NODE,         ///< Array subscript  arr[expr]
};

/* =========================================================================
   AST NODE
   ========================================================================= */

struct ASTNode
{
    NodeType              type;
    std::string           value;      ///< Operator symbol, literal text, or name

    ASTNode*              left;       ///< Primary sub-expression  (LHS / condition / operand)
    ASTNode*              right;      ///< Secondary sub-expression (RHS / body / else-body)
    std::vector<ASTNode*> children;   ///< Extra sub-trees (args, params, elif/else chain ...)

    /* ---- Constructor --------------------------------------------------- */
    explicit ASTNode(NodeType t, std::string v = "")
        : type(t)
        , value(std::move(v))
        , left(nullptr)
        , right(nullptr)
    {}

    /* ---- Destructor: recursively owns the entire subtree --------------- */
    ~ASTNode()
    {
        delete left;
        delete right;
        for (ASTNode* child : children)
            delete child;
    }

    /* ---- Non-copyable (owning-pointer semantics) ----------------------- */
    ASTNode(const ASTNode&)            = delete;
    ASTNode& operator=(const ASTNode&) = delete;

    /* ---- Movable ------------------------------------------------------- */
    ASTNode(ASTNode&&)            = default;
    ASTNode& operator=(ASTNode&&) = default;
};

/* =========================================================================
   CONVENIENCE HELPERS  (inline — zero overhead when unused)
   ========================================================================= */

/**
 * nodeTypeName() — human-readable label for any NodeType.
 * Useful for AST dumps, debug prints, and error messages.
 */
inline const char* nodeTypeName(NodeType t)
{
    switch (t)
    {
        case PROGRAM_NODE:    return "PROGRAM";
        case BLOCK_NODE:      return "BLOCK";
        case NUMBER_NODE:     return "NUMBER";
        case STRING_NODE:     return "STRING";
        case ID_NODE:         return "ID";
        case PARAM_NODE:      return "PARAM";
        case BINARY_NODE:     return "BINARY";
        case UNARY_NODE:      return "UNARY";
        case LOGICAL_NODE:    return "LOGICAL";
        case PRE_INC:         return "PRE_INC";
        case PRE_DEC:         return "PRE_DEC";
        case POST_INC:        return "POST_INC";
        case POST_DEC:        return "POST_DEC";
        case ASSIGN_NODE:     return "ASSIGN";
        case COMPOUND_ASSIGN: return "COMPOUND_ASSIGN";
        case DECLARE_NODE:    return "DECLARE";
        case PRINT_NODE:      return "PRINT";
        case INPUT_NODE:      return "INPUT";
        case RETURN_NODE:     return "RETURN";
        case IF_NODE:         return "IF";
        case ELSE_IF_NODE:    return "ELSE_IF";
        case ELSE_NODE:       return "ELSE";
        case FOR_NODE:        return "FOR";
        case WHILE_NODE:      return "WHILE";
        case FUNCTION_NODE:   return "FUNCTION";
        case CALL_NODE:       return "CALL";
        case ARRAY_NODE:      return "ARRAY";
        case INDEX_NODE:      return "INDEX";
    }
    return "UNKNOWN";
}

/**
 * dumpAST() — print the full AST to stderr with tree-drawing ASCII art.
 *
 * Example output:
 *   PROGRAM
 *   +-- FUNCTION "main"
 *   |   +-- BLOCK
 *   |       +-- DECLARE "int x"
 *   |       \-- PRINT
 *   |           \-- ID "x"
 *
 * Call as:  dumpAST(root);
 */
inline void dumpAST(const ASTNode* node, int depth = 0, bool last = true)
{
    if (!node) return;

    // Print indentation guides
    for (int i = 0; i < depth - 1; ++i)
        std::cerr << "|   ";
    if (depth > 0)
        std::cerr << (last ? "\\-- " : "+-- ");

    // Print node label
    std::cerr << nodeTypeName(node->type);
    if (!node->value.empty())
        std::cerr << " \"" << node->value << "\"";
    std::cerr << "\n";

    // Gather all sub-nodes so we can detect the last child for drawing
    std::vector<const ASTNode*> subs;
    if (node->left)  subs.push_back(node->left);
    if (node->right) subs.push_back(node->right);
    for (const ASTNode* c : node->children) subs.push_back(c);

    for (std::size_t i = 0; i < subs.size(); ++i)
        dumpAST(subs[i], depth + 1, i + 1 == subs.size());
}

#endif // AST_H