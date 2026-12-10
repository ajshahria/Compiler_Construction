/* parser.y - Phase 2: Syntax analysis (Bison). Builds the AST.
 *
 * Grammar (see docs/grammar.md). A program is a list of statements; 'int main() { ... }'
 * is accepted as a statement whose body becomes a block, so both the lab manual's
 * top-level programs and ordinary C++ programs work.
 *
 * Operator precedence (low -> high): ||  &&  == !=  < > <= >=  + -  * / %  ! unary-
 * Dangling else is resolved with %prec: else binds to the nearest if.
 * Error recovery: 'error ;' skips to the end of a bad statement,
 * 'error }' skips to the end of a bad block.
 *
 * Shorthand is rewritten into core nodes right here in the parser:
 *   x++ / ++x  ->  x = x + 1      a[i]++  ->  a[i] = a[i] + 1      for(i;c;s) b  ->  { i; while(c) b step s }
 * for (int x : arr) b  ->  a ForEach node, lowered to an index loop by the semantic analyzer.
 * Kept minimal: no ?:, no += -= *= /=, no double/long/short/const, one variable per declaration.
 *
 * Bonus: one-dimensional arrays (int a[5]; int b[] = {1, 2}; a[i]) and functions
 * (int f(int x) { ... }, void g() { ... }, calls f(1) as expressions or statements).
 * Beyond the manual: char ('A'), char arrays (char s[10] = "hi"; cin >> s; cout << s)
 * and std::string (string s = "hi"; s + t; s == t; to_string(n)). A literal "text" or 'c' written
 * directly in a cout chain stays a plain text item.
 */
%{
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

/* build  name = name <op> rhs  (used by ++ and --) */
static Node* compound(const char* name, const char* op, Node* rhs, int line) {
    return new AssignNode(name, new BinaryNode(op, new IdentNode(name, line), rhs, line), line);
}

/* build  a[i] = a[i] <op> rhs  (a[i]++ and a[i]--) */
static Node* compoundElement(const char* name, Node* index, const char* op, Node* rhs, int line) {
    return new AssignNode(name, new BinaryNode(op, new IndexNode(name, index, line), rhs, line), line, index);
}

/* an array declarator: name[length] = { values } (length 0: taken from the values) */
static Node* arrayDecl(char* name, long length, CallNode* values, int line) {
    VarDeclNode* d = new VarDeclNode(TY_ERROR, name, NULL, line);
    if (values) { d->initList = values->args; delete values; }
    d->length = length > 0 ? length : (long)d->initList.size();
    if (d->length <= 0) d->length = -1;          /* reported by the semantic analyzer */
    free(name);
    return d;
}

/* a char array declarator: name[length] = "text" (length 0: the text and its '\0') */
static Node* textDecl(char* name, long length, char* text, int line) {
    VarDeclNode* d = new VarDeclNode(TY_ERROR, name, NULL, line);
    d->hasText = true;
    d->text = text;
    d->length = length != 0 ? length : (long)d->text.size() + 1;
    free(name);
    free(text);
    return d;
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
static Node* finishDecl(Type t, Node* decl) {
    static_cast<VarDeclNode*>(decl)->declType = t;
    return decl;
}
%}

%error-verbose
%locations

%code requires {
#include "ast.h"
}

%union {
    long        ival;
    double      fval;
    char*       sval;
    Type        tval;
    Node*       node;
    BlockNode*  block;
    CoutNode*   coutn;
    CinNode*    cinn;
    SwitchNode* swn;
    CallNode*   args;       /* a list of expressions (call arguments, array values) */
    FunctionNode* func;     /* a list of parameters */
}

%token KW_INT KW_FLOAT KW_BOOL KW_IF KW_ELSE KW_WHILE KW_PRINT KW_TRUE KW_FALSE
%token KW_FOR KW_DO KW_SWITCH KW_CASE KW_DEFAULT KW_BREAK KW_CONTINUE KW_RETURN
%token KW_MAIN KW_VOID KW_CHAR KW_STRING KW_TO_STRING
%token KW_COUT KW_CIN KW_ENDL SHL SHR INC DEC
%token <ival> INT_LIT CHAR_LIT
%token <fval> FLOAT_LIT
%token <sval> IDENTIFIER STRING_LIT
%token LE GE EQ NE AND OR

%type <tval>  type
%type <ival>  case_value
%type <node>  stmt decl declarator assign_stmt simple_assign if_stmt while_stmt do_stmt for_stmt
%type <node>  print_stmt return_stmt main_def expr block
%type <node>  for_init for_cond for_step
%type <block> stmt_list program
%type <coutn> cout_stmt cout_list
%type <cinn>  cin_stmt cin_list
%type <swn>   switch_stmt case_list
%type <node>  function_def call_stmt
%type <args>  call_args arg_list
%type <func>  params param_list

%nonassoc LOWER_THAN_ELSE
%nonassoc KW_ELSE
%left OR
%left AND
%left EQ NE
%left '<' '>' LE GE
%left '+' '-'
%left '*' '/' '%'
%right '!' UMINUS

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

/* int f(int a, float b) { ... }   void g() { ... }  (bonus) */
function_def
    : type IDENTIFIER '(' params ')' block
        { $4->retType = $1; $4->name = $2; $4->body = static_cast<BlockNode*>($6); $4->line = @2.first_line; $$ = $4; free($2); }
    | KW_VOID IDENTIFIER '(' params ')' block
        { $4->retType = TY_VOID; $4->name = $2; $4->body = static_cast<BlockNode*>($6); $4->line = @2.first_line; $$ = $4; free($2); }
    ;

params
    : /* empty */               { $$ = new FunctionNode(TY_VOID, "", NULL, yylineno); }
    | KW_VOID                   { $$ = new FunctionNode(TY_VOID, "", NULL, yylineno); }
    | param_list                { $$ = $1; }
    ;

param_list
    : type IDENTIFIER
        { $$ = new FunctionNode(TY_VOID, "", NULL, @2.first_line);
          Param p; p.type = $1; p.name = $2; p.line = @2.first_line; $$->params.push_back(p); free($2); }
    | param_list ',' type IDENTIFIER
        { Param p; p.type = $3; p.name = $4; p.line = @4.first_line; $1->params.push_back(p); free($4); $$ = $1; }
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
    : KW_INT                    { $$ = TY_INT; }
    | KW_FLOAT                  { $$ = TY_FLOAT; }
    | KW_BOOL                   { $$ = TY_BOOL; }
    | KW_CHAR                   { $$ = TY_CHAR; }
    | KW_STRING                 { $$ = TY_STRING; }
    ;

decl
    : type declarator ';'       { $$ = finishDecl($1, $2); }
    ;

declarator
    : IDENTIFIER                { $$ = new VarDeclNode(TY_ERROR, $1, NULL, @1.first_line); free($1); }
    | IDENTIFIER '=' expr       { $$ = new VarDeclNode(TY_ERROR, $1, $3, @1.first_line); free($1); }
    | IDENTIFIER '[' INT_LIT ']'                        { $$ = arrayDecl($1, $3 > 0 ? $3 : -1, NULL, @1.first_line); }
    | IDENTIFIER '[' INT_LIT ']' '=' '{' arg_list '}'   { $$ = arrayDecl($1, $3 > 0 ? $3 : -1, $7, @1.first_line); }
    | IDENTIFIER '[' ']' '=' '{' arg_list '}'           { $$ = arrayDecl($1, 0, $6, @1.first_line); }
    | IDENTIFIER '[' INT_LIT ']' '=' STRING_LIT         { $$ = textDecl($1, $3 > 0 ? $3 : -1, $6, @1.first_line); }
    | IDENTIFIER '[' ']' '=' STRING_LIT                 { $$ = textDecl($1, 0, $5, @1.first_line); }
    ;

assign_stmt
    : simple_assign ';'         { $$ = $1; }
    ;

/* an assignment without its ';' (also used inside for(...)) */
simple_assign
    : IDENTIFIER '=' expr       { $$ = new AssignNode($1, $3, @1.first_line); free($1); }
    | IDENTIFIER INC            { $$ = compound($1, "+", new IntLitNode(1, @1.first_line), @1.first_line); free($1); }
    | IDENTIFIER DEC            { $$ = compound($1, "-", new IntLitNode(1, @1.first_line), @1.first_line); free($1); }
    | INC IDENTIFIER            { $$ = compound($2, "+", new IntLitNode(1, @1.first_line), @1.first_line); free($2); }
    | DEC IDENTIFIER            { $$ = compound($2, "-", new IntLitNode(1, @1.first_line), @1.first_line); free($2); }
    /* array elements (bonus) */
    | IDENTIFIER '[' expr ']' '=' expr   { $$ = new AssignNode($1, $6, @1.first_line, $3); free($1); }
    | IDENTIFIER '[' expr ']' INC        { $$ = compoundElement($1, $3, "+", new IntLitNode(1, @1.first_line), @1.first_line); free($1); }
    | IDENTIFIER '[' expr ']' DEC        { $$ = compoundElement($1, $3, "-", new IntLitNode(1, @1.first_line), @1.first_line); free($1); }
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
        { $$ = new ForEachNode($3, $4, $6, $8, @1.first_line); free($4); free($6); }
    ;

for_init
    : /* empty */                   { $$ = NULL; }
    | simple_assign                 { $$ = $1; }
    | type IDENTIFIER '=' expr      { $$ = new VarDeclNode($1, $2, $4, @1.first_line); free($2); }
    ;

for_cond
    : /* empty */                   { $$ = new BoolLitNode(true, yylineno); }
    | expr                          { $$ = $1; }
    ;

for_step
    : /* empty */                   { $$ = NULL; }
    | simple_assign                 { $$ = $1; }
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

/* cout << a << "text" << endl;  -- one item per << */
cout_stmt
    : KW_COUT SHL cout_list ';' { $3->line = @1.first_line; $$ = $3; }
    ;

cout_list
    : expr
        { $$ = new CoutNode(@1.first_line); $$->items.push_back(coutItem($1)); }
    | KW_ENDL
        { $$ = new CoutNode(@1.first_line);
          CoutItem it; it.kind = 2; it.expr = NULL; $$->items.push_back(it); }
    | cout_list SHL expr
        { $1->items.push_back(coutItem($3)); $$ = $1; }
    | cout_list SHL KW_ENDL
        { CoutItem it; it.kind = 2; it.expr = NULL; $1->items.push_back(it); $$ = $1; }
    ;

/* cin >> a >> b; */
cin_stmt
    : KW_CIN SHR cin_list ';'   { $3->line = @1.first_line; $$ = $3; }
    ;

cin_list
    : IDENTIFIER                { $$ = new CinNode(@1.first_line); $$->vars.push_back(new IdentNode($1, @1.first_line)); free($1); }
    | IDENTIFIER '[' expr ']'   { $$ = new CinNode(@1.first_line); $$->vars.push_back(new IndexNode($1, $3, @1.first_line)); free($1); }
    | cin_list SHR IDENTIFIER   { $1->vars.push_back(new IdentNode($3, @3.first_line)); free($3); $$ = $1; }
    | cin_list SHR IDENTIFIER '[' expr ']'
                                { $1->vars.push_back(new IndexNode($3, $5, @3.first_line)); free($3); $$ = $1; }
    ;

expr
    : expr OR expr              { $$ = new BinaryNode("||", $1, $3, @2.first_line); }
    | expr AND expr             { $$ = new BinaryNode("&&", $1, $3, @2.first_line); }
    | expr EQ expr              { $$ = new BinaryNode("==", $1, $3, @2.first_line); }
    | expr NE expr              { $$ = new BinaryNode("!=", $1, $3, @2.first_line); }
    | expr '<' expr             { $$ = new BinaryNode("<", $1, $3, @2.first_line); }
    | expr '>' expr             { $$ = new BinaryNode(">", $1, $3, @2.first_line); }
    | expr LE expr              { $$ = new BinaryNode("<=", $1, $3, @2.first_line); }
    | expr GE expr              { $$ = new BinaryNode(">=", $1, $3, @2.first_line); }
    | expr '+' expr             { $$ = new BinaryNode("+", $1, $3, @2.first_line); }
    | expr '-' expr             { $$ = new BinaryNode("-", $1, $3, @2.first_line); }
    | expr '*' expr             { $$ = new BinaryNode("*", $1, $3, @2.first_line); }
    | expr '/' expr             { $$ = new BinaryNode("/", $1, $3, @2.first_line); }
    | expr '%' expr             { $$ = new BinaryNode("%", $1, $3, @2.first_line); }
    | '!' expr                  { $$ = new UnaryNode("!", $2, @1.first_line); }
    | '-' expr %prec UMINUS     { $$ = new UnaryNode("-", $2, @1.first_line); }
    | '(' expr ')'              { $$ = $2; }
    | INT_LIT                   { $$ = new IntLitNode($1, @1.first_line); }
    | FLOAT_LIT                 { $$ = new FloatLitNode($1, @1.first_line); }
    | KW_TRUE                   { $$ = new BoolLitNode(true, @1.first_line); }
    | KW_FALSE                  { $$ = new BoolLitNode(false, @1.first_line); }
    | CHAR_LIT                  { $$ = new CharLitNode($1, @1.first_line); }
    | STRING_LIT                { $$ = new StrLitNode($1, @1.first_line); free($1); }
    | IDENTIFIER                { $$ = new IdentNode($1, @1.first_line); free($1); }
    | IDENTIFIER '[' expr ']'   { $$ = new IndexNode($1, $3, @1.first_line); free($1); }
    | KW_TO_STRING '(' expr ')' { $$ = new UnaryNode("to_string", $3, @1.first_line); }
    | IDENTIFIER '(' call_args ')'
                                { $3->name = $1; $3->line = @1.first_line; $$ = $3; free($1); }
    ;

%%

void yyerror(const char* msg) {
    /* a bad token on this line was already reported by the lexer: don't pile on */
    if (g_lastLexErrorLine == yylineno) return;
    reportError(PH_SYNTAX, yylineno, msg);
}
