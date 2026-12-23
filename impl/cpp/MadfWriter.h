#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>
#include <string_view>
#include <vector>

namespace madf {

/**
 * Writes Madf elements to a stream without building a tree of blocks.
 * Blocks are kept in compact form when possible; only the current compact block is buffered.
 */
class Writer {
public:
    static constexpr std::size_t DEFAULT_MAX_LINE_LENGTH = 100;

    // maxLineLength counts UTF-8 characters. It limits compact blocks, not individual names or values.
    explicit Writer(std::ostream& output, std::size_t maxLineLength = DEFAULT_MAX_LINE_LENGTH) noexcept;

    // Begins a named block.
    void beginBlock(std::string_view name);

    // Writes a property to the root or current block.
    void writeProperty(std::string_view name, std::string_view value);

    // Ends the current block.
    void endBlock();

    // Checks that all blocks are closed and prevents further writes.
    void finish();

    // Whether a text is a valid name of a block or of a property.
    static bool isName(std::string_view text) noexcept;

    // Whether a value contains neither forbidden control characters nor a line that would end its multiline form.
    static bool isWritableValue(std::string_view text) noexcept;

private:
    struct PendingProperty {
        std::string name;
        std::string value;
    };

    struct Frame {
        std::string name;
        std::string indent;
        std::string compactLine;
        std::vector<PendingProperty> compactProperties;
        std::size_t compactLineLength = 0;
        bool needsSeparator = false;
        bool expanded = false;
    };

    void ensureWritable() const;
    void expand(Frame& frame);
    void writeExpandedProperty(std::string_view indent, std::string_view name, std::string_view value);
    void emit(std::string_view text);

    std::ostream& m_output;
    std::size_t m_maxLineLength;
    std::vector<Frame> m_frames;
    bool m_started = false;
    bool m_finished = false;
};

} // namespace madf
