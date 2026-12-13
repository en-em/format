# Changelog

All notable changes to this project are documented here.

## [0.2.0] - 2026-12-13

### Added

- Locale-independent digit grouping for decimal integer presentations:
  comma or underscore separators group digits in threes.
- Underscore digit grouping for binary, octal, and hexadecimal integer
  presentations, grouping digits in fours.
- Locale-independent grouping of the integral portion of floating-point
  output, using comma or underscore separators in groups of three.
- The floating-point `z` flag, which removes the negative sign when the
  formatted result rounds to zero at the requested precision.
- Tests covering grouping, rounding, sign handling, width, precision,
  zero-padding, and supported floating-point presentations.

### Documentation

- Documented digit grouping and the floating-point `z` flag in the format
  specification reference.
- Corrected literal hash rendering in the format-specification documentation.

### Compatibility and limitations

- The public formatting API remains unchanged.
- Digit grouping and floating-point conversion remain locale-independent.
  Locale-dependent decimal and grouping separators are not part of this
  release.
- String width and precision remain byte-based; UTF-8/code-point-aware
  formatting is not implemented.
- Floating-point conversion still uses a bounded intermediate buffer, so
  oversized output or precision can return `FORMAT_RANGE_ERROR`.
