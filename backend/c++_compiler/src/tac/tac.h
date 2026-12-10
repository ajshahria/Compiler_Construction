// tac.h - Phase 4: Three Address Code (intermediate representation).
// Each instruction has one operator and at most two operands plus a result.
#ifndef TAC_H
#define TAC_H

#include <ostream>
#include <string>
#include <vector>
#include "ast.h"
#include "symbol_table.h"

enum class Op {
    Assign,        // result = a
    Add, Sub, Mul, Div, Mod,
    Lt, Gt, Le, Ge, Eq, Ne,
    And, Or,       // bool operands
    BitAnd, BitOr, BitXor, Shl, Shr,   // & | ^ << >> on ints
    Not, Neg,      // unary
    BitNot,        // result = ~a
    ToString,      // result = to_string a   (beyond the manual: a number as text)
    IntToFloat,    // result = (float) a
    Cast,          // result = (int) a   (to the type ty: int, char or long long; a float is truncated)
    Label,         // label:
    Goto,          // goto label
    IfFalse,       // ifFalse a goto label
    Print,         // print a        (the manual's print: value + newline)
    Out,           // out a          (cout << a, no newline)
    OutStr,        // outs "text"    (cout << "text"; text kept in 'label')
    OutNl,         // outnl          (cout << endl)
    Read,          // read x         (cin >> x)
    // bonus: arrays (the index counts elements) and functions
    Load,          // result = a[b]  (result: array element type; a: the array)
    Store,         // result[a] = b  (result: the array)
    ReadElem,      // read result[a] (cin >> a[i])
    Func,          // func f:        (label = f) start of a function: skipped when reached
    Formal,        // formal x       the next argument of the call goes into x
    Return,        // return a       (a may be None) leave the function
    EndFunc,       // endfunc        end of the function (returns without a value)
    Param,         // param a        pass an argument
    ParamRef,      // param &result  or  param &result[a]   pass a variable or element by reference
    ParamArr,      // param result[] pass a whole array (the function uses the caller's array)
    Call,          // result = call f n   (result may be None; label = f, argc = n)
    // beyond the manual: char arrays (a string with ty TY_STRING: result = a + b joins text)
    ReadStr,       // reads result   (cin >> s, s a char array: one word, ended by '\0')
    OutArr,        // outsa a        (cout << s, s a char array: up to its '\0')
    // the library: result = sqrt a, abs a, max a b, min a b; s.length(): result = len s; s[i]: result = s[i]
    Sqrt, Abs, Max, Min, StrLen, CharAt,
    SetChar        // result[a] = b  (s[i] = c: one character of string result)
};

struct Operand {
    enum Kind { None, Var, Temp, IntC, FloatC, BoolC, CharC, StrC } kind;
    std::string name;      // Var / Temp name; StrC: the text
    long long iv;          // IntC value (ty TY_LONG for a long long), 0/1 for BoolC, the code for CharC
    double fv;             // FloatC value
    Type ty;
    Operand() : kind(None), iv(0), fv(0), ty(TY_INT) {}
    // A string constant is never folded or propagated, so it does not count here.
    bool isConst() const { return kind == IntC || kind == FloatC || kind == BoolC || kind == CharC; }
    bool isName() const { return kind == Var || kind == Temp; }
    static Operand var(const std::string& n, Type t);
    static Operand temp(const std::string& n, Type t);
    static Operand intc(long long v, Type t = TY_INT);
    static Operand floatc(double v);
    static Operand boolc(bool v);
    static Operand charc(long long v);
    static Operand strc(const std::string& text);
};

struct Instr {
    Op op;
    Operand result, a, b;
    Type ty;               // type the operation works on (operand type after conversion)
    std::string label;     // Label / Goto / IfFalse target; Func / Call: the function (its TAC name)
    int argc;              // Call: number of arguments
    Instr() : op(Op::Assign), ty(TY_INT), argc(0) {}
};

struct TacProgram {
    std::vector<Instr> code;
    std::vector<Symbol> vars;   // declared variables (for the data section)
};

TacProgram generateTAC(BlockNode* program, const SymbolTable& table);

std::string operandStr(const Operand& o);
std::string instrStr(const Instr& i);
void printTAC(const TacProgram& p, std::ostream& os);

#endif
