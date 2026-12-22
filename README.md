# MADF: Minimalist Application Data Format

Madf is a human-readable text format and a C++20 library for reading and writing it on Windows, macOS and Linux. The library has no external runtime dependencies and is distributed under the [MIT license](LICENSE).

## Build and test

Use CMake 3.24 or newer and a C++20 compiler:

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

By default, the standalone build fetches Catch2 for the tests. Configure with `-DMADF_BUILD_TESTS=OFF` to build only the library without fetching Catch2.

## Use in a CMake project

Add a checkout of Madf to your build with `add_subdirectory` or `FetchContent` pinned to a Git revision, then link the `Madf` target:

```cmake
target_link_libraries(my_target PRIVATE Madf)
```

Tests are off by default when Madf is added as a dependency. Include [`MadfParser.h`](MadfParser.h) to read a tree of blocks and properties, [`MadfSerializer.h`](MadfSerializer.h) to write a tree, or [`MadfWriter.h`](MadfWriter.h) to write directly to a stream.

## Why another format?

Madf is a small, human-readable text format for application data.
This specification describes only a lexical grammar. Applications are free to add rules and stronger typing.

Design goals:

- **Minimal syntax**, to make it very easy to learn, and to parse.
- **No significant whitespace**: indentation is for humans only.
- **No quotes and no escaping**: values are written as they are.
- **No type**: retro-compatibiliy of file contents and adaptation to software constraints

## At a glance

### Properties

A property has a name and a vaue, separated by `:`

```
Property name: property value
```

### Blocks

A block is preceded by its name, and its content is between `{` and `}`

```
Block name {
  block content: properties and blocks
}
```

### Comments

A comment is a line starting with `#`

```
# This is a comment
```

### Example

```
length: 20
width: 15
Grass {
  color: green
  # Multiple elements with the same key is fine, order can be preserved by the application
  Tree {
    type: maple
    height: 5
  }
  Tree {
    type: ash
    height: 6
  }
}
House {
  address: 1, Sesame street
}
# The following property has a multi-line value
invite:
  You're *welcome* with your friends,
  your children and your "lovely" pets.
  # this is part of the invite, not a comment
:
gate: open
```

## Syntax

### Main characteristics

- The structure is a tree of **properties** and **blocks**.
- **Properties** are literal values.
- **Blocks** are *containers*.
- Values can contain any human-readable character, **without escaping** (see the [details](#values))
- **Indentation** is not necessary.
- Values are **not typed** at the lexical level. Typing depends on the application.
- The only non-blank characters interpreted by the lexer are
  - Colon (`:`)
  - Braces (`{` and `}`)
  - Semi-colon (`;`)
  - Hash sign (`#`)

### Names

Names are nonempty and fit on one line. The names of properties and blocks can contain any character except

- Colon (`:`)
- Braces (`{` and `}`)
- Semi-colon (`;`)

Leading and trailing spaces and tabs are removed. A name can contain spaces or `#` characters, but cannot start with `#`. If quotes are added around the name, they will be part of the name itself.

```
This is a *valid* #name!: value
"Quotes are part of the name...": value
```

### Properties

A property is a name and a [value](#values), separated by a colon:

```
name: value
name: A *value* with {special} characters like # is "ok"!
```

- A property starts on a new line.
- The colon follows the property name on the same line.
- A value ends at the end of the line.
  On the line of an opening brace, it also ends at the next semi-colon or at a closing brace (see the [compact form](#compact-form)).
- Leading and trailing blanks of a value are removed.

### Blocks

A block is a name followed by its content in curly braces:

```
Name {
  # Content
}
```

- A block starts on a new line.
- The opening brace follows the block name on the same line.
- A closing brace starts a line, except in the [compact form](#compact-form). Any characters after it on the same line are ignored.
- Every opening brace needs a closing brace.
- A block can be empty (`AudioFxChain { }`).
- Blocks can be nested. The same block name can appear several times, and order is preserved.

### Comments

A line whose first non-blank character is a `#` is a comment and is ignored.

```
# Tempo changes at bar 32
Section {
  position:32
  # The tempo is in BPM
  tempo:100.0
}
```

- Comments are whole lines only. There are no end-of-line comments.
- Inside a multi-line text, a line starting with a `#` is part of the text.
- Comments are discarded by the parser and are not preserved when a file is rewritten.

### Whitespace

Empty lines are ignored outside multi-line values. Blanks are ASCII spaces and tabs. A line break can be `\r\n`, `\n`, or `\r`.

### Compact form

To save lines and ease reading in some cases, properties can optionally be grouped on the line of a block's opening brace, separated by semi-colons:

```
Section { name: first section; position: 0; tempo: 120.0; beatsPerBar: 4 }
```

Semi-colons separate properties only on the line that holds the opening brace:

- On that line, a value ends at the next semi-colon or at the closing brace.
- On that line, a value cannot contain a semi-colon, nor a closing brace, nor an opening brace
- On every other line, a semi-colon inside a value is ordinary text.
- A semi-colon before a closing brace is allowed and ignored.
- In compact form, a block must be written entirely on that line, closing brace included.
- In compact form, a block cannot contain any child block

## Values

### Character set

A value can contain any printable UTF-8 character, including quotes and backslashes, as well as tabs. Line breaks require [multi-line form](#multi-line). The serializer does not write ASCII control characters other than tabs and line breaks.

### Types

Values are **untyped**. The format only defines where a value starts and ends; a parser returns it as raw text. The application decides how to interpret it (a number, a word from a list, a boolean value like true/false, free text...), and whether a property can be repeated.

```
volume: -6.1
mute: off
name: The drums
delay: 4s
```

### Multi-line

A value is multi-line when the property name is followed by a colon, optional blanks, and a line break. The text starts on the next line and ends at the first line that starts with a colon and contains no other characters except trailing blanks.

- The terminating colon must not be indented. Its line and the line break immediately before it are not part of the value. Leave an empty line before the terminator to keep a trailing line break in the value.
- At the end of the file the terminator can be omitted. Without a terminator, all text and line breaks up to the end of the file are kept.
- Leading and trailing blanks, empty lines, and line breaks inside the value are kept as-is.
- Multi-line value is not available on the same line as the opening brace of a block, in [compact form](#compact-form).

```
Containing block {
  multi-line property:
This is a multi-line value:
it can contain any character, including : or ; or # or even {}.
Note that an unindented colon followed only by blanks would end the value.
:
  next property: ...
}
```

Limitations:

- A multi-line value cannot contain a line that would be read as its terminator. An indented colon is ordinary text.
- The multi-line value is not indented with the rest of the document, which may look ugly

### Empty value

The syntax has no notion of absent or null values: a property is either written or not, and the application gives that meaning if needed.
For example an application could define the value `null` for null values.

It is possible to set a zero-length value using the semi-colon:

```
# p1 and p2 are empty
p1;
Block { p2; }
```

The following examples are incorrect

```
# SYNTAX ERROR: missing value
p
```
```
# SYNTAX ERROR: missing value at end of file without a line break
p:
```

```
# SYNTAX ERROR: missing value
Block { p }
```

```
# SYNTAX ERROR: missing value
Block { p: }
```

```
# SYNTAX ERROR: missing block end
Block { p:
}
```

## Repeated properties and lists

A property name can appear several times in the same block, and order is preserved. This is typically used to represent lists or arrays.

```
Element: First element
Element: Second element 
```

Alternatively, an application can choose to use multi-line text to represent a list:

```
Elements:
First element
Second element
:
```
