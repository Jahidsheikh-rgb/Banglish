#ifndef PARSER_H
#define PARSER_H

/**
 * parser.h — Public interface for the recursive-descent parser.
 *
 * Consumers only need to call parse().  All internal state is hidden
 * inside parser.cpp.
 */

#include "lexer.h"   // Token, TokenType
#include "ast.h"     // ASTNode, NodeType

#include <vector>

/**
 * parse() — build an AST from a flat token stream.
 *
 * @param tokens      Token stream produced by the lexer (END-terminated).
 * @param outHadError Optional out-param; set to true if any error occurred.
 * @return            Heap-allocated PROGRAM_NODE root. Caller owns and must
 *                    delete it (or just delete the root — the destructor is
 *                    recursive).  Returns a valid (possibly empty) tree even
 *                    on errors; never returns nullptr.
 */
ASTNode* parse(const std::vector<Token>& tokens, bool* outHadError = nullptr);

#endif // PARSER_H