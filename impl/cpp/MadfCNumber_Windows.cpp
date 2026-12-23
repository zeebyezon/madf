// Reading a number on Windows: the C runtime gives _strtod_l and _strtof_l, with a locale from _create_locale.

#include "MadfCNumber.h"

#include <locale.h>
#include <stdlib.h>

namespace madf::cnumber {

namespace {

// Created once and kept until the end of the program.
_locale_t cLocale() {
    static const _locale_t locale = _create_locale(LC_ALL, "C");
    return locale;
}

} // namespace

bool read(const std::string& text, double& out) {
    char* end = nullptr;
    const double value = _strtod_l(text.c_str(), &end, cLocale());
    if (end != text.c_str() + text.size()) return false;
    out = value;
    return true;
}

bool read(const std::string& text, float& out) {
    char* end = nullptr;
    const float value = _strtof_l(text.c_str(), &end, cLocale());
    if (end != text.c_str() + text.size()) return false;
    out = value;
    return true;
}

} // namespace madf::cnumber
