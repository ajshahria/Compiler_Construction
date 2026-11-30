# compiler: the C++ compiler

**Author:** Abdul Julil Shahria · part of [Tricora](../../readme.md), the Compiler Construction Lab project

`compiler` is a small compiler for the lab manual's mini language written in **C++** style. It is built with **Flex**, **Bison** and **C++11**. It takes a program written exactly as in the manual, or the same program written as C++ (`#include <iostream>`, `int main()`, `cout`, functions, arrays, `for`, `switch`, …), and produces **Three Address Code (TAC)**, the output the manual requires. A bonus phase then optimizes the TAC, and `--dot` draws the AST with Graphviz.

```text
source file
  │
  ├─► Preprocessor              src/preprocessor/    #include lines: known headers, include-before-code rule
  ├─► Lexer (Flex)              src/lexer/lexer.l    tokens, lexical errors
  ├─► Parser (Bison)            src/parser/parser.y  Abstract Syntax Tree, syntax errors, recovery
  ├─► Semantic analysis         src/semantic/  +  src/symbol_table/    scope and type errors
  ├─► TAC generation            src/tac/             Three Address Code  ◄── required output
  │
  └─► Optimizer (bonus)         src/optimizer/       --opt
```

## What it accepts

**The manual's language (section 5).** A file with no `#include` and no `main` is compiled as the manual's language, with no flags.

**The same program as C++ (bonus).** Any other file is treated as C++:

| Feature | Example |
|---|---|
| Headers | `#include <iostream>` is required (it enables `cout` and `endl`); 84 standard C and C++ headers are recognised, `#include` lines must come before any code, and `using namespace std;` is accepted. |
| Main function | `int main() { ... }` or `int main(void)`. `void main()` is rejected (`'main' must return int`). Only variable declarations (globals) and other functions may appear outside `main`. |
| Functions (bonus) | `int add(int a, int b) { return a + b; }`, `void show(float v) { ... }`, called as `add(1, 2)` or `show(x);`. Recursion works. Each argument must fit its parameter, and `return` must match the function's type. |
| Arrays (bonus) | `int a[5];`, `float b[] = {1.5, 2};`, `a[i] = 3;`, `a[i]++`. One dimension, `int` index. |
| Types | `int`, `float`, `bool`; one variable per declaration: `int a = 1;` |
| Output | `cout << "sum = " << x << endl;`, `std::cout`. There is no input: every value is written in the program. |
| Loops and branches (bonus) | `for`, `do-while`, `switch` / `case` / `default`, `break`, `continue`, `return` |
| Operators | `+ - * / %`, `< > <= >= == !=`, `&& \|\| !`, unary `-`, and (bonus) `x++`, `++x`, `x--`, `--x` |

Every bonus feature of manual section 14 is kept: arrays, functions, `for` / `do-while` / `switch-case`, unary operators with `++` / `--`, constant folding and dead code elimination (`--opt`), AST visualization with Graphviz (`--dot`), error recovery and the web interface.

The full grammar, including the precedence table and the error-recovery rules, is in [`docs/grammar.md`](docs/grammar.md).

## What was removed, and the consequences

The compiler was trimmed to keep it small and easy to explain. Only features that are **not** marked by the manual's bonus section were removed (about 930 lines of source, most of them the assembly generator and the interpreter):

| Removed | What you write instead | Consequence |
|---|---|---|
| Ternary `c ? a : b` | `if` / `else` | Choosing a value takes several lines. |
| `+=`, `-=`, `*=`, `/=` (also on array elements) | `x = x + e` (`x++` still works) | Slightly longer code; C++ copied from a book or the web must be rewritten. |
| `double`, `long`, `long long`, `short`, `const` | `float` and `int` | Real C++ programs that use these types are rejected. |
| Several variables per declaration (`int a, b;`) | `int a; int b;` | Very common in textbook code, so such programs must be split into one declaration per line. |
| x86 assembly (`--asm`, `-o`) | — | No machine code: the compiler stops at (optimized) TAC. This was beyond the manual's scope and not graded. |
| TAC interpreter (`--run`) | — | Programs cannot be run, so their output cannot be seen and the TAC cannot be checked by executing it. The website has no Output tab for C++. Not graded either. |
| Program input (`cin >> x`) | Give the variable its value in the program: `x = 5;` | A program cannot read data from the user, so every value must be written in the source. The manual's language has no input statement, so nothing graded is lost. Writing `cin` gives `'cin' is not supported: this language has no input`. |

Using a removed operator (or `cin`) gives one clear error, for example `'+=' is not supported in this language` or `'?' is not supported in this language`; `int a, b;` gives a syntax error at the `,`.

**No bonus marks are lost:** every item of manual section 14 still works, and the required phases (lexer, parser, AST, symbol table, the six semantic rules, TAC) are unchanged.

### Difficulties the change caused

- **It touched every phase.** Each feature ran through the lexer, parser, AST, semantic analyzer and TAC generator, so removing one meant changing all of them consistently, without breaking the bonus features that share the same code (for example `a[i]++` and `a[i] += e` were built by the same helper).
- **Clear error messages.** Without a special rule, a removed operator such as `?` would only cause a confusing syntax error. A lexer rule now reports each one in a single line.
- **Tests had to be redone.** Tests that used `+=`, `?:`, `double` or `int a, b;` were rewritten, and the expected outputs regenerated. The rewritten programs give exactly the same TAC as before.
- **Weaker testing.** The tests used to check each program's real output with `--run`; now they compare the TAC text only, so a wrong-but-plausible TAC would not be caught by running it.
- **The website had to change.** The C++ entry lost its Assembly and Output tabs, the input box was removed for every language, and the "Reading input" examples were deleted.
- **Input was removed from all three compilers.** `cin` (C++), `scanf` (C) and `Scanner` (Java) were taken out of each lexer, parser, semantic analyzer and TAC generator, and the TAC `read` instruction out of the C and Java interpreters and assembly generators. Tests that read input now assign the values in the program instead.
- **The three compilers no longer match exactly.** The C and Java compilers still have `--run` and `--asm`, so the shared README, the report and the web interface explain where C++ differs.

## Requirements

`g++` (C++11 or newer), `flex`, `bison` and `make`. On Windows, use MinGW/MSYS and run the commands in Git Bash. Tested with GCC 6.3, Flex 2.5.35, Bison 2.4.2 and GNU Make 3.81.

## Build

```bash
make            # writes build/compiler.exe
make clean      # deletes build/
```

Everything `make` generates (the parser and lexer sources, object files, `compiler.exe`) goes to `build/`, which is not committed.

## Run

```bash
build/compiler.exe examples/headers_demo.cpp                # Three Address Code (the default)
build/compiler.exe --all tests/valid/manual_sample_no_header.cpp   # every phase (the manual's sample)
build/compiler.exe --manual --all examples/sample.cpp       # has an #include but no main: needs --manual
build/compiler.exe --tac --opt examples/floats.cpp          # several phases in one run
python examples/demo_programs.py                            # build/demo.html: several programs, one tab per phase
```

| Option | Output |
|---|---|
| `--headers` | the `#include` headers, with their line, category and role |
| `--tokens` | the token stream |
| `--ast` | the Abstract Syntax Tree, indented |
| `--dot` | the Abstract Syntax Tree as a Graphviz graph (bonus): `build/compiler.exe --dot prog.cpp > ast.dot`, then `dot -Tpng ast.dot -o ast.png` |
| `--symtab` | the symbol table: name, type, scope, line |
| `--tac` | Three Address Code (the default) |
| `--opt` | optimized TAC (bonus) |
| `--all` | headers, tokens, AST, symbol table, TAC and optimized TAC |
| `--allow-no-header` | does not require `#include <iostream>` |
| `--allow-no-main` | does not require `int main()` |
| `--manual` | both of the above |
| `--strict` | always requires `#include <iostream>` and `int main()`, even for a file in the manual's style |

Several phase options can be combined; each phase is printed under its own heading, such as `=== Three Address Code ===`.

**Exit status:** `0` when the program compiled, `1` when it has errors or the file cannot be opened.

## Output of each phase

**Headers** (`--headers`, on `examples/headers_demo.cpp`)

```text
Header              Line  Category      Role in this compiler
<iostream>          2     I/O           enables cout / endl  - std::cout output stream
<vector>            3     Containers    accepted (no effect)  - dynamic array
<cmath>             4     Math          accepted (no effect)  - sqrt, pow, sin, ...
```

**Symbol table** (`--symtab`). A `for` loop variable lives in its own inner scope.

```text
Name      Type      Scope   Line
sum       int       1       6
i         int       2       7
average   float     1       10
big       bool      1       11
```

**Three Address Code** for a program that prints a product:

```cpp
int count = 3;
float price = 2.5;
cout << count << " items x " << price << " = " << count * price << endl;
```

```text
    count = 3
    price = 2.5
    out count
    outs " items x "
    out price
    outs " = "
    t1 = (float) count
    t2 = t1 * price
    out t2
    outnl
```

The int is converted to float explicitly (`(float) count`) before the multiplication.

## Error messages

Errors are printed as `<Kind> error [line N]: <description>`. Error recovery reports every error in one run, and compilation stops after the first phase that reports errors.

```text
Lexical error [line 1]: missing required header: add '#include <iostream>' at the top of the file
Lexical error [line 8]: invalid identifier '2count' (cannot start with a digit)
Lexical error [line 9]: invalid character '$'
Lexical error [line 8]: '+=' is not supported in this language
Lexical error [line 7]: 'cin' is not supported: this language has no input

Syntax error [line 8]: syntax error, unexpected KW_COUT, expecting ';'

Semantic error [line 7]: redeclaration of 'x' in the same scope (first declared at line 6)
Semantic error [line 8]: type mismatch: cannot initialize bool 'flag' with a value of type float
Semantic error [line 9]: undeclared variable 'y'
Semantic error [line 13]: scope violation: 'inner' was declared in an inner block (line 11) and is not visible here
Semantic error [line 14]: invalid assignment: cannot assign bool to int variable 'x'
Semantic error [line 15]: invalid operands to '&&': int and int (logical operators need bool operands)
```

## Directory contents

```text
c++_compiler/
├── Makefile                       make, make test, make clean
├── README.md                      this file
├── docs/
│   └── grammar.md                 formal CFG, precedence, lexical elements, error recovery
├── src/
│   ├── main.cpp                   command-line driver: runs the phases in order
│   ├── preprocessor/headers.*     known headers and the #include rules
│   ├── lexer/lexer.l              tokens, comments, #include lines, lexical errors
│   ├── parser/parser.y            grammar, AST construction, error recovery
│   ├── ast/ast.*                  AST node classes and the --ast printer
│   ├── symbol_table/symbol_table.*   stack of scopes: name, type, scope, line, TAC name
│   ├── semantic/semantic.*        scope and type checking
│   ├── tac/tac.*                  Three Address Code generation
│   ├── optimizer/optimizer.*      bonus: constant folding and propagation, dead and unreachable code
│   └── common/                    types.h, diagnostics.* (error messages and counts)
├── examples/
│   ├── sample.cpp                 the manual's sample program (section 5.5)
│   ├── floats.cpp                 float arithmetic, int/float mixing, shadowing
│   ├── headers_demo.cpp           standard headers, using namespace std, endl
│   └── demo_programs.py           writes build/demo.html
└── tests/                         see Tests below
```

## Arrays and functions in the TAC (bonus)

An array element is read with `t1 = a[i]` and written with `a[i] = t1`; the index counts
elements. A function is a `func f:` ... `endfunc` block: each parameter is taken with
`formal x`, and `return t1` leaves it. A call passes each argument with `param`, then calls:

```text
func square:            param 4
formal x                t2 = call square 1
t1 = x * x              print t2
return t1
endfunc
```

A `func` block is skipped when execution reaches it; its code only runs through a call.
The functions are generated after `main`.

## Tests

```bash
make test                          # build, then run all 51 tests
bash tests/run_tests.sh --update   # rewrite the .expected files after an intended change
```

Each `tests/<category>/<name>.cpp` is paired with `<name>.expected`, which holds the expected output of `--headers --tac --opt`. A test can set compiler flags on its first line (`// flags: --allow-no-header`).

| Folder | Count | Programs |
|---|---|---|
| `valid/` | 24 | arrays_functions, beginner_main, dot_ast, fibonacci, float_bool, floats_scopes, gcd_palindrome, global_variable, harmonic, headers_iostream, indented_include, loops_switch_bool, manual_sample_no_header, nested_control, primes, sample_manual, switch_continue_logic, temperature_collatz, textbook_for_loop, textbook_hello, textbook_if_else, textbook_sum, textbook_using_hello, textbook_using_sum |
| `lexical/` | 9 | bad_identifier, bad_string, include_after_code, invalid_char, missing_header, no_input, unknown_header, unsupported_features, unterminated_comment |
| `syntax/` | 9 | bad_main, main_without_braces, main_without_type, missing_semicolon, no_main, statement_outside_main, two_mains, unbalanced, void_main |
| `semantic/` | 9 | array_function_errors, cout_without_iostream, invalid_assignment, invalid_expression, jump_errors, redeclaration, scope_violation, type_mismatch, undeclared |

Current result: **51 passed, 0 failed**.
