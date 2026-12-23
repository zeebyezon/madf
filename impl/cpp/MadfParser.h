#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "MadfBlock.h"
#include "MadfTokenizer.h"

namespace madf {

/**
 * The result of reading a text: the root block, or the first error.
 */
struct ParseResult {
    Block root;
    std::optional<ParseError> error;

    bool ok() const noexcept { return !error; }
};

/**
 * Reads a UTF-8 tree of blocks and properties without quoting or escaping, with a madf::Tokenizer.
 * It accepts CR, LF and CR LF, semicolon separators in compact blocks, and multiline values on their own lines.
 * The tree is written by madf::Serializer, or events can be written directly with madf::Writer.
 */
class Parser {
public:
    Parser() = delete;

    static ParseResult parse(std::string_view text);
};

} // namespace madf
