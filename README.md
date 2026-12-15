# format

**format** is a small C11 formatting library with a Python-style replacement
field syntax. It supports strings, integers, floating-point values, pointers,
and output to standard output, `FILE *`, bounded buffers, or caller-provided
streams.

The project implements a deliberate subset of the format specification
language. See [the format specification](docs/format-spec.md) for the exact
implemented behavior and features that remain planned.

## Requirements

- CMake 3.16 or newer
- A C11 compiler

## Build and test

From the repository root:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## API reference

Doxygen is optional and is not required for the normal build. After installing
Doxygen, configure the project and build the dedicated documentation target:

```sh
cmake -S . -B build
cmake --build build --target format_docs
```

The generated HTML reference is available at
`build/doxygen/html/index.html`.

## Quick example

Include `format/print.h`. The public macros convert ordinary C arguments
automatically; you do not need to call `FORMAT_ARG` yourself.

```c
#include <format/print.h>

#include <stdio.h>
#include <string.h>

int main(void)
{
    char message[64];

    if (fmt_printf("Hello, {}! The answer is {}.\n", "world", 42) < 0) {
        return 1;
    }

    if (fmt_snprintf(message, sizeof message, "User: {:>8s}", "Ada") < 0) {
        return 1;
    }

    if (strcmp(message, "User:      Ada") != 0) {
        return 1;
    }

    puts(message);
    return 0;
}
```

The first call writes to `stdout`. The second formats into a bounded buffer;
its return value is the number of bytes that would have been written, excluding
the terminating NUL. The `{:>8s}` field right-aligns the string in a minimum
field width of eight characters.

The same public header provides `fmt_fprintf(FILE *, ...)` and
`fmt_streamprintf(format_stream *, ...)`.

The example above is built and run as part of the project's CTest suite.

## Character encoding options

The four output macros accept an optional `format_options *` as their first
argument (before the format string, or after the destination arguments for
`fmt_fprintf`, `fmt_snprintf`, and `fmt_streamprintf`):

```c
format_options utf8 = { .encoding = FORMAT_ENCODING_UTF8 };
fmt_snprintf(message, sizeof message, &utf8, "Name: {:>8s}", "Zoë");
```

The encoding modes are:

- `FORMAT_ENCODING_AUTO` (the default): count UTF-8 characters when the
  current locale codeset is UTF-8; otherwise count bytes.
- `FORMAT_ENCODING_BYTES`: count bytes.
- `FORMAT_ENCODING_UTF8`: validate UTF-8 and count each encoded character once.
- `FORMAT_ENCODING_LOCALE`: use the current C locale's multibyte conversion
  state (`mbrtowc`).
- `FORMAT_ENCODING_CUSTOM`: use the supplied `next_character` callback.

The callback reports only the number of bytes occupied by the next character;
it does not need to decode a code point. Its `mbstate_t` argument is
zero-initialized for each string and retained as the string is traversed. An
explicit fill character is segmented separately using a fresh state.
For stateful custom encodings, provide `finish_character` to return the
shift-reset bytes after each emitted string and reset the supplied state;
stateless custom encodings may omit it. Locale mode uses `mbrtowc()` to track
the input and a separate `wcrtomb()` state to generate the corresponding
reset sequence.
Precision truncation always ends at a character boundary in non-byte modes.
A fill character is also identified by the selected boundary mode and may
occupy multiple bytes; its complete byte sequence is repeated for padding.
Invalid or incomplete sequences return `FORMAT_ENCODING_ERROR`.

## Install and use with CMake

Install the library and public headers to a prefix:

```sh
cmake --install build --prefix <install-prefix>
```

A downstream CMake project can locate the installed package and link the
exported `format::format` target:

```cmake
find_package(format CONFIG REQUIRED)

add_executable(my_app main.c)
target_link_libraries(my_app PRIVATE format::format)
```

When the package is installed to a non-standard prefix, pass that prefix when
configuring the downstream project:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=<install-prefix>
```

The installed package provides public headers under `include/format`, the
static library, and CMake package configuration files. Internal headers and
implementation files are not installed.

## Supported formatting

The current implementation includes:

- Strings with byte- or character-based precision, width, fill, and alignment.
- Signed and unsigned integers in binary, character, decimal, octal, and
  hexadecimal forms, including sign, alternate form, and precision.
- Floating-point values using `e`, `E`, `f`, `F`, `g`, `G`, and percent
  conversions, including `z` normalization of negative values rounded to zero,
  with locale-independent grouping of integral digits.
- Locale-independent digit grouping for decimal integers (comma or
  underscore) and non-decimal integers (underscore), plus locale-aware decimal
  formatting through the `n` presentation.
- Hexadecimal pointer formatting.
- Automatic and positional replacement fields, escaped braces, and the four
  public output macros.

Locale-aware numeric formatting is available through the `n` presentation.
String width, precision, and fill use the character-boundary modes
described above. The core library does not implement grapheme segmentation or
terminal display-width measurement; applications can supply custom boundaries.
Optional integrations with external segmentation libraries are a separate
future consideration. Numeric formatting retains ASCII digits and grouping, while
locale-provided separators are measured using the selected encoding. The
specification document distinguishes implemented behavior from reserved or
planned extensions.

## CI

The GitHub Actions matrix builds and tests with:

- GCC on Linux
- Clang on Linux
- Clang on macOS
- MSVC on Windows
