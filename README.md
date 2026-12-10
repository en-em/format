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

## Install and use with CMake

Install the library and public headers to a prefix:

    cmake --install build --prefix <install-prefix>

A downstream CMake project can then locate the package and link the exported
`format::format` target:

```cmake
find_package(format CONFIG REQUIRED)

add_executable(my_app main.c)
target_link_libraries(my_app PRIVATE format::format)
```

When the package is installed to a non-standard prefix, pass that prefix when
configuring the downstream project:

    cmake -S . -B build -DCMAKE_PREFIX_PATH=<install-prefix>

The installed package provides the public headers under `include/format`,
the static library, and CMake package configuration files. Internal headers
and implementation files are not installed.

## Development

Work is done on feature branches and proposed to `main` through pull requests.
