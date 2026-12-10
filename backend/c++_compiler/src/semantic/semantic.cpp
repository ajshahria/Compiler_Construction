// semantic.cpp - rules the grammar cannot express:
//   undeclared variable, redeclaration, scope violation, type mismatch,
//   invalid assignment, invalid operands, conditions, break/continue outside loops,
//   switch rules, cout/cin without <iostream>.
// int -> float widening is allowed, and char <-> int <-> long long (a char is a small integer);
// every other mixing is an error. Like C++, a number used as a condition (if (n), !n, a && b)
// means "is not zero"; a cast (int)x, int(x) or static_cast<int>(x) converts between numbers,
// and x += e converts its result to x's type. A const variable cannot be changed; a const int
// with a known value can size an array.
//
// Beyond the manual: char, char arrays and string. A char array is used whole only in
// cin >> s and cout << s; 'char s[10] = "hi"' must fit (with its '\0'); string needs
// #include <string>; string + string/char joins the text and string == / != compares it;
// to_string(n) turns an int, float, char or bool into a string (needs #include <string>).
//
// Bonus (manual section 14):
//   arrays    - a positive size and at most that many initial values; an array is only
//               used with an int index; a variable or function cannot be indexed; a 2D array
//               m[r][c] is used as m[i][j] and stored row by row (element i * c + j)
//   functions - defined at the top level; a call names a function with one argument of a
//               fitting type per parameter (fewer when the last ones have default values);
//               a void function is not a value; return matches the function's type; main
//               cannot be called. Every function is known before the program is checked, so
//               functions can call each other (and themselves); a prototype may come first.
//               An array parameter takes a whole array of the same type, a reference
//               parameter (int& x) a variable or an element of the same type. Functions may
//               share a name when their parameters differ (overloading): a call picks the
//               one whose parameters fit its arguments best.
#include "semantic.h"
#include "diagnostics.h"
#include "headers.h"
#include <map>
#include <set>
#include <sstream>

static SymbolTable* table;
static int errors;
static int loopDepth;      // how many loops we are inside (for 'continue')
static int switchDepth;    // how many switches we are inside (for 'break')
static FunctionNode* currentFunction;   // the function being checked (NULL: main or top level)
static std::map<std::string, std::vector<std::string> > overloads;   // function name -> its symbols (f, f#2, ...)
static std::map<std::string, std::vector<Node*> > defaults;          // function symbol -> default value per parameter
static std::set<std::string> defined;                                // function symbols that have a body

static void err(int line, const std::string& msg) {
    errors++;
    reportError(PH_SEMANTIC, line, msg);
}

// int -> float widening; a char, an int and a long long convert to each other (a char is a small integer).
static bool canAssign(Type to, Type from) {
    if (to == from) return true;
    if (to == TY_FLOAT) return isInteger(from);
    return isInteger(to) && isInteger(from);
}

static bool isLiteral(Node* n) { return n->kind == NodeKind::StrLit || n->kind == NodeKind::CharLit; }

// An array (length > 0) or an array parameter (length -1).
static bool isArray(const Symbol* s) { return !s->isFunction && s->length != 0; }

static bool isIncDec(const std::string& op) { return op == "++x" || op == "--x" || op == "x++" || op == "x--"; }

// A bool, or a number used as one (true when it is not zero).
static bool isTruthValue(Type t) { return t == TY_BOOL || isNumeric(t); }

// Find a variable; report "scope violation" or "undeclared" if it is not visible.
static Symbol* resolve(const std::string& name, int line) {
    Symbol* s = table->lookup(name);
    if (s) return s;
    if (Symbol* c = table->findClosed(name)) {
        std::ostringstream m;
        m << "scope violation: '" << name << "' was declared in an inner block (line "
          << c->line << ") and is not visible here";
        err(line, m.str());
    } else {
        err(line, "undeclared variable '" + name + "'");
    }
    return NULL;
}

static Type checkExpr(Node* n);
static void checkStmt(Node* n);

// A number used as a condition means "is not zero": n becomes n != 0.
static Node* toBool(Node* n) {
    if (n->type == TY_BOOL || !isNumeric(n->type)) return n;
    IntLitNode* zero = new IntLitNode(0, n->line);
    zero->type = TY_INT;
    Node* b = new BinaryNode("!=", n, zero, n->line);
    b->type = TY_BOOL;
    return b;
}

// The value of a constant int expression: literals, const ints with a known value, and + - * / %.
// 'consts' (when given) holds the known const ints instead of the symbol table.
static bool constValue(Node* n, long long& v, const std::map<std::string, long long>* consts = NULL) {
    long long a, b;
    switch (n->kind) {
        case NodeKind::IntLit:  v = static_cast<IntLitNode*>(n)->value; return true;
        case NodeKind::CharLit: v = static_cast<CharLitNode*>(n)->value; return true;
        case NodeKind::Ident: {
            const std::string& name = static_cast<IdentNode*>(n)->name;
            if (consts) {
                std::map<std::string, long long>::const_iterator it = consts->find(name);
                if (it == consts->end()) return false;
                v = it->second;
                return true;
            }
            Symbol* s = table->lookup(name);
            if (!s || !s->hasValue) return false;
            v = s->value;
            return true;
        }
        case NodeKind::Unary: {
            UnaryNode* u = static_cast<UnaryNode*>(n);
            if (u->op != "-" || !constValue(u->operand, a, consts)) return false;
            v = -a;
            return true;
        }
        case NodeKind::Binary: {
            BinaryNode* x = static_cast<BinaryNode*>(n);
            if (!constValue(x->left, a, consts) || !constValue(x->right, b, consts)) return false;
            if (x->op == "+") v = a + b;
            else if (x->op == "-") v = a - b;
            else if (x->op == "*") v = a * b;
            else if ((x->op == "/" || x->op == "%") && b != 0) v = x->op == "/" ? a / b : a % b;
            else return false;
            return true;
        }
        default:
            return false;
    }
}

static Type checkBinary(BinaryNode* b) {
    Type l = checkExpr(b->left);
    Type r = checkExpr(b->right);
    if (l == TY_ERROR || r == TY_ERROR) return TY_ERROR;   // already reported, avoid cascades
    const std::string& op = b->op;

    if (op == "+" && (l == TY_STRING || r == TY_STRING)) {    // joins text
        bool ok = (l == TY_STRING || l == TY_CHAR) && (r == TY_STRING || r == TY_CHAR);
        if (!ok) {
            err(b->line, std::string("invalid operands to '+': ") + typeName(l) + " and " +
                typeName(r) + " (a string joins only a string or a char)");
            return TY_ERROR;
        }
        if (isLiteral(b->left) && isLiteral(b->right)) {
            err(b->line, "cannot join two literals with '+': make one of them a string variable");
            return TY_ERROR;
        }
        return TY_STRING;
    }
    if (op == "+" || op == "-" || op == "*" || op == "/") {
        if (!isNumeric(l) || !isNumeric(r)) {
            err(b->line, "invalid operands to '" + op + "': " + typeName(l) + " and " +
                typeName(r) + " (arithmetic needs int or float)");
            return TY_ERROR;
        }
        return (l == TY_FLOAT || r == TY_FLOAT) ? TY_FLOAT : intResult(l, r);
    }
    if (op == "%") {
        if (!isInteger(l) || !isInteger(r)) {
            err(b->line, std::string("invalid operands to '%': ") + typeName(l) + " and " +
                typeName(r) + " ('%' needs two int operands)");
            return TY_ERROR;
        }
        return intResult(l, r);
    }
    if (op == "&" || op == "|" || op == "^" || op == "<<" || op == ">>") {
        if (!isInteger(l) || !isInteger(r)) {
            err(b->line, "invalid operands to '" + op + "': " + typeName(l) + " and " +
                typeName(r) + " (bitwise operators need int operands)");
            return TY_ERROR;
        }
        if (op == "<<" || op == ">>") return l == TY_LONG ? TY_LONG : TY_INT;   // the left side's type
        return intResult(l, r);
    }
    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
        if (!isNumeric(l) || !isNumeric(r)) {
            err(b->line, "invalid operands to '" + op + "': " + typeName(l) + " and " +
                typeName(r) + " (relational needs int or float)");
            return TY_ERROR;
        }
        return TY_BOOL;
    }
    if (op == "==" || op == "!=") {
        bool ok = (isNumeric(l) && isNumeric(r)) || (l == TY_BOOL && r == TY_BOOL) ||
                  (l == TY_STRING && r == TY_STRING);
        if (!ok) {
            err(b->line, "invalid operands to '" + op + "': cannot compare " + typeName(l) +
                " with " + typeName(r));
            return TY_ERROR;
        }
        return TY_BOOL;
    }
    // && and ||: a number counts as true when it is not zero
    if (!isTruthValue(l) || !isTruthValue(r)) {
        err(b->line, "invalid operands to '" + op + "': " + typeName(l) + " and " +
            typeName(r) + " (logical operators need bool or number operands)");
        return TY_ERROR;
    }
    b->left = toBool(b->left);
    b->right = toBool(b->right);
    return TY_BOOL;
}

// The index of a[i] must be an int.
static void checkIndex(Node* index, const std::string& array) {
    Type t = checkExpr(index);
    if (t != TY_ERROR && t != TY_INT && t != TY_LONG)
        err(index->line, "array index of '" + array + "' must be int, found " + typeName(t));
}

// a[i]: returns the array's symbol, or NULL after reporting an error.
static Symbol* resolveArray(const std::string& name, int line) {
    Symbol* s = resolve(name, line);
    if (!s) return NULL;
    if (!isArray(s)) {
        err(line, "'" + name + "' is not an array and cannot be indexed");
        return NULL;
    }
    return s;
}

// a[i] or m[i][j]: checks the indexes and turns m[i][j] into one element number, i * cols + j.
static Symbol* checkElement(const std::string& name, Node*& index, Node*& index2, int line) {
    Symbol* s = resolveArray(name, line);
    checkIndex(index, name);
    if (index2) checkIndex(index2, name);
    if (!s) return NULL;
    if (s->cols > 0 && !index2) {
        err(line, "'" + name + "' is a 2D array: write " + name + "[i][j]");
        return NULL;
    }
    if (s->cols == 0 && index2) {
        err(line, "'" + name + "' is not a 2D array: write " + name + "[i]");
        return NULL;
    }
    if (index2) {
        IntLitNode* cols = new IntLitNode(s->cols, line);
        cols->type = TY_INT;
        Node* row = new BinaryNode("*", index, cols, line);
        row->type = TY_INT;
        index = new BinaryNode("+", row, index2, line);
        index->type = TY_INT;
        index2 = NULL;
    }
    return s;
}

// What a call argument is: a whole array, a variable or element (it can be passed by reference), or a value.
struct Arg {
    Type t;
    bool array, lvalue, isConst;
    long cols;
};

static Arg checkArg(Node* a) {
    Arg r;
    r.array = r.lvalue = r.isConst = false;
    r.cols = 0;
    if (a->kind == NodeKind::Ident) {
        IdentNode* id = static_cast<IdentNode*>(a);
        Symbol* s = table->lookup(id->name);
        if (s && isArray(s)) {
            id->uname = s->uname;
            id->type = s->type;
            r.t = s->type; r.array = true; r.cols = s->cols; r.isConst = s->isConst;
            return r;
        }
    }
    r.t = checkExpr(a);
    if (a->kind == NodeKind::Ident || a->kind == NodeKind::Index) {
        const std::string& name = a->kind == NodeKind::Ident ? static_cast<IdentNode*>(a)->name
                                                             : static_cast<IndexNode*>(a)->name;
        Symbol* s = table->lookup(name);
        r.lvalue = true;
        r.isConst = s && s->isConst;
    }
    return r;
}

static std::string argText(const Arg& a) {
    std::ostringstream t;
    t << typeName(a.t);
    if (a.array) { t << "[]"; if (a.cols) t << "[" << a.cols << "]"; }
    return t.str();
}

// How well argument i fits parameter i of f: -1 not at all, 0 by conversion, 1 by promotion
// (char -> int), 2 exactly.
static int fit(const Symbol* f, size_t i, const Arg& a) {
    Type p = f->params[i];
    int kind = f->paramKinds[i];
    if (kind == PARAM_ARRAY) return a.array && a.t == p && a.cols == f->paramCols[i] ? 2 : -1;
    if (a.array) return -1;
    if (kind == PARAM_REF) return a.lvalue && !a.isConst && a.t == p ? 2 : -1;
    if (a.t == p) return 2;
    if (!canAssign(p, a.t)) return -1;
    return a.t == TY_CHAR && p == TY_INT ? 1 : 0;
}

static std::string paramText(const Symbol* f, size_t i) {
    std::ostringstream t;
    t << typeName(f->params[i]);
    if (f->paramKinds[i] == PARAM_ARRAY) { t << "[]"; if (f->paramCols[i]) t << "[" << f->paramCols[i] << "]"; }
    return t.str();
}

// The reason argument i does not fit the only function with this name.
static void reportArg(const CallNode* c, const Symbol* f, size_t i, const Arg& a) {
    std::ostringstream m;
    m << "argument " << i + 1 << " of '" << c->name << "' ";
    int kind = f->paramKinds[i];
    if (kind == PARAM_ARRAY)
        m << "must be an array " << paramText(f, i) << ", found " << argText(a);
    else if (kind == PARAM_REF && !a.array && !a.lvalue)
        m << "must be a variable: it is passed by reference (" << typeName(f->params[i]) << "&)";
    else if (kind == PARAM_REF && !a.array && a.isConst)
        m << "is const and cannot be passed by reference (" << typeName(f->params[i]) << "&)";
    else if (kind == PARAM_REF)
        m << "must be " << typeName(f->params[i]) << " (it is passed by reference), found " << argText(a);
    else
        m << "must be " << typeName(f->params[i]) << ", found " << argText(a);
    err(c->line, m.str());
}

// f(a, b): picks the function (among overloads) whose parameters fit the arguments best and adds
// the default values of missing arguments. Returns the return type (TY_VOID for a void
// function), or TY_ERROR.
static Type checkCall(CallNode* c) {
    std::vector<Arg> args;
    bool argError = false;
    for (size_t i = 0; i < c->args.size(); i++) {
        args.push_back(checkArg(c->args[i]));
        if (args.back().t == TY_ERROR) argError = true;
    }
    Symbol* s = table->lookup(c->name);
    if (s && !s->isFunction) {
        err(c->line, "'" + c->name + "' is not a function and cannot be called");
        return TY_ERROR;
    }
    if (!s && (c->name == "max" || c->name == "min" || c->name == "abs" || c->name == "fabs" || c->name == "sqrt")) {
        size_t want = c->name == "max" || c->name == "min" ? 2 : 1;      // the library's max, abs, sqrt
        if (argError) return TY_ERROR;
        std::string shown = c->name + "(";
        for (size_t i = 0; i < args.size(); i++) shown += std::string(i ? ", " : "") + typeName(args[i].t);
        shown += ")";
        bool ok = args.size() == want;
        for (size_t i = 0; ok && i < args.size(); i++) ok = !args[i].array && isNumeric(args[i].t);
        if (ok && want == 2) ok = args[0].t == args[1].t;              // max(int, double) does not compile
        if (!ok) {
            err(c->line, "no matching function for call to '" + shown + "'" +
                (want == 2 ? " (both arguments must have the same type)" : ""));
            return TY_ERROR;
        }
        c->label = "#" + c->name;
        if (c->name == "sqrt" || c->name == "fabs") return TY_FLOAT;
        if (c->name == "abs") return args[0].t == TY_CHAR ? TY_INT : args[0].t;
        return args[0].t;
    }
    std::vector<Symbol*> cands;
    std::map<std::string, std::vector<std::string> >::iterator ov = overloads.find(c->name);
    if (ov != overloads.end())
        for (size_t k = 0; k < ov->second.size(); k++)
            if (Symbol* f = table->lookup(ov->second[k])) cands.push_back(f);
    if (cands.empty()) {
        err(c->line, "undeclared function '" + c->name + "'");
        return TY_ERROR;
    }
    if (argError) return cands.size() == 1 ? cands[0]->type : TY_ERROR;   // already reported

    Symbol* best = NULL;
    if (cands.size() == 1) {
        best = cands[0];
        if (args.size() < best->required || args.size() > best->params.size()) {
            std::ostringstream m;
            m << "function '" << c->name << "' takes ";
            if (best->required < best->params.size()) m << best->required << " to ";
            m << best->params.size() << " argument(s) but " << args.size() << " were given";
            err(c->line, m.str());
            return best->type;
        }
        bool bad = false;
        for (size_t i = 0; i < args.size(); i++)
            if (fit(best, i, args[i]) < 0) { reportArg(c, best, i, args[i]); bad = true; }
        if (bad) return best->type;
    } else {
        std::vector<Symbol*> viable;
        for (size_t k = 0; k < cands.size(); k++) {
            Symbol* f = cands[k];
            bool ok = args.size() >= f->required && args.size() <= f->params.size();
            for (size_t i = 0; ok && i < args.size(); i++) ok = fit(f, i, args[i]) >= 0;
            if (ok) viable.push_back(f);
        }
        std::string call = c->name + "(";
        for (size_t i = 0; i < args.size(); i++) call += (i ? ", " : "") + argText(args[i]);
        call += ")";
        if (viable.empty()) {
            err(c->line, "no matching function for call to '" + call + "'");
            return TY_ERROR;
        }
        // the best one fits every argument at least as well as each other one, and one argument better
        for (size_t k = 0; k < viable.size() && !best; k++) {
            bool beatsAll = true;
            for (size_t o = 0; o < viable.size() && beatsAll; o++) {
                if (o == k) continue;
                bool better = false, worse = false;
                for (size_t i = 0; i < args.size(); i++) {
                    int a = fit(viable[k], i, args[i]), b = fit(viable[o], i, args[i]);
                    if (a > b) better = true;
                    if (a < b) worse = true;
                }
                beatsAll = better && !worse;
            }
            if (beatsAll) best = viable[k];
        }
        if (!best) {
            err(c->line, "call of overloaded '" + call + "' is ambiguous");
            return TY_ERROR;
        }
    }
    if (!defined.count(best->name))
        err(c->line, "undefined reference to '" + c->name + "': it is declared but never defined");
    c->label = best->name;
    const std::vector<Node*>& defs = defaults[best->name];
    for (size_t i = c->args.size(); i < best->params.size() && i < defs.size(); i++) c->args.push_back(defs[i]);
    return best->type;
}

// ++x, x--, ++a[i], ...: the operand is a number variable or element that is not const.
static Type checkIncDec(UnaryNode* u) {
    Node* v = u->operand;
    Type t = checkExpr(v);
    if (t == TY_ERROR) return TY_ERROR;
    const std::string& name = v->kind == NodeKind::Ident ? static_cast<IdentNode*>(v)->name
                                                         : static_cast<IndexNode*>(v)->name;
    std::string op = u->op[0] == 'x' ? u->op.substr(1) : u->op.substr(0, 2);
    Symbol* s = table->lookup(name);
    if (s && s->isConst) {
        err(u->line, "invalid assignment: '" + name + "' is const and cannot be changed");
        return TY_ERROR;
    }
    if (!isNumeric(t)) {
        err(u->line, "invalid operand to '" + op + "': " + typeName(t) + " (needs int or float)");
        return TY_ERROR;
    }
    return t;
}

// sizeof x: the size in bytes - an int 4, a double 8, a char 1, a string 32, int a[10] 40.
static Type checkSizeof(UnaryNode* u) {
    Node* e = u->operand;
    if (e->kind == NodeKind::Ident) {                 // a whole array
        Symbol* s = table->lookup(static_cast<IdentNode*>(e)->name);
        if (s && isArray(s)) {
            if (s->length < 0) {
                err(u->line, "sizeof an array parameter gives the size of a pointer, not of the array: "
                             "pass the length as another parameter");
                return TY_ERROR;
            }
            u->size = s->length * s->size;
            return TY_INT;
        }
    }
    if (e->kind == NodeKind::Index && !static_cast<IndexNode*>(e)->index2) {   // m[0]: one row of a 2D array
        IndexNode* x = static_cast<IndexNode*>(e);
        Symbol* s = table->lookup(x->name);
        if (s && isArray(s) && s->cols > 0) {
            checkIndex(x->index, x->name);
            u->size = s->cols * s->size;
            return TY_INT;
        }
    }
    Type t = checkExpr(e);
    if (t == TY_ERROR) return TY_ERROR;
    if (e->kind == NodeKind::Ident || e->kind == NodeKind::Index) {
        Symbol* s = table->lookup(e->kind == NodeKind::Ident ? static_cast<IdentNode*>(e)->name
                                                             : static_cast<IndexNode*>(e)->name);
        if (s) { u->size = s->size; return TY_INT; }
    }
    u->size = t == TY_CHAR || t == TY_BOOL ? 1 : t == TY_INT ? 4 : t == TY_STRING ? 32 : 8;
    return TY_INT;
}

static Type checkExpr(Node* n) {
    Type t = TY_ERROR;
    switch (n->kind) {
        case NodeKind::IntLit:   t = static_cast<IntLitNode*>(n)->isLong ? TY_LONG : TY_INT; break;
        case NodeKind::FloatLit: t = TY_FLOAT; break;
        case NodeKind::BoolLit:  t = TY_BOOL;  break;
        case NodeKind::CharLit:  t = TY_CHAR;  break;
        case NodeKind::StrLit:   t = TY_STRING; break;
        case NodeKind::Ident: {
            IdentNode* id = static_cast<IdentNode*>(n);
            Symbol* s = resolve(id->name, id->line);
            if (!s) break;
            if (s->isFunction)
                err(id->line, "function '" + id->name + "' used without a call: write " + id->name + "(...)");
            else if (isArray(s) && s->type == TY_CHAR)
                err(id->line, "char array '" + id->name + "' is used whole only in cin >> and cout <<: write " +
                    id->name + "[i] for one character");
            else if (isArray(s))
                err(id->line, "array '" + id->name + "' used without an index: write " + id->name + "[i]");
            else { id->uname = s->uname; t = s->type; }
            break;
        }
        case NodeKind::Index: {
            IndexNode* x = static_cast<IndexNode*>(n);
            Symbol* str = table->lookup(x->name);
            if (str && !str->isFunction && !isArray(str) && str->type == TY_STRING && !x->index2) {   // s[i]
                checkIndex(x->index, x->name);
                x->uname = str->uname;
                x->text = true;
                t = TY_CHAR;
                break;
            }
            Symbol* s = checkElement(x->name, x->index, x->index2, x->line);
            if (s) { x->uname = s->uname; t = s->type; }
            break;
        }
        case NodeKind::Call: {
            CallNode* c = static_cast<CallNode*>(n);
            t = checkCall(c);
            if (t == TY_VOID) {
                err(c->line, "void function '" + c->name + "' does not return a value");
                t = TY_ERROR;
            }
            break;
        }
        case NodeKind::Unary: {
            UnaryNode* u = static_cast<UnaryNode*>(n);
            if (u->op == "sizeof") { t = checkSizeof(u); break; }
            if (isIncDec(u->op)) { t = checkIncDec(u); break; }
            Type o = checkExpr(u->operand);
            if (o == TY_ERROR) break;
            if (u->castTo != TY_ERROR) {        // (int)x: between numbers (and bool)
                Type to = u->castTo;
                bool ok = isTruthValue(to) ? isTruthValue(o) : (to == TY_STRING && o == TY_STRING);
                if (!ok) err(u->line, std::string("invalid cast from ") + typeName(o) + " to " + typeName(to));
                else t = to;
            } else if (u->op == "len") {             // s.length() / s.size()
                if (o != TY_STRING) err(u->line, std::string("invalid use of .length(): ") + typeName(o) + " is not a string");
                else t = TY_INT;
            } else if (u->op == "to_string") {         // std::to_string(n): the number as text
                if (!hasHeader("string")) err(u->line, "'to_string' is not declared: add #include <string>");
                else if (!isNumeric(o) && o != TY_BOOL)
                    err(u->line, std::string("invalid argument to 'to_string': ") + typeName(o) + " (needs a number)");
                else t = TY_STRING;
            } else if (u->op == "!") {
                if (!isTruthValue(o)) err(u->line, std::string("invalid operand to '!': ") + typeName(o) + " (needs bool or a number)");
                else { u->operand = toBool(u->operand); t = TY_BOOL; }
            } else if (u->op == "~") {
                if (!isInteger(o)) err(u->line, std::string("invalid operand to '~': ") + typeName(o) + " (needs int)");
                else t = o == TY_LONG ? TY_LONG : TY_INT;
            } else {
                if (!isNumeric(o)) err(u->line, std::string("invalid operand to unary '-': ") + typeName(o) + " (needs int or float)");
                else t = o == TY_CHAR ? TY_INT : o;
            }
            break;
        }
        case NodeKind::Ternary: {               // c ? a : b
            TernaryNode* q = static_cast<TernaryNode*>(n);
            Type c = checkExpr(q->cond);
            if (c != TY_ERROR && !isTruthValue(c))
                err(q->line, std::string("condition of '?:' must be bool or a number, found ") + typeName(c));
            else q->cond = toBool(q->cond);
            Type a = checkExpr(q->a), b = checkExpr(q->b);
            if (a == TY_ERROR || b == TY_ERROR) break;
            if (a == b) t = a;
            else if (isNumeric(a) && isNumeric(b)) t = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : intResult(a, b);
            else err(q->line, std::string("the two values of '?:' must have the same type, found ") + typeName(a) +
                     " and " + typeName(b));
            break;
        }
        case NodeKind::Binary:
            t = checkBinary(static_cast<BinaryNode*>(n));
            break;
        default:
            break;
    }
    n->type = t;
    return t;
}

// A condition is a bool, or a number (true when it is not zero).
static void checkCondition(Node*& cond, const char* what) {
    Type t = checkExpr(cond);
    if (t == TY_ERROR) return;
    if (isTruthValue(t)) cond = toBool(cond);
    else err(cond->line, std::string("condition of '") + what + "' must be bool or a number, found " + typeName(t));
}

static void checkList(BlockNode* b) {
    for (size_t i = 0; i < b->stmts.size(); i++) checkStmt(b->stmts[i]);
}

static void checkIostream(int line, const char* what) {
    if (!hasHeader("iostream"))
        err(line, std::string("'") + what + "' is not declared: add #include <iostream>");
}

// The type 'string' needs #include <string>.
static void checkStringHeader(Type t, int line) {
    if (t == TY_STRING && !hasHeader("string"))
        err(line, "'string' is not declared: add #include <string>");
}

// cin >> s / cout << s with s a char array: the whole text. Returns true when 'n' is one.
static bool wholeCharArray(Node* n) {
    if (n->kind != NodeKind::Ident) return false;
    IdentNode* id = static_cast<IdentNode*>(n);
    Symbol* s = table->lookup(id->name);
    if (!s || !isArray(s) || s->type != TY_CHAR) return false;
    id->uname = s->uname;
    id->type = TY_CHAR;
    id->whole = true;
    return true;
}

// The facts about a variable that the symbol table keeps besides its name and type.
static Symbol info(long length, long cols, int size, bool isConst) {
    Symbol s;
    s.length = length;
    s.cols = cols;
    s.size = size;
    s.isConst = isConst;
    return s;
}

// Declares a variable or array in the current scope (reports a redeclaration).
static Symbol* declare(const std::string& name, Type type, int line, Symbol extra) {
    if (currentFunction) extra.function = currentFunction->name;   // saved around recursive calls
    Symbol *existing = NULL, *created = NULL;
    if (!table->insert(name, type, line, &existing, &created, extra)) {
        std::ostringstream m;
        m << "redeclaration of '" << name << "' in the same scope (first declared at line "
          << existing->line << ")";
        err(line, m.str());
        return NULL;
    }
    return created;
}

// int a[N]: N must be a const int with a known value. Returns the size, -1 for a bad one, 0 after an error.
static long dimension(const std::string& name, int line) {
    Symbol* s = resolve(name, line);
    if (!s) return 0;
    if (!s->hasValue) {
        err(line, "array size '" + name + "' must be a constant: declare it as 'const int " + name + " = ...;'");
        return 0;
    }
    return s->value > 0 ? (long)s->value : -1;
}

// What an assignment may store: a compound one (x += e) converts any number to x's type.
static bool fits(Type to, Type from, bool compound) {
    return canAssign(to, from) || (compound && isNumeric(to) && isNumeric(from));
}

static void checkVarDecl(VarDeclNode* d) {
    checkStringHeader(d->declType, d->line);
    if (d->length == 0) {           // a variable
        // Check the initializer first: 'int x = x;' must not see the new x.
        Type it = d->init ? checkExpr(d->init) : TY_ERROR;
        if (d->isConst && !d->init)
            err(d->line, "const variable '" + d->name + "' must be initialized");
        Symbol extra = info(0, 0, d->size, d->isConst);
        long long v;
        if (d->isConst && isInteger(d->declType) && d->init && constValue(d->init, v)) {
            extra.hasValue = true;
            extra.value = v;
        }
        if (Symbol* s = declare(d->name, d->declType, d->line, extra)) d->uname = s->uname;
        if (d->init && it != TY_ERROR && !canAssign(d->declType, it))
            err(d->line, std::string("type mismatch: cannot initialize ") + typeName(d->declType) +
                " '" + d->name + "' with a value of type " + typeName(it));
        return;
    }
    // an array: first the sizes written as const ints
    if (!d->lengthName.empty()) {
        long n = dimension(d->lengthName, d->line);
        d->length = n != 0 ? n : 1;
    }
    bool matrix = d->cols != 0 || !d->colsName.empty();
    if (!d->colsName.empty()) {
        long n = dimension(d->colsName, d->line);
        d->cols = n != 0 ? n : 1;
    }
    if (d->hasText) {               // char s[10] = "hi";
        if (d->declType != TY_CHAR)
            err(d->line, "only a char array can be initialized with a string: '" + d->name + "' is " +
                typeName(d->declType));
        else if (d->length > 0 && (long)d->text.size() + 1 > d->length) {
            std::ostringstream m;
            m << "string \"" << d->text << "\" is too long for char array '" << d->name << "' (size "
              << d->length << ", needs " << d->text.size() + 1 << " with the ending '\\0')";
            err(d->line, m.str());
        }
    }
    for (size_t i = 0; i < d->initList.size(); i++) {
        Type it = checkExpr(d->initList[i]);
        if (it != TY_ERROR && !canAssign(d->declType, it)) {
            std::ostringstream m;
            m << "type mismatch: value " << i + 1 << " of array '" << d->name << "' is "
              << typeName(it) << ", expected " << typeName(d->declType);
            err(d->line, m.str());
        }
    }
    if (d->isConst && d->initList.empty() && !d->hasText)
        err(d->line, "const array '" + d->name + "' must be initialized");
    if (d->length < 0 || d->cols < 0) {
        err(d->line, "array '" + d->name + "' must have a positive size");
        d->length = 1;
        d->cols = matrix ? 1 : 0;
    } else if (matrix) {            // rows * cols elements, stored row by row
        long rows = d->length;
        std::ostringstream m;
        if ((long)d->rowSizes.size() > rows)
            m << "too many rows for array '" << d->name << "' (" << rows << " rows, " << d->rowSizes.size() << " given)";
        for (size_t r = 0; r < d->rowSizes.size() && m.str().empty(); r++) {
            if (d->rowSizes[r] > d->cols)
                m << "too many values in row " << r + 1 << " of array '" << d->name << "' (" << d->cols
                  << " columns, " << d->rowSizes[r] << " values)";
            for (long k = 0; k < d->rowSizes[r]; k++) d->initPos.push_back((long)r * d->cols + k);
        }
        if (d->rowSizes.empty() && (long)d->initList.size() > rows * d->cols)
            m << "too many values for array '" << d->name << "' (size " << rows * d->cols << ", "
              << d->initList.size() << " values)";
        if (!m.str().empty()) { err(d->line, m.str()); d->initPos.clear(); d->initList.clear(); }
        d->length = rows * d->cols;
    } else if ((long)d->initList.size() > d->length) {
        std::ostringstream m;
        m << "too many values for array '" << d->name << "' (size " << d->length << ", "
          << d->initList.size() << " values)";
        err(d->line, m.str());
    }
    if (Symbol* s = declare(d->name, d->declType, d->line, info(d->length, d->cols, d->size, d->isConst)))
        d->uname = s->uname;
}

static void checkFunction(FunctionNode* f) {
    if (!f->body) return;          // a prototype: checked against its definition up front
    if (currentFunction || f->label.empty()) {   // inside a block or another function
        err(f->line, "function '" + f->name + "' must be defined at the top level");
        return;
    }
    int outerLoops = loopDepth, outerSwitches = switchDepth;
    loopDepth = switchDepth = 0;
    currentFunction = f;
    table->enterScope();       // the parameters and the body share one scope
    checkStringHeader(f->retType, f->line);
    for (size_t i = 0; i < f->params.size(); i++) {
        Param& p = f->params[i];
        checkStringHeader(p.type, p.line);
        if (p.name.empty()) continue;           // an unnamed parameter: not used
        Symbol* s = declare(p.name, p.type, p.line, info(p.kind == PARAM_ARRAY ? -1 : 0, p.cols, p.size, p.isConst));
        if (s) p.uname = s->uname;
    }
    checkList(f->body);
    table->exitScope();
    currentFunction = NULL;
    loopDepth = outerLoops;
    switchDepth = outerSwitches;
}

static void checkReturn(ReturnNode* r) {
    Type t = r->value ? checkExpr(r->value) : TY_VOID;
    if (!currentFunction) {     // main: an int (or bool) status
        if (t != TY_ERROR && t != TY_VOID && !isInteger(t) && t != TY_BOOL)
            err(r->line, std::string("return value must be int, found ") + typeName(t));
        return;
    }
    const std::string& name = currentFunction->name;
    Type want = currentFunction->retType;
    if (want == TY_VOID && t != TY_VOID)
        err(r->line, "void function '" + name + "' cannot return a value");
    else if (want != TY_VOID && t == TY_VOID)
        err(r->line, "function '" + name + "' must return a value of type " + typeName(want));
    else if (t != TY_ERROR && t != TY_VOID && !canAssign(want, t))
        err(r->line, "function '" + name + "' returns " + typeName(want) + ", found " + typeName(t));
}

// for (int x : arr) body: builds the index loop described in ast.h (NULL if arr is not an array).
static Node* lowerForEach(ForEachNode* f) {
    Symbol* s = resolve(f->array, f->line);
    if (!s) return NULL;
    if (!isArray(s)) {
        err(f->line, "range-based for needs an array: '" + f->array + "' is not an array");
        return NULL;
    }
    if (s->length < 0) {
        err(f->line, "range-based for needs an array: the parameter '" + f->array +
                     "' does not know its length (pass the length and use an index loop)");
        return NULL;
    }
    if (s->cols > 0) {
        err(f->line, "range-based for over the 2D array '" + f->array + "' is not supported: use index loops");
        return NULL;
    }
    int l = f->line;
    std::string idx = f->var + "#i";            // '#' keeps it apart from the program's names
    BlockNode* body = new BlockNode(NodeKind::Block, l);
    VarDeclNode* x = new VarDeclNode(f->varType, f->var, new IndexNode(f->array, new IdentNode(idx, l), l), l);
    x->isConst = f->isConst;
    body->stmts.push_back(x);
    body->stmts.push_back(f->body);
    BlockNode* loop = new BlockNode(NodeKind::Block, l);
    loop->stmts.push_back(new VarDeclNode(TY_INT, idx, new IntLitNode(0, l), l));
    loop->stmts.push_back(new WhileNode(new BinaryNode("<", new IdentNode(idx, l), new IntLitNode(s->length, l), l),
                                        body, l,
                                        new AssignNode(idx, new BinaryNode("+", new IdentNode(idx, l),
                                                                           new IntLitNode(1, l), l), l)));
    return loop;
}

static void checkAssign(AssignNode* a) {
    // a[i] += e and a[i]++ read the element they write: that read shares the index (worked out once)
    IndexNode* self = NULL;
    if (a->index && a->value->kind == NodeKind::Binary) {
        Node* left = static_cast<BinaryNode*>(a->value)->left;
        if (left->kind == NodeKind::Index && static_cast<IndexNode*>(left)->index == a->index)
            self = static_cast<IndexNode*>(left);
    }
    Type vt = checkExpr(a->value);
    Symbol* s;
    Symbol* str = a->index && !a->index2 ? table->lookup(a->name) : NULL;
    if (str && !str->isFunction && !isArray(str) && str->type == TY_STRING) {   // s[i] = c
        checkIndex(a->index, a->name);
        if (self) self->index = a->index;
        a->uname = str->uname;
        a->type = TY_CHAR;
        a->text = true;
        if (str->isConst)
            err(a->line, "invalid assignment: '" + a->name + "' is const and cannot be changed");
        else if (vt != TY_ERROR && !fits(TY_CHAR, vt, a->compound))
            err(a->line, std::string("invalid assignment: cannot assign ") + typeName(vt) +
                " to a character of string '" + a->name + "'");
        return;
    }
    if (a->index) {             // a[i] = e
        s = checkElement(a->name, a->index, a->index2, a->line);
        if (!s) return;
        if (self) self->index = a->index;
        a->uname = s->uname;
        a->type = s->type;
        if (s->isConst)
            err(a->line, "invalid assignment: '" + a->name + "' is const and cannot be changed");
        else if (vt != TY_ERROR && !fits(s->type, vt, a->compound))
            err(a->line, std::string("invalid assignment: cannot assign ") + typeName(vt) +
                " to an element of " + typeName(s->type) + " array '" + a->name + "'");
        return;
    }
    s = resolve(a->name, a->line);
    if (!s) return;
    if (s->isFunction || isArray(s)) {
        err(a->line, std::string("invalid assignment: cannot assign to the ") +
            (s->isFunction ? "function '" : "whole array '") + a->name + "'");
        return;
    }
    a->uname = s->uname;
    a->type = s->type;
    if (s->isConst)
        err(a->line, "invalid assignment: '" + a->name + "' is const and cannot be changed");
    else if (vt != TY_ERROR && !fits(s->type, vt, a->compound))
        err(a->line, std::string("invalid assignment: cannot assign ") + typeName(vt) +
            " to " + typeName(s->type) + " variable '" + a->name + "'");
}

static void checkCin(CinNode* c) {
    checkIostream(c->line, "cin");
    for (size_t i = 0; i < c->vars.size(); i++) {
        Node* v = c->vars[i];
        if (v->kind == NodeKind::Index) {      // cin >> a[i]
            IndexNode* x = static_cast<IndexNode*>(v);
            checkExpr(x);
            Symbol* s = table->lookup(x->name);
            if (x->type != TY_ERROR && s && s->isConst)
                err(x->line, "cin cannot read into const array '" + x->name + "'");
            continue;
        }
        if (wholeCharArray(v)) continue;      // cin >> name (a char array)
        IdentNode* id = static_cast<IdentNode*>(v);
        Symbol* s = resolve(id->name, id->line);
        if (s && (s->isFunction || isArray(s)))
            err(id->line, "cin cannot read into " + std::string(s->isFunction ? "function '" : "array '") +
                id->name + "'" + (s->isFunction ? "" : ": read one element, " + id->name + "[i]"));
        else if (s && s->isConst)
            err(id->line, "cin cannot read into const variable '" + id->name + "'");
        else if (s) { id->uname = s->uname; id->type = s->type; }
    }
}

static void checkStmt(Node* n) {
    if (!n) return;
    switch (n->kind) {
        case NodeKind::Block:
            table->enterScope();
            checkList(static_cast<BlockNode*>(n));
            table->exitScope();
            break;
        case NodeKind::DeclGroup:       // 'int a, b;' - no scope of its own
            checkList(static_cast<BlockNode*>(n));
            break;
        case NodeKind::VarDecl:
            checkVarDecl(static_cast<VarDeclNode*>(n));
            break;
        case NodeKind::Assign:
            checkAssign(static_cast<AssignNode*>(n));
            break;
        case NodeKind::If: {
            IfNode* f = static_cast<IfNode*>(n);
            checkCondition(f->cond, "if");
            checkStmt(f->thenStmt);
            checkStmt(f->elseStmt);
            break;
        }
        case NodeKind::While: {
            WhileNode* w = static_cast<WhileNode*>(n);
            checkCondition(w->cond, "while");
            loopDepth++;
            checkStmt(w->body);
            loopDepth--;
            checkStmt(w->step);
            break;
        }
        case NodeKind::ForEach: {
            ForEachNode* f = static_cast<ForEachNode*>(n);
            f->lowered = lowerForEach(f);
            checkStmt(f->lowered);
            break;
        }
        case NodeKind::DoWhile: {
            DoWhileNode* d = static_cast<DoWhileNode*>(n);
            loopDepth++;
            checkStmt(d->body);
            loopDepth--;
            checkCondition(d->cond, "do-while");
            break;
        }
        case NodeKind::Break:
            if (loopDepth == 0 && switchDepth == 0)
                err(n->line, "'break' statement not within a loop or switch");
            break;
        case NodeKind::Continue:
            if (loopDepth == 0)
                err(n->line, "'continue' statement not within a loop");
            break;
        case NodeKind::Return:
            checkReturn(static_cast<ReturnNode*>(n));
            break;
        case NodeKind::Switch: {
            SwitchNode* s = static_cast<SwitchNode*>(n);
            Type t = checkExpr(s->expr);
            if (t != TY_ERROR && !isInteger(t))
                err(s->line, std::string("switch expression must be int or char, found ") + typeName(t));
            table->enterScope();            // the whole switch body is one scope
            switchDepth++;
            std::set<long> seen;
            bool hasDefault = false;
            for (size_t i = 0; i < s->cases.size(); i++) {
                SwitchCase& c = s->cases[i];
                if (c.isDefault) {
                    if (hasDefault) err(c.line, "duplicate 'default' label in switch");
                    hasDefault = true;
                } else if (!seen.insert(c.value).second) {
                    std::ostringstream m;
                    m << "duplicate case value " << c.value << " in switch";
                    err(c.line, m.str());
                }
                checkList(c.body);
            }
            switchDepth--;
            table->exitScope();
            break;
        }
        case NodeKind::Print:
            checkExpr(static_cast<PrintNode*>(n)->expr);
            break;
        case NodeKind::Cout: {
            CoutNode* c = static_cast<CoutNode*>(n);
            checkIostream(c->line, "cout");
            for (size_t i = 0; i < c->items.size(); i++) {
                if (c->items[i].kind == 0 && !wholeCharArray(c->items[i].expr)) checkExpr(c->items[i].expr);
            }
            break;
        }
        case NodeKind::Cin:
            checkCin(static_cast<CinNode*>(n));
            break;
        case NodeKind::Call:            // f(x); - a void function may be called as a statement
            checkCall(static_cast<CallNode*>(n));
            break;
        case NodeKind::Function:
            checkFunction(static_cast<FunctionNode*>(n));
            break;
        default:
            break;
    }
}

// const ints declared at the top level so far (they can size array parameters such as int m[][N]).
static void noteConsts(Node* s, std::map<std::string, long long>& consts) {
    if (s->kind == NodeKind::DeclGroup) {
        BlockNode* g = static_cast<BlockNode*>(s);
        for (size_t i = 0; i < g->stmts.size(); i++) noteConsts(g->stmts[i], consts);
        return;
    }
    if (s->kind != NodeKind::VarDecl) return;
    VarDeclNode* d = static_cast<VarDeclNode*>(s);
    long long v;
    if (d->isConst && d->length == 0 && isInteger(d->declType) && d->init && constValue(d->init, v, &consts))
        consts[d->name] = v;
}

static bool sameParams(const Symbol* s, const FunctionNode* f) {
    if (s->params.size() != f->params.size()) return false;
    for (size_t i = 0; i < f->params.size(); i++)
        if (s->params[i] != f->params[i].type || s->paramKinds[i] != f->params[i].kind ||
            s->paramCols[i] != f->params[i].cols)
            return false;
    return true;
}

// The default values of f's parameters (NULL where there is none): literals that fit, and only
// at the end of the list. Sets *required to the number of parameters without one.
static std::vector<Node*> checkDefaults(FunctionNode* f, size_t* required) {
    std::vector<Node*> defs(f->params.size(), (Node*)NULL);
    *required = f->params.size();
    bool seen = false;
    for (size_t k = 0; k < f->params.size(); k++) {
        Param& p = f->params[k];
        if (!p.defaultValue) {
            if (seen) err(p.line, "parameter " + p.name + " of '" + f->name +
                                  "' needs a default value: it comes after a parameter that has one");
            continue;
        }
        Node* v = p.defaultValue;
        bool negated = v->kind == NodeKind::Unary && static_cast<UnaryNode*>(v)->op == "-";
        Node* lit = negated ? static_cast<UnaryNode*>(v)->operand : v;
        bool literal = lit->kind == NodeKind::IntLit || lit->kind == NodeKind::FloatLit ||
                       (!negated && (lit->kind == NodeKind::CharLit || lit->kind == NodeKind::BoolLit ||
                                     lit->kind == NodeKind::StrLit));
        if (!literal) {
            err(p.line, "default value of parameter " + p.name + " must be a literal (a number, char, bool or string)");
            continue;
        }
        Type t = checkExpr(v);
        if (!canAssign(p.type, t))
            err(p.line, std::string("default value of parameter ") + p.name + " must be " + typeName(p.type) +
                ", found " + typeName(t));
        defs[k] = v;
        if (!seen) *required = k;
        seen = true;
    }
    return defs;
}

// Every function at the top level is entered in the global scope first. A prototype and its
// definition share one symbol; a function with the name of another but different parameters
// is an overload, entered as f#2, f#3, ...
static void declareFunctions(BlockNode* program) {
    std::map<std::string, long long> consts;
    for (size_t i = 0; i < program->stmts.size(); i++) {
        Node* s = program->stmts[i];
        if (!s) continue;
        noteConsts(s, consts);
        if (s->kind != NodeKind::Function) continue;
        FunctionNode* f = static_cast<FunctionNode*>(s);
        if (f->name == "main") {
            err(f->line, "'main' must be written as 'int main()'");
            continue;
        }
        Symbol extra;
        extra.isFunction = true;
        for (size_t k = 0; k < f->params.size(); k++) {
            Param& p = f->params[k];
            if (!p.colsName.empty()) {          // int m[][N]
                std::map<std::string, long long>::iterator c = consts.find(p.colsName);
                bool ok = c != consts.end() && c->second > 0;
                if (!ok)
                    err(p.line, "array size '" + p.colsName + "' must be a constant: declare it as 'const int " +
                        p.colsName + " = ...;' before the function");
                p.cols = ok ? (long)c->second : 1;
            }
            extra.params.push_back(p.type);
            extra.paramKinds.push_back(p.kind);
            extra.paramCols.push_back(p.cols);
        }
        size_t required;
        std::vector<Node*> defs = checkDefaults(f, &required);
        extra.required = required;
        bool hasDefaults = required < f->params.size();

        std::vector<std::string>& keys = overloads[f->name];
        Symbol* same = NULL;
        for (size_t k = 0; k < keys.size() && !same; k++) {
            Symbol* o = table->lookup(keys[k]);
            if (o && sameParams(o, f)) same = o;
        }
        if (same) {                             // declared before (a prototype)
            f->label = same->name;
            std::ostringstream m;
            if (same->type != f->retType)
                m << "conflicting declaration of '" << f->name << "': it was declared at line " << same->line
                  << " returning " << typeName(same->type);
            else if (f->body && defined.count(same->name))
                m << "redefinition of '" << f->name << "' (first declared at line " << same->line << ")";
            else if (hasDefaults && same->required < same->params.size())
                m << "default values of '" << f->name << "' are given twice: write them only in its first declaration";
            if (!m.str().empty()) { err(f->line, m.str()); continue; }
            if (f->body) defined.insert(same->name);
            if (hasDefaults) { defaults[same->name] = defs; same->required = required; }
            continue;
        }
        std::ostringstream key;
        key << f->name;
        if (!keys.empty()) key << "#" << keys.size() + 1;
        Symbol *existing = NULL, *created = NULL;
        if (!table->insert(key.str(), f->retType, f->line, &existing, &created, extra)) {
            std::ostringstream m;
            m << "redefinition of '" << f->name << "' (first declared at line " << existing->line << ")";
            err(f->line, m.str());
            continue;
        }
        keys.push_back(key.str());
        f->label = key.str();
        if (f->body) defined.insert(key.str());
        defaults[key.str()] = defs;
    }
}

int analyze(BlockNode* program, SymbolTable& symtab) {
    table = &symtab;
    errors = 0;
    loopDepth = 0;
    switchDepth = 0;
    currentFunction = NULL;
    overloads.clear();
    defaults.clear();
    defined.clear();
    declareFunctions(program);
    checkList(program);   // the program itself is the global scope (already open)
    return errors;
}
