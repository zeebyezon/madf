#pragma once

#include <charconv>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace madf {

// Reads a whole text as a real number, in the same way on every platform and whatever the locale; returns false if the text is not a number.
bool parseReal(std::string_view text, double& out);
bool parseReal(std::string_view text, float& out);

// The shortest text that reads back as the same value, with a decimal point when the value is a whole number: 0.0, 120.0, -6.1.
std::string formatReal(double value);
std::string formatReal(float value);

// The greatest number of units in one that a fixed-point number can have: its decimals always fit in 18 digits.
inline constexpr std::int64_t MAX_UNITS_PER_ONE = 100'000'000'000'000'000;

// Reads a whole text as a fixed-point number: a number of units, `unitsPerOne` units making 1, rounded to the nearest unit (halves away from 0).
// The text is a whole number ("-4"), a decimal ("0.375"), a fraction ("7/3"), or a whole number and a fraction separated by spaces ("2 1/3").
// The sign applies to the whole value: "-2 1/3" is -7/3. Returns false if the text is not such a number, or if its value does not fit in an int64_t.
// `unitsPerOne` is from 1 to MAX_UNITS_PER_ONE.
bool parseFixed(std::string_view text, std::int64_t unitsPerOne, std::int64_t& out);

// The text of a fixed-point number. A whole number has no decimal point ("4"). Otherwise, the value is a whole number and a fraction ("2 1/3", or "1/3"
// under 1) when the denominator of its fraction, reduced, is one of `denominators`; else it is the shortest decimal that reads back as the same number
// of units ("0.375", "5.714286"). `unitsPerOne` is from 1 to MAX_UNITS_PER_ONE.
std::string formatFixed(std::int64_t units, std::int64_t unitsPerOne, std::span<const std::int64_t> denominators = {});

/**
 * A property of a block: a name and its value as text.
 * The type of the value (number, switch or text) is known by the code that reads it.
 */
struct Property {
    std::string name;
    std::string value;
};

/**
 * A block: a name, its properties and its child blocks, in the order of the file.
 * The root of a file is a block without a name.
 */
struct Block {
    std::string name;
    std::vector<Property> properties;
    std::vector<Block> blocks;

    // The value of the first property with this name.
    std::optional<std::string_view> text(std::string_view propertyName) const noexcept {
        for (const Property& property : properties) {
            if (property.name == propertyName) {
                return property.value;
            }
        }
        return std::nullopt;
    }

    // The value of a property read as a number of type T (an integer type, float or double); nothing if the property is missing or is not a number.
    template <typename T>
    std::optional<T> number(std::string_view propertyName) const noexcept {
        const std::optional<std::string_view> value = text(propertyName);
        if (!value) return std::nullopt;
        T out{};
        if constexpr (std::is_integral_v<T>) {
            const char* const end = value->data() + value->size();
            const auto result = std::from_chars(value->data(), end, out);
            if (result.ec != std::errc{} || result.ptr != end) return std::nullopt;
        } else {
            if (!parseReal(*value, out)) return std::nullopt;
        }
        return out;
    }

    // The value of a property read as a fixed-point number (see parseFixed); nothing if the property is missing or is not such a number.
    std::optional<std::int64_t> fixed(std::string_view propertyName, std::int64_t unitsPerOne) const noexcept {
        const std::optional<std::string_view> value = text(propertyName);
        std::int64_t out = 0;
        if (!value || !parseFixed(*value, unitsPerOne, out)) return std::nullopt;
        return out;
    }

    // The first child block with this name.
    std::optional<std::reference_wrapper<const Block>> block(std::string_view blockName) const noexcept {
        for (const Block& child : blocks) {
            if (child.name == blockName) {
                return child;
            }
        }
        return std::nullopt;
    }

    // Every child block with this name, in order.
    std::vector<std::reference_wrapper<const Block>> blocksNamed(std::string_view blockName) const {
        std::vector<std::reference_wrapper<const Block>> found;
        for (const Block& child : blocks) {
            if (child.name == blockName) {
                found.emplace_back(child);
            }
        }
        return found;
    }

    // Sets a property: replaces the value of the first property with this name, or adds the property at the end.
    Block& setText(std::string_view propertyName, std::string_view value);
    Block& setInteger(std::string_view propertyName, std::int64_t value);
    Block& setReal(std::string_view propertyName, double value);
    Block& setReal(std::string_view propertyName, float value);
    // Sets a fixed-point number, written by formatFixed.
    Block& setFixed(std::string_view propertyName, std::int64_t units, std::int64_t unitsPerOne, std::span<const std::int64_t> denominators = {});

    // Adds a child block at the end and returns it. The reference stays valid until the next block is added to this one.
    Block& addBlock(std::string_view blockName);
};

} // namespace madf
