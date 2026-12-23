#include "MadfBlock.h"

#include "MadfCNumber.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <system_error>

namespace madf {

namespace {

bool startsWithDigit(std::string_view text) noexcept { return !text.empty() && text.front() >= '0' && text.front() <= '9'; }

bool startsWithSign(std::string_view text) noexcept { return !text.empty() && (text.front() == '+' || text.front() == '-'); }

// Removes the digits at the start of `text`, and gives their count.
std::size_t skipDigits(std::string_view& text) noexcept {
    std::size_t count = 0;
    while (startsWithDigit(text)) {
        text.remove_prefix(1);
        ++count;
    }
    return count;
}

// A sign, digits with a point, and an exponent, all optional but one digit before or after the point.
// The C functions that read a number also read "inf", "nan", hexadecimal digits and leading spaces: this check refuses them.
bool isDecimalNumber(std::string_view text) noexcept {
    if (startsWithSign(text)) {
        text.remove_prefix(1);
    }
    std::size_t digits = skipDigits(text);
    if (!text.empty() && text.front() == '.') {
        text.remove_prefix(1);
        digits += skipDigits(text);
    }
    if (digits == 0) return false;
    if (!text.empty() && (text.front() == 'e' || text.front() == 'E')) {
        text.remove_prefix(1);
        if (startsWithSign(text)) {
            text.remove_prefix(1);
        }
        if (skipDigits(text) == 0) return false;
    }
    return text.empty();
}

// Reads the text that formatReal() writes, without the locale of the program, and a subnormal number too,
// which std::from_chars of libstdc++ and a stream of libc++ refuse. A finite number only.
template <typename T>
bool parseRealWith(std::string_view text, T& out) {
    if (!isDecimalNumber(text)) return false;
    T value{};
    if (!cnumber::read(std::string(text), value) || !std::isfinite(value)) return false;
    out = value;
    return true;
}

template <typename T>
std::string formatRealWith(T value) {
    std::array<char, 64> buffer;
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    std::string text(buffer.data(), result.ptr);
    if (std::isfinite(value) && text.find_first_of(".en") == std::string::npos) {
        text += ".0";
    }
    return text;
}

// a * b / d rounded to the nearest integer, halves up, for a < d <= 2^63: the result is at most b, so it fits, and no product is formed.
std::uint64_t mulDivRound(std::uint64_t a, std::uint64_t b, std::uint64_t d) noexcept {
    std::uint64_t q = 0;
    std::uint64_t r = 0; // a times the bits of b read so far is q * d + r, with r < d
    for (int bit = 63; bit >= 0; --bit) {
        q <<= 1;
        r <<= 1;
        if (r >= d) {
            r -= d;
            ++q;
        }
        if ((b >> bit) & 1U) {
            r += a;
            if (r >= d) {
                r -= d;
                ++q;
            }
        }
    }
    return r >= d - r ? q + 1 : q;
}

constexpr int MAX_DECIMALS = 18;
constexpr std::uint64_t MAX_INT64 = std::numeric_limits<std::int64_t>::max();

std::uint64_t powerOfTen(int exponent) noexcept {
    std::uint64_t value = 1;
    for (int i = 0; i < exponent; ++i) {
        value *= 10;
    }
    return value;
}

// Reads the digits at the start of `text` as an unsigned number, and removes them from it; false if there is none or if they do not fit.
bool readDigits(std::string_view& text, std::uint64_t& out) noexcept {
    const auto result = std::from_chars(text.data(), text.data() + text.size(), out);
    if (result.ec != std::errc{} || result.ptr == text.data()) return false;
    text.remove_prefix(static_cast<std::size_t>(result.ptr - text.data()));
    return true;
}

} // namespace

bool parseFixed(std::string_view text, std::int64_t unitsPerOne, std::int64_t& out) {
    if (unitsPerOne < 1 || unitsPerOne > MAX_UNITS_PER_ONE) return false;
    const auto unit = static_cast<std::uint64_t>(unitsPerOne);
    const bool negative = !text.empty() && text.front() == '-';
    if (negative) {
        text.remove_prefix(1);
    }
    // The value is whole + numerator / denominator.
    std::uint64_t whole = 0;
    std::uint64_t numerator = 0;
    std::uint64_t denominator = 1;
    if (!startsWithDigit(text) || !readDigits(text, whole)) return false;
    if (!text.empty() && text.front() == '.') {
        text.remove_prefix(1);
        if (!startsWithDigit(text)) return false;
        // The decimals after the 18th are below any unit: they are ignored.
        int count = 0;
        while (startsWithDigit(text)) {
            if (count < MAX_DECIMALS) {
                numerator = numerator * 10 + static_cast<std::uint64_t>(text.front() - '0');
                ++count;
            }
            text.remove_prefix(1);
        }
        denominator = powerOfTen(count);
    } else if (!text.empty()) {
        if (text.front() == ' ') {
            // A whole number, then a fraction.
            while (!text.empty() && text.front() == ' ') {
                text.remove_prefix(1);
            }
            if (!startsWithDigit(text) || !readDigits(text, numerator)) return false;
        } else {
            numerator = whole; // a fraction alone
            whole = 0;
        }
        if (text.empty() || text.front() != '/') return false;
        text.remove_prefix(1);
        if (!startsWithDigit(text) || !readDigits(text, denominator) || denominator == 0 || denominator > MAX_INT64) return false;
    }
    if (!text.empty() || whole > MAX_INT64 || numerator / denominator > MAX_INT64 - whole) return false;
    whole += numerator / denominator; // an improper fraction: 7/3 is 2 1/3
    numerator %= denominator;
    if (whole > MAX_INT64 / unit) return false;
    const std::uint64_t units = whole * unit + mulDivRound(numerator, unit, denominator);
    if (units > MAX_INT64) return false;
    out = negative ? -static_cast<std::int64_t>(units) : static_cast<std::int64_t>(units);
    return true;
}

std::string formatFixed(std::int64_t units, std::int64_t unitsPerOne, std::span<const std::int64_t> denominators) {
    if (unitsPerOne < 1 || unitsPerOne > MAX_UNITS_PER_ONE) throw std::invalid_argument("the units in one of a fixed-point number are out of range");
    const auto unit = static_cast<std::uint64_t>(unitsPerOne);
    // The magnitude, also for the smallest int64_t, whose opposite does not fit in one.
    const std::uint64_t magnitude = units < 0 ? 0 - static_cast<std::uint64_t>(units) : static_cast<std::uint64_t>(units);
    const std::uint64_t whole = magnitude / unit;
    const std::uint64_t rest = magnitude % unit;
    std::string text = units < 0 ? "-" : "";
    if (rest == 0) return text + std::to_string(whole);

    const std::uint64_t divisor = std::gcd(rest, unit);
    const std::uint64_t denominator = unit / divisor;
    if (std::ranges::find(denominators, static_cast<std::int64_t>(denominator)) != denominators.end()) {
        if (whole > 0) {
            text += std::to_string(whole) + ' ';
        }
        return text + std::to_string(rest / divisor) + '/' + std::to_string(denominator);
    }
    // The shortest decimals that read back as the same rest: 18 always do, since 10^18 is at least twice MAX_UNITS_PER_ONE.
    for (int count = 1; count <= MAX_DECIMALS; ++count) {
        const std::uint64_t scale = powerOfTen(count);
        const std::uint64_t decimals = mulDivRound(rest, scale, unit);
        if (decimals == scale || mulDivRound(decimals, unit, scale) != rest) continue;
        std::string digits = std::to_string(decimals);
        digits.insert(0, static_cast<std::size_t>(count) - digits.size(), '0');
        return text + std::to_string(whole) + '.' + digits;
    }
    return text + std::to_string(whole); // not reached
}

bool parseReal(std::string_view text, double& out) { return parseRealWith(text, out); }
bool parseReal(std::string_view text, float& out) { return parseRealWith(text, out); }

std::string formatReal(double value) { return formatRealWith(value); }
std::string formatReal(float value) { return formatRealWith(value); }

Block& Block::setText(std::string_view propertyName, std::string_view value) {
    for (Property& property : properties) {
        if (property.name == propertyName) {
            property.value = value;
            return *this;
        }
    }
    properties.push_back({std::string(propertyName), std::string(value)});
    return *this;
}

Block& Block::setInteger(std::string_view propertyName, std::int64_t value) { return setText(propertyName, std::to_string(value)); }
Block& Block::setReal(std::string_view propertyName, double value) { return setText(propertyName, formatReal(value)); }
Block& Block::setReal(std::string_view propertyName, float value) { return setText(propertyName, formatReal(value)); }

Block& Block::setFixed(std::string_view propertyName, std::int64_t units, std::int64_t unitsPerOne, std::span<const std::int64_t> denominators) {
    return setText(propertyName, formatFixed(units, unitsPerOne, denominators));
}

Block& Block::addBlock(std::string_view blockName) {
    Block& child = blocks.emplace_back();
    child.name = blockName;
    return child;
}

} // namespace madf
