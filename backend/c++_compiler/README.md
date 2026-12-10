# compiler: the C++ compiler

**Author:** Abdul Julil Shahria · part of [Tricora](../../readme.md), the Compiler Construction Lab project

`compiler` is a small compiler for the lab manual's mini language written in **C++** style. It is built with **Flex**, **Bison** and **C++11**. It takes a program written exactly as in the manual, or the same program written as C++ (`#include <iostream>`, `int main()`, `cout`, `cin`, functions, arrays, `for`, `switch`, …), and produces **Three Address Code (TAC)**, the output the manual requires. A bonus phase then optimizes the TAC, `--dot` draws the AST with Graphviz, and `--run` runs the program, reading `cin` input from standard input.

```text
source file
  │
  ├─► Preprocessor              src/preprocessor/    #include lines: known headers, include-before-code rule
  ├─► Lexer (Flex)              src/lexer/lexer.l    tokens, lexical errors
  ├─► Parser (Bison)            src/parser/parser.y  Abstract Syntax Tree, syntax errors, recovery
  ├─► Semantic analysis         src/semantic/  +  src/symbol_table/    scope and type errors
  ├─► TAC generation            src/tac/             Three Address Code  ◄── required output
  │
  ├─► Optimizer (bonus)         src/optimizer/       --opt
  └─► Interpreter (bonus)       src/interpreter/     --run: runs the TAC, cin reads standard input
```

## What it accepts

**The manual's language (section 5).** A file with no `#include` and no `main` is compiled as the manual's language, with no flags.

**The same program as C++ (bonus).** Any other file is treated as C++:

| Feature | Example |
|---|---|
| Headers | `#include <iostream>` is required (it enables `cout`, `cin` and `endl`); 84 standard C and C++ headers are recognised, `#include` lines must come before any code, and `using namespace std;` is accepted. |
| Main function | `int main() { ... }` or `int main(void)`. `void main()` is rejected (`'main' must return int`). Only variable declarations (globals) and other functions may appear outside `main`. |
| Functions (bonus) | `int add(int a, int b) { return a + b; }`, `void show(float v) { ... }`, called as `add(1, 2)` or `show(x);`. Recursion works. Each argument must fit its parameter, and `return` must match the function's type. Prototypes (`int add(int, int);`), array parameters (`void sort(int a[], int n)`, `int m[][3]`), references (`void swap(int& a, int& b)`), default values (`int area(int w, int h = 1)`) and overloading (`int add(int, int)` beside `double add(double, double)`). |
| Arrays (bonus) | `int a[5];`, `float b[] = {1.5, 2};`, `a[i] = 3;`, `a[i]++`, `cin >> a[i];`, 2D arrays (`int m[2][3] = {{1, 2, 3}, {4, 5, 6}}; m[i][j]`), sizes from a `const int` (`int a[N];`), `sizeof(a) / sizeof(a[0])`, and arrays of strings. |
| Types | `int`, `float`, `double` (a float), `bool`, `long long` (64 bits), `short` / `long` / `unsigned` (ints) and `const`; several variables per declaration: `int a = 1, b, c[3];` |
| Output and input | `cout << "sum = " << x << endl;`, `std::cout`, `cin >> a >> b;` |
| `char` and strings (beyond the manual) | `char c = 'A'; cout << c; cin >> c;`, `char name[50]; cin >> name; cout << name;`, `char s[] = "hi";`, `string s = "hi"; cin >> s; cout << s + t;`, `s == t`, `switch (c) { case 'y': ... }`. A char is a small integer (`c + 1` is an `int`; char and int assign to each other). A char array is used whole only in `cin >>` and `cout <<`, and a string initializer must fit it with its `'\0'`. `string` (or `std::string`) needs `#include <string>`; `+` joins a string with a string or a char, and `==` / `!=` compare the text. `to_string(n)` (or `std::to_string(n)`, also needs `<string>`) turns an int, float, char or bool into a string, as in `std::to_string(5) + "3"` → `"53"`. `s.length()` / `s.size()` give the length and `s[i]` reads or changes one character (`s[i] = 'x'`, `s[i] += 1`, `s[i]++`; an index out of range stops `--run`); other member functions such as `s.substr()` are reported as not supported. The library's `max(a, b)`, `min(a, b)` (both of the same type, as in C++), `abs(x)`, `fabs(x)` and `sqrt(x)`, also with `std::`, are accepted. |
| Loops and branches (bonus) | `for`, range-based `for (int x : arr)` over an array, `do-while`, `switch` / `case` / `default`, `break`, `continue`, `return` |
| Operators | `+ - * / %`, `< > <= >= == !=`, `&& \|\| !`, unary `-`, and (bonus) `x++`, `++x`, `x--`, `--x`, also inside expressions (`a = i++`). Compound assignments `+= -= *= /= %= &= \|= ^= <<= >>=`, `x = y = 0`, the ternary `c ? a : b`, casts `(int)x`, `int(x)`, `static_cast<double>(n)`, bitwise `& \| ^ ~ << >>`, `sizeof`, and `for (i = 0, j = n; i < j; i++, j--)`. A number works as a condition (`while (n)`, `!n`, `a && b`). Literals: `0x1F`, `017`, `1e3`, `2.5f`, `100L`. |

Every bonus feature of manual section 14 is kept: arrays, functions, `for` / `do-while` / `switch-case`, unary operators with `++` / `--`, constant folding and dead code elimination (`--opt`), AST visualization with Graphviz (`--dot`), error recovery and the web interface.

The full grammar, including the precedence table and the error-recovery rules, is in [`docs/grammar.md`](docs/grammar.md). The compiler's own project report (manual section 12) is [`docs/PROJECT_REPORT.md`](docs/PROJECT_REPORT.md).

## What was removed, and the consequences

The compiler was trimmed to keep it small and easy to explain. Only features that are **not** marked by the manual's bonus section were removed (about 930 lines of source, most of them the assembly generator and the interpreter). The trim first also removed the ternary `?:`, the compound assignments, the types `double` / `long` / `long long` / `short` / `const` and several variables per declaration; these were later **added back**, because textbook and web C++ uses them all the time. What stays removed:

| Removed | What you write instead | Consequence |
|---|---|---|
| x86 assembly (`--asm`, `-o`) | — | No machine code: the compiler stops at (optimized) TAC. This was beyond the manual's scope and not graded. |

**No bonus marks are lost:** every item of manual section 14 still works, and the required phases (lexer, parser, AST, symbol table, the six semantic rules, TAC) are unchanged.

### Difficulties the change caused

- **It touched every phase.** Each feature ran through the lexer, parser, AST, semantic analyzer and TAC generator, so removing one meant changing all of them consistently, without breaking the bonus features that share the same code (for example `a[i]++` and `a[i] += e` were built by the same helper).
- **Clear error messages.** Without a special rule, a removed operator such as `?` would only cause a confusing syntax error. A lexer rule now reports each one in a single line.
- **Tests had to be redone.** Tests that used `+=`, `?:`, `double` or `int a, b;` were rewritten, and the expected outputs regenerated (50 tests now, 51 before). The rewritten programs give exactly the same TAC as before.
- **The website had to change.** The C++ entry lost its Assembly tab.
- **The three compilers no longer match exactly.** The C and Java compilers still have `--asm`, so the shared README, the report and the web interface explain where C++ differs.

The TAC interpreter (`--run`) was removed at first and later added back as a new, smaller one (`src/interpreter/`), so C++ programs can read `cin` input and show their output again, on the command line and in the website's Output tab.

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
| `--run` | runs the program and prints its output (bonus); `cin` reads whitespace-separated values from standard input, for example `echo "3 2.5" \| build/compiler.exe --run prog.cpp`. Bad or missing input, division by zero and an array index out of range stop it with `Runtime error: ...` and exit status `1` |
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

Syntax error [line 8]: syntax error, unexpected KW_COUT, expecting ';'

Semantic error [line 7]: redeclaration of 'x' in the same scope (first declared at line 6)
Semantic error [line 8]: type mismatch: cannot initialize bool 'flag' with a value of type float
Semantic error [line 9]: undeclared variable 'y'
Semantic error [line 13]: scope violation: 'inner' was declared in an inner block (line 11) and is not visible here
Semantic error [line 14]: invalid assignment: cannot assign bool to int variable 'x'
Semantic error [line 15]: invalid operands to '&&': int and string (logical operators need bool or number operands)
```

## Directory contents

```text
c++_compiler/
├── Makefile                       make, make test, make clean
├── README.md                      this file
├── docs/
│   ├── grammar.md                 formal CFG, precedence, lexical elements, error recovery
│   └── PROJECT_REPORT.md          the compiler's project report (manual section 12)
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
│   ├── interpreter/interpreter.*  bonus: --run, executes the TAC (cin reads standard input)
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

## char and strings in the TAC

Constants are written `'A'` and `"text"`. `char s[] = "ok"` stores each character and the
ending `'\0'`; `cin >> s` and `cout << s` on a char array become `reads s` and `outsa s`;
`t = s + c` on a string joins the text:

```text
c = 'x'                 t = "a\tb"
s[0] = 'o'              t1 = t + c
s[1] = 'k'              reads s
s[2] = '\0'             outsa s
```

`--run` stops with `Runtime error: the input '...' (N characters) does not fit in char array
'name' of size M` when a word read by `cin >> name` is too long. The optimizer folds a char
like an int and never folds a string.

## Tests

```bash
make test                          # build, then run all 73 tests
bash tests/run_tests.sh --update   # rewrite the .expected files after an intended change
```

Each `tests/<category>/<name>.cpp` is paired with `<name>.expected`, which holds the expected output of `--headers --tac --opt`. A test can set compiler flags on its first line (`// flags: --allow-no-header`). A test whose flags include `--run` is compared on its program output instead, with the program's input on its second line (`// input: 6 2.5 true`).

| Folder | Count | Programs |
|---|---|---|
| `valid/` | 33 | arrays_functions, beginner_main, cin_float_bool, dot_ast, fibonacci, floats_scopes, gcd_palindrome, global_variable, harmonic, headers_iostream, indented_include, loops_switch_bool, manual_sample_no_header, nested_control, primes, run_char, run_char_array, run_char_array_too_long, run_cin, run_cin_bad_input, run_range_for, run_string, run_to_string, sample_manual, string_tac, switch_continue_logic, temperature_collatz, textbook_for_loop, textbook_hello, textbook_if_else, textbook_sum, textbook_using_hello, textbook_using_sum |
| `lexical/` | 9 | bad_identifier, bad_string, include_after_code, invalid_char, missing_header, string_method, unknown_header, unsupported_features, unterminated_comment |
| `syntax/` | 9 | bad_main, main_without_braces, main_without_type, missing_semicolon, no_main, statement_outside_main, two_mains, unbalanced, void_main |
| `semantic/` | 13 | array_function_errors, cout_without_iostream, invalid_assignment, invalid_expression, jump_errors, range_for_errors, redeclaration, scope_violation, string_errors, to_string_errors, to_string_without_header, type_mismatch, undeclared |

Current result: **73 passed, 0 failed**.
