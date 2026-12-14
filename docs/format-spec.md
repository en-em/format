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

The grammar is expressed in terms of the selected character-boundary mode:

    format_spec ::= [[fill]align][sign]["z"]["#"]["0"][width][grouping]
                    ["." precision][type]

    fill        ::= CHARACTER
    align       ::= "<" | "=" | ">" | "^"
    sign        ::= "+" | "-" | " "
    width       ::= DIGIT+
    grouping    ::= "," | "_"
    precision   ::= DIGIT+
    type        ::= "b" | "c" | "d" | "e" | "E" | "f" | "F" | "g" | "G"
                  | "n" | "o" | "s" | "x" | "X" | "%" | "p"

The current implementation supports a deliberate subset of this grammar.
Unsupported syntax is rejected with FORMAT_INVALID_SPEC. A valid option used
with an incompatible argument category produces FORMAT_TYPE_MISMATCH.

## Implemented subset

The current formatter supports:

- Strings: s (or the empty/default type), byte-accurate output, and
  encoding-aware precision, width, fill, and left/right/center alignment.
- Signed and unsigned integers: b, c, d, n, o, x, X (or empty/default d).
- Floating-point values: e, E, f, F, g, G, n, and % (or empty/default g).
- Pointers: p (or empty/default p), rendered as lowercase hexadecimal with
  a 0x prefix.
- Integer and floating-point sign options (+, -, and space), alternate form
  (#), width, fill, alignment, and zero padding.
- Integer precision as a minimum digit count and floating-point precision
  according to the selected conversion.
- Stream callbacks that make partial progress; the formatter retries the
  remaining suffix.

The `z` flag is implemented for floating-point presentations. After rounding to the requested precision, a result whose formatted mantissa is zero is emitted without a negative sign. This also applies to negative zero. A negative value that remains nonzero retains its sign. Explicit `+` and space sign options are applied to the normalized zero. The flag is rejected for non-floating-point arguments.
Digit grouping is implemented for decimal integers and floating-point values:
comma and underscore group the integral digits in threes. Underscore grouping
also works for binary, octal, and hexadecimal integers, grouping digits in
fours. Comma grouping is not supported for non-decimal integer presentations.
The `n` presentation selects locale-dependent decimal formatting for integers
and floating-point values. It uses the current locale's `grouping`,
`thousands_sep`, and `decimal_point` conventions. The explicit `,` and `_`
grouping options remain locale-independent. Floating-point conversion itself
continues to use the C numeric locale, with the locale restored before stream
callbacks. Unsupported or malformed syntax
returns FORMAT_INVALID_SPEC.

## Presentation options

### Fill and alignment

The default fill is an ASCII space.

- < means left alignment.
- > means right alignment.
- = places padding after the sign and any base prefix, before digits.
- ^ means center alignment.

The fill character precedes the alignment character. It is exactly one character
according to the selected character-boundary mode and may occupy multiple bytes.
The complete byte sequence is repeated for each padding character. In byte mode,
a fill character is one byte; in UTF-8, locale, and custom modes, its boundary is
determined by the corresponding decoder or callback.

Strings default to left alignment; numbers default to right alignment.
Center alignment puts the extra padding character on the right when the
remaining padding is odd.

### Sign

- - shows a minus sign only for negative values (default).
- + always shows a sign.
- A space uses a leading space for nonnegative values and a minus for negatives.

For unsigned integers, plus and space are meaningful for nonnegative values.
A minus sign is never emitted for an unsigned integer. Floating-point values
use the sign of the converted value, including negative zero, unless the `z` flag
normalizes a rounded zero to positive zero.

### Other flags

- \# requests a base prefix for binary, octal, and hexadecimal integer output.
  For floating-point output it forces a decimal point and, with g/G, retains
  trailing zeroes.
- 0 requests zero padding for numeric output when no explicit alignment is
  specified. Zero padding occurs after the sign. For integers, the 0 flag is
  ignored when precision is specified; for floating-point values it continues
  to control width padding.
- z removes the negative sign from a floating-point result that rounds to zero at the requested precision. It follows the sign option and precedes `#` in the format specification.

### Width

Width is a minimum field width. For string arguments, its unit is selected by
the per-call encoding options: bytes in byte mode, or characters as identified
by the selected character-boundary operation in the other modes. It is not a
maximum and does not truncate wider values. Numeric digits and explicit
grouping separators are ASCII and each count as one character; locale-provided
thousands and decimal separators are measured using the selected encoding.

### Grouping and precision

The grouping option follows the field width and precedes precision. For
decimal integer presentations, `,` inserts commas and `_` inserts
underscores every three digits. For binary, octal, and hexadecimal integer
presentations, only `_` is supported, inserting an underscore every four
digits. For floating-point presentations, both separators group the integral
digits in groups of three; fractional and exponent digits are not grouped.
The explicit `,` and `_` grouping options are locale-independent. The `n`
presentation uses the current locale's grouping pattern and thousands separator
for decimal integers and the integral part of floating-point values. The locale's
decimal point replaces `.` in floating-point output. Locale separators count toward field width according to the
selected character-boundary mode and are applied to precision-added leading
zeroes and zero-padding digits. Grouping follows `localeconv()->grouping`: nonzero bytes
specify successive group sizes, zero repeats the preceding size, and `CHAR_MAX`
stops further grouping. Multi-byte separators are emitted as-is; their
character counts are measured using the selected encoding mode. Do not combine `n` with explicit `,` or `_`
grouping. Grouping is not supported for character,
string, or pointer presentations.

For floating-point values, the `z` flag is applied after conversion and rounding,
so values that round to zero lose a negative sign while values that remain nonzero
retain it. Without `z`, negative-zero behavior is unchanged.

String precision is the maximum number of characters emitted in the selected
encoding mode, or bytes in byte mode. Truncation never splits a character.
Integer precision is
the minimum number of digits, excluding any sign or base prefix. Leading zeroes
are added when needed; a precision of zero suppresses the digits when the value
is zero. Integer precision disables the 0 flag, so width padding remains
separate from precision zeroes. Floating-point precision is the precision passed to the underlying C
conversion: digits after the decimal point for e/E/f/F/%, and significant
digits for g/G. The default precision is 6. For g/G, a precision of zero is treated
as one significant digit, as specified by the C conversion functions.

## Type-specific presentation

| Argument category | Accepted types | Default | Implementation |
| --- | --- | --- | --- |
| Signed integer | b c d n o x X | d | Implemented |
| Unsigned integer | b c d n o x X | d | Implemented |
| Floating point | e E f F g G n % | g | Implemented |
| String | s | s | Implemented |
| Pointer | p | p | Implemented |

### Integers

- b: binary.
- c: emit the integer as one byte; the value must be in the range 0..UCHAR_MAX.
- d: decimal.
- n: locale-aware decimal formatting using the current locale's grouping pattern and thousands separator.
- o: octal, with a 0o prefix in alternate form.
- x/X: hexadecimal with lowercase/uppercase digits and 0x/0X alternate prefix.

Integer conversion uses intmax_t and uintmax_t. Signed minimum values are
converted without overflowing signed arithmetic.

### Strings

s emits the byte range represented by sized_string. The range is half-open,
need not be NUL-terminated, and may contain embedded NUL bytes. String width
and precision use the selected encoding's character boundaries. The default
`FORMAT_ENCODING_AUTO` mode selects UTF-8 boundaries when the current locale
codeset is UTF-8, and byte boundaries otherwise. `FORMAT_ENCODING_BYTES`
always counts bytes; `FORMAT_ENCODING_UTF8` validates UTF-8; and
`FORMAT_ENCODING_LOCALE` uses `mbrtowc` and its `mbstate_t` state. A separate
wide-to-multibyte state tracks the corresponding output shift state so the
formatter can emit a reset sequence with `wcrtomb` after the string. For an
application-defined encoding, `FORMAT_ENCODING_CUSTOM` calls the supplied
next-character callback. The callback reports the byte length of one character
and may update its state; it need not convert the character to a code point.
Stateful custom encodings must also provide `finish_character`, which returns
the shift-reset byte range and resets the supplied state. The returned byte
range must remain valid until emitted. Stateless custom encodings may omit the
finalizer. Invalid or incomplete sequences return `FORMAT_ENCODING_ERROR`. The same
character-boundary operation is used to parse a multibyte fill character in the
format specification. Fill sequences must contain exactly one character.

### Floating-point formatting

Floating-point types e/E, f/F, g/G, n, and % are implemented. The argument is
stored as long double. The default type is g. The % type multiplies the value
by 100, formats it using fixed-point notation, and appends a percent sign.
Floating-point conversion uses the C numeric locale regardless of the
process/thread locale. The locale override is limited to the conversion call;
stream callbacks run after the caller's locale has been restored. A bounded
intermediate buffer is used, so excessively large precision or output returns
FORMAT_RANGE_ERROR. The `n` presentation uses the locale snapshot captured
at the beginning of the top-level formatting call to substitute the decimal
point and group integral digits.

### Pointers

The p type (also the default for pointer arguments) converts the pointer to
uintptr_t and emits its value in lowercase hexadecimal with a 0x prefix.
Null pointers are emitted as 0x0. This representation relies on the
implementation-provided uintptr_t mapping; C does not define a universal
textual representation for pointers. Pointer formatting supports width, fill,
alignment, and zero padding. Sign flags, alternate form, and precision are
rejected as type mismatches. If the implementation does not provide uintptr_t,
pointer formatting returns FORMAT_RANGE_ERROR.

## Errors

The internal formatter returns one of:

- FORMAT_OK: formatting and output succeeded.
- FORMAT_INVALID_SPEC: malformed or unsupported format specification.
- FORMAT_TYPE_MISMATCH: a valid option is incompatible with the argument
  category.
- FORMAT_RANGE_ERROR: a value or requested precision is outside the
  supported range.
- FORMAT_LOCALE_ERROR: the C numeric locale could not be initialized or
  selected for floating-point conversion.
- FORMAT_IO_ERROR: the stream callback reports an error or makes no progress
  while bytes remain.
- FORMAT_MISSING_ARGUMENT: a replacement field selects an argument position
  that is not present in the call.

The stream callback may consume fewer bytes than requested. The formatter
must retry the unconsumed suffix. A callback return value of SIZE_MAX signals
an I/O error.

## Public output API error contract

The four public output macros return a nonnegative byte count on success or the
negative value of a `format_error` on failure. The successful count excludes
any terminating NUL written by `fmt_snprintf` and cannot exceed `INT_MAX`.
An output operation that would exceed this limit returns
`-FORMAT_RANGE_ERROR`.

The following null-input behavior is part of the public contract:

- A null format-string pointer returns `-FORMAT_INVALID_SPEC`, provided the
  output destination itself is valid.
- A null `FILE *`, a null `format_stream *`, or a stream whose write callback
  is null returns `-FORMAT_IO_ERROR`.
- `fmt_snprintf(NULL, 0, ...)` is valid: no bytes are stored, formatting is
  still performed, and the would-have-written byte count is returned.
  A null buffer with nonzero capacity returns `-FORMAT_RANGE_ERROR`.
- A null C-string pointer passed as a formatting argument through
  `FORMAT_ARG` returns `-FORMAT_RANGE_ERROR`. It is not treated as an empty
  string. Use an empty string literal for empty text.
- A null or invalid `sized_string` range also returns
  `-FORMAT_RANGE_ERROR`.

Errors do not roll back output. Bytes successfully written before a later
formatting or I/O error remain observable. For example, formatting
`"prefix {} suffix"` without supplying an argument returns
`-FORMAT_MISSING_ARGUMENT`, but the already-emitted `"prefix "` remains in
the destination.

For calls with multiple invalid inputs, destination validation may take
precedence over format-string validation. The guarantees above describe each
invalid input when the other required inputs are valid.

## Implementation constraints and extension points

- Keep output incremental and avoid dynamic allocation where practical.
- Bounded stack buffers are acceptable for intermediate conversions.
- Separate byte emission from character interpretation and width measurement.
- Keep digit grouping and decimal-separator policy separate from conversion.
- Copy locale conventions once per top-level formatting call so stream callbacks cannot invalidate the snapshot by changing the locale. Callers must coordinate concurrent process-global `setlocale()` changes.
- Floating-point conversion uses a cached C numeric locale. POSIX temporarily
  selects it with uselocale() only around snprintf(); Windows passes it
  directly to _snprintf_s_l(). The locale object is retained for the lifetime
  of the process.
- Keep formatting settings/context separate from parsing so future formatting
  extensions can be added without redesigning the public argument model.
- The implementation is byte-oriented. Explicit `,` and `_` grouping remains locale-independent; `n` uses a per-call locale snapshot.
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


## Public interpolation API

Include `format/print.h` to use the public output macros:

- `fmt_printf([options,] format_string, ...)` writes to `stdout`.
- `fmt_fprintf(file, [options,] format_string, ...)` writes to a `FILE *`.
- `fmt_snprintf(buffer, max_length, [options,] format_string, ...)` writes to
  a bounded character buffer.
- `fmt_streamprintf(stream, [options,] format_string, ...)` writes through a
  `format_stream`.

An optional `format_options *` selects the character-boundary mode. If omitted,
`FORMAT_ENCODING_AUTO` uses UTF-8 boundaries when the current locale codeset
is UTF-8 and bytes otherwise. The options pointer does not count toward the
64-formatting-argument limit.

The macros convert each formatting argument with `FORMAT_ARG`; callers do
not need to wrap arguments themselves. They support zero through 64
formatting arguments. The format string is mandatory and is not included in
that limit.

Replacement fields use `{position:format-spec}`. Both the decimal position
and the colon plus format specification are optional. Thus `{}` selects the
next automatic argument, `{:>10s}` selects the next argument with a
specification, and `{2:x}` selects argument index 2. Positions are
zero-based. Automatic and explicit indexing may not be mixed in one format
string. Arguments may be referenced more than once; unused arguments are
permitted.

Use `{{` and `}}` to emit literal braces. A single unmatched brace,
malformed field, or mixed indexing mode is an invalid specification. A field
whose selected position is not available returns
`FORMAT_MISSING_ARGUMENT`.

All four macros return an `int`: nonnegative values are the number of bytes
produced, and negative values indicate errors (the negated
`format_error` value). Output already emitted is not rolled back after an
error.

`fmt_snprintf` follows standard `snprintf` semantics. The capacity includes
the terminating NUL; when capacity is nonzero, the buffer is NUL-terminated.
Its return value is the number of bytes that would have been produced,
excluding the NUL, even when the output is truncated. A zero capacity does
not write to the buffer and permits a null buffer pointer.
