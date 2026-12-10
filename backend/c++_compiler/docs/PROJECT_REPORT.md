# compiler (C++): Project Report

Compiler Construction Lab, Metropolitan University, Department of CSE
Component: compiler front end with a C++ flavour (Flex + Bison + C++11), `backend/c++_compiler`
Author: Abdul Julil Shahria

This report follows the chapter structure in section 12 of the lab manual. Screenshots required by section 11 go in the places marked **[Screenshot]**.

---

## 1. Introduction

During the semester the compiler phases were studied separately. This project joins them into one working pipeline for the fixed language of the lab manual. This component also accepts the language in a C++ style: `#include <iostream>`, `int main()`, `cout`, `cin` and functions. It shows how the same front-end design applies to a C++-like surface syntax, and it is kept deliberately small so every part can be explained in the viva.

## 2. Objectives

- Tokenise the language with Flex and report invalid tokens with line numbers.
- Parse it with an unambiguous Bison grammar, report syntax errors, and recover from them.
- Build an AST and print it readably (and as a Graphviz graph).
- Keep a symbol table with nested scopes.
- Enforce the semantic rules of manual 4.5, plus the C++ rules for `#include <iostream>`, `main`, `break`/`continue`, `switch`, arrays and functions.
- Generate Three Address Code for expressions, control flow, output and input.
- Back every phase with test programs and expected outputs.

## 3. Language specification

**Types:** `int`, `float`, `bool`.

**Statements:**
- declaration (`int x;` or `int x = e;`), one variable per declaration
- assignment
- `print e;` (the manual's form), `cout << e << "text" << endl;`, `cin >> x >> y;`
- `if`, `if-else`, `while`
- nested blocks, each with its own scope
- bonus: `for`, `do-while`, `switch`/`case`/`default`/`break`, `continue`, `x++`, `++x`, `x--`, `--x`, arrays (also 2D), functions with parameters and `return`

**Operators:** `+ - * / %`, `< > <= >= == !=`, `&& || !`, unary `-`.

**Program form:** a file with no `#include` and no `main` is compiled as the manual's language: a bare list of statements, exactly as the sample program in section 5.5. Any other file is C++: it must include `<iostream>` before any code and define `int main() { ... }`; only global variables and other functions may appear outside `main`. `--strict` always requires the C++ form; `--manual` (or `--allow-no-header` and `--allow-no-main`) relaxes it.

**Everyday C++ syntax (beyond the manual):** several variables per declaration (`int a, b = 2;`), compound assignments (`+= -= *= /= %= &= |= ^= <<= >>=`), `x = y = 0`, `++`/`--` inside expressions, the ternary `?:`, casts (`(int)x`, `int(x)`, `static_cast<double>(n)`), bitwise operators, `sizeof`, commas in `for`, numbers as conditions (`while (n)`, `!n`), the types `double` (a float), `long long` (64 bits), `short` / `long` / `unsigned` (ints) and `const`, and the literals `0x1F`, `1e3`, `2.5f`, `100L`. Functions also take prototypes, array parameters, references (`int& x`), default values and overloads; arrays may be 2D and sized by a `const int`. These were first left out to keep the compiler small and later added back, because almost every textbook program uses some of them.

The complete CFG, precedence table and lexical rules are in [`grammar.md`](grammar.md).

**Typing rules:**

| Construct | Operands | Result |
|---|---|---|
| `+ - * /` | int/float | int if both are int, otherwise float |
| `%` | int, int | int |
| `< > <= >=` | int/float | bool |
| `== !=` | two numbers or two bools | bool |
| `&& \|\|`, `!` | bool | bool |
| unary `-` | int/float | same type |
| assignment, initializer | value type equals variable type, or int stored into float | |
| `if`/`while`/`for`/`do-while` condition | bool | |
| array index | int | |

**char and strings (beyond the manual).** The manual's language has no text type, but a C++ program that asks for a name needs one, so the compiler also accepts `char` (`char c = 'A'; cin >> c; cout << c;`), char arrays (`char name[50]; cin >> name; cout << name;`, `char s[] = "hi"`) and `string` (`string s = "hi"; s + t; s == t; to_string(n)`, which needs `#include <string>`). A char is a small integer: `c + 1` is an int, and char and int assign to each other. A char array is used whole only in `cin >>` and `cout <<`. In the TAC, constants are written `'A'` and `"text"`, `cin >> s` and `cout << s` on a char array are `reads s` and `outsa s`, `s + t` on strings joins the text, and `to_string(n)` is `t = to_string n`. The optimizer folds a char like an int and never folds a string. Member functions (`s.length()`) and arrays of strings are reported as not supported.

## 4. Compiler architecture

```text
 source (.cpp)
     |
     v
 Preprocessor      (src/preprocessor/)  #include lines: known headers, include-before-code rule
 Lexical analyzer  (src/lexer/lexer.l)  -- tokens + lines -->
 Syntax analyzer   (src/parser/parser.y, builds the AST in src/ast/) -- AST -->
 Semantic analyzer (src/semantic/ + src/symbol_table/) -- typed AST -->
 TAC generator     (src/tac/) --> Three Address Code
 Optimizer         (src/optimizer/, --opt)      bonus
 Interpreter       (src/interpreter/, --run)    bonus
```

The driver, `src/main.cpp`, runs the phases in order and stops after the first phase that reports an error. Bison calls `yylex()` whenever it needs a token, so lexing and parsing run together. Errors go to standard error as `Lexical error [line N]: ...`, `Syntax error [line N]: ...` or `Semantic error [line N]: ...`. The options `--headers`, `--tokens`, `--ast`, `--dot`, `--symtab`, `--tac`, `--opt`, `--run` and `--all` show each phase's output, each under its own `=== ... ===` heading. The exit status is 0 for a correct program and 1 otherwise. The project's web UI (`frontend/` and `server/` at the repository root) shows every phase in its own tab.

## 5. Lexer design

- `#include <name>` and `#include "name"` are matched at the start of a line (indentation allowed). The preprocessor module checks the name against 84 known C and C++ headers and requires every `#include` to come before any code. `using namespace std;` is accepted and ignored.
- Keywords are listed before the identifier rule; when both match the same text, Flex prefers the earlier rule. `cout`, `cin`, `endl` and `std::` forms are keywords.
- Multi-character operators (`<< >> ++ -- <= >= == != && ||`) win over single characters by longest match.
- Float literals accept a fraction or an exponent (`3.14`, `.5`, `1e3`); `[0-9]+` is an integer literal. String and character literals are kept for `cout`.
- `[0-9]+{ID}`, such as `2abc`, is reported as an *invalid identifier*.
- Type keywords pass their size in bytes to the parser (`double` 8, `long long` 8, `char` 1) for `sizeof`; `short`, `long` and `unsigned` (with an optional `int`) are int tokens and `long long` a 64-bit one. Integer literals may be hex or octal and carry `u`/`l`/`ll` suffixes; one written with `ll` or too big for an `int` is a `LONG_LIT`.
- `//` comments, whitespace and `/* */` comments are discarded. `/*` enters an exclusive `BLOCKCOMMENT` start condition; end-of-file inside it reports *unterminated block comment* at the line where the comment opened. An unterminated string is reported the same way.
- `.` catches every other character, reports *invalid character* and skips it, so all lexical errors in a file are found.

`YY_USER_ACTION` copies `yylineno` into `yylloc` for every token. The lexer remembers the line of its last error, so the parser does not add a second, misleading error on that line.

## 6. Parser design

The grammar uses one `expr` rule with Bison precedence declarations, from lowest: `||`, `&&`, `== !=`, `< > <= >=`, `+ -`, `* / %`, then unary `! -` with `%prec UMINUS`. Every binary operator is left-associative. The dangling else is resolved by giving `else` a higher precedence than `LOWER_THAN_ELSE`, so Bison shifts the `else`. Bison 2.4.2 reports **no conflicts**.

The top level is a list of declarations, functions, `main` and statements. The driver then checks the shape: exactly one `int main()`, not `void main()`, and no statement outside `main` (unless the file is in the manual's form).

**Error handling.** `%error-verbose` produces messages such as `syntax error, unexpected KW_PRINT, expecting ';'`. The rules `stmt: error ';'` and `block: '{' stmt_list error '}'` let the parser drop the broken statement and continue, so `tests/syntax/missing_semicolon.cpp` and `tests/syntax/unbalanced.cpp` each report two errors in one run.

## 7. Abstract Syntax Tree

A node (`src/ast/ast.h`) has a `kind`, a `line` and a `type`, which semantic analysis fills in. Each kind is its own small class (`BlockNode`, `VarDeclNode`, `AssignNode`, `IfNode`, `WhileNode`, `BinaryNode`, `CoutNode`, `CinNode`, `FunctionNode` and so on). Nodes are created bottom-up in the Bison actions; punctuation, `#include` lines and the `main` wrapper are dropped. `cout` and `print` keep their own node kinds, so the AST shows what was written. `--ast` prints an indented tree; for `c = a + b * 2;` it prints:

```text
Assign c (line 6)
  BinaryOp '+'
    Ident a
    BinaryOp '*'
      Ident b
      IntLit 2
```

`--dot` prints the same tree as a Graphviz graph (bonus), and the web UI draws it as a diagram.

## 8. Semantic analysis

`src/semantic/semantic.cpp` walks the AST. It opens a scope for every block, every `for` header and every function.

| Rule | How it is detected | Message (example) |
|---|---|---|
| Undeclared variable | not visible, and never declared anywhere | `undeclared variable 'b'` |
| Redeclaration | name already exists in the *current* scope | `redeclaration of 'x' in the same scope (first declared at line 3)` |
| Scope violation | not visible, but declared earlier in a block that has closed | `scope violation: 'inner' was declared in an inner block (line 5) and is not visible here` |
| Type mismatch | initializer has the wrong type | `type mismatch: cannot initialize bool 'b' with a value of type float` |
| Invalid assignment | value type not assignable to the variable | `invalid assignment: cannot assign bool to int variable 'x'` |
| Invalid expression | operand types violate the typing table | `invalid operands to '&&': int and bool (logical operators need bool operands)` |
| `cout` without the header | `cout` used but `<iostream>` not included | `'cout' is not declared: add #include <iostream>` |
| `break` / `continue` misplaced | outside any loop (or switch, for `break`) | `'break' statement not within a loop or switch` |
| `switch` checks | duplicate case values, more than one `default` | `duplicate case value 1 in switch` |
| Arrays and functions | array size and initializer count, index type, argument count and types, `return` type | `array index of 'a' must be int, found float` |

An expression whose type cannot be determined gets the internal type `TY_ERROR`, and no further errors are reported about it. This stops one mistake from causing a chain of errors.

## 9. Symbol table

`src/symbol_table/` holds a vector of scopes, used as a stack. Each scope is a `std::map` from a name to its `Symbol`: type, scope id, declaration line, unique TAC name, and, for the bonus features, array length, function parameters and the function a local belongs to. Scope 0 is the global scope.

- `insert` adds to the innermost scope and fails if the name is already there.
- `lookup` searches from the innermost scope outwards, so inner declarations shadow outer ones.
- `enterScope` / `exitScope` push and pop scopes. Once a scope is popped, its names are no longer visible.
- `findClosed` finds a name declared in a scope that has closed, which is how a scope violation is told apart from an undeclared name.

Every declaration is also kept in a history in program order, which `--symtab` prints. A later declaration of an existing name gets a unique TAC name, `x_1`, `x_2`, …:

```text
Name      Type      Scope   Line
------------------------------------
x         int       0       1
x_1       int       1       4
```

## 10. Intermediate code

`src/tac/tac.cpp` builds a list of instructions, each with one operator and at most two operands and a result: `x = y`, `t = a op b`, `t = op a`, `t = (float) a`, `ifFalse c goto L`, `goto L`, `L:`, `print x`, and for C++ output and input `out x`, `outs "text"`, `outnl` and `read x`. Expressions are generated in post-order, and each result goes into a new temporary `t1, t2, …`. An int operand of a float operation is converted with an explicit `(float)` instruction.

```text
if (c) S1 else S2          while (c) S              do S while (c);
  <c>                      L1:                      L1:
  ifFalse c goto L1          <c>                      <S>
  <S1>                       ifFalse c goto L2        <c>
  goto L2                    <S>                      ifFalse c goto L2
L1:                          goto L1                  goto L1
  <S2>                     L2:                      L2:
L2:
```

`for` puts its update just before the jump back, and `continue` jumps to the update. `switch` compares the selector with each case value and falls through as in C++; `break` jumps to the end label of the innermost loop or switch. Arrays use `t = a[i]` and `a[i] = t`; a function is a `func f:` … `endfunc` block generated after `main`, with `formal x`, `param x`, `t = call f n` and `return x`.

For the manual's section 4.6 example the output matches the manual exactly: `a = 5`, `b = 10`, `t1 = b * 2`, `t2 = a + t1`, `c = t2`. For the sample program of section 5.5 it produces the same TAC as the C and Java compilers.

### Back end (beyond the manual's required phases)

- **Optimizer (`--opt`, a manual section 14 bonus):** constant folding and propagation inside basic blocks, `ifFalse` on a constant becomes `goto` or disappears, code after an unconditional `goto` is removed up to the next label, unused temporaries are dropped and temporary copies collapsed, and jumps to the next label and unused labels are removed. Known values are forgotten after a call and at function boundaries.
- **Interpreter (`--run`):** executes the TAC. `cin` reads whitespace-separated words from standard input; `cout` prints ints, floats (`%g`, as `cout` does) and bools as `1`/`0`, and `print` prints bools as `true`/`false`. Each call gets its own frame for the function's variables and temporaries, so recursion works. Bad or missing input, division or modulo by zero, an array index out of range, more than 10,000 nested calls and more than 10 million steps stop the program with `Runtime error: ...` and exit status 1.

The compiler has no x86 assembly output; the C and Java compilers have `--asm`.

## 11. Challenges

| Challenge | Resolution |
|---|---|
| Accepting both the manual's bare statement list and real C++ programs. | A file with no `#include` and no `main` is treated as the manual's form; the driver checks the C++ shape only for other files. `--strict` and `--manual` force one form. |
| `#include` lines are not tokens of the language. | A small preprocessor module records each header with its line, checks it against the known headers and enforces "includes before code"; `cout` and `cin` need `<iostream>`. |
| A shadowing variable overwrote the outer one in the TAC. | Unique TAC names (`x_1`) given by the symbol table. |
| `cout << a << b` and the shift `a << b` share the token `<<`. | `<<` has its C++ precedence in expressions, and the cout item rule `cout_list → expr` carries the precedence of `<<`, so in a cout chain each `<<` starts a new item; a shift inside cout needs parentheses, as it does in C++. |
| `a[k++] += 1` must work out its index once. | The read of `a[k++]` shares the index node of the write, and the TAC generator evaluates it once for both. |
| A reference parameter or an array parameter must change the caller's variable. | `param &x` / `param a[]` pass the caller's variable or array itself; the interpreter's frames live in a deque, so references into older frames stay valid while calls go on. |
| Keeping the compiler small enough to explain, without losing bonus marks. | About 930 lines were removed (`?:`, compound assignment, extra types, assembly output and the first interpreter); every item of section 14 still works. |
| Running C++ programs and reading `cin` input again after the trim. | A new, smaller interpreter (`src/interpreter/`) runs the TAC instruction list directly, with one frame per call. |
| Tests failed on Windows because of CRLF line endings. | The test runner strips `\r` before comparing outputs. |

## 12. Testing

`make test` runs `tests/run_tests.sh`. It compiles each `tests/<category>/*.cpp` file with `--headers --tac --opt` and compares the output with `<name>.expected`. A test can pass compiler options on its first line (`// flags: --allow-no-header`); a `--run` test is compared on its program output, with its input on the second line (`// input: 6 2.5 true`). Current result: **71 passed, 0 failed**.

| Category | Programs |
|---|---|
| valid (26) | `sample_manual` and `manual_sample_no_header` (manual 5.5), `arrays_functions`, `beginner_main`, `cin_float_bool`, `dot_ast`, `fibonacci`, `floats_scopes`, `gcd_palindrome`, `global_variable`, `harmonic`, `headers_iostream`, `indented_include`, `loops_switch_bool`, `nested_control`, `primes`, `run_cin`, `run_cin_bad_input`, `switch_continue_logic`, `temperature_collatz`, `textbook_for_loop`, `textbook_hello`, `textbook_if_else`, `textbook_sum`, `textbook_using_hello`, `textbook_using_sum` |
| lexical (8) | `bad_identifier`, `bad_string`, `include_after_code`, `invalid_char`, `missing_header`, `unknown_header`, `unsupported_features`, `unterminated_comment` |
| syntax (9) | `bad_main`, `main_without_braces`, `main_without_type`, `missing_semicolon`, `no_main`, `statement_outside_main`, `two_mains`, `unbalanced`, `void_main` |
| semantic (9) | `undeclared`, `redeclaration`, `scope_violation`, `type_mismatch`, `invalid_assignment`, `invalid_expression`, `cout_without_iostream`, `jump_errors`, `array_function_errors` |

**[Screenshot]** `make` building the project.
**[Screenshot]** `make test` with every test passing.
**[Screenshot]** `--all` on `tests/valid/manual_sample_no_header.cpp`.
**[Screenshot]** one lexical, one syntax and one semantic error.
**[Screenshot]** the web UI showing the AST, symbol table, TAC and Output tabs.

## 13. Conclusion

Each phase depends on the one before it. Line numbers recorded by the lexer reach the semantic error messages. Precedence decided in the parser makes the simple post-order TAC walk correct. The scope stack decides both which errors are reported and how variables are named in the TAC. Supporting the manual's form and the C++ form needed changes only in the lexer, the top of the grammar and a few driver checks; every later phase works on the same AST. Running the TAC with `--run` is a direct check that the generated code computes the right result.

## 14. References

1. *Compiler Construction Lab: Project Manual*, Metropolitan University, Department of CSE.
2. A. V. Aho, M. S. Lam, R. Sethi, J. D. Ullman, *Compilers: Principles, Techniques, and Tools*, 2nd ed., 2006.
3. B. Stroustrup, *The C++ Programming Language*, 4th ed., 2013.
4. GNU Bison manual, https://www.gnu.org/software/bison/manual/
5. Flex manual, https://westes.github.io/flex/manual/
6. AI assistance (Claude) was used while writing code and documentation, as manual section 10 permits. Every member must be able to explain every part.
