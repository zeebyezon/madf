#include "MadfTokenizer.h"

#include "MadfChars.h"

#include <algorithm>
#include <utility>

namespace madf {

namespace {

constexpr auto NONE = std::string_view::npos;

std::size_t skipBlanks(std::string_view text, std::size_t position) noexcept { return text.find_first_not_of(chars::BLANKS, position); }

} // namespace

Tokenizer::Tokenizer(IListener& listener, std::string_view text) noexcept
    : m_listener(listener)
    , m_remaining(text.starts_with(chars::BOM) ? text.substr(chars::BOM.size()) : text) {}

std::optional<ParseError> Tokenizer::parse() {
    while (!m_remaining.empty() && !m_error) {
        readLine(takeLine());
    }
    if (!m_error && m_depth != 0) {
        if (m_lastLine.hasLineBreak) {
            fail(Line{{}, m_nextLineNumber, false}, 0, "Expected block end");
        } else {
            fail(m_lastLine, m_lastLine.text.size(), "Expected block end");
        }
    }
    return std::move(m_error);
}

Tokenizer::Line Tokenizer::takeLine() noexcept {
    const auto end = m_remaining.find_first_of(chars::LINE_BREAKS);
    m_lastLine = Line{m_remaining.substr(0, end), m_nextLineNumber, end != NONE};
    if (m_lastLine.hasLineBreak) {
        m_remaining.remove_prefix(end + chars::lineBreakSize(m_remaining, end));
        ++m_nextLineNumber;
    } else {
        m_remaining = {};
    }
    return m_lastLine;
}

void Tokenizer::readLine(const Line& line) {
    const auto start = skipBlanks(line.text, 0);
    if (start == NONE) return;
    switch (line.text[start]) {
    case '#':
        m_listener.onComment(line.text.substr(start + 1));
        break;
    case '}':
        endBlock(line, start);
        break;
    default:
        readElement(line, start);
        break;
    }
}

void Tokenizer::readElement(const Line& line, std::size_t start) {
    const auto delimiter = line.text.find_first_of(chars::NAME_DELIMITERS, start);
    if (delimiter == start) {
        fail(line, start, "Expected property or block name");
        return;
    }
    if (delimiter == NONE || line.text[delimiter] == '}') {
        fail(line, std::min(delimiter, line.text.size()), "Expected property value or block begin");
        return;
    }

    const auto name = chars::trimTrailingBlanks(line.text.substr(start, delimiter - start));
    switch (line.text[delimiter]) {
    case ';':
        sendProperty(line, start, name, {});
        break;
    case ':':
        readValue(line, start, name, skipBlanks(line.text, delimiter + 1));
        break;
    default:
        beginBlock(line, start, name);
        readOpeningLineEnd(line, skipBlanks(line.text, delimiter + 1));
        break;
    }
}

void Tokenizer::readValue(const Line& line, std::size_t start, std::string_view name, std::size_t valueStart) {
    if (valueStart != NONE) {
        sendProperty(line, start, name, chars::trimTrailingBlanks(line.text.substr(valueStart)));
    } else if (line.hasLineBreak) {
        sendProperty(line, start, name, readMultilineValue());
    } else {
        fail(line, line.text.size(), "Expected property value");
    }
}

std::string_view Tokenizer::readMultilineValue() noexcept {
    const auto text = m_remaining;
    std::size_t valueEnd = 0;
    while (!m_remaining.empty()) {
        const auto lineStart = text.size() - m_remaining.size();
        const auto line = takeLine();
        // The line break before the terminator belongs to the delimiter.
        if (chars::isMultilineEnd(line.text)) return text.substr(0, valueEnd);
        valueEnd = lineStart + line.text.size();
    }
    return text;
}

void Tokenizer::readOpeningLineEnd(const Line& line, std::size_t position) {
    if (m_error) return;
    if (position == NONE) {
        if (!line.hasLineBreak) {
            fail(line, line.text.size(), "Expected block end");
        }
        return;
    }
    // The rest of the line is a compact block.
    while (position != NONE && !m_error) {
        if (line.text[position] == '}') {
            endBlock(line, position);
            return;
        }
        position = readCompactProperty(line, position);
    }
    if (!m_error) {
        fail(line, line.text.size(), "Expected block end");
    }
}

std::size_t Tokenizer::readCompactProperty(const Line& line, std::size_t start) {
    const auto delimiter = line.text.find_first_of(chars::NAME_DELIMITERS, start);
    if (delimiter == start || line.text[start] == '#') return fail(line, start, "Expected property name");
    if (delimiter == NONE || line.text[delimiter] == '}') return fail(line, std::min(delimiter, line.text.size()), "Expected property value");
    if (line.text[delimiter] == '{') return fail(line, delimiter, "Compact blocks cannot contain child blocks");

    const auto name = chars::trimTrailingBlanks(line.text.substr(start, delimiter - start));
    if (line.text[delimiter] == ';') {
        sendProperty(line, start, name, {});
        return skipBlanks(line.text, delimiter + 1);
    }

    const auto valueStart = skipBlanks(line.text, delimiter + 1);
    const auto end = line.text.find_first_of(chars::COMPACT_VALUE_DELIMITERS, delimiter + 1);
    if (valueStart == NONE || end == valueStart) return fail(line, std::min(valueStart, line.text.size()), "Expected property value");
    if (end == NONE || line.text[end] == '{') return fail(line, std::min(end, line.text.size()), "Expected block end or property separator");

    sendProperty(line, start, name, chars::trimTrailingBlanks(line.text.substr(valueStart, end - valueStart)));
    return line.text[end] == '}' ? end : skipBlanks(line.text, end + 1);
}

void Tokenizer::beginBlock(const Line& line, std::size_t offset, std::string_view name) {
    ++m_depth;
    check(m_listener.onBlockBegin(name), line, offset);
}

void Tokenizer::endBlock(const Line& line, std::size_t offset) {
    if (m_depth == 0) {
        fail(line, offset, "Unexpected block end");
        return;
    }
    --m_depth;
    check(m_listener.onBlockEnd(), line, offset);
}

void Tokenizer::sendProperty(const Line& line, std::size_t offset, std::string_view name, std::string_view value) {
    check(m_listener.onProperty(name, value), line, offset);
}

void Tokenizer::check(std::optional<std::string> listenerError, const Line& line, std::size_t offset) {
    if (listenerError) {
        fail(line, offset, std::move(*listenerError));
    }
}

std::size_t Tokenizer::fail(const Line& line, std::size_t offset, std::string message) {
    m_error = ParseError{line.number, chars::countCharacters(line.text.substr(0, offset)) + 1, std::move(message)};
    return NONE;
}

} // namespace madf
