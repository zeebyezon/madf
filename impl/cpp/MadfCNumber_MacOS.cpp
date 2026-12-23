// Reading a number on macOS: the C library gives strtod_l and strtof_l in <xlocale.h>, with a locale from newlocale.

#include "MadfCNumber.h"

#include <stdlib.h>
#include <xlocale.h>

namespace madf::cnumber {

namespace {

// Created once and kept until the end of the program.
locale_t cLocale() {
    static const locale_t locale = newlocale(LC_ALL_MASK, "C", nullptr);
    return locale;
}

} // namespace

bool read(const std::string& text, double& out) {
    char* end = nullptr;
    const double value = strtod_l(text.c_str(), &end, cLocale());
    if (end != text.c_str() + text.size()) return false;
    out = value;
    return true;
}

bool read(const std::string& text, float& out) {
    char* end = nullptr;
    const float value = strtof_l(text.c_str(), &end, cLocale());
    if (end != text.c_str() + text.size()) return false;
    out = value;
    return true;
}

} // namespace madf::cnumber
