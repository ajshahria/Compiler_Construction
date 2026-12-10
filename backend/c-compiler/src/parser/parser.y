/*
 * parser.y - Bison grammar of the Tricora mini language.
 *
 * Implements the CFG in docs/grammar.md and builds the AST while parsing.
 * Operator precedence and associativity are declared below (lowest first),
 * which keeps the expression grammar short and conflict-free. The classic
 * dangling-else is resolved by giving ELSE a higher precedence than the
 * if-without-else rule, so an else binds to the nearest if.
 *
 * C style (bonus): besides the manual's plain list of statements, a program
 * may be written as C, with #include lines (handled by the lexer), an
 * `int main() { ... }` function, `return` and `printf("...", ...)`. Rules a
 * grammar cannot express (only one function, called main, at the top level)
 * are checked by the semantic analyzer.
 *
 * Bonus language extensions: for, do-while, switch/case/default, break,
 * continue, x++ / x-- / ++x / --x, compound assignment (+= -= *= /= %= &= |=
 * ^= <<= >>=), arrays (int a[10]; a[i] = e; int b[] = {1, 2}; int m[2][3]),
 * functions with parameters (also arrays), prototypes, calls and return, and
 * char with char arrays (char c = 'A'; char s[] = "hi"; scanf("%s", s)).
 * Everyday C syntax: several variables per declaration (int a = 1, b;), the
 * types double, short, long, long long, unsigned and const, x = y = 0, the
 * ternary c ? a : b, casts (int) x, sizeof, bitwise & | ^ ~ << >>, ++ and --
 * inside expressions (a[i++]), and commas in a for (i = 0, j = n; ...; i++, j--).
 * Assignments themselves are statements, as in the manual's language.
 *
 * Error recovery: the `error` token lets the parser skip to the next ';' or
 * '}' after a syntax error, so several syntax errors can be reported in one run.
 *
 * Written for Bison 2.4 or newer.
 */

%{
#include "ast.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int yylex(void);
void yyerror(const char *message);

extern int yylineno;
StmtList *program_root = NULL;   /* the finished AST */
int parser_errors = 0;            /* number of syntax errors reported */

/* Statements in one: a single one stays itself, several become a group. */
static Stmt *group(StmtList *list, int line)
{
    if (list->count == 1) {
        Stmt *s = list->items[0];
        free(list->items);
        free(list);
        return s;
    }
    return ast_group(list, line);
}

/* int a = 1, b[3];  -> the declarations get their type, in order */
static Stmt *declaration(TypeSpec spec, StmtList *items, int line)
{
    for (size_t i = 0; i < items->count; i++) {
        items->items[i]->as.decl.type = spec.type;
        items->items[i]->as.decl.size = spec.size;
        items->items[i]->as.decl.is_const = spec.is_const;
    }
    return group(items, line);
}

/* A size in brackets is a number or a constant's name. Its value, or 0 for
 * a name (worked out by the semantic analyzer) and -1 for a bad number. */
static long dim_value(Expr *dim)
{
    if (dim->kind == EX_NAME)
        return 0;
    return dim->as.integer > 0 ? (long)dim->as.integer : -1;
}

/* name[dim] or name[dim][dim2] (NULL for []), with its initial values: a
 * list, rows {{1, 2}, {3, 4}} (2D) or a string (char s[] = "hi"). */
static Stmt *array(char *name, int dims, Expr *dim, Expr *dim2, ExprList *init, RowList *rows,
                   char *text, int line)
{
    Stmt *s;
    if (text != NULL)
        s = ast_string_decl(TYPE_INT, name, dim ? dim_value(dim) : 0, text, line);
    else
        s = ast_array_decl(TYPE_INT, name, dim ? dim_value(dim) : 0, init, line);
    s->as.decl.dims = dims;
    s->as.decl.dim = dim;
    s->as.decl.dim2 = dim2;
    s->as.decl.rows = rows;
    if (dims == 2 || (dim != NULL && dim->kind == EX_NAME))
        s->as.decl.length = 0;      /* worked out by the semantic analyzer */
    return s;
}

static Param param(TypeSpec spec, char *name, int is_array, Expr *cols, int line)
{
    Param p;
    memset(&p, 0, sizeof p);
    p.type = spec.type;
    p.size = spec.size;
    p.is_const = spec.is_const;
    p.name = name;
    p.line = line;
    p.is_array = is_array;
    p.cols = cols;
    return p;
}

/* The value an assignment leaves in its target: x, or a[i] again. */
static Expr *target_value(Stmt *assign)
{
    Expr *e = assign->as.assign.index
            ? ast_index(assign->as.assign.name, assign->as.assign.index, assign->line)
            : ast_name(assign->as.assign.name, assign->line);
    if (assign->as.assign.index)
        e->as.index.index2 = assign->as.assign.index2;
    return e;
}

static TypeSpec spec(Type type, long size)
{
    TypeSpec t;
    t.type = type;
    t.size = (int)size;
    t.is_const = 0;
    return t;
}
%}

%error-verbose
%locations

%union {
    char *text;
    long integer;
    long long big;
    double real;
    Type type;
    TypeSpec spec;
    Expr *expr;
    Stmt *stmt;
    StmtList *list;
    ExprList *args;
    ParamList *params;
    Param param;
    RowList *rows;
}

%token <text>    IDENT
%token <big>     INT_LITERAL LONG_LITERAL
%token <real>    FLOAT_LITERAL
%token <integer> INT FLOAT BOOL CHAR LONG      /* type keywords: the size of one value */
%token IF ELSE WHILE PRINT TRUE FALSE
%token EQ NE LE GE AND OR SHL SHR
%token <text>    STRING_LITERAL
%token RETURN VOID PRINTF      /* C style (bonus): int main(), return, printf */
%token SCANF                   /* C style (bonus): scanf("%d", &x) reads input */
%token FOR DO SWITCH CASE DEFAULT BREAK CONTINUE        /* loops and switch (bonus) */
%token INC DEC ADD_ASSIGN SUB_ASSIGN MUL_ASSIGN DIV_ASSIGN MOD_ASSIGN
%token AND_ASSIGN OR_ASSIGN XOR_ASSIGN SHL_ASSIGN SHR_ASSIGN
%token CONST SIZEOF
%token <integer> CHAR_LITERAL  /* 'A': the character's code */

%type <spec> type decl_spec
%type <expr> expression lvalue for_condition dim
%type <stmt> statement block simple_statement assignment for_init for_update declarator
%type <list> statement_list declarator_list assign_list
%type <args> printf_args scanf_args call_args arg_list initializer
%type <rows> row_list
%type <params> parameters parameter_list
%type <param> parameter
%type <integer> case_value compound_op

/* Precedence, lowest to highest. */
%right '?' ':'
%left OR
%left AND
%left '|'
%left '^'
%left '&'
%left EQ NE
%left '<' '>' LE GE
%left SHL SHR
%left '+' '-'
%left '*' '/' '%'
%right '!' '~' UMINUS
%nonassoc SIZEOF_TYPE

/* Dangling else: shifting ELSE is preferred over reducing a plain if. */
%nonassoc IF_WITHOUT_ELSE
%nonassoc ELSE

%start program

%%

program
    : statement_list                         { program_root = $1; }
    ;

statement_list
    : /* empty */                            { $$ = ast_list_new(); }
    | statement_list statement               { $$ = ast_list_append($1, $2); }
    ;

statement
    /* int a = 1, b, c[3];  const double PI = 3.14; */
    : decl_spec declarator_list ';'          { $$ = declaration($1, $2, @1.first_line); }
    | simple_statement ';'                   { $$ = $1; }
    | PRINT expression ';'                   { $$ = ast_print($2, @1.first_line); }
    | IF '(' expression ')' statement %prec IF_WITHOUT_ELSE
                                             { $$ = ast_if($3, $5, NULL, @1.first_line); }
    | IF '(' expression ')' statement ELSE statement
                                             { $$ = ast_if($3, $5, $7, @1.first_line); }
    | WHILE '(' expression ')' statement     { $$ = ast_while($3, $5, @1.first_line); }
    | block                                  { $$ = $1; }
    /* ----- loops and switch (bonus) ----- */
    | DO statement WHILE '(' expression ')' ';'
                                             { $$ = ast_do_while($2, $5, @1.first_line); }
    | DO statement WHILE '(' expression ')' error
                                             { $$ = ast_do_while($2, $5, @1.first_line); }   /* missing ';' (reported) */
    | FOR '(' for_init ';' for_condition ';' for_update ')' statement
                                             { $$ = ast_for($3, $5, $7, $9, @1.first_line); }
    | SWITCH '(' expression ')' '{' statement_list '}'
                                             { $$ = ast_switch($3, $6, @1.first_line); }
    | CASE case_value ':'                    { $$ = ast_case($2, 0, @1.first_line); }
    | DEFAULT ':'                            { $$ = ast_case(0, 1, @1.first_line); }
    | BREAK ';'                              { $$ = ast_break(@1.first_line); }
    | CONTINUE ';'                           { $$ = ast_continue(@1.first_line); }
    /* ----- functions (C style, bonus): int main() { ... }, int f(int a) { ... },
     *       and prototypes: int f(int a);  int f(int); ----- */
    | decl_spec IDENT '(' parameters ')' block
                                             { $$ = ast_function($1.type, $2, $4, $6->as.block, @2.first_line);
                                               $$->as.function.size = $1.size; }
    | VOID IDENT '(' parameters ')' block    { $$ = ast_function(TYPE_VOID, $2, $4, $6->as.block, @2.first_line); }
    | decl_spec IDENT '(' parameters ')' ';' { $$ = ast_function($1.type, $2, $4, NULL, @2.first_line);
                                               $$->as.function.size = $1.size; }
    | VOID IDENT '(' parameters ')' ';'      { $$ = ast_function(TYPE_VOID, $2, $4, NULL, @2.first_line); }
    | IDENT '(' call_args ')' ';'            { $$ = ast_call_stmt(ast_call($1, $3, @1.first_line), @1.first_line); }
    | RETURN expression ';'                  { $$ = ast_return($2, @1.first_line); }
    | RETURN ';'                             { $$ = ast_return(NULL, @1.first_line); }
    | PRINTF '(' STRING_LITERAL printf_args ')' ';'
                                             { $$ = ast_printf($3, $4, @1.first_line); }
    | SCANF '(' STRING_LITERAL scanf_args ')' ';'
                                             { $$ = ast_scanf($3, $4, @1.first_line); }
    | error ';'                             { $$ = ast_error(@1.first_line); yyerrok; }
    | error '}'                              { $$ = ast_error(@1.first_line); yyerrok; }
    ;

/* one variable of a declaration (its type is set by the statement rule) */
declarator
    : IDENT                                  { $$ = ast_decl(TYPE_INT, $1, NULL, @1.first_line); }
    | IDENT '=' expression                   { $$ = ast_decl(TYPE_INT, $1, $3, @1.first_line); }
    | IDENT '[' dim ']'                      { $$ = array($1, 1, $3, NULL, NULL, NULL, NULL, @1.first_line); }
    | IDENT '[' dim ']' '=' initializer      { $$ = array($1, 1, $3, NULL, $6, NULL, NULL, @1.first_line); }
    | IDENT '[' ']' '=' initializer          { $$ = array($1, 1, NULL, NULL, $5, NULL, NULL, @1.first_line); }
    /* char name[10] = "Ada";  char name[] = "Ada";  (a string in a char array, bonus) */
    | IDENT '[' dim ']' '=' STRING_LITERAL   { $$ = array($1, 1, $3, NULL, NULL, NULL, $6, @1.first_line); }
    | IDENT '[' ']' '=' STRING_LITERAL       { $$ = array($1, 1, NULL, NULL, NULL, NULL, $5, @1.first_line); }
    /* 2D: int m[2][3];  int m[2][3] = {{1, 2, 3}, {4, 5, 6}};  int m[][3] = {1, 2, 3, 4, 5, 6}; */
    | IDENT '[' dim ']' '[' dim ']'          { $$ = array($1, 2, $3, $6, NULL, NULL, NULL, @1.first_line); }
    | IDENT '[' dim ']' '[' dim ']' '=' initializer
                                             { $$ = array($1, 2, $3, $6, $9, NULL, NULL, @1.first_line); }
    | IDENT '[' dim ']' '[' dim ']' '=' '{' row_list '}'
                                             { $$ = array($1, 2, $3, $6, NULL, $10, NULL, @1.first_line); }
    | IDENT '[' ']' '[' dim ']' '=' initializer
                                             { $$ = array($1, 2, NULL, $5, $8, NULL, NULL, @1.first_line); }
    | IDENT '[' ']' '[' dim ']' '=' '{' row_list '}'
                                             { $$ = array($1, 2, NULL, $5, NULL, $9, NULL, @1.first_line); }
    ;

declarator_list
    : declarator                             { $$ = ast_list_append(NULL, $1); }
    | declarator_list ',' declarator         { $$ = ast_list_append($1, $3); }
    ;

/* an array size: a number, or a const int's name */
dim
    : INT_LITERAL                            { $$ = ast_int($1, @1.first_line); }
    | IDENT                                  { $$ = ast_name($1, @1.first_line); }
    ;

row_list
    : initializer                            { $$ = ast_row_list_append(NULL, $1); }
    | row_list ',' initializer               { $$ = ast_row_list_append($1, $3); }
    ;

/* Assignments, usable as statements and in the parts of a for loop. */
simple_statement
    : assignment                             { $$ = $1; }
    | lvalue compound_op expression          { $$ = ast_assign_to($1, (int)$2, $3, @1.first_line); }
    | lvalue INC                             { $$ = ast_incdec($1, 1, @2.first_line); }
    | lvalue DEC                             { $$ = ast_incdec($1, 0, @2.first_line); }
    | INC lvalue                             { $$ = ast_incdec($2, 1, @1.first_line); }
    | DEC lvalue                             { $$ = ast_incdec($2, 0, @1.first_line); }
    ;

/* x = e, and x = y = e (y = e first, then x = y) */
assignment
    : lvalue '=' expression                  { $$ = ast_assign_to($1, -1, $3, @2.first_line); }
    | lvalue '=' assignment
        {
            Stmt *last = $3->kind == ST_GROUP ? $3->as.block->items[$3->as.block->count - 1] : $3;
            StmtList *list = $3->kind == ST_GROUP ? $3->as.block : ast_list_append(NULL, $3);
            $$ = ast_group(ast_list_append(list, ast_assign_to($1, -1, target_value(last), @2.first_line)),
                           @2.first_line);
        }
    ;

compound_op
    : ADD_ASSIGN                             { $$ = OP_ADD; }
    | SUB_ASSIGN                             { $$ = OP_SUB; }
    | MUL_ASSIGN                             { $$ = OP_MUL; }
    | DIV_ASSIGN                             { $$ = OP_DIV; }
    | MOD_ASSIGN                             { $$ = OP_MOD; }
    | AND_ASSIGN                             { $$ = OP_BAND; }
    | OR_ASSIGN                              { $$ = OP_BOR; }
    | XOR_ASSIGN                             { $$ = OP_XOR; }
    | SHL_ASSIGN                             { $$ = OP_SHL; }
    | SHR_ASSIGN                             { $$ = OP_SHR; }
    ;

/* i = 0, j = n   and   i++, j-- */
assign_list
    : simple_statement                       { $$ = ast_list_append(NULL, $1); }
    | assign_list ',' simple_statement       { $$ = ast_list_append($1, $3); }
    ;

/* The left side of an assignment: a variable or an array element. */
lvalue
    : IDENT                                  { $$ = ast_name($1, @1.first_line); }
    | IDENT '[' expression ']'               { $$ = ast_index($1, $3, @1.first_line); }
    | IDENT '[' expression ']' '[' expression ']'
                                             { $$ = ast_index($1, $3, @1.first_line);
                                               $$->as.index.index2 = $6; }
    ;

for_init
    : /* empty */                            { $$ = NULL; }
    | decl_spec declarator_list              { $$ = declaration($1, $2, @1.first_line); }
    | assign_list                            { $$ = group($1, @1.first_line); }
    ;

for_condition
    : /* empty: always true */               { $$ = NULL; }
    | expression                             { $$ = $1; }
    ;

for_update
    : /* empty */                            { $$ = NULL; }
    | assign_list                            { $$ = group($1, @1.first_line); }
    ;

case_value
    : INT_LITERAL                            { $$ = (long)$1; }
    | '-' INT_LITERAL                        { $$ = -(long)$2; }
    | CHAR_LITERAL                           { $$ = $1; }
    ;

/* int a[3] = {1, 2, 3}; */
initializer
    : '{' arg_list '}'                       { $$ = $2; }
    ;

parameters
    : /* empty */                            { $$ = ast_param_list_new(); }
    | VOID                                   { $$ = ast_param_list_new(); }
    | parameter_list                         { $$ = $1; }
    ;

parameter_list
    : parameter                              { $$ = ast_param_list_append(NULL, $1); }
    | parameter_list ',' parameter           { $$ = ast_param_list_append($1, $3); }
    ;

/* int n, int a[], int a[10] (the size is ignored, as in C), int m[][3],
 * and in a prototype the name may be left out: int, int[] */
parameter
    : decl_spec IDENT                        { $$ = param($1, $2, 0, NULL, @2.first_line); }
    | decl_spec                              { $$ = param($1, NULL, 0, NULL, @1.first_line); }
    | decl_spec IDENT '[' ']'                { $$ = param($1, $2, 1, NULL, @2.first_line); }
    | decl_spec IDENT '[' dim ']'            { $$ = param($1, $2, 1, NULL, @2.first_line); }
    | decl_spec IDENT '[' ']' '[' dim ']'    { $$ = param($1, $2, 1, $6, @2.first_line); }
    | decl_spec IDENT '[' dim ']' '[' dim ']'
                                             { $$ = param($1, $2, 1, $7, @2.first_line); }
    | decl_spec '[' ']'                      { $$ = param($1, NULL, 1, NULL, @1.first_line); }
    ;

call_args
    : /* empty */                            { $$ = ast_expr_list_new(); }
    | arg_list                               { $$ = $1; }
    ;

arg_list
    : expression                             { $$ = ast_expr_list_append(NULL, $1); }
    | arg_list ',' expression                { $$ = ast_expr_list_append($1, $3); }
    ;

printf_args
    : /* empty */                            { $$ = ast_expr_list_new(); }
    | printf_args ',' expression             { $$ = ast_expr_list_append($1, $3); }
    ;

/* scanf reads into variables, each passed by address: &x. A char array
 * for %s is passed by its name alone (the semantic analyzer checks which
 * conversion needs which form). */
scanf_args
    : /* empty */                            { $$ = ast_expr_list_new(); }
    | scanf_args ',' '&' IDENT               { Expr *e = ast_name($4, @4.first_line);
                                               e->by_address = 1;
                                               $$ = ast_expr_list_append($1, e); }
    | scanf_args ',' '&' IDENT '[' expression ']'
                                             { Expr *e = ast_index($4, $6, @4.first_line);
                                               e->by_address = 1;
                                               $$ = ast_expr_list_append($1, e); }
    | scanf_args ',' '&' IDENT '[' expression ']' '[' expression ']'
                                             { Expr *e = ast_index($4, $6, @4.first_line);
                                               e->as.index.index2 = $9;
                                               e->by_address = 1;
                                               $$ = ast_expr_list_append($1, e); }
    | scanf_args ',' IDENT                   { $$ = ast_expr_list_append($1, ast_name($3, @3.first_line)); }
    ;

block
    : '{' statement_list '}'                 { $$ = ast_block($2, @1.first_line); }
    ;

decl_spec
    : type                                   { $$ = $1; }
    | CONST type                             { $$ = $2; $$.is_const = 1; }
    ;

type
    : INT                                    { $$ = spec(TYPE_INT, $1); }
    | FLOAT                                  { $$ = spec(TYPE_FLOAT, $1); }
    | BOOL                                   { $$ = spec(TYPE_BOOL, $1); }
    | CHAR                                   { $$ = spec(TYPE_CHAR, $1); }
    | LONG                                   { $$ = spec(TYPE_LONG, $1); }
    ;

expression
    : INT_LITERAL                            { $$ = ast_int($1, @1.first_line); }
    | LONG_LITERAL                           { $$ = ast_int($1, @1.first_line); $$->type = TYPE_LONG; }
    | FLOAT_LITERAL                          { $$ = ast_float($1, @1.first_line); }
    | TRUE                                   { $$ = ast_bool(1, @1.first_line); }
    | FALSE                                  { $$ = ast_bool(0, @1.first_line); }
    | CHAR_LITERAL                           { $$ = ast_char($1, @1.first_line); }
    | lvalue                                 { $$ = $1; }
    | IDENT '(' call_args ')'                { $$ = ast_call($1, $3, @1.first_line); }
    | '(' expression ')'                     { $$ = $2; }
    | expression '+' expression              { $$ = ast_binary(OP_ADD, $1, $3, @2.first_line); }
    | expression '-' expression              { $$ = ast_binary(OP_SUB, $1, $3, @2.first_line); }
    | expression '*' expression              { $$ = ast_binary(OP_MUL, $1, $3, @2.first_line); }
    | expression '/' expression              { $$ = ast_binary(OP_DIV, $1, $3, @2.first_line); }
    | expression '%' expression              { $$ = ast_binary(OP_MOD, $1, $3, @2.first_line); }
    | expression '<' expression              { $$ = ast_binary(OP_LT,  $1, $3, @2.first_line); }
    | expression '>' expression              { $$ = ast_binary(OP_GT,  $1, $3, @2.first_line); }
    | expression LE expression               { $$ = ast_binary(OP_LE,  $1, $3, @2.first_line); }
    | expression GE expression               { $$ = ast_binary(OP_GE,  $1, $3, @2.first_line); }
    | expression EQ expression               { $$ = ast_binary(OP_EQ,  $1, $3, @2.first_line); }
    | expression NE expression               { $$ = ast_binary(OP_NE,  $1, $3, @2.first_line); }
    | expression AND expression              { $$ = ast_binary(OP_AND, $1, $3, @2.first_line); }
    | expression OR expression               { $$ = ast_binary(OP_OR,  $1, $3, @2.first_line); }
    | expression '&' expression              { $$ = ast_binary(OP_BAND, $1, $3, @2.first_line); }
    | expression '|' expression              { $$ = ast_binary(OP_BOR, $1, $3, @2.first_line); }
    | expression '^' expression              { $$ = ast_binary(OP_XOR, $1, $3, @2.first_line); }
    | expression SHL expression              { $$ = ast_binary(OP_SHL, $1, $3, @2.first_line); }
    | expression SHR expression              { $$ = ast_binary(OP_SHR, $1, $3, @2.first_line); }
    | expression '?' expression ':' expression
                                             { $$ = ast_ternary($1, $3, $5, @2.first_line); }
    | '!' expression                         { $$ = ast_unary(OP_NOT, $2, @1.first_line); }
    | '~' expression                         { $$ = ast_unary(OP_BNOT, $2, @1.first_line); }
    | '-' expression %prec UMINUS            { $$ = ast_unary(OP_NEG, $2, @1.first_line); }
    | '(' type ')' expression %prec UMINUS   { $$ = ast_cast($2, $4, @1.first_line); }
    | SIZEOF expression %prec UMINUS         { $$ = ast_sizeof($2, @1.first_line); }
    | SIZEOF '(' type ')' %prec SIZEOF_TYPE  { $$ = ast_int($3.size, @1.first_line); }
    | lvalue INC                             { $$ = ast_incdec_expr($1, 1, 0, @2.first_line); }
    | lvalue DEC                             { $$ = ast_incdec_expr($1, 0, 0, @2.first_line); }
    | INC lvalue                             { $$ = ast_incdec_expr($2, 1, 1, @1.first_line); }
    | DEC lvalue                             { $$ = ast_incdec_expr($2, 0, 1, @1.first_line); }
    ;

%%

/* Called by Bison on a syntax error. yylloc holds the offending token's line.
 * When that token starts a new line and the previous line did not end with
 * ';', '{' or '}', the real mistake is almost always a missing ';' at the end
 * of the previous line, so that line is reported. */
void yyerror(const char *message)
{
    extern int previous_token_line, previous_token;
    const char *prefix = "syntax error, ";
    int previous_line_complete = previous_token == ';' || previous_token == '{' || previous_token == '}';

    if (strncmp(message, prefix, strlen(prefix)) == 0)
        message += strlen(prefix);          /* avoid "syntax error: syntax error" */

    if (yylloc.first_line > previous_token_line && !previous_line_complete)
        fprintf(stderr, "line %d: syntax error: %s on line %d (missing ';' at the end of line %d?)\n",
                previous_token_line, message, yylloc.first_line, previous_token_line);
    else
        fprintf(stderr, "line %d: syntax error: %s\n", yylloc.first_line, message);
    parser_errors++;
}
