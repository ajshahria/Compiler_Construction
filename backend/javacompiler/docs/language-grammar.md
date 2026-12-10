# MiniJava grammar

This is the context-free grammar implemented by `src/parser/parser.y`. Its core is exactly the language in section 5 of the lab manual. On top of that it allows:

- the Java spellings `boolean` and `System.out.println(...)`,
- an optional class/main wrapper around the statements (with `--strict` the wrapper is required and a bare list of statements, the manual's form, is rejected),
- the bonus statements of manual section 14: `for`, `do-while`, `switch`, `break`, `++` and `--`.

## Context-free grammar (BNF)

`ε` is the empty string. Terminals are quoted or written in capitals.

```text
<program>      ::= <stmt-list>                     (the manual's form; rejected with --strict)
                 | "class" IDENT "{" "public" "static" "void" "main"
                   "(" "String" "[" "]" IDENT ")" <block> "}"

<block>        ::= "{" <stmt-list> "}"
<stmt-list>    ::= <stmt-list> <statement> | ε

<type>         ::= "int" | "float" | "bool" | "boolean"

<statement>    ::= <type> IDENT ";"                                 (declaration)
                 | <type> IDENT "=" <expr> ";"                      (declaration with initializer)
                 | IDENT "=" <expr> ";"                             (assignment)
                 | "print" <expr> ";"                               (print, manual form)
                 | "System.out.println" "(" <expr> ")" ";"          (print, Java form)
                 | "System.out.print" "(" <expr> ")" ";"            (print without a newline)
                 | IDENT ".close" "(" ")" ";"                       (Scanner close: does nothing)
                 | "if" "(" <expr> ")" <statement>
                 | "if" "(" <expr> ")" <statement> "else" <statement>
                 | "while" "(" <expr> ")" <statement>
                 | <block>
                 -- bonus --
                 | IDENT "++" ";" | IDENT "--" ";"
                 | "for" "(" <for-init> ";" <opt-expr> ";" <for-update> ")" <statement>
                 | "for" "(" <type> IDENT ":" IDENT ")" <statement>     (enhanced for, over an array)
                 | "do" <statement> "while" "(" <expr> ")" ";"
                 | "switch" "(" <expr> ")" "{" <case-list> "}"
                 | "break" ";"

<for-init>     ::= ε | IDENT "=" <expr> | <type> IDENT "=" <expr>
<for-update>   ::= ε | IDENT "=" <expr> | IDENT "++" | IDENT "--"
<opt-expr>     ::= ε | <expr>
<case-list>    ::= <case-list> <case> | ε
<case>         ::= "case" INT_LITERAL ":" <stmt-list>
                 | "case" "true" ":" <stmt-list> | "case" "false" ":" <stmt-list>
                 | "default" ":" <stmt-list>

<expr>         ::= <expr> "||" <and-expr>      | <and-expr>
<and-expr>     ::= <and-expr> "&&" <eq-expr>   | <eq-expr>
<eq-expr>      ::= <eq-expr> "==" <rel-expr>   | <eq-expr> "!=" <rel-expr>   | <rel-expr>
<rel-expr>     ::= <rel-expr> "<" <add-expr>   | <rel-expr> ">" <add-expr>
                 | <rel-expr> "<=" <add-expr>  | <rel-expr> ">=" <add-expr>  | <add-expr>
<add-expr>     ::= <add-expr> "+" <mul-expr>   | <add-expr> "-" <mul-expr>   | <mul-expr>
<mul-expr>     ::= <mul-expr> "*" <unary>      | <mul-expr> "/" <unary>
                 | <mul-expr> "%" <unary>      | <unary>
<unary>        ::= "!" <unary> | "-" <unary> | <primary>
<primary>      ::= INT_LITERAL | FLOAT_LITERAL | "true" | "false" | IDENT | "(" <expr> ")"
```

The enhanced `for (int x : a) body` must name an array. Its length is known only after the
symbol table is built, so the semantic analyzer rewrites the node into
`for (int x.i = 0; x.i < length; x.i++) { int x = a[x.i]; body }` and checks that: `x` must
accept the element type, and `break` / `continue` work as in any loop. A `.` cannot appear in a
Java variable name, so the hidden index `x.i` never clashes with the program's names.

The layered `<expr>` rules spell out precedence. `parser.y` writes the same language as one `expression` rule plus Bison precedence declarations, which accept exactly the same programs.

## Precedence and associativity (lowest first)

| Level | Operators | Associativity |
|---|---|---|
| 1 | `\|\|` | left |
| 2 | `&&` | left |
| 3 | `==` `!=` | left |
| 4 | `<` `>` `<=` `>=` | left |
| 5 | `+` `-` | left |
| 6 | `*` `/` `%` | left |
| 7 | unary `!` `-` | right |

**Dangling else.** The token `ELSE` has a higher precedence than the rule `if ( expr ) statement` (`%prec LOWER_THAN_ELSE`). The parser therefore shifts `else` and attaches it to the nearest `if`. Bison reports no conflicts for the grammar.

## Lexical rules

| Token | Pattern |
|---|---|
| IDENT | `[A-Za-z_][A-Za-z0-9_]*` (excluding keywords) |
| INT_LITERAL | `[0-9]+` |
| FLOAT_LITERAL | `[0-9]+\.[0-9]+` with an optional exponent such as `e10` |
| keywords | `int float bool boolean if else while print true false for do switch case default break class public static void main String System.out.println` |
| operators | `+ - * / % < > <= >= == != && \|\| ! = ++ --` |
| delimiters | `{ } ( ) [ ] ; :` |
| comments (discarded) | `//` to end of line, `/* ... */` (may span lines) |
| whitespace (discarded) | spaces, tabs, carriage returns, newlines |

Anything else is a lexical error: an invalid character, a digit followed by letters (`2count`), or a `/*` comment that is never closed.

## Error recovery

```text
<statement> ::= error ";" | error "}"
```

After a syntax error the parser discards tokens up to the next `;` or `}` and continues parsing.

## Arrays, methods and continue (bonus, manual section 14)

These productions extend the grammar above (`src/parser/parser.y`):

```bnf
<program>      ::= ... | "class" IDENT "{" <members> "}" | "public" "class" IDENT "{" <members> "}"
<members>      ::= ε | <members> <member>
<member>       ::= <modifiers> "void" "main" "(" "String" "[" "]" IDENT ")" <block>
                 | <modifiers> <result_type> IDENT "(" <parameters> ")" <block>
<modifiers>    ::= "static" | "public" "static"
<result_type>  ::= <type> | "void"
<parameters>   ::= ε | <param_list>
<param_list>   ::= <type> IDENT | <param_list> "," <type> IDENT
<statement>    ::= ...
                 | <type> "[" "]" IDENT "=" "new" <type> "[" <expr> "]" ";"
                 | <type> "[" "]" IDENT "=" "{" <arg_list> "}" ";"
                 | IDENT "[" <expr> "]" "=" <expr> ";"
                 | IDENT "[" <expr> "]" "++" ";"  |  IDENT "[" <expr> "]" "--" ";"
                 | "static" <result_type> IDENT "(" <parameters> ")" <block>   (bare form)
                 | IDENT "(" <arguments> ")" ";"
                 | "return" <expr> ";"  |  "return" ";"  |  "continue" ";"
<arguments>    ::= ε | <arg_list>
<arg_list>     ::= <expr> | <arg_list> "," <expr>
<primary>      ::= ... | IDENT "[" <expr> "]" | IDENT ".length" | IDENT "(" <arguments> ")"
```

A class must contain exactly one `main`; the other members are static methods. The size
in `new int[n]` must be an integer literal (checked by the semantic analyzer). The grammar
has no conflicts.

## char and String (beyond the manual)

```
<type>         ::= ... | "char" | "String"
<primary>      ::= ... | CHAR_LITERAL | STRING_LITERAL
                 | SCANNER_READ "(" ")" "." "charAt" "(" INT_LITERAL ")"     (sc.next().charAt(0))
                 | ("String.valueOf" | "Integer.toString") "(" <expr> ")"
<case>         ::= ... | "case" CHAR_LITERAL ":" <stmt-list>
```

`SCANNER_READ` also covers `sc.next` (one word) and `sc.nextLine` (the rest of the line).
`CHAR_LITERAL` is `'(\\.|[^'\\\n])'`; `STRING_LITERAL` is a double-quoted string on one
line. Both allow the escapes `\n \t \r \0 \\ \" \'`. `name.length()` is a lexical error
(String methods are not supported).

- A char is a small integer: `c + 1` is an `int`, a char may be stored in an `int`, and an `int` goes into a char only as a literal. A `switch` takes an `int` or a `char`.
- `+` with a `String` operand gives a `String` (the other operand is converted to text).
- `==` / `!=` on strings is an error (Java compares strings with `.equals()`, not supported). `String[]` arrays are not supported. `charAt` takes only index 0.
- `String.valueOf(x)` takes any value and gives a `String`; `Integer.toString(n)` takes an `int` or a `char` (its code). Java defines `String.valueOf(x)` as the text `"" + x` shows, so the TAC is `t = "" + x` (after `t = c + 0` for a char given to `Integer.toString`).
