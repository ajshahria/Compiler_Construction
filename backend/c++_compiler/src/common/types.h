// types.h - the three data types of the language, shared by every phase.
#ifndef TYPES_H
#define TYPES_H

#include <string>

// TY_VOID: functions only. TY_CHAR and TY_STRING (std::string) go beyond the manual.
enum Type { TY_INT, TY_FLOAT, TY_BOOL, TY_ERROR, TY_VOID, TY_CHAR, TY_STRING };

inline const char* typeName(Type t) {
    switch (t) {
        case TY_INT:    return "int";
        case TY_FLOAT:  return "float";
        case TY_BOOL:   return "bool";
        case TY_VOID:   return "void";
        case TY_CHAR:   return "char";
        case TY_STRING: return "string";
        default:        return "<error>";
    }
}

// A char is a small integer: it takes part in arithmetic and comparisons.
inline bool isNumeric(Type t) { return t == TY_INT || t == TY_FLOAT || t == TY_CHAR; }
inline bool isInteger(Type t) { return t == TY_INT || t == TY_CHAR; }

#endif
