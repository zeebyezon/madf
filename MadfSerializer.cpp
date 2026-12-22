#include "MadfSerializer.h"

#include <sstream>

namespace madf {

std::string Serializer::write(const Block& root) const {
    std::ostringstream output;
    Writer writer(output, m_maxLineLength);
    writeElements(writer, root);
    writer.finish();
    return output.str();
}

void Serializer::writeElements(Writer& writer, const Block& block) const {
    for (const Property& property : block.properties) {
        writer.writeProperty(property.name, property.value);
    }
    for (const Block& child : block.blocks) {
        writer.beginBlock(child.name);
        writeElements(writer, child);
        writer.endBlock();
    }
}

bool Serializer::isName(std::string_view text) noexcept {
    return Writer::isName(text);
}

bool Serializer::isWritableValue(std::string_view text) noexcept {
    return Writer::isWritableValue(text);
}

} // namespace madf
