# MADF for C++

This C++20 library reads and writes the [MADF format](../../README.md) on Windows, macOS and Linux. It has no external runtime dependencies and is distributed under the [MIT license](../../LICENSE).

## Build and test

Use CMake 3.24 or newer and a C++20 compiler. Run these commands from the repository root:

```sh
cmake -S impl/cpp -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

By default, the standalone build fetches Catch2 for the tests. Configure with `-DMADF_BUILD_TESTS=OFF` to build only the library without fetching Catch2.

## Use in a CMake project

For a local checkout, pass its implementation directory to `add_subdirectory`. With `FetchContent`, pin the repository to a Git revision and set `SOURCE_SUBDIR` to `impl/cpp`. Then link the `Madf` target:

```cmake
target_link_libraries(my_target PRIVATE Madf)
```

Tests are off by default when MADF is added as a dependency.

## Choose an entry point

| Class | Use it to |
|---|---|
| [`madf::Parser`](MadfParser.h) | Read UTF-8 text into a tree of blocks and properties that you can inspect or edit. |
| [`madf::Serializer`](MadfSerializer.h) | Convert a block tree into a UTF-8 string. Pass the unnamed document root. |
| [`madf::Tokenizer`](MadfTokenizer.h) | Validate UTF-8 text and receive block, property and optional comment events in input order without building a tree. |
| [`madf::Writer`](MadfWriter.h) | Write blocks and properties directly to a `std::ostream` without building a tree. |

### Parse, edit and serialize a document

`Parser::parse()` returns the document root on success or the first error with a line, column and message. A block stores values as text; helpers such as `number<T>()` can convert them for your application. `Serializer::write()` throws `std::invalid_argument` if a name or value cannot be represented.

```cpp
#include "MadfParser.h"
#include "MadfSerializer.h"

#include <iostream>

int main() {
    auto document = madf::Parser::parse("name: Drums\n");
    if (const auto& error = document.error) {
        std::cerr << error->line << ':' << error->column << ": " << error->message << '\n';
        return 1;
    }

    document.root.setText("name", "Bass");
    std::cout << madf::Serializer{}.write(document.root);
}
```

### Write to a stream and read events

Call `Writer::finish()` after closing all blocks. The writer throws on invalid names or values, unbalanced blocks or stream failures. `Tokenizer` reads from a string view, not a stream: keep the input string alive while parsing and while using any views received by the listener. A listener can return an error message instead of `std::nullopt` to stop parsing at the current element.

```cpp
#include "MadfTokenizer.h"
#include "MadfWriter.h"

#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

class PrintProperties final : public madf::Tokenizer::IListener {
public:
    std::optional<std::string> onBlockBegin(std::string_view) override { return std::nullopt; }
    std::optional<std::string> onBlockEnd() override { return std::nullopt; }

    std::optional<std::string> onProperty(std::string_view name, std::string_view value) override {
        std::cout << name << ": " << value << '\n';
        return std::nullopt;
    }
};

int main() {
    std::ostringstream stream;
    madf::Writer writer(stream);
    writer.beginBlock("Track");
    writer.writeProperty("name", "Drums");
    writer.endBlock();
    writer.finish();

    const std::string text = stream.str();
    PrintProperties listener;
    madf::Tokenizer tokenizer(listener, text);
    if (const auto error = tokenizer.parse()) {
        std::cerr << error->line << ':' << error->column << ": " << error->message << '\n';
        return 1;
    }
}
```

## Continuous integration

The [CI workflow](../../.github/workflows/ci.yml) builds and tests the C++ implementation on Windows, Linux and macOS for pushes to `main` and pull requests. You can also run it manually from GitHub Actions.
