# Formal Grammar (CFG)

Terminals are in `monospace`; `ε` is the empty string. The grammar is implemented in
[`src/parser/parser.y`](../src/parser/parser.y).

## Core language (manual §5)

```
program      → stmt_list
stmt_list    → ε | stmt_list stmt
stmt         → decl | assign_stmt | if_stmt | while_stmt | print_stmt | block | ';'
block        → '{' stmt_list '}'
type         → 'int' | 'float' | 'bool'
decl         → type ID ';'  |  type ID '=' expr ';'
assign_stmt  → ID '=' expr ';'
if_stmt      → 'if' '(' expr ')' stmt
             | 'if' '(' expr ')' stmt 'else' stmt
while_stmt   → 'while' '(' expr ')' stmt
print_stmt   → 'print' expr ';'

expr         → expr '||' expr | expr '&&' expr
             | expr '==' expr | expr '!=' expr
             | expr '<' expr  | expr '>' expr | expr '<=' expr | expr '>=' expr
             | expr '+' expr  | expr '-' expr
             | expr '*' expr  | expr '/' expr | expr '%' expr
             | '!' expr | '-' expr | '(' expr ')'
             | INT_LIT | FLOAT_LIT | 'true' | 'false' | ID
```

The `expr` rule is ambiguous as written; Bison resolves it with precedence declarations.

| Level (low → high) | Operators | Associativity |
|---|---|---|
| 1 | `\|\|` | left |
| 2 | `&&` | left |
| 3 | `==` `!=` | left |
| 4 | `<` `>` `<=` `>=` | left |
| 5 | `+` `-` | left |
| 6 | `*` `/` `%` | left |
| 7 | `!` unary `-` | right |

**Dangling else:** `if (a) if (b) x; else y;` – the `else` belongs to the nearest `if`
(rule `if` without else has the lower precedence `LOWER_THAN_ELSE`, so Bison shifts `else`).

## Lexical elements

```
ID        → [A-Za-z_][A-Za-z0-9_]*
INT_LIT   → [0-9]+
FLOAT_LIT → [0-9]+ '.' [0-9]* | '.' [0-9]+ | (either of those or [0-9]+) followed by an optional exponent e[+-]?[0-9]+
STRING_LIT → "..."            with the escapes \n \t \r \0 \\ \" \'    (see "char and strings" below)
CHAR_LIT  → '.'               one character or escape
comments  → '//' … end of line   |   '/*' … '*/'     (discarded)
```

## C++ syntax on top of the core

```
stmt          → ... | do_stmt | for_stmt | return_stmt | main_def | switch_stmt
              | cout_stmt | cin_stmt | 'break' ';' | 'continue' ';'
main_def      → 'int' 'main' '(' ')' block | 'int' 'main' '(' 'void' ')' block | 'void' 'main' '(' ')' block
type          → base_type | 'const' base_type
base_type     → 'int' | 'float' | 'double' | 'bool' | 'char' | 'string'
              | 'short' | 'long' | 'unsigned' ... | 'long long'
decl          → type declarator_list ';'
declarator_list → declarator | declarator_list ',' declarator
declarator    → ID | ID '=' expr
lvalue        → ID | ID '[' expr ']' | ID '[' expr ']' '[' expr ']'
simple_assign → lvalue '=' expr | lvalue '=' chain_tail | lvalue ASSIGN_OP expr
              | lvalue '++' | lvalue '--' | '++' lvalue | '--' lvalue
chain_tail    → ID '=' expr | ID '=' chain_tail            (x = y = z = 0)
assign_list   → simple_assign | assign_list ',' simple_assign
assign_stmt   → simple_assign ';'
do_stmt       → 'do' stmt 'while' '(' expr ')' ';'
for_stmt      → 'for' '(' for_init ';' for_cond ';' for_step ')' stmt
              | 'for' '(' type ID ':' ID ')' stmt          (range-based, over an array)
for_init      → ε | assign_list | type declarator_list
for_cond      → ε | expr                 (ε means true)
for_step      → ε | assign_list
switch_stmt   → 'switch' '(' expr ')' '{' case_list '}'
case_list     → ε | case_list 'case' case_value ':' stmt_list | case_list 'default' ':' stmt_list
case_value    → INT_LIT | '-' INT_LIT
return_stmt   → 'return' ';' | 'return' expr ';'
cout_stmt     → 'cout' '<<' cout_list ';'
cout_list     → cout_item | cout_list '<<' cout_item
cout_item     → expr | STRING_LIT | 'endl'
cin_stmt      → 'cin' '>>' cin_list ';'
cin_list      → ID | cin_list '>>' ID
```

`x++` and `++x` are rewritten into `x = x + 1`; `for` becomes a `while` node that carries
the update step, so `continue` runs the step. `cout`, `cin`, `break`, `continue`, `return` and `switch` are
translated to labels and jumps in the Three Address Code.

## Everyday C++ syntax

```
ASSIGN_OP → '+=' | '-=' | '*=' | '/=' | '%=' | '&=' | '|=' | '^=' | '<<=' | '>>='
expr      → ... | expr '?' expr ':' expr
          | expr '&' expr | expr '|' expr | expr '^' expr | expr '<<' expr | expr '>>' expr | '~' expr
          | '(' type ')' expr | base_type '(' expr ')' | 'static_cast' '<' type '>' '(' expr ')'
          | 'sizeof' expr | 'sizeof' '(' type ')'
          | lvalue '++' | lvalue '--' | '++' lvalue | '--' lvalue
          | LONG_LIT
```

| Level (low → high) | Operators | Associativity |
|---|---|---|
| 1 | `?:` | right |
| 2 | `\|\|` | left |
| 3 | `&&` | left |
| 4 | `\|` | left |
| 5 | `^` | left |
| 6 | `&` | left |
| 7 | `==` `!=` | left |
| 8 | `<` `>` `<=` `>=` | left |
| 9 | `<<` `>>` | left |
| 10 | `+` `-` | left |
| 11 | `*` `/` `%` | left |
| 12 | `!` `~` unary `-` casts `sizeof` | right |

- In a `cout` chain `<<` separates the items (`cout_list → expr %prec '<<'`), so
  `cout << a << b` prints `a` then `b`; write `cout << (a << 2)` for a shift.
- `x op= e` is rewritten to `x = x op e`, and like C++ the result is converted to `x`'s type
  (`int x; x += 1.5;` truncates). On an element, `a[i] += e` works out the index once.
- `x = y = 0` becomes `y = 0; x = y`; `i = 0, j = 4` in a `for` is a list of assignments.
- `++` and `--` inside an expression (`a = i++`, `arr[k++]`, `cout << ++i`) give the old or the
  new value; as a statement they stay `x = x + 1`.
- A number used as a condition means "not zero": `if (n)`, `while (n--)`, `!n`, `a && b` on
  ints, and the condition of `?:`. A string condition is an error.
- `?:` needs two values of one type (two numbers mix like `+`); it becomes jumps and one temporary.
- Casts convert between numbers and bool: `(int)3.9` is 3, `(char)66` is `'B'`, `(double)n / 2`.
- Bitwise operators need ints. `sizeof` gives bytes: `int` 4, `double` 8, `char` 1, an array
  its length times its element size (so `sizeof(a) / sizeof(a[0])` is the length).
- Types: `double` is a `float` (both are computed in double precision), `short`, `long` and
  `unsigned` are ints, `long long` is a 64-bit integer, and `const` forbids later changes.
- Literals: hex `0x1F` and octal `017`, suffixes `100L`, `5u`, `2.5f`, exponents `1e3`; an
  integer too big for an `int` or written with `LL` is a `long long` (`LONG_LIT`).

## Error recovery

`stmt → error ';'` skips to the end of a broken statement and `block → '{' stmt_list error '}'`
skips to the end of a broken block, so several syntax errors can be reported in one run.

## Arrays and functions (bonus, manual section 14)

These productions extend the grammar above (`src/parser/parser.y`):

```bnf
stmt          ::= ... | function_def | call_stmt
function_def  ::= type IDENTIFIER "(" params ")" block
                | "void" IDENTIFIER "(" params ")" block
params        ::= ε | "void" | param_list
param_list    ::= type IDENTIFIER | param_list "," type IDENTIFIER
function_def  ::= ... | type IDENTIFIER "(" params ")" ";"          (a prototype)
                | "void" IDENTIFIER "(" params ")" ";"
param         ::= type IDENTIFIER | type                          (unnamed, in a prototype)
                | type "&" IDENTIFIER                              (a reference)
                | type IDENTIFIER "[" "]" | type IDENTIFIER "[" dim "]"   (an array)
                | type IDENTIFIER "[" "]" "[" dim "]"              (a 2D array)
                | type IDENTIFIER "=" expr                         (a default value)
call_stmt     ::= IDENTIFIER "(" call_args ")" ";"
call_args     ::= ε | arg_list
arg_list      ::= expr | arg_list "," expr
dim           ::= INT_LIT | IDENTIFIER                             (a const int)
declarator    ::= ... | IDENTIFIER "[" dim "]"
                | IDENTIFIER "[" dim "]" "=" "{" arg_list "}"
                | IDENTIFIER "[" "]" "=" "{" arg_list "}"
                | IDENTIFIER "[" dim "]" "[" dim "]" [ "=" "{" arg_list "}" | "=" "{" row_list "}" ]
                | IDENTIFIER "[" "]" "[" dim "]" "=" "{" row_list "}"
row_list      ::= "{" arg_list "}" | row_list "," "{" arg_list "}"
cin_list      ::= lvalue | cin_list ">>" lvalue
expr          ::= ... | lvalue | IDENTIFIER "(" call_args ")"
```

- **2D arrays** `int m[2][3]` are stored row by row: the semantic analyzer turns `m[i][j]`
  into element `i * 3 + j`. Values may be given in rows (`{{1, 2, 3}, {4, 5}}`, missing ones
  are 0) or in one list.
- **Array sizes** may be a `const int` with a known value: `const int N = 5; int a[N];`.
- **Array parameters** `int a[]` (or `int m[][3]`) take a whole array of the same element type
  (and the same column count); the function works on the caller's array (`param a[]` in the
  TAC). Its length is not known inside, so `sizeof` and range-for on it are errors.
- **References** `int& x` take a variable or an element of exactly that type, and the function
  changes the caller's variable (`param &x`, `param &a[i]`). `const int& x` is passed by value.
- **Default values** `int f(int a, int b = 10)` must be literals and come last; a call may
  leave those arguments out.
- **Prototypes** `int f(int, int);` declare a function whose body comes later. A call to a
  function that never gets a body is an error.
- **Overloading**: functions may share a name when their parameter lists differ. A call picks
  the one that fits its arguments best (exact types beat a char → int promotion, which beats
  other conversions); no fit or a tie is an error. The TAC names overloads `f`, `f#2`, `f#3`, ...

`a[i]++` is rewritten to `a[i] = a[i] + 1` in the parser, like `x++`. Functions are
generated after `main` in the TAC (`func f:` ... `endfunc`). The grammar has no conflicts.

A range-based `for (int x : arr) body` must name an array. The parser keeps it as a `ForEach`
node; the semantic analyzer, which knows the array's length, rewrites it into an index loop
`{ int x#i = 0; while (x#i < length) { int x = arr[x#i]; body } step x#i = x#i + 1 }` and checks
that instead, so `x` must accept the element type and `break` / `continue` work as in any loop.
The hidden index `x#i` (a `#` cannot appear in a program's names) shows in `--symtab` and the TAC.

## char and strings (beyond the manual)

```
type          ::= ... | "char" | "string"          ("std::string" is the same token)
declarator    ::= ... | IDENTIFIER "[" INT_LIT "]" "=" STRING_LIT
                | IDENTIFIER "[" "]" "=" STRING_LIT
expr          ::= ... | CHAR_LIT | STRING_LIT | "to_string" "(" expr ")"   ("std::to_string" is the same token)
case_value    ::= ... | CHAR_LIT
cout_item     → expr | 'endl'       (a STRING_LIT or CHAR_LIT written directly is printed as text)
```

`CHAR_LIT → '.'` (one character or escape). `STRING_LIT` is now an expression, so it is no
longer a separate `cout_item`; the parser turns a literal item back into plain text, which
keeps the TAC `outs "..."`. A `.name` after an identifier (`s.length()`) is a lexical error:
member functions are not supported.

- A char is a small integer (`c + 1` is an `int`); char and int assign to each other, and `switch` takes an `int` or a `char`.
- A char array is used whole only in `cin >> s` and `cout << s`; `char s[N] = "text"` needs N ≥ length + 1.
- `string` needs `#include <string>`. `string + string` and `string + char` give a `string` (two literals cannot be joined); `==` and `!=` compare two strings. An array of strings (`string names[3] = {"a", "b", "c"};`) works like any array.
- `to_string(e)` needs `#include <string>`; `e` must be an int, float, char or bool, and the result is a `string`. It is a unary node in the AST and `t = to_string a` in the TAC. Like C++, a float gets six decimals (`to_string(2.5)` is `"2.500000"`) and a char gives its code (`to_string('3')` is `"51"`).
