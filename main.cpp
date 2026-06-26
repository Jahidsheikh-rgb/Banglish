/**
 * main.cpp — Compiler driver for the Banglish compiler
 *
 * Pipeline:
 *   Source text
 *     -> tokenize()       [lexer.cpp]    -> vector<Token>
 *     -> parse()          [parser.cpp]   -> ASTNode* (AST)
 *     -> semanticCheck()  [semantic.cpp] -> annotated AST  (errors abort)
 *     -> generate()       [codegen.cpp]  -> C++ source text
 *
 * Exit codes:
 *   0  success
 *   1  I/O error  (cannot open input / cannot create output directory)
 *   2  compile error  (lex / parse / semantic failure)
 *   3  bad command-line usage
 */

#include "lexer.h"
#include "parser.h"
#include "ast.h"
#include "semantic.h"
#include "codegen.h"

#include <cassert>
#include <chrono>
#include <cstdlib>      // std::system  (mkdir portability helper)
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

/* =========================================================================
   FORWARD DECLARATIONS  (implemented in their own .cpp files)
   ========================================================================= */



/* =========================================================================
   INTERNAL HELPERS
   ========================================================================= */

namespace {

/* -------------------------------------------------------------------------
   CompilerOptions — everything parsed from argv
   ------------------------------------------------------------------------- */
struct CompilerOptions
{
    std::string inputFile;          ///< "" means interactive / stdin mode
    std::string outputFile   = "output/final_output.cpp";
    bool        dumpTokens   = false;   ///< --dump-tokens
    bool        dumpAst      = false;   ///< --dump-ast
    bool        stopAfterParse = false; ///< --parse-only
    bool        verbose      = false;   ///< --verbose / -v
    bool        interactive  = false;   ///< no input file given → REPL
};

/* -------------------------------------------------------------------------
   printUsage
   ------------------------------------------------------------------------- */
void printUsage(const char* argv0)
{
    std::cerr
        << "\nUsage:\n"
        << "  " << argv0 << " [options] <source.bl>\n"
        << "  " << argv0 << " [options]            (interactive / stdin mode)\n"
        << "\nOptions:\n"
        << "  -o <file>       Output file  (default: output/final_output.cpp)\n"
        << "  --dump-tokens   Print the token stream after lexing\n"
        << "  --dump-ast      Print the AST after parsing\n"
        << "  --parse-only    Stop after parsing (no codegen)\n"
        << "  -v, --verbose   Print timing and stage info\n"
        << "  -h, --help      Show this message\n\n";
}

/* -------------------------------------------------------------------------
   parseArgs — fills CompilerOptions or returns false on bad usage
   ------------------------------------------------------------------------- */
bool parseArgs(int argc, char* argv[], CompilerOptions& opts)
{
    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            std::exit(0);
        }
        else if (arg == "--dump-tokens")  { opts.dumpTokens    = true; }
        else if (arg == "--dump-ast")     { opts.dumpAst       = true; }
        else if (arg == "--parse-only")   { opts.stopAfterParse = true; }
        else if (arg == "-v" || arg == "--verbose") { opts.verbose = true; }
        else if (arg == "-o") {
            if (i + 1 >= argc) {
                std::cerr << "[Error] -o requires an argument\n";
                return false;
            }
            opts.outputFile = argv[++i];
        }
        else if (arg[0] == '-') {
            std::cerr << "[Error] Unknown option: " << arg << "\n";
            return false;
        }
        else {
            if (!opts.inputFile.empty()) {
                std::cerr << "[Error] Multiple input files are not supported\n";
                return false;
            }
            opts.inputFile = arg;
        }
    }

    opts.interactive = opts.inputFile.empty();
    return true;
}

/* -------------------------------------------------------------------------
   readFile — slurp an entire file into a string
   ------------------------------------------------------------------------- */
bool readFile(const std::string& path, std::string& out)
{
    std::ifstream f(path);
    if (!f) {
        std::cerr << "[Error] Cannot open input file: " << path << "\n";
        return false;
    }
    std::ostringstream buf;
    buf << f.rdbuf();
    out = buf.str();
    return true;
}

/* -------------------------------------------------------------------------
   readInteractive — simple REPL / stdin accumulator
   ------------------------------------------------------------------------- */
std::string readInteractive()
{
    std::cout
        << "========================================\n"
        << "   Banglish Compiler  (interactive)\n"
        << "   Enter code. Type 'RUN' on its own line to compile.\n"
        << "   Type 'QUIT' to exit without compiling.\n"
        << "========================================\n"
        << "> ";

    std::string source;
    std::string line;

    while (std::getline(std::cin, line)) {
        if (line == "QUIT") { std::exit(0); }
        if (line == "RUN")  { break; }
        source += line + "\n";
        std::cout << "> ";
    }
    return source;
}

/* -------------------------------------------------------------------------
   ensureOutputDir — create the directory component of a file path if needed
   ------------------------------------------------------------------------- */
bool ensureOutputDir(const std::string& filePath)
{
    // Find the last slash in the output path
    std::size_t slash = filePath.find_last_of("/\\");
    if (slash == std::string::npos)
        return true; // no directory component — current dir always exists

    std::string dir = filePath.substr(0, slash);
    if (dir.empty()) return true;

#if defined(_WIN32)
    std::string cmd = "if not exist \"" + dir + "\" mkdir \"" + dir + "\"";
#else
    std::string cmd = "mkdir -p \"" + dir + "\"";
#endif
    return (std::system(cmd.c_str()) == 0);
}

/* -------------------------------------------------------------------------
   dumpTokenStream — debug helper
   ------------------------------------------------------------------------- */
void dumpTokenStream(const std::vector<Token>& tokens)
{
    std::cerr << "\n--- Token stream (" << tokens.size() << " tokens) ---\n";
    for (const Token& t : tokens)
        std::cerr << "  [" << t.line << "]\t" << t.type
                  << "\t'" << t.value << "'\n";
    std::cerr << "--- end tokens ---\n\n";
}

/* -------------------------------------------------------------------------
   Timer — nanosecond wall-clock stage timer
   ------------------------------------------------------------------------- */
struct Timer
{
    using Clock = std::chrono::steady_clock;
    Clock::time_point start_ = Clock::now();

    double elapsedMs() const {
        auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                      Clock::now() - start_).count();
        return static_cast<double>(ns) / 1'000'000.0;
    }

    void reset() { start_ = Clock::now(); }
};

} // anonymous namespace

/* =========================================================================
   MAIN
   ========================================================================= */

int main(int argc, char* argv[])
{
    /* -----------------------------------------------------------------------
       1. Parse command-line arguments
       ----------------------------------------------------------------------- */
    CompilerOptions opts;
    if (!parseArgs(argc, argv, opts)) {
        printUsage(argv[0]);
        return 3;
    }

    /* -----------------------------------------------------------------------
       2. Read source
       ----------------------------------------------------------------------- */
    std::string source;
    if (opts.interactive) {
        source = readInteractive();
    } else {
        if (!readFile(opts.inputFile, source))
            return 1;
        if (opts.verbose)
            std::cout << "[Info] Input : " << opts.inputFile << "\n";
    }

    if (source.empty()) {
        std::cerr << "[Warning] Empty source — nothing to compile.\n";
        return 0;
    }

    Timer total;

    /* -----------------------------------------------------------------------
       3. Lexical analysis
       ----------------------------------------------------------------------- */
    Timer stage;
    std::vector<Token> tokens = tokenize(source);

    if (opts.verbose)
        std::cout << "[Lex]    " << tokens.size() << " tokens  ("
                  << stage.elapsedMs() << " ms)\n";

    if (opts.dumpTokens)
        dumpTokenStream(tokens);

    /* -----------------------------------------------------------------------
       4. Parsing
       ----------------------------------------------------------------------- */
    stage.reset();
    bool parseError = false;
    ASTNode* root = parse(tokens, &parseError);

    if (opts.verbose)
        std::cout << "[Parse]  " << (parseError ? "FAILED" : "OK") << "  ("
                  << stage.elapsedMs() << " ms)\n";

    if (opts.dumpAst && root)
        dumpAST(root);

    if (parseError) {
        delete root;
        std::cerr << "[Error] Compilation aborted due to parse errors.\n";
        return 2;
    }

    if (opts.stopAfterParse) {
        std::cout << "[Info] --parse-only: stopping after parse.\n";
        delete root;
        return 0;
    }

    /* -----------------------------------------------------------------------
       5. Semantic analysis
       ----------------------------------------------------------------------- */
    stage.reset();
    bool semanticOk = semanticCheck(root);

    if (opts.verbose)
        std::cout << "[Sema]   " << (semanticOk ? "OK" : "FAILED") << "  ("
                  << stage.elapsedMs() << " ms)\n";

    if (!semanticOk) {
        delete root;
        std::cerr << "[Error] Compilation aborted due to semantic errors.\n";
        return 2;
    }

    /* -----------------------------------------------------------------------
       6. Code generation
       ----------------------------------------------------------------------- */
    if (!ensureOutputDir(opts.outputFile)) {
        std::cerr << "[Error] Could not create output directory for: "
                  << opts.outputFile << "\n";
        delete root;
        return 1;
    }

    std::ofstream outFile(opts.outputFile);
    if (!outFile) {
        std::cerr << "[Error] Cannot create output file: "
                  << opts.outputFile << "\n";
        delete root;
        return 1;
    }

    stage.reset();
    generate(root, outFile);
    outFile.close();

    if (opts.verbose)
        std::cout << "[Codegen] " << opts.outputFile << "  ("
                  << stage.elapsedMs() << " ms)\n";

    /* -----------------------------------------------------------------------
       7. Done
       ----------------------------------------------------------------------- */
    delete root;

    if (opts.verbose)
        std::cout << "[Total]  " << total.elapsedMs() << " ms\n";

    std::cout << "[Success] Compiled -> " << opts.outputFile << "\n";
    return 0;
}