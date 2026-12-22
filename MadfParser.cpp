#include "MadfParser.h"

#include <functional>
#include <utility>
#include <vector>

namespace madf {

namespace {

/** Builds the tree of blocks from the events of a Tokenizer, which guarantees that the braces are balanced. */
class TreeBuilder : public Tokenizer::IListener {
public:
    TreeBuilder() = default;
    TreeBuilder(const TreeBuilder&) = delete;
    TreeBuilder& operator=(const TreeBuilder&) = delete;

    Block takeRoot() { return std::move(m_root); }

    std::optional<std::string> onBlockBegin(std::string_view name) override {
        m_path.emplace_back(m_path.back().get().blocks.emplace_back(std::string(name)));
        return std::nullopt;
    }

    std::optional<std::string> onBlockEnd() override {
        m_path.pop_back();
        return std::nullopt;
    }

    std::optional<std::string> onProperty(std::string_view name, std::string_view value) override {
        m_path.back().get().properties.emplace_back(std::string(name), std::string(value));
        return std::nullopt;
    }

private:
    Block m_root;
    std::vector<std::reference_wrapper<Block>> m_path{m_root};
};

} // namespace

ParseResult Parser::parse(std::string_view text) {
    TreeBuilder builder;
    std::optional<ParseError> error = Tokenizer(builder, text).parse();
    return {builder.takeRoot(), std::move(error)};
}

} // namespace madf
