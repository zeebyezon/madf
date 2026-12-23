#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <clocale>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <iostream>

#include "MadfBlock.h"
#include "MadfParser.h"
#include "MadfSerializer.h"
#include "MadfTokenizer.h"
#include "MadfWriter.h"

using namespace madf;

namespace {

const std::string EXAMPLE =
    "Format { version: 1; nextId: 27 }\n"
    "Clock {\n"
    "  Section { position: 0.0; tempo: 120.0; beatsPerBar: 4 }\n"
    "}\n"
    "FolderTrack {\n"
    "  id: 2\n"
    "  name: The drums\n"
    "  AudioMix { solo: off; mute: off; volume: 0.0; pan: 0.0 }\n"
    "  AudioFxChain { }\n"
    "  InstrumentTrack {\n"
    "    id: 3\n"
    "    name: Sitala\n"
    "    Plugin { id: 24; spec: C:/Program Files/Sitala.vst3; active: enabled }\n"
    "  }\n"
    "}\n";

Block parsed(const std::string& text) {
    const ParseResult result = Parser::parse(text);
    if (result.error.has_value()) {
        CHECK("" == std::to_string(result.error->line) + ":" + std::to_string(result.error->column) + " " + result.error->message);
    }
    REQUIRE(result.ok());
    return result.root;
}

} // namespace

TEST_CASE("madf::Parser reads blocks, properties and their order", "[madf]") {
    const Block root = parsed(EXAMPLE);
    REQUIRE(root.blocks.size() == 3);
    CHECK(root.blocks[0].name == "Format");
    CHECK(root.blocks[0].number<int>("version") == 1);
    CHECK(root.blocks[0].number<std::int64_t>("nextId") == 27);

    const Block& section = root.block("Clock")->get().blocks.at(0);
    CHECK(section.number<double>("tempo") == 120.0);
    CHECK(section.number<int>("beatsPerBar") == 4);

    const Block& folder = root.block("FolderTrack")->get();
    CHECK(folder.text("name") == "The drums");
    CHECK(folder.block("AudioFxChain")->get().blocks.empty());
    const Block& plugin = folder.block("InstrumentTrack")->get().block("Plugin")->get();
    CHECK(plugin.text("spec") == "C:/Program Files/Sitala.vst3");
    CHECK(plugin.text("active") == "enabled");
}

TEST_CASE("madf::Parser reads every end of line", "[madf]") {
    for (const std::string eol : {"\n", "\r", "\r\n"}) {
        const Block root = parsed("A {" + eol + "  x: 1" + eol + "  y: two" + eol + "}" + eol + "B { z: 3 }" + eol);
        REQUIRE(root.blocks.size() == 2);
        CHECK(root.blocks[0].number<int>("x") == 1);
        CHECK(root.blocks[0].text("y") == "two");
        CHECK(root.blocks[1].number<int>("z") == 3);
    }
}

TEST_CASE("madf::Parser ignores empty lines, blanks and a byte order mark", "[madf]") {
    const Block root = parsed("\xEF\xBB\xBF\n\n   MadfBlock   {\n\n\t a : 1\n\tb:  two words  \n}\n\n");
    REQUIRE(root.blocks.size() == 1);
    CHECK(root.blocks[0].number<int>("a") == 1);
    CHECK(root.blocks[0].text("b") == "two words");
}

TEST_CASE("madf::Parser quoted values keep quotes, commas, braces, colons and non-ASCII characters", "[madf]") {
    const Block root = parsed("B {\n a: x, y }: { z\n b: \"caf\xC3\xA9\"\n}");
    REQUIRE(root.blocks.size() == 1);
    CHECK(root.blocks[0].text("a") == "x, y }: { z");
    CHECK(root.blocks[0].text("b") == "\"caf\xC3\xA9\"");
}

TEST_CASE("madf::Parser reads a property with no value and a property in the root", "[madf]") {
    const Block root = parsed("top: 5\nblank;\nB {\n  empty;\n  after: 1\n}\nC { empty; after: 2; last; }");
    CHECK(root.number<int>("top") == 5);
    CHECK(root.text("blank") == "");
    CHECK(root.blocks[0].text("empty") == "");
    CHECK(root.blocks[0].number<int>("after") == 1);
    CHECK(root.blocks[1].text("empty") == "");
    CHECK(root.blocks[1].number<int>("after") == 2);
    CHECK(root.blocks[1].text("last") == "");
}

TEST_CASE("madf::Parser only separates values with semicolons on the opening line of a block", "[madf]") {
    const Block root = parsed(
        "  # Ignore this line\n"
        "entry: first; # literal\n"
        "entry: second,\n"
        "1 a #name { a: x, y; b: # keep; } ignored after the closing brace");
    REQUIRE(root.properties.size() == 2);
    CHECK(root.properties[0].value == "first; # literal");
    CHECK(root.properties[1].value == "second,");
    REQUIRE(root.blocks.size() == 1);
    CHECK(root.blocks[0].name == "1 a #name");
    CHECK(root.blocks[0].text("a") == "x, y");
    CHECK(root.blocks[0].text("b") == "# keep");
}

TEST_CASE("madf::Parser preserves multiline text and skips its delimiter line", "[madf]") {
    const Block root = parsed(
        "B {\n"
        "  note: \r\n"
        "\tfirst  \r\n"
        "# text\r"
        " : \n"
        "{anything};\n"
        "\n"
        ":  \t\r\n"
        "  next: yes\n"
        "}\n"
        "last:\n"
        "  no terminator  \r\n");
    REQUIRE(root.blocks.size() == 1);
    CHECK(root.blocks[0].text("note") == "\tfirst  \r\n# text\r : \n{anything};\n");
    CHECK(root.blocks[0].text("next") == "yes");
    CHECK(root.text("last") == "  no terminator  \r\n");
    CHECK(parsed("p:\nhello\r\n: ").text("p") == "hello");
}

TEST_CASE("madf::Parser reports the line of a syntax error", "[madf]") {
    struct Case {
        std::string text;
        int line;
    };
    const Case cases[] = {
        {"A {\n  x: 1\n", 3},                  // a block is not closed
        {"A { x: 1 }\n}\n", 2},                // a closing brace alone
        {"A { x: open\n}\n", 1},               // a compact block cannot span lines
        {"A { x: }\n", 1},                     // missing compact value
        {"A { x: ; y: 1 }\n", 1},              // missing compact value before a separator
        {"A { x: 1; : 2 }\n", 1},              // missing compact name
        {"A { x: 1; B { } }\n", 1},            // compact blocks cannot contain blocks
        {"A { x: 1; y: a{b }\n", 1},           // opening brace in a compact value
        {"A\n{ }\n", 1},                       // the brace is not on the line of the name
        {"A {\n  note:\n  text\n  :\n}\n", 6}, // an indented colon does not end multiline text
        {"p:", 1},                            // missing value at EOF
        {"\n\nA { x 1 }\n", 3},                // no colon
    };
    for (const Case& c : cases) {
        INFO(c.text);
        const ParseResult result = Parser::parse(c.text);
        REQUIRE_FALSE(result.ok());
        CHECK(result.error->line == c.line);
        CHECK_FALSE(result.error->message.empty());
    }
}

namespace {

/** Writes the events of a Tokenizer as text, and can refuse one of them. */
class EventRecorder : public Tokenizer::IListener {
public:
    std::vector<std::string> events;
    std::string refusedEvent;

    std::optional<std::string> onBlockBegin(std::string_view name) override { return record("begin " + std::string(name)); }
    std::optional<std::string> onBlockEnd() override { return record("end"); }
    std::optional<std::string> onProperty(std::string_view name, std::string_view value) override {
        return record(std::string(name) + "=" + std::string(value));
    }
    void onComment(std::string_view text) override { events.push_back("#" + std::string(text)); }

private:
    std::optional<std::string> record(std::string event) {
        if (event == refusedEvent) return "Refused " + event;
        events.push_back(std::move(event));
        return std::nullopt;
    }
};

} // namespace

TEST_CASE("madf::Tokenizer sends the elements of a text in order, comments included", "[madf]") {
    EventRecorder recorder;
    const std::string text = "# head\nA {\n  x: 1\n  # inner\n  B { y; z: 2; }\n  note:\nfirst\n:\n}\nempty;\n";
    CHECK_FALSE(Tokenizer(recorder, text).parse().has_value());
    CHECK(recorder.events == std::vector<std::string>{"# head", "begin A", "x=1", "# inner", "begin B", "y=", "z=2", "end", "note=first", "end", "empty="});
}

TEST_CASE("madf::Tokenizer stops at the first element that the listener refuses", "[madf]") {
    EventRecorder recorder;
    recorder.refusedEvent = "y=2";
    const std::optional<ParseError> error = Tokenizer(recorder, "A {\n  x: 1\n  y: 2\n  z: 3\n}\n").parse();
    REQUIRE(error.has_value());
    CHECK(error->line == 3);
    CHECK(error->column == 3);
    CHECK(error->message == "Refused y=2");
    CHECK(recorder.events == std::vector<std::string>{"begin A", "x=1"});
}

TEST_CASE("madf::Tokenizer never sends an unbalanced block end", "[madf]") {
    EventRecorder recorder;
    const std::optional<ParseError> error = Tokenizer(recorder, "A { }\n}").parse();
    REQUIRE(error.has_value());
    CHECK(error->line == 2);
    CHECK(error->column == 1);
    CHECK(recorder.events == std::vector<std::string>{"begin A", "end"});
}

TEST_CASE("madf::Parser reads UTF-8 names and values in every form", "[madf]") {
    const Block root = parsed(
        "Caf\xC3\xA9 {\n"
        "  \xE5\x90\x8D\xE5\x89\x8D: \xE5\x80\xA4 \xF0\x9F\x8E\xB5\n"
        "  Cl\xC3\xA9 { \xC3\xA9t\xC3\xA9: \xC3\xA0 l'ombre; \xC3\xA7" "a; }\n"
        "  note:\n"
        "\xC3\x89l\xC3\xA8ve\n"
        ":\n"
        "}\n");
    REQUIRE(root.blocks.size() == 1);
    const Block& cafe = root.blocks[0];
    CHECK(cafe.name == "Caf\xC3\xA9");
    CHECK(cafe.text("\xE5\x90\x8D\xE5\x89\x8D") == "\xE5\x80\xA4 \xF0\x9F\x8E\xB5");
    CHECK(cafe.text("note") == "\xC3\x89l\xC3\xA8ve");
    const Block& key = cafe.block("Cl\xC3\xA9")->get();
    CHECK(key.text("\xC3\xA9t\xC3\xA9") == "\xC3\xA0 l'ombre");
    CHECK(key.text("\xC3\xA7" "a") == "");
}

TEST_CASE("madf::Parser counts the column of an error in UTF-8 characters, not in bytes", "[madf]") {
    const ParseResult result = Parser::parse("Caf\xC3\xA9 { \xE5\x90\x8D: }\n");
    REQUIRE_FALSE(result.ok());
    CHECK(result.error->line == 1);
    CHECK(result.error->column == 11);
}

TEST_CASE("madf::Serializer writes UTF-8 names and values that read back the same", "[madf]") {
    Block root;
    root.addBlock("Caf\xC3\xA9").setText("\xE5\x90\x8D\xE5\x89\x8D", "\xE5\x80\xA4 \xF0\x9F\x8E\xB5").setText("note", " \xC3\x89l\xC3\xA8ve\n");
    const std::string text = Serializer().write(root);
    CHECK(text == "Caf\xC3\xA9 {\n  \xE5\x90\x8D\xE5\x89\x8D: \xE5\x80\xA4 \xF0\x9F\x8E\xB5\n  note:\n \xC3\x89l\xC3\xA8ve\n\n:\n}\n");
    const Block reread = parsed(text);
    REQUIRE(reread.blocks.size() == 1);
    CHECK(reread.blocks[0].text("\xE5\x90\x8D\xE5\x89\x8D") == "\xE5\x80\xA4 \xF0\x9F\x8E\xB5");
    CHECK(reread.blocks[0].text("note") == " \xC3\x89l\xC3\xA8ve\n");
}

TEST_CASE("madf::Block reads numbers and rejects what is not a number", "[madf]") {
    const Block root = parsed("N { a: -12; b: 3.5; c: 1e-3; d: abc; e: 12x; f; }");
    const Block& n = root.blocks[0];
    CHECK(n.number<int>("a") == -12);
    CHECK(n.number<double>("b") == 3.5);
    CHECK(n.number<double>("c") == 0.001);
    CHECK(n.number<int>("b") == std::nullopt);
    CHECK(n.number<double>("d") == std::nullopt);
    CHECK(n.number<int>("e") == std::nullopt);
    CHECK(n.number<float>("f") == std::nullopt);
    CHECK(n.number<int>("missing") == std::nullopt);
    CHECK(n.text("missing") == std::nullopt);
}

TEST_CASE("a real number is finite, with a sign, a point and an exponent that are optional, and a leading '+' before its digits", "[madf]") {
    double out = 0.0;
    for (const auto& [text, value] : std::vector<std::pair<std::string_view, double>>{
             {"1", 1.0}, {"-2.5", -2.5}, {"+3.5", 3.5}, {"+.5", 0.5}, {".25", 0.25}, {"4.", 4.0}, {"1e-3", 0.001}, {"2.5E+2", 250.0}, {"-0.0", -0.0}}) {
        CAPTURE(text);
        CHECK(parseReal(text, out));
        CHECK(out == value);
    }
    for (const std::string_view text : {"", "+", "-", "+-1", "++1", " 1", "1 ", "1,5", "abc", "inf", "-inf", "infinity", "nan", "NaN", "1e999", "0x10", "1e"}) {
        CAPTURE(text);
        float single = 7.0f;
        CHECK_FALSE(parseReal(text, out));
        CHECK_FALSE(parseReal(text, single));
        CHECK(single == 7.0f);
    }
}

TEST_CASE("madf::Block finds blocks by name", "[madf]") {
    const Block root = parsed("Clip { id: 1 }\nOther { }\nClip { id: 2 }\n");
    const auto clips = root.blocksNamed("Clip");
    REQUIRE(clips.size() == 2);
    CHECK(clips[1].get().number<int>("id") == 2);
    CHECK(root.block("Clip")->get().number<int>("id") == 1);
    CHECK_FALSE(root.block("Absent").has_value());
}

TEST_CASE("madf::Serializer writes the tree using the proper style conventions", "[madf]") {
    CHECK(Serializer().write(parsed(EXAMPLE)) == EXAMPLE);
}

TEST_CASE("madf::Writer writes ordered events to a stream without a block tree", "[madf]") {
    std::ostringstream output;
    Writer writer(output);
    writer.writeProperty("root", "value");
    writer.beginBlock("Parent");
    writer.writeProperty("first", "1");
    writer.beginBlock("Child");
    writer.writeProperty("name", "Piano");
    writer.endBlock();
    writer.writeProperty("last", "yes");
    writer.endBlock();
    writer.finish();

    CHECK(output.str() == "root: value\nParent {\n  first: 1\n  Child { name: Piano }\n  last: yes\n}\n");
    CHECK(parsed(output.str()).blocks[0].block("Child")->get().text("name") == "Piano");
}

TEST_CASE("madf::Writer requires balanced blocks and a writable stream", "[madf]") {
    std::ostringstream output;
    Writer writer(output);
    CHECK_THROWS_AS(writer.endBlock(), std::logic_error);
    writer.beginBlock("Block");
    CHECK_THROWS_AS(writer.finish(), std::logic_error);
    writer.endBlock();
    writer.finish();
    CHECK_THROWS_AS(writer.writeProperty("name", "value"), std::logic_error);

    std::ostringstream failedOutput;
    failedOutput.setstate(std::ios::badbit);
    Writer failedWriter(failedOutput);
    CHECK_THROWS_AS(failedWriter.writeProperty("name", "value"), std::ios_base::failure);
}

namespace {

Block manyProperties(int count) {
    Block root;
    Block& block = root.addBlock("Many");
    for (int i = 0; i < count; ++i) {
        block.setInteger("p" + std::to_string(i), i);
    }
    return root;
}

} // namespace

TEST_CASE("madf::Serializer keeps a block on one line while the line is not too long", "[madf]") {
    const Block root = manyProperties(10);
    CHECK(Serializer().write(root) == "Many { p0: 0; p1: 1; p2: 2; p3: 3; p4: 4; p5: 5; p6: 6; p7: 7; p8: 8; p9: 9 }\n");
    // The line "Many { ... }" has 77 characters: it fits in 77 and not in 76.
    CHECK(Serializer(77).write(root).find('\n') == 77);
    CHECK(Serializer(76).write(root).find('\n') == 6);
}

TEST_CASE("madf::Serializer counts UTF-8 characters for the compact line limit", "[madf]") {
    Block root;
    root.addBlock("\xC3\xA9").setText("p", "caf\xC3\xA9");
    CHECK(Serializer(13).write(root) == "\xC3\xA9 { p: caf\xC3\xA9 }\n");
    CHECK(Serializer(12).write(root) == "\xC3\xA9 {\n  p: caf\xC3\xA9\n}\n");
}

TEST_CASE("madf::Serializer writes each property on its own line outside compact form", "[madf]") {
    const Block root = manyProperties(10);
    CHECK(Serializer(76).write(root) ==
          "Many {\n  p0: 0\n  p1: 1\n  p2: 2\n  p3: 3\n  p4: 4\n  p5: 5\n  p6: 6\n  p7: 7\n  p8: 8\n  p9: 9\n}\n");
    Block top;
    top.setText("p", "one").setText("q", "two");
    CHECK(Serializer().write(top) == "p: one\nq: two\n");
}

TEST_CASE("madf::Serializer never writes a line longer than the maximum, unless one property alone is longer", "[madf]") {
    Block root;
    Block& parent = root.addBlock("Parent");
    for (int i = 0; i < 30; ++i) {
        parent.setText("name" + std::to_string(i), "value number " + std::to_string(i));
    }
    parent.addBlock("Child").setText("path", "C:/a very long path/that is longer than the maximum of a line/file.vst3");
    for (const std::size_t maximum : {30u, 50u, 100u}) {
        const std::string text = Serializer(maximum).write(root);
        std::size_t start = 0;
        while (start < text.size()) {
            const std::size_t end = text.find('\n', start);
            const std::string line = text.substr(start, end - start);
            if (line.find("path:") == std::string::npos) {
                CHECK(line.size() <= maximum);
            }
            start = end + 1;
        }
        // Whatever the layout, the tree is the same.
        const Block reread = parsed(text);
        REQUIRE(reread.blocks.size() == 1);
        CHECK(reread.blocks[0].properties.size() == 30);
        CHECK(reread.blocks[0].text("name29") == "value number 29");
        CHECK(reread.blocks[0].block("Child")->get().text("path") == "C:/a very long path/that is longer than the maximum of a line/file.vst3");
    }
}

TEST_CASE("madf::Serializer writes properties before child blocks, then reads the same tree", "[madf]") {
    Block root;
    Block& parent = root.addBlock("Parent");
    parent.addBlock("Child").setInteger("n", 1);
    parent.setText("late", "value");
    CHECK(Serializer().write(root) == "Parent {\n  late: value\n  Child { n: 1 }\n}\n");
}

TEST_CASE("madf::Serializer writes raw values and only uses compact form when allowed", "[madf]") {
    Block root;
    root.addBlock("Compact")
        .setText("empty", "")
        .setText("literal", "\"a, b\" # caf\xC3\xA9")
        .setText("also empty", "");
    root.addBlock("B")
        .setText("brace", "a}b;c")
        .setText("path", "C:\\Program Files\\x.vst3");
    const std::string text = Serializer(1000).write(root);
    CHECK(text == "Compact { empty; literal: \"a, b\" # caf\xC3\xA9; also empty; }\nB {\n  brace: a}b;c\n  path: C:\\Program Files\\x.vst3\n}\n");

    const Block reread = parsed(text);
    REQUIRE(reread.blocks.size() == 2);
    CHECK(reread.blocks[0].text("empty") == "");
    CHECK(reread.blocks[0].text("literal") == "\"a, b\" # caf\xC3\xA9");
    CHECK(reread.blocks[0].text("also empty") == "");
    CHECK(reread.blocks[1].text("brace") == "a}b;c");
    CHECK(reread.blocks[1].text("path") == "C:\\Program Files\\x.vst3");
}

TEST_CASE("madf::Serializer preserves padded text, mixed line endings and trailing newlines", "[madf]") {
    Block root;
    root.addBlock("B").setText("padded", " \t").setText("lines", "first\r\n : \n# last\r").setText("next", ":");
    const std::string text = Serializer().write(root);
    CHECK(text == "B {\n  padded:\n \t\n:\n  lines:\nfirst\r\n : \n# last\r\r:\n  next: :\n}\n");
    const Block reread = parsed(text);
    REQUIRE(reread.blocks.size() == 1);
    CHECK(reread.blocks[0].text("padded") == " \t");
    CHECK(reread.blocks[0].text("lines") == "first\r\n : \n# last\r");
    CHECK(reread.blocks[0].text("next") == ":");
}

TEST_CASE("madf::Serializer refuses to write what the format cannot hold", "[madf]") {
    for (const char* bad : {"a\x01" "b", "a\n: \t\r\nb", ": "}) {
        INFO(bad);
        Block root;
        root.addBlock("B").setText("p", bad);
        CHECK_THROWS_AS(Serializer().write(root), std::invalid_argument);
    }
    Block badName;
    badName.addBlock("#comment");
    CHECK_THROWS_AS(Serializer().write(badName), std::invalid_argument);
    Block badProperty;
    badProperty.addBlock("B").setText("not: a name", "x");
    CHECK_THROWS_AS(Serializer().write(badProperty), std::invalid_argument);
}

TEST_CASE("madf::Serializer names follow the specification", "[madf]") {
    CHECK(Serializer::isName("AudioMix"));
    CHECK(Serializer::isName("_x1"));
    CHECK(Serializer::isName("1 a-b # caf\xC3\xA9"));
    CHECK_FALSE(Serializer::isName(""));
    CHECK_FALSE(Serializer::isName(" a"));
    CHECK_FALSE(Serializer::isName("a "));
    CHECK_FALSE(Serializer::isName("a\nb"));
    CHECK_FALSE(Serializer::isName("a;b"));
}

TEST_CASE("formatReal writes the shortest text with a decimal point for a whole number", "[madf]") {
    CHECK(formatReal(0.0) == "0.0");
    CHECK(formatReal(120.0) == "120.0");
    CHECK(formatReal(-6.1) == "-6.1");
    CHECK(formatReal(0.1f) == "0.1");
    CHECK(formatReal(-0.0) == "-0.0");
    CHECK(formatReal(32.0f) == "32.0");
}

TEST_CASE("Real numbers read back as the same bits", "[madf]") {
    // Every value goes through the text of a block.
    const auto roundTrip = [](auto value) {
        Block root;
        root.addBlock("B").setReal("v", value);
        return parsed(Serializer().write(root)).blocks[0].number<decltype(value)>("v");
    };

    const float floats[] = {0.0f, -0.0f, 1.0f, 0.1f, -6.1f, 1.0f / 3.0f, 3.4028235e38f, std::numeric_limits<float>::min(),
                            std::numeric_limits<float>::denorm_min(), 1e-20f, 123456.79f};
    for (const float value : floats) {
        CAPTURE(value);
        const auto back = roundTrip(value);
        REQUIRE(back.has_value());
        CHECK(std::bit_cast<std::uint32_t>(*back) == std::bit_cast<std::uint32_t>(value));
    }
    const double doubles[] = {0.0, -0.0, 0.1, 1.0 / 3.0, 1e300, -1e-300, std::numeric_limits<double>::denorm_min(), 1.7976931348623157e308, 12345.678901234567};
    for (const double value : doubles) {
        CAPTURE(value);
        const auto back = roundTrip(value);
        REQUIRE(back.has_value());
        CHECK(std::bit_cast<std::uint64_t>(*back) == std::bit_cast<std::uint64_t>(value));
    }

    // A spread of float bit patterns, with a fixed step so that the test does not change.
    for (std::uint32_t bits = 1; bits < 0x7F800000u; bits += 0x000F3A11u) {
        const float value = std::bit_cast<float>(bits);
        CAPTURE(bits);
        const auto back = roundTrip(value);
        REQUIRE(back.has_value());
        REQUIRE(std::bit_cast<std::uint32_t>(*back) == bits);
    }
}

namespace {

/** Puts back, when it is destroyed, the locale of the C library that the program had when it was created. */
class CLocaleRestorer {
public:
    CLocaleRestorer() : m_saved(std::setlocale(LC_ALL, nullptr)) {}
    ~CLocaleRestorer() { std::setlocale(LC_ALL, m_saved.c_str()); }
    CLocaleRestorer(const CLocaleRestorer&) = delete;
    CLocaleRestorer& operator=(const CLocaleRestorer&) = delete;

private:
    std::string m_saved;
};

} // namespace

TEST_CASE("a real number reads the same in a locale whose decimal point is a comma", "[madf]") {
    const CLocaleRestorer restorer;
    const std::array<const char*, 4> names{"fr_FR.UTF-8", "de_DE.UTF-8", "French", "German"};
    const bool found = std::ranges::any_of(names, [](const char* name) { return std::setlocale(LC_ALL, name) != nullptr && std::localeconv()->decimal_point[0] == ','; });
    if (!found) SKIP("no locale with a decimal comma on this machine");

    double value = 0.0;
    CHECK(parseReal("1.5", value));
    CHECK(value == 1.5);
    CHECK_FALSE(parseReal("1,5", value));
    CHECK(value == 1.5);

    const double tiny = std::numeric_limits<double>::denorm_min();
    double back = 0.0;
    CHECK(parseReal(formatReal(tiny), back));
    CHECK(std::bit_cast<std::uint64_t>(back) == std::bit_cast<std::uint64_t>(tiny));
    const float tinyFloat = std::numeric_limits<float>::denorm_min();
    float backFloat = 0.0f;
    CHECK(parseReal(formatReal(tinyFloat), backFloat));
    CHECK(std::bit_cast<std::uint32_t>(backFloat) == std::bit_cast<std::uint32_t>(tinyFloat));
}

namespace {

constexpr std::int64_t BEAT = 960'000;
constexpr std::array<std::int64_t, 5> MUSICAL{2, 3, 4, 6, 8};

std::optional<std::int64_t> fixedOf(std::string_view text, std::int64_t unitsPerOne = BEAT) {
    std::int64_t out = 0;
    if (!parseFixed(text, unitsPerOne, out)) return std::nullopt;
    return out;
}

} // namespace

TEST_CASE("parseFixed reads whole numbers, decimals and fractions as a number of units", "[madf]") {
    CHECK(fixedOf("0") == 0);
    CHECK(fixedOf("4") == 4 * BEAT);
    CHECK(fixedOf("-4") == -4 * BEAT);
    CHECK(fixedOf("0.375") == 360'000);
    CHECK(fixedOf("1/3") == 320'000);
    CHECK(fixedOf("7/3") == 2'240'000);    // an improper fraction
    CHECK(fixedOf("2 1/3") == 2'240'000);  // a whole number and a fraction
    CHECK(fixedOf("2   1/3") == 2'240'000);
    CHECK(fixedOf("-2 1/3") == -2'240'000); // the sign applies to the whole value
    CHECK(fixedOf("0 1/2") == 480'000);
    // A value between two units is rounded to the nearest one, halves away from 0.
    CHECK(fixedOf("5/7") == 685'714);         // 685714.28...
    CHECK(fixedOf("0.333333") == 320'000);    // 319999.68
    CHECK(fixedOf("1/3", 2) == 1);            // 0.67 unit
    CHECK(fixedOf("1/4", 2) == 1);            // half a unit
    CHECK(fixedOf("-1/4", 2) == -1);
    // The decimals after the 18th are ignored.
    CHECK(fixedOf("0.33333333333333333333333") == 320'000);
}

TEST_CASE("parseFixed refuses what is not a fixed-point number, or does not fit", "[madf]") {
    for (const char* text : {"", "-", "+1", " 1", "1 ", ".5", "1.", "1.-5", "1/", "/3", "1/0", "1/-3", "1 2", "1 /3", "1.5/2", "1/2/3", "1e3", "0x10", "abc",
                             "2 1/3x", "99999999999999999999", "9223372036854775807", "1/99999999999999999999"}) {
        CAPTURE(text);
        CHECK_FALSE(fixedOf(text));
    }
    CHECK(fixedOf("9223372036854775807", 1) == std::numeric_limits<std::int64_t>::max());
    CHECK_FALSE(fixedOf("1", 0));
    CHECK_FALSE(fixedOf("1", MAX_UNITS_PER_ONE + 1));
}

TEST_CASE("formatFixed writes a whole number, a fraction of an allowed denominator, or the shortest decimal", "[madf]") {
    CHECK(formatFixed(0, BEAT, MUSICAL) == "0");
    CHECK(formatFixed(4 * BEAT, BEAT, MUSICAL) == "4");
    CHECK(formatFixed(-4 * BEAT, BEAT, MUSICAL) == "-4");
    CHECK(formatFixed(2'240'000, BEAT, MUSICAL) == "2 1/3");
    CHECK(formatFixed(-2'240'000, BEAT, MUSICAL) == "-2 1/3");
    CHECK(formatFixed(320'000, BEAT, MUSICAL) == "1/3");
    CHECK(formatFixed(2'400'000, BEAT, MUSICAL) == "2 1/2");
    CHECK(formatFixed(840'000, BEAT, MUSICAL) == "7/8");
    CHECK(formatFixed(160'000, BEAT, MUSICAL) == "1/6");
    // The other denominators give decimals: exact when they exist, else the shortest text that reads back as the same units.
    CHECK(formatFixed(60'000, BEAT, MUSICAL) == "0.0625");        // 1/16
    CHECK(formatFixed(192'000, BEAT, MUSICAL) == "0.2");          // 1/5
    CHECK(formatFixed(80'000, BEAT, MUSICAL) == "0.083333");      // 1/12
    CHECK(formatFixed(5'485'714, BEAT, MUSICAL) == "5.714285");   // close to 40/7
    CHECK(formatFixed(1, BEAT, MUSICAL) == "0.000001");
    // Without denominators, only decimals.
    CHECK(formatFixed(2'240'000, BEAT) == "2.333333");
    CHECK(formatFixed(2'400'000, BEAT) == "2.5");
}

TEST_CASE("a fixed-point number reads back as the same units, whatever its text", "[madf]") {
    for (const std::int64_t unitsPerOne : {std::int64_t{1}, std::int64_t{7}, std::int64_t{960}, BEAT, std::int64_t{20'160'000}, MAX_UNITS_PER_ONE}) {
        for (const std::int64_t units : {std::int64_t{0}, std::int64_t{1}, std::int64_t{-1}, std::int64_t{12'345}, std::int64_t{-987'654'321}, unitsPerOne / 3,
                                         unitsPerOne - 1, 3 * unitsPerOne + 1, std::numeric_limits<std::int64_t>::max(),
                                         std::numeric_limits<std::int64_t>::min() + 1}) {
            for (const bool musical : {false, true}) {
                const std::string text = musical ? formatFixed(units, unitsPerOne, MUSICAL) : formatFixed(units, unitsPerOne);
                CAPTURE(unitsPerOne, units, text);
                CHECK(fixedOf(text, unitsPerOne) == units);
            }
        }
    }
}

TEST_CASE("madf::Block keeps a fixed-point number, and the serializer writes a fraction without quotes", "[madf]") {
    Block root;
    root.addBlock("Clip").setFixed("position", 2'240'000, BEAT, MUSICAL).setFixed("length", 60'000, BEAT, MUSICAL);
    const std::string text = Serializer().write(root);
    CHECK(text == "Clip { position: 2 1/3; length: 0.0625 }\n");
    const ParseResult parsed = Parser::parse(text);
    REQUIRE(parsed.ok());
    const Block& clip = parsed.root.blocks.at(0);
    CHECK(clip.fixed("position", BEAT) == 2'240'000);
    CHECK(clip.fixed("length", BEAT) == 60'000);
    CHECK_FALSE(clip.fixed("missing", BEAT));
}
