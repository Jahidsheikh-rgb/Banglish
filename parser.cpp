#include "parser.h"
#include <iostream>
#include <map>

using namespace std;

static size_t pos = 0;
static vector<Token> tokenStream;
static ostream &code = cout;
static map<string, string> symbolTable;

static bool match(TokenType t) {
    if (pos < tokenStream.size() && tokenStream[pos].type == t) { pos++; return true; }
    return false;
}

static void error(const string &msg) {
    if (pos < tokenStream.size())
        cerr << "Syntax error at token '" << tokenStream[pos].value << "': " << msg << endl;
    else
        cerr << "Syntax error at end: " << msg << endl;
}

// factor: ID, NUM, STRING
static pair<string, string> factor() {
    if (pos >= tokenStream.size()) return {"0", "int"};
    Token t = tokenStream[pos];

    if (t.type == ID) { pos++; return {t.value, symbolTable[t.value]}; }
    if (t.type == NUM) { pos++; return {t.value, t.value.find('.') != string::npos ? "float" : "int"}; }
    if (t.type == STRING) { pos++; return {"\"" + t.value + "\"", "string"}; }

    error("Expected factor"); pos++; return {"0", "int"};
}

// term: factor * /
static pair<string, string> term() {
    auto left = factor();
    while (pos < tokenStream.size() && (tokenStream[pos].type == MUL || tokenStream[pos].type == DIV)) {
        TokenType op = tokenStream[pos].type; pos++;
        auto right = factor();
        left.first = "(" + left.first + (op == MUL ? "*" : "/") + right.first + ")";
        if (left.second == "float" || right.second == "float") left.second = "float";
    }
    return left;
}

// expr: term + -
static pair<string, string> expr() {
    auto left = term();
    while (pos < tokenStream.size() && (tokenStream[pos].type == PLUS || tokenStream[pos].type == MINUS)) {
        TokenType op = tokenStream[pos].type; pos++;
        auto right = term();
        if (left.second == "string" || right.second == "string") left.second = "string";
        else if (left.second == "float" || right.second == "float") left.second = "float";
        else left.second = "int";
        left.first = "(" + left.first + (op == PLUS ? "+" : "-") + right.first + ")";
    }
    return left;
}

// Condition Parser (Handles checks like >, <, ==)
static string parseCondition() {
    auto left = expr();
    string opStr = "";
    if (pos < tokenStream.size() && (tokenStream[pos].type == GREATER || tokenStream[pos].type == LESS || tokenStream[pos].type == EQ)) {
        if (tokenStream[pos].type == GREATER) opStr = ">";
        else if (tokenStream[pos].type == LESS) opStr = "<";
        else if (tokenStream[pos].type == EQ) opStr = "==";
        pos++;
    } else {
        error("Expected comparison operator (>, <, ==)");
        return "";
    }
    auto right = expr();
    return left.first + " " + opStr + " " + right.first;
}

// Statement Router
static void stmt() {
    if (pos >= tokenStream.size()) return;
    Token t = tokenStream[pos];

    // 1. Primitive Declarations (int / float)
    if (t.type == INT || t.type == FLOAT) {
        string typeStr = (t.type == INT) ? "int" : "float"; pos++;
        if (pos < tokenStream.size() && tokenStream[pos].type == ID) {
            string varName = tokenStream[pos].value; pos++;
            symbolTable[varName] = typeStr;
            if (match(ASSIGN)) {
                auto res = expr();
                code << "    " << typeStr << " " << varName << " = " << res.first << ";\n";
            } else {
                code << "    " << typeStr << " " << varName << ";\n";
            }
            if (!match(SEMICOLON)) error("Expected ';' after declaration");
        } else error("Expected identifier after type");
        return;
    }

    // 2. Control Loops (for loop implementation)
    if (t.type == FOR) {
        pos++; 
        match(LPAREN);
        string initType = (tokenStream[pos].type == INT) ? "int " : "float ";
        pos++; 
        string varName = tokenStream[pos].value; pos++; 
        match(ASSIGN);
        auto initVal = expr();
        match(SEMICOLON);
        
        string conditionStr = parseCondition();
        match(SEMICOLON);
        
        string updateVar = tokenStream[pos].value; pos++;
        string updateOp = (tokenStream[pos].type == PLUSPLUS) ? "++" : "--";
        pos++;
        match(RPAREN);
        match(LBRACE);
        
        code << "    for (" << initType << varName << " = " << initVal.first << "; " << conditionStr << "; " << updateVar << updateOp << ") {\n";
        while (pos < tokenStream.size() && tokenStream[pos].type != RBRACE) stmt();
        match(RBRACE);
        code << "    }\n";
        return;
    }

    // 3. Condition Blocks (if / else if / else)
    if (t.type == IF) {
        pos++; 
        match(LPAREN);
        string cond = parseCondition();
        match(RPAREN);
        match(LBRACE);
        
        code << "    if (" << cond << ") {\n";
        while (pos < tokenStream.size() && tokenStream[pos].type != RBRACE) stmt();
        match(RBRACE);
        code << "    }\n";
        
        while (pos < tokenStream.size() && tokenStream[pos].type == ELSE) {
            pos++; 
            if (pos < tokenStream.size() && tokenStream[pos].type == IF) {
                pos++; 
                match(LPAREN);
                string elseIfCond = parseCondition();
                match(RPAREN);
                match(LBRACE);
                code << "    else if (" << elseIfCond << ") {\n";
                while (pos < tokenStream.size() && tokenStream[pos].type != RBRACE) stmt();
                match(RBRACE);
                code << "    }\n";
            } else {
                match(LBRACE);
                code << "    else {\n";
                while (pos < tokenStream.size() && tokenStream[pos].type != RBRACE) stmt();
                match(RBRACE);
                code << "    }\n";
            }
        }
        return;
    }

    // 4. Assignments
    if (t.type == ID) {
        string varName = t.value; pos++;
        if (!match(ASSIGN)) { error("Expected '='"); return; }
        auto res = expr();
        code << "    " << varName << " = " << res.first << ";\n";
        if (!match(SEMICOLON)) error("Expected ';'"); 
        return;
    }

    // 5. Native Native Printing Interface (Accepts strings, variables, and expressions)
    if (t.type == PRINT) {
        pos++;
        auto res = expr();
        code << "    cout << " << res.first << " << endl;\n";
        if (!match(SEMICOLON)) error("Expected ';'");
        return;
    }

    error("Unknown statement"); pos++;
}

void parse(const vector<Token>& tokens) {
    tokenStream = tokens; pos = 0;
    code << "#include <iostream>\nusing namespace std;\nint main() {\n";
    while (pos < tokenStream.size() && tokenStream[pos].type != END) stmt();
    code << "    return 0;\n}\n";
}