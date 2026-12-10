/*
 * types.h - data types of MiniJava.
 */
#pragma once

#include <string>

/* Error marks an expression whose type could not be determined, so one
 * mistake does not cause a chain of follow-on errors. */
enum class Type { Int, Float, Bool, Char, String, Void, Error, Long };   // Void: methods only; Long: 64-bit

inline std::string typeName(Type t) {
    switch (t) {
    case Type::Int:   return "int";
    case Type::Float: return "float";
    case Type::Bool:  return "boolean";
    case Type::Char:  return "char";
    case Type::String: return "String";
    case Type::Void:  return "void";
    case Type::Error: return "error";
    case Type::Long:  return "long";
    }
    return "unknown";
}
