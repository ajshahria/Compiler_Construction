// types.h - the three data types of the language, shared by every phase.
#ifndef TYPES_H
#define TYPES_H

#include <string>

// TY_VOID: functions only. TY_CHAR, TY_STRING (std::string) and TY_LONG (long long, 64 bits)
// go beyond the manual. double is a float (both are computed in double precision), and
// short, long and unsigned are ints.
enum Type { TY_INT, TY_FLOAT, TY_BOOL, TY_ERROR, TY_VOID, TY_CHAR, TY_STRING, TY_LONG };

inline const char* typeName(Type t) {
    switch (t) {
        case TY_INT:    return "int";
        case TY_FLOAT:  return "float";
        case TY_BOOL:   return "bool";
        case TY_VOID:   return "void";
        case TY_CHAR:   return "char";
        case TY_STRING: return "string";
        case TY_LONG:   return "long long";
        default:        return "<error>";
    }
}

// A char is a small integer: it takes part in arithmetic and comparisons.
inline bool isNumeric(Type t) { return t == TY_INT || t == TY_FLOAT || t == TY_CHAR || t == TY_LONG; }
inline bool isInteger(Type t) { return t == TY_INT || t == TY_CHAR || t == TY_LONG; }

// The type of integer arithmetic: long long if either side is one, else int (a char computes as an int).
inline Type intResult(Type l, Type r) { return (l == TY_LONG || r == TY_LONG) ? TY_LONG : TY_INT; }

#endif
