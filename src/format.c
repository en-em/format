/**
 * @file format.c
 * @brief Low-level parsing, conversion, and field emission for the formatter.
 */

#include "internal.h"
#include "float_locale.h"
#include "locale_context.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <locale.h>
#include <wchar.h>
#include <ctype.h>
#if !defined(_WIN32)
#include <langinfo.h>
#endif

typedef enum alignment {
    ALIGN_DEFAULT,
    ALIGN_LEFT,
    ALIGN_RIGHT,
    ALIGN_CENTER,
    ALIGN_INTERNAL
} alignment;

typedef struct parsed_spec {
    sized_string fill;
    alignment align;
    char sign;
    int z;
    int alternate;
    int zero;
    size_t width;
    char grouping;
    int has_precision;
    size_t precision;
    char type;
} parsed_spec;
/** @brief Return whether a byte is an ASCII decimal digit. */

static int is_digit(unsigned char c)
{
    return c >= (unsigned char)'0' && c <= (unsigned char)'9';
}
/** @brief Check whether a presentation type is recognized by the formatter. */

static int is_known_type(char type)
{
    switch (type) {
    case 'b': case 'c': case 'd': case 'e': case 'E':
    case 'f': case 'F': case 'g': case 'G': case 'o':
    case 's': case 'x': case 'X': case '%': case 'p': case 'n':
        return 1;
    default:
        return 0;
    }
}
/** @brief Write every byte in a range, retrying after partial stream writes. A zero-length write or a callback error becomes FORMAT_IO_ERROR. */

static format_error write_all(format_stream *stream, const char *bytes,
                              size_t length)
{
    size_t offset = 0;

    while (offset < length) {
        size_t consumed;
        if (stream->write == NULL)
            return FORMAT_IO_ERROR;
        consumed = stream->write(stream->data, bytes + offset, length - offset);
        if (consumed == SIZE_MAX || consumed == 0 ||
            consumed > length - offset)
            return FORMAT_IO_ERROR;
        offset += consumed;
    }
    return FORMAT_OK;
}
/** @brief Parse a bounded decimal number from a format specification without reading beyond its end. */

static format_error parse_number(sized_string spec, size_t *position,
                                 size_t *value)
{
    size_t n = 0;
    size_t start = *position;

    while (*position < (size_t)(spec.end - spec.begin) &&
           is_digit((unsigned char)spec.begin[*position])) {
        unsigned int digit = (unsigned int)(spec.begin[*position] - '0');
        if (n > (SIZE_MAX - digit) / 10)
            return FORMAT_RANGE_ERROR;
        n = n * 10 + digit;
        ++*position;
    }
    if (*position == start)
        return FORMAT_INVALID_SPEC;
    *value = n;
    return FORMAT_OK;
}
/** @brief Validate and measure the next UTF-8 encoded character without decoding it to a wide character. */

static format_error utf8_next_character(
    const char *bytes, size_t remaining, size_t *consumed);
/** @brief Recognize the four supported alignment markers. */

static int is_alignment_character(char ch)
{
    return ch == '<' || ch == '>' || ch == '^' || ch == '=';
}
/** @brief Check whether an alignment marker follows the first character in a fill/alignment prefix. */

static int has_alignment_after(const char *bytes, size_t length)
{
    size_t i;
    for (i = 1; i < length; ++i) {
        if (is_alignment_character(bytes[i]))
            return 1;
    }
    return 0;
}
/** @brief Determine the byte length of one explicit fill character under the selected encoding policy. */

static format_error parse_fill_length(const format_options *options,
                                      const char *bytes, size_t remaining,
                                      size_t *consumed)
{
    mbstate_t state;
    size_t length;
    memset(&state, 0, sizeof state);
    switch (options->encoding) {
    case FORMAT_ENCODING_BYTES:
        *consumed = 1;
        return FORMAT_OK;
    case FORMAT_ENCODING_UTF8:
        return utf8_next_character(bytes, remaining, consumed);
    case FORMAT_ENCODING_LOCALE:
        length = mbrlen(bytes, remaining, &state);
        if (length == (size_t)-1 || length == (size_t)-2)
            return FORMAT_ENCODING_ERROR;
        *consumed = length == 0 ? 1 : length;
        return FORMAT_OK;
    case FORMAT_ENCODING_CUSTOM:
        length = 0;
        {
            format_error error = options->next_character(
                bytes, remaining, &length, &state, options->context);
            if (error != FORMAT_OK)
                return error;
        }
        if (length == 0 || length > remaining)
            return FORMAT_ENCODING_ERROR;
        *consumed = length;
        return FORMAT_OK;
    default:
        return FORMAT_INVALID_SPEC;
    }
}
/** @brief Parse a format specification into its normalized flags, width, precision, fill, and presentation type. */

static format_error parse_spec(sized_string spec, parsed_spec *out,
                               const format_options *options)
{
    size_t length, i = 0;
    format_error error;

    if (spec.begin == NULL || spec.end == NULL)
        return FORMAT_INVALID_SPEC;
    if (spec.end < spec.begin)
        return FORMAT_INVALID_SPEC;
    length = (size_t)(spec.end - spec.begin);

    out->fill.begin = " ";
    out->fill.end = out->fill.begin + 1;
    out->align = ALIGN_DEFAULT;
    out->sign = '-';
    out->z = 0;
    out->alternate = 0;
    out->zero = 0;
    out->width = 0;
    out->grouping = '\0';
    out->has_precision = 0;
    out->precision = 0;
    out->type = '\0';

    if (i < length && !is_alignment_character(spec.begin[i]) &&
        has_alignment_after(spec.begin + i, length - i)) {
        size_t fill_length = 0;
        error = parse_fill_length(options, spec.begin + i, length - i,
                                  &fill_length);
        if (error != FORMAT_OK)
            return error;
        if (fill_length < length - i &&
            is_alignment_character(spec.begin[i + fill_length])) {
            out->fill.begin = spec.begin + i;
            out->fill.end = out->fill.begin + fill_length;
            i += fill_length;
        }
    }
    if (i < length) {
        switch (spec.begin[i]) {
        case '<': out->align = ALIGN_LEFT; ++i; break;
        case '>': out->align = ALIGN_RIGHT; ++i; break;
        case '^': out->align = ALIGN_CENTER; ++i; break;
        case '=': out->align = ALIGN_INTERNAL; ++i; break;
        default: break;
        }
    }
    if (i < length && (spec.begin[i] == '+' || spec.begin[i] == '-' ||
                       spec.begin[i] == ' ')) {
        out->sign = spec.begin[i++];
    }
    if (i < length && spec.begin[i] == 'z') {
        out->z = 1;
        ++i;
    }
    if (i < length && spec.begin[i] == '#') {
        out->alternate = 1;
        ++i;
    }
    if (i < length && spec.begin[i] == '0') {
        out->zero = 1;
        ++i;
    }
    if (i < length && is_digit((unsigned char)spec.begin[i])) {
        error = parse_number(spec, &i, &out->width);
        if (error != FORMAT_OK)
            return error;
    }
    if (i < length && (spec.begin[i] == ',' || spec.begin[i] == '_'))
        out->grouping = spec.begin[i++];
    if (i < length && spec.begin[i] == '.') {
        ++i;
        out->has_precision = 1;
        error = parse_number(spec, &i, &out->precision);
        if (error != FORMAT_OK)
            return error;
    }
    if (i < length)
        out->type = spec.begin[i++];
    if (i != length)
        return FORMAT_INVALID_SPEC;
    return FORMAT_OK;
}
/** @brief Count the digits required to represent an unsigned value in the requested base. */

static size_t unsigned_digits(uintmax_t value, unsigned int base,
                              int uppercase, char *buffer)
{
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    size_t n = 0;

    do {
        buffer[n++] = digits[value % base];
        value /= base;
    } while (value != 0);
    return n;
}
/** @brief Emit a formatted field with its prefix, body, and alignment padding in the required order. */

static format_error emit_field(format_stream *stream, const char *prefix,
                               size_t prefix_length, const char *body,
                               size_t body_length, const parsed_spec *spec,
                               int numeric)
{
    size_t total = prefix_length + body_length;
    size_t padding = spec->width > total ? spec->width - total : 0;
    alignment align = spec->align;
    sized_string fill = spec->fill;
    format_error error;
    size_t left = 0, right = 0;

    if (align == ALIGN_DEFAULT)
        align = numeric ? ALIGN_RIGHT : ALIGN_LEFT;
    if (spec->zero && numeric && spec->align == ALIGN_DEFAULT) {
        align = ALIGN_INTERNAL;
        fill.begin = "0";
        fill.end = fill.begin + 1;
    }
    if (align == ALIGN_LEFT)
        right = padding;
    else if (align == ALIGN_CENTER) {
        left = padding / 2;
        right = padding - left;
    } else if (align == ALIGN_INTERNAL) {
        /* Internal padding belongs after the sign/base prefix. */
    } else {
        left = padding;
    }

    while (left-- > 0) {
        error = write_all(stream, fill.begin, (size_t)(fill.end - fill.begin));
        if (error != FORMAT_OK) return error;
    }
    if (prefix_length != 0) {
        error = write_all(stream, prefix, prefix_length);
        if (error != FORMAT_OK) return error;
    }
    if (align == ALIGN_INTERNAL) {
        while (padding-- > 0) {
            error = write_all(stream, fill.begin, (size_t)(fill.end - fill.begin));
            if (error != FORMAT_OK) return error;
        }
    }
    error = write_all(stream, body, body_length);
    if (error != FORMAT_OK) return error;
    while (right-- > 0) {
        error = write_all(stream, fill.begin, (size_t)(fill.end - fill.begin));
        if (error != FORMAT_OK) return error;
    }
    return FORMAT_OK;
}
/** @brief Emit a multibyte fill character the requested number of times, batching writes where possible. */

static format_error write_repeated(format_stream *stream, sized_string fill,
                                   size_t count)
{
    char buffer[32];
    size_t fill_length, repetitions, used, i;
    format_error error;

    if (count == 0)
        return FORMAT_OK;
    if (fill.begin == NULL || fill.end == NULL || fill.end <= fill.begin)
        return FORMAT_INVALID_SPEC;
    fill_length = (size_t)(fill.end - fill.begin);
    if (fill_length > sizeof buffer) {
        for (i = 0; i < count; ++i) {
            error = write_all(stream, fill.begin, fill_length);
            if (error != FORMAT_OK)
                return error;
        }
        return FORMAT_OK;
    }
    repetitions = sizeof buffer / fill_length;
    while (count != 0) {
        size_t n = count < repetitions ? count : repetitions;
        used = n * fill_length;
        for (i = 0; i < n; ++i)
            memcpy(buffer + i * fill_length, fill.begin, fill_length);
        error = write_all(stream, buffer, used);
        if (error != FORMAT_OK)
            return error;
        count -= n;
    }
    return FORMAT_OK;
}
/** @brief Calculate the number of separators required for a digit sequence and grouping interval. */

static size_t grouping_separators(size_t digit_count,
                                   unsigned int group_size)
{
    return group_size == 0 || digit_count == 0
               ? 0
               : (digit_count - 1) / group_size;
}
/** @brief Write ASCII digits with a fixed-size grouping interval. */

static format_error write_grouped_digits(format_stream *stream,
                                         size_t leading_zeros,
                                         const char *digits,
                                         size_t digit_count,
                                         char separator,
                                         unsigned int group_size)
{
    char buffer[32];
    size_t total, i, used = 0;
    format_error error;

    if (leading_zeros > SIZE_MAX - digit_count)
        return FORMAT_RANGE_ERROR;
    total = leading_zeros + digit_count;
    for (i = 0; i < total; ++i) {
        if (i != 0 && group_size != 0 &&
            (total - i) % group_size == 0) {
            buffer[used++] = separator;
            if (used == sizeof buffer) {
                error = write_all(stream, buffer, used);
                if (error != FORMAT_OK)
                    return error;
                used = 0;
            }
        }
        buffer[used++] = i < leading_zeros ? '0'
                                           : digits[i - leading_zeros];
        if (used == sizeof buffer) {
            error = write_all(stream, buffer, used);
            if (error != FORMAT_OK)
                return error;
            used = 0;
        }
    }
    return used == 0 ? FORMAT_OK : write_all(stream, buffer, used);
}
/** @brief Lay out an integer field, accounting for sign, base prefix, precision, grouping, zero padding, and alignment. */

static format_error emit_integer_field(format_stream *stream,
                                       const char *prefix,
                                       size_t prefix_length,
                                       size_t precision_zeros,
                                       const char *digits,
                                       size_t digit_count,
                                       const parsed_spec *spec,
                                       unsigned int base)
{
    size_t digit_total, separators, total, padding, left = 0, right = 0;
    size_t leading_zeros = precision_zeros;
    unsigned int group_size = 0;
    alignment align = spec->align;
    sized_string fill = spec->fill;
    format_error error;
    int zero_grouped_padding = 0;

    if (precision_zeros > SIZE_MAX - digit_count)
        return FORMAT_RANGE_ERROR;
    digit_total = precision_zeros + digit_count;
    if (spec->grouping == ',')
        group_size = 3;
    else if (spec->grouping == '_')
        group_size = base == 10 ? 3 : 4;
    separators = grouping_separators(digit_total, group_size);
    if (digit_total > SIZE_MAX - separators)
        return FORMAT_RANGE_ERROR;
    total = digit_total + separators;
    if (prefix_length > SIZE_MAX - total)
        return FORMAT_RANGE_ERROR;
    total += prefix_length;

    if (align == ALIGN_DEFAULT)
        align = ALIGN_RIGHT;
    if (spec->zero && !spec->has_precision &&
        spec->align == ALIGN_DEFAULT) {
        align = ALIGN_INTERNAL;
        fill.begin = "0";
        fill.end = fill.begin + 1;
        zero_grouped_padding = group_size != 0;
        if (zero_grouped_padding) {
            padding = spec->width > total ? spec->width - total : 0;
            for (;;) {
                size_t padded_digits, padded_separators, current;
                if (digit_total > SIZE_MAX - padding)
                    return FORMAT_RANGE_ERROR;
                padded_digits = digit_total + padding;
                padded_separators =
                    grouping_separators(padded_digits, group_size);
                if (padded_digits > SIZE_MAX - padded_separators)
                    return FORMAT_RANGE_ERROR;
                current = padded_digits + padded_separators;
                if (prefix_length > SIZE_MAX - current)
                    return FORMAT_RANGE_ERROR;
                current += prefix_length;
                if (current < spec->width) {
                    if (spec->width - current > SIZE_MAX - padding)
                        return FORMAT_RANGE_ERROR;
                    padding += spec->width - current;
                    continue;
                }
                if (padding != 0) {
                    size_t previous_digits = padded_digits - 1;
                    size_t previous_separators =
                        grouping_separators(previous_digits, group_size);
                    size_t previous = previous_digits + previous_separators;
                    if (prefix_length > SIZE_MAX - previous)
                        return FORMAT_RANGE_ERROR;
                    previous += prefix_length;
                    if (previous >= spec->width) {
                        --padding;
                        continue;
                    }
                }
                break;
            }
            if (precision_zeros > SIZE_MAX - padding)
                return FORMAT_RANGE_ERROR;
            leading_zeros += padding;
            padding = 0;
        } else {
            padding = spec->width > total ? spec->width - total : 0;
        }
    } else {
        padding = spec->width > total ? spec->width - total : 0;
    }

    if (align == ALIGN_LEFT)
        right = padding;
    else if (align == ALIGN_CENTER) {
        left = padding / 2;
        right = padding - left;
    } else if (align != ALIGN_INTERNAL) {
        left = padding;
    }

    error = write_repeated(stream, fill, left);
    if (error != FORMAT_OK)
        return error;
    error = write_all(stream, prefix, prefix_length);
    if (error != FORMAT_OK)
        return error;
    if (align == ALIGN_INTERNAL && !zero_grouped_padding) {
        error = write_repeated(stream, fill, padding);
        if (error != FORMAT_OK)
            return error;
    }
    error = write_grouped_digits(stream, leading_zeros, digits, digit_count,
                                 spec->grouping, group_size);
    if (error != FORMAT_OK)
        return error;
    return write_repeated(stream, fill, right);
}
/** @brief Determine whether a separator belongs before a digit at the specified position under the locale grouping pattern. */


static int locale_group_boundary(const format_locale_context *locale,
                                 size_t digit_count, size_t left_index)
{
    size_t right_count = digit_count - left_index;
    size_t grouping_length = locale->grouping_length;
    size_t index = 0, cumulative = 0;
    unsigned int previous = 0;

    for (;;) {
        unsigned int group;
        if (index < grouping_length) {
            unsigned int value = (unsigned char)locale->grouping[index++];
            if (value == (unsigned int)CHAR_MAX)
                return 0;
            if (value == 0) {
                if (previous == 0)
                    return 0;
                group = previous;
            } else {
                group = value;
                previous = value;
            }
        } else {
            if (previous == 0)
                return 0;
            group = previous;
        }

        if (group > SIZE_MAX - cumulative)
            return 0;
        cumulative += group;
        if (cumulative == right_count)
            return 1;
        if (cumulative > right_count)
            return 0;
    }
}
/** @brief Count separators implied by the locale's grouping sequence. */

static size_t locale_group_separator_count(
    const format_locale_context *locale, size_t digit_count)
{
    size_t i, count = 0;

    if (locale->thousands_sep_length == 0 || locale->grouping[0] == '\0')
        return 0;
    for (i = 1; i < digit_count; ++i) {
        if (locale_group_boundary(locale, digit_count, i))
            ++count;
    }
    return count;
}
/** @brief Write digits while inserting locale-defined grouping separators. */

static format_error write_locale_grouped_digits(
    format_stream *stream, const format_locale_context *locale,
    size_t leading_zeros, const char *digits, size_t digit_count)
{
    char buffer[32];
    size_t total, i, used = 0;
    format_error error;

    if (leading_zeros > SIZE_MAX - digit_count)
        return FORMAT_RANGE_ERROR;
    total = leading_zeros + digit_count;
    for (i = 0; i < total; ++i) {
        if (i != 0 && locale_group_boundary(locale, total, i)) {
            if (used != 0) {
                error = write_all(stream, buffer, used);
                if (error != FORMAT_OK)
                    return error;
                used = 0;
            }
            error = write_all(stream, locale->thousands_sep,
                              locale->thousands_sep_length);
            if (error != FORMAT_OK)
                return error;
        }
        buffer[used++] = i < leading_zeros ? '0'
                                           : digits[i - leading_zeros];
        if (used == sizeof buffer) {
            error = write_all(stream, buffer, used);
            if (error != FORMAT_OK)
                return error;
            used = 0;
        }
    }
    return used == 0 ? FORMAT_OK : write_all(stream, buffer, used);
}
/** @brief Count complete characters in a byte range using the configured boundary policy. */

static format_error count_character_units(
    const format_options *options, const char *bytes, size_t length,
    size_t *units);
/** @brief Emit a locale-aware numeric field, including localized separators and field-width padding. */

static format_error emit_locale_numeric(
    format_stream *stream, const char *prefix, size_t prefix_length,
    size_t leading_zeros, const char *digits, size_t digit_count,
    const char *suffix, size_t suffix_length, int replace_decimal_point,
    const format_locale_context *locale, const format_options *options,
    const parsed_spec *spec, int allow_zero_padding)
{
    size_t digit_total, separators, grouped_length, suffix_output_length;
    size_t separator_units, decimal_units = 0, suffix_units;
    size_t total_units, padding, left = 0, right = 0, zero_padding = 0;
    alignment align = spec->align;
    sized_string fill = spec->fill;
    int grouped_zero_padding = 0;
    format_error error;

    if (leading_zeros > SIZE_MAX - digit_count)
        return FORMAT_RANGE_ERROR;
    digit_total = leading_zeros + digit_count;
    separators = locale_group_separator_count(locale, digit_total);
    if (locale->thousands_sep_length != 0 &&
        separators > SIZE_MAX / locale->thousands_sep_length)
        return FORMAT_RANGE_ERROR;
    grouped_length = digit_total +
        separators * locale->thousands_sep_length;
    if (grouped_length < digit_total)
        return FORMAT_RANGE_ERROR;

    error = count_character_units(options, locale->thousands_sep,
                                  locale->thousands_sep_length,
                                  &separator_units);
    if (error != FORMAT_OK)
        return error;
    suffix_units = suffix_length;
    if (replace_decimal_point && suffix_length != 0 && suffix[0] == '.') {
        error = count_character_units(options, locale->decimal_point,
                                      locale->decimal_point_length,
                                      &decimal_units);
        if (error != FORMAT_OK)
            return error;
        suffix_units = suffix_length - 1;
        if (decimal_units > SIZE_MAX - suffix_units)
            return FORMAT_RANGE_ERROR;
        suffix_units += decimal_units;
    }
    if (prefix_length > SIZE_MAX - digit_total)
        return FORMAT_RANGE_ERROR;
    total_units = prefix_length + digit_total;
    if (separators != 0 && separator_units > (SIZE_MAX - total_units) / separators)
        return FORMAT_RANGE_ERROR;
    total_units += separators * separator_units;
    if (suffix_units > SIZE_MAX - total_units)
        return FORMAT_RANGE_ERROR;
    total_units += suffix_units;

    suffix_output_length = suffix_length;
    if (replace_decimal_point && suffix_length != 0 && suffix[0] == '.') {
        suffix_output_length = suffix_length - 1;
        if (locale->decimal_point_length > SIZE_MAX - suffix_output_length)
            return FORMAT_RANGE_ERROR;
        suffix_output_length += locale->decimal_point_length;
    }
    if (grouped_length > SIZE_MAX - suffix_output_length)
        return FORMAT_RANGE_ERROR;

    if (allow_zero_padding && spec->zero &&
        spec->align == ALIGN_DEFAULT) {
        grouped_zero_padding = 1;
        fill.begin = "0";
        fill.end = fill.begin + 1;
        zero_padding = spec->width > total_units
                           ? spec->width - total_units : 0;
        for (;;) {
            size_t padded_digits, padded_separators, current;
            if (digit_total > SIZE_MAX - zero_padding)
                return FORMAT_RANGE_ERROR;
            padded_digits = digit_total + zero_padding;
            padded_separators =
                locale_group_separator_count(locale, padded_digits);
            if (locale->thousands_sep_length != 0 &&
                padded_separators > SIZE_MAX / locale->thousands_sep_length)
                return FORMAT_RANGE_ERROR;
            current = padded_digits;
            if (padded_separators != 0 &&
                separator_units > (SIZE_MAX - current) / padded_separators)
                return FORMAT_RANGE_ERROR;
            current += padded_separators * separator_units;
            if (suffix_units > SIZE_MAX - current)
                return FORMAT_RANGE_ERROR;
            current += suffix_units;
            if (prefix_length > SIZE_MAX - current)
                return FORMAT_RANGE_ERROR;
            current += prefix_length;
            if (current >= spec->width)
                break;
            if (spec->width - current > SIZE_MAX - zero_padding)
                return FORMAT_RANGE_ERROR;
            zero_padding += spec->width - current;
        }
        if (leading_zeros > SIZE_MAX - zero_padding)
            return FORMAT_RANGE_ERROR;
        leading_zeros += zero_padding;
        padding = 0;
    } else {
        padding = spec->width > total_units ? spec->width - total_units : 0;
    }

    if (align == ALIGN_DEFAULT)
        align = ALIGN_RIGHT;
    if (align == ALIGN_LEFT)
        right = padding;
    else if (align == ALIGN_CENTER) {
        left = padding / 2;
        right = padding - left;
    } else if (align != ALIGN_INTERNAL) {
        left = padding;
    }

    error = write_repeated(stream, fill, left);
    if (error != FORMAT_OK)
        return error;
    error = write_all(stream, prefix, prefix_length);
    if (error != FORMAT_OK)
        return error;
    if (align == ALIGN_INTERNAL && !grouped_zero_padding) {
        error = write_repeated(stream, fill, padding);
        if (error != FORMAT_OK)
            return error;
    }
    error = write_locale_grouped_digits(stream, locale, leading_zeros,
                                        digits, digit_count);
    if (error != FORMAT_OK)
        return error;
    if (replace_decimal_point && suffix_length != 0 && suffix[0] == '.') {
        error = write_all(stream, locale->decimal_point,
                          locale->decimal_point_length);
        if (error != FORMAT_OK)
            return error;
        suffix++;
        suffix_length--;
    }
    error = write_all(stream, suffix, suffix_length);
    if (error != FORMAT_OK)
        return error;
    return write_repeated(stream, fill, right);
}
/** @brief Determine whether the current locale codeset is UTF-8 for automatic string-boundary selection. */

static int locale_uses_utf8(void)
{
#if defined(_WIN32)
    const char *name = setlocale(LC_CTYPE, NULL);
    const char *suffix;
    char normalized[16];
    size_t used = 0;
    if (name == NULL)
        return 0;
    suffix = strrchr(name, '.');
    if (suffix == NULL)
        return 0;
    ++suffix;
    while (*suffix != '\0' && *suffix != '@' && used + 1 < sizeof normalized) {
        unsigned char ch = (unsigned char)*suffix++;
        if (isalnum(ch))
            normalized[used++] = (char)toupper(ch);
    }
    normalized[used] = '\0';
    return strcmp(normalized, "UTF8") == 0 ||
           strcmp(normalized, "65001") == 0;
#else
    const char *name = nl_langinfo(CODESET);
    char normalized[16];
    size_t used = 0;
    if (name == NULL)
        return 0;
    while (*name != '\0' && used + 1 < sizeof normalized) {
        unsigned char ch = (unsigned char)*name++;
        if (isalnum(ch))
            normalized[used++] = (char)toupper(ch);
    }
    normalized[used] = '\0';
    return strcmp(normalized, "UTF8") == 0;
#endif
}
/** @brief Copy caller options or construct the default character-encoding options when none were supplied. */

void format_options_resolve(const format_options *input,
                            format_options *resolved)
{
    if (resolved == NULL)
        return;
    if (input == NULL) {
        resolved->encoding = FORMAT_ENCODING_AUTO;
        resolved->next_character = NULL;
        resolved->finish_character = NULL;
        resolved->context = NULL;
    } else {
        *resolved = *input;
    }
    if (resolved->encoding == FORMAT_ENCODING_AUTO)
        resolved->encoding = locale_uses_utf8() ? FORMAT_ENCODING_UTF8
                                                : FORMAT_ENCODING_BYTES;
}

static format_error utf8_next_character(
    const char *bytes, size_t remaining, size_t *consumed)
{
    unsigned char first = (unsigned char)bytes[0];
    size_t length, i;

    if (first <= 0x7f) {
        *consumed = 1;
        return FORMAT_OK;
    }
    if (first >= 0xc2 && first <= 0xdf)
        length = 2;
    else if (first >= 0xe0 && first <= 0xef)
        length = 3;
    else if (first >= 0xf0 && first <= 0xf4)
        length = 4;
    else
        return FORMAT_ENCODING_ERROR;
    if (remaining < length)
        return FORMAT_ENCODING_ERROR;
    for (i = 1; i < length; ++i) {
        unsigned char ch = (unsigned char)bytes[i];
        if (ch < 0x80 || ch > 0xbf)
            return FORMAT_ENCODING_ERROR;
    }
    if ((first == 0xe0 && (unsigned char)bytes[1] < 0xa0) ||
        (first == 0xed && (unsigned char)bytes[1] > 0x9f) ||
        (first == 0xf0 && (unsigned char)bytes[1] < 0x90) ||
        (first == 0xf4 && (unsigned char)bytes[1] > 0x8f))
        return FORMAT_ENCODING_ERROR;
    *consumed = length;
    return FORMAT_OK;
}
/** @brief Dispatch character-boundary measurement to byte, UTF-8, locale, or custom handling. */

static format_error next_character_length(
    const format_options *options, const char *bytes, size_t remaining,
    size_t *consumed, mbstate_t *state, wchar_t *decoded)
{
    size_t length;

    if (remaining == 0 || bytes == NULL || consumed == NULL || state == NULL)
        return FORMAT_ENCODING_ERROR;
    switch (options->encoding) {
    case FORMAT_ENCODING_BYTES:
        *consumed = 1;
        return FORMAT_OK;
    case FORMAT_ENCODING_UTF8:
        return utf8_next_character(bytes, remaining, consumed);
    case FORMAT_ENCODING_LOCALE:
        if (decoded != NULL)
            length = mbrtowc(decoded, bytes, remaining, state);
        else
            length = mbrlen(bytes, remaining, state);
        if (length == (size_t)-1 || length == (size_t)-2)
            return FORMAT_ENCODING_ERROR;
        *consumed = length == 0 ? 1 : length;
        return FORMAT_OK;
    case FORMAT_ENCODING_CUSTOM:
        if (options->next_character == NULL)
            return FORMAT_INVALID_SPEC;
        length = 0;
        {
            format_error error = options->next_character(
                bytes, remaining, &length, state, options->context);
            if (error != FORMAT_OK)
                return error;
        }
        if (length == 0 || length > remaining)
            return FORMAT_ENCODING_ERROR;
        *consumed = length;
        return FORMAT_OK;
    default:
        return FORMAT_INVALID_SPEC;
    }
}

static format_error count_character_units(
    const format_options *options, const char *bytes, size_t length,
    size_t *units)
{
    mbstate_t state;
    size_t offset = 0, count = 0;

    if (options == NULL || units == NULL || (length != 0 && bytes == NULL))
        return FORMAT_ENCODING_ERROR;
    memset(&state, 0, sizeof state);
    while (offset < length) {
        size_t consumed;
        format_error error = next_character_length(
            options, bytes + offset, length - offset, &consumed, &state, NULL);
        if (error != FORMAT_OK)
            return error;
        offset += consumed;
        if (count == SIZE_MAX)
            return FORMAT_RANGE_ERROR;
        ++count;
    }
    *units = count;
    return FORMAT_OK;
}
/** @brief Convert a wide character to its multibyte representation while preserving conversion-state error semantics. */

static size_t format_wcrtomb(
    char buffer[MB_LEN_MAX], wchar_t character, mbstate_t *state)
{
#if defined(_WIN32)
    size_t length;
    if (wcrtomb_s(&length, buffer, MB_LEN_MAX, character, state) != 0)
        return (size_t)-1;
    return length;
#else
    return wcrtomb(buffer, character, state);
#endif
}
/** @brief Prepare the shift-reset sequence required after emitting a stateful multibyte string. */

static format_error prepare_character_reset(
    const format_options *options, mbstate_t *state,
    char locale_reset[MB_LEN_MAX], sized_string *reset_sequence)
{
    reset_sequence->begin = NULL;
    reset_sequence->end = NULL;

    if (options->encoding == FORMAT_ENCODING_LOCALE) {
        size_t length = format_wcrtomb(locale_reset, L'\0', state);
        if (length == (size_t)-1)
            return FORMAT_ENCODING_ERROR;
        /* wcrtomb includes the terminating NUL in its return value. */
        reset_sequence->begin = locale_reset;
        reset_sequence->end = locale_reset + (length > 0 ? length - 1 : 0);
    } else if (options->encoding == FORMAT_ENCODING_CUSTOM &&
               options->finish_character != NULL) {
        format_error error = options->finish_character(
            state, reset_sequence, options->context);
        if (error != FORMAT_OK)
            return error;
        if (reset_sequence->begin == NULL || reset_sequence->end == NULL ||
            reset_sequence->end < reset_sequence->begin)
            return FORMAT_ENCODING_ERROR;
    }

    return FORMAT_OK;
}
/**
 * @brief Measure the prefix of a string that satisfies the precision limit.
 *
 * The function counts formatter character units, not terminal columns or
 * grapheme clusters. It also advances the encoding states needed to finish
 * the emitted prefix: locale mode uses a decode/re-encode state, while custom
 * mode retains the state produced by the boundary callback.
 *
 * @param value Input byte range.
 * @param spec Parsed field specification.
 * @param options Resolved character-encoding policy.
 * @param emit_length Receives the number of input bytes to emit.
 * @param characters Receives the number of character units in that prefix.
 * @param input_state Caller-owned state passed to every boundary callback.
 *                    Its address is preserved for the custom finalizer.
 * @param reset_state Receives the state to pass to
 *                    prepare_character_reset() for non-custom encodings.
 * @return FORMAT_OK on success, or an encoding/range error.
 */
static format_error measure_string_prefix(
    sized_string value, const parsed_spec *spec,
    const format_options *options, size_t *emit_length,
    size_t *characters, mbstate_t *input_state,
    mbstate_t *reset_state)
{
    size_t length, offset = 0, count = 0;
    mbstate_t output_state;

    if (value.begin == NULL || value.end == NULL || value.end < value.begin)
        return FORMAT_RANGE_ERROR;

    length = (size_t)(value.end - value.begin);
    memset(input_state, 0, sizeof *input_state);
    memset(&output_state, 0, sizeof output_state);

    /*
     * Stateful encodings must be traversed even without width or precision,
     * so the final shift state can be reset before subsequent output. UTF-8
     * is also validated whenever the complete string is emitted.
     */
    if (spec->has_precision || spec->width != 0 ||
        options->encoding == FORMAT_ENCODING_UTF8 ||
        options->encoding == FORMAT_ENCODING_LOCALE ||
        (options->encoding == FORMAT_ENCODING_CUSTOM &&
         options->finish_character != NULL)) {
        while (offset < length &&
               (!spec->has_precision || count < spec->precision)) {
            size_t consumed;
            wchar_t decoded = 0;
            format_error error = next_character_length(
                options, value.begin + offset, length - offset, &consumed,
                input_state,
                options->encoding == FORMAT_ENCODING_LOCALE ? &decoded : NULL);

            if (error != FORMAT_OK)
                return error;

            if (options->encoding == FORMAT_ENCODING_LOCALE) {
                char encoded[MB_LEN_MAX];
                if (format_wcrtomb(encoded, decoded, &output_state) ==
                    (size_t)-1)
                    return FORMAT_ENCODING_ERROR;
            }

            offset += consumed;
            ++count;
        }
    } else {
        offset = length;
        count = length;
    }

    *emit_length = offset;
    *characters = count;
    *reset_state = options->encoding == FORMAT_ENCODING_LOCALE
                       ? output_state
                       : *input_state;
    return FORMAT_OK;
}

/**
 * @brief Format a sized string with character-aware precision and alignment.
 *
 * The selected prefix is emitted as its original bytes. For stateful
 * encodings, the required shift-reset sequence is emitted immediately after
 * that prefix and before any right-side fill.
 */
static format_error format_string(format_stream *stream, sized_string value,
                                  const parsed_spec *spec,
                                  const format_options *options)
{
    size_t emit_length, characters, padding;
    size_t left = 0, right = 0;
    alignment align = spec->align;
    mbstate_t input_state;
    mbstate_t reset_state;
    char locale_reset[MB_LEN_MAX];
    sized_string reset_sequence;
    format_error error;

    error = measure_string_prefix(value, spec, options, &emit_length,
                                  &characters, &input_state, &reset_state);
    if (error != FORMAT_OK)
        return error;

    error = prepare_character_reset(
        options,
        options->encoding == FORMAT_ENCODING_CUSTOM
            ? &input_state
            : &reset_state,
        locale_reset, &reset_sequence);
    if (error != FORMAT_OK)
        return error;

    padding = spec->width > characters ? spec->width - characters : 0;
    if (align == ALIGN_DEFAULT)
        align = ALIGN_LEFT;
    if (align == ALIGN_LEFT)
        right = padding;
    else if (align == ALIGN_CENTER) {
        left = padding / 2;
        right = padding - left;
    } else {
        left = padding;
    }

    error = write_repeated(stream, spec->fill, left);
    if (error != FORMAT_OK)
        return error;
    error = write_all(stream, value.begin, emit_length);
    if (error != FORMAT_OK)
        return error;
    if (reset_sequence.begin != NULL) {
        error = write_all(stream, reset_sequence.begin,
                          (size_t)(reset_sequence.end - reset_sequence.begin));
        if (error != FORMAT_OK)
            return error;
    }
    return write_repeated(stream, spec->fill, right);
}
/** @brief Format a single-byte character argument using the parsed field specification. */

static format_error format_character(format_stream *stream,
                                     unsigned char character,
                                     const parsed_spec *spec)
{
    char body = (char)character;

    if ((spec->type != '\0' && spec->type != 'c') ||
        spec->sign != '-' || spec->alternate || spec->zero ||
        spec->grouping != '\0' || spec->has_precision ||
        spec->align == ALIGN_INTERNAL)
        return FORMAT_TYPE_MISMATCH;
    return emit_field(stream, "", 0, &body, 1, spec, 0);
}
/** @brief Convert and format a signed or unsigned integer according to the selected presentation and field options. */

static format_error format_integer(format_stream *stream,
                                   const format_argument *argument,
                                   const parsed_spec *spec,
                                   const format_locale_context *locale,
                                   const format_options *options)
{
    char reversed[sizeof(uintmax_t) * CHAR_BIT + 1];
    char body[sizeof(uintmax_t) * CHAR_BIT + 1];
    char prefix[3];
    size_t digits, prefix_length = 0, precision_zeros = 0, i;
    uintmax_t magnitude;
    unsigned int base = 10;
    char type = spec->type;
    int negative = 0, uppercase = 0;
    int is_signed = argument->type == FORMAT_ARGUMENT_SIGNED_INTEGER;

    int locale_mode = type == 'n';

    if (type == '\0') type = 'd';
    if (type == 'c') {
        unsigned char c;
        if (spec->sign != '-' || spec->alternate || spec->zero ||
            spec->grouping != '\0' || spec->has_precision ||
            spec->align == ALIGN_INTERNAL)
            return FORMAT_TYPE_MISMATCH;
        if (is_signed) {
            intmax_t v = argument->value.signed_integer;
            if (v < 0 || (uintmax_t)v > UCHAR_MAX)
                return FORMAT_RANGE_ERROR;
            c = (unsigned char)v;
        } else {
            uintmax_t v = argument->value.unsigned_integer;
            if (v > UCHAR_MAX) return FORMAT_RANGE_ERROR;
            c = (unsigned char)v;
        }
        body[0] = (char)c;
        return emit_field(stream, "", 0, body, 1, spec, 0);
    }

    switch (type) {
    case 'b': base = 2; break;
    case 'o': base = 8; break;
    case 'd': case 'n': base = 10; break;
    case 'x': base = 16; break;
    case 'X': base = 16; uppercase = 1; break;
    default: return FORMAT_TYPE_MISMATCH;
    }
    if (locale_mode && spec->grouping != '\0')
        return FORMAT_TYPE_MISMATCH;
    if (spec->grouping == ',' && base != 10)
        return FORMAT_TYPE_MISMATCH;

    if (is_signed) {
        intmax_t value = argument->value.signed_integer;
        if (value < 0) {
            negative = 1;
            magnitude = (uintmax_t)(-(value + 1)) + 1;
        } else {
            magnitude = (uintmax_t)value;
        }
    } else {
        magnitude = argument->value.unsigned_integer;
    }

    digits = unsigned_digits(magnitude, base, uppercase, reversed);
    if (spec->has_precision && spec->precision == 0 && magnitude == 0)
        digits = 0;
    for (i = 0; i < digits; ++i)
        body[i] = reversed[digits - i - 1];
    if (spec->has_precision && spec->precision > digits)
        precision_zeros = spec->precision - digits;

    if (negative)
        prefix[prefix_length++] = '-';
    else if (spec->sign == '+')
        prefix[prefix_length++] = '+';
    else if (spec->sign == ' ')
        prefix[prefix_length++] = ' ';

    if (spec->alternate && base != 10) {
        prefix[prefix_length++] = '0';
        prefix[prefix_length++] = base == 2 ? (uppercase ? 'B' : 'b')
                              : base == 8 ? 'o'
                              : (uppercase ? 'X' : 'x');
    }
    if (locale_mode)
        return emit_locale_numeric(stream, prefix, prefix_length,
                                    precision_zeros, body, digits,
                                    "", 0, 0, locale, options, spec,
                                    !spec->has_precision);
    return emit_integer_field(stream, prefix, prefix_length,
                              precision_zeros, body, digits, spec, base);
}
/** @brief Format an object pointer using the library's hexadecimal pointer representation. */

static format_error format_pointer(format_stream *stream,
                                   const format_argument *argument,
                                   const parsed_spec *spec)
{
#ifdef UINTPTR_MAX
    char digits[sizeof(uintptr_t) * CHAR_BIT + 1];
    char prefix[2] = { '0', 'x' };
    size_t digit_count;
    uintptr_t value;

    if ((spec->type != '\0' && spec->type != 'p') ||
        spec->sign != '-' || spec->alternate || spec->grouping != '\0' ||
        spec->has_precision)
        return FORMAT_TYPE_MISMATCH;

    value = (uintptr_t)argument->value.pointer;
    digit_count = unsigned_digits((uintmax_t)value, 16, 0, digits);

    {
        char body[sizeof digits];
        size_t i;
        for (i = 0; i < digit_count; ++i)
            body[i] = digits[digit_count - i - 1];
        return emit_field(stream, prefix, sizeof prefix, body, digit_count,
                          spec, 1);
    }
#else
    (void)stream;
    (void)argument;
    (void)spec;
    return FORMAT_RANGE_ERROR;
#endif
}
/** @brief Insert grouping separators into the integral portion of a converted floating-point representation and emit the field. */

static format_error emit_grouped_float(format_stream *stream,
                                         const char *prefix,
                                         size_t prefix_length,
                                         const char *body,
                                         size_t body_length,
                                         size_t integral_length,
                                         const parsed_spec *spec)
{
    size_t separators = grouping_separators(integral_length, 3);
    size_t total, padding, left = 0, right = 0;
    size_t zero_padding = 0;
    alignment align = spec->align;
    sized_string fill = spec->fill;
    format_error error;
    int grouped_zero_padding = 0;

    if (body_length > SIZE_MAX - separators)
        return FORMAT_RANGE_ERROR;
    total = body_length + separators;
    if (prefix_length > SIZE_MAX - total)
        return FORMAT_RANGE_ERROR;
    total += prefix_length;

    if (align == ALIGN_DEFAULT)
        align = ALIGN_RIGHT;
    if (spec->zero && spec->align == ALIGN_DEFAULT) {
        grouped_zero_padding = 1;
        fill.begin = "0";
        fill.end = fill.begin + 1;
        zero_padding = spec->width > total ? spec->width - total : 0;
        for (;;) {
            size_t digits, extra_separators, current;
            if (integral_length > SIZE_MAX - zero_padding)
                return FORMAT_RANGE_ERROR;
            digits = integral_length + zero_padding;
            extra_separators = grouping_separators(digits, 3);
            if (body_length > SIZE_MAX - zero_padding)
                return FORMAT_RANGE_ERROR;
            current = body_length + zero_padding;
            if (extra_separators > SIZE_MAX - current)
                return FORMAT_RANGE_ERROR;
            current += extra_separators;
            if (prefix_length > SIZE_MAX - current)
                return FORMAT_RANGE_ERROR;
            current += prefix_length;
            if (current < spec->width) {
                if (spec->width - current > SIZE_MAX - zero_padding)
                    return FORMAT_RANGE_ERROR;
                zero_padding += spec->width - current;
                continue;
            }
            if (zero_padding != 0) {
                size_t previous_digits = digits - 1;
                size_t previous_separators =
                    grouping_separators(previous_digits, 3);
                size_t previous = body_length + zero_padding - 1;
                if (previous_separators > SIZE_MAX - previous)
                    return FORMAT_RANGE_ERROR;
                previous += previous_separators;
                if (prefix_length > SIZE_MAX - previous)
                    return FORMAT_RANGE_ERROR;
                previous += prefix_length;
                if (previous >= spec->width) {
                    --zero_padding;
                    continue;
                }
            }
            break;
        }
        padding = 0;
    } else {
        padding = spec->width > total ? spec->width - total : 0;
    }

    if (align == ALIGN_LEFT)
        right = padding;
    else if (align == ALIGN_CENTER) {
        left = padding / 2;
        right = padding - left;
    } else if (align != ALIGN_INTERNAL) {
        left = padding;
    }

    error = write_repeated(stream, fill, left);
    if (error != FORMAT_OK)
        return error;
    error = write_all(stream, prefix, prefix_length);
    if (error != FORMAT_OK)
        return error;
    if (align == ALIGN_INTERNAL && !grouped_zero_padding) {
        error = write_repeated(stream, fill, padding);
        if (error != FORMAT_OK)
            return error;
    }
    error = write_grouped_digits(stream, zero_padding, body,
                                 integral_length, spec->grouping, 3);
    if (error != FORMAT_OK)
        return error;
    error = write_all(stream, body + integral_length,
                      body_length - integral_length);
    if (error != FORMAT_OK)
        return error;
    return write_repeated(stream, fill, right);
}

#define FORMAT_FLOAT_BUFFER_SIZE 8192
/** @brief Check whether the significant digits of a converted floating-point value are all zero. */

static int float_mantissa_is_zero(const char *text, size_t length)
{
    size_t i;
    int saw_digit = 0;

    for (i = 0; i < length; ++i) {
        if (text[i] == 'e' || text[i] == 'E')
            break;
        if (text[i] >= '0' && text[i] <= '9') {
            saw_digit = 1;
            if (text[i] != '0')
                return 0;
        }
    }
    return saw_digit;
}
/** @brief Convert and format a floating-point argument, applying precision, presentation, sign, grouping, and field layout. */

static format_error format_float(format_stream *stream,
                                 const format_argument *argument,
                                 const parsed_spec *spec,
                                 const format_locale_context *locale,
                                 const format_options *options)
{
    char buffer[FORMAT_FLOAT_BUFFER_SIZE];
    char format_text[8];
    char prefix[1];
    const char *body = buffer;
    size_t format_length = 0, body_length;
    size_t precision;
    int locale_mode = spec->type == 'n';
    char conversion = (spec->type == '\0' || locale_mode) ? 'g' : spec->type;
    int result;
    long double value = argument->value.floating;

    if (conversion == '%') {
        value *= 100.0L;
        conversion = 'f';
    }

    if (spec->has_precision)
        precision = spec->precision;
    else
        precision = 6;

    /* printf takes precision as int, and the intermediate output is bounded. */
    if (precision > (size_t)INT_MAX ||
        precision >= FORMAT_FLOAT_BUFFER_SIZE)
        return FORMAT_RANGE_ERROR;

    format_text[format_length++] = '%';
    if (spec->alternate)
        format_text[format_length++] = '#';
    if (spec->sign == '+' || spec->sign == ' ')
        format_text[format_length++] = spec->sign;
    format_text[format_length++] = '.';
    format_text[format_length++] = '*';
    format_text[format_length++] = 'L';
    format_text[format_length++] = conversion;
    format_text[format_length] = '\0';

    result = format_snprintf_c_locale(buffer, sizeof buffer, format_text,
                                      (int)precision, value);
    if (result == -2)
        return FORMAT_LOCALE_ERROR;
    if (result < 0 || (size_t)result >= sizeof buffer)
        return FORMAT_RANGE_ERROR;

    body_length = (size_t)result;
    if (spec->z && body_length > 1 && buffer[0] == '-' &&
        float_mantissa_is_zero(buffer + 1, body_length - 1)) {
        if (spec->sign == '+' || spec->sign == ' ') {
            buffer[0] = spec->sign;
        } else {
            memmove(buffer, buffer + 1, body_length);
            --result;
            --body_length;
        }
    }
    if (body_length != 0 &&
        (buffer[0] == '-' || buffer[0] == '+' || buffer[0] == ' ')) {
        prefix[0] = buffer[0];
        ++body;
        --body_length;
    }

    if (spec->type == '%') {
        if ((size_t)(body - buffer) + body_length + 1 >= sizeof buffer)
            return FORMAT_RANGE_ERROR;
        buffer[(size_t)(body - buffer) + body_length] = '%';
        ++body_length;
    }

    if (locale_mode) {
        size_t integral_length = 0;
        if (spec->grouping != '\0')
            return FORMAT_TYPE_MISMATCH;
        while (integral_length < body_length &&
               body[integral_length] >= '0' &&
               body[integral_length] <= '9')
            ++integral_length;
        if (integral_length != 0)
            return emit_locale_numeric(
                stream, body == buffer ? "" : prefix,
                body == buffer ? 0 : 1, 0, body, integral_length,
                body + integral_length, body_length - integral_length, 1,
                locale, options, spec, 1);
    }

    if (spec->grouping != '\0') {
        size_t integral_length = 0;
        while (integral_length < body_length &&
               body[integral_length] >= '0' &&
               body[integral_length] <= '9')
            ++integral_length;
        if (integral_length != 0)
            return emit_grouped_float(stream,
                                      body == buffer ? "" : prefix,
                                      body == buffer ? 0 : 1,
                                      body, body_length, integral_length,
                                      spec);
    }

    return emit_field(stream, body == buffer ? "" : prefix,
                      body == buffer ? 0 : 1, body, body_length, spec, 1);
}
/** @brief Format one tagged argument using an explicit locale context and character-encoding options. */

format_error en_em_format_one_argument_with_options(
    format_stream *stream, sized_string format_spec,
    const format_argument *argument, const format_locale_context *locale,
    const format_options *options)
{
    parsed_spec spec;
    format_error error;
    format_options resolved_options;

    if (stream == NULL || stream->write == NULL || argument == NULL)
        return FORMAT_IO_ERROR;
    if (locale == NULL)
        return FORMAT_LOCALE_ERROR;
    format_options_resolve(options, &resolved_options);
    if (resolved_options.encoding < FORMAT_ENCODING_BYTES ||
        resolved_options.encoding > FORMAT_ENCODING_CUSTOM)
        return FORMAT_INVALID_SPEC;
    if (resolved_options.encoding == FORMAT_ENCODING_CUSTOM &&
        resolved_options.next_character == NULL)
        return FORMAT_INVALID_SPEC;
    error = parse_spec(format_spec, &spec, &resolved_options);
    if (error != FORMAT_OK)
        return error;
    if (spec.type != '\0' && !is_known_type(spec.type))
        return FORMAT_INVALID_SPEC;
    if (spec.z && argument->type != FORMAT_ARGUMENT_FLOAT)
        return FORMAT_TYPE_MISMATCH;

    switch (argument->type) {
    case FORMAT_ARGUMENT_STRING:
        if (spec.type != '\0' && spec.type != 's')
            return FORMAT_TYPE_MISMATCH;
        if (spec.sign != '-' || spec.alternate || spec.zero ||
            spec.grouping != '\0' || spec.align == ALIGN_INTERNAL)
            return FORMAT_TYPE_MISMATCH;
        return format_string(stream, argument->value.string, &spec, &resolved_options);
    case FORMAT_ARGUMENT_CHARACTER:
        return format_character(stream, argument->value.character, &spec);
    case FORMAT_ARGUMENT_SIGNED_INTEGER:
    case FORMAT_ARGUMENT_UNSIGNED_INTEGER:
        return format_integer(stream, argument, &spec, locale, &resolved_options);
    case FORMAT_ARGUMENT_FLOAT:
        if (spec.type != '\0' && spec.type != 'e' && spec.type != 'E' &&
            spec.type != 'f' && spec.type != 'F' && spec.type != 'g' &&
            spec.type != 'G' && spec.type != '%' && spec.type != 'n')
            return FORMAT_TYPE_MISMATCH;
        return format_float(stream, argument, &spec, locale, &resolved_options);
    case FORMAT_ARGUMENT_POINTER:
        return format_pointer(stream, argument, &spec);
    default:
        return FORMAT_TYPE_MISMATCH;
    }
}
/** @brief Format one tagged argument using a supplied locale snapshot and default character-encoding options. */

format_error en_em_format_one_argument_with_locale(
    format_stream *stream, sized_string format_spec,
    const format_argument *argument, const format_locale_context *locale)
{
    return en_em_format_one_argument_with_options(stream, format_spec,
                                                   argument, locale, NULL);
}
/** @brief Format one tagged argument using the default locale snapshot and encoding options. */

format_error en_em_format_one_argument(format_stream *stream,
                                       sized_string format_spec,
                                       const format_argument *argument)
{
    format_locale_context locale;
    format_error error;

    if (stream == NULL || stream->write == NULL || argument == NULL)
        return FORMAT_IO_ERROR;
    error = format_locale_context_init(&locale);
    if (error != FORMAT_OK)
        return error;
    error = en_em_format_one_argument_with_options(stream, format_spec,
                                                   argument, &locale, NULL);
    format_locale_context_destroy(&locale);
    return error;
}
