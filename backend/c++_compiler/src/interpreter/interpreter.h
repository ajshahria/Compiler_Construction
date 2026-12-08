// interpreter.h - bonus (--run): executes the Three Address Code.
// cin reads whitespace-separated words from standard input; cout and print
// write to the output stream. Every call gets a fresh frame for the
// function's own variables and temporaries, so recursion works.
#ifndef INTERPRETER_H
#define INTERPRETER_H

#include <istream>
#include <ostream>
#include <string>
#include "tac.h"

// Runs the program. Returns "" on success, or a message such as
// "division by zero" when it stops with a runtime error.
std::string runTAC(const TacProgram& p, std::istream& in, std::ostream& out);

#endif
