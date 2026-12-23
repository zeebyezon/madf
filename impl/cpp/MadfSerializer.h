#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "MadfBlock.h"
#include "MadfWriter.h"

namespace madf {

/**
 * Writes a tree of blocks as text, in UTF-8. Parser reads it back.
 * A block with no children is written on one line when it fits and all its values allow compact form.
 * Otherwise, each property starts on its own line. Values are written without quoting or escaping.
 */
class Serializer {
public:
    static constexpr std::size_t DEFAULT_MAX_LINE_LENGTH = Writer::DEFAULT_MAX_LINE_LENGTH;

    // maxLineLength counts UTF-8 characters. It limits compact blocks, not individual names or values.
    explicit Serializer(std::size_t maxLineLength = DEFAULT_MAX_LINE_LENGTH) noexcept : m_maxLineLength(maxLineLength) {}

    // Writes the properties and blocks of the root, which has no braces.
    // Throws std::invalid_argument if a name or value cannot be written without changing it.
    std::string write(const Block& root) const;

    // Whether a text is a valid name of a block or of a property.
    static bool isName(std::string_view text) noexcept;

    // Whether a value contains neither forbidden control characters nor a line that would end its multiline form.
    static bool isWritableValue(std::string_view text) noexcept;

private:
    void writeElements(Writer& writer, const Block& block) const;

    std::size_t m_maxLineLength;
};

} // namespace madf
