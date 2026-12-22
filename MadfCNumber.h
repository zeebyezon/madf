#pragma once

#include <string>

// Reading a number with the functions of the C library that take a locale: one source file per operating system.
namespace madf::cnumber {

// Reads the whole text as a decimal number of the "C" locale, whatever the locale of the program; false, and `out` unchanged, if a character is left.
// A number too large gives an infinity and a number too small gives zero, without an error: the caller checks them.
bool read(const std::string& text, double& out);
bool read(const std::string& text, float& out);

} // namespace madf::cnumber
