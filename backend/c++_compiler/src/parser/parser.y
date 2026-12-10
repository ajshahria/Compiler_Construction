/* parser.y - Phase 2: Syntax analysis (Bison). Builds the AST.
 *
 * Grammar (see docs/grammar.md). A program is a list of statements; 'int main() { ... }'
 * is accepted as a statement whose body becomes a block, so both the lab manual's
 * top-level programs and ordinary C++ programs work.
 *
 * Operator precedence (low -> high): ?:  ||  &&  |  ^  &  == !=  < > <= >=  << >>  + -  * / %
 * then the unary operators (! ~ - casts sizeof ++ --), as in C++.
 * In a cout chain '<<' separates the items: cout << a << b prints a then b (write
 * cout << (a << b) for a shift).
 * Dangling else is resolved with %prec: else binds to the nearest if.
 * Error recovery: 'error ;' skips to the end of a bad statement,
 * 'error }' skips to the end of a bad block.
 *
 * Shorthand is rewritten into core nodes right here in the parser:
 *   x++ / ++x  ->  x = x + 1      a[i]++  ->  a[i] = a[i] + 1      x += e  ->  x = x + e
 *   x = y = 0  ->  y = 0; x = y     for(i;c;s) b  ->  { i; while(c) b step s }
 * for (int x : arr) b  ->  a ForEach node, lowered to an index loop by the semantic analyzer.
 * 'int a = 1, b[3];' gives a DeclGroup: the declarations in order, without a scope of their own
 * (so does 'i = 0, j = 4' in a for loop).
 * Types: int, float, double (a float), bool, char, string, short / long / unsigned (ints) and
 * long long (64 bits); 'const' in front of any of them.
 *
 * Bonus: arrays (int a[5]; int b[] = {1, 2}; int m[2][3]; a[i]; m[i][j]) and functions
 * (int f(int x) { ... }, void g() { ... }, calls f(1) as expressions or statements;
 * prototypes, array parameters int a[], references int& x, default values int x = 1).
 * Beyond the manual: char ('A'), char arrays (char s[10] = "hi"; cin >> s; cout << s)
 * and std::string (string s = "hi"; s + t; s == t; to_string(n)). A literal "text" or 'c' written
 * directly in a cout chain stays a plain text item.
 */
%code {   /* after the %union below: the helpers use TypeSpec */
#include <cstdio>
#include <cstdlib>
#include <string>
#include "ast.h"
#include "diagnostics.h"

extern int yylex();
extern int yylineno;
extern int g_lastLexErrorLine;
void yyerror(const char* msg);

BlockNode* g_program = NULL;   /* root of the AST, read by main */

/* Facts about 'main' collected while parsing; main.cpp turns them into errors. */
int   g_mainCount = 0;         /* how many main() definitions were found */
int   g_secondMainLine = 0;    /* line of the 2nd definition (redefinition error) */
int   g_mainVoidLine = 0;      /* line of 'void main' (main must return int) */
Node* g_mainBlock = NULL;      /* the body block of the first main() */

static Node* registerMain(Node* body, int line, bool isVoid) {
    g_mainCount++;
    if (g_mainCount == 1) g_mainBlock = body;
    else if (!g_secondMainLine) g_secondMainLine = line;
    if (isVoid && !g_mainVoidLine) g_mainVoidLine = line;
    return body;
}

static TypeSpec spec(Type t, long long size) {
    TypeSpec s; s.t = t; s.size = (int)size; s.isConst = false;
    return s;
}

/* target = value, where target is a variable (Ident) or an element (Index) */
static AssignNode* assignTo(Node* target, Node* value) {
    if (target->kind == NodeKind::Ident) {
        IdentNode* id = static_cast<IdentNode*>(target);
        AssignNode* a = new AssignNode(id->name, value, id->line);
        delete id;
        return a;
    }
    IndexNode* x = static_cast<IndexNode*>(target);
    AssignNode* a = new AssignNode(x->name, value, x->line, x->index, x->index2);
    x->index = x->index2 = NULL;
    delete x;
    return a;
}

/* target = target <op> rhs  (x++, a[i]--, and x op= e) */
static AssignNode* compound(Node* target, const std::string& op, Node* rhs, int line) {
    AssignNode* a;
    if (target->kind == NodeKind::Ident) {
        a = new AssignNode(static_cast<IdentNode*>(target)->name, new BinaryNode(op, target, rhs, line), target->line);
    } else {
        IndexNode* x = static_cast<IndexNode*>(target);
        a = new AssignNode(x->name, new BinaryNode(op, x, rhs, line), x->line, x->index, x->index2);
    }
    return a;
}

/* x op= e: the token's value is the operator ('L' for <<=, 'R' for >>=) */
static Node* compoundAssign(Node* target, long long op, Node* rhs, int line) {
    std::string o = op == 'L' ? "<<" : op == 'R' ? ">>" : std::string(1, (char)op);
    AssignNode* a = compound(target, o, rhs, line);
    a->compound = true;
    return a;
}

/* add one statement to a statement list without a scope (a DeclGroup) */
static Node* group(Node* list, Node* item) {
    BlockNode* g;
    if (list->kind == NodeKind::DeclGroup) g = static_cast<BlockNode*>(list);
    else { g = new BlockNode(NodeKind::DeclGroup, list->line); g->stmts.push_back(list); }
    g->stmts.push_back(item);
    return g;
}

/* x = y = ... : the chain so far assigns its last variable; 'target' takes that variable next */
static Node* chain(Node* target, BlockNode* rest) {
    AssignNode* last = static_cast<AssignNode*>(rest->stmts.back());
    rest->stmts.push_back(assignTo(target, new IdentNode(last->name, last->line)));
    return rest;
}

/* the size between [ and ]: a positive number (-1: a bad one), or 0 and the name of a const int */
static long dimValue(Node* dim, std::string& name) {
    long v = 0;
    if (dim->kind == NodeKind::Ident) name = static_cast<IdentNode*>(dim)->name;
    else { long long n = static_cast<IntLitNode*>(dim)->value; v = n > 0 ? (long)n : -1; }
    delete dim;
    return v;
}

/* an array declarator: name[length] = { values } (no length: taken from the values) */
static Node* arrayDecl(char* name, Node* dim, CallNode* values, int line) {
    VarDeclNode* d = new VarDeclNode(TY_ERROR, name, NULL, line);
    if (values) { d->initList = values->args; delete values; }
    long length = dim ? dimValue(dim, d->lengthName) : 0;
    d->length = length > 0 ? length : (long)d->initList.size();
    if (d->length <= 0) d->length = -1;          /* reported by the semantic analyzer */
    free(name);
    return d;
}

/* a char array declarator: name[length] = "text" (no length: the text and its '\0') */
static Node* textDecl(char* name, Node* dim, char* text, int line) {
    VarDeclNode* d = new VarDeclNode(TY_ERROR, name, NULL, line);
    d->hasText = true;
    d->text = text;
    long length = dim ? dimValue(dim, d->lengthName) : 0;
    d->length = length != 0 ? length : (long)d->text.size() + 1;
    free(name);
    free(text);
    return d;
}

/* a 2D array declarator: name[rows][cols] = { values } or = { {row}, {row} }
 * (no row count: one row per {row}). length is the row count here. */
static Node* matrixDecl(char* name, Node* rows, Node* cols, CallNode* values, BlockNode* rowList, int line) {
    VarDeclNode* d = new VarDeclNode(TY_ERROR, name, NULL, line);
    long r = rows ? dimValue(rows, d->lengthName) : 0;
    d->cols = dimValue(cols, d->colsName);
    if (values) { d->initList = values->args; delete values; }
    if (rowList) {
        for (size_t k = 0; k < rowList->stmts.size(); k++) {
            CallNode* row = static_cast<CallNode*>(rowList->stmts[k]);
            d->rowSizes.push_back((long)row->args.size());
            d->initList.insert(d->initList.end(), row->args.begin(), row->args.end());
            row->args.clear();
            delete row;
        }
        rowList->stmts.clear();
        delete rowList;
    }
    if (!rows) r = (long)d->rowSizes.size();
    d->length = r != 0 ? r : (d->lengthName.empty() ? -1 : 1);
    free(name);
    return d;
}

/* one parameter: 'kind' is PARAM_VALUE, PARAM_ARRAY or PARAM_REF (a const reference is a value) */
static FunctionNode* param(TypeSpec t, char* name, int kind, Node* cols, Node* def, int line) {
    FunctionNode* f = new FunctionNode(TY_VOID, "", NULL, line);
    Param p;
    p.type = t.t; p.size = t.size; p.isConst = t.isConst; p.line = line;
    p.kind = kind == PARAM_REF && t.isConst ? PARAM_VALUE : kind;
    if (name) { p.name = name; free(name); }
    if (cols) p.cols = dimValue(cols, p.colsName);   /* a const int's name: resolved by the semantic analyzer */
    p.defaultValue = def;
    f->params.push_back(p);
    return f;
}

static Node* function(TypeSpec t, char* name, FunctionNode* params, Node* body, int line) {
    params->retType = t.t; params->name = name; params->line = line;
    params->body = static_cast<BlockNode*>(body);
    free(name);
    return params;
}

/* a cast: (int)x, int(x), static_cast<int>(x) */
static Node* cast(TypeSpec t, Node* e, int line) {
    UnaryNode* u = new UnaryNode(std::string("(") + typeName(t.t) + ")", e, line);
    u->castTo = t.t;
    return u;
}

/* one 'cout << item': a literal "text" or 'c' written directly is printed as text */
static CoutItem coutItem(Node* e) {
    CoutItem it; it.kind = 0; it.expr = e;
    if (e->kind == NodeKind::StrLit) { it.kind = 1; it.text = static_cast<StrLitNode*>(e)->text; }
    else if (e->kind == NodeKind::CharLit) { it.kind = 1; it.text = std::string(1, (char)static_cast<CharLitNode*>(e)->value); }
    if (it.kind == 1) { delete e; it.expr = NULL; }
    return it;
}

/* give the declarator of 'int a = 2;' its type */
static Node* finishDecl(TypeSpec t, Node* decl) {
    VarDeclNode* d = static_cast<VarDeclNode*>(decl);
    d->declType = t.t;
    d->size = t.size;
    d->isConst = t.isConst;
    return decl;
}

/* 'int a, b = 2;' : every declarator gets the type; one declarator is returned alone */
static Node* finishDecls(TypeSpec t, BlockNode* list) {
    for (size_t k = 0; k < list->stmts.size(); k++) finishDecl(t, list->stmts[k]);
    if (list->stmts.size() != 1) return list;
    Node* d = list->stmts[0];
    list->stmts.clear();
    delete list;
    return d;
}
}

%error-verbose
%locations

%code requires {
#include "ast.h"
/* a type as written: its Type, its size in bytes (double 8, float 4, ...) and 'const' */
struct TypeSpec { Type t; int size; bool isConst; };
}

%union {
    long long   ival;
    double      fval;
    char*       sval;
    TypeSpec    tval;
    Node*       node;
    BlockNode*  block;
    CoutNode*   coutn;
    CinNode*    cinn;
    SwitchNode* swn;
    CallNode*   args;       /* a list of expressions (call arguments, array values) */
    FunctionNode* func;     /* a list of parameters */
}

%token <ival> KW_INT KW_FLOAT KW_BOOL KW_CHAR KW_STRING   /* the value: the size in bytes */
%token KW_IF KW_ELSE KW_WHILE KW_PRINT KW_TRUE KW_FALSE
%token KW_FOR KW_DO KW_SWITCH KW_CASE KW_DEFAULT KW_BREAK KW_CONTINUE KW_RETURN
%token STR_LEN                     /* .length() / .size() after a string's name */
%token KW_MAIN KW_VOID KW_TO_STRING KW_CONST KW_SIZEOF KW_STATIC_CAST
%token KW_COUT KW_CIN KW_ENDL SHL SHR INC DEC
%token <ival> INT_LIT LONG_LIT CHAR_LIT ASSIGN_OP
%token <fval> FLOAT_LIT
%token <sval> IDENTIFIER STRING_LIT
%token LE GE EQ NE AND OR

%type <tval>  type base_type
%type <ival>  case_value
%type <node>  stmt decl declarator assign_stmt simple_assign assign_list if_stmt while_stmt do_stmt for_stmt
%type <node>  print_stmt return_stmt main_def expr block lvalue dim
%type <node>  for_init for_cond for_step
%type <block> stmt_list program declarator_list chain_tail row_list
%type <coutn> cout_stmt cout_list
%type <cinn>  cin_stmt cin_list
%type <swn>   switch_stmt case_list
%type <node>  function_def call_stmt
%type <args>  call_args arg_list
%type <func>  params param_list param

%nonassoc LOWER_THAN_ELSE
%nonassoc KW_ELSE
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

%%

program
    : stmt_list                 { g_program = $1; $$ = $1; }
    ;

stmt_list
    : /* empty */               { $$ = new BlockNode(NodeKind::Program, yylineno); }
    | stmt_list stmt            { if ($2) $1->stmts.push_back($2); $$ = $1; }
    ;

stmt
    : decl
    | assign_stmt
    | if_stmt
    | while_stmt
    | do_stmt
    | for_stmt
    | print_stmt
    | return_stmt
    | main_def
    | function_def
    | call_stmt
    | block
    | cout_stmt                 { $$ = $1; }
    | cin_stmt                  { $$ = $1; }
    | switch_stmt               { $$ = $1; }
    | KW_BREAK ';'              { $$ = new JumpNode(NodeKind::Break, @1.first_line); }
    | KW_CONTINUE ';'           { $$ = new JumpNode(NodeKind::Continue, @1.first_line); }
    | ';'                       { $$ = new BlockNode(NodeKind::Block, @1.first_line); }
    | error ';'                 { yyerrok; $$ = NULL; }
    ;

block
    : '{' stmt_list '}'         { $2->kind = NodeKind::Block; $$ = $2; }
    | '{' stmt_list error '}'   { yyerrok; $2->kind = NodeKind::Block; $$ = $2; }
    ;

/* int main() { ... }  -- the body is an ordinary block */
main_def
    : KW_INT KW_MAIN '(' ')' block              { $$ = registerMain($5, @1.first_line, false); }
    | KW_INT KW_MAIN '(' KW_VOID ')' block      { $$ = registerMain($6, @1.first_line, false); }
    | KW_VOID KW_MAIN '(' ')' block             { $$ = registerMain($5, @1.first_line, true); }
    | KW_MAIN '(' ')' block
        { reportError(PH_SYNTAX, @1.first_line, "'main' has no return type: write 'int main()'");
          $$ = registerMain($4, @1.first_line, false); }
    ;

/* int f(int a, float b) { ... }   void g() { ... }   int f(int, float);  (bonus) */
function_def
    : type IDENTIFIER '(' params ')' block      { $$ = function($1, $2, $4, $6, @2.first_line); }
    | KW_VOID IDENTIFIER '(' params ')' block   { $$ = function(spec(TY_VOID, 0), $2, $4, $6, @2.first_line); }
    | type IDENTIFIER '(' params ')' ';'        { $$ = function($1, $2, $4, NULL, @2.first_line); }
    | KW_VOID IDENTIFIER '(' params ')' ';'     { $$ = function(spec(TY_VOID, 0), $2, $4, NULL, @2.first_line); }
    ;

params
    : /* empty */               { $$ = new FunctionNode(TY_VOID, "", NULL, yylineno); }
    | KW_VOID                   { $$ = new FunctionNode(TY_VOID, "", NULL, yylineno); }
    | param_list                { $$ = $1; }
    ;

param_list
    : param                     { $$ = $1; }
    | param_list ',' param      { $1->params.push_back($3->params[0]); delete $3; $$ = $1; }
    ;

/* int x   int   int& x   int a[]   int m[][3]   int x = 1 */
param
    : type IDENTIFIER                       { $$ = param($1, $2, PARAM_VALUE, NULL, NULL, @2.first_line); }
    | type                                  { $$ = param($1, NULL, PARAM_VALUE, NULL, NULL, @1.first_line); }
    | type '&' IDENTIFIER                   { $$ = param($1, $3, PARAM_REF, NULL, NULL, @3.first_line); }
    | type '&'                              { $$ = param($1, NULL, PARAM_REF, NULL, NULL, @1.first_line); }
    | type IDENTIFIER '[' ']'               { $$ = param($1, $2, PARAM_ARRAY, NULL, NULL, @2.first_line); }
    | type IDENTIFIER '[' dim ']'           { delete $4; $$ = param($1, $2, PARAM_ARRAY, NULL, NULL, @2.first_line); }
    | type IDENTIFIER '[' ']' '[' dim ']'   { $$ = param($1, $2, PARAM_ARRAY, $6, NULL, @2.first_line); }
    | type IDENTIFIER '[' dim ']' '[' dim ']'
                                            { delete $4; $$ = param($1, $2, PARAM_ARRAY, $7, NULL, @2.first_line); }
    | type IDENTIFIER '=' expr              { $$ = param($1, $2, PARAM_VALUE, NULL, $4, @2.first_line); }
    ;

/* f(a, b);  a call whose value is not used (bonus) */
call_stmt
    : IDENTIFIER '(' call_args ')' ';'   { $3->name = $1; $3->line = @1.first_line; $$ = $3; free($1); }
    ;

call_args
    : /* empty */               { $$ = new CallNode("", yylineno); }
    | arg_list                  { $$ = $1; }
    ;

arg_list
    : expr                      { $$ = new CallNode("", @1.first_line); $$->args.push_back($1); }
    | arg_list ',' expr         { $1->args.push_back($3); $$ = $1; }
    ;

type
    : base_type                 { $$ = $1; }
    | KW_CONST base_type        { $$ = $2; $$.isConst = true; }
    ;

base_type
    : KW_INT                    { $$ = spec($1 == 8 ? TY_LONG : TY_INT, $1); }
    | KW_FLOAT                  { $$ = spec(TY_FLOAT, $1); }
    | KW_BOOL                   { $$ = spec(TY_BOOL, $1); }
    | KW_CHAR                   { $$ = spec(TY_CHAR, $1); }
    | KW_STRING                 { $$ = spec(TY_STRING, $1); }
    ;

decl
    : type declarator_list ';'  { $$ = finishDecls($1, $2); }
    ;

/* int a = 1, b, c[3];  -- one or more declarators */
declarator_list
    : declarator                { $$ = new BlockNode(NodeKind::DeclGroup, @1.first_line); $$->stmts.push_back($1); }
    | declarator_list ',' declarator
                                { $1->stmts.push_back($3); $$ = $1; }
    ;

declarator
    : IDENTIFIER                { $$ = new VarDeclNode(TY_ERROR, $1, NULL, @1.first_line); free($1); }
    | IDENTIFIER '=' expr       { $$ = new VarDeclNode(TY_ERROR, $1, $3, @1.first_line); free($1); }
    | IDENTIFIER '[' dim ']'                            { $$ = arrayDecl($1, $3, NULL, @1.first_line); }
    | IDENTIFIER '[' dim ']' '=' '{' arg_list '}'       { $$ = arrayDecl($1, $3, $7, @1.first_line); }
    | IDENTIFIER '[' ']' '=' '{' arg_list '}'           { $$ = arrayDecl($1, NULL, $6, @1.first_line); }
    | IDENTIFIER '[' dim ']' '=' STRING_LIT             { $$ = textDecl($1, $3, $6, @1.first_line); }
    | IDENTIFIER '[' ']' '=' STRING_LIT                 { $$ = textDecl($1, NULL, $5, @1.first_line); }
    /* 2D arrays */
    | IDENTIFIER '[' dim ']' '[' dim ']'                { $$ = matrixDecl($1, $3, $6, NULL, NULL, @1.first_line); }
    | IDENTIFIER '[' dim ']' '[' dim ']' '=' '{' arg_list '}'
                                                        { $$ = matrixDecl($1, $3, $6, $10, NULL, @1.first_line); }
    | IDENTIFIER '[' dim ']' '[' dim ']' '=' '{' row_list '}'
                                                        { $$ = matrixDecl($1, $3, $6, NULL, $10, @1.first_line); }
    | IDENTIFIER '[' ']' '[' dim ']' '=' '{' row_list '}'
                                                        { $$ = matrixDecl($1, NULL, $5, NULL, $9, @1.first_line); }
    ;

/* an array size: a number, or the name of a const int */
dim
    : INT_LIT                   { $$ = new IntLitNode($1, @1.first_line); }
    | IDENTIFIER                { $$ = new IdentNode($1, @1.first_line); free($1); }
    ;

/* {1, 2}, {3, 4}  -- the rows of a 2D array's values */
row_list
    : '{' arg_list '}'          { $$ = new BlockNode(NodeKind::DeclGroup, @1.first_line); $$->stmts.push_back($2); }
    | row_list ',' '{' arg_list '}'
                                { $1->stmts.push_back($4); $$ = $1; }
    ;

assign_stmt
    : simple_assign ';'         { $$ = $1; }
    ;

/* a variable or an element: x  a[i]  m[i][j] */
lvalue
    : IDENTIFIER                { $$ = new IdentNode($1, @1.first_line); free($1); }
    | IDENTIFIER '[' expr ']'   { $$ = new IndexNode($1, $3, @1.first_line); free($1); }
    | IDENTIFIER '[' expr ']' '[' expr ']'
                                { $$ = new IndexNode($1, $3, @1.first_line, $6); free($1); }
    ;

/* an assignment without its ';' (also used inside for(...)) */
simple_assign
    : lvalue '=' expr           { $$ = assignTo($1, $3); }
    | lvalue '=' chain_tail     { $$ = chain($1, $3); }
    | lvalue ASSIGN_OP expr     { $$ = compoundAssign($1, $2, $3, @2.first_line); }
    | lvalue INC                { $$ = compound($1, "+", new IntLitNode(1, @1.first_line), @1.first_line); }
    | lvalue DEC                { $$ = compound($1, "-", new IntLitNode(1, @1.first_line), @1.first_line); }
    | INC lvalue                { $$ = compound($2, "+", new IntLitNode(1, @1.first_line), @1.first_line); }
    | DEC lvalue                { $$ = compound($2, "-", new IntLitNode(1, @1.first_line), @1.first_line); }
    ;

/* y = z = e  in  x = y = z = e : the assignments in the order they run */
chain_tail
    : IDENTIFIER '=' expr
        { $$ = new BlockNode(NodeKind::DeclGroup, @1.first_line);
          $$->stmts.push_back(new AssignNode($1, $3, @1.first_line)); free($1); }
    | IDENTIFIER '=' chain_tail
        { $$ = static_cast<BlockNode*>(chain(new IdentNode($1, @1.first_line), $3)); free($1); }
    ;

/* i = 0, j = 4  in a for loop */
assign_list
    : simple_assign             { $$ = $1; }
    | assign_list ',' simple_assign
                                { $$ = group($1, $3); }
    ;

if_stmt
    : KW_IF '(' expr ')' stmt %prec LOWER_THAN_ELSE
                                { $$ = new IfNode($3, $5, NULL, @1.first_line); }
    | KW_IF '(' expr ')' stmt KW_ELSE stmt
                                { $$ = new IfNode($3, $5, $7, @1.first_line); }
    ;

while_stmt
    : KW_WHILE '(' expr ')' stmt  { $$ = new WhileNode($3, $5, @1.first_line); }
    ;

do_stmt
    : KW_DO stmt KW_WHILE '(' expr ')' ';'  { $$ = new DoWhileNode($2, $5, @1.first_line); }
    ;

/* for (init; cond; step) body  ==>  { init; while (cond) body  [step runs after body / on continue] } */
for_stmt
    : KW_FOR '(' for_init ';' for_cond ';' for_step ')' stmt
        {
            BlockNode* outer = new BlockNode(NodeKind::Block, @1.first_line);
            if ($3) outer->stmts.push_back($3);
            outer->stmts.push_back(new WhileNode($5, $9, @1.first_line, $7));
            $$ = outer;
        }
    /* range-based for over an array: for (int x : arr) body */
    | KW_FOR '(' type IDENTIFIER ':' IDENTIFIER ')' stmt
        { ForEachNode* f = new ForEachNode($3.t, $4, $6, $8, @1.first_line);
          f->isConst = $3.isConst; $$ = f; free($4); free($6); }
    ;

for_init
    : /* empty */                   { $$ = NULL; }
    | assign_list                   { $$ = $1; }
    | type declarator_list          { $$ = finishDecls($1, $2); }
    ;

for_cond
    : /* empty */                   { $$ = new BoolLitNode(true, yylineno); }
    | expr                          { $$ = $1; }
    ;

for_step
    : /* empty */                   { $$ = NULL; }
    | assign_list                   { $$ = $1; }
    ;

switch_stmt
    : KW_SWITCH '(' expr ')' '{' case_list '}'
        { $6->expr = $3; $6->line = @1.first_line; $$ = $6; }
    ;

case_list
    : /* empty */               { $$ = new SwitchNode(NULL, yylineno); }
    | case_list KW_CASE case_value ':' stmt_list
        {
            SwitchCase c; c.isDefault = false; c.value = $3; c.line = @2.first_line;
            $5->kind = NodeKind::DeclGroup; c.body = $5;
            $1->cases.push_back(c); $$ = $1;
        }
    | case_list KW_DEFAULT ':' stmt_list
        {
            SwitchCase c; c.isDefault = true; c.value = 0; c.line = @2.first_line;
            $4->kind = NodeKind::DeclGroup; c.body = $4;
            $1->cases.push_back(c); $$ = $1;
        }
    ;

case_value
    : INT_LIT                   { $$ = $1; }
    | CHAR_LIT                  { $$ = $1; }
    | '-' INT_LIT               { $$ = -$2; }
    ;

print_stmt
    : KW_PRINT expr ';'         { $$ = new PrintNode($2, @1.first_line); }
    ;

return_stmt
    : KW_RETURN ';'             { $$ = new ReturnNode(NULL, @1.first_line); }
    | KW_RETURN expr ';'        { $$ = new ReturnNode($2, @1.first_line); }
    ;

/* cout << a << "text" << endl;  -- one item per << (an item ends at the next <<) */
cout_stmt
    : KW_COUT SHL cout_list ';' { $3->line = @1.first_line; $$ = $3; }
    ;

cout_list
    : expr %prec SHL
        { $$ = new CoutNode(@1.first_line); $$->items.push_back(coutItem($1)); }
    | KW_ENDL
        { $$ = new CoutNode(@1.first_line);
          CoutItem it; it.kind = 2; it.expr = NULL; $$->items.push_back(it); }
    | cout_list SHL expr
        { $1->items.push_back(coutItem($3)); $$ = $1; }
    | cout_list SHL KW_ENDL
        { CoutItem it; it.kind = 2; it.expr = NULL; $1->items.push_back(it); $$ = $1; }
    ;

/* cin >> a >> b[i]; */
cin_stmt
    : KW_CIN SHR cin_list ';'   { $3->line = @1.first_line; $$ = $3; }
    ;

cin_list
    : lvalue                    { $$ = new CinNode(@1.first_line); $$->vars.push_back($1); }
    | cin_list SHR lvalue       { $1->vars.push_back($3); $$ = $1; }
    ;

expr
    : expr OR expr              { $$ = new BinaryNode("||", $1, $3, @2.first_line); }
    | expr AND expr             { $$ = new BinaryNode("&&", $1, $3, @2.first_line); }
    | expr '|' expr             { $$ = new BinaryNode("|", $1, $3, @2.first_line); }
    | expr '^' expr             { $$ = new BinaryNode("^", $1, $3, @2.first_line); }
    | expr '&' expr             { $$ = new BinaryNode("&", $1, $3, @2.first_line); }
    | expr EQ expr              { $$ = new BinaryNode("==", $1, $3, @2.first_line); }
    | expr NE expr              { $$ = new BinaryNode("!=", $1, $3, @2.first_line); }
    | expr '<' expr             { $$ = new BinaryNode("<", $1, $3, @2.first_line); }
    | expr '>' expr             { $$ = new BinaryNode(">", $1, $3, @2.first_line); }
    | expr LE expr              { $$ = new BinaryNode("<=", $1, $3, @2.first_line); }
    | expr GE expr              { $$ = new BinaryNode(">=", $1, $3, @2.first_line); }
    | expr SHL expr             { $$ = new BinaryNode("<<", $1, $3, @2.first_line); }
    | expr SHR expr             { $$ = new BinaryNode(">>", $1, $3, @2.first_line); }
    | expr '+' expr             { $$ = new BinaryNode("+", $1, $3, @2.first_line); }
    | expr '-' expr             { $$ = new BinaryNode("-", $1, $3, @2.first_line); }
    | expr '*' expr             { $$ = new BinaryNode("*", $1, $3, @2.first_line); }
    | expr '/' expr             { $$ = new BinaryNode("/", $1, $3, @2.first_line); }
    | expr '%' expr             { $$ = new BinaryNode("%", $1, $3, @2.first_line); }
    | expr '?' expr ':' expr    { $$ = new TernaryNode($1, $3, $5, @2.first_line); }
    | '!' expr                  { $$ = new UnaryNode("!", $2, @1.first_line); }
    | '~' expr                  { $$ = new UnaryNode("~", $2, @1.first_line); }
    | '-' expr %prec UMINUS     { $$ = new UnaryNode("-", $2, @1.first_line); }
    | '(' type ')' expr %prec UMINUS
                                { $$ = cast($2, $4, @1.first_line); }
    | base_type '(' expr ')'    { $$ = cast($1, $3, @1.first_line); }
    | KW_STATIC_CAST '<' type '>' '(' expr ')'
                                { $$ = cast($3, $6, @1.first_line); }
    | KW_SIZEOF expr %prec UMINUS
                                { $$ = new UnaryNode("sizeof", $2, @1.first_line); }
    | KW_SIZEOF '(' type ')' %prec SIZEOF_TYPE
                                { $$ = new IntLitNode($3.size, @1.first_line); }
    | lvalue INC                { $$ = new UnaryNode("x++", $1, @2.first_line); }
    | lvalue DEC                { $$ = new UnaryNode("x--", $1, @2.first_line); }
    | INC lvalue                { $$ = new UnaryNode("++x", $2, @1.first_line); }
    | DEC lvalue                { $$ = new UnaryNode("--x", $2, @1.first_line); }
    | '(' expr ')'              { $$ = $2; }
    | INT_LIT                   { $$ = new IntLitNode($1, @1.first_line); }
    | LONG_LIT                  { $$ = new IntLitNode($1, @1.first_line, true); }
    | FLOAT_LIT                 { $$ = new FloatLitNode($1, @1.first_line); }
    | KW_TRUE                   { $$ = new BoolLitNode(true, @1.first_line); }
    | KW_FALSE                  { $$ = new BoolLitNode(false, @1.first_line); }
    | CHAR_LIT                  { $$ = new CharLitNode($1, @1.first_line); }
    | STRING_LIT                { $$ = new StrLitNode($1, @1.first_line); free($1); }
    | lvalue                    { $$ = $1; }
    | KW_TO_STRING '(' expr ')' { $$ = new UnaryNode("to_string", $3, @1.first_line); }
    | IDENTIFIER STR_LEN        { $$ = new UnaryNode("len", new IdentNode($1, @1.first_line), @1.first_line); free($1); }
    | IDENTIFIER '(' call_args ')'
                                { $3->name = $1; $3->line = @1.first_line; $$ = $3; free($1); }
    ;

%%

void yyerror(const char* msg) {
    /* a bad token on this line was already reported by the lexer: don't pile on */
    if (g_lastLexErrorLine == yylineno) return;
    reportError(PH_SYNTAX, yylineno, msg);
}
