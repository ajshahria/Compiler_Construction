/*
 * parser.y - Bison grammar of MiniJava.
 *
 * A program is the statements of the lab manual's language (section 5)
 * wrapped in a Java class with a main method:
 *         class Name { public static void main(String[] args) { ... } }
 * A bare list of statements, exactly as in the manual's sample program
 * (section 5.5), is accepted too: that is the required language of the lab
 * manual. With --strict only the class form is accepted.
 *
 * Both `print x;` and `System.out.println(x);` print a value, and both
 * `bool` and `boolean` name the boolean type. for, do-while, switch and ++/--
 * are bonus features (manual section 14), and so are continue, arrays
 * (int[] a = new int[5]; int[] b = {1, 2}; a[i], a.length) and static
 * methods with parameters, return values and calls, and char and String
 * values ('A', "text", + to join strings, sc.next(), sc.nextLine(),
 * sc.next().charAt(0)). A class holds main, any number of `static` methods
 * and static fields; in the bare form, methods may be written among the
 * statements.
 *
 * Everyday Java: several variables per declaration (int a = 1, b;), long,
 * double, final, x = y = 0, compound assignment (+= -= *= /= %= &= |= ^= <<=
 * >>=), ++ and -- inside expressions (a[i++]) and before a variable (++i;),
 * the ternary c ? a : b, casts (int) x, bitwise & | ^ ~ << >>, commas in a
 * for, 2D arrays (int[][] m = new int[2][3]; m[i][j]; m[i].length), arrays of
 * String, int a[] = {1, 2}, array parameters (int[] a) and
 * System.out.println(); for an empty line.
 *
 * Operator precedence and associativity are declared below (lowest first), so
 * the expression grammar has no conflicts. The dangling else binds to the
 * nearest if because ELSE has a higher precedence than LOWER_THAN_ELSE.
 *
 * Error recovery: after a syntax error the parser skips to the next ';' or '}'
 * and continues, so several errors are reported in one run.
 *
 * Written for Bison 2.4 or newer.
 */

%code requires {
#include "ast/ast.h"
}

%{
#include "ast/ast.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern int yylex();
void yyerror(const char* message);

Node* syntaxRoot = nullptr;   // the finished AST
int syntaxErrors = 0;         // number of syntax errors reported
bool manualMode = true;       // accept the lab manual's bare list of statements (--strict turns it off)

/* Appends a statement to a block node. */
static Node* append(Node* block, Node* statement) {
    if (statement) block->children.push_back(statement);
    return block;
}

/* Builds a node whose children may be null (used by `for`). */
static Node* withSlots(const char* kind, int line, Node* a, Node* b, Node* c, Node* d) {
    Node* n = makeNode(kind, "", line);
    n->children = {a, b, c, d};
    return n;
}

/* Builds a method node: method(name) -> params, body. Takes ownership of name. */
static Node* method(const char* returnType, char* name, Node* params, Node* body, int line) {
    Node* n = makeNode("method", name, line, params, body);
    n->type = returnType;
    std::free(name);
    return n;
}

/* The written type of an array: int[] or int[][] */
static std::string arrayType(const char* type, int dims) {
    std::string t = type;
    for (int i = 0; i < dims; ++i) t += "[]";
    return t;
}

/* static int count = 0;  becomes a declaration marked static */
static Node* field(Node* declaration) {
    if (declaration->kind == "group")
        for (Node* d : declaration->children) d->type = d->type.empty() ? "static" : "static " + d->type;
    else
        declaration->type = declaration->type.empty() ? "static" : "static " + declaration->type;
    return declaration;
}

/* class Name { members }: program -> main body, then the other methods.
 * The static fields go first in main's body, so their values are set before
 * anything runs. */
static Node* classProgram(char* name, Node* members, int line) {
    Node* mainBody = nullptr;
    std::vector<Node*> methods, fields;
    for (Node* m : members->children) {
        if (m->kind == "main" && mainBody) {
            std::fprintf(stderr, "line %d: syntax error: class %s has more than one main method\n", m->line, name);
            ++syntaxErrors;
        } else if (m->kind == "main") {
            mainBody = m->children.at(0);
        } else if (m->kind == "method") {
            methods.push_back(m);
        } else {
            fields.push_back(m);
        }
    }
    if (!mainBody) {
        std::fprintf(stderr, "line %d: syntax error: class %s has no "
                     "'public static void main(String[] args)' method\n", line, name);
        ++syntaxErrors;
        mainBody = makeNode("block", "", line);
    }
    mainBody->children.insert(mainBody->children.begin(), fields.begin(), fields.end());
    Node* program = makeNode("program", name, line, mainBody);
    for (Node* m : methods) program->children.push_back(m);
    std::free(name);
    return program;
}

/* Builds a declaration: decl(type) -> id [, initializer]. Takes ownership of name. */
static Node* declaration(const char* type, char* name, Node* init, int line) {
    Node* n = makeNode("decl", type, line, makeNode("id", name, line), init);
    std::free(name);
    return n;
}

/* Statements in one: a single one stays itself, several become a group
 * (its statements in order, without a scope of their own). */
static Node* group(Node* list) {
    if (list->children.size() == 1) {
        Node* only = list->children[0];
        delete list;
        return only;
    }
    list->kind = "group";
    return list;
}

/* int a = 1, b[] = {2}, c;  The declarators get the type: a variable, or an
 * array (int[] a, or int a[] in the C style). */
static Node* declare(Spec spec, Node* list) {
    for (Node*& d : list->children) {
        int dims = spec.dims + std::atoi(d->type.c_str());
        Node* init = d->children.empty() ? nullptr : d->children[0];
        Node* id = makeNode("id", d->text.c_str(), d->line);
        Node* n;
        if (dims == 0) {
            n = makeNode("decl", spec.type, d->line, id, init);
            if (spec.isFinal) n->type = "final";
        } else {
            n = makeNode("array_decl", spec.type, d->line, id, init);
            if (dims == 2) n->type = "2D";
        }
        delete d;
        d = n;
    }
    return group(list);
}

/* One variable of a declaration (its type comes later): the name, the extra
 * [] written after it (C style) and the initializer. */
static Node* declarator(char* name, int dims, Node* init, int line) {
    Node* n = makeNode("declarator", name, line, init);
    n->type = std::to_string(dims);
    std::free(name);
    return n;
}

/* The left side of an assignment: x, a[i] or m[i][j]. */
static Node* target(char* name, Node* index, Node* index2, int line) {
    Node* n = makeNode(index ? "index" : "id", name, line, index, index2);
    std::free(name);
    return n;
}

/* A copy of an expression (x = y = 0 reads y again). */
static Node* copyTree(Node* n) {
    if (!n) return nullptr;
    Node* c = new Node(*n);
    for (Node*& child : c->children) child = copyTree(child);
    return c;
}

/* x = v, a[i] = v, m[i][j] = v; op is "" or a compound operator ("+"). */
static Node* assign(Node* lvalue, const char* op, Node* value, int line) {
    Node* n;
    if (lvalue->kind == "id") {
        n = makeNode("assign", lvalue->text.c_str(), line, value);
    } else {
        n = makeNode("assign_index", lvalue->text.c_str(), line, lvalue->children[0], value);
        if (lvalue->children.size() > 1) n->children.push_back(lvalue->children[1]);
    }
    n->type = op;
    lvalue->children.clear();
    delete lvalue;
    return n;
}

/* x++; ++x; a[i]--; */
static Node* step(Node* lvalue, bool increment, int line) {
    Node* n = makeNode(increment ? "inc" : "dec", lvalue->text.c_str(), line);
    n->children = lvalue->children;
    lvalue->children.clear();
    delete lvalue;
    return n;
}

/* The value an assignment leaves in its target: x, or a[i] again. */
static Node* targetValue(Node* assignment) {
    if (assignment->kind == "assign")
        return makeNode("id", assignment->text.c_str(), assignment->line);
    Node* n = makeNode("index", assignment->text.c_str(), assignment->line, copyTree(assignment->children[0]));
    if (assignment->children.size() > 2) n->children.push_back(copyTree(assignment->children[2]));
    return n;
}

static Spec spec(const char* type, int dims, int isFinal) {
    Spec s;
    s.type = type;
    s.dims = dims;
    s.isFinal = isFinal;
    return s;
}
%}

%error-verbose
%locations

%union {
    char* str;
    const char* type;
    struct Node* node;
    Spec spec;
}

%token <str> IDENT INT_LITERAL LONG_LITERAL FLOAT_LITERAL
%token <str> SCANNER_READ          /* sc.nextInt, sc.nextFloat, ... (the text of the call) */
%token SCANNER NEW SYSTEM_IN       /* Scanner sc = new Scanner(System.in); */
%token <str> SCANNER_CLOSE         /* sc.close (the text is the Scanner's name) */
%token PRINT_OUT                   /* System.out.print (no newline) */
%token CLASS PUBLIC PRIVATE STATIC FINAL VOID MAIN STRING
%token INT LONG FLOAT DOUBLE BOOLEAN
%token IF ELSE WHILE FOR DO SWITCH CASE DEFAULT BREAK PRINT PRINTLN
%token TRUE FALSE
%token EQ NE LE GE AND OR INC DEC SHL SHR
%token ADD_ASSIGN SUB_ASSIGN MUL_ASSIGN DIV_ASSIGN MOD_ASSIGN
%token AND_ASSIGN OR_ASSIGN XOR_ASSIGN SHL_ASSIGN SHR_ASSIGN
%token CONTINUE RETURN             /* bonus */
%token <str> LENGTH                /* a.length (the text is the array name) */
%token DOT_LENGTH                  /* .length after m[i] */
%token CHAR CHARAT                 /* char, sc.next().charAt(0) (bonus) */
%token <str> STRING_LITERAL CHAR_LITERAL   /* "text" and 'c', quotes kept (bonus) */
%token <str> TO_TEXT               /* String.valueOf / Integer.toString (the text is the name) */
%token <str> BUILTIN               /* Math.max, Integer.parseInt ... (the text is the name) */
%token <str> STR_LENGTH STR_CHARAT /* s.length() and s.charAt (the text is the string's name) */

%type <type> type compound_op
%type <spec> var_type
%type <node> block statements statement expression simple_statement assignment lvalue
%type <node> for_init for_update optional_expression switch_cases case_clause
%type <node> class_members class_member method_definition parameters parameter_list parameter
%type <node> arguments argument_list declarator declarator_list assign_list initializer row_list
%type <node> declaration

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

%nonassoc LOWER_THAN_ELSE
%nonassoc ELSE

%start program

%%

program
    : statements
        {
            if (!manualMode) {
                std::fprintf(stderr, "line %d: syntax error: a program must be "
                             "'class Name { public static void main(String[] args) { ... } }' "
                             "(the lab manual's form without a class is rejected because of --strict)\n", $1->line);
                ++syntaxErrors;
            }
            syntaxRoot = makeNode("program", "", 1, $1);
        }
    | CLASS IDENT '{' class_members '}'
        { syntaxRoot = classProgram($2, $4, @1.first_line); delete $4; }
    | PUBLIC CLASS IDENT '{' class_members '}'
        { syntaxRoot = classProgram($3, $5, @1.first_line); delete $5; }
    ;

class_members
    : /* empty */                            { $$ = makeNode("members", "", yylloc.first_line); }
    | class_members class_member             { $$ = append($1, $2); }
    ;

class_member
    : modifiers VOID MAIN '(' STRING '[' ']' IDENT ')' block
                                             { $$ = makeNode("main", "", @3.first_line, $10); std::free($8); }
    | modifiers VOID MAIN '(' STRING IDENT '[' ']' ')' block
                                             { $$ = makeNode("main", "", @3.first_line, $10); std::free($6); }
    | method_definition                      { $$ = $1; }
    /* static fields: static int count = 0;  static final int MAX = 10; */
    | modifiers declaration ';'              { $$ = field($2); }
    ;

/* public static / private static / static (bonus: methods other than main) */
modifiers
    : STATIC
    | PUBLIC STATIC
    | PRIVATE STATIC
    ;

method_definition
    : modifiers var_type IDENT '(' parameters ')' block
                                             { $$ = method(arrayType($2.type, $2.dims).c_str(), $3, $5, $7, @3.first_line); }
    | modifiers VOID IDENT '(' parameters ')' block
                                             { $$ = method("void", $3, $5, $7, @3.first_line); }
    ;

parameters
    : /* empty */                            { $$ = makeNode("params", "", yylloc.first_line); }
    | parameter_list                         { $$ = $1; }
    ;

parameter_list
    : parameter                              { $$ = makeNode("params", "", @1.first_line, $1); }
    | parameter_list ',' parameter           { $$ = append($1, $3); }
    ;

/* int n, int[] a, int a[], int[][] m (final is allowed and ignored) */
parameter
    : var_type IDENT                         { $$ = declaration(arrayType($1.type, $1.dims).c_str(), $2, nullptr, @2.first_line); $$->kind = "param"; }
    | var_type IDENT '[' ']'                 { $$ = declaration(arrayType($1.type, $1.dims + 1).c_str(), $2, nullptr, @2.first_line); $$->kind = "param"; }
    | FINAL var_type IDENT                   { $$ = declaration(arrayType($2.type, $2.dims).c_str(), $3, nullptr, @3.first_line); $$->kind = "param"; }
    ;

arguments
    : /* empty */                            { $$ = makeNode("args", "", yylloc.first_line); }
    | argument_list                          { $$ = $1; }
    ;

argument_list
    : expression                             { $$ = makeNode("args", "", @1.first_line, $1); }
    | argument_list ',' expression           { $$ = append($1, $3); }
    ;

block
    : '{' statements '}'                     { $$ = $2; $$->line = @1.first_line; }
    ;

statements
    : /* empty */                            { $$ = makeNode("block", "", yylloc.first_line); }
    | statements statement                   { $$ = append($1, $2); }
    ;

type
    : INT                                    { $$ = "int"; }
    | LONG                                   { $$ = "long"; }
    | FLOAT                                  { $$ = "float"; }
    | DOUBLE                                 { $$ = "double"; }
    | BOOLEAN                                { $$ = "boolean"; }
    | CHAR                                   { $$ = "char"; }
    | STRING                                 { $$ = "String"; }
    ;

var_type
    : type                                   { $$ = spec($1, 0, 0); }
    | type '[' ']'                           { $$ = spec($1, 1, 0); }
    | type '[' ']' '[' ']'                   { $$ = spec($1, 2, 0); }
    ;

/* int a = 1, b;   final double RATE = 0.5;   int[] a = {1, 2}, b = new int[3]; */
declaration
    : var_type declarator_list               { $$ = declare($1, $2); }
    | FINAL var_type declarator_list         { $2.isFinal = 1; $$ = declare($2, $3); }
    ;

declarator_list
    : declarator                             { $$ = makeNode("list", "", @1.first_line, $1); }
    | declarator_list ',' declarator         { $$ = append($1, $3); }
    ;

declarator
    : IDENT                                  { $$ = declarator($1, 0, nullptr, @1.first_line); }
    | IDENT '=' expression                   { $$ = declarator($1, 0, $3, @1.first_line); }
    | IDENT '=' NEW type '[' expression ']'  { $$ = declarator($1, 0, makeNode("new_array", $4, @4.first_line, $6), @1.first_line); }
    | IDENT '=' NEW type '[' expression ']' '[' expression ']'
                                             { $$ = declarator($1, 0, makeNode("new_array", $4, @4.first_line, $6, $9), @1.first_line); }
    | IDENT '=' initializer                  { $$ = declarator($1, 0, $3, @1.first_line); }
    /* C style: int a[] = {1, 2};  int a[] = new int[3]; */
    | IDENT '[' ']'                          { $$ = declarator($1, 1, nullptr, @1.first_line); }
    | IDENT '[' ']' '=' initializer          { $$ = declarator($1, 1, $5, @1.first_line); }
    | IDENT '[' ']' '=' NEW type '[' expression ']'
                                             { $$ = declarator($1, 1, makeNode("new_array", $6, @6.first_line, $8), @1.first_line); }
    ;

/* {1, 2, 3}, or rows {{1, 2}, {3, 4}} for a 2D array */
initializer
    : '{' argument_list '}'                  { $$ = $2; $$->kind = "array_init"; }
    | '{' row_list '}'                       { $$ = $2; }
    ;

row_list
    : '{' argument_list '}'                  { $2->kind = "array_init"; $$ = makeNode("rows", "", @1.first_line, $2); }
    | row_list ',' '{' argument_list '}'     { $4->kind = "array_init"; $$ = append($1, $4); }
    ;

/* Assignments, usable as statements and in the parts of a for loop. */
simple_statement
    : assignment                             { $$ = $1; }
    | lvalue compound_op expression          { $$ = assign($1, $2, $3, @2.first_line); }
    | lvalue INC                             { $$ = step($1, true, @1.first_line); }
    | lvalue DEC                             { $$ = step($1, false, @1.first_line); }
    | INC lvalue                             { $$ = step($2, true, @1.first_line); }
    | DEC lvalue                             { $$ = step($2, false, @1.first_line); }
    ;

/* x = e, and x = y = e (y = e first, then x = y) */
assignment
    : lvalue '=' expression                  { $$ = assign($1, "", $3, @1.first_line); }
    | lvalue '=' assignment
        {
            Node* last = $3->kind == "group" ? $3->children.back() : $3;
            Node* list = $3->kind == "group" ? $3 : makeNode("group", "", $3->line, $3);
            $$ = append(list, assign($1, "", targetValue(last), @1.first_line));
        }
    ;

compound_op
    : ADD_ASSIGN                             { $$ = "+"; }
    | SUB_ASSIGN                             { $$ = "-"; }
    | MUL_ASSIGN                             { $$ = "*"; }
    | DIV_ASSIGN                             { $$ = "/"; }
    | MOD_ASSIGN                             { $$ = "%"; }
    | AND_ASSIGN                             { $$ = "&"; }
    | OR_ASSIGN                              { $$ = "|"; }
    | XOR_ASSIGN                             { $$ = "^"; }
    | SHL_ASSIGN                             { $$ = "<<"; }
    | SHR_ASSIGN                             { $$ = ">>"; }
    ;

/* i = 0, j = n   and   i++, j-- */
assign_list
    : simple_statement                       { $$ = makeNode("list", "", @1.first_line, $1); }
    | assign_list ',' simple_statement       { $$ = append($1, $3); }
    ;

lvalue
    : IDENT                                  { $$ = target($1, nullptr, nullptr, @1.first_line); }
    | IDENT '[' expression ']'               { $$ = target($1, $3, nullptr, @1.first_line); }
    | IDENT '[' expression ']' '[' expression ']'
                                             { $$ = target($1, $3, $6, @1.first_line); }
    ;

statement
    : declaration ';'                        { $$ = $1; }
    | simple_statement ';'                   { $$ = $1; }
    /* ----- methods (bonus) ----- */
    | STATIC var_type IDENT '(' parameters ')' block      /* bare form: static int f(...) { ... } */
                                             { $$ = method(arrayType($2.type, $2.dims).c_str(), $3, $5, $7, @3.first_line); }
    | STATIC VOID IDENT '(' parameters ')' block
                                             { $$ = method("void", $3, $5, $7, @3.first_line); }
    | IDENT '(' arguments ')' ';'
        { Node* call = makeNode("call", $1, @1.first_line); call->children = $3->children; delete $3;
          $$ = makeNode("call_stmt", "", @1.first_line, call); std::free($1); }
    | RETURN expression ';'                  { $$ = makeNode("return", "", @1.first_line, $2); }
    | RETURN ';'                             { $$ = makeNode("return", "", @1.first_line); }
    | CONTINUE ';'                           { $$ = makeNode("continue", "", @1.first_line); }
    | PRINT expression ';'                   { $$ = makeNode("print", "", @1.first_line, $2); }
    | PRINTLN '(' expression ')' ';'         { $$ = makeNode("print", "", @1.first_line, $3); }
    | PRINTLN '(' ')' ';'                    { $$ = makeNode("print_newline", "", @1.first_line); }
    | PRINT_OUT '(' expression ')' ';'       { $$ = makeNode("print_out", "", @1.first_line, $3); }
    | SCANNER_CLOSE '(' ')' ';'              { $$ = makeNode("scanner_close", $1, @1.first_line); std::free($1); }
    | SCANNER IDENT '=' NEW SCANNER '(' SYSTEM_IN ')' ';'
                                             { $$ = makeNode("scanner", $2, @2.first_line); std::free($2); }
    | IF '(' expression ')' statement %prec LOWER_THAN_ELSE
                                             { $$ = makeNode("if", "", @1.first_line, $3, $5); }
    | IF '(' expression ')' statement ELSE statement
                                             { $$ = makeNode("if", "", @1.first_line, $3, $5, $7); }
    | WHILE '(' expression ')' statement     { $$ = makeNode("while", "", @1.first_line, $3, $5); }
    | FOR '(' for_init ';' optional_expression ';' for_update ')' statement
                                             { $$ = withSlots("for", @1.first_line, $3, $5, $7, $9); }
    /* enhanced for over an array: for (int x : arr) body */
    | FOR '(' var_type IDENT ':' IDENT ')' statement
        { $$ = makeNode("for_each", arrayType($3.type, $3.dims).c_str(), @1.first_line, makeNode("id", $4, @4.first_line),
                        makeNode("id", $6, @6.first_line), $8);
          std::free($4); std::free($6); }
    | DO statement WHILE '(' expression ')' ';'
                                             { $$ = makeNode("do_while", "", @1.first_line, $2, $5); }
    | SWITCH '(' expression ')' '{' switch_cases '}'
                                             { $$ = makeNode("switch", "", @1.first_line, $3, $6); }
    | BREAK ';'                              { $$ = makeNode("break", "", @1.first_line); }
    | block                                  { $$ = $1; }
    | error ';'                              { $$ = nullptr; yyerrok; }
    | error '}'                              { $$ = nullptr; yyerrok; }
    ;

for_init
    : /* empty */                            { $$ = nullptr; }
    | declaration                            { $$ = $1; }
    | assign_list                            { $$ = group($1); }
    ;

for_update
    : /* empty */                            { $$ = nullptr; }
    | assign_list                            { $$ = group($1); }
    ;

optional_expression
    : /* empty */                            { $$ = nullptr; }
    | expression                             { $$ = $1; }
    ;

switch_cases
    : /* empty */                            { $$ = makeNode("cases", "", yylloc.first_line); }
    | switch_cases case_clause               { $$ = append($1, $2); }
    ;

case_clause
    : CASE INT_LITERAL ':' statements        { $$ = makeNode("case", "", @1.first_line, makeNode("literal", $2, @2.first_line), $4); std::free($2); }
    | CASE TRUE ':' statements               { $$ = makeNode("case", "", @1.first_line, makeNode("literal", "true", @2.first_line), $4); }
    | CASE FALSE ':' statements              { $$ = makeNode("case", "", @1.first_line, makeNode("literal", "false", @2.first_line), $4); }
    | CASE CHAR_LITERAL ':' statements       { $$ = makeNode("case", "", @1.first_line, makeNode("literal", $2, @2.first_line), $4); std::free($2); }
    | DEFAULT ':' statements                 { $$ = makeNode("default", "", @1.first_line, $3); }
    ;

expression
    : INT_LITERAL                            { $$ = makeNode("literal", $1, @1.first_line); std::free($1); }
    | LONG_LITERAL                           { $$ = makeNode("literal", $1, @1.first_line); std::free($1); }
    | FLOAT_LITERAL                          { $$ = makeNode("literal", $1, @1.first_line); std::free($1); }
    | TRUE                                   { $$ = makeNode("literal", "true", @1.first_line); }
    | FALSE                                  { $$ = makeNode("literal", "false", @1.first_line); }
    | STRING_LITERAL                         { $$ = makeNode("literal", $1, @1.first_line); std::free($1); }
    | CHAR_LITERAL                           { $$ = makeNode("literal", $1, @1.first_line); std::free($1); }
    | lvalue                                 { $$ = $1; }
    | SCANNER_READ '(' ')'                   { $$ = makeNode("read", $1, @1.first_line); std::free($1); }
    /* sc.next().charAt(0): the first character of the next word (the child is the index) */
    | SCANNER_READ '(' ')' CHARAT '(' INT_LITERAL ')'
        { $$ = makeNode("read", $1, @1.first_line, makeNode("literal", $6, @6.first_line)); std::free($1); std::free($6); }
    | TO_TEXT '(' expression ')'             { $$ = makeNode("to_text", $1, @1.first_line, $3); std::free($1); }
    /* Math.sqrt(x), Math.max(a, b), Integer.parseInt(s), s.length(), s.charAt(i) */
    | BUILTIN '(' expression ')'             { $$ = makeNode("builtin", $1, @1.first_line, $3); std::free($1); }
    | BUILTIN '(' expression ',' expression ')'
        { $$ = makeNode("builtin", $1, @1.first_line, $3, $5); std::free($1); }
    | STR_LENGTH
        { $$ = makeNode("builtin", "length", @1.first_line, makeNode("id", $1, @1.first_line)); std::free($1); }
    | STR_CHARAT '(' expression ')'
        { $$ = makeNode("builtin", "charAt", @1.first_line, makeNode("id", $1, @1.first_line), $3); std::free($1); }
    | LENGTH                                 { $$ = makeNode("length", $1, @1.first_line); std::free($1); }
    /* m[i].length: the length of a row of a 2D array */
    | IDENT '[' expression ']' DOT_LENGTH    { $$ = makeNode("row_length", $1, @1.first_line, $3); std::free($1); }
    | IDENT '(' arguments ')'
        { $$ = makeNode("call", $1, @1.first_line); $$->children = $3->children; delete $3; std::free($1); }
    | '(' expression ')'                     { $$ = $2; }
    | '(' type ')' expression %prec UMINUS   { $$ = makeNode("cast", $2, @1.first_line, $4); }
    | '-' expression %prec UMINUS            { $$ = makeNode("unary", "-", @1.first_line, $2); }
    | '!' expression                         { $$ = makeNode("unary", "!", @1.first_line, $2); }
    | '~' expression                         { $$ = makeNode("unary", "~", @1.first_line, $2); }
    | lvalue INC                             { $$ = makeNode("incdec", "++", @2.first_line, $1); $$->type = "postfix"; }
    | lvalue DEC                             { $$ = makeNode("incdec", "--", @2.first_line, $1); $$->type = "postfix"; }
    | INC lvalue                             { $$ = makeNode("incdec", "++", @1.first_line, $2); $$->type = "prefix"; }
    | DEC lvalue                             { $$ = makeNode("incdec", "--", @1.first_line, $2); $$->type = "prefix"; }
    | expression '?' expression ':' expression
                                             { $$ = makeNode("ternary", "", @2.first_line, $1, $3, $5); }
    | expression '+' expression              { $$ = makeNode("binary", "+",  @2.first_line, $1, $3); }
    | expression '-' expression              { $$ = makeNode("binary", "-",  @2.first_line, $1, $3); }
    | expression '*' expression              { $$ = makeNode("binary", "*",  @2.first_line, $1, $3); }
    | expression '/' expression              { $$ = makeNode("binary", "/",  @2.first_line, $1, $3); }
    | expression '%' expression              { $$ = makeNode("binary", "%",  @2.first_line, $1, $3); }
    | expression '<' expression              { $$ = makeNode("binary", "<",  @2.first_line, $1, $3); }
    | expression '>' expression              { $$ = makeNode("binary", ">",  @2.first_line, $1, $3); }
    | expression LE expression               { $$ = makeNode("binary", "<=", @2.first_line, $1, $3); }
    | expression GE expression               { $$ = makeNode("binary", ">=", @2.first_line, $1, $3); }
    | expression EQ expression               { $$ = makeNode("binary", "==", @2.first_line, $1, $3); }
    | expression NE expression               { $$ = makeNode("binary", "!=", @2.first_line, $1, $3); }
    | expression AND expression              { $$ = makeNode("binary", "&&", @2.first_line, $1, $3); }
    | expression OR expression               { $$ = makeNode("binary", "||", @2.first_line, $1, $3); }
    | expression '&' expression              { $$ = makeNode("binary", "&",  @2.first_line, $1, $3); }
    | expression '|' expression              { $$ = makeNode("binary", "|",  @2.first_line, $1, $3); }
    | expression '^' expression              { $$ = makeNode("binary", "^",  @2.first_line, $1, $3); }
    | expression SHL expression              { $$ = makeNode("binary", "<<", @2.first_line, $1, $3); }
    | expression SHR expression              { $$ = makeNode("binary", ">>", @2.first_line, $1, $3); }
    ;

%%

/* Called by Bison on a syntax error. When the offending token starts a new
 * line and the previous line did not end with ';', '{' or '}', the mistake is
 * almost always a missing ';' at the end of the previous line, so that line is
 * reported instead. Bison 2.x calls the end of input "$end" and Bison 3.x
 * "end of file"; both are printed as "end of file" so the messages do not
 * depend on the Bison version. */
void yyerror(const char* rawMessage) {
    extern int previousTokenLine, previousToken;
    const char* prefix = "syntax error, ";
    bool previousLineComplete = previousToken == ';' || previousToken == '{' || previousToken == '}';

    if (std::strncmp(rawMessage, prefix, std::strlen(prefix)) == 0)
        rawMessage += std::strlen(prefix);

    std::string text = rawMessage;
    for (std::size_t at; (at = text.find("$end")) != std::string::npos; )
        text.replace(at, 4, "end of file");
    const char* message = text.c_str();

    if (previousToken != 0 && yylloc.first_line > previousTokenLine && !previousLineComplete)
        std::fprintf(stderr, "line %d: syntax error: %s on line %d (missing ';' at the end of line %d?)\n",
                     previousTokenLine, message, yylloc.first_line, previousTokenLine);
    else
        std::fprintf(stderr, "line %d: syntax error: %s\n", yylloc.first_line, message);
    ++syntaxErrors;
}
