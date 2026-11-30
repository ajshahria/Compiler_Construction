# compiler: the C++ compiler

**Author:** Abdul Julil Shahria · part of [Tricora](../../readme.md), the Compiler Construction Lab project

`compiler` is a minimal compiler for the lab manual's mini language written in **C++** style. It is built with **Flex**, **Bison** and **C++11**. It takes a program written exactly as in the manual, or the same program written as simple C++ (`#include <iostream>`, `int main()`, `cout`, `cin`, `for`), and produces **Three Address Code (TAC)**, the output the manual requires. A bonus phase then optimizes the TAC.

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
| Headers | `#include <iostream>` is required (it enables `cout`, `cin` and `endl`); 84 standard C and C++ headers are recognised, `#include` lines must come before any code, and `using namespace std;` is accepted. |
| Main function | `int main() { ... }` or `int main(void)`. `void main()` is rejected (`'main' must return int`). Only variable declarations (globals) may appear outside `main`. |
| Types | `int`, `float`, `bool`; one variable per declaration: `int a = 1;` |
| Output and input | `cout << "sum = " << x << endl;`, `std::cout`, `cin >> a >> b;` |
| Loops and branches | `if` / `else`, `while`, `for`, `break`, `continue`, `return` |
| Operators | `+ - * / %`, `< > <= >= == !=`, `&& \|\| !`, unary `-`, and `=` |

**Left out on purpose** to keep the compiler small: functions, arrays, `do-while`, `switch`, the ternary `?:`, `++`/`--`, `+=`-style operators, `double`/`long`/`short`/`const`, and several variables in one declaration. Write `i = i + 1` instead of `i++`, and `int a; int b;` instead of `int a, b;`. Using one of these operators gives a clear error such as `'++' is not supported in this language`.

The full grammar, including the precedence table and the error-recovery rules, is in [`docs/grammar.md`](docs/grammar.md).

## What was removed, and the consequences

The compiler used to support more of C++. It was cut down to keep it small and easy to explain (about 1,750 lines of source were removed). This is what went, and what it costs.

| Removed | What you write instead | Consequence |
|---|---|---|
| Functions, parameters, calls, recursion | Everything inside `main` | No code reuse and no recursion; longer programs. `return` is only allowed in `main`. The manual's §14 bonus for functions is no longer met by this compiler. |
| Arrays (`int a[5]`, `a[i]`, `cin >> a[i]`) | Separate variables | Programs that store a list (sorting, sum of N inputs, searching) can no longer be written. The §14 bonus for arrays is no longer met. |
| `switch` / `case` / `default` | An `if` / `else if` chain | More verbose branching. The §14 bonus for `switch-case` is no longer met. |
| `do-while` | `while` | A body that must run at least once needs a flag or a duplicated line. The §14 bonus for `do-while` is no longer met. |
| Ternary `c ? a : b` | `if` / `else` | Choosing a value takes several lines. |
| `++`, `--`, `+=`, `-=`, `*=`, `/=` | `i = i + 1` | Longer code. Most textbook C++ uses `i++` in `for` loops, so code copied from a book or the web is rejected until it is rewritten. |
| `double`, `long`, `long long`, `short`, `const` | `float` and `int` | Real C++ programs using these types are rejected. |
| Several variables per declaration (`int a, b;`) | `int a; int b;` | Very common in textbook code, so many ordinary programs are rejected. |
| x86 assembly (`--asm`, `-o`) | — | No machine code: the compiler stops at TAC (optimized). This was beyond the manual's scope and not graded. |
| TAC interpreter (`--run`) | — | Programs can no longer be run, so the output of a program cannot be seen and the TAC cannot be checked by executing it. `cin` only appears as `read x` in the TAC. The website has no Output tab or input box for C++. |
| Graphviz AST (`--dot`) | `--ast` (the website still draws the AST as a tree) | The §14 bonus "AST visualization with Graphviz" is no longer met by this compiler. |

**What stays:** every requirement of the manual's core (lexer, parser, AST, symbol table, the six semantic rules, TAC), plus the C++ form (`#include`, `int main()`, `cout`, `cin`), `for`, `break`, `continue`, the optimizer (`--opt`), error recovery and the web interface.

### Difficulties the change caused

- **It touched every phase.** Each feature ran through the lexer, parser, AST, symbol table, semantic analyzer, TAC generator and optimizer, so removing one meant changing all of them consistently.
- **Bad error messages at first.** Once the tokens were gone, `int a, b;` gave `unexpected $undefined` and `a[i]` gave a cascade of syntax errors. A new lexer rule now reports each removed operator in one clear line (`'++' is not supported in this language`).
- **Tests had to be redone.** 6 tests only checked removed features and were deleted; 12 more used `++`, `+=` or `int a, b;` and were rewritten. All expected outputs were regenerated (46 tests now, down from 51). The rewritten programs give the same TAC as before.
- **Weaker testing.** The tests used to check each program's real output with `--run`; now they can only compare the TAC text, so a wrong-but-plausible TAC would not be caught by running it.
- **The website had to change.** The C++ entry lost its Assembly and Output tabs and its input box, and the C++ examples that showed program output now show TAC.
- **The three compilers no longer match.** The C and Java compilers still have every feature, so the shared README, the report and the web interface had to explain where C++ differs.
- **Documentation and report** (README files, grammar, `PROJECT_REPORT.md`, and the Word/PDF report) all had feature lists and test counts that had to be corrected.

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
<iostream>          2     I/O           enables cout / endl  - std::cout / std::cin streams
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

**Three Address Code** for a program that reads two numbers and prints their product:

```cpp
int count;
float price;
cin >> count >> price;
cout << count << " items x " << price << " = " << count * price << endl;
```

```text
    read count
    read price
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
Lexical error [line 7]: '++' is not supported in this language

Syntax error [line 8]: syntax error, unexpected KW_COUT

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

## Tests

```bash
make test                          # build, then run all 46 tests
bash tests/run_tests.sh --update   # rewrite the .expected files after an intended change
```

Each `tests/<category>/<name>.cpp` is paired with `<name>.expected`, which holds the expected output of `--headers --tac --opt`. A test can set compiler flags on its first line (`// flags: --allow-no-header`).

| Folder | Count | Programs |
|---|---|---|
| `valid/` | 21 | beginner_main, cin_float_bool, fibonacci, floats_scopes, gcd_palindrome, global_variable, harmonic, headers_iostream, indented_include, loops_bool, manual_sample_no_header, nested_control, primes, sample_manual, temperature_collatz, textbook_for_loop, textbook_hello, textbook_if_else, textbook_sum, textbook_using_hello, textbook_using_sum |
| `lexical/` | 8 | bad_identifier, bad_string, include_after_code, invalid_char, missing_header, unknown_header, unsupported_features, unterminated_comment |
| `syntax/` | 9 | bad_main, main_without_braces, main_without_type, missing_semicolon, no_main, statement_outside_main, two_mains, unbalanced, void_main |
| `semantic/` | 8 | cout_without_iostream, invalid_assignment, invalid_expression, jump_errors, redeclaration, scope_violation, type_mismatch, undeclared |

Current result: **46 passed, 0 failed**.
