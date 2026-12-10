/*
 * semantic.c - checks the rules the grammar cannot express.
 *
 * Errors detected (manual section 4.5):
 *   - undeclared variable use
 *   - redeclaration in the same scope
 *   - scope violation (using a variable after its block has closed)
 *   - type mismatch in a declaration's initializer
 *   - invalid assignment (value type does not fit the variable)
 *   - invalid expressions (operator applied to operands of the wrong type)
 *   - non-bool condition in if / while
 *
 * C style (bonus):
 *   - functions are defined at the top level; main() returns int and takes
 *     no parameters; with main(), only declarations and other functions may
 *     stand outside it
 *   - a prototype (int f(int a);) declares a function whose body comes later,
 *     with the same parameter types; a function called but never defined is
 *     an error (the linker's "undefined reference")
 *   - return only inside a function, with a value of the function's type
 *     (none for a void function)
 *   - a call names a function, with one argument of a fitting type for each
 *     parameter; an array parameter (int a[]) takes an array of the same
 *     element type (and column count); a void function cannot be used as a
 *     value; main cannot be called
 *   - an array has a positive size (a number or a const int with a known
 *     value) and at most that many initial values; an array is only used
 *     with an index (two for a 2D array), which must be an integer; a
 *     variable or function cannot be indexed
 *   - a const variable cannot be changed after its declaration
 *   - break only inside a loop or switch, continue only inside a loop
 *   - switch on an int; case labels only directly inside a switch, without
 *     duplicates, and at most one default
 *   - ++ / -- and compound assignments (+= ...) follow the typing of the
 *     operator and of assignment: x += e is valid when x = x + e is
 *   - printf needs #include <stdio.h>; its conversions (%d %i %u %f %g, with
 *     an optional precision such as %.2f, %c and %s, %lld for a long long,
 *     %lf for a double) must match the number and types of the arguments:
 *     %d/%i take an int, bool or char, %f/%g take a float, %c a char or int,
 *     %s a char array (its name, without an index)
 *   - scanf: %c reads into &c (a char), %s into a char array given without
 *     '&' (a width such as %49s must leave room for the '\0'); every other
 *     conversion needs &x
 *   - char s[N] = "text" needs a char array with room for the text and '\0'
 *
 * Typing rules (a char counts as a number: its code):
 *   + - * /      int,int -> int; any mix of int/float -> float (char is int);
 *                with a long long (and no float) -> long long
 *   %            integers -> int (long long if either is)
 *   & | ^ << >> ~   integers -> int (long long as above; a shift has the
 *                type of its left operand)
 *   < > <= >=    numeric operands -> bool
 *   == !=        two numbers or two bools -> bool
 *   && || !      bool operands -> bool
 *   c ? a : b    two numbers (mixed as for +) or two values of one type
 *   (type) e     a number or bool converted to another number type or bool
 *   unary -      numeric -> same type (a char gives an int)
 *   An int or char value may be stored in a float variable (widening), and
 *   the integers (int, char, long long) may be stored in each other; every
 *   other combination must match exactly.
 *   In a C program (one with main()), a number may also be used where a
 *   bool is needed, as in C: if (n), while (n--), !n, a && b mean "not 0".
 */
#include "semantic.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SymbolTable *table;
static int error_count;
static int in_main;        /* inside the body of main() */
static int block_depth;    /* 0 at the top level of the program */
static int printf_reported;   /* the missing <stdio.h> was already reported */
static Stmt *current_function;   /* the function being checked, or NULL */
static int loop_depth;           /* loops around the current statement    */
static int breakable_depth;      /* loops and switches around it          */
static int c_style;              /* a C program (with main): numbers work as conditions */

static void semantic_error(int line, const char *format, ...)
{
    va_list args;
    fprintf(stderr, "line %d: semantic error: ", line);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fprintf(stderr, "\n");
    error_count++;
}

/* "an int", "a float", "a bool" - for readable messages. */
static const char *with_article(Type t)
{
    return t == TYPE_INT ? "an int" : t == TYPE_FLOAT ? "a float" : t == TYPE_VOID ? "no"
         : t == TYPE_CHAR ? "a char" : t == TYPE_LONG ? "a long long" : "a bool";
}

static int is_integer(Type t)
{
    return t == TYPE_INT || t == TYPE_CHAR || t == TYPE_LONG;
}

static int is_numeric(Type t)
{
    return is_integer(t) || t == TYPE_FLOAT;
}

/* Can a value of type `value` be stored in a variable of type `target`? */
static int is_assignable(Type target, Type value)
{
    return target == value || (target == TYPE_FLOAT && is_integer(value))
        || (is_integer(target) && is_integer(value));
}

/* The type of a + b on two numbers. */
static Type arithmetic_type(Type left, Type right)
{
    return (left == TYPE_FLOAT || right == TYPE_FLOAT) ? TYPE_FLOAT
         : (left == TYPE_LONG || right == TYPE_LONG) ? TYPE_LONG : TYPE_INT;
}

static void *allocate(size_t size)
{
    void *p = calloc(1, size);
    if (p == NULL) {
        perror("out of memory");
        exit(2);
    }
    return p;
}

/* In a C program a number stands for a bool: the expression e (already
 * checked) becomes e != 0, in place. Returns e's type afterwards. */
static Type to_bool(Expr *e)
{
    if (!c_style || !is_numeric(e->type))
        return e->type;
    Expr *copy = allocate(sizeof *copy);
    *copy = *e;
    Expr *zero = e->type == TYPE_FLOAT ? ast_float(0, e->line) : ast_int(0, e->line);
    zero->type = e->type == TYPE_FLOAT ? TYPE_FLOAT : TYPE_INT;
    memset(&e->as, 0, sizeof e->as);
    e->kind = EX_BINARY;
    e->as.binary.op = OP_NE;
    e->as.binary.left = copy;
    e->as.binary.right = zero;
    e->type = TYPE_BOOL;
    e->tac_name = NULL;
    e->by_address = 0;
    return TYPE_BOOL;
}

/* Reports a name that is not visible here. If it was declared in a block
 * that is already closed, this is a scope violation; otherwise it was never
 * declared (or is used before its declaration). */
static void report_unknown_name(const char *name, int line)
{
    for (Symbol *s = table->first_declared; s != NULL; s = s->next_declared) {
        if (strcmp(s->name, name) == 0) {
            semantic_error(line,
                "scope violation: '%s' (declared at line %d) is not visible outside its block",
                name, s->line);
            return;
        }
    }
    semantic_error(line, "undeclared variable '%s'", name);
}

static Type check_expr(Expr *e);
static Type check_index(Expr *e);
static Type check_call(Expr *e);
static void check_stmt(Stmt *s);

/* Type of `left op right` (op an arithmetic, relational, logical or
 * bitwise operator), or TYPE_ERROR after reporting an invalid expression. */
static Type binary_type(Operator op, Type left, Type right, int line);

static Type check_binary(Expr *e)
{
    Type left = check_expr(e->as.binary.left);
    Type right = check_expr(e->as.binary.right);

    /* An operand already has an error: it was reported, so stay quiet. */
    if (left == TYPE_ERROR || right == TYPE_ERROR)
        return TYPE_ERROR;
    if (e->as.binary.op == OP_AND || e->as.binary.op == OP_OR) {   /* C: n && m */
        left = to_bool(e->as.binary.left);
        right = to_bool(e->as.binary.right);
    }
    return binary_type(e->as.binary.op, left, right, e->line);
}

static Type binary_type(Operator op, Type left, Type right, int line)
{
    switch (op) {
    case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV:
        if (!is_numeric(left) || !is_numeric(right)) {
            semantic_error(line, "invalid expression: operator '%s' needs numeric operands, got %s and %s",
                           operator_symbol(op), type_name(left), type_name(right));
            return TYPE_ERROR;
        }
        return arithmetic_type(left, right);

    case OP_MOD:
        if (!is_integer(left) || !is_integer(right)) {
            semantic_error(line, "invalid expression: operator '%%' needs int operands, got %s and %s",
                           type_name(left), type_name(right));
            return TYPE_ERROR;
        }
        return arithmetic_type(left, right);

    case OP_BAND: case OP_BOR: case OP_XOR: case OP_SHL: case OP_SHR:
        if (!(is_integer(left) || left == TYPE_BOOL) || !(is_integer(right) || right == TYPE_BOOL)) {
            semantic_error(line, "invalid expression: operator '%s' needs integer operands, got %s and %s",
                           operator_symbol(op), type_name(left), type_name(right));
            return TYPE_ERROR;
        }
        if (op == OP_SHL || op == OP_SHR)              /* the type of the shifted value */
            return left == TYPE_LONG ? TYPE_LONG : TYPE_INT;
        return left == TYPE_LONG || right == TYPE_LONG ? TYPE_LONG : TYPE_INT;

    case OP_LT: case OP_GT: case OP_LE: case OP_GE:
        if (!is_numeric(left) || !is_numeric(right)) {
            semantic_error(line, "invalid expression: operator '%s' needs numeric operands, got %s and %s",
                           operator_symbol(op), type_name(left), type_name(right));
            return TYPE_ERROR;
        }
        return TYPE_BOOL;

    case OP_EQ: case OP_NE:
        if (!(is_numeric(left) && is_numeric(right)) && left != right) {
            semantic_error(line, "invalid expression: cannot compare %s with %s using '%s'",
                           type_name(left), type_name(right), operator_symbol(op));
            return TYPE_ERROR;
        }
        return TYPE_BOOL;

    case OP_AND: case OP_OR:
        if (left != TYPE_BOOL || right != TYPE_BOOL) {
            semantic_error(line, "invalid expression: logical operator '%s' needs bool operands, got %s and %s",
                           operator_symbol(op), type_name(left), type_name(right));
            return TYPE_ERROR;
        }
        return TYPE_BOOL;

    default:
        return TYPE_ERROR;
    }
}

static Type check_unary(Expr *e)
{
    Type operand = check_expr(e->as.unary.operand);
    if (operand == TYPE_ERROR)
        return TYPE_ERROR;

    if (e->as.unary.op == OP_NOT) {
        operand = to_bool(e->as.unary.operand);      /* C: !n */
        if (operand != TYPE_BOOL) {
            semantic_error(e->line, "invalid expression: operator '!' needs a bool operand, got %s",
                           type_name(operand));
            return TYPE_ERROR;
        }
        return TYPE_BOOL;
    }
    if (e->as.unary.op == OP_BNOT) {
        if (!is_integer(operand) && operand != TYPE_BOOL) {
            semantic_error(e->line, "invalid expression: operator '~' needs an integer operand, got %s",
                           type_name(operand));
            return TYPE_ERROR;
        }
        return operand == TYPE_LONG ? TYPE_LONG : TYPE_INT;
    }
    if (!is_numeric(operand)) {           /* unary minus */
        semantic_error(e->line, "invalid expression: unary '-' needs a numeric operand, got %s",
                       type_name(operand));
        return TYPE_ERROR;
    }
    return operand == TYPE_CHAR ? TYPE_INT : operand;
}

/* The variable an Identifier or ArrayIndex expression names. */
static const char *expr_name(Expr *e)
{
    return e->kind == EX_INDEX ? e->as.index.name : e->as.name;
}

/* c ? a : b */
static Type check_ternary(Expr *e)
{
    Type cond = check_expr(e->as.ternary.cond);
    Type a = check_expr(e->as.ternary.then_value);
    Type b = check_expr(e->as.ternary.else_value);
    if (cond != TYPE_ERROR && to_bool(e->as.ternary.cond) != TYPE_BOOL) {
        semantic_error(e->line, "type mismatch: the condition of '?:' must be bool, got %s", type_name(cond));
        return TYPE_ERROR;
    }
    if (cond == TYPE_ERROR || a == TYPE_ERROR || b == TYPE_ERROR)
        return TYPE_ERROR;
    if (a == b)
        return a;
    if (is_numeric(a) && is_numeric(b))
        return arithmetic_type(a, b);
    semantic_error(e->line, "invalid expression: the two values of '?:' must have the same type, got %s and %s",
                   type_name(a), type_name(b));
    return TYPE_ERROR;
}

/* (type) e: between numbers and bool */
static Type check_cast(Expr *e)
{
    Type t = check_expr(e->as.cast.operand);
    if (t == TYPE_ERROR)
        return TYPE_ERROR;
    if (!is_numeric(t) && t != TYPE_BOOL) {
        semantic_error(e->line, "invalid expression: cannot cast %s to %s", type_name(t),
                       type_name(e->as.cast.to.type));
        return TYPE_ERROR;
    }
    return e->as.cast.to.type;
}

/* A variable or element that is about to be changed must not be const. */
static int check_not_const(Symbol *s, int line)
{
    if (s == NULL || !s->is_const)
        return 1;
    semantic_error(line, "invalid assignment: '%s' is const and cannot be changed", s->name);
    return 0;
}

/* i++, ++i, a[i]-- inside an expression: a numeric variable or element. */
static Type check_incdec(Expr *e)
{
    Expr *target = e->as.incdec.target;
    const char *op = e->as.incdec.increment ? "++" : "--";
    Type t = check_expr(target);
    if (t == TYPE_ERROR)
        return TYPE_ERROR;
    if (!check_not_const(symtab_lookup(table, expr_name(target)), e->line))
        return TYPE_ERROR;
    if (!is_numeric(t)) {
        semantic_error(e->line, "invalid expression: operator '%s' needs a numeric variable, but '%s' is %s",
                       op, expr_name(target), with_article(t));
        return TYPE_ERROR;
    }
    return t;
}

/* sizeof e: the size in bytes, worked out here; the node becomes an
 * IntLiteral (C does not evaluate the operand). */
static Type check_sizeof(Expr *e)
{
    Expr *x = e->as.size_of;
    long long size = -1;
    Symbol *s = (x->kind == EX_NAME || x->kind == EX_INDEX) ? symtab_lookup(table, expr_name(x)) : NULL;
    if (s != NULL && !s->is_function && s->length < 0 && x->kind == EX_NAME) {
        semantic_error(e->line, "sizeof on array parameter '%s' gives the size of an address, not of the array "
                       "(pass the length as another parameter)", s->name);
        return TYPE_ERROR;
    }
    if (s != NULL && !s->is_function && s->length > 0 && x->kind == EX_NAME)
        size = s->length * s->size;                     /* the whole array */
    else if (s != NULL && !s->is_function && s->cols > 0 && x->kind == EX_INDEX && x->as.index.index2 == NULL)
        size = s->cols * s->size;                       /* m[i]: a row */
    else {
        Type t = check_expr(x);
        if (t == TYPE_ERROR)
            return TYPE_ERROR;
        if (s != NULL && !s->is_function)
            size = s->size;                             /* x or a[i]: as declared */
        else if (x->kind == EX_CAST)
            size = x->as.cast.to.size;
        else
            size = t == TYPE_LONG || t == TYPE_FLOAT ? 8 : t == TYPE_CHAR && x->kind != EX_CHAR ? 1 : 4;
    }
    memset(&e->as, 0, sizeof e->as);
    e->kind = EX_INT;
    e->as.integer = size;
    return TYPE_INT;
}

/* Computes, stores and returns the type of an expression. */
static Type check_expr(Expr *e)
{
    if (e == NULL)
        return TYPE_ERROR;

    switch (e->kind) {
    case EX_INT:   e->type = e->type == TYPE_LONG ? TYPE_LONG : TYPE_INT; break;
    case EX_FLOAT: e->type = TYPE_FLOAT; break;
    case EX_BOOL:  e->type = TYPE_BOOL;  break;
    case EX_CHAR:  e->type = TYPE_CHAR;  break;
    case EX_NAME: {
        Symbol *s = symtab_lookup(table, e->as.name);
        e->type = TYPE_ERROR;
        if (s == NULL)
            report_unknown_name(e->as.name, e->line);
        else if (s->is_function)
            semantic_error(e->line, "invalid expression: function '%s' used without a call (write %s(...))",
                           e->as.name, e->as.name);
        else if (s->length != 0)
            semantic_error(e->line, "invalid expression: array '%s' used without an index (write %s[i])",
                           e->as.name, e->as.name);
        else {
            e->type = s->type;
            e->tac_name = s->tac_name;
        }
        break;
    }
    case EX_BINARY:  e->type = check_binary(e);  break;
    case EX_UNARY:   e->type = check_unary(e);   break;
    case EX_INDEX:   e->type = check_index(e);   break;
    case EX_TERNARY: e->type = check_ternary(e); break;
    case EX_CAST:    e->type = check_cast(e);    break;
    case EX_INCDEC:  e->type = check_incdec(e);  break;
    case EX_SIZEOF:  e->type = check_sizeof(e);  break;
    case EX_CALL:
        e->type = check_call(e);
        if (e->type == TYPE_VOID) {
            semantic_error(e->line, "invalid expression: void function '%s' does not return a value",
                           e->as.call.name);
            e->type = TYPE_ERROR;
        }
        break;
    }
    return e->type;
}

/* The index of a[i], or of m[i][j] as one index into the row-by-row array:
 * i * cols + j (*index becomes that, *index2 NULL). i and j (of types i and
 * j, already checked) must be integers. Returns 0 after an error. */
static int check_indexes(Symbol *s, Type i, Type j, Expr **index, Expr **index2, int line)
{
    if (s->cols > 0 && *index2 == NULL) {
        semantic_error(line, "invalid expression: 2D array '%s' needs two indexes (write %s[i][j])", s->name, s->name);
        return 0;
    }
    if (s->cols == 0 && *index2 != NULL) {
        semantic_error(line, "invalid expression: '%s' is a one-dimensional array and takes one index", s->name);
        return 0;
    }
    if ((i != TYPE_ERROR && !is_integer(i)) || (j != TYPE_ERROR && !is_integer(j))) {
        semantic_error(line, "type mismatch: index of array '%s' must be an int, got %s",
                       s->name, type_name(i != TYPE_ERROR && !is_integer(i) ? i : j));
        return 0;
    }
    if (i == TYPE_ERROR || j == TYPE_ERROR)
        return 0;
    if (*index2 != NULL) {
        *index = ast_binary(OP_ADD, ast_binary(OP_MUL, *index, ast_int(s->cols, line), line), *index2, line);
        *index2 = NULL;
        check_expr(*index);
    }
    return 1;
}

/* An array name with an int index: a[i] (m[i][j] for a 2D array). Returns
 * the element type. */
static Type check_index(Expr *e)
{
    Symbol *s = symtab_lookup(table, e->as.index.name);
    Type i = check_expr(e->as.index.index);
    Type j = e->as.index.index2 ? check_expr(e->as.index.index2) : TYPE_INT;
    if (s == NULL) {
        report_unknown_name(e->as.index.name, e->line);
        return TYPE_ERROR;
    }
    if (s->is_function || s->length == 0) {
        semantic_error(e->line, "invalid expression: '%s' is not an array and cannot be indexed",
                       e->as.index.name);
        return TYPE_ERROR;
    }
    e->tac_name = s->tac_name;
    check_indexes(s, i, j, &e->as.index.index, &e->as.index.index2, e->line);
    return s->type;
}

/* The columns of an array parameter int m[][N]: a number or a const int.
 * Returns 0 for a one-dimensional one, -1 when it cannot be worked out. */
static long param_cols(Param *p, int report)
{
    if (p->cols == NULL)
        return 0;
    if (p->cols->kind == EX_INT)
        return p->cols->as.integer > 0 ? (long)p->cols->as.integer : -1;
    Symbol *c = symtab_lookup(table, p->cols->as.name);
    if (c != NULL && c->is_const && c->has_value && c->value > 0)
        return (long)c->value;
    if (report)
        semantic_error(p->line, "the columns of array parameter '%s' must be a number or a const int with a known value",
                       p->name ? p->name : "?");
    return -1;
}

/* An argument for an array parameter: the name of an array of the same
 * element type (and column count). It is passed whole. */
static void check_array_argument(Expr *arg, Param *p, int index, const char *function)
{
    Symbol *s = arg->kind == EX_NAME ? symtab_lookup(table, arg->as.name) : NULL;
    if (arg->kind == EX_NAME && s == NULL) {
        report_unknown_name(arg->as.name, arg->line);
        return;
    }
    if (s == NULL || s->is_function || s->length == 0) {
        Type t = check_expr(arg);
        if (t != TYPE_ERROR)
            semantic_error(arg->line, "type mismatch: argument %d of '%s' must be an array of %s, got %s value",
                           index + 1, function, type_name(p->type), with_article(t));
        return;
    }
    long cols = param_cols(p, 0);
    if (s->type != p->type)
        semantic_error(arg->line, "type mismatch: argument %d of '%s' must be an array of %s, but '%s' is an array of %s",
                       index + 1, function, type_name(p->type), s->name, type_name(s->type));
    else if (cols >= 0 && s->cols != cols)
        semantic_error(arg->line, "type mismatch: argument %d of '%s' must be %s, but '%s' has %ld column(s)",
                       index + 1, function, cols ? "a 2D array with that many columns" : "a one-dimensional array",
                       s->name, s->cols);
    arg->type = s->type;
    arg->tac_name = s->tac_name;
    arg->by_address = 1;                  /* passed whole: param a[] */
}

/* abs(x) from <stdlib.h>, fabs(x) and sqrt(x) from <math.h>: the call's
 * tac_name becomes "#abs" or "#sqrt" (the TAC t = abs a). Returns the
 * result type, or TYPE_VOID when name is not one of them. */
static Type check_library_call(Expr *e)
{
    const char *name = e->as.call.name;
    int is_abs = strcmp(name, "abs") == 0;
    if (!is_abs && strcmp(name, "fabs") != 0 && strcmp(name, "sqrt") != 0)
        return TYPE_VOID;
    const char *header = is_abs ? "stdlib.h" : "math.h";
    ExprList *args = e->as.call.args;
    for (size_t i = 0; i < args->count; i++)
        check_expr(args->items[i]);
    if (!header_included(header)) {
        semantic_error(e->line, "'%s' is not declared: add #include <%s>", name, header);
        return TYPE_ERROR;
    }
    if (args->count != 1) {
        semantic_error(e->line, "function '%s' takes 1 argument(s) but %d were given", name, (int)args->count);
        return TYPE_ERROR;
    }
    Type t = args->items[0]->type;
    if (t == TYPE_ERROR)
        return TYPE_ERROR;
    if (!is_integer(t) && t != TYPE_FLOAT) {
        semantic_error(e->line, "type mismatch: argument 1 of '%s' must be a number, got %s", name, with_article(t));
        return TYPE_ERROR;
    }
    e->tac_name = (char *)(strcmp(name, "sqrt") == 0 ? "#sqrt" : "#abs");
    return is_abs ? TYPE_INT : TYPE_FLOAT;
}

/* A call f(a, b): one argument of a fitting type per parameter. Returns the
 * function's return type (TYPE_VOID for a void function). */
static Type check_call(Expr *e)
{
    const char *name = e->as.call.name;
    ExprList *args = e->as.call.args;
    Symbol *s = symtab_lookup(table, name);
    Type library = s == NULL ? check_library_call(e) : TYPE_VOID;
    if (library != TYPE_VOID)
        return library;
    if (s == NULL || !s->is_function) {
        for (size_t i = 0; i < args->count; i++)
            check_expr(args->items[i]);
        if (s == NULL)
            semantic_error(e->line, "undeclared function '%s'", name);
        else
            semantic_error(e->line, "invalid expression: '%s' is not a function and cannot be called", name);
        return TYPE_ERROR;
    }
    ParamList *params = s->params;
    for (size_t i = 0; i < args->count; i++) {
        if (i < params->count && params->items[i].is_array)
            check_array_argument(args->items[i], &params->items[i], (int)i, name);
        else
            check_expr(args->items[i]);
    }
    if (strcmp(name, "main") == 0) {
        semantic_error(e->line, "invalid expression: 'main' cannot be called");
        return TYPE_ERROR;
    }
    if (!s->defined)
        semantic_error(e->line, "function '%s' is declared (line %d) but never defined: undefined reference",
                       name, s->line);
    if (args->count != params->count) {
        semantic_error(e->line, "function '%s' takes %d argument(s) but %d were given",
                       name, (int)params->count, (int)args->count);
        return s->type;
    }
    for (size_t i = 0; i < args->count; i++) {
        Type t = args->items[i]->type;
        if (!params->items[i].is_array && t != TYPE_ERROR && !is_assignable(params->items[i].type, t))
            semantic_error(e->line, "type mismatch: argument %d of '%s' must be %s, got %s value",
                           (int)i + 1, name, with_article(params->items[i].type), with_article(t));
    }
    e->tac_name = s->tac_name;
    return s->type;
}

static void check_condition(Expr *cond, const char *keyword, int line)
{
    Type t = check_expr(cond);
    if (t != TYPE_ERROR)
        t = to_bool(cond);                /* C: if (n) */
    if (t != TYPE_ERROR && t != TYPE_BOOL)
        semantic_error(line, "type mismatch: %s condition must be bool, got %s", keyword, type_name(t));
}

/* The array a printf / scanf argument names by itself (printf("%s", name)),
 * or NULL. Such a name is not an expression (check_expr would reject an array
 * without an index), so its type and TAC name are filled in here. */
static Symbol *array_argument(Expr *e)
{
    if (e->kind != EX_NAME)
        return NULL;
    Symbol *s = symtab_lookup(table, e->as.name);
    if (s == NULL || s->is_function || s->length == 0)
        return NULL;
    e->type = s->type;
    e->tac_name = s->tac_name;
    return s;
}

/* The array arguments of printf / scanf (NULL for the others); each other
 * argument is checked as an expression. The caller frees the result. */
static Symbol **check_io_args(ExprList *args, size_t count)
{
    Symbol **arrays = malloc((count ? count : 1) * sizeof *arrays);
    if (arrays == NULL) {
        perror("out of memory");
        exit(2);
    }
    for (size_t i = 0; i < count; i++) {
        arrays[i] = array_argument(args->items[i]);
        if (arrays[i] == NULL)
            check_expr(args->items[i]);   /* reports an undeclared variable */
    }
    return arrays;
}

/* An integer conversion (%d %i %u) with its length: %lld takes a long long,
 * the others an int. Reports a mismatch with the value's type t. */
static void check_integer_length(const char *function, const FormatPiece *piece, Type t, int line)
{
    char c = piece->conversion;
    if (piece->modifier == 'L' && t != TYPE_LONG)
        semantic_error(line, "type mismatch: '%%ll%c' in %s expects a long long, got %s (use %%%c)",
                       c, function, with_article(t), c);
    else if (piece->modifier != 'L' && t == TYPE_LONG)
        semantic_error(line, "type mismatch: '%%%c' in %s expects an int, got a long long (use %%ll%c)",
                       c, function, c);
}

/* printf: the format's conversions against the arguments. */
static void check_printf(Stmt *s)
{
    const char *format = s->as.printf_stmt.format;
    ExprList *args = s->as.printf_stmt.args;
    size_t count = args ? args->count : 0;

    if (!header_included("stdio.h") && !printf_reported) {
        semantic_error(s->line, "'printf' is not declared: add #include <stdio.h>");
        printf_reported = 1;             /* once, not for every printf */
    }
    Symbol **arrays = check_io_args(args, count);

    size_t pos = 0, used = 0;
    FormatPiece piece;
    int result;
    while ((result = format_next(format, &pos, &piece)) != 0) {
        int padded_text = result > 0 && piece.conversion == 's' && (piece.width >= 0 || piece.flags);
        if (result < 0 || padded_text) {
            if (piece.conversion == 0)
                semantic_error(s->line, "printf format ends with an incomplete conversion '%%'");
            else if (padded_text)
                semantic_error(s->line, "unsupported conversion '%.*s' in printf format (a width on %%s is not supported)",
                               (int)piece.length, piece.text);
            else
                semantic_error(s->line, "unsupported conversion '%%%s%c' in printf format (use %%d, %%i, %%u, %%x, %%o, %%c, %%s, %%f, %%e, %%g, %%.Nf, %%5d, %%-5d, %%05d, %%8.2f, %%lld, %%lf or %%%%)",
                               piece.precision >= 0 ? "." : "", piece.conversion);
            free(arrays);
            return;
        }
        if (!piece.is_conversion)
            continue;
        if (used >= count) {
            used++;
            continue;
        }
        Expr *arg = args->items[used];
        Symbol *array = arrays[used++];
        Type t = arg->type;
        char c = piece.conversion;
        if (t == TYPE_ERROR)
            continue;
        if (c == 's') {
            if (array == NULL)
                semantic_error(s->line, "type mismatch: '%%s' in printf expects a char array, got %s", with_article(t));
            else if (t != TYPE_CHAR)
                semantic_error(s->line, "type mismatch: '%%s' in printf expects a char array, but '%s' is an array of %s",
                               arg->as.name, type_name(t));
        } else if (array != NULL) {
            semantic_error(s->line, "invalid expression: array '%s' used without an index (write %s[i])",
                           arg->as.name, arg->as.name);
        } else if (c == 'c') {
            if (!is_integer(t))
                semantic_error(s->line, "type mismatch: '%%c' in printf expects a char, got %s", with_article(t));
        } else if (strchr("diuxXo", c) != NULL && t == TYPE_FLOAT) {
            semantic_error(s->line, "type mismatch: '%%%c' in printf expects an int, got a float (use %%f)", c);
        } else if (strchr("diuxXo", c) != NULL) {
            check_integer_length("printf", &piece, t, s->line);
        } else if (strchr("feEg", c) != NULL && t != TYPE_FLOAT) {
            semantic_error(s->line, "type mismatch: '%%%c' in printf expects a float, got %s (use %%%s%c)",
                           c, with_article(t), t == TYPE_LONG ? "ll" : "", t == TYPE_CHAR ? 'c' : 'd');
        }
    }
    if (used != count)
        semantic_error(s->line, "printf format has %d conversion(s) but %d argument(s) were given",
                       (int)used, (int)count);
    free(arrays);
}

/* scanf: only conversions and spaces in the format, one variable per
 * conversion, of a matching type: &x for %d %i %f %g %c, a char array
 * (its name, no '&') for %s. */
static void check_scanf(Stmt *s)
{
    const char *format = s->as.printf_stmt.format;
    ExprList *args = s->as.printf_stmt.args;
    size_t count = args ? args->count : 0;

    if (!header_included("stdio.h") && !printf_reported) {
        semantic_error(s->line, "'scanf' is not declared: add #include <stdio.h>");
        printf_reported = 1;
    }
    Symbol **arrays = check_io_args(args, count);

    size_t pos = 0, used = 0;
    FormatPiece piece;
    int result;
    while ((result = format_next(format, &pos, &piece)) != 0) {
        if (result > 0 && piece.is_conversion
            && (piece.flags || (piece.width >= 0 && piece.conversion != 's') || strchr("xXoeE", piece.conversion) != NULL)) {
            semantic_error(s->line, "unsupported conversion '%.*s' in scanf format (use %%d, %%i, %%f, %%lf, %%lld, %%c, %%s or %%Ns)",
                           (int)piece.length, piece.text);
            free(arrays);
            return;
        }
        if (result < 0 || (piece.is_conversion && piece.precision >= 0)) {
            if (piece.conversion == 0)
                semantic_error(s->line, "scanf format ends with an incomplete conversion '%%'");
            else if (piece.precision >= 0)
                semantic_error(s->line, "unsupported conversion '%%.%d%c' in scanf format (scanf takes no precision: use %%f)",
                               piece.precision, piece.conversion);
            else
                semantic_error(s->line, "unsupported conversion '%%%c' in scanf format (use %%d, %%i, %%f, %%lf, %%lld, %%c, %%s or %%Ns)",
                               piece.conversion);
            free(arrays);
            return;
        }
        if (!piece.is_conversion) {
            /* only spaces between conversions: \n and \t count as spaces */
            for (size_t k = 0; k < piece.length; k++) {
                char c = piece.text[k];
                if (c == '\\' && k + 1 < piece.length && strchr("nt", piece.text[k + 1]) != NULL) {
                    k++;
                    continue;
                }
                if (c != ' ') {
                    semantic_error(s->line, "scanf format may contain only conversions (%%d, %%i, %%f, %%c, %%s) and spaces");
                    free(arrays);
                    return;
                }
            }
            continue;
        }
        if (used >= count) {
            used++;
            continue;
        }
        Expr *target = args->items[used];
        Symbol *array = arrays[used++];
        Type t = target->type;
        const char *name = expr_name(target);
        char c = piece.conversion;
        if (t == TYPE_ERROR)
            continue;
        if (!check_not_const(symtab_lookup(table, name), s->line))
            continue;
        if (c == 's') {
            if (array == NULL)
                semantic_error(s->line, "type mismatch: '%%s' in scanf reads a word into a char array, but '%s' is %s",
                               name, with_article(t));
            else if (t != TYPE_CHAR)
                semantic_error(s->line, "type mismatch: '%%s' in scanf reads a word into a char array, but '%s' is an array of %s",
                               name, type_name(t));
            else if (target->by_address)
                semantic_error(s->line, "'%%s' in scanf takes the char array without '&' (write %s, not &%s)", name, name);
            else if (piece.width >= 0 && array->length > 0 && piece.width + 1 > array->length)
                semantic_error(s->line, "'%%%ds' in scanf reads up to %d characters plus '\\0', but array '%s' has size %ld",
                               piece.width, piece.width, name, array->length);
        } else if (array != NULL) {
            semantic_error(s->line, "invalid expression: array '%s' used without an index (write %s[i])", name, name);
        } else if (!target->by_address) {
            semantic_error(s->line, "'%%%c' in scanf needs the address of '%s' (write &%s)", c, name, name);
        } else if (c == 'c') {
            if (t != TYPE_CHAR)
                semantic_error(s->line, "type mismatch: '%%c' in scanf reads a char, but '%s' is %s", name, with_article(t));
        } else if ((c == 'd' || c == 'i' || c == 'u') && (t == TYPE_FLOAT || t == TYPE_CHAR)) {
            semantic_error(s->line, "type mismatch: '%%%c' in scanf reads an int, but '%s' is %s (use %%%c)",
                           c, name, with_article(t), t == TYPE_FLOAT ? 'f' : 'c');
        } else if (c == 'd' || c == 'i' || c == 'u') {
            check_integer_length("scanf", &piece, t, s->line);
        } else if ((c == 'f' || c == 'g') && t != TYPE_FLOAT) {
            semantic_error(s->line, "type mismatch: '%%%c' in scanf reads a float, but '%s' is %s (use %%%c)",
                           c, name, with_article(t), t == TYPE_CHAR ? 'c' : 'd');
        }
    }
    if (used != count)
        semantic_error(s->line, "scanf format has %d conversion(s) but %d variable(s) were given",
                       (int)used, (int)count);
    free(arrays);
}

/* A declaration, or a group of them (int a, b;): allowed outside main. */
static int is_declaration(Stmt *s)
{
    if (s->kind == ST_GROUP) {
        for (size_t i = 0; i < s->as.block->count; i++)
            if (s->as.block->items[i]->kind != ST_DECL)
                return 0;
        return 1;
    }
    return s->kind == ST_DECL;
}

/* A prototype and the definition (or another prototype) of one function
 * must agree on the types. */
static int same_signature(Symbol *f, Stmt *s)
{
    ParamList *a = f->params, *b = s->as.function.params;
    if (f->type != s->as.function.type || f->size != s->as.function.size || a->count != b->count)
        return 0;
    for (size_t i = 0; i < a->count; i++)
        if (a->items[i].type != b->items[i].type || a->items[i].size != b->items[i].size
            || a->items[i].is_array != b->items[i].is_array)
            return 0;
    return 1;
}

/* A program with main(): only declarations (globals) and other functions may
 * stand outside it. Every function is entered in the global scope before
 * the program is checked, so a function can call one defined further down
 * (and itself: recursion). */
static void check_program_shape(StmtList *program)
{
    int has_main = 0;
    for (size_t i = 0; program != NULL && i < program->count; i++)
        if (program->items[i]->kind == ST_FUNCTION && strcmp(program->items[i]->as.function.name, "main") == 0)
            has_main = 1;
    c_style = has_main;
    /* in source order, so the messages come out in line order */
    for (size_t i = 0; program != NULL && i < program->count; i++) {
        Stmt *s = program->items[i];
        if (s->kind != ST_FUNCTION) {
            /* without main(): the manual's form, a plain list of statements (and functions) */
            if (has_main && !is_declaration(s) && s->kind != ST_ERROR)
                semantic_error(s->line, "statement outside of main(): only declarations and functions may appear outside a function");
            continue;
        }
        const char *name = s->as.function.name;
        int has_body = s->as.function.body != NULL;
        Symbol *previous = symtab_lookup_current(table, name);
        if (previous != NULL && previous->defined && has_body && strcmp(name, "main") == 0) {
            semantic_error(s->line, "redefinition of 'main' (first defined at line %d)", previous->line);
            continue;
        }
        if (previous != NULL && previous->defined && has_body) {
            semantic_error(s->line, "redefinition of function '%s' (first defined at line %d)",
                           name, previous->line);
            continue;
        }
        if (previous != NULL) {               /* a prototype, then the definition (or the other way round) */
            if (!same_signature(previous, s))
                semantic_error(s->line, "conflicting types for '%s' (first declared at line %d)", name, previous->line);
            else if (has_body) {
                previous->defined = 1;
                previous->params = s->as.function.params;
            }
            continue;
        }
        Symbol *f = symtab_insert(table, s->as.function.name, s->as.function.type, s->line);
        f->is_function = 1;
        f->params = s->as.function.params;
        f->defined = has_body;
        f->size = s->as.function.size;
    }
}

static void check_list(StmtList *list);

/* Adds a declared variable (or array) to the current scope. */
static Symbol *declare(char *name, Type type, long length, int line)
{
    Symbol *previous = symtab_lookup_current(table, name);
    if (previous != NULL) {
        semantic_error(line, "redeclaration of '%s' (already declared at line %d in this scope)",
                       name, previous->line);
        return NULL;
    }
    Symbol *s = symtab_insert(table, name, type, line);
    s->length = length;
    s->size = 4;
    /* locals of a function other than main are saved around recursive calls */
    if (current_function != NULL && strcmp(current_function->as.function.name, "main") != 0)
        s->function = current_function->as.function.name;
    return s;
}

/* The value of a constant integer expression (numbers, chars, const ints
 * with a known value, and + - * / % of them), for const int N = 5 sizes. */
static int constant_value(Expr *e, long long *value)
{
    long long a, b;
    switch (e->kind) {
    case EX_INT:
    case EX_CHAR:
        *value = e->as.integer;
        return 1;
    case EX_NAME: {
        Symbol *s = symtab_lookup(table, e->as.name);
        if (s == NULL || !s->is_const || !s->has_value)
            return 0;
        *value = s->value;
        return 1;
    }
    case EX_UNARY:
        if (e->as.unary.op != OP_NEG || !constant_value(e->as.unary.operand, &a))
            return 0;
        *value = -a;
        return 1;
    case EX_BINARY:
        if (!constant_value(e->as.binary.left, &a) || !constant_value(e->as.binary.right, &b))
            return 0;
        switch (e->as.binary.op) {
        case OP_ADD: *value = a + b; return 1;
        case OP_SUB: *value = a - b; return 1;
        case OP_MUL: *value = a * b; return 1;
        case OP_DIV: if (b == 0) return 0; *value = a / b; return 1;
        case OP_MOD: if (b == 0) return 0; *value = a % b; return 1;
        default:     return 0;
        }
    default:
        return 0;
    }
}

/* The size written in [dim]: a number, or a const int with a known value.
 * Returns it (-1 if it is not positive), or -2 after another error. */
static long array_size(Expr *dim, const char *array, int line)
{
    if (dim->kind == EX_INT)
        return dim->as.integer > 0 ? (long)dim->as.integer : -1;
    Symbol *c = symtab_lookup(table, dim->as.name);
    if (c == NULL) {
        report_unknown_name(dim->as.name, line);
        return -2;
    }
    if (c->is_function || !c->is_const || !c->has_value || !is_integer(c->type)) {
        semantic_error(line, "the size of array '%s' must be a number or a const int with a known value ('%s' is not)",
                       array, dim->as.name);
        return -2;
    }
    return c->value > 0 ? (long)c->value : -1;
}

/* The zero a missing initial value stands for (a 2D row given short). */
static Expr *zero_of(Type type, int line)
{
    Expr *e = type == TYPE_FLOAT ? ast_float(0, line) : type == TYPE_BOOL ? ast_bool(0, line)
            : type == TYPE_CHAR ? ast_char(0, line) : ast_int(0, line);
    return e;
}

/* The sizes of an array declaration that the parser could not work out (a
 * const's name, or a 2D array), and a 2D initializer given in rows, which
 * becomes one list in row order with the missing values 0. Returns 0 after
 * an error that was reported. */
static int array_shape(Stmt *s)
{
    const char *name = s->as.decl.name;
    if (s->as.decl.dims == 1) {
        if (s->as.decl.dim != NULL && s->as.decl.dim->kind == EX_NAME) {
            long n = array_size(s->as.decl.dim, name, s->line);
            if (n == -2)
                return 0;
            s->as.decl.length = n;
        }
        return 1;
    }
    long cols = array_size(s->as.decl.dim2, name, s->line), rows;
    if (cols == -2)
        return 0;
    RowList *given = s->as.decl.rows;
    ExprList *flat = s->as.decl.init_list;
    if (s->as.decl.dim != NULL)
        rows = array_size(s->as.decl.dim, name, s->line);
    else if (given != NULL)
        rows = (long)given->count;
    else
        rows = cols > 0 && flat != NULL ? ((long)flat->count + cols - 1) / cols : -1;
    if (rows == -2)
        return 0;
    if (rows < 0 || cols < 0) {
        s->as.decl.length = -1;
        return 1;
    }
    s->as.decl.cols = cols;
    s->as.decl.length = rows * cols;
    if (given != NULL) {
        if ((long)given->count > rows) {
            semantic_error(s->line, "too many rows in the initializer of array '%s' (%ld rows, %d given)",
                           name, rows, (int)given->count);
            return 0;
        }
        flat = ast_expr_list_new();
        for (size_t r = 0; r < given->count; r++) {
            ExprList *row = given->items[r];
            if ((long)row->count > cols) {
                semantic_error(s->line, "too many values in row %d of array '%s' (%ld columns, %d values)",
                               (int)r + 1, name, cols, (int)row->count);
                return 0;
            }
            for (long k = 0; k < cols; k++)
                ast_expr_list_append(flat, k < (long)row->count ? row->items[k] : zero_of(s->as.decl.type, s->line));
        }
        s->as.decl.init_list = flat;
    }
    return 1;
}

static void check_array_decl(Stmt *s)
{
    int named = (s->as.decl.dim != NULL && s->as.decl.dim->kind == EX_NAME)
             || (s->as.decl.dim2 != NULL && s->as.decl.dim2->kind == EX_NAME);
    if (named && (s->as.decl.init_list != NULL || s->as.decl.rows != NULL || s->as.decl.init_text != NULL)) {
        semantic_error(s->line, "variable-sized array '%s' may not be initialized (its size is a variable, as in C)",
                       s->as.decl.name);
        s->as.decl.init_list = NULL;         /* still declared, so later uses are checked */
        s->as.decl.rows = NULL;
        s->as.decl.init_text = NULL;
    }
    if (!array_shape(s))
        return;
    ExprList *init = s->as.decl.init_list;
    for (size_t i = 0; init != NULL && i < init->count; i++) {
        Type t = check_expr(init->items[i]);
        if (t != TYPE_ERROR && !is_assignable(s->as.decl.type, t))
            semantic_error(s->line, "type mismatch: value %d in the initializer of %s array '%s' is %s value",
                           (int)i + 1, type_name(s->as.decl.type), s->as.decl.name, with_article(t));
    }
    const char *text = s->as.decl.init_text;
    if (text != NULL && s->as.decl.type != TYPE_CHAR)
        semantic_error(s->line, "type mismatch: cannot initialize %s array '%s' with a string (only a char array holds one)",
                       type_name(s->as.decl.type), s->as.decl.name);
    else if (text != NULL && (long)unescape_text(text, NULL) + 1 > s->as.decl.length)
        semantic_error(s->line, "the string \"%s\" (%d characters plus '\\0') does not fit in char array '%s' of size %ld",
                       text, (int)unescape_text(text, NULL), s->as.decl.name, s->as.decl.length);
    if (s->as.decl.length < 0)
        semantic_error(s->line, "array '%s' must have a positive size", s->as.decl.name);
    else if (init != NULL && (long)init->count > s->as.decl.length)
        semantic_error(s->line, "too many values in the initializer of array '%s' (size %ld, %d values)",
                       s->as.decl.name, s->as.decl.length, (int)init->count);
    Symbol *symbol = declare(s->as.decl.name, s->as.decl.type, s->as.decl.length > 0 ? s->as.decl.length : 0, s->line);
    if (symbol != NULL) {
        s->as.decl.tac_name = symbol->tac_name;
        symbol->size = s->as.decl.size;
        symbol->is_const = s->as.decl.is_const;
        symbol->cols = s->as.decl.cols;
    }
}

/* x = e, a[i] = e, m[i][j] = e, x += e, x++ ... */
static void check_assign(Stmt *s)
{
    const char *name = s->as.assign.name;
    Symbol *target = symtab_lookup(table, name);
    Type i = s->as.assign.index ? check_expr(s->as.assign.index) : TYPE_INT;
    Type j = s->as.assign.index2 ? check_expr(s->as.assign.index2) : TYPE_INT;
    Type value = check_expr(s->as.assign.value);
    if (target == NULL) {
        report_unknown_name(name, s->line);
        return;
    }
    if (target->is_function) {
        semantic_error(s->line, "invalid assignment: '%s' is a function, not a variable", name);
        return;
    }
    if (s->as.assign.index != NULL && target->length == 0) {
        semantic_error(s->line, "invalid assignment: '%s' is not an array and cannot be indexed", name);
        return;
    }
    if (s->as.assign.index == NULL && target->length != 0) {
        semantic_error(s->line, "invalid assignment: cannot assign to the whole array '%s' (assign %s[i])",
                       name, name);
        return;
    }
    if (s->as.assign.index != NULL && !check_indexes(target, i, j, &s->as.assign.index, &s->as.assign.index2, s->line))
        return;
    s->as.assign.tac_name = target->tac_name;
    if (!check_not_const(target, s->line) || value == TYPE_ERROR)
        return;

    if (s->as.assign.incdec != NULL) {               /* x++ / x-- */
        if (!is_numeric(target->type))
            semantic_error(s->line, "invalid expression: operator '%s' needs a numeric variable, but '%s' is %s",
                           s->as.assign.incdec, name, with_article(target->type));
        return;
    }
    if (s->as.assign.op >= 0) {                      /* x op= e  is  x = x op e */
        value = binary_type((Operator)s->as.assign.op, target->type, value, s->line);
        if (value == TYPE_ERROR)
            return;
    }
    if (!is_assignable(target->type, value))
        semantic_error(s->line, "invalid assignment: cannot assign %s value to %s %s '%s'",
                       with_article(value), type_name(target->type),
                       target->length != 0 ? "array" : "variable", name);
}

/* switch: an int value; the case labels directly in its body. */
static void check_switch(Stmt *s)
{
    Type t = check_expr(s->as.switch_stmt.value);
    if (t != TYPE_ERROR && !is_integer(t))
        semantic_error(s->line, "type mismatch: switch value must be an int or char, got %s", type_name(t));

    StmtList *body = s->as.switch_stmt.body;
    Stmt *first_default = NULL;
    symtab_enter_scope(table);
    block_depth++;
    breakable_depth++;
    for (size_t i = 0; body != NULL && i < body->count; i++) {
        Stmt *item = body->items[i];
        if (item->kind != ST_CASE) {
            check_stmt(item);
            continue;
        }
        if (item->as.case_label.is_default) {
            if (first_default != NULL)
                semantic_error(item->line, "multiple default labels in one switch (first at line %d)",
                               first_default->line);
            else
                first_default = item;
            continue;
        }
        for (size_t j = 0; j < i; j++) {
            Stmt *other = body->items[j];
            if (other->kind == ST_CASE && !other->as.case_label.is_default
                && other->as.case_label.value == item->as.case_label.value) {
                semantic_error(item->line, "duplicate case value %ld (already used at line %d)",
                               item->as.case_label.value, other->line);
                break;
            }
        }
    }
    breakable_depth--;
    block_depth--;
    symtab_exit_scope(table);
}

static void check_function(Stmt *s)
{
    const char *name = s->as.function.name;
    int is_main = strcmp(name, "main") == 0;
    if (block_depth > 0) {
        semantic_error(s->line, "function '%s' cannot be %s inside a block", name,
                       s->as.function.body ? "defined" : "declared");
        return;
    }
    if (s->as.function.body == NULL)            /* a prototype: entered by check_program_shape */
        return;
    if (is_main && s->as.function.type != TYPE_INT)
        semantic_error(s->line, "'main' must return int, not %s", type_name(s->as.function.type));
    else if (is_main && s->as.function.params->count > 0)
        semantic_error(s->line, "'main' must not take parameters");

    Stmt *outer_function = current_function;
    int outer_loops = loop_depth, outer_breakable = breakable_depth;
    current_function = s;
    loop_depth = breakable_depth = 0;
    symtab_enter_scope(table);
    block_depth++;
    in_main += is_main;
    ParamList *params = s->as.function.params;
    for (size_t i = 0; i < params->count; i++) {
        Param *param = &params->items[i];
        if (param->name == NULL) {
            semantic_error(param->line, "parameter %d of '%s' needs a name", (int)i + 1, name);
            continue;
        }
        param->col_count = param->is_array ? param_cols(param, 1) : 0;
        Symbol *p = declare(param->name, param->type, param->is_array ? -1 : 0, param->line);
        if (p != NULL) {
            params->items[i].tac_name = p->tac_name;
            p->size = param->size;
            p->is_const = param->is_const;
            p->cols = param->col_count > 0 ? param->col_count : 0;
        }
    }
    check_list(s->as.function.body);
    in_main -= is_main;
    block_depth--;
    symtab_exit_scope(table);
    current_function = outer_function;
    loop_depth = outer_loops;
    breakable_depth = outer_breakable;
}

static void check_return(Stmt *s)
{
    Type t = s->as.ret ? check_expr(s->as.ret) : TYPE_VOID;
    if (current_function == NULL) {
        semantic_error(s->line, "'return' outside of a function");
        return;
    }
    const char *name = current_function->as.function.name;
    Type expected = current_function->as.function.type;
    if (in_main && strcmp(name, "main") == 0) {
        if (t != TYPE_ERROR && t != TYPE_INT && t != TYPE_VOID)
            semantic_error(s->line, "type mismatch: main() must return an int, got %s value", with_article(t));
        return;
    }
    if (expected == TYPE_VOID && t != TYPE_VOID)
        semantic_error(s->line, "void function '%s' cannot return a value", name);
    else if (expected != TYPE_VOID && t == TYPE_VOID)
        semantic_error(s->line, "function '%s' must return %s value", name, with_article(expected));
    else if (t != TYPE_ERROR && t != TYPE_VOID && !is_assignable(expected, t))
        semantic_error(s->line, "type mismatch: function '%s' returns %s, got %s value",
                       name, type_name(expected), with_article(t));
}

static void check_stmt(Stmt *s)
{
    if (s == NULL)
        return;

    switch (s->kind) {
    case ST_DECL: {
        if (s->as.decl.dims > 0) {
            check_array_decl(s);
            break;
        }
        /* Check the initializer first: in `int x = x;` the right-hand x is
         * not yet declared. */
        Type value = s->as.decl.init ? check_expr(s->as.decl.init) : TYPE_ERROR;
        Symbol *symbol = declare(s->as.decl.name, s->as.decl.type, 0, s->line);
        if (symbol != NULL) {
            long long known;
            s->as.decl.tac_name = symbol->tac_name;
            symbol->size = s->as.decl.size;
            symbol->is_const = s->as.decl.is_const;
            /* const int N = 5: N can size an array */
            if (symbol->is_const && is_integer(symbol->type) && s->as.decl.init
                && value != TYPE_ERROR && constant_value(s->as.decl.init, &known)) {
                symbol->has_value = 1;
                symbol->value = known;
            }
        }

        if (s->as.decl.init && value != TYPE_ERROR && !is_assignable(s->as.decl.type, value))
            semantic_error(s->line, "type mismatch: cannot initialize %s variable '%s' with %s value",
                           type_name(s->as.decl.type), s->as.decl.name, with_article(value));
        break;
    }
    case ST_ASSIGN:
        check_assign(s);
        break;
    case ST_PRINT:
        check_expr(s->as.print);
        break;
    case ST_IF:
        check_condition(s->as.if_stmt.cond, "if", s->line);
        check_stmt(s->as.if_stmt.then_branch);
        check_stmt(s->as.if_stmt.else_branch);
        break;
    case ST_WHILE:
    case ST_DO_WHILE:
        check_condition(s->as.while_stmt.cond, s->kind == ST_WHILE ? "while" : "do-while", s->line);
        loop_depth++;
        breakable_depth++;
        check_stmt(s->as.while_stmt.body);
        loop_depth--;
        breakable_depth--;
        break;
    case ST_FOR:
        /* for (int i = 0; ...): i belongs to the loop, not to the enclosing block */
        symtab_enter_scope(table);
        block_depth++;
        check_stmt(s->as.for_stmt.init);
        if (s->as.for_stmt.cond)
            check_condition(s->as.for_stmt.cond, "for", s->line);
        check_stmt(s->as.for_stmt.update);
        loop_depth++;
        breakable_depth++;
        check_stmt(s->as.for_stmt.body);
        loop_depth--;
        breakable_depth--;
        block_depth--;
        symtab_exit_scope(table);
        break;
    case ST_SWITCH:
        check_switch(s);
        break;
    case ST_CASE:
        semantic_error(s->line, "'%s' label not directly inside a switch",
                       s->as.case_label.is_default ? "default" : "case");
        break;
    case ST_BREAK:
        if (breakable_depth == 0)
            semantic_error(s->line, "'break' outside of a loop or switch");
        break;
    case ST_CONTINUE:
        if (loop_depth == 0)
            semantic_error(s->line, "'continue' outside of a loop");
        break;
    case ST_CALL:
        check_call(s->as.call);       /* a void function may be called as a statement */
        break;
    case ST_BLOCK:
        symtab_enter_scope(table);
        block_depth++;
        check_list(s->as.block);
        block_depth--;
        symtab_exit_scope(table);
        break;
    case ST_GROUP:                    /* int a, b;  x = y = 0: no scope of its own */
        check_list(s->as.block);
        break;
    case ST_FUNCTION:
        check_function(s);
        break;
    case ST_RETURN:
        check_return(s);
        break;
    case ST_PRINTF:
        check_printf(s);
        break;
    case ST_SCANF:
        check_scanf(s);
        break;
    case ST_ERROR:
        break;
    }
}

static void check_list(StmtList *list)
{
    for (size_t i = 0; list != NULL && i < list->count; i++)
        check_stmt(list->items[i]);
}

int semantic_check(StmtList *program, SymbolTable *symbols)
{
    table = symbols;
    error_count = 0;
    in_main = 0;
    block_depth = 0;
    printf_reported = 0;
    current_function = NULL;
    loop_depth = breakable_depth = 0;
    c_style = 0;
    symtab_init(table);
    check_program_shape(program);
    check_list(program);
    return error_count;
}
