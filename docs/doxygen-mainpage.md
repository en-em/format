# format library

The **format** library provides Python-style replacement-field formatting
for C11 programs.

## Build the API reference

Doxygen is optional for normal builds. Install Doxygen, configure the project,
and build the dedicated documentation target:

```sh
cmake -S . -B build
cmake --build build --target format_docs
```

The generated HTML reference is written to `build/doxygen/html`.

## Public interfaces

- `format/format.h`: core types, streams, errors, and character-encoding callbacks.
- `format/format_arg.h`: C11 argument-construction helpers and `FORMAT_ARG`.
- `format/print.h`: output macros for standard output, files, bounded buffers,
  and caller-provided streams.

See [the format specification](format-spec.md) for the supported replacement
field grammar and formatting behavior.

## Implementation notes

The implementation is split between the low-level formatter in `src/format.c`,
the replacement-field and output wrappers in `src/print.c`, and the locale
support modules. Internal declarations are documented alongside their
definitions; they are not part of the installed public API.
