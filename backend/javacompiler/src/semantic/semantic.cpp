/*
 * semantic.cpp - checks the rules the grammar cannot express.
 *
 * Errors detected (lab manual section 4.5, plus Java rules):
 *   - undeclared variable use
 *   - redeclaration in the same scope
 *   - scope violation (using a variable after its block has closed)
 *   - type mismatch in a declaration's initializer or a condition
 *   - invalid assignment (value type does not fit the variable)
 *   - invalid expressions (operator applied to operands of the wrong type)
 *   - use of a variable that might not have been initialized (Java rule)
 *   - break outside a loop or switch, continue outside a loop, bad switch
 *     selector / case labels
 *
 * Bonus (manual section 14):
 *   - arrays: the size in new int[n] is a positive integer literal, the
 *     values of {1, 2} fit the element type, an index is an int, an array is
 *     only used with an index (or as a.length), a variable cannot be indexed
 *   - methods: static methods of the class (or of the bare program); a call
 *     names a method, with one argument of a fitting type per parameter; a
 *     void method cannot be used as a value; return matches the method's
 *     type, and a non-void method cannot end without a return (Java's
 *     "missing return statement"); main returns nothing. A method sees only
 *     its parameters, its own variables and the other methods (Java has no
 *     global variables, but static fields of the class are seen by every
 *     method). An array parameter (int[] a, int[][] m) takes an array of the
 *     same element type and dimensions, passed whole; its length (and a 2D
 *     array's row length) is passed along as a hidden argument, a.length.
 *   - everyday Java: final variables cannot change once they have a value;
 *     x op= e is valid when x op e is (the result is converted back to x's
 *     type, as in Java); ++ / -- inside expressions; c ? a : b; casts between
 *     numbers; bitwise & | ^ on integers or booleans, ~ << >> on integers;
 *     long (64-bit) and double (a float); 2D arrays, stored row by row
 *     (m[i][j] is element i * cols + j), whose rows must have one length;
 *     array sizes are constants: a literal or a final int
 *
 *   - char and String (bonus): sc.next() and sc.nextLine() read a String,
 *     sc.next().charAt(0) a char; == on strings is rejected (Java compares
 *     strings with .equals(), which this language does not have)
 *
 * Typing rules (a char counts as a number: its code):
 *   +            a String on either side -> String (the other side as text)
 *   + - * /      numeric operands; float if either is, else long if either is, else int
 *   %            numeric operands; same result rule
 *   < > <= >=    numeric operands -> boolean
 *   == !=        two numbers, two booleans or two chars -> boolean
 *   && || !      boolean operands -> boolean
 *   unary -      numeric -> same type (a char gives an int)
 *   & | ^        two integers (as for +) or two booleans; << >> ~ integers
 *   c ? a : b    a boolean condition; two numbers (as for +) or one type
 *   An int, char or long value may be stored in a float variable, a char in
 *   an int, an int or char in a long (widening); an int literal may be stored
 *   in a char; every other combination must match exactly (a cast converts).
 */
#include "semantic/semantic.h"
#include "imports/imports.h"
#include "symbol_table/symbol_table.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

SymbolTable symbols;
SymbolTable methodTable;  // only the methods: the table a method body starts from
int errorCount = 0;
int breakableDepth = 0;   // > 0 inside a loop or switch
int loopDepth = 0;        // > 0 inside a loop (for continue)
int nextScopeId = 1;
Node* currentMethod = nullptr;   // the method being checked (nullptr in main)

/* Every declaration ever made, in order (for --symtab and scope violations). */
struct SymbolRecord {
    std::string name;
    Type type;
    int scopeId;
    int depth;
    int line;
    std::string tacName;
    int length;                  // arrays: number of elements
    bool isFunction;             // methods
    std::vector<Type> params;    // methods: parameter types
    std::string function;        // the method whose local this is ("" in main)
    std::vector<int> paramDims = {};   // methods: 1 / 2 for an array parameter
    int dims = 0;                // arrays: 1 or 2
    int cols = 0;                // 2D arrays: the length of a row
};
std::vector<SymbolRecord> history;

/* Scanner objects (Scanner sc = new Scanner(System.in);). They only read
 * input, so they are kept apart from the variables and have no TAC name. */
struct ScannerRecord {
    std::string name;
    int line;
};
std::vector<ScannerRecord> scanners;
bool scannerImportReported = false;

void semanticError(int line, const std::string& message) {
    std::cerr << "line " << line << ": semantic error: " << message << '\n';
    ++errorCount;
}

bool isIntegral(Type t) { return t == Type::Int || t == Type::Char || t == Type::Long; }
bool isNumeric(Type t) { return isIntegral(t) || t == Type::Float; }

bool isAssignable(Type target, Type value) {
    return target == value || (target == Type::Float && isIntegral(value)) ||
           (target == Type::Int && value == Type::Char) ||
           (target == Type::Long && (value == Type::Int || value == Type::Char));
}

/* The type of a + b on two numbers. */
Type promote(Type left, Type right) {
    return left == Type::Float || right == Type::Float ? Type::Float
         : left == Type::Long || right == Type::Long ? Type::Long : Type::Int;
}

/* The TAC's name of a type, for a conversion t = (int) x. */
std::string tacType(Type t) {
    return t == Type::Float ? "float" : t == Type::Bool ? "bool" : t == Type::Char ? "char"
         : t == Type::Long ? "long" : "int";
}

/* isAssignable, plus Java's narrowing of an int constant: char c = 65; */
bool fits(Type target, Type value, Node* source) {
    return isAssignable(target, value) ||
           (target == Type::Char && value == Type::Int && source->kind == "literal");
}

std::string withArticle(Type t) {
    return (t == Type::Int ? "an " : "a ") + typeName(t);
}

Type declaredType(const std::string& name) {
    if (name == "int") return Type::Int;
    if (name == "long") return Type::Long;
    if (name == "float" || name == "double") return Type::Float;
    if (name == "char") return Type::Char;
    if (name == "String") return Type::String;
    if (name == "void") return Type::Void;
    return Type::Bool;                       // boolean
}

Type literalType(const std::string& text) {
    if (text == "true" || text == "false") return Type::Bool;
    if (text[0] == '"') return Type::String;
    if (text[0] == '\'') return Type::Char;
    if (text.back() == 'L') return Type::Long;
    return text.find_first_of(".eE") != std::string::npos ? Type::Float : Type::Int;
}

/* A name that is not visible: either it was declared in a block that has
 * already closed (scope violation) or never declared at all. */
void reportUnknownName(const std::string& name, int line) {
    for (const SymbolRecord& r : history) {
        if (r.name == name && !r.isFunction) {
            semanticError(line, "scope violation: '" + name + "' (declared at line " +
                                std::to_string(r.line) + ") is not visible outside its block");
            return;
        }
    }
    semanticError(line, "undeclared variable '" + name + "'");
}

/* Looks up a variable that is being read. */
const SymbolInfo* useVariable(Node* node) {
    const SymbolInfo* info = symbols.lookup(node->text);
    if (!info) {
        reportUnknownName(node->text, node->line);
        return nullptr;
    }
    if (info->isFunction) {
        semanticError(node->line, "invalid expression: method '" + node->text + "' used without a call (write " +
                                  node->text + "(...))");
        return nullptr;
    }
    if (info->length != 0) {
        semanticError(node->line, "invalid expression: array '" + node->text + "' used without an index (write " +
                                  node->text + "[i])");
        return nullptr;
    }
    node->tacName = info->tacName;
    if (!info->initialized) {
        semanticError(node->line, "variable '" + node->text + "' might not have been initialized");
        return nullptr;
    }
    return info;
}

/* Looks up the array of a[i], a[i] = v or a.length. */
const SymbolInfo* useArray(Node* node) {
    const SymbolInfo* info = symbols.lookup(node->text);
    if (!info) {
        reportUnknownName(node->text, node->line);
        return nullptr;
    }
    if (info->isFunction || info->length == 0) {
        semanticError(node->line, "invalid expression: '" + node->text + "' is not an array");
        return nullptr;
    }
    node->tacName = info->tacName;
    return info;
}

Type checkExpr(Node* n);
Type checkArrayArgument(Node* arg, Type element, int dims, std::size_t i, const std::string& method);
Type checkTernary(Node* n);
Type checkCast(Node* n);
Type checkIncDec(Node* n);

/* The index of a[i] must be an int (or a char). Returns false after an error. */
bool checkIndex(Node* index, const std::string& array) {
    Type t = checkExpr(index);
    if (t != Type::Error && t != Type::Int && t != Type::Char)
        semanticError(index->line, "type mismatch: index of array '" + array + "' must be an int, got " + typeName(t));
    return t == Type::Int || t == Type::Char;
}

/* The indexes of a[i] or m[i][j] (children `first` and `second` of n, the
 * second one optional): one per dimension. m[i][j] becomes the element
 * i * cols + j of the row-by-row array, and the second index is removed;
 * the length of a row of a 2D parameter is its hidden argument m.cols.
 * Returns false after an error. */
bool flattenIndex(Node* n, const SymbolInfo* info, std::size_t first, std::size_t second) {
    bool two = n->children.size() > second;
    int dims = info->dims ? info->dims : 1;
    if (dims == 2 && !two) {
        semanticError(n->line, "invalid expression: 2D array '" + n->text + "' needs two indexes (write " +
                               n->text + "[i][j])");
        return false;
    }
    if (dims == 1 && two) {
        semanticError(n->line, "invalid expression: '" + n->text + "' is a one-dimensional array and takes one index");
        return false;
    }
    if (!two) return true;
    int l = n->line;
    Node* cols = info->cols > 0 ? makeNode("literal", std::to_string(info->cols).c_str(), l)
                                : makeNode("id", (n->text + ".cols").c_str(), l);
    Node* j = n->children[second];
    n->children.erase(n->children.begin() + second);
    n->children[first] = makeNode("binary", "+", l, makeNode("binary", "*", l, n->children[first], cols), j);
    checkExpr(n->children[first]);       // the indexes were valid: this only types the new nodes
    return true;
}

/* The type of `left op right`, or Type::Error after reporting it. n (may be
 * null) gets the conversion & | ^ of two booleans needs. */
Type binaryType(const std::string& op, Type left, Type right, int line, Node* n) {
    const std::string operands = typeName(left) + " and " + typeName(right);
    if (op == "&&" || op == "||") {
        if (left == Type::Bool && right == Type::Bool) return Type::Bool;
        semanticError(line, "invalid expression: logical operator '" + op +
                            "' needs boolean operands, got " + operands);
        return Type::Error;
    }
    if (op == "+" && (left == Type::String || right == Type::String)) {
        if (left != Type::Void && right != Type::Void) return Type::String;   // joined as text
    }
    if ((op == "==" || op == "!=") && (left == Type::String || right == Type::String)) {
        semanticError(line, "invalid expression: '" + op + "' on a String compares references; compare strings "
                            "with .equals() (not supported in this language)");
        return Type::Error;
    }
    if (op == "==" || op == "!=") {
        if (left == right || (isNumeric(left) && isNumeric(right))) return Type::Bool;
        semanticError(line, "invalid expression: cannot compare " + operands + " using '" + op + "'");
        return Type::Error;
    }
    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
        if (isNumeric(left) && isNumeric(right)) return Type::Bool;
        semanticError(line, "invalid expression: operator '" + op + "' needs numeric operands, got " + operands);
        return Type::Error;
    }
    if (op == "&" || op == "|" || op == "^") {
        if (left == Type::Bool && right == Type::Bool) {
            if (n) n->cast = "bool";
            return Type::Bool;
        }
        if (isIntegral(left) && isIntegral(right)) return promote(left, right);
        semanticError(line, "invalid expression: operator '" + op + "' needs integer or boolean operands, got " + operands);
        return Type::Error;
    }
    if (op == "<<" || op == ">>") {
        if (isIntegral(left) && isIntegral(right)) return left == Type::Long ? Type::Long : Type::Int;
        semanticError(line, "invalid expression: operator '" + op + "' needs integer operands, got " + operands);
        return Type::Error;
    }
    // + - * / %  (a char counts as an int)
    if (isNumeric(left) && isNumeric(right)) return promote(left, right);
    semanticError(line, "invalid expression: operator '" + op + "' needs numeric operands, got " + operands);
    return Type::Error;
}

Type checkBinary(Node* n) {
    Type left = checkExpr(n->children.at(0));
    Type right = checkExpr(n->children.at(1));
    if (left == Type::Error || right == Type::Error) return Type::Error;
    return binaryType(n->text, left, right, n->line, n);
}

Type checkUnary(Node* n) {
    Type operand = checkExpr(n->children.at(0));
    if (operand == Type::Error) return Type::Error;
    if (n->text == "!") {
        if (operand == Type::Bool) return Type::Bool;
        semanticError(n->line, "invalid expression: operator '!' needs a boolean operand, got " + typeName(operand));
        return Type::Error;
    }
    if (n->text == "~") {
        if (isIntegral(operand)) return operand == Type::Long ? Type::Long : Type::Int;
        semanticError(n->line, "invalid expression: operator '~' needs an integer operand, got " + typeName(operand));
        return Type::Error;
    }
    if (isNumeric(operand)) return operand == Type::Char ? Type::Int : operand;
    semanticError(n->line, "invalid expression: unary '-' needs a numeric operand, got " + typeName(operand));
    return Type::Error;
}

/* String.valueOf(x): any value as text. Integer.toString(n): an int (a char
 * widens to its code, as in Java), so the TAC marks a char argument. */
Type checkToText(Node* n) {
    Type value = checkExpr(n->children.at(0));
    if (value == Type::Error) return Type::Error;
    if (n->text == "Integer.toString") {
        if (value != Type::Int && value != Type::Char) {
            semanticError(n->line, "invalid expression: Integer.toString needs an int, got " + typeName(value));
            return Type::Error;
        }
        if (value == Type::Char) n->tacName = "char";
    }
    return Type::String;
}

/* Math.sqrt/abs/max/min, Integer.parseInt, Double.parseDouble, s.length()
 * and s.charAt(i). tacName becomes the TAC's function (t = max a b) or,
 * for a parse, its cast (t = (int) s). */
Type checkBuiltin(Node* n) {
    const std::string& name = n->text;
    bool twoArgs = name == "Math.max" || name == "Math.min" || name == "charAt";
    std::string shown = name == "length" || name == "charAt" ? "String." + name : name;
    if (n->children.size() != (twoArgs ? 2u : 1u)) {
        semanticError(n->line, "invalid call: " + shown + " takes " + (twoArgs ? "2 arguments" : "1 argument"));
        return Type::Error;
    }
    std::vector<Type> args;
    for (Node* child : n->children) args.push_back(checkExpr(child));
    for (Type t : args) if (t == Type::Error) return Type::Error;
    bool text = name == "length" || name == "charAt" || name == "Integer.parseInt" || name == "Double.parseDouble";
    for (std::size_t i = 0; i < args.size(); ++i) {
        bool wantsText = text && i == 0;
        bool ok = wantsText ? args[i] == Type::String
                : name == "charAt" ? args[i] == Type::Int || args[i] == Type::Char
                : args[i] != Type::String && args[i] != Type::Bool;
        if (!ok) {
            semanticError(n->line, "invalid call: " + shown + " needs " +
                                   (wantsText ? std::string("a String") : name == "charAt" ? "an int index" : "a number") +
                                   ", got " + withArticle(args[i]));
            return Type::Error;
        }
    }
    if (name == "Integer.parseInt")   { n->tacName = "(int)";   return Type::Int; }
    if (name == "Double.parseDouble") { n->tacName = "(float)"; return Type::Float; }
    if (name == "length")             { n->tacName = "len";     return Type::Int; }
    if (name == "charAt")             { n->tacName = "charAt";  return Type::Char; }
    n->tacName = name.substr(5);           // Math.max -> max
    if (name == "Math.sqrt") return Type::Float;
    if (name == "Math.abs")  return args[0] == Type::Char ? Type::Int : args[0];
    return promote(args[0], args[1]);
}

/* f(a, b): one argument of a fitting type per parameter. Returns the
 * method's return type (Type::Void for a void method). */
Type checkCall(Node* n) {
    const SymbolInfo* info = symbols.lookup(n->text);
    bool isMethod = info && info->isFunction;
    std::vector<Type> args;
    std::vector<bool> arrays;
    for (std::size_t i = 0; i < n->children.size(); ++i) {
        bool array = isMethod && i < info->paramDims.size() && info->paramDims[i] > 0;
        arrays.push_back(array);
        args.push_back(array ? checkArrayArgument(n->children[i], info->params[i], info->paramDims[i], i, n->text)
                             : checkExpr(n->children[i]));
    }
    if (!info) {
        semanticError(n->line, "undeclared method '" + n->text + "'");
        return Type::Error;
    }
    if (!info->isFunction) {
        semanticError(n->line, "invalid expression: '" + n->text + "' is not a method and cannot be called");
        return Type::Error;
    }
    n->tacName = info->tacName;
    if (n->children.size() != info->params.size()) {
        semanticError(n->line, "method '" + n->text + "' takes " + std::to_string(info->params.size()) +
                               " argument(s) but " + std::to_string(n->children.size()) + " were given");
        return info->type;
    }
    for (std::size_t i = 0; i < n->children.size(); ++i) {
        Type t = args[i];
        if (!arrays[i] && t != Type::Error && !isAssignable(info->params[i], t))
            semanticError(n->line, "type mismatch: argument " + std::to_string(i + 1) + " of '" + n->text +
                                   "' must be " + withArticle(info->params[i]) + ", got " + withArticle(t) + " value");
    }
    // An array is passed with its length (and a 2D array's row length) after it.
    std::vector<Node*> passed;
    for (std::size_t i = 0; i < n->children.size(); ++i) {
        Node* arg = n->children[i];
        passed.push_back(arg);
        if (!arrays[i] || arg->kind != "array_arg") continue;
        const SymbolInfo* array = symbols.lookup(arg->text);
        int l = arg->line;
        bool param = array->length < 0;
        int rows = array->dims == 2 ? array->length / array->cols : array->length;
        Node* length = param ? makeNode("id", (arg->text + ".length").c_str(), l)
                             : makeNode("literal", std::to_string(rows).c_str(), l);
        checkExpr(length);
        passed.push_back(length);
        if (array->dims == 2) {
            Node* cols = param ? makeNode("id", (arg->text + ".cols").c_str(), l)
                               : makeNode("literal", std::to_string(array->cols).c_str(), l);
            checkExpr(cols);
            passed.push_back(cols);
        }
    }
    n->children = passed;
    return info->type;
}

/* c ? a : b: both values reach the result with its type. */
Type checkTernary(Node* n) {
    Type c = checkExpr(n->children[0]);
    Type a = checkExpr(n->children[1]);
    Type b = checkExpr(n->children[2]);
    if (c != Type::Error && c != Type::Bool) {
        semanticError(n->line, "type mismatch: the condition of '?:' must be boolean, got " + typeName(c));
        return Type::Error;
    }
    if (c == Type::Error || a == Type::Error || b == Type::Error) return Type::Error;
    Type result = a;
    if (a != b && isNumeric(a) && isNumeric(b)) {
        result = promote(a, b);
    } else if (a != b) {
        semanticError(n->line, "invalid expression: the two values of '?:' must have the same type, got " +
                               typeName(a) + " and " + typeName(b));
        return Type::Error;
    }
    if (a != result) n->children[1]->cast = tacType(result);
    if (b != result) n->children[2]->cast = tacType(result);
    return result;
}

/* (int) x: between numbers (a char is one); a boolean only to boolean. */
Type checkCast(Node* n) {
    Type to = declaredType(n->text);
    Type t = checkExpr(n->children.at(0));
    if (t == Type::Error) return Type::Error;
    if (!(isNumeric(to) && isNumeric(t)) && to != t) {
        semanticError(n->line, "invalid expression: cannot cast " + typeName(t) + " to " + n->text);
        return Type::Error;
    }
    return to;
}

/* A final variable that already has a value cannot change. */
bool notFinal(const SymbolInfo* info, const std::string& name, int line) {
    if (!info || !info->isFinal) return true;
    semanticError(line, "invalid assignment: cannot assign a value to final variable '" + name + "'");
    return false;
}

/* i++ / ++i / a[i]-- inside an expression: a numeric variable or element. */
Type checkIncDec(Node* n) {
    Node* target = n->children.at(0);
    Type t = checkExpr(target);
    if (t == Type::Error) return Type::Error;
    if (target->kind == "id" && !notFinal(symbols.lookup(target->text), target->text, n->line)) return Type::Error;
    if (!isNumeric(t)) {
        semanticError(n->line, "invalid expression: '" + n->text + "' needs a numeric variable, got " + typeName(t));
        return Type::Error;
    }
    return t;
}

/* An argument for an array parameter: the name of an array of the same
 * element type and dimensions. It becomes an array_arg (passed whole). */
Type checkArrayArgument(Node* arg, Type element, int dims, std::size_t i, const std::string& method) {
    std::string wanted = typeName(element) + (dims == 2 ? "[][]" : "[]");
    std::string number = "argument " + std::to_string(i + 1) + " of '" + method + "'";
    const SymbolInfo* info = arg->kind == "id" ? symbols.lookup(arg->text) : nullptr;
    if (arg->kind == "id" && !info) {
        reportUnknownName(arg->text, arg->line);
        return Type::Error;
    }
    if (!info || info->isFunction || info->length == 0) {
        Type t = checkExpr(arg);
        if (t != Type::Error)
            semanticError(arg->line, "type mismatch: " + number + " must be an array " + wanted + ", got " +
                                     withArticle(t) + " value");
        return Type::Error;
    }
    int argDims = info->dims ? info->dims : 1;
    if (info->type != element || argDims != dims) {
        semanticError(arg->line, "type mismatch: " + number + " must be an array " + wanted + ", but '" + arg->text +
                                 "' is " + typeName(info->type) + (argDims == 2 ? "[][]" : "[]"));
        return Type::Error;
    }
    arg->kind = "array_arg";
    arg->tacName = info->tacName;
    return element;
}

/* The value of a constant expression (literals and final ints), for sizes. */
bool constantValue(Node* n, long long& value) {
    long long a, b;
    if (n->kind == "literal" && (literalType(n->text) == Type::Int || literalType(n->text) == Type::Long)) {
        value = std::stoll(n->text);
        return true;
    }
    if (n->kind == "id") {
        const SymbolInfo* info = symbols.lookup(n->text);
        if (!info || !info->hasValue) return false;
        value = info->value;
        return true;
    }
    if (n->kind == "unary" && n->text == "-" && constantValue(n->children[0], a)) {
        value = -a;
        return true;
    }
    if (n->kind != "binary" || !constantValue(n->children[0], a) || !constantValue(n->children[1], b)) return false;
    const std::string& op = n->text;
    if (op == "+") value = a + b;
    else if (op == "-") value = a - b;
    else if (op == "*") value = a * b;
    else if (op == "/" && b != 0) value = a / b;
    else if (op == "%" && b != 0) value = a % b;
    else return false;
    return true;
}

/* x op= v is x = (type of x) (x op v): valid when x op v is, and its result
 * is a number for a number, a String for a String, a boolean for a boolean.
 * n gets the conversion back to x's type. */
void checkCompound(Node* n, Type target, Type value, const std::string& shown) {
    Type result = binaryType(n->type, target, value, n->line, nullptr);
    if (result == Type::Error) return;
    bool fitsBack = target == Type::String ? result == Type::String
                  : target == Type::Bool ? result == Type::Bool
                  : isNumeric(target) && isNumeric(result);
    if (!fitsBack) {
        semanticError(n->line, "invalid assignment: cannot assign " + withArticle(result) + " value to " +
                               typeName(target) + " " + shown);
        return;
    }
    if (result != target && target != Type::String) n->cast = tacType(target);
}

/* Computes the type of an expression. */
Type checkExpr(Node* n) {
    if (!n) return Type::Error;
    if (n->kind == "literal") return literalType(n->text);
    if (n->kind == "id") {
        const SymbolInfo* info = useVariable(n);
        return info ? info->type : Type::Error;
    }
    if (n->kind == "unary") return checkUnary(n);
    if (n->kind == "to_text") return checkToText(n);
    if (n->kind == "builtin") return checkBuiltin(n);
    if (n->kind == "binary") return checkBinary(n);
    if (n->kind == "index") {
        const SymbolInfo* info = useArray(n);
        bool ok = checkIndex(n->children.at(0), n->text);
        if (n->children.size() > 1) ok = checkIndex(n->children[1], n->text) && ok;
        if (!info || !ok || !flattenIndex(n, info, 0, 1)) return Type::Error;
        return info->type;
    }
    if (n->kind == "length") {
        const SymbolInfo* info = useArray(n);
        if (!info) return Type::Error;
        if (info->length < 0) {                       // a parameter: its hidden argument a.length
            n->kind = "id";
            n->text += ".length";
            return checkExpr(n);
        }
        // a.length is a constant (the number of rows of a 2D array)
        n->tacName = std::to_string(info->dims == 2 ? info->length / info->cols : info->length);
        return Type::Int;
    }
    if (n->kind == "row_length") {                    // m[i].length
        const SymbolInfo* info = useArray(n);
        checkIndex(n->children.at(0), n->text);
        if (!info) return Type::Error;
        if (info->dims != 2) {
            semanticError(n->line, "invalid expression: '" + n->text + "' is not a 2D array, so " + n->text +
                                   "[i] has no length");
            return Type::Error;
        }
        freeTree(n->children[0]);
        n->children.clear();
        if (info->cols < 0) {                         // a parameter: its hidden argument m.cols
            n->kind = "id";
            n->text += ".cols";
            return checkExpr(n);
        }
        n->kind = "length";
        n->tacName = std::to_string(info->cols);
        return Type::Int;
    }
    if (n->kind == "ternary") return checkTernary(n);
    if (n->kind == "cast") return checkCast(n);
    if (n->kind == "incdec") return checkIncDec(n);
    if (n->kind == "call") {
        Type t = checkCall(n);
        if (t == Type::Void) {
            semanticError(n->line, "invalid expression: void method '" + n->text + "' does not return a value");
            return Type::Error;
        }
        return t;
    }
    if (n->kind == "read") {   // a decl/assign with a read as its whole value never gets here
        semanticError(n->line, n->text + "() can only be used alone on the right of '=' "
                               "(for example: int n = " + n->text + "();)");
        return Type::Error;
    }
    return Type::Error;
}

/* Scanner sc = new Scanner(System.in); */
void checkScannerDeclaration(Node* n) {
    if (!isImported("java.util", "Scanner") && !scannerImportReported) {
        semanticError(n->line, "cannot find symbol 'Scanner': add 'import java.util.Scanner;' "
                               "(or 'import java.util.*;') at the top of the file");
        scannerImportReported = true;    // once, not for every Scanner
    }
    for (const ScannerRecord& s : scanners) {
        if (s.name == n->text) {
            semanticError(n->line, "redeclaration of Scanner '" + n->text + "' (already declared at line " +
                                   std::to_string(s.line) + ")");
            return;
        }
    }
    if (const SymbolInfo* previous = symbols.lookupCurrent(n->text)) {
        semanticError(n->line, "redeclaration of '" + n->text + "' (already declared at line " +
                               std::to_string(previous->line) + " in this scope)");
        return;
    }
    scanners.push_back(ScannerRecord{n->text, n->line});
}

/* The value of `x = sc.nextInt();`: sc must be a Scanner and the method must
 * read x's type exactly (the TAC 'read x' reads a value of x's type). Returns
 * the target type when it is correct, Type::Error otherwise. */
Type checkRead(Node* read, Type target, const std::string& variable) {
    const std::string& call = read->text;
    std::string::size_type dot = call.find('.');
    std::string scanner = call.substr(0, dot), method = call.substr(dot + 1);

    bool known = false;
    for (const ScannerRecord& s : scanners) known = known || s.name == scanner;
    if (!known) {
        if (symbols.lookup(scanner))
            semanticError(read->line, "'" + scanner + "' is a variable, not a Scanner: '" + method +
                                      "()' can only be called on a Scanner");
        else
            semanticError(read->line, "undeclared Scanner '" + scanner + "' (declare it first: Scanner " +
                                      scanner + " = new Scanner(System.in);)");
        return Type::Error;
    }
    std::string shown = call + "()";                 // the call as written
    bool charAt = !read->children.empty();           // sc.next().charAt(0)
    if (charAt) {
        shown += ".charAt(" + read->children[0]->text + ")";
        if (method != "next" || read->children[0]->text != "0") {
            semanticError(read->line, "unsupported read " + shown + ": the only charAt is " + scanner +
                                      ".next().charAt(0), which reads a char");
            return Type::Error;
        }
    }
    Type reads = charAt ? Type::Char
               : method == "nextInt" ? Type::Int : method == "nextBoolean" ? Type::Bool
               : method == "next" || method == "nextLine" ? Type::String : Type::Float;
    if (reads != target) {
        std::string right = target == Type::Int ? "nextInt()" : target == Type::Bool ? "nextBoolean()"
                          : target == Type::Char ? "next().charAt(0)" : target == Type::String ? "next()"
                          : "nextFloat()";
        semanticError(read->line, "type mismatch: " + shown + " reads " + withArticle(reads) + ", but '" +
                                  variable + "' is " + withArticle(target) + " (use " + scanner + "." + right + ")");
        return Type::Error;
    }
    return target;
}

void checkCondition(Node* condition, const std::string& keyword, int line) {
    Type t = checkExpr(condition);
    if (t != Type::Error && t != Type::Bool)
        semanticError(line, "type mismatch: " + keyword + " condition must be boolean, got " + typeName(t));
}

/* Picks the name used in TAC. All variables share one flat namespace in TAC,
 * so a variable whose name was already used by an earlier declaration (for
 * example one that shadows an outer variable) becomes name@scope. '@' cannot
 * appear in a source identifier, so the new name never clashes. */
std::string chooseTacName(const std::string& name, int scopeId) {
    for (const SymbolRecord& r : history)
        if (r.name == name) return name + "@" + std::to_string(scopeId);
    return name;
}

/* Declares a variable (or array) in the current scope and records it.
 * Returns its TAC name, or "" for a redeclaration (reported). */
std::string declareVariable(const std::string& name, Type type, int length, int line, bool initialized,
                            int dims = 0, int cols = 0, bool isFinal = false) {
    if (const SymbolInfo* previous = symbols.lookupCurrent(name)) {
        semanticError(line, "redeclaration of '" + name + "' (already declared at line " +
                            std::to_string(previous->line) + " in this scope)");
        return "";
    }
    std::string tacName = chooseTacName(name, symbols.currentScopeId());
    SymbolInfo info{type, line, symbols.currentScopeId(), tacName, initialized, 0, false, {}, {}};
    info.length = length;
    info.dims = dims;
    info.cols = cols;
    info.isFinal = isFinal;
    symbols.declare(name, info);
    history.push_back(SymbolRecord{name, type, symbols.currentScopeId(), symbols.depth(), line, tacName,
                                   length, false, {}, currentMethod ? currentMethod->text : "", {}, dims, cols});
    return tacName;
}

void checkStmt(Node* n);

void checkBlock(Node* block) {
    symbols.enter(nextScopeId++);
    for (Node* child : block->children) checkStmt(child);
    symbols.leave();
}

bool isArrayValue(Node* n) {
    return n->kind == "new_array" || n->kind == "array_init" || n->kind == "rows";
}

void checkDeclaration(Node* n) {
    Type type = declaredType(n->text);
    const std::string& name = n->children.at(0)->text;
    bool isFinal = n->type.find("final") != std::string::npos;
    bool isField = n->type.find("static") != std::string::npos;   // a static field starts as 0

    if (symbols.lookupCurrent(name)) {
        declareVariable(name, type, 0, n->line, false);          // reports the redeclaration
        if (n->children.size() > 1 && n->children[1]->kind != "read") checkExpr(n->children[1]);
        return;
    }

    // Declared before the initializer is checked, as in Java: in `int x = x;`
    // the right-hand x is this new, still uninitialized variable.
    n->tacName = declareVariable(name, type, 0, n->line, isField && !isFinal, 0, 0, isFinal);

    if (n->children.size() > 1) {
        Node* init = n->children[1];
        if (isArrayValue(init)) {
            semanticError(n->line, "type mismatch: cannot initialize " + typeName(type) + " variable '" + name +
                                   "' with an array (declare it as " + n->text + "[] " + name + ")");
            return;
        }
        Type value = init->kind == "read" ? checkRead(init, type, name) : checkExpr(init);
        if (value == Type::Error) return;
        long long constant;
        if (!fits(type, value, init)) {
            semanticError(n->line, "type mismatch: cannot initialize " + typeName(type) + " variable '" +
                                   name + "' with " + withArticle(value) + " value");
        } else {
            symbols.setInitialized(name);
            if (isFinal && isIntegral(type) && constantValue(init, constant)) symbols.setConstant(name, constant);
        }
    }
}

/* The values of {1, 2, 3} (one row of a 2D array) fit the element type. */
void checkArrayValues(Node* n, Node* values, const std::string& written, const std::string& name, int first) {
    Type type = declaredType(n->text);
    for (std::size_t i = 0; i < values->children.size(); ++i) {
        Type t = checkExpr(values->children[i]);
        if (t != Type::Error && !fits(type, t, values->children[i]))
            semanticError(n->line, "type mismatch: value " + std::to_string(first + i + 1) + " in the initializer of " +
                                   written + " array '" + name + "' is " + withArticle(t) + " value");
    }
}

/* int[] a = new int[5];   int[] b = {1, 2, 3};   int[][] m = new int[2][3];
 * int[][] m = {{1, 2}, {3, 4}} (stored row by row: one list of values). */
void checkArrayDeclaration(Node* n) {
    Type type = declaredType(n->text);
    const std::string& name = n->children.at(0)->text;
    int dims = n->type.find("2D") != std::string::npos ? 2 : 1;
    std::string written = n->text + (dims == 2 ? "[][]" : "[]");
    Node* init = n->children.size() > 1 ? n->children[1] : nullptr;
    long long sizes[2] = {0, 1};

    if (!init) {
        semanticError(n->line, "array '" + name + "' must be created where it is declared (for example " + written +
                               " " + name + " = new " + n->text + (dims == 2 ? "[2][3]" : "[5]") + ";)");
    } else if (init->kind == "new_array") {
        if (init->text != n->text || init->children.size() != static_cast<std::size_t>(dims))
            semanticError(n->line, "type mismatch: cannot initialize " + written + " array '" + name +
                                   "' with a new " + init->text + (init->children.size() == 2 ? "[][]" : "[]") + " array");
        for (std::size_t i = 0; i < init->children.size() && i < 2; ++i) {
            Node* size = init->children[i];
            Type sizeType = checkExpr(size);
            if (sizeType == Type::Error) continue;
            if (!isIntegral(sizeType) || !constantValue(size, sizes[i]))
                semanticError(n->line, "array size of '" + name + "' must be an integer literal or a final int "
                                       "(for example new " + n->text + "[10])");
            else if (sizes[i] <= 0)
                semanticError(n->line, "array '" + name + "' must have a positive size");
        }
    } else if (init->kind == "array_init" && dims == 1) {
        sizes[0] = static_cast<long long>(init->children.size());
        checkArrayValues(n, init, written, name, 0);
    } else if (init->kind == "rows" && dims == 2) {
        sizes[0] = static_cast<long long>(init->children.size());
        sizes[1] = static_cast<long long>(init->children[0]->children.size());
        Node* values = makeNode("array_init", "", init->line);
        bool same = true;
        for (Node* row : init->children) {
            same = same && static_cast<long long>(row->children.size()) == sizes[1];
            checkArrayValues(n, row, written, name, static_cast<int>(values->children.size()));
            values->children.insert(values->children.end(), row->children.begin(), row->children.end());
            row->children.clear();
        }
        if (!same)
            semanticError(n->line, "the rows of 2D array '" + name + "' must all have the same length "
                                   "(jagged arrays are not supported)");
        freeTree(init);
        n->children[1] = values;
    } else if (isArrayValue(init)) {
        semanticError(n->line, dims == 2 ? "2D array '" + name + "' is initialized with rows: {{1, 2}, {3, 4}}"
                                         : "array '" + name + "' is initialized with values: {1, 2, 3}");
    } else {
        Type t = checkExpr(init);
        if (t != Type::Error)
            semanticError(n->line, "array '" + name + "' must be created with new " + n->text +
                                   (dims == 2 ? "[r][c]" : "[n]") + " or {...} (assigning another array is not supported)");
    }
    long long length = sizes[0] > 0 && sizes[1] > 0 ? sizes[0] * sizes[1] : 1;
    n->tacName = declareVariable(name, type, static_cast<int>(length), n->line, true, dims,
                                 dims == 2 ? static_cast<int>(sizes[1] > 0 ? sizes[1] : 1) : 0);
}

void checkAssignment(Node* n) {
    const SymbolInfo* target = symbols.lookup(n->text);
    Node* source = n->children.at(0);
    Type value = source->kind == "read" ? Type::Error : checkExpr(source);
    if (!target) {
        reportUnknownName(n->text, n->line);
        return;
    }
    if (target->isFunction || target->length != 0) {
        semanticError(n->line, "invalid assignment: cannot assign to " +
                               std::string(target->isFunction ? "the method '" : "the whole array '") + n->text + "'" +
                               (target->isFunction ? "" : " (assign " + n->text + "[i])"));
        return;
    }
    if (source->kind == "read" && !n->type.empty()) {
        semanticError(n->line, source->text + "() can only be used alone on the right of '='");
        return;
    }
    if (source->kind == "read") value = checkRead(source, target->type, n->text);
    n->tacName = target->tacName;
    if (target->isFinal && (target->initialized || !n->type.empty()) && !notFinal(target, n->text, n->line)) return;
    if (value == Type::Error) return;
    if (!n->type.empty()) {                          // x op= v
        if (!target->initialized)
            semanticError(n->line, "variable '" + n->text + "' might not have been initialized");
        else
            checkCompound(n, target->type, value, "variable '" + n->text + "'");
        return;
    }
    if (!fits(target->type, value, source))
        semanticError(n->line, "invalid assignment: cannot assign " + withArticle(value) + " value to " +
                               typeName(target->type) + " variable '" + n->text + "'");
    else
        symbols.setInitialized(n->text);
}

/* a[i] = v */
void checkElementAssignment(Node* n) {
    const SymbolInfo* target = useArray(n);
    bool ok = checkIndex(n->children.at(0), n->text);
    if (n->children.size() > 2) ok = checkIndex(n->children[2], n->text) && ok;
    Node* source = n->children.at(1);
    if (source->kind == "read") {
        if (!n->type.empty())
            semanticError(n->line, source->text + "() can only be used alone on the right of '='");
        else if (target)
            checkRead(source, target->type, n->text + "[...]");
        if (target && ok) flattenIndex(n, target, 0, 2);
        return;
    }
    Type value = checkExpr(source);
    if (!target || !ok || !flattenIndex(n, target, 0, 2) || value == Type::Error) return;
    if (!n->type.empty()) {                          // a[i] op= v
        checkCompound(n, target->type, value, "element of array '" + n->text + "'");
        return;
    }
    if (!fits(target->type, value, source))
        semanticError(n->line, "invalid assignment: cannot assign " + withArticle(value) + " value to an element of " +
                               typeName(target->type) + "[] array '" + n->text + "'");
}

void checkIncrement(Node* n) {
    std::string op = n->kind == "inc" ? "++" : "--";
    if (!n->children.empty()) {                       // a[i]++, m[i][j]++
        const SymbolInfo* info = useArray(n);
        bool ok = checkIndex(n->children.at(0), n->text);
        if (n->children.size() > 1) ok = checkIndex(n->children[1], n->text) && ok;
        if (info && ok && flattenIndex(n, info, 0, 1) && !isNumeric(info->type))
            semanticError(n->line, "invalid expression: '" + op + "' needs a numeric variable, got " + typeName(info->type));
        return;
    }
    const SymbolInfo* info = useVariable(n);
    if (info && !notFinal(info, n->text, n->line)) return;
    if (info && !isNumeric(info->type))
        semanticError(n->line, "invalid expression: '" + op + "' needs a numeric variable, got " + typeName(info->type));
}

void checkIf(Node* n) {
    checkCondition(n->children.at(0), "if", n->line);

    // A variable is definitely initialized after the if only if every path
    // through it initializes the variable.
    SymbolTable before = symbols;
    checkStmt(n->children.at(1));
    SymbolTable afterThen = symbols;
    symbols = before;
    if (n->children.size() > 2) {
        checkStmt(n->children.at(2));
        SymbolTable afterElse = symbols;
        symbols = before;
        symbols.mergeInitialization(afterThen, afterElse);
    } else {
        symbols.mergeInitialization(before, afterThen);
    }
}

/* Loop bodies may run zero times, so they cannot initialize variables for
 * the code after the loop. */
void checkLoopBody(Node* body) {
    SymbolTable before = symbols;
    ++breakableDepth;
    ++loopDepth;
    checkStmt(body);
    --loopDepth;
    --breakableDepth;
    symbols = before;
}

void checkSwitch(Node* n) {
    Type selector = checkExpr(n->children.at(0));
    if (selector != Type::Error && selector != Type::Int && selector != Type::Bool && selector != Type::Char)
        semanticError(n->line, "type mismatch: switch selector must be int, char or boolean, got " + typeName(selector));

    std::vector<std::string> seen;
    bool hasDefault = false;
    SymbolTable before = symbols;
    ++breakableDepth;
    for (Node* clause : n->children.at(1)->children) {
        if (clause->kind == "case") {
            Node* label = clause->children.at(0);
            Type labelType = checkExpr(label);
            if (selector != Type::Error && labelType != selector)
                semanticError(clause->line, "type mismatch: case label " + label->text +
                                            " does not match the " + typeName(selector) + " selector");
            if (std::find(seen.begin(), seen.end(), label->text) != seen.end())
                semanticError(clause->line, "duplicate case label '" + label->text + "'");
            seen.push_back(label->text);
        } else if (hasDefault) {
            semanticError(clause->line, "duplicate default label in switch");
        } else {
            hasDefault = true;
        }
        checkBlock(clause->children.back());
    }
    --breakableDepth;
    symbols = before;
}

void checkReturn(Node* n) {
    Type value = n->children.empty() ? Type::Void : checkExpr(n->children[0]);
    if (!currentMethod) {                            // main is void
        if (value != Type::Void && value != Type::Error)
            semanticError(n->line, "main is void: 'return' cannot return a value");
        return;
    }
    Type expected = declaredType(currentMethod->type);
    const std::string& name = currentMethod->text;
    if (expected == Type::Void && value != Type::Void)
        semanticError(n->line, "void method '" + name + "' cannot return a value");
    else if (expected != Type::Void && value == Type::Void)
        semanticError(n->line, "method '" + name + "' must return " + withArticle(expected) + " value");
    else if (value != Type::Error && value != Type::Void && !isAssignable(expected, value))
        semanticError(n->line, "type mismatch: method '" + name + "' returns " + typeName(expected) +
                               ", got " + withArticle(value) + " value");
}

/* Can execution run past the end of this statement? (Java's rule, simplified:
 * a return, a block ending in one, or an if-else whose branches both end in
 * one cannot.) */
bool canCompleteNormally(Node* n) {
    if (!n) return true;
    if (n->kind == "return") return false;
    if (n->kind == "block") return n->children.empty() || canCompleteNormally(n->children.back());
    if (n->kind == "if" && n->children.size() > 2)
        return canCompleteNormally(n->children[1]) || canCompleteNormally(n->children[2]);
    if (n->kind == "while" && n->children[0]->kind == "literal" && n->children[0]->text == "true")
        return false;                                // while (true) { ... }: leaves only by return
    return true;
}

/* int[][] -> int, with dims 2 */
std::string baseType(std::string type, int& dims) {
    dims = 0;
    while (type.size() > 2 && type.compare(type.size() - 2, 2, "[]") == 0) {
        type.resize(type.size() - 2);
        ++dims;
    }
    return type;
}

/* A method body: its own scope with the parameters, seeing only the methods. */
void checkMethod(Node* n) {
    if (currentMethod || symbols.depth() > 0) {
        semanticError(n->line, "method '" + n->text + "' must be defined at the top level of the class");
        return;
    }
    SymbolTable outer = symbols;
    int outerBreakable = breakableDepth, outerLoops = loopDepth;
    symbols = methodTable;
    breakableDepth = loopDepth = 0;
    currentMethod = n;
    symbols.enter(nextScopeId++);
    // An array parameter a is followed by its hidden length a.length (and a 2D
    // array's row length m.cols), which every call passes along.
    std::vector<Node*> params;
    for (Node* param : n->children.at(0)->children) {
        params.push_back(param);
        int dims = 0;
        std::string type = baseType(param->text, dims);
        const std::string& name = param->children.at(0)->text;
        if (dims == 0) {
            param->tacName = declareVariable(name, declaredType(type), 0, param->line, true);
            continue;
        }
        param->tacName = declareVariable(name, declaredType(type), -1, param->line, true, dims, dims == 2 ? -1 : 0);
        for (const char* hidden : {".length", ".cols"}) {
            if (std::string(hidden) == ".cols" && dims != 2) continue;
            Node* h = makeNode("param", "int", param->line, makeNode("id", (name + hidden).c_str(), param->line));
            h->tacName = declareVariable(name + hidden, Type::Int, 0, param->line, true);
            params.push_back(h);
        }
    }
    n->children.at(0)->children = params;
    Node* body = n->children.at(1);
    for (Node* statement : body->children) checkStmt(statement);
    if (declaredType(n->type) != Type::Void && canCompleteNormally(body))
        semanticError(n->line, "missing return statement in method '" + n->text + "'");
    symbols.leave();
    currentMethod = nullptr;
    breakableDepth = outerBreakable;
    loopDepth = outerLoops;
    symbols = outer;
}

/* for (int x : a) body. Only here is the length of a known, so the node is
 * rewritten in place into the index loop it stands for, then checked as one:
 *   for (int x.i = 0; x.i < length; x.i++) { int x = a[x.i]; body }
 * ('.' cannot appear in a Java variable name, so x.i never clashes with the
 * program's, and unlike '#' it is allowed in an assembly symbol).
 * Returns false (after an error) when a is not an array. */
bool lowerForEach(Node* n) {
    const std::string& array = n->children.at(1)->text;
    const SymbolInfo* info = symbols.lookup(array);
    if (!info) {
        reportUnknownName(array, n->line);
        return false;
    }
    if (info->isFunction || info->length == 0) {
        semanticError(n->line, "invalid statement: for (... : " + array + ") needs an array, but '" +
                               array + "' is not an array");
        return false;
    }
    if (info->dims == 2 || n->text.find('[') != std::string::npos) {
        semanticError(n->line, "invalid statement: for (... : " + array + ") is only supported over a "
                               "one-dimensional array (use m[i][j] with two index loops)");
        return false;
    }
    int l = n->line;
    Node* bound = info->length < 0 ? makeNode("id", (array + ".length").c_str(), l)
                                   : makeNode("literal", std::to_string(info->length).c_str(), l);
    std::string index = n->children[0]->text + ".i";
    Node* element = makeNode("decl", n->text.c_str(), l, n->children[0],
                             makeNode("index", array.c_str(), l, makeNode("id", index.c_str(), l)));
    Node* body = makeNode("block", "", l, element, n->children[2]);
    freeTree(n->children[1]);
    n->kind = "for";
    n->text = "";
    n->children = {
        makeNode("decl", "int", l, makeNode("id", index.c_str(), l), makeNode("literal", "0", l)),
        makeNode("binary", "<", l, makeNode("id", index.c_str(), l), bound),
        makeNode("inc", index.c_str(), l),
        body,
    };
    return true;
}

void checkStmt(Node* n) {
    if (!n) return;                                // a statement dropped by error recovery
    const std::string& k = n->kind;

    if (k == "block") {
        checkBlock(n);
    } else if (k == "group") {                     // int a, b;  x = y = 0: no scope of its own
        for (Node* child : n->children) checkStmt(child);
    } else if (k == "print_newline") {
        // System.out.println(); prints an empty line
    } else if (k == "decl") {
        checkDeclaration(n);
    } else if (k == "array_decl") {
        checkArrayDeclaration(n);
    } else if (k == "assign") {
        checkAssignment(n);
    } else if (k == "assign_index") {
        checkElementAssignment(n);
    } else if (k == "inc" || k == "dec") {
        checkIncrement(n);
    } else if (k == "print") {
        checkExpr(n->children.at(0));
    } else if (k == "print_out") {
        // System.out.print(x): the type picks the TAC (a char or boolean prints as text).
        n->type = typeName(checkExpr(n->children.at(0)));
    } else if (k == "scanner_close") {
        bool known = false;
        for (const ScannerRecord& s : scanners) known = known || s.name == n->text;
        if (!known)
            semanticError(n->line, "'" + n->text + "' is not a Scanner: close() can only be called on a Scanner");
    } else if (k == "scanner") {
        checkScannerDeclaration(n);
    } else if (k == "if") {
        checkIf(n);
    } else if (k == "while") {
        checkCondition(n->children.at(0), "while", n->line);
        checkLoopBody(n->children.at(1));
    } else if (k == "for_each") {
        if (lowerForEach(n)) checkStmt(n);      // now an ordinary 'for'
    } else if (k == "for") {
        // for (init; condition; update) body - the header has its own scope.
        symbols.enter(nextScopeId++);
        checkStmt(n->children[0]);
        if (n->children[1]) checkCondition(n->children[1], "for", n->line);
        SymbolTable before = symbols;
        ++breakableDepth;
        ++loopDepth;
        checkStmt(n->children[3]);
        --loopDepth;
        --breakableDepth;
        checkStmt(n->children[2]);
        symbols = before;
        symbols.leave();
    } else if (k == "do_while") {
        // The body always runs once, so its initializations count afterwards.
        ++breakableDepth;
        ++loopDepth;
        checkStmt(n->children.at(0));
        --loopDepth;
        --breakableDepth;
        checkCondition(n->children.at(1), "do-while", n->line);
    } else if (k == "switch") {
        checkSwitch(n);
    } else if (k == "break") {
        if (breakableDepth == 0) semanticError(n->line, "break is only valid inside a loop or switch");
    } else if (k == "continue") {
        if (loopDepth == 0) semanticError(n->line, "continue is only valid inside a loop");
    } else if (k == "method") {
        checkMethod(n);
    } else if (k == "call_stmt") {
        checkCall(n->children.at(0));               // a void method may be called as a statement
    } else if (k == "return") {
        checkReturn(n);
    }
}

/* Every method of the program: in the class (after main's body) or, in the
 * bare form, among the top-level statements. */
std::vector<Node*> programMethods(Node* root) {
    std::vector<Node*> methods;
    for (std::size_t i = 1; i < root->children.size(); ++i) methods.push_back(root->children[i]);
    for (Node* statement : root->children[0]->children)
        if (statement && statement->kind == "method") methods.push_back(statement);
    return methods;
}

/* static int count;  static final int MAX = 10, MIN = 0; */
bool isField(Node* s) {
    if (s && s->kind == "group" && !s->children.empty()) s = s->children[0];
    return s && (s->kind == "decl" || s->kind == "array_decl") && s->type.find("static") != std::string::npos;
}

}  // namespace

int analyze(Node* root) {
    symbols = SymbolTable();
    methodTable = SymbolTable();
    errorCount = 0;
    breakableDepth = 0;
    loopDepth = 0;
    nextScopeId = 1;
    currentMethod = nullptr;
    history.clear();
    scanners.clear();
    scannerImportReported = false;
    if (!root || root->children.empty()) return 0;

    // Methods are declared first, so any method can call any other (and itself).
    for (Node* m : programMethods(root)) {
        if (const SymbolInfo* previous = methodTable.lookupCurrent(m->text)) {
            semanticError(m->line, "redefinition of method '" + m->text + "' (first defined at line " +
                                   std::to_string(previous->line) + ")");
            continue;
        }
        int returnDims;
        SymbolInfo info{declaredType(baseType(m->type, returnDims)), m->line, 0, m->text, true, 0, true, {}, {}};
        if (returnDims > 0)
            semanticError(m->line, "method '" + m->text + "' cannot return an array (not supported)");
        info.isFunction = true;
        std::vector<Type> params;
        std::vector<int> dims;
        for (Node* param : m->children.at(0)->children) {
            int d;
            params.push_back(declaredType(baseType(param->text, d)));
            dims.push_back(d);
        }
        info.params = params;
        info.paramDims = dims;
        methodTable.declare(m->text, info);
        symbols.declare(m->text, info);
        history.push_back(SymbolRecord{m->text, info.type, 0, 0, m->line, m->text, 0, true, params, "", dims});
    }

    // Static fields come first in main's body: checked first, they are seen by
    // every method; main's own variables then get a scope of their own, so
    // one may hide a field, as in Java.
    Node* mainBody = root->children[0];
    std::size_t fields = 0;
    while (fields < mainBody->children.size() && isField(mainBody->children[fields])) ++fields;
    for (std::size_t i = 0; i < fields; ++i) checkStmt(mainBody->children[i]);
    if (fields > 0) methodTable = symbols;

    // The program's statement list (main's body) is the global scope (scope 0).
    // Methods written above main are checked first, so the messages come out
    // in line order.
    int mainLine = root->children[0]->line;
    for (std::size_t i = 1; i < root->children.size(); ++i)
        if (root->children[i]->line < mainLine) checkMethod(root->children[i]);
    if (fields > 0) symbols.enter(nextScopeId++);
    for (std::size_t i = fields; i < mainBody->children.size(); ++i) checkStmt(mainBody->children[i]);
    if (fields > 0) symbols.leave();
    for (std::size_t i = 1; i < root->children.size(); ++i)
        if (root->children[i]->line >= mainLine) checkMethod(root->children[i]);
    return errorCount;
}

std::vector<DeclaredName> declaredVariables() {
    std::vector<DeclaredName> names;
    for (const SymbolRecord& r : history)
        names.push_back(DeclaredName{r.tacName, r.isFunction && r.type == Type::Void ? Type::Int : r.type,
                                     r.length, r.isFunction, r.function});
    return names;
}

std::string symbolTableReport() {
    // int, an array int[5], or a method int(int,float)
    std::vector<std::string> types;
    std::size_t width = 9;
    for (const SymbolRecord& r : history) {
        std::string t = typeName(r.type);
        if (r.length < 0) t += r.dims == 2 ? "[][]" : "[]";                      // a parameter
        else if (r.dims == 2) t += "[" + std::to_string(r.length / r.cols) + "][" + std::to_string(r.cols) + "]";
        else if (r.length > 0) t += "[" + std::to_string(r.length) + "]";
        if (r.isFunction) {
            t += "(";
            for (std::size_t i = 0; i < r.params.size(); ++i)
                t += (i ? "," : "") + typeName(r.params[i]) +
                     (i < r.paramDims.size() && r.paramDims[i] == 2 ? "[][]" : i < r.paramDims.size() && r.paramDims[i] ? "[]" : "");
            t += ")";
        }
        width = std::max(width, t.size() + 2);
        types.push_back(t);
    }
    std::ostringstream out;
    out << std::left << std::setw(16) << "Name" << std::setw(width) << "Type" << std::setw(7) << "Scope"
        << std::setw(7) << "Depth" << std::setw(7) << "Line" << "TAC name\n";
    out << std::setw(16) << "----" << std::setw(width) << "----" << std::setw(7) << "-----"
        << std::setw(7) << "-----" << std::setw(7) << "----" << "--------\n";
    for (std::size_t i = 0; i < history.size(); ++i) {
        const SymbolRecord& r = history[i];
        out << std::setw(16) << r.name << std::setw(width) << types[i] << std::setw(7) << r.scopeId
            << std::setw(7) << r.depth << std::setw(7) << r.line << r.tacName << '\n';
    }
    return out.str();
}
