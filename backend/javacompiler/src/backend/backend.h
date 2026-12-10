/*
 * backend.h - back end of the compiler: works on the Three Address Code
 * (TAC) text written by the front end (codegen).
 *
 *   tac_build      reads the TAC text into a list of instructions
 *   tac_optimize   --opt  constant propagation and folding, unreachable code,
 *                         dead temporaries, jump clean-up
 *   tac_run        --run  executes the TAC (interpreter) and returns its output
 *   tac_assembly   --asm  32-bit x86 assembly (AT&T syntax, MinGW gcc)
 *
 * The TAC instruction forms are the ones the front end writes:
 *     x = y            x = - y         x = ! y         x = y op z
 *     L1:              goto L1         ifFalse x goto L1    if x goto L1
 *     print x          read x   (next word of the input into x)
 * and the bonus forms for arrays and functions:
 *     x = a[i]         a[i] = x        read a[i]
 *     func f:          formal x        return x  /  return     endfunc
 *     param x          x = call f 2    call f 2
 * and for char and strings (constants 'A', '\n' and "text"):
 *     outc x           (printf %c)     outsa a   (printf %s of char array a)
 *     reads a          (one word into char array a, ended by '\0')
 *     readl x          (the rest of the input line into string x)
 *     readc x          (one word into char x, keeping its first character)
 * read x reads one non-space character into a char and one word into a
 * string; x = a + b with a string operand joins the two as text.
 * Bitwise operators and casts:
 *     x = a & b  (also | ^ << >>)     x = ~ a     x = (int) a
 * (cast types: int, float, bool, char, long; (int) s and (float) s read a
 * number from string s). Built-in functions:
 *     x = sqrt a     x = abs a     x = len s     (length of string s)
 *     x = max a b    x = min a b   x = charAt s i (character i of string s)
 *     outfmt a %-5d  (printf with flags, width or %x %o %e: one conversion)
 * TAC_LONG is a 64-bit integer;
 * a long constant is written with an L (5L), as is any integer constant too
 * big for an int. An array parameter passes the array itself:
 *     param a[]        formal b[]     (b then names the caller's array)
 * TAC text carries no types, so tac_build gets the declared type of every
 * variable from the symbol table; the type of each temporary is worked out
 * from the instruction that defines it.
 *
 * Functions: a func ... endfunc block is skipped when execution reaches it.
 * A call saves the callee's own variables, arrays and temporaries (its
 * locals), so recursion works even though every name has one cell; they are
 * restored when the call returns.
 *
 * Written in plain C that also compiles as C++, so the same file is used by
 * the C compiler (backend.c) and the Java compiler (backend.cpp).
 */
#ifndef TAC_BACKEND_H
#define TAC_BACKEND_H

typedef enum { TAC_INT, TAC_FLOAT, TAC_BOOL, TAC_CHAR, TAC_STRING, TAC_LONG } TacType;

/* One declared variable: its TAC name (x, or x@3 for a shadowing one) and type.
 * An array has its number of elements in length; a function has is_function
 * set and its return type in type (a void function: TAC_INT). function names
 * the function whose local the variable is (NULL for a global or a variable
 * of main). */
typedef struct {
    const char *name;
    TacType type;
    int length;
    int is_function;
    const char *function;
} TacVar;

typedef struct TacProgram TacProgram;

/* Set by the Java compiler: print shows a whole float as 5.0, as Java does
 * (the C compiler leaves it 0: print uses %g). */
extern int tac_java_style;

/* Reads TAC text. Returns NULL and writes a message into `error` (if not NULL)
 * when a line cannot be read. */
TacProgram *tac_build(const char *text, const TacVar *vars, int var_count,
                      char *error, int error_size);
void tac_free(TacProgram *program);

void tac_optimize(TacProgram *program);

/* The program as TAC text again (used to print the optimized TAC).
 * The caller frees the result. */
char *tac_text(const TacProgram *program);

/* Runs the program. Returns its output (caller frees). *runtime_error is set
 * to a message (static text) when it stops with an error, or NULL. */
char *tac_run(const TacProgram *program, const char **runtime_error);

/* 32-bit x86 assembly for MinGW gcc (caller frees). `title` names the
 * compiler in the first comment line. Returns NULL with a message in
 * `error` for a program it cannot translate. */
char *tac_assembly(const TacProgram *program, const char *title, char *error, int error_size);

#endif
