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
field width of eight bytes.

The same public header provides `fmt_fprintf(FILE *, ...)` and
`fmt_streamprintf(format_stream *, ...)`.

The example above is built and run as part of the project's CTest suite.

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

- Strings with byte-based precision, width, fill, and alignment.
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
UTF-8/code-point-aware width and precision are not implemented yet. The specification document distinguishes
implemented behavior from reserved or planned extensions.

## CI

The GitHub Actions matrix builds and tests with:

- GCC on Linux
- Clang on Linux
- Clang on macOS
- MSVC on Windows
