#include "lexer.h"
#include "parser.h"
#include <iostream>
#include <fstream>
#include <string>
#include <vector>

using namespace std;

int main() {
    string line;
    string source = "";

    cout << "========================================" << endl;
    cout << "   Banglish Compiler CLI Pro v2.0" << endl;
    cout << "   Enter code below. Type 'RUN' to compile." << endl;
    cout << "========================================" << endl;

    while (getline(cin, line)) {
        if (line == "RUN") break;
        source += line + "\n";
    }

    vector<Token> tokens = tokenize(source);

    ofstream outFile("output/final_output.cpp");
    if (!outFile) {
        cerr << "Error: Could not create output directory file structure!" << endl;
        return 1;
    }

    // Redirect parsing directly into file
    streambuf* coutBuffer = cout.rdbuf(); 
    cout.rdbuf(outFile.rdbuf()); 

    parse(tokens);

    // Restore standard stream interface
    cout.rdbuf(coutBuffer); 
    outFile.close();

    cout << "\n[Success] Source compiled into 'output/final_output.cpp'" << endl;
    cout << "========================================" << endl;
    return 0;
}