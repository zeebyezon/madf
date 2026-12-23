#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace madf {

/**
 * Where and why a text is not a valid tree of blocks.
 * The column counts UTF-8 characters, not bytes.
 */
struct ParseError {
    int line = 0; // from 1
    int column = 0; // from 1
    std::string message;
};

/**
 * Reads a UTF-8 Madf text and sends its elements to a listener in the order of the text, without building a tree (like a SAX parser).
 * It checks the whole grammar of the README, including the balance of the braces, so a listener can trust the order of the events.
 * The views given to the listener point into the text and are valid as long as the text.
 */
class Tokenizer {
public:
    /**
     * Receives the elements of a text from a Tokenizer.
     * A method that returns a message stops the reading: the message becomes the error, at the position of the element.
     */
    class IListener {
    public:
        virtual ~IListener() = default;
        virtual std::optional<std::string> onBlockBegin(std::string_view name) = 0;
        virtual std::optional<std::string> onBlockEnd() = 0;
        virtual std::optional<std::string> onProperty(std::string_view name, std::string_view value) = 0;
        virtual void onComment(std::string_view /*text*/) {}
    };

    Tokenizer(IListener& listener, std::string_view text) noexcept;

    // Reads the whole text once, and returns the first error.
    std::optional<ParseError> parse();

private:
    /** A physical line without its line break. */
    struct Line {
        std::string_view text;
        int number = 0;
        bool hasLineBreak = false;
    };

    Line takeLine() noexcept;
    void readLine(const Line& line);
    void readElement(const Line& line, std::size_t start);
    void readValue(const Line& line, std::size_t start, std::string_view name, std::size_t valueStart);
    std::string_view readMultilineValue() noexcept;
    void readOpeningLineEnd(const Line& line, std::size_t position);
    std::size_t readCompactProperty(const Line& line, std::size_t start);
    void beginBlock(const Line& line, std::size_t offset, std::string_view name);
    void endBlock(const Line& line, std::size_t offset);
    void sendProperty(const Line& line, std::size_t offset, std::string_view name, std::string_view value);
    void check(std::optional<std::string> listenerError, const Line& line, std::size_t offset);
    std::size_t fail(const Line& line, std::size_t offset, std::string message);

    IListener& m_listener;
    std::string_view m_remaining;
    int m_nextLineNumber = 1;
    Line m_lastLine;
    int m_depth = 0;
    std::optional<ParseError> m_error;
};

} // namespace madf
