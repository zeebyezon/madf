#pragma once

#include <algorithm>
#include <string_view>

namespace madf::chars {

inline constexpr std::string_view BOM = "\xEF\xBB\xBF";
inline constexpr std::string_view BLANKS = " \t";
inline constexpr std::string_view LINE_BREAKS = "\r\n";
inline constexpr std::string_view NAME_DELIMITERS = ":;{}";
inline constexpr std::string_view COMPACT_VALUE_DELIMITERS = ";{}";

inline std::string_view trimTrailingBlanks(std::string_view text) noexcept {
    const auto last = text.find_last_not_of(BLANKS);
    return last == std::string_view::npos ? std::string_view{} : text.substr(0, last + 1);
}

inline bool isMultilineEnd(std::string_view line) noexcept { return trimTrailingBlanks(line) == ":"; }

inline std::size_t lineBreakSize(std::string_view text, std::size_t offset) noexcept {
    return text.substr(offset).starts_with("\r\n") ? 2 : 1;
}

// The number of UTF-8 characters: every byte except the continuation bytes (10xxxxxx).
inline int countCharacters(std::string_view text) noexcept {
    return static_cast<int>(std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

} // namespace madf::chars
