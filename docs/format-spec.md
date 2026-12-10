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

The intended grammar is byte-oriented:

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

The current implementation supports a deliberate subset of this grammar.
Unsupported syntax is rejected with FORMAT_INVALID_SPEC. A valid option used
with an incompatible argument category produces FORMAT_TYPE_MISMATCH.

## Implemented subset

The current formatter supports:

- Strings: s (or the empty/default type), byte-accurate output, precision,
  width, fill, and left/right/center alignment.
- Signed and unsigned integers: b, c, d, o, x, X (or empty/default d).
- Integer sign options (+, -, and space), alternate base prefixes (#), width,
  fill, alignment, zero padding, and precision as a minimum digit count.
- Stream callbacks that make partial progress; the formatter retries the
  remaining suffix.

The current implementation does not yet support floating-point formatting,
pointer formatting, digit grouping, the z flag, or locale-aware output.
Internal alignment (=) is supported for integer fields. Unsupported or
malformed syntax returns FORMAT_INVALID_SPEC.

## Presentation options

### Fill and alignment

The default fill is an ASCII space.

- < means left alignment.
- > means right alignment.
- = places padding after the sign and any base prefix, before digits.
- ^ means center alignment.

The fill character precedes the alignment character. Initially, fill is one
byte. Multibyte fill sequences are a future extension.

Strings default to left alignment; numbers default to right alignment.
Center alignment puts the extra padding byte on the right when the remaining
padding is odd.

### Sign

- - shows a minus sign only for negative values (default).
- + always shows a sign.
- A space uses a leading space for nonnegative values and a minus for negatives.

For unsigned integers, plus and space are meaningful for nonnegative values.
A minus sign is never emitted for an unsigned integer.

### Other flags

- # requests a base prefix for binary, octal, and hexadecimal integer output.
- 0 requests zero padding for integer output when no explicit alignment is
  specified. Zero padding occurs after the sign and base prefix. If precision
  is specified, the 0 flag is ignored.
- z is reserved for future floating-point negative-zero normalization.

### Width

Width is a minimum field width measured in output bytes. It is not a maximum and
does not truncate wider values.

Byte-count width is an initial implementation choice. Keep width measurement
separate so a future implementation can support multibyte encodings and
display-column width.

### Grouping and precision

Grouping (comma and underscore) is planned but not implemented.

String precision is the maximum number of bytes emitted. Integer precision is
the minimum number of digits, excluding any sign or base prefix. Leading zeroes
are added when needed; a precision of zero suppresses the digits when the value
is zero. Integer precision disables the 0 flag, so width padding remains
separate from precision zeroes. Floating-point precision will be defined with
floating-point conversions.

## Type-specific presentation

| Argument category | Accepted types | Default | Implementation |
| --- | --- | --- | --- |
| Signed integer | b c d o x X | d | Implemented |
| Unsigned integer | b c d o x X | d | Implemented |
| Floating point | e E f F g G % | g | Planned |
| String | s | s | Implemented |
| Pointer | p | p | Planned |

### Integers

- b: binary.
- c: emit the integer as one byte; the value must be in the range 0..UCHAR_MAX.
- d: decimal.
- o: octal, with a 0o prefix in alternate form.
- x/X: hexadecimal with lowercase/uppercase digits and 0x/0X alternate prefix.

Integer conversion uses intmax_t and uintmax_t. Signed minimum values are
converted without overflowing signed arithmetic.

### Strings

s emits the byte range represented by sized_string. The range is half-open,
need not be NUL-terminated, and may contain embedded NUL bytes. String
precision limits the number of bytes emitted.

### Planned floating-point and pointer behavior

Floating-point types e/E, f/F, g/G, and % are planned. The argument is stored as
long double. Initial output is intended to be locale-independent. The n type
is reserved for possible future locale-aware numeric presentation.

The p pointer extension is planned to emit lowercase hexadecimal with a 0x
prefix; null is intended to be represented as 0x0.

## Errors

The internal formatter returns one of:

- FORMAT_OK: formatting and output succeeded.
- FORMAT_INVALID_SPEC: malformed or unsupported format specification.
- FORMAT_TYPE_MISMATCH: a valid option is incompatible with the argument
  category.
- FORMAT_RANGE_ERROR: a value or requested precision is outside the
  supported range.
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
- Leave room for multibyte fill sequences and Unicode/display-width measurement.


## C argument convenience macro

Include `format/format_arg.h` for the C11 `FORMAT_ARG(value)` macro. It
constructs a `format_argument` from fundamental arithmetic types,
`sized_string`, NUL-terminated character pointers, and void pointers.
Standard typedefs such as `size_t`, `ptrdiff_t`, and fixed-width integer
types are supported when compatible with one of the listed fundamental types.
Implementation-defined extended integer types are not covered in this version.

A plain `char` expression is classified as a character. Signed and unsigned
char expressions are integer arguments. C character literals have type `int`,
so `FORMAT_ARG('A')` is an integer; use `FORMAT_ARG(FORMAT_CHAR('A'))` to
explicitly mark a character literal as a character. Character arguments emit
one byte for the empty specification or the `c` type.

A `sized_string` retains its explicit byte range. A C string pointer is
measured with `strlen` and must point to a valid NUL-terminated string.
The selected constructor evaluates the argument expression exactly once.
