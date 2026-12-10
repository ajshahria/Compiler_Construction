// ast.h - Abstract Syntax Tree node definitions (phase 2 output).
// Parentheses and semicolons do not appear: only meaningful constructs.
#ifndef AST_H
#define AST_H

#include <iostream>
#include <string>
#include <vector>
#include "types.h"

enum class NodeKind {
    Program, Block, DeclGroup, VarDecl, Assign, If, While, DoWhile, Break, Continue,
    Return, Switch, Print, Cout, Cin,
    Binary, Unary, IntLit, FloatLit, BoolLit, Ident,
    Index, Call, Function,     // bonus: a[i], f(x, y), int f(int x) { ... }
    CharLit, StrLit,           // 'A' and "text" (beyond the manual)
    ForEach,                   // for (int x : arr) body (beyond the manual)
    Ternary                    // c ? a : b (beyond the manual)
};

struct Node {
    NodeKind kind;
    int line;
    Type type;          // value type of an expression; filled by semantic analysis
    Node(NodeKind k, int l) : kind(k), line(l), type(TY_ERROR) {}
    virtual ~Node() {}
    virtual void print(std::ostream& os, int indent) const = 0;
};

// Program and Block hold a list of statements. A Program is the global scope.
// A DeclGroup (a switch-case body) is a statement list WITHOUT its own scope.
struct BlockNode : Node {
    std::vector<Node*> stmts;
    BlockNode(NodeKind k, int l) : Node(k, l) {}
    void print(std::ostream& os, int indent) const;
};

// A variable, or (bonus) an array: 'int a[5];' 'int b[] = {1, 2};' (length > 0,
// initial values in initList; length -1 marks a bad size, reported by semantic analysis).
// A char array may instead start with a string: 'char s[10] = "hi";' (hasText, text).
// A 2D array 'int m[2][3]' has cols 3 and is stored row by row: length is the row count
// until semantic analysis makes it rows * cols. A size may be a const int: lengthName / colsName.
// Initial values written in rows ({{1, 2}, {3}}) give the number of values of each row in rowSizes.
struct VarDeclNode : Node {
    Type declType;
    std::string name;
    std::string uname;  // unique TAC name (set by semantic analysis)
    Node* init;         // may be null
    long length;        // arrays: number of elements; 0 for a variable
    long cols;          // 2D arrays: elements per row; 0 otherwise
    std::string lengthName, colsName;
    std::vector<Node*> initList;
    std::vector<long> rowSizes;
    std::vector<long> initPos;  // where each initial value goes (set by semantic analysis for rows)
    bool hasText;
    std::string text;
    int size;           // bytes of one element (sizeof): double 8, float 4, ...
    bool isConst;
    VarDeclNode(Type t, const std::string& n, Node* i, int l)
        : Node(NodeKind::VarDecl, l), declType(t), name(n), init(i), length(0), cols(0), hasText(false),
          size(4), isConst(false) {}
    void print(std::ostream& os, int indent) const;
};

// x = e, or (bonus) a[i] = e when index is set (m[i][j] = e: index2 too, until semantic
// analysis turns the two into one element number). x += e is written x = x + e with 'compound'
// set: like C++, its value is converted to x's type (int x; x += 1.5 truncates).
struct AssignNode : Node {
    std::string name, uname;
    Node* value;
    Node* index;        // may be null
    Node* index2;       // may be null
    bool compound;
    bool text;          // s[i] = c into a string (set by semantic analysis)
    AssignNode(const std::string& n, Node* v, int l, Node* idx = NULL, Node* idx2 = NULL)
        : Node(NodeKind::Assign, l), name(n), value(v), index(idx), index2(idx2), compound(false), text(false) {}
    void print(std::ostream& os, int indent) const;
};

struct IfNode : Node {
    Node *cond, *thenStmt, *elseStmt;  // elseStmt may be null
    IfNode(Node* c, Node* t, Node* e, int l)
        : Node(NodeKind::If, l), cond(c), thenStmt(t), elseStmt(e) {}
    void print(std::ostream& os, int indent) const;
};

// while loop. 'step' is only used by 'for' loops (runs after the body, and is where 'continue' jumps).
struct WhileNode : Node {
    Node *cond, *body, *step;
    WhileNode(Node* c, Node* b, int l, Node* s = NULL)
        : Node(NodeKind::While, l), cond(c), body(b), step(s) {}
    void print(std::ostream& os, int indent) const;
};

// for (int x : arr) body. Only the semantic analyzer knows the array's length, so it
// builds 'lowered', the same loop over a hidden index, which it checks and the TAC follows:
//   { int x#i = 0; while (x#i < length) { int x = arr[x#i]; body } step x#i = x#i + 1 }
struct ForEachNode : Node {
    Type varType;
    std::string var, array;
    Node* body;
    Node* lowered;      // set by semantic analysis
    bool isConst;       // for (const int x : arr)
    ForEachNode(Type t, const std::string& v, const std::string& a, Node* b, int l)
        : Node(NodeKind::ForEach, l), varType(t), var(v), array(a), body(b), lowered(NULL), isConst(false) {}
    void print(std::ostream& os, int indent) const;
};

struct DoWhileNode : Node {
    Node *body, *cond;
    DoWhileNode(Node* b, Node* c, int l) : Node(NodeKind::DoWhile, l), body(b), cond(c) {}
    void print(std::ostream& os, int indent) const;
};

// 'break;' and 'continue;'
struct JumpNode : Node {
    JumpNode(NodeKind k, int l) : Node(k, l) {}
    void print(std::ostream& os, int indent) const;
};

struct ReturnNode : Node {
    Node* value;        // may be null
    ReturnNode(Node* v, int l) : Node(NodeKind::Return, l), value(v) {}
    void print(std::ostream& os, int indent) const;
};

struct SwitchCase {
    bool isDefault;
    long value;
    int line;
    BlockNode* body;
};

struct SwitchNode : Node {
    Node* expr;
    std::vector<SwitchCase> cases;
    SwitchNode(Node* e, int l) : Node(NodeKind::Switch, l), expr(e) {}
    void print(std::ostream& os, int indent) const;
};

// The manual's 'print e;' (prints the value and a newline)
struct PrintNode : Node {
    Node* expr;
    PrintNode(Node* e, int l) : Node(NodeKind::Print, l), expr(e) {}
    void print(std::ostream& os, int indent) const;
};

// 'cout << a << "text" << endl;'  One item per '<<'. Needs #include <iostream>.
struct CoutItem {
    int kind;           // 0 = expression, 1 = text, 2 = endl
    Node* expr;         // the value (kind 0)
    std::string text;   // the text (kind 1)
};

struct CoutNode : Node {
    std::vector<CoutItem> items;
    CoutNode(int l) : Node(NodeKind::Cout, l) {}
    void print(std::ostream& os, int indent) const;
};

struct BinaryNode : Node {
    std::string op;
    Node *left, *right;
    BinaryNode(const std::string& o, Node* a, Node* b, int l)
        : Node(NodeKind::Binary, l), op(o), left(a), right(b) {}
    void print(std::ostream& os, int indent) const;
};

// op: "!", "-", "~", "to_string", "sizeof", a cast "(int)" (castTo: its type), or
// "++x", "--x", "x++", "x--" on a variable or an element (the operand).
struct UnaryNode : Node {
    std::string op;
    Node* operand;
    Type castTo;
    long long size;     // sizeof: the size in bytes (set by semantic analysis)
    UnaryNode(const std::string& o, Node* e, int l)
        : Node(NodeKind::Unary, l), op(o), operand(e), castTo(TY_ERROR), size(0) {}
    void print(std::ostream& os, int indent) const;
};

// c ? a : b
struct TernaryNode : Node {
    Node *cond, *a, *b;
    TernaryNode(Node* c, Node* x, Node* y, int l) : Node(NodeKind::Ternary, l), cond(c), a(x), b(y) {}
    void print(std::ostream& os, int indent) const;
};

struct IntLitNode : Node {
    long long value;
    bool isLong;        // a long long literal (10000000000 or 5LL)
    IntLitNode(long long v, int l, bool lng = false) : Node(NodeKind::IntLit, l), value(v), isLong(lng) {}
    void print(std::ostream& os, int indent) const;
};

struct FloatLitNode : Node {
    double value;
    FloatLitNode(double v, int l) : Node(NodeKind::FloatLit, l), value(v) {}
    void print(std::ostream& os, int indent) const;
};

struct BoolLitNode : Node {
    bool value;
    BoolLitNode(bool v, int l) : Node(NodeKind::BoolLit, l), value(v) {}
    void print(std::ostream& os, int indent) const;
};

struct CharLitNode : Node {
    long value;         // the character's code
    CharLitNode(long v, int l) : Node(NodeKind::CharLit, l), value(v) {}
    void print(std::ostream& os, int indent) const;
};

struct StrLitNode : Node {
    std::string text;   // escapes already turned into characters
    StrLitNode(const std::string& t, int l) : Node(NodeKind::StrLit, l), text(t) {}
    void print(std::ostream& os, int indent) const;
};

struct IdentNode : Node {
    std::string name, uname;
    bool whole;         // a whole char array (cin >> s, cout << s); set by semantic analysis
    IdentNode(const std::string& n, int l) : Node(NodeKind::Ident, l), name(n), whole(false) {}
    void print(std::ostream& os, int indent) const;
};

// a[i]  (bonus); m[i][j] has index2 until semantic analysis makes index i * cols + j
struct IndexNode : Node {
    std::string name, uname;
    Node* index;
    Node* index2;
    bool text;          // s[i] of a string: one character (set by semantic analysis)
    IndexNode(const std::string& n, Node* i, int l, Node* j = NULL)
        : Node(NodeKind::Index, l), name(n), index(i), index2(j), text(false) {}
    void print(std::ostream& os, int indent) const;
};

// f(a, b)  (bonus) - an expression, or a statement on its own: 'f(a);'
// label: the function chosen among overloads (set by semantic analysis)
struct CallNode : Node {
    std::string name, label;
    std::vector<Node*> args;
    CallNode(const std::string& n, int l) : Node(NodeKind::Call, l), name(n) {}
    void print(std::ostream& os, int indent) const;
};

// kind: PARAM_VALUE (int x), PARAM_ARRAY (int a[], int m[][3]: cols 3) or PARAM_REF (int& x).
enum { PARAM_VALUE, PARAM_ARRAY, PARAM_REF };
struct Param {
    Type type;
    std::string name, uname;   // the name may be empty in a prototype: int f(int, int);
    int line;
    int kind;
    long cols;
    std::string colsName;      // int m[][N]: the const int that gives cols
    int size;
    bool isConst;
    Node* defaultValue;        // int f(int x = 1): a literal, or NULL
    Param() : type(TY_INT), line(0), kind(PARAM_VALUE), cols(0), size(4), isConst(false), defaultValue(NULL) {}
};

// int f(int a, float b) { ... }  (bonus). A prototype 'int f(int, float);' has no body.
// label: the function's name in the TAC (an overload gets f#2, f#3, ...; set by semantic analysis).
struct FunctionNode : Node {
    Type retType;       // TY_VOID for a void function
    std::string name, label;
    std::vector<Param> params;
    BlockNode* body;
    FunctionNode(Type t, const std::string& n, BlockNode* b, int l)
        : Node(NodeKind::Function, l), retType(t), name(n), body(b) {}
    void print(std::ostream& os, int indent) const;
};

// 'cin >> a >> b[i];'  Needs #include <iostream>. Each target is an Ident or (bonus) an Index.
struct CinNode : Node {
    std::vector<Node*> vars;
    CinNode(int l) : Node(NodeKind::Cin, l) {}
    void print(std::ostream& os, int indent) const;
};

// The AST as a Graphviz digraph (the --dot option, bonus).
void printDot(const Node* root, std::ostream& os);

#endif
