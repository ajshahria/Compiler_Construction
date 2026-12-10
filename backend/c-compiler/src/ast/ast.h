/*
 * ast.h - Abstract Syntax Tree for the Tricora mini language.
 *
 * The parser builds this tree; the semantic analyzer annotates it with types
 * and the TAC generator walks it to emit three-address code. Parentheses and
 * semicolons are not stored: only meaningful constructs become nodes.
 */
#ifndef TRICORA_AST_H
#define TRICORA_AST_H

#include <stddef.h>
#include <stdio.h>

/* Data types of the language. TYPE_ERROR marks an expression whose type
 * could not be determined (so one mistake does not cause a flood of errors). */
typedef enum { TYPE_ERROR, TYPE_INT, TYPE_FLOAT, TYPE_BOOL, TYPE_VOID,   /* void: functions only */
               TYPE_CHAR,                                              /* char (bonus) */
               TYPE_LONG } Type;                                       /* long long: 64 bits */

/* A type as written in a declaration: its Type, the size of one value in
 * bytes (for sizeof: double 8, float 4, short 2, long 4, long long 8) and
 * whether it is const. double is a float, short / long / unsigned are ints. */
typedef struct { Type type; int size; int is_const; } TypeSpec;

/* Operators stored in BinaryOp / UnaryOp nodes. */
typedef enum {
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD,     /* arithmetic  */
    OP_LT, OP_GT, OP_LE, OP_GE, OP_EQ, OP_NE,   /* relational  */
    OP_AND, OP_OR, OP_NOT,                      /* logical     */
    OP_NEG,                                     /* unary minus */
    OP_BAND, OP_BOR, OP_XOR, OP_SHL, OP_SHR,    /* bitwise     */
    OP_BNOT                                     /* ~           */
} Operator;

/* ---------- expressions ---------- */

typedef enum {
    EX_INT,      /* IntLiteral   */
    EX_FLOAT,    /* FloatLiteral */
    EX_BOOL,     /* BoolLiteral  */
    EX_NAME,     /* Identifier   */
    EX_BINARY,   /* BinaryOp     */
    EX_UNARY,    /* UnaryOp      */
    EX_INDEX,    /* ArrayIndex   : a[i]      (bonus) */
    EX_CALL,     /* Call         : f(x, y)   (bonus) */
    EX_CHAR,     /* CharLiteral  : 'A'       (bonus) */
    EX_TERNARY,  /* Ternary      : c ? a : b             */
    EX_CAST,     /* Cast         : (int) x               */
    EX_INCDEC,   /* IncDec       : i++, ++i, a[i]-- inside an expression */
    EX_SIZEOF    /* Sizeof       : sizeof x  (the semantic analyzer makes it an IntLiteral) */
} ExprKind;

typedef struct Expr Expr;

/* Growable list of expressions (printf arguments, call arguments,
 * array initializers). */
typedef struct {
    Expr **items;
    size_t count, capacity;
} ExprList;
struct Expr {
    ExprKind kind;
    int line;
    Type type;                 /* filled in by the semantic analyzer */
    char *tac_name;            /* Identifier / ArrayIndex / Call: unique name chosen by the semantic analyzer */
    int by_address;            /* a scanf argument written with '&' */
    union {
        long long integer;     /* IntLiteral, and the code of a CharLiteral */
        double real;
        int boolean;
        char *name;
        struct { Operator op; Expr *left, *right; } binary;
        struct { Operator op; Expr *operand; } unary;
        /* a[i], or m[i][j] (index2; the semantic analyzer makes it one index) */
        struct { char *name; Expr *index, *index2; } index;
        struct { char *name; ExprList *args; } call;   /* f(x, y) */
        struct { Expr *cond, *then_value, *else_value; } ternary;
        struct { TypeSpec to; Expr *operand; } cast;
        struct { Expr *target; int increment, prefix; } incdec;   /* target: Identifier or ArrayIndex */
        Expr *size_of;                                 /* the operand of sizeof */
    } as;
};

/* The rows of a 2D array's initializer: {{1, 2}, {3, 4}} */
typedef struct {
    ExprList **items;
    size_t count, capacity;
} RowList;

/* ---------- statements ---------- */

typedef enum {
    ST_DECL,     /* VarDecl  : int x;  or  int x = e;  */
    ST_ASSIGN,   /* Assign   : x = e;                  */
    ST_PRINT,    /* Print    : print e;                */
    ST_IF,       /* If / IfElse                        */
    ST_WHILE,    /* While                              */
    ST_BLOCK,    /* Block    : { ... } (new scope)     */
    ST_FUNCTION, /* Function : int main() { ... }   (C style, bonus) */
    ST_RETURN,   /* Return   : return e;            (C style, bonus) */
    ST_PRINTF,   /* Printf   : printf("...", e, ...); (C style, bonus) */
    ST_SCANF,    /* Scanf    : scanf("%d", &x, ...);  (C style, bonus) */
    ST_FOR,      /* For      : for (init; cond; update) body   (bonus) */
    ST_DO_WHILE, /* DoWhile  : do body while (cond);           (bonus) */
    ST_SWITCH,   /* Switch   : switch (e) { case 1: ... }      (bonus) */
    ST_CASE,     /* Case     : case 1:  /  default:            (bonus) */
    ST_BREAK,    /* Break                                      (bonus) */
    ST_CONTINUE, /* Continue                                   (bonus) */
    ST_CALL,     /* CallStatement : f(x);                      (bonus) */
    ST_GROUP,    /* several statements from one: int a, b;  x = y = 0;  i++, j-- */
    ST_ERROR     /* placeholder left by syntax-error recovery */
} StmtKind;

typedef struct Stmt Stmt;

/* Growable list of statements (program body or block body). */
typedef struct {
    Stmt **items;
    size_t count, capacity;
} StmtList;

/* One parameter of a function: int n, int a[], int m[][3], const int n */
typedef struct {
    Type type;
    char *name;          /* NULL in a prototype that leaves it out: int f(int); */
    int line;
    char *tac_name;      /* filled in by the semantic analyzer */
    int size, is_const;  /* as in TypeSpec */
    int is_array;        /* int a[] (any size written is ignored, as in C) */
    Expr *cols;          /* int m[][3]: the columns (a number or a constant's name), else NULL */
    long col_count;      /* the columns, worked out by the semantic analyzer */
} Param;

typedef struct {
    Param *items;
    size_t count, capacity;
} ParamList;

struct Stmt {
    StmtKind kind;
    int line;
    union {
        /* length > 0 for an array (int a[5];), whose initializer is init_list,
         * or for a char array the string init_text (char s[] = "hi", escapes kept).
         * dims is 1 or 2 for an array (0 for a variable); dim / dim2 are the
         * sizes as written (NULL for []); a size given by a constant's name
         * (int a[N]) is worked out by the semantic analyzer, as is the
         * length (rows * cols) of a 2D array, whose rows are in rows. */
        struct { Type type; char *name; Expr *init; char *tac_name;
                 long length; ExprList *init_list; char *init_text;
                 int size, is_const, dims; Expr *dim, *dim2; long cols; RowList *rows; } decl;
        /* x = e, a[i] = e, x += e (op is the operator of a compound assignment,
         * or -1), x++ / x-- (incdec is "++" or "--", value is the literal 1);
         * m[i][j] = e has index2 */
        struct { char *name; Expr *index; Expr *value; char *tac_name;
                 int op; const char *incdec; Expr *index2; } assign;
        Expr *print;
        struct { Expr *cond; Stmt *then_branch, *else_branch; } if_stmt;
        struct { Expr *cond; Stmt *body; } while_stmt;          /* while and do-while */
        StmtList *block;
        /* for (init; cond; update) body - each part may be NULL */
        struct { Stmt *init; Expr *cond; Stmt *update; Stmt *body; } for_stmt;
        /* switch (value) { body }: the case labels are ST_CASE statements in body */
        struct { Expr *value; StmtList *body; } switch_stmt;
        struct { long value; int is_default; int label; } case_label;  /* label: set by codegen */
        Expr *call;                                   /* ST_CALL: an EX_CALL expression */
        struct { Type type; char *name; ParamList *params; StmtList *body; int size; } function;   /* body NULL: a prototype; size: of the return type */
        Expr *ret;                                    /* NULL for `return;` */
        /* printf and scanf; format: text between the quotes, escapes kept.
         * For scanf every argument is an Identifier (the variable after '&'). */
        struct { char *format; ExprList *args; } printf_stmt;
    } as;
};

/* Constructors used by the parser actions. */
Expr *ast_int(long long value, int line);
Expr *ast_float(double value, int line);
Expr *ast_bool(int value, int line);
Expr *ast_name(char *name, int line);
Expr *ast_binary(Operator op, Expr *left, Expr *right, int line);
Expr *ast_unary(Operator op, Expr *operand, int line);
Expr *ast_index(char *name, Expr *index, int line);
Expr *ast_call(char *name, ExprList *args, int line);
Expr *ast_char(long code, int line);
Expr *ast_ternary(Expr *cond, Expr *then_value, Expr *else_value, int line);
Expr *ast_cast(TypeSpec to, Expr *operand, int line);
Expr *ast_incdec_expr(Expr *target, int increment, int prefix, int line);
Expr *ast_sizeof(Expr *operand, int line);

Stmt *ast_decl(Type type, char *name, Expr *init, int line);
Stmt *ast_assign(char *name, Expr *value, int line);
Stmt *ast_array_decl(Type type, char *name, long length, ExprList *init_list, int line);
/* char s[N] = "text" (length 0: char s[] = "text", sized to fit the text and '\0') */
Stmt *ast_string_decl(Type type, char *name, long length, char *text, int line);
/* target is an Identifier or ArrayIndex; op is -1 for plain '=' */
Stmt *ast_assign_to(Expr *target, int op, Expr *value, int line);
Stmt *ast_incdec(Expr *target, int increment, int line);
Stmt *ast_for(Stmt *init, Expr *cond, Stmt *update, Stmt *body, int line);
Stmt *ast_do_while(Stmt *body, Expr *cond, int line);
Stmt *ast_switch(Expr *value, StmtList *body, int line);
Stmt *ast_case(long value, int is_default, int line);
Stmt *ast_break(int line);
Stmt *ast_continue(int line);
Stmt *ast_call_stmt(Expr *call, int line);
Stmt *ast_group(StmtList *list, int line);
Stmt *ast_print(Expr *value, int line);
Stmt *ast_if(Expr *cond, Stmt *then_branch, Stmt *else_branch, int line);
Stmt *ast_while(Expr *cond, Stmt *body, int line);
Stmt *ast_block(StmtList *body, int line);
Stmt *ast_error(int line);
Stmt *ast_function(Type type, char *name, ParamList *params, StmtList *body, int line);
Stmt *ast_return(Expr *value, int line);
Stmt *ast_printf(char *format, ExprList *args, int line);
Stmt *ast_scanf(char *format, ExprList *args, int line);

StmtList *ast_list_new(void);
StmtList *ast_list_append(StmtList *list, Stmt *stmt);
ExprList *ast_expr_list_new(void);
ExprList *ast_expr_list_append(ExprList *list, Expr *expr);
ParamList *ast_param_list_new(void);
ParamList *ast_param_list_append(ParamList *list, Param param);
RowList *ast_row_list_append(RowList *list, ExprList *row);

/* Helpers. */
const char *type_name(Type type);
/* The type as declared: "double" for a float of 8 bytes, "short", "const int" ... */
const char *declared_type_name(Type type, int size, int is_const);
/* A 64-bit integer as decimal text (buf needs 24 bytes). */
void long_text(long long value, char *buf);
const char *operator_symbol(Operator op);

/* The characters of a literal's text with escapes kept (\n \t \r \0 \\ \" \'):
 * writes them into out (if not NULL) and returns how many there are. */
size_t unescape_text(const char *text, char *out);

/* A char as a quoted constant: 'A', '\n' (buf needs 8 bytes). */
void char_text(long code, char *buf);

/* #include headers seen by the lexer (C style). */
int header_included(const char *name);

/* One piece of a printf format string: literal text (still escaped, exactly
 * as written between the quotes) or a conversion such as %d or %.2f. */
typedef struct {
    int is_conversion;
    char conversion;        /* 'd', 'i', 'u', 'x', 'X', 'o', 'f', 'e', 'E', 'g', 'c' or 's' (or the bad character) */
    int flags;              /* a flag was given: - + 0 # */
    char modifier;          /* a length modifier: 'h', 'l' or 'L' for ll (%lld, %lf), or 0 */
    int precision;          /* digits after %. ; -1 when not given */
    int width;              /* the 49 of %49s; -1 when not given */
    const char *text;       /* literal text, or the whole conversion (%-5d): start and length inside the format */
    size_t length;
} FormatPiece;

/* Reads the next piece of a printf format starting at *pos.
 * Returns 1 for a piece, 0 at the end, -1 for an unsupported conversion
 * (piece->conversion then holds the offending character, or 0 at the end). */
int format_next(const char *format, size_t *pos, FormatPiece *piece);

/* Prints the tree with indentation (the --ast option). */
void ast_print_program(StmtList *program, FILE *out);

/* Prints the tree as a Graphviz digraph (the --dot option, bonus). */
void ast_print_dot(StmtList *program, FILE *out);

#endif
