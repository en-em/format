# format

A Python-style formatting library for C.

The project is being developed incrementally. The public argument model uses a
tagged union of fundamental value categories, and the formatting core writes
through a caller-provided stream callback.

See [the format specification](docs/format-spec.md) for the supported subset
and planned features.

## Build and test

Requires CMake 3.16+ and a C11 compiler.

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build --output-on-failure

The CI workflow builds and tests with GCC and Clang.

## Development

Work is done on feature branches and proposed to `main` through pull requests.
