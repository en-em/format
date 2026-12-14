# Changelog

All notable changes to this project are documented here.

## [0.4.0] - Unreleased

Character-aware string formatting with support for UTF-8, locale-defined, and
application-defined character boundaries. Fill characters may contain multiple
bytes, while field width and precision count characters rather than bytes.

The core library does not provide grapheme-cluster segmentation or terminal
display-cell width calculation; applications may supply custom boundary
callbacks, and optional integrations with external libraries are deferred for
separate discussion.

### Added

- Character-aware string width and precision with byte, UTF-8, locale, and
  application-defined character-boundary modes.
- Stateful custom character-boundary callbacks with optional shift-reset
  finalization for stateful encodings.
- Multi-byte fill characters: the selected boundary mode identifies one fill
  character, and the complete encoded byte sequence is repeated for padding.
- Character-aware measurement of locale-provided numeric separators.

### Scope and limitations

- The core library does not provide built-in grapheme-cluster segmentation;
  applications may supply custom boundary callbacks. Optional integrations
  with external segmentation libraries are deferred for separate discussion.
- The core library does not calculate terminal display-cell widths for
  double-width characters. Optional external-library integration may be
  considered separately.
- Character width means the number of units reported by the selected boundary
  operation, not terminal columns or user-perceived grapheme clusters unless
  the caller supplies such a boundary operation.


## [0.3.0] - 2026-12-13

### Added

- Locale-aware decimal formatting through the `n` presentation for signed
  and unsigned integers and floating-point values.
- Locale-specific digit grouping using the locale's `grouping` pattern and
  `thousands_sep`, including repeated group sizes and grouping termination.
- Locale-specific floating-point decimal separators using `decimal_point`.
- Multi-byte locale separators, with their full byte lengths included in
  field-width calculations.
- A per-top-level-call snapshot of locale formatting conventions, shared by
  every replacement field in that call.

### Compatibility and limitations

- The explicit `,` and `_` grouping options remain locale-independent.
  They cannot be combined with the locale-aware `n` presentation.
- Floating-point conversion remains locale-independent internally; the
  caller's locale is restored before stream callbacks.
- Callers must coordinate concurrent changes to the process-global locale.
- String width and precision remain byte-based; UTF-8/code-point-aware
  formatting is not implemented.
- Floating-point formatting still uses a bounded intermediate buffer, so
  oversized output or precision can return `FORMAT_RANGE_ERROR`.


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
