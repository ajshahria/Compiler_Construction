// tac.cpp - walks the (already type-checked) AST and emits Three Address Code.
// Expressions return an Operand; each operator creates a fresh temporary t1, t2, ...
// Control flow uses labels L1, L2, ... with ifFalse/goto.
// break/continue/return/switch are translated into plain gotos to labels.
// Bonus: a[i] reads and writes go through Load / Store with an element index; a function is
// a 'func f: ... endfunc' block with one 'formal' per parameter, and a call is one 'param'
// per argument followed by 'call f n'. Arguments, return values and stored elements are
// converted to float where needed, like assignments. The functions' code comes after main.
// An array argument is passed as 'param a[]' and a reference argument as 'param &x': the
// function then works on the caller's array or variable. An overloaded function's TAC name
// is f#2, f#3, ... c ? a : b and x++ inside an expression become plain jumps and assignments.
#include "tac.h"
#include <iomanip>
#include <map>
#include <sstream>

Operand Operand::var(const std::string& n, Type t) { Operand o; o.kind = Var; o.name = n; o.ty = t; return o; }
Operand Operand::temp(const std::string& n, Type t) { Operand o; o.kind = Temp; o.name = n; o.ty = t; return o; }
Operand Operand::intc(long long v, Type t) { Operand o; o.kind = IntC; o.iv = v; o.ty = t; return o; }
Operand Operand::floatc(double v) { Operand o; o.kind = FloatC; o.fv = v; o.ty = TY_FLOAT; return o; }
Operand Operand::boolc(bool v) { Operand o; o.kind = BoolC; o.iv = v ? 1 : 0; o.ty = TY_BOOL; return o; }
Operand Operand::charc(long long v) { Operand o; o.kind = CharC; o.iv = v; o.ty = TY_CHAR; return o; }
Operand Operand::strc(const std::string& t) { Operand o; o.kind = StrC; o.name = t; o.ty = TY_STRING; return o; }

namespace {

// Where 'break' and 'continue' jump to inside the loop / switch we are generating.
struct Ctx {
    std::string brk, cont;   // cont is empty for a switch
    bool contUsed;
};

class Generator {
public:
    TacProgram prog;
    int tempCount, labelCount;
    std::vector<Ctx> ctx;
    std::string exitLabel;   // target of 'return', created on first use
    FunctionNode* function;  // the function being generated (NULL: main / top level)
    std::map<Node*, Operand> indexes;   // a[i] += e: the index of the element, already worked out
    std::vector<FunctionNode*> functions;   // generated after main
    Generator() : tempCount(0), labelCount(0), function(NULL) {}

    // A call: every argument first (an argument may itself contain a call), then the params.
    // A reference argument passes its variable (or element: array and index), an array argument the array.
    Operand call(CallNode* c, Type type, bool wantValue, const SymbolTable& table) {
        if (!c->label.empty() && c->label[0] == '#') {     // max(a, b), abs(x), sqrt(x): one instruction
            const std::string& name = c->name;
            Instr i;
            i.op = name == "sqrt" ? Op::Sqrt : name == "max" ? Op::Max : name == "min" ? Op::Min : Op::Abs;
            i.a = expr(c->args[0]);
            if (name == "sqrt" || name == "fabs") i.a = toFloat(i.a);
            if (c->args.size() > 1) i.b = expr(c->args[1]);
            i.ty = type;
            i.result = newTemp(type);
            emit(i);
            return i.result;
        }
        const Symbol* f = NULL;
        const std::vector<Symbol>& all = table.allSymbols();
        for (size_t i = 0; i < all.size(); i++)
            if (all[i].isFunction && all[i].name == c->label) { f = &all[i]; break; }
        std::vector<Instr> params;
        for (size_t i = 0; i < c->args.size(); i++) {
            Node* e = c->args[i];
            int kind = f && i < f->paramKinds.size() ? f->paramKinds[i] : PARAM_VALUE;
            Instr p; p.ty = e->type;
            if (kind == PARAM_ARRAY) {
                p.op = Op::ParamArr; p.result = Operand::var(static_cast<IdentNode*>(e)->uname, e->type);
            } else if (kind == PARAM_REF && e->kind == NodeKind::Index) {
                IndexNode* x = static_cast<IndexNode*>(e);
                p.op = Op::ParamRef; p.a = expr(x->index); p.result = Operand::var(x->uname, x->type);
            } else if (kind == PARAM_REF) {
                p.op = Op::ParamRef; p.result = Operand::var(static_cast<IdentNode*>(e)->uname, e->type);
            } else {
                p.op = Op::Param; p.a = expr(e);
                if (f && i < f->params.size()) p.a = convertTo(p.a, f->params[i]);
                p.ty = p.a.ty;
            }
            params.push_back(p);
        }
        for (size_t i = 0; i < params.size(); i++) emit(params[i]);
        Instr in; in.op = Op::Call; in.label = c->label; in.argc = (int)params.size(); in.ty = type;
        Operand result;
        if (wantValue) { result = newTemp(type); in.result = result; }
        emit(in);
        return result;
    }
    const SymbolTable* symbols;

    Operand newTemp(Type t) {
        std::ostringstream ss; ss << "t" << ++tempCount;
        return Operand::temp(ss.str(), t);
    }
    std::string newLabel() {
        std::ostringstream ss; ss << "L" << ++labelCount;
        return ss.str();
    }
    void emit(const Instr& i) { prog.code.push_back(i); }

    void emitLabel(const std::string& l) { Instr i; i.op = Op::Label; i.label = l; emit(i); }
    void emitGoto(const std::string& l) { Instr i; i.op = Op::Goto; i.label = l; emit(i); }
    void emitIfFalse(const Operand& c, const std::string& l) {
        Instr i; i.op = Op::IfFalse; i.a = c; i.label = l; i.ty = TY_BOOL; emit(i);
    }
    void emitAssign(const Operand& dst, const Operand& src) {
        Instr i; i.op = Op::Assign; i.result = dst; i.a = src; i.ty = dst.ty; emit(i);
    }

    // Convert an int operand to float (constants are converted directly).
    Operand toFloat(const Operand& o) {
        if (o.ty == TY_FLOAT) return o;
        if (o.kind == Operand::IntC || o.kind == Operand::CharC) return Operand::floatc((double)o.iv);
        Operand t = newTemp(TY_FLOAT);
        Instr i; i.op = Op::IntToFloat; i.result = t; i.a = o; i.ty = TY_FLOAT; emit(i);
        return t;
    }

    // A value stored into type t: to float, or a float or long long into an int / char / long long
    // (an int widens into a long long or narrows into a char by itself when stored).
    Operand convertTo(const Operand& o, Type t) {
        if (t == TY_FLOAT) return toFloat(o);
        if (o.ty == t || !isInteger(t) || !(o.ty == TY_FLOAT || o.ty == TY_LONG)) return o;
        Operand r = newTemp(t);
        Instr i; i.op = Op::Cast; i.result = r; i.a = o; i.ty = t; emit(i);
        return r;
    }

    // c ? a : b  ->  ifFalse c goto L1; t = a; goto L2; L1: t = b; L2:
    Operand ternary(TernaryNode* q) {
        Operand c = expr(q->cond);
        Operand t = newTemp(q->type);
        std::string lElse = newLabel(), lEnd = newLabel();
        emitIfFalse(c, lElse);
        emitAssign(t, convertTo(expr(q->a), q->type));
        emitGoto(lEnd);
        emitLabel(lElse);
        emitAssign(t, convertTo(expr(q->b), q->type));
        emitLabel(lEnd);
        return t;
    }

    // ++x / x++ (and --) in an expression: x = x + 1, and the new (++x) or old (x++) value.
    Operand incDec(UnaryNode* u) {
        Node* v = u->operand;
        Type ty = v->type;
        Operand var, index, now;
        if (v->kind == NodeKind::Index) {
            IndexNode* x = static_cast<IndexNode*>(v);
            index = expr(x->index);
            var = Operand::var(x->uname, x->text ? TY_STRING : ty);
            now = newTemp(ty);
            Instr ld; ld.op = x->text ? Op::CharAt : Op::Load; ld.result = now; ld.a = var; ld.b = index; ld.ty = ty; emit(ld);
        } else {
            var = Operand::var(static_cast<IdentNode*>(v)->uname, ty);
            now = var;
        }
        Operand old = now;
        if (u->op[0] == 'x' && v->kind == NodeKind::Ident) { old = newTemp(ty); emitAssign(old, now); }
        Operand next = newTemp(ty);
        Instr add; add.op = u->op.find('+') != std::string::npos ? Op::Add : Op::Sub;
        add.result = next; add.a = old;
        add.b = ty == TY_FLOAT ? Operand::floatc(1) : Operand::intc(1);
        add.ty = ty == TY_FLOAT ? TY_FLOAT : intResult(ty, TY_INT);
        emit(add);
        if (v->kind == NodeKind::Index) {
            Instr st; st.op = static_cast<IndexNode*>(v)->text ? Op::SetChar : Op::Store;
            st.result = var; st.a = index; st.b = next; st.ty = ty; emit(st);
        } else {
            emitAssign(var, next);
        }
        return u->op[0] == 'x' ? old : next;
    }

    Operand expr(Node* n) {
        switch (n->kind) {
            case NodeKind::IntLit:   return Operand::intc(static_cast<IntLitNode*>(n)->value, n->type);
            case NodeKind::FloatLit: return Operand::floatc(static_cast<FloatLitNode*>(n)->value);
            case NodeKind::BoolLit:  return Operand::boolc(static_cast<BoolLitNode*>(n)->value);
            case NodeKind::CharLit:  return Operand::charc(static_cast<CharLitNode*>(n)->value);
            case NodeKind::StrLit:   return Operand::strc(static_cast<StrLitNode*>(n)->text);
            case NodeKind::Ident: {
                IdentNode* id = static_cast<IdentNode*>(n);
                return Operand::var(id->uname, id->type);
            }
            case NodeKind::Unary: {
                UnaryNode* u = static_cast<UnaryNode*>(n);
                if (u->op == "sizeof") return Operand::intc(u->size);
                if (u->op == "++x" || u->op == "--x" || u->op == "x++" || u->op == "x--") return incDec(u);
                Operand a = expr(u->operand);
                if (u->castTo != TY_ERROR) {        // (int)x
                    if (u->castTo == a.ty || u->castTo == TY_STRING) return a;
                    if (u->castTo == TY_FLOAT) return toFloat(a);
                    Operand t = newTemp(u->castTo);
                    Instr i; i.result = t; i.a = a;
                    if (u->castTo == TY_BOOL) {     // (bool)x is x != 0
                        i.op = Op::Ne; i.b = a.ty == TY_FLOAT ? Operand::floatc(0) : Operand::intc(0);
                        i.ty = a.ty == TY_FLOAT ? TY_FLOAT : TY_INT;
                    } else {
                        i.op = Op::Cast; i.ty = u->castTo;
                    }
                    emit(i);
                    return t;
                }
                Operand t = newTemp(u->type);
                Instr i; i.op = u->op == "!" ? Op::Not : u->op == "to_string" ? Op::ToString : u->op == "len" ? Op::StrLen
                              : u->op == "~" ? Op::BitNot : Op::Neg;
                i.result = t; i.a = a; i.ty = a.ty;
                emit(i);
                return t;
            }
            case NodeKind::Ternary: return ternary(static_cast<TernaryNode*>(n));
            case NodeKind::Binary: return binary(static_cast<BinaryNode*>(n));
            case NodeKind::Index: {
                IndexNode* x = static_cast<IndexNode*>(n);
                Operand i = indexes.count(x->index) ? indexes[x->index] : expr(x->index);
                Operand t = newTemp(x->type);
                if (x->text) {                  // s[i]: one character of a string
                    Instr in; in.op = Op::CharAt; in.result = t; in.a = Operand::var(x->uname, TY_STRING); in.b = i;
                    in.ty = TY_CHAR;
                    emit(in);
                    return t;
                }
                Instr in; in.op = Op::Load; in.result = t; in.a = Operand::var(x->uname, x->type); in.b = i;
                in.ty = x->type;
                emit(in);
                return t;
            }
            case NodeKind::Call:
                return call(static_cast<CallNode*>(n), n->type, true, *symbols);
            default: return Operand();
        }
    }

    Operand binary(BinaryNode* b) {
        Operand l = expr(b->left);
        Operand r = expr(b->right);
        Type opTy = l.ty;
        // mixed int/float arithmetic or comparison: promote the int side
        if (l.ty != r.ty && isNumeric(l.ty) && isNumeric(r.ty) && (l.ty == TY_FLOAT || r.ty == TY_FLOAT)) {
            l = toFloat(l);
            r = toFloat(r);
            opTy = TY_FLOAT;
        }
        else if (l.ty == TY_STRING || r.ty == TY_STRING) opTy = TY_STRING;   // join / compare text
        else if (isInteger(l.ty) && isInteger(r.ty)) opTy = intResult(l.ty, r.ty);   // a char computes as an int
        Instr i;
        const std::string& o = b->op;
        if (o == "+") i.op = Op::Add;       else if (o == "-") i.op = Op::Sub;
        else if (o == "*") i.op = Op::Mul;  else if (o == "/") i.op = Op::Div;
        else if (o == "%") i.op = Op::Mod;  else if (o == "<") i.op = Op::Lt;
        else if (o == ">") i.op = Op::Gt;   else if (o == "<=") i.op = Op::Le;
        else if (o == ">=") i.op = Op::Ge;  else if (o == "==") i.op = Op::Eq;
        else if (o == "!=") i.op = Op::Ne;  else if (o == "&&") i.op = Op::And;
        else if (o == "||") i.op = Op::Or;  else if (o == "&") i.op = Op::BitAnd;
        else if (o == "|") i.op = Op::BitOr; else if (o == "^") i.op = Op::BitXor;
        else if (o == "<<") { i.op = Op::Shl; opTy = l.ty == TY_LONG ? TY_LONG : TY_INT; }
        else { i.op = Op::Shr; opTy = l.ty == TY_LONG ? TY_LONG : TY_INT; }
        Operand t = newTemp(b->type);
        i.result = t; i.a = l; i.b = r; i.ty = opTy;
        emit(i);
        return t;
    }

    void list(const std::vector<Node*>& stmts) {
        for (size_t i = 0; i < stmts.size(); i++) stmt(stmts[i]);
    }

    void stmt(Node* n) {
        if (!n) return;
        switch (n->kind) {
            case NodeKind::Program:
            case NodeKind::Block:
            case NodeKind::DeclGroup:
                list(static_cast<BlockNode*>(n)->stmts);
                break;
            case NodeKind::VarDecl: {
                VarDeclNode* d = static_cast<VarDeclNode*>(n);
                for (size_t k = 0; k < d->initList.size(); k++) {      // int a[] = {1, 2}
                    Operand v = convertTo(expr(d->initList[k]), d->declType);
                    long pos = k < d->initPos.size() ? d->initPos[k] : (long)k;   // m[2][3] = {{1}, {4, 5}}
                    Instr in; in.op = Op::Store; in.result = Operand::var(d->uname, d->declType);
                    in.a = Operand::intc(pos); in.b = v; in.ty = d->declType;
                    emit(in);
                }
                if (d->hasText) {                                       // char s[] = "hi"
                    std::string text = d->text + '\0';
                    for (size_t k = 0; k < text.size(); k++) {
                        Instr in; in.op = Op::Store; in.result = Operand::var(d->uname, TY_CHAR);
                        in.a = Operand::intc((long)k); in.b = Operand::charc(text[k]); in.ty = TY_CHAR;
                        emit(in);
                    }
                }
                if (d->init) {
                    Operand v = convertTo(expr(d->init), d->declType);
                    emitAssign(Operand::var(d->uname, d->declType), v);
                }
                break;
            }
            case NodeKind::Assign: {
                AssignNode* a = static_cast<AssignNode*>(n);
                if (a->index) {             // a[i] = v
                    Operand i = expr(a->index);
                    indexes[a->index] = i;          // a[i] += e reads a[i] with the same index
                    Operand v = convertTo(expr(a->value), a->type);
                    indexes.erase(a->index);
                    Instr in; in.op = a->text ? Op::SetChar : Op::Store;
                    in.result = Operand::var(a->uname, a->text ? TY_STRING : a->type);
                    in.a = i; in.b = v; in.ty = a->type;
                    emit(in);
                    break;
                }
                Operand v = convertTo(expr(a->value), a->type);
                emitAssign(Operand::var(a->uname, a->type), v);
                break;
            }
            case NodeKind::If: {
                IfNode* f = static_cast<IfNode*>(n);
                Operand c = expr(f->cond);
                std::string lElse = newLabel();
                emitIfFalse(c, lElse);
                stmt(f->thenStmt);
                if (f->elseStmt) {
                    std::string lEnd = newLabel();
                    emitGoto(lEnd);
                    emitLabel(lElse);
                    stmt(f->elseStmt);
                    emitLabel(lEnd);
                } else {
                    emitLabel(lElse);
                }
                break;
            }
            case NodeKind::While: {
                // L1: cond; ifFalse -> L2; body; [Lc: step]; goto L1; L2:
                WhileNode* w = static_cast<WhileNode*>(n);
                std::string lStart = newLabel(), lEnd = newLabel();
                std::string lCont = w->step ? newLabel() : lStart;   // 'continue' target
                emitLabel(lStart);
                Operand c = expr(w->cond);
                emitIfFalse(c, lEnd);
                Ctx cx; cx.brk = lEnd; cx.cont = lCont; cx.contUsed = false;
                ctx.push_back(cx);
                stmt(w->body);
                if (w->step) {
                    if (ctx.back().contUsed) emitLabel(lCont);
                    stmt(w->step);
                }
                ctx.pop_back();
                emitGoto(lStart);
                emitLabel(lEnd);
                break;
            }
            case NodeKind::ForEach:     // the index loop built by the semantic analyzer
                stmt(static_cast<ForEachNode*>(n)->lowered);
                break;
            case NodeKind::DoWhile: {
                // L1: body; [Lc:] cond; ifFalse -> L2; goto L1; L2:
                DoWhileNode* d = static_cast<DoWhileNode*>(n);
                std::string lStart = newLabel(), lEnd = newLabel(), lCont = newLabel();
                emitLabel(lStart);
                Ctx cx; cx.brk = lEnd; cx.cont = lCont; cx.contUsed = false;
                ctx.push_back(cx);
                stmt(d->body);
                if (ctx.back().contUsed) emitLabel(lCont);
                ctx.pop_back();
                Operand c = expr(d->cond);
                emitIfFalse(c, lEnd);
                emitGoto(lStart);
                emitLabel(lEnd);
                break;
            }
            case NodeKind::Break:
                emitGoto(ctx.back().brk);
                break;
            case NodeKind::Continue: {
                for (int k = (int)ctx.size() - 1; k >= 0; k--) {
                    if (ctx[k].cont.empty()) continue;      // skip switches
                    ctx[k].contUsed = true;
                    emitGoto(ctx[k].cont);
                    break;
                }
                break;
            }
            case NodeKind::Return: {
                ReturnNode* r = static_cast<ReturnNode*>(n);
                if (function) {             // return from a function
                    Instr in; in.op = Op::Return;
                    if (r->value) {
                        Operand v = convertTo(expr(r->value), function->retType);
                        in.a = v; in.ty = v.ty;
                    }
                    emit(in);
                    break;
                }
                if (r->value) expr(r->value);
                if (exitLabel.empty()) exitLabel = newLabel();
                emitGoto(exitLabel);
                break;
            }
            case NodeKind::Switch: {
                // dispatch: for each case, "t = v != c; ifFalse t goto Lcase"; then goto default/end.
                SwitchNode* s = static_cast<SwitchNode*>(n);
                Operand v = expr(s->expr);
                std::string lEnd = newLabel();
                std::vector<std::string> labels;
                std::string lDefault = lEnd;
                for (size_t i = 0; i < s->cases.size(); i++) {
                    labels.push_back(newLabel());
                    if (s->cases[i].isDefault) lDefault = labels[i];
                }
                for (size_t i = 0; i < s->cases.size(); i++) {
                    if (s->cases[i].isDefault) continue;
                    Operand t = newTemp(TY_BOOL);
                    Instr in; in.op = Op::Ne; in.result = t; in.a = v;
                    in.b = Operand::intc(s->cases[i].value); in.ty = TY_INT;
                    emit(in);
                    emitIfFalse(t, labels[i]);
                }
                emitGoto(lDefault);
                Ctx cx; cx.brk = lEnd; cx.contUsed = false;   // no 'cont': continue skips this switch
                ctx.push_back(cx);
                for (size_t i = 0; i < s->cases.size(); i++) {
                    emitLabel(labels[i]);
                    stmt(s->cases[i].body);
                }
                ctx.pop_back();
                emitLabel(lEnd);
                break;
            }
            case NodeKind::Print: {
                Operand v = expr(static_cast<PrintNode*>(n)->expr);
                Instr i; i.op = Op::Print; i.a = v; i.ty = v.ty;
                emit(i);
                break;
            }
            case NodeKind::Cout: {
                CoutNode* c = static_cast<CoutNode*>(n);
                for (size_t k = 0; k < c->items.size(); k++) {
                    Instr i;
                    Node* e = c->items[k].expr;
                    if (c->items[k].kind == 0 && e->kind == NodeKind::Ident && static_cast<IdentNode*>(e)->whole) {
                        i.op = Op::OutArr;                     // cout << s  (a char array)
                        i.a = Operand::var(static_cast<IdentNode*>(e)->uname, TY_CHAR); i.ty = TY_CHAR;
                    } else if (c->items[k].kind == 0) {
                        Operand v = expr(e);
                        i.op = Op::Out; i.a = v; i.ty = v.ty;
                    } else if (c->items[k].kind == 1) {
                        i.op = Op::OutStr; i.label = c->items[k].text;
                    } else {
                        i.op = Op::OutNl;
                    }
                    emit(i);
                }
                break;
            }
            case NodeKind::Cin: {
                CinNode* c = static_cast<CinNode*>(n);
                for (size_t k = 0; k < c->vars.size(); k++) {
                    if (c->vars[k]->kind == NodeKind::Index) {     // cin >> a[i]
                        IndexNode* x = static_cast<IndexNode*>(c->vars[k]);
                        Operand idx = expr(x->index);
                        Instr i; i.op = Op::ReadElem; i.result = Operand::var(x->uname, x->type);
                        i.a = idx; i.ty = x->type;
                        emit(i);
                        continue;
                    }
                    IdentNode* v = static_cast<IdentNode*>(c->vars[k]);
                    Instr i; i.op = v->whole ? Op::ReadStr : Op::Read;   // ReadStr: cin >> s (a char array)
                    i.result = Operand::var(v->uname, v->type);
                    i.ty = v->type;
                    emit(i);
                }
                break;
            }
            case NodeKind::Call:
                call(static_cast<CallNode*>(n), n->type, false, *symbols);
                break;
            case NodeKind::Function:        // generated after main (see generateTAC); a prototype has no code
                if (static_cast<FunctionNode*>(n)->body) functions.push_back(static_cast<FunctionNode*>(n));
                break;
            default:
                break;
        }
    }
};

}  // namespace

TacProgram generateTAC(BlockNode* program, const SymbolTable& table) {
    Generator g;
    g.symbols = &table;
    g.stmt(program);
    if (!g.exitLabel.empty()) g.emitLabel(g.exitLabel);   // 'return' jumps here
    for (size_t k = 0; k < g.functions.size(); k++) {      // then every function
        FunctionNode* f = g.functions[k];
        g.function = f;
        Instr start; start.op = Op::Func; start.label = f->label; g.emit(start);
        for (size_t i = 0; i < f->params.size(); i++) {
            Instr p; p.op = Op::Formal;
            p.result = Operand::var(f->params[i].name.empty() ? "_" : f->params[i].uname, f->params[i].type);
            p.ty = f->params[i].type;
            g.emit(p);
        }
        g.list(f->body->stmts);
        Instr end; end.op = Op::EndFunc; g.emit(end);
    }
    g.function = NULL;
    g.prog.vars = table.allSymbols();
    return g.prog;
}

// Show text with escapes so it prints on one line: "a\nb" or '\n'.
static std::string quoted(const std::string& s, char q = '"') {
    std::string r(1, q);
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c == '\n') r += "\\n";
        else if (c == '\t') r += "\\t";
        else if (c == '\r') r += "\\r";
        else if (c == '\0') r += "\\0";
        else if (c == q) { r += '\\'; r += q; }
        else if (c == '\\') r += "\\\\";
        else r += c;
    }
    return r + q;
}

std::string operandStr(const Operand& o) {
    std::ostringstream ss;
    switch (o.kind) {
        case Operand::CharC:  ss << quoted(std::string(1, (char)o.iv), '\''); break;
        case Operand::StrC:   ss << quoted(o.name); break;
        case Operand::Var:
        case Operand::Temp:   ss << o.name; break;
        case Operand::IntC:   ss << o.iv; break;
        case Operand::FloatC: {
            std::ostringstream f; f << o.fv;
            std::string s = f.str();
            if (s.find('.') == std::string::npos && s.find('e') == std::string::npos) s += ".0";
            ss << s;
            break;
        }
        case Operand::BoolC:  ss << (o.iv ? "true" : "false"); break;
        default: break;
    }
    return ss.str();
}

static const char* opSym(Op op) {
    switch (op) {
        case Op::Add: return "+";  case Op::Sub: return "-";
        case Op::Mul: return "*";  case Op::Div: return "/";
        case Op::Mod: return "%";  case Op::Lt:  return "<";
        case Op::Gt:  return ">";  case Op::Le:  return "<=";
        case Op::Ge:  return ">="; case Op::Eq:  return "==";
        case Op::Ne:  return "!="; case Op::And: return "&&";
        case Op::Or:  return "||"; case Op::BitAnd: return "&";
        case Op::BitOr: return "|"; case Op::BitXor: return "^";
        case Op::Shl: return "<<"; case Op::Shr: return ">>";
        default: return "?";
    }
}

std::string instrStr(const Instr& i) {
    std::ostringstream ss;
    switch (i.op) {
        case Op::Assign:     ss << operandStr(i.result) << " = " << operandStr(i.a); break;
        case Op::Not:        ss << operandStr(i.result) << " = !" << operandStr(i.a); break;
        case Op::Neg:        ss << operandStr(i.result) << " = -" << operandStr(i.a); break;
        case Op::BitNot:     ss << operandStr(i.result) << " = ~" << operandStr(i.a); break;
        case Op::Cast:       ss << operandStr(i.result) << " = (" << typeName(i.ty) << ") " << operandStr(i.a); break;
        case Op::ToString:   ss << operandStr(i.result) << " = to_string " << operandStr(i.a); break;
        case Op::Sqrt:       ss << operandStr(i.result) << " = sqrt " << operandStr(i.a); break;
        case Op::Abs:        ss << operandStr(i.result) << " = abs " << operandStr(i.a); break;
        case Op::StrLen:     ss << operandStr(i.result) << " = len " << operandStr(i.a); break;
        case Op::Max:        ss << operandStr(i.result) << " = max " << operandStr(i.a) << " " << operandStr(i.b); break;
        case Op::Min:        ss << operandStr(i.result) << " = min " << operandStr(i.a) << " " << operandStr(i.b); break;
        case Op::CharAt:     ss << operandStr(i.result) << " = " << operandStr(i.a) << "[" << operandStr(i.b) << "]"; break;
        case Op::IntToFloat: ss << operandStr(i.result) << " = (float) " << operandStr(i.a); break;
        case Op::Label:      ss << i.label << ":"; break;
        case Op::Goto:       ss << "goto " << i.label; break;
        case Op::IfFalse:    ss << "ifFalse " << operandStr(i.a) << " goto " << i.label; break;
        case Op::Print:      ss << "print " << operandStr(i.a); break;
        case Op::Out:        ss << "out " << operandStr(i.a); break;
        case Op::OutStr:     ss << "outs " << quoted(i.label); break;
        case Op::OutNl:      ss << "outnl"; break;
        case Op::Read:       ss << "read " << operandStr(i.result); break;
        case Op::Load:       ss << operandStr(i.result) << " = " << operandStr(i.a) << "[" << operandStr(i.b) << "]"; break;
        case Op::Store:
        case Op::SetChar:    ss << operandStr(i.result) << "[" << operandStr(i.a) << "] = " << operandStr(i.b); break;
        case Op::ReadElem:   ss << "read " << operandStr(i.result) << "[" << operandStr(i.a) << "]"; break;
        case Op::ReadStr:    ss << "reads " << operandStr(i.result); break;
        case Op::OutArr:     ss << "outsa " << operandStr(i.a); break;
        case Op::Func:       ss << "func " << i.label << ":"; break;
        case Op::Formal:     ss << "formal " << operandStr(i.result); break;
        case Op::Return:     ss << "return"; if (i.a.kind != Operand::None) ss << " " << operandStr(i.a); break;
        case Op::EndFunc:    ss << "endfunc"; break;
        case Op::Param:      ss << "param " << operandStr(i.a); break;
        case Op::ParamRef:
            ss << "param &" << operandStr(i.result);
            if (i.a.kind != Operand::None) ss << "[" << operandStr(i.a) << "]";
            break;
        case Op::ParamArr:   ss << "param " << operandStr(i.result) << "[]"; break;
        case Op::Call:
            if (i.result.kind != Operand::None) ss << operandStr(i.result) << " = ";
            ss << "call " << i.label << " " << i.argc;
            break;
        default:             ss << operandStr(i.result) << " = " << operandStr(i.a) << " "
                                << opSym(i.op) << " " << operandStr(i.b); break;
    }
    return ss.str();
}

void printTAC(const TacProgram& p, std::ostream& os) {
    for (size_t k = 0; k < p.code.size(); k++) {
        if (p.code[k].op == Op::Label || p.code[k].op == Op::Func) os << instrStr(p.code[k]) << "\n";
        else os << "    " << instrStr(p.code[k]) << "\n";
    }
}
