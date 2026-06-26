#ifndef SEMANTIC_H
#define SEMANTIC_H

#include "ast.h"

/**
 * semanticCheck() — walk the AST and enforce semantic rules.
 *
 * @param root   Root PROGRAM_NODE from the parser.
 * @return       true  → tree is valid, compilation may continue.
 *               false → one or more errors were printed to stderr.
 */
bool semanticCheck(ASTNode* root);

#endif // SEMANTIC_H