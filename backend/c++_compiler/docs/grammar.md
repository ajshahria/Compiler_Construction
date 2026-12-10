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
type          → 'int' | 'float' | 'bool'
decl          → type declarator ';'           (one variable per declaration)
declarator    → ID | ID '=' expr
simple_assign → ID '=' expr | ID '++' | ID '--' | '++' ID | '--' ID
assign_stmt   → simple_assign ';'
do_stmt       → 'do' stmt 'while' '(' expr ')' ';'
for_stmt      → 'for' '(' for_init ';' for_cond ';' for_step ')' stmt
              | 'for' '(' type ID ':' ID ')' stmt          (range-based, over an array)
for_init      → ε | simple_assign | type ID '=' expr
for_cond      → ε | expr                 (ε means true)
for_step      → ε | simple_assign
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

To keep the compiler small, it leaves out the ternary `?:`, the compound assignments
`+= -= *= /=`, the types `double`/`long`/`short`/`const` and several variables in one
declaration. `+=`, `-=`, `*=`, `/=` and `?` are reported as a lexical error, for example
`'+=' is not supported in this language`.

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
call_stmt     ::= IDENTIFIER "(" call_args ")" ";"
call_args     ::= ε | arg_list
arg_list      ::= expr | arg_list "," expr
declarator    ::= ... | IDENTIFIER "[" INT_LIT "]"
                | IDENTIFIER "[" INT_LIT "]" "=" "{" arg_list "}"
                | IDENTIFIER "[" "]" "=" "{" arg_list "}"
simple_assign ::= ... | IDENTIFIER "[" expr "]" "=" expr
                | IDENTIFIER "[" expr "]" ("++" | "--")
cin_list      ::= ... | IDENTIFIER "[" expr "]" | cin_list ">>" IDENTIFIER "[" expr "]"
expr          ::= ... | IDENTIFIER "[" expr "]" | IDENTIFIER "(" call_args ")"
```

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
- `string` needs `#include <string>`. `string + string` and `string + char` give a `string` (two literals cannot be joined); `==` and `!=` compare two strings. Arrays of strings are not supported.
- `to_string(e)` needs `#include <string>`; `e` must be an int, float, char or bool, and the result is a `string`. It is a unary node in the AST and `t = to_string a` in the TAC. Like C++, a float gets six decimals (`to_string(2.5)` is `"2.500000"`) and a char gives its code (`to_string('3')` is `"51"`).
