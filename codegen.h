#ifndef CODEGEN_H
#define CODEGEN_H

#include "ast.h"
#include <ostream>

/**
 * generate() — walk the AST and emit C++17 source code.
 *
 * @param root   Root PROGRAM_NODE from the parser / semantic pass.
 * @param out    Output stream to write generated C++ into.
 *               Caller opens and closes the stream (file, stringstream, cout …)
 */
void generate(ASTNode* root, std::ostream& out);

#endif // CODEGEN_H