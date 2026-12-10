// symbol_table.h - Phase 3 helper: nested-scope symbol table.
// A stack of scopes; each scope maps name -> Symbol. Entering a block pushes
// a scope, leaving pops it, so a variable declared in a block is invisible after it.
#ifndef SYMBOL_TABLE_H
#define SYMBOL_TABLE_H

#include <map>
#include <ostream>
#include <string>
#include <vector>
#include "types.h"

struct Symbol {
    std::string name;
    std::string uname;   // unique name used in TAC (x, x_1, ... for shadowing)
    Type type;
    int scopeId;         // unique id of the scope it belongs to (0 = global)
    int line;            // line declared
    long length;         // arrays (bonus): number of elements (-1: an array parameter); 0 for a variable
    long cols;           // 2D arrays: elements per row; 0 otherwise
    int size;            // bytes of one element (sizeof)
    bool isConst;        // const: cannot be assigned
    bool hasValue;       // a const int whose value is known (it can size an array)
    long long value;
    bool isFunction;     // functions (bonus): type is the return type
    std::vector<Type> params;   // functions: parameter types
    std::vector<int> paramKinds;    // functions: PARAM_VALUE, PARAM_ARRAY or PARAM_REF (ast.h)
    std::vector<long> paramCols;    // functions: cols of a 2D array parameter
    size_t required;            // functions: parameters without a default value
    std::string function;       // the function (other than main) whose local this is, or ""
    Symbol() : type(TY_INT), scopeId(0), line(0), length(0), cols(0), size(4), isConst(false),
               hasValue(false), value(0), isFunction(false), required(0) {}
};

class SymbolTable {
public:
    SymbolTable();
    void enterScope();
    void exitScope();
    // Returns false (and the existing symbol in *existing) if already declared in the current scope.
    bool insert(const std::string& name, Type type, int line, Symbol** existing, Symbol** created);
    // The same for an array, a function or a function's local: the extra fields are copied from 'extra'.
    bool insert(const std::string& name, Type type, int line, Symbol** existing, Symbol** created,
                const Symbol& extra);
    Symbol* lookup(const std::string& name);          // searches all open scopes, innermost first
    // A symbol that was declared in a scope that is now closed (for "scope violation" messages).
    Symbol* findClosed(const std::string& name);
    void dump(std::ostream& os) const;                // every symbol ever declared
    const std::vector<Symbol>& allSymbols() const { return history_; }

private:
    std::vector<std::map<std::string, Symbol> > scopes_;
    std::vector<int> scopeIds_;
    std::vector<Symbol> history_;
    std::map<std::string, int> nameCount_;
    int nextScopeId_;
};

#endif
