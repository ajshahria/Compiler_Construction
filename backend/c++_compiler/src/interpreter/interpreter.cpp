// interpreter.cpp - bonus (--run): executes the Three Address Code.
#include "interpreter.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace {

// A value. A reference parameter's slot holds 'ref' (the caller's variable) and an array
// argument holds 'arr' (the caller's array) instead of a value.
struct Val {
    Type ty;
    long long i; // int, long long, 0/1 for bool, the code of a char
    double f;    // float
    std::string s;   // string
    Val* ref;
    std::vector<Val>* arr;
    Val() : ty(TY_INT), i(0), f(0), ref(NULL), arr(NULL) {}
};

Val makeInt(long long v) { Val x; x.ty = TY_INT; x.i = (int)v; return x; }        // wraps at 32 bits like a C++ int
Val makeLong(long long v) { Val x; x.ty = TY_LONG; x.i = v; return x; }
Val makeFloat(double v) { Val x; x.ty = TY_FLOAT; x.f = v; return x; }
Val makeBool(bool v) { Val x; x.ty = TY_BOOL; x.i = v ? 1 : 0; return x; }
Val makeChar(long long v) { Val x; x.ty = TY_CHAR; x.i = (signed char)v; return x; }   // wraps like a C++ char
Val makeString(const std::string& v) { Val x; x.ty = TY_STRING; x.s = v; return x; }

double asFloat(const Val& v) { return v.ty == TY_FLOAT ? v.f : (double)v.i; }

// The text of a string or a char (a string joins either).
std::string asText(const Val& v) { return v.ty == TY_STRING ? v.s : std::string(1, (char)v.i); }

// A value stored into a variable of type t takes that type.
Val convert(const Val& v, Type t) {
    if (t == TY_STRING) return makeString(v.ty == TY_CHAR ? asText(v) : v.s);   // a new string: ""
    if (t == TY_FLOAT) return makeFloat(asFloat(v));
    if (t == TY_BOOL) return makeBool(v.ty == TY_FLOAT ? v.f != 0 : v.i != 0);
    long long n = v.ty == TY_FLOAT ? (long long)v.f : v.i;
    return t == TY_CHAR ? makeChar(n) : t == TY_LONG ? makeLong(n) : makeInt(n);
}

std::string formatFloat(double d) {
    char buf[64];
    snprintf(buf, sizeof buf, "%g", d);   // what cout prints by default
    return buf;
}

struct Frame {
    std::map<std::string, Val> vars;
    std::map<std::string, std::vector<Val> > arrays;
    std::map<std::string, std::vector<Val>*> arrayParams;   // array parameters: the caller's arrays
    std::vector<Val> args;     // the call's arguments, taken by 'formal'
    size_t nextArg;
    size_t returnPc;
    Operand result;            // where the caller wants the return value
    Frame() : nextArg(0), returnPc(0) {}
};

struct RuntimeError { std::string message; };

class Machine {
public:
    Machine(const TacProgram& p, std::istream& in, std::ostream& out) : p_(p), in_(in), out_(out) {
        for (size_t k = 0; k < p.vars.size(); k++) {
            const Symbol& s = p.vars[k];
            if (s.isFunction) continue;
            if (!s.function.empty()) locals_.insert(s.uname);
            if (s.length > 0) lengths_[s.uname] = s.length;
        }
        for (size_t k = 0; k < p.code.size(); k++) {
            if (p.code[k].op == Op::Label) labels_[p.code[k].label] = k;
            if (p.code[k].op == Op::Func) funcs_[p.code[k].label] = k;
        }
        frames_.push_back(Frame());   // main
    }

    void run() {
        const long maxSteps = 10000000;
        long steps = 0;
        size_t pc = 0;
        while (pc < p_.code.size()) {
            if (++steps > maxSteps) fail("the program ran too long (an endless loop?)");
            pc = step(pc);
        }
    }

private:
    const TacProgram& p_;
    std::istream& in_;
    std::ostream& out_;
    std::set<std::string> locals_;
    std::map<std::string, long> lengths_;
    std::map<std::string, size_t> labels_, funcs_;
    std::deque<Frame> frames_;   // a deque keeps references into older frames valid while calls go on
    Frame globals_;
    std::vector<Val> pending_;   // 'param' values waiting for the next call

    static void fail(const std::string& m) { RuntimeError e; e.message = m; throw e; }

    // Temporaries and a function's own variables live in the current frame;
    // everything else (globals and main's variables) is shared.
    Frame& home(const Operand& o) {
        if (o.kind == Operand::Temp || locals_.count(o.name)) return frames_.back();
        return globals_;
    }

    Val get(const Operand& o) {
        switch (o.kind) {
            case Operand::IntC: return o.ty == TY_LONG ? makeLong(o.iv) : makeInt(o.iv);
            case Operand::FloatC: return makeFloat(o.fv);
            case Operand::BoolC: return makeBool(o.iv != 0);
            case Operand::CharC: return makeChar(o.iv);
            case Operand::StrC: return makeString(o.name);
            case Operand::None: return Val();
            default: break;
        }
        Frame& f = home(o);
        std::map<std::string, Val>::iterator it = f.vars.find(o.name);
        if (it == f.vars.end()) return convert(makeInt(0), o.ty);   // not yet assigned: 0
        return it->second.ref ? *it->second.ref : it->second;
    }

    // Where a variable's value is kept (a reference parameter: the caller's variable).
    Val& slot(const Operand& o) {
        Frame& f = home(o);
        std::map<std::string, Val>::iterator it = f.vars.find(o.name);
        if (it == f.vars.end()) it = f.vars.insert(std::make_pair(o.name, convert(makeInt(0), o.ty))).first;
        return it->second.ref ? *it->second.ref : it->second;
    }

    void set(const Operand& o, const Val& v) { slot(o) = convert(v, o.ty); }

    std::vector<Val>& cells(const Operand& array) {
        Frame& f = home(array);
        std::map<std::string, std::vector<Val>*>::iterator p = f.arrayParams.find(array.name);
        if (p != f.arrayParams.end()) return *p->second;
        std::vector<Val>& a = f.arrays[array.name];
        if (a.empty()) a.assign(lengths_[array.name], convert(makeInt(0), array.ty));
        return a;
    }

    Val& element(const Operand& array, const Val& index) {
        std::vector<Val>& a = cells(array);
        if (index.i < 0 || index.i >= (long long)a.size()) {
            char buf[128];
            snprintf(buf, sizeof buf, "array index %ld is out of range for '%s' (size %ld)",
                     (long)index.i, array.name.c_str(), (long)a.size());
            fail(buf);
        }
        return a[index.i];
    }

    Val readWord(Type t) {
        const char* want = t == TY_FLOAT ? "a float" : t == TY_BOOL ? "a bool (true, false, 1 or 0)"
                         : t == TY_CHAR ? "a char" : t == TY_STRING ? "a word" : t == TY_LONG ? "a long long" : "an int";
        if (t == TY_CHAR) {                 // cin >> c: the next non-space character
            char c;
            if (!(in_ >> c)) fail(std::string("no more input (the program wanted ") + want + ")");
            return makeChar(c);
        }
        std::string w;
        if (!(in_ >> w)) fail(std::string("no more input (the program wanted ") + want + ")");
        if (t == TY_STRING) return makeString(w);
        const char* s = w.c_str();
        char* end = NULL;
        if (t == TY_BOOL) {
            if (w == "true" || w == "1") return makeBool(true);
            if (w == "false" || w == "0") return makeBool(false);
        } else if (t == TY_FLOAT) {
            double d = strtod(s, &end);
            if (end != s && *end == '\0') return makeFloat(d);
        } else {
            long long v = strtoll(s, &end, 10);
            if (end != s && *end == '\0') return t == TY_LONG ? makeLong(v) : makeInt(v);
        }
        fail("the input '" + w + "' is not " + want);
        return Val();
    }

    Val binary(Op op, Type ty, const Val& a, const Val& b) {
        if (op == Op::And) return makeBool(a.i && b.i);
        if (op == Op::Or) return makeBool(a.i || b.i);
        if (ty == TY_STRING) {              // s + t joins, s == t / s != t compare the text
            if (op == Op::Add) return makeString(asText(a) + asText(b));
            if (op == Op::Eq) return makeBool(asText(a) == asText(b));
            if (op == Op::Ne) return makeBool(asText(a) != asText(b));
        }
        if (ty == TY_FLOAT) {
            double x = asFloat(a), y = asFloat(b);
            switch (op) {
                case Op::Add: return makeFloat(x + y);
                case Op::Sub: return makeFloat(x - y);
                case Op::Mul: return makeFloat(x * y);
                case Op::Div: if (y == 0) fail("division by zero"); return makeFloat(x / y);
                case Op::Lt: return makeBool(x < y);
                case Op::Gt: return makeBool(x > y);
                case Op::Le: return makeBool(x <= y);
                case Op::Ge: return makeBool(x >= y);
                case Op::Eq: return makeBool(x == y);
                case Op::Ne: return makeBool(x != y);
                default: break;
            }
        }
        // integers: computed in 64 bits without overflow traps, then an int wraps at 32 bits
        long long x = a.i, y = b.i;
        unsigned long long ux = (unsigned long long)x, uy = (unsigned long long)y;
        Val (*result)(long long) = ty == TY_LONG ? makeLong : makeInt;
        switch (op) {
            case Op::Add: return result((long long)(ux + uy));
            case Op::Sub: return result((long long)(ux - uy));
            case Op::Mul: return result((long long)(ux * uy));
            case Op::Div: if (y == 0) fail("division by zero"); return result(y == -1 ? (long long)(0 - ux) : x / y);
            case Op::Mod: if (y == 0) fail("modulo by zero"); return result(y == -1 ? 0 : x % y);
            case Op::BitAnd: return result(x & y);
            case Op::BitOr:  return result(x | y);
            case Op::BitXor: return result(x ^ y);
            case Op::Shl: return result(y < 0 || y > 63 ? 0 : (long long)(ux << y));
            case Op::Shr: return result(y < 0 || y > 63 ? (x < 0 ? -1 : 0) : x >> y);
            case Op::Lt: return makeBool(x < y);
            case Op::Gt: return makeBool(x > y);
            case Op::Le: return makeBool(x <= y);
            case Op::Ge: return makeBool(x >= y);
            case Op::Eq: return makeBool(x == y);
            case Op::Ne: return makeBool(x != y);
            default: break;
        }
        fail("unknown operation");
        return Val();
    }

    void write(const Val& v, bool boolAsWord) {
        if (v.ty == TY_FLOAT) out_ << formatFloat(v.f);
        else if (v.ty == TY_CHAR) out_ << (char)v.i;
        else if (v.ty == TY_STRING) out_ << v.s;
        else if (v.ty == TY_BOOL && boolAsWord) out_ << (v.i ? "true" : "false");
        else out_ << v.i;   // cout << bool prints 1 or 0
    }

    size_t jump(const std::string& label) { return labels_[label]; }

    // Leaves the current function and gives 'value' to the caller.
    size_t leave(const Val* value) {
        Frame done = frames_.back();
        frames_.pop_back();
        if (value && done.result.kind != Operand::None) set(done.result, *value);
        return done.returnPc;
    }

    size_t step(size_t pc) {
        const Instr& in = p_.code[pc];
        switch (in.op) {
            case Op::Assign: set(in.result, get(in.a)); break;
            case Op::Add: case Op::Sub: case Op::Mul: case Op::Div: case Op::Mod:
            case Op::Lt: case Op::Gt: case Op::Le: case Op::Ge: case Op::Eq: case Op::Ne:
            case Op::And: case Op::Or:
            case Op::BitAnd: case Op::BitOr: case Op::BitXor: case Op::Shl: case Op::Shr:
                set(in.result, binary(in.op, in.ty, get(in.a), get(in.b)));
                break;
            case Op::Not: set(in.result, makeBool(!get(in.a).i)); break;
            case Op::Neg: {
                Val v = get(in.a);
                set(in.result, v.ty == TY_FLOAT ? makeFloat(-v.f) : v.ty == TY_LONG ? makeLong(0 - v.i) : makeInt(-v.i));
                break;
            }
            case Op::BitNot: {
                Val v = get(in.a);
                set(in.result, v.ty == TY_LONG ? makeLong(~v.i) : makeInt(~v.i));
                break;
            }
            case Op::Cast: set(in.result, convert(get(in.a), in.ty)); break;
            case Op::ToString: {               // like C++: a float gets six decimals ("%f")
                Val v = get(in.a);
                char buf[64];
                if (v.ty == TY_FLOAT) snprintf(buf, sizeof buf, "%f", v.f);
                else { std::ostringstream n; n << v.i; snprintf(buf, sizeof buf, "%s", n.str().c_str()); }
                set(in.result, makeString(buf));
                break;
            }
            case Op::IntToFloat: set(in.result, makeFloat(asFloat(get(in.a)))); break;
            case Op::Sqrt: set(in.result, makeFloat(std::sqrt(asFloat(get(in.a))))); break;
            case Op::Abs: {
                Val v = get(in.a);
                if (v.ty == TY_FLOAT) set(in.result, makeFloat(std::fabs(v.f)));
                else set(in.result, convert(makeLong(v.i < 0 ? 0 - v.i : v.i), in.ty));
                break;
            }
            case Op::Max:
            case Op::Min: {
                Val a = get(in.a), b = get(in.b);
                bool aWins = in.op == Op::Max ? asFloat(b) <= asFloat(a) : asFloat(a) <= asFloat(b);
                set(in.result, convert(aWins ? a : b, in.ty));
                break;
            }
            case Op::StrLen: set(in.result, makeInt((long long)get(in.a).s.size())); break;
            case Op::SetChar:
            case Op::CharAt: {
                Val s = get(in.op == Op::SetChar ? in.result : in.a);
                long long k = get(in.op == Op::SetChar ? in.a : in.b).i;
                if (k < 0 || k >= (long long)s.s.size())
                    fail("string index " + std::to_string(k) + " is out of range (the string has " +
                         std::to_string(s.s.size()) + " characters)");
                if (in.op == Op::SetChar) {          // s[i] = c
                    s.s[k] = (char)convert(get(in.b), TY_CHAR).i;
                    set(in.result, s);
                    break;
                }
                set(in.result, makeChar((unsigned char)s.s[k]));
                break;
            }
            case Op::Label: break;
            case Op::Goto: return jump(in.label);
            case Op::IfFalse: if (!get(in.a).i) return jump(in.label); break;
            case Op::Print: write(get(in.a), true); out_ << "\n"; break;
            case Op::Out: write(get(in.a), false); break;
            case Op::OutStr: out_ << in.label; break;
            case Op::OutNl: out_ << "\n"; break;
            case Op::Read: set(in.result, readWord(in.result.ty)); break;
            case Op::Load: set(in.result, element(in.a, get(in.b))); break;
            case Op::Store: element(in.result, get(in.a)) = convert(get(in.b), in.result.ty); break;
            case Op::ReadElem: {
                Val index = get(in.a);
                element(in.result, index) = readWord(in.result.ty);
                break;
            }
            case Op::ReadStr: {                  // cin >> s: one word and its '\0' must fit in s
                std::string w;
                if (!(in_ >> w)) fail("no more input (the program wanted a word)");
                std::vector<Val>& a = cells(in.result);
                if (w.size() + 1 > a.size()) {
                    char buf[160];
                    snprintf(buf, sizeof buf, "the input '%.40s' (%ld characters) does not fit in char array '%s' of size %ld",
                             w.c_str(), (long)w.size(), in.result.name.c_str(), (long)a.size());
                    fail(buf);
                }
                for (size_t k = 0; k <= w.size(); k++) a[k] = makeChar(k < w.size() ? w[k] : 0);
                break;
            }
            case Op::OutArr: {                   // cout << s: up to the first '\0'
                std::vector<Val>& a = cells(in.a);
                for (size_t k = 0; k < a.size() && a[k].i != 0; k++) out_ << (char)a[k].i;
                break;
            }
            case Op::Func:                       // reached in order: skip the whole function
                while (pc < p_.code.size() && p_.code[pc].op != Op::EndFunc) pc++;
                return pc + 1;
            case Op::Formal: {
                Frame& f = frames_.back();
                Val v = f.nextArg < f.args.size() ? f.args[f.nextArg] : Val();
                f.nextArg++;
                if (v.arr) f.arrayParams[in.result.name] = v.arr;     // int a[]: the caller's array
                else if (v.ref) f.vars[in.result.name] = v;           // int& x: the caller's variable
                else set(in.result, v);
                break;
            }
            case Op::Param: pending_.push_back(get(in.a)); break;
            case Op::ParamRef: {
                Val v;
                v.ref = in.a.kind == Operand::None ? &slot(in.result) : &element(in.result, get(in.a));
                pending_.push_back(v);
                break;
            }
            case Op::ParamArr: {
                Val v;
                v.arr = &cells(in.result);
                pending_.push_back(v);
                break;
            }
            case Op::Call: {
                if (frames_.size() > 10000) fail("too many nested calls (endless recursion?)");
                Frame f;
                size_t n = (size_t)in.argc <= pending_.size() ? (size_t)in.argc : pending_.size();
                f.args.assign(pending_.end() - n, pending_.end());
                pending_.erase(pending_.end() - n, pending_.end());
                f.returnPc = pc + 1;
                f.result = in.result;
                frames_.push_back(f);
                return funcs_[in.label] + 1;
            }
            case Op::Return: {
                if (in.a.kind == Operand::None) return leave(NULL);
                Val v = get(in.a);
                return leave(&v);
            }
            case Op::EndFunc: return leave(NULL);
        }
        return pc + 1;
    }
};

}  // namespace

std::string runTAC(const TacProgram& p, std::istream& in, std::ostream& out) {
    Machine m(p, in, out);
    try {
        m.run();
    } catch (const RuntimeError& e) {
        return e.message;
    }
    return "";
}
