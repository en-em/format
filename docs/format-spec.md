# Format specification reference

This is the working specification for the formatter's mini-language. It is
inspired by Python's
[Format Specification Mini-Language](https://docs.python.org/3/library/string.html#format-specification-mini-language),
but defines behavior for this C library and does not promise full Python
compatibility.

## Entry point and empty specifications

The internal formatter receives one format specification and one argument. It
does not parse replacement fields, braces, or a colon.

An empty specification is valid and selects the default presentation for the
argument type. A future interpolation layer will parse replacement fields and
translate {} into an empty specification passed to the formatter. Named
fields such as {name} are outside this library's C API.

## Grammar

The initial grammar is byte-oriented:

    format_spec ::= [[fill]align][sign]["z"]["#"]["0"][width][grouping]
                    ["." precision][type]

    fill        ::= BYTE
    align       ::= "<" | "=" | ">" | "^"
    sign        ::= "+" | "-" | " "
    width       ::= DIGIT+
    grouping    ::= "," | "_"
    precision   ::= DIGIT+
    type        ::= "b" | "c" | "d" | "e" | "E" | "f" | "F" | "g" | "G"
                  | "o" | "s" | "x" | "X" | "%" | "p"

Malformed or unsupported specifications produce FORMAT_INVALID_SPEC. A valid
option used with an incompatible argument category produces
FORMAT_TYPE_MISMATCH.

## Presentation options

### Fill and alignment

The default fill is an ASCII space.

- < means left alignment.
- > means right alignment.
- = places padding after the sign and any base prefix, before digits.
- ^ means center alignment.

The fill character precedes the alignment character. Initially, fill is one
byte. Multibyte fill sequences are a future extension.

### Sign

- - shows a minus sign only for negative values (default).
- + always shows a sign.
- A space uses a leading space for nonnegative values and a minus for negatives.

For unsigned integers, plus and space are meaningful for nonnegative values.
A minus sign is never emitted for an unsigned integer.

### Other flags

- z, for floating-point values, normalizes negative zero to positive zero
  before presentation. It is unsupported for other categories.
- # requests alternate form where supported, such as a base prefix for binary,
  octal, or hexadecimal integers.
- 0 requests zero padding. Its interaction with explicit alignment will be
  specified and tested with the formatter implementation; it does not replace
  the = alignment mode.

### Width

Width is a minimum field width measured in output bytes in the initial
implementation. It is not a maximum and does not truncate wider values.

Byte-count width is an initial implementation choice. Keep width measurement
separate so a future implementation can support multibyte encodings and
display-column width.

### Grouping

- , groups decimal integer digits and the integral part of fixed-point
  floating output in groups of three.
- _ groups non-decimal integer digits in groups of four; decimal integers and
  fixed-point floating output use groups of three.

Grouping is unsupported for strings and pointers. Comma grouping is unsupported
for non-decimal integer bases.

### Precision

Precision is type-dependent:

- Floating point: digits after the decimal point for f and %; digits after the
  decimal point for e/E; significant digits for g/G, following general-format
  rules.
- Strings: maximum number of bytes to emit.
- Integers: unsupported initially.
- Pointers: unsupported.

Floating-point default precision and exact rounding behavior must be documented
and tested before that feature is considered complete.

## Type-specific presentation

| Argument category | Accepted types | Default |
| --- | --- | --- |
| Signed integer | b c d o x X | d |
| Unsigned integer | b c d o x X | d |
| Floating point | e E f F g G % | g |
| String | s | s |
| Pointer | p | p |

### Integers

- b: binary.
- c: emit the integer as one byte; the value must be in the range 0..UCHAR_MAX.
- d: decimal.
- o: octal.
- x/X: hexadecimal with lowercase/uppercase digits.

Integer conversion uses intmax_t and uintmax_t internally. Integer precision is
not part of the initial specification.

### Floating point

- e/E: scientific notation.
- f/F: fixed-point notation.
- g/G: general notation.
- %: multiply by 100 and append a percent sign.

The argument is stored as long double. Initial output is locale-independent.
The n type is reserved for possible future locale-aware numeric presentation
and is unsupported for now.

### Strings

s emits the byte range represented by sized_string. The range is half-open,
need not be NUL-terminated, and may contain embedded NUL bytes. String
precision limits the number of bytes emitted.

### Pointers

p is a library extension for pointers. It emits lowercase hexadecimal with a
0x prefix; a null pointer is represented as 0x0. The implementation may use
uintptr_t when available.

## Errors

The internal formatter returns one of:

- FORMAT_OK: formatting and output succeeded.
- FORMAT_INVALID_SPEC: malformed or unsupported format specification.
- FORMAT_TYPE_MISMATCH: a valid option is incompatible with the argument
  category.
- FORMAT_RANGE_ERROR: a value or requested precision is outside the supported
  range.
- FORMAT_IO_ERROR: the stream callback reports an error or makes no progress
  while bytes remain.

The stream callback may consume fewer bytes than requested. The formatter
must retry the unconsumed suffix. A callback return value of SIZE_MAX signals
an I/O error.

## Implementation constraints and extension points

- Keep output incremental and avoid dynamic allocation where practical.
- Bounded stack buffers are acceptable for intermediate conversions.
- Separate byte emission from character interpretation and width measurement.
- Keep digit grouping and decimal-separator policy separate from conversion.
- Keep formatting settings/context separate from parsing so future locale
  support can be added without redesigning the public argument model.
- The initial implementation is byte-oriented and locale-independent.
- Reserve n for future locale-aware numeric formatting and reject it for now.
- Leave room for multibyte fill sequences and Unicode/display-width measurement.
