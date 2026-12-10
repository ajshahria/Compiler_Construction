/*
 * lexer.l - Flex specification of the MiniJava lexical analyzer.
 *
 * Recognises the lab-manual language (int, float, bool, if, else, while,
 * print, true, false) plus the Java spellings of the same ideas (boolean,
 * System.out.println, the class/main wrapper) and the bonus statements
 * (for, do-while, switch/case/default/break, ++, --).
 *
 * Keywords are listed before the identifier rule so Flex's "first rule wins"
 * tie-break makes `while` a keyword. Comments and whitespace are discarded.
 * Every invalid token is reported with its line number and skipped, so the
 * whole file is scanned and every lexical error is reported.
 */

%option noyywrap yylineno never-interactive nounput noinput

%{
#include "imports/imports.h"
#include "parser.tab.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

int lexicalErrors = 0;          // number of lexical errors reported
static int commentStartLine = 0;

/* Every token records the line it starts on. */
#define YY_USER_ACTION  yylloc.first_line = yylloc.last_line = yylineno;

/* Flex generates scanToken(); yylex() at the bottom wraps it to remember the
 * previous token, which the parser uses to place "missing ';'" errors. */
#define YY_DECL int scanToken()
int previousTokenLine = 1;
int previousToken = 0;

static void lexicalError(const char* message, const char* text) {
    std::fprintf(stderr, "line %d: lexical error: %s '%s'\n", yylineno, message, text);
    ++lexicalErrors;
}

/* True once the scan has returned its first token. Imports must come before
 * any code, as in Java. Cleared at end of file, so a second scan (--all scans
 * the file twice) starts fresh. */
static bool codeStarted = false;

/* An 'import [static] name;' line (the lexeme of the import rule). The
 * import is recorded for --headers; no token is returned. */
static void importLine(const char* text) {
    std::string line = text;
    std::string::size_type p = 6;                       // after "import"
    auto skipSpace = [&] { while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p; };
    skipSpace();
    bool isStatic = line.compare(p, 6, "static") == 0 && p + 6 < line.size() &&
                    (line[p + 6] == ' ' || line[p + 6] == '\t');
    if (isStatic) { p += 6; skipSpace(); }
    std::string name;
    while (p < line.size() && line[p] != ';' && line[p] != ' ' && line[p] != '\t') name += line[p++];
    if (codeStarted) {
        lexicalError("import must come before the class (move it to the top of the file)", text);
        return;
    }
    addImport(name, isStatic, yylineno);
}

static char* copyText(const char* text) {
    char* copy = static_cast<char*>(std::malloc(std::strlen(text) + 1));
    if (!copy) {
        std::perror("out of memory");
        std::exit(2);
    }
    std::strcpy(copy, text);
    return copy;
}

/* A number as the TAC writes it: an int or long (123L) in decimal, a
 * floating-point value with a '.' or an exponent. Java's forms are accepted:
 * 0x1F, 017 (octal), 1_000, 100L, 2.5f, 1e3, 3d. */
static int numberToken(const char* raw, bool real) {
    std::string text;
    for (const char* p = raw; *p; ++p)
        if (*p != '_') text += *p;
    if (real) {
        char last = text.back();
        if (std::strchr("fFdD", last) && text.compare(0, 2, "0x") != 0) text.pop_back();
        if (text.find_first_of(".eE") == std::string::npos) text += ".0";
        yylval.str = copyText(text.c_str());
        return FLOAT_LITERAL;
    }
    bool isLong = text.back() == 'l' || text.back() == 'L';
    if (isLong) text.pop_back();
    bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    bool octal = !hex && text.size() > 1 && text[0] == '0';
    char* end = nullptr;
    errno = 0;
    unsigned long long v = std::strtoull(hex ? text.c_str() + 2 : text.c_str(), &end, hex ? 16 : octal ? 8 : 10);
    unsigned long long limit = isLong ? (hex || octal ? ~0ULL : 9223372036854775807ULL)
                                      : (hex || octal ? 0xFFFFFFFFULL : 2147483647ULL);
    if (*end != '\0' || errno == ERANGE || v > limit) {
        lexicalError(*end != '\0' ? "invalid digit in number" : isLong ? "long number too large"
                                   : "integer number too large (add L for a long)", raw);
        v = 0;
    }
    long long value = isLong ? (long long)v : (long long)(int)(unsigned int)v;   // 0xFFFFFFFF is -1
    yylval.str = copyText((std::to_string(value) + (isLong ? "L" : "")).c_str());
    return isLong ? LONG_LITERAL : INT_LITERAL;
}

/* A string or char literal may only use the escapes \n \t \r \0 \\ \" and \'.
 * Returns the number of characters the text between the quotes stands for. */
static int checkEscapes(const char* text, int length, const char* literal) {
    int count = 0;
    for (int i = 0; i < length; ++i, ++count) {
        if (text[i] != '\\') continue;
        ++i;
        if (std::strchr("ntr0\\\"'", text[i]) == nullptr) {
            char bad[3] = {'\\', text[i], '\0'};
            std::string message = std::string("unsupported escape sequence in ") + literal + " literal";
            lexicalError(message.c_str(), bad);
        }
    }
    return count;
}
%}

DIGIT   [0-9]
LETTER  [A-Za-z_]
ID      {LETTER}({LETTER}|{DIGIT})*
DIGITS  {DIGIT}([0-9_]*{DIGIT})?
EXP     [eE][+-]?{DIGITS}
QNAME   {ID}([ \t]*"."[ \t]*{ID})*
WS      [ \t]

%x COMMENT

%%

 /* ----- comments and whitespace (discarded) ----- */
"//"[^\n]*                  { }
"/*"                        { commentStartLine = yylineno; BEGIN(COMMENT); }
<COMMENT>"*/"               { BEGIN(INITIAL); }
<COMMENT>[^*\n]+            { }
<COMMENT>"*"                { }
<COMMENT>\n                 { }
<COMMENT><<EOF>>            {
                              std::fprintf(stderr, "line %d: lexical error: unterminated block comment\n",
                                           commentStartLine);
                              ++lexicalErrors;
                              BEGIN(INITIAL);
                              return 0;
                            }
[ \t\r\n]+                  { }

 /* ----- import lines (Java's #include): recorded for --headers, no token.
  * A well-formed import comes first; anything else after 'import ' is a
  * malformed import. Both stop at the end of the line. ----- */
"import"{WS}+("static"{WS}+)?{QNAME}({WS}*"."{WS}*"*")?{WS}*";"  { importLine(yytext); }
"import"{WS}+[^;\n]*";"?    { lexicalError("malformed import (expected import java.package.Name;)", yytext); }

 /* ----- Java program wrapper ----- */
"class"                     { return CLASS; }
"public"                    { return PUBLIC; }
"private"                   { return PRIVATE; }
"final"                     { return FINAL; }
"static"                    { return STATIC; }
"void"                      { return VOID; }
"main"                      { return MAIN; }
"String"                    { return STRING; }        /* also a type (bonus) */

 /* ----- types ----- */
"int"                       { return INT; }
"long"                      { return LONG; }
"double"                    { return DOUBLE; }
"char"                      { return CHAR; }          /* bonus */
"float"                     { return FLOAT; }
"bool"                      { return BOOLEAN; }   /* manual spelling */
"boolean"                   { return BOOLEAN; }   /* Java spelling   */

 /* ----- statements ----- */
"if"                        { return IF; }
"else"                      { return ELSE; }
"while"                     { return WHILE; }
"for"                       { return FOR; }
"do"                        { return DO; }
"switch"                    { return SWITCH; }
"case"                      { return CASE; }
"default"                   { return DEFAULT; }
"break"                     { return BREAK; }
"continue"                  { return CONTINUE; }    /* bonus */
"return"                    { return RETURN; }      /* methods (bonus) */
"print"                     { return PRINT; }      /* manual: print x;              */
"System.out.println"        { return PRINTLN; }    /* Java:   System.out.println(x); */
"System.out.print"          { return PRINT_OUT; }  /* Java:   System.out.print(x); (no newline) */

 /* ----- input: Scanner sc = new Scanner(System.in);  int n = sc.nextInt(); ----- */
"Scanner"                   { return SCANNER; }
"new"                       { return NEW; }
"System.in"                 { return SYSTEM_IN; }
{ID}"."("nextInt"|"nextFloat"|"nextDouble"|"nextBoolean"|"next"|"nextLine")  {
                              yylval.str = copyText(yytext);   /* e.g. "sc.nextInt" */
                              return SCANNER_READ;
                            }
{ID}".close"                {
                              yylval.str = copyText(yytext);   /* sc.close(): kept as "sc" */
                              yylval.str[yyleng - 6] = '\0';
                              return SCANNER_CLOSE;
                            }
"."{WS}*"charAt"            { return CHARAT; }
"."{WS}*"length"            { return DOT_LENGTH; }   /* m[i].length */
"String"{WS}*"."{WS}*"valueOf"    { yylval.str = copyText("String.valueOf");   return TO_TEXT; }   /* a value as text */
"Integer"{WS}*"."{WS}*"toString"  { yylval.str = copyText("Integer.toString"); return TO_TEXT; }        /* sc.next().charAt(0) reads a char */
{ID}".length"{WS}*"("{WS}*")" {
                              yylval.str = copyText(yytext);   /* s.length(): kept as "s" */
                              *std::strchr(yylval.str, '.') = '\0';
                              return STR_LENGTH;
                            }
{ID}"."{WS}*"charAt"        {
                              yylval.str = copyText(yytext);   /* s.charAt: kept as "s" */
                              *std::strchr(yylval.str, '.') = '\0';
                              return STR_CHARAT;
                            }
"Math"{WS}*"."{WS}*"PI"     { yylval.str = copyText("3.141592653589793"); return FLOAT_LITERAL; }
"Math"{WS}*"."{WS}*("max"|"min"|"abs"|"sqrt") {
                              std::string name = yytext;          /* Math.max ... */
                              yylval.str = copyText(("Math." + name.substr(name.find_last_of(". \t") + 1)).c_str());
                              return BUILTIN;
                            }
"Integer"{WS}*"."{WS}*"parseInt"       { yylval.str = copyText("Integer.parseInt");   return BUILTIN; }
"Double"{WS}*"."{WS}*"parseDouble"     { yylval.str = copyText("Double.parseDouble"); return BUILTIN; }
{ID}".length"               {
                              /* arrays (bonus): a.length is the number of elements */
                              yylval.str = copyText(yytext);
                              yylval.str[yyleng - 7] = '\0';   /* keep only the array name */
                              return LENGTH;
                            }
{ID}"."{ID}                 {
                              /* any other method call: reported, then passed on as a
                               * read so the parser does not add a misleading error */
                              lexicalError("unsupported method (only nextInt, nextFloat, nextDouble, "
                                           "nextBoolean, next, nextLine and close of a Scanner, String.valueOf, "
                                           "Integer.toString, Integer.parseInt, Double.parseDouble, "
                                           "Math.max/min/abs/sqrt, s.length() and s.charAt(i) are supported)", yytext);
                              yylval.str = copyText(yytext);
                              return SCANNER_READ;
                            }

 /* ----- boolean literals ----- */
"true"                      { return TRUE; }
"false"                     { return FALSE; }

 /* ----- multi-character operators ----- */
"=="                        { return EQ; }
"!="                        { return NE; }
"<="                        { return LE; }
">="                        { return GE; }
"&&"                        { return AND; }
"||"                        { return OR; }
"+="                        { return ADD_ASSIGN; }
"-="                        { return SUB_ASSIGN; }
"*="                        { return MUL_ASSIGN; }
"/="                        { return DIV_ASSIGN; }
"%="                        { return MOD_ASSIGN; }
"&="                        { return AND_ASSIGN; }
"|="                        { return OR_ASSIGN; }
"^="                        { return XOR_ASSIGN; }
"<<="                       { return SHL_ASSIGN; }
">>="                       { return SHR_ASSIGN; }
"<<"                        { return SHL; }
">>"                        { return SHR; }
"++"                        { return INC; }
"--"                        { return DEC; }

 /* ----- string and char literals (bonus): the text keeps its quotes and
  * escapes, which is how the TAC writes them ----- */
\"(\\.|[^"\\\n])*\"         {
                              checkEscapes(yytext + 1, yyleng - 2, "string");
                              yylval.str = copyText(yytext);
                              return STRING_LITERAL;
                            }
\"(\\.|[^"\\\n])*           { lexicalError("unterminated string literal", yytext); }
\'(\\.|[^'\\\n])*\'         {
                              if (checkEscapes(yytext + 1, yyleng - 2, "char") != 1) {
                                  lexicalError("a char literal holds exactly one character", yytext);
                                  yylval.str = copyText("' '");
                              } else {
                                  yylval.str = copyText(yytext);
                              }
                              return CHAR_LITERAL;
                            }
\'(\\.|[^'\\\n])*           { lexicalError("unterminated char literal", yytext); }

 /* ----- literals and identifiers ----- */
({DIGITS}"."{DIGITS}?|"."{DIGITS}){EXP}?[fFdD]?   { return numberToken(yytext, true); }
{DIGITS}{EXP}[fFdD]?        { return numberToken(yytext, true); }
{DIGITS}[fFdD]              { return numberToken(yytext, true); }
0[xX][0-9a-fA-F_]+[lL]?     { return numberToken(yytext, false); }
{DIGITS}[lL]?               { return numberToken(yytext, false); }
{DIGIT}+{ID}                {
                              /* Report it, then pass it on as an identifier so
                               * the parser does not add a misleading error. */
                              lexicalError("invalid identifier (cannot start with a digit)", yytext);
                              yylval.str = copyText(yytext);
                              return IDENT;
                            }
{ID}                        { yylval.str = copyText(yytext); return IDENT; }

 /* ----- single-character operators and delimiters ----- */
[-+*/%<>=!(){}\[\];:,&|^~?]  { return yytext[0]; }   /* ',' separates arguments (bonus) */

 /* ----- anything else is an invalid token ----- */
.                           { lexicalError("invalid character", yytext); }

%%

int yylex() {
    static int currentTokenLine = 1;
    static int currentToken = 0;
    previousTokenLine = currentTokenLine;
    previousToken = currentToken;
    currentToken = scanToken();
    currentTokenLine = yylloc.first_line;
    codeStarted = currentToken != 0;   // reset at end of file for a second scan
    return currentToken;
}
