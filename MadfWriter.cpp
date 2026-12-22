#include "MadfWriter.h"

#include <algorithm>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <utility>

#include "MadfChars.h"

namespace madf {

namespace {

constexpr std::string_view INDENT = "  ";

bool needsMultiline(std::string_view value) noexcept {
    return !value.empty() && (chars::BLANKS.find(value.front()) != std::string_view::npos ||
                             chars::BLANKS.find(value.back()) != std::string_view::npos ||
                             value.find_first_of(chars::LINE_BREAKS) != std::string_view::npos);
}

std::string indentation(std::size_t depth) {
    std::string text;
    for (std::size_t i = 0; i < depth; ++i) {
        text += INDENT;
    }
    return text;
}

void appendProperty(std::string& out, std::string_view name, std::string_view value) {
    out += name;
    if (value.empty()) {
        out += ';';
    } else if (needsMultiline(value)) {
        out += ":\n";
        out += value;
        out += value.back() == '\r' ? "\r:" : "\n:";
    } else {
        out += ": ";
        out += value;
    }
}

std::size_t characterCount(std::string_view text) noexcept {
    return static_cast<std::size_t>(chars::countCharacters(text));
}

} // namespace

Writer::Writer(std::ostream& output, std::size_t maxLineLength) noexcept : m_output(output), m_maxLineLength(maxLineLength) {}

void Writer::beginBlock(std::string_view name) {
    ensureWritable();
    if (!isName(name)) throw std::invalid_argument("not a valid block name: " + std::string(name));
    if (!m_frames.empty()) expand(m_frames.back());

    Frame frame;
    frame.name = name;
    frame.indent = indentation(m_frames.size());
    frame.compactLine = frame.indent + frame.name + " {";
    frame.compactLineLength = characterCount(frame.compactLine);
    m_frames.push_back(std::move(frame));
}

void Writer::writeProperty(std::string_view name, std::string_view value) {
    ensureWritable();
    if (!isName(name)) throw std::invalid_argument("not a valid property name: " + std::string(name));
    if (!isWritableValue(value)) throw std::invalid_argument("cannot write the value of " + std::string(name));

    if (m_frames.empty()) {
        writeExpandedProperty({}, name, value);
        return;
    }

    Frame& frame = m_frames.back();
    if (frame.expanded) {
        writeExpandedProperty(frame.indent + "  ", name, value);
        return;
    }
    if (needsMultiline(value) || value.find_first_of(chars::COMPACT_VALUE_DELIMITERS) != std::string_view::npos) {
        expand(frame);
        writeExpandedProperty(frame.indent + "  ", name, value);
        return;
    }

    const std::size_t propertyLength = characterCount(name) + (value.empty() ? 1 : 2 + characterCount(value));
    const std::size_t lineLength = frame.compactLineLength + (frame.needsSeparator ? 1 : 0) + 1 + propertyLength;
    if (lineLength > m_maxLineLength || m_maxLineLength - lineLength < 2) {
        expand(frame);
        writeExpandedProperty(frame.indent + "  ", name, value);
        return;
    }

    if (frame.needsSeparator) {
        frame.compactLine += ';';
    }
    frame.compactLine += ' ';
    appendProperty(frame.compactLine, name, value);
    frame.compactLineLength = lineLength;
    frame.compactProperties.push_back({std::string(name), std::string(value)});
    frame.needsSeparator = !value.empty();
}

void Writer::endBlock() {
    ensureWritable();
    if (m_frames.empty()) throw std::logic_error("no Madf block to end");

    Frame& frame = m_frames.back();
    if (!frame.expanded && frame.compactLineLength <= m_maxLineLength && m_maxLineLength - frame.compactLineLength >= 2) {
        frame.compactLine += " }\n";
        emit(frame.compactLine);
    } else {
        expand(frame);
        emit(frame.indent + "}\n");
    }
    m_frames.pop_back();
}

void Writer::finish() {
    ensureWritable();
    if (!m_frames.empty()) throw std::logic_error("Madf block is not closed");
    m_finished = true;
}

bool Writer::isName(std::string_view text) noexcept {
    return !text.empty() && text.front() != '#' && text.find_first_of(chars::BLANKS) != 0 &&
           chars::trimTrailingBlanks(text).size() == text.size() &&
           text.find_first_of(chars::NAME_DELIMITERS) == std::string_view::npos &&
           text.find_first_of(chars::LINE_BREAKS) == std::string_view::npos;
}

bool Writer::isWritableValue(std::string_view text) noexcept {
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if ((byte < 0x20 && c != '\t' && c != '\r' && c != '\n') || byte == 0x7F) return false;
    }
    if (needsMultiline(text)) {
        while (!text.empty()) {
            const auto end = text.find_first_of(chars::LINE_BREAKS);
            if (chars::isMultilineEnd(text.substr(0, end))) return false;
            if (end == std::string_view::npos) break;
            text.remove_prefix(end + chars::lineBreakSize(text, end));
        }
    }
    return true;
}

void Writer::ensureWritable() const {
    if (m_finished) throw std::logic_error("Madf writer is finished");
}

void Writer::expand(Frame& frame) {
    if (frame.expanded) return;

    frame.expanded = true;
    emit(frame.indent + frame.name + " {\n");
    for (const PendingProperty& property : frame.compactProperties) {
        writeExpandedProperty(frame.indent + "  ", property.name, property.value);
    }
    frame.compactProperties.clear();
    frame.compactLine.clear();
}

void Writer::writeExpandedProperty(std::string_view indent, std::string_view name, std::string_view value) {
    std::string line(indent);
    appendProperty(line, name, value);
    line += '\n';
    emit(line);
}

void Writer::emit(std::string_view text) {
    if (text.empty()) return;
    if (!m_started) {
        if (text.starts_with(chars::BOM)) {
            m_output.put(' ');
            if (!m_output) throw std::ios_base::failure("failed to write Madf text");
        }
        m_started = true;
    }

    while (!text.empty()) {
        const std::size_t size = std::min(text.size(), static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()));
        m_output.write(text.data(), static_cast<std::streamsize>(size));
        if (!m_output) throw std::ios_base::failure("failed to write Madf text");
        text.remove_prefix(size);
    }
}

} // namespace madf
