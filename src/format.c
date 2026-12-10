#include "internal.h"
#include "float_locale.h"

#include <limits.h>
#include <stdint.h>

typedef enum alignment {
    ALIGN_DEFAULT,
    ALIGN_LEFT,
    ALIGN_RIGHT,
    ALIGN_CENTER,
    ALIGN_INTERNAL
} alignment;

typedef struct parsed_spec {
    unsigned char fill;
    alignment align;
    char sign;
    int alternate;
    int zero;
    size_t width;
    int has_precision;
    size_t precision;
    char type;
} parsed_spec;

static int is_digit(unsigned char c)
{
    return c >= (unsigned char)'0' && c <= (unsigned char)'9';
}

static int is_known_type(char type)
{
    switch (type) {
    case 'b': case 'c': case 'd': case 'e': case 'E':
    case 'f': case 'F': case 'g': case 'G': case 'o':
    case 's': case 'x': case 'X': case '%': case 'p':
        return 1;
    default:
        return 0;
    }
}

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

static format_error parse_spec(sized_string spec, parsed_spec *out)
{
    size_t length, i = 0;
    format_error error;

    if (spec.begin == NULL || spec.end == NULL)
        return FORMAT_INVALID_SPEC;
    if (spec.end < spec.begin)
        return FORMAT_INVALID_SPEC;
    length = (size_t)(spec.end - spec.begin);

    out->fill = (unsigned char)' ';
    out->align = ALIGN_DEFAULT;
    out->sign = '-';
    out->alternate = 0;
    out->zero = 0;
    out->width = 0;
    out->has_precision = 0;
    out->precision = 0;
    out->type = '\0';

    if (i + 1 < length &&
        (spec.begin[i + 1] == '<' || spec.begin[i + 1] == '>' ||
         spec.begin[i + 1] == '^' || spec.begin[i + 1] == '=')) {
        out->fill = (unsigned char)spec.begin[i++];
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

static format_error emit_field(format_stream *stream, const char *prefix,
                               size_t prefix_length, const char *body,
                               size_t body_length, const parsed_spec *spec,
                               int numeric)
{
    size_t total = prefix_length + body_length;
    size_t padding = spec->width > total ? spec->width - total : 0;
    alignment align = spec->align;
    char fill = (char)spec->fill;
    format_error error;
    size_t left = 0, right = 0;

    if (align == ALIGN_DEFAULT)
        align = numeric ? ALIGN_RIGHT : ALIGN_LEFT;
    if (spec->zero && numeric && spec->align == ALIGN_DEFAULT) {
        align = ALIGN_INTERNAL;
        fill = '0';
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
        error = write_all(stream, &fill, 1);
        if (error != FORMAT_OK) return error;
    }
    if (prefix_length != 0) {
        error = write_all(stream, prefix, prefix_length);
        if (error != FORMAT_OK) return error;
    }
    if (align == ALIGN_INTERNAL) {
        while (padding-- > 0) {
            error = write_all(stream, &fill, 1);
            if (error != FORMAT_OK) return error;
        }
    }
    error = write_all(stream, body, body_length);
    if (error != FORMAT_OK) return error;
    while (right-- > 0) {
        error = write_all(stream, &fill, 1);
        if (error != FORMAT_OK) return error;
    }
    return FORMAT_OK;
}

static format_error write_repeated(format_stream *stream, char byte,
                                     size_t count)
{
    char buffer[32];
    size_t chunk, i;
    format_error error;

    for (i = 0; i < sizeof buffer; ++i)
        buffer[i] = byte;
    while (count != 0) {
        chunk = count < sizeof buffer ? count : sizeof buffer;
        error = write_all(stream, buffer, chunk);
        if (error != FORMAT_OK)
            return error;
        count -= chunk;
    }
    return FORMAT_OK;
}

static format_error emit_integer_field(format_stream *stream,
                                       const char *prefix,
                                       size_t prefix_length,
                                       size_t precision_zeros,
                                       const char *digits,
                                       size_t digit_count,
                                       const parsed_spec *spec)
{
    size_t total, padding, left = 0, right = 0;
    alignment align = spec->align;
    char fill = (char)spec->fill;
    format_error error;

    if (precision_zeros > SIZE_MAX - digit_count)
        return FORMAT_RANGE_ERROR;
    total = precision_zeros + digit_count;
    if (prefix_length > SIZE_MAX - total)
        return FORMAT_RANGE_ERROR;
    total += prefix_length;
    padding = spec->width > total ? spec->width - total : 0;

    if (align == ALIGN_DEFAULT)
        align = ALIGN_RIGHT;
    if (spec->zero && !spec->has_precision &&
        spec->align == ALIGN_DEFAULT) {
        align = ALIGN_INTERNAL;
        fill = '0';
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
    if (align == ALIGN_INTERNAL) {
        error = write_repeated(stream, fill, padding);
        if (error != FORMAT_OK)
            return error;
    }
    error = write_repeated(stream, '0', precision_zeros);
    if (error != FORMAT_OK)
        return error;
    error = write_all(stream, digits, digit_count);
    if (error != FORMAT_OK)
        return error;
    return write_repeated(stream, fill, right);
}

static format_error format_string(format_stream *stream, sized_string value,
                                  const parsed_spec *spec)
{
    size_t length, emit_length;
    if (value.begin == NULL || value.end == NULL || value.end < value.begin)
        return FORMAT_RANGE_ERROR;
    length = (size_t)(value.end - value.begin);
    emit_length = length;
    if (spec->has_precision && spec->precision < emit_length)
        emit_length = spec->precision;
    return emit_field(stream, "", 0, value.begin, emit_length, spec, 0);
}

static format_error format_character(format_stream *stream,
                                     unsigned char character,
                                     const parsed_spec *spec)
{
    char body = (char)character;

    if ((spec->type != '\0' && spec->type != 'c') ||
        spec->sign != '-' || spec->alternate || spec->zero ||
        spec->has_precision || spec->align == ALIGN_INTERNAL)
        return FORMAT_TYPE_MISMATCH;
    return emit_field(stream, "", 0, &body, 1, spec, 0);
}

static format_error format_integer(format_stream *stream,
                                   const format_argument *argument,
                                   const parsed_spec *spec)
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

    if (type == '\0') type = 'd';
    if (type == 'c') {
        unsigned char c;
        if (spec->sign != '-' || spec->alternate || spec->zero ||
            spec->has_precision || spec->align == ALIGN_INTERNAL)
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
    case 'd': base = 10; break;
    case 'x': base = 16; break;
    case 'X': base = 16; uppercase = 1; break;
    default: return FORMAT_TYPE_MISMATCH;
    }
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
    return emit_integer_field(stream, prefix, prefix_length,
                              precision_zeros, body, digits, spec);
}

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
        spec->sign != '-' || spec->alternate || spec->has_precision)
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

#define FORMAT_FLOAT_BUFFER_SIZE 8192

static format_error format_float(format_stream *stream,
                                 const format_argument *argument,
                                 const parsed_spec *spec)
{
    char buffer[FORMAT_FLOAT_BUFFER_SIZE];
    char format_text[8];
    char prefix[1];
    const char *body = buffer;
    size_t format_length = 0, body_length;
    size_t precision;
    char conversion = spec->type == '\0' ? 'g' : spec->type;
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

    return emit_field(stream, body == buffer ? "" : prefix,
                      body == buffer ? 0 : 1, body, body_length, spec, 1);
}

format_error en_em_format_one_argument(format_stream *stream, sized_string format_spec,
                    const format_argument *argument)
{
    parsed_spec spec;
    format_error error;

    if (stream == NULL || stream->write == NULL || argument == NULL)
        return FORMAT_IO_ERROR;
    error = parse_spec(format_spec, &spec);
    if (error != FORMAT_OK)
        return error;
    if (spec.type != '\0' && !is_known_type(spec.type))
        return FORMAT_INVALID_SPEC;

    switch (argument->type) {
    case FORMAT_ARGUMENT_STRING:
        if (spec.type != '\0' && spec.type != 's')
            return FORMAT_TYPE_MISMATCH;
        if (spec.sign != '-' || spec.alternate || spec.zero ||
            spec.align == ALIGN_INTERNAL)
            return FORMAT_TYPE_MISMATCH;
        return format_string(stream, argument->value.string, &spec);
    case FORMAT_ARGUMENT_CHARACTER:
        return format_character(stream, argument->value.character, &spec);
    case FORMAT_ARGUMENT_SIGNED_INTEGER:
    case FORMAT_ARGUMENT_UNSIGNED_INTEGER:
        return format_integer(stream, argument, &spec);
    case FORMAT_ARGUMENT_FLOAT:
        if (spec.type != '\0' && spec.type != 'e' && spec.type != 'E' &&
            spec.type != 'f' && spec.type != 'F' && spec.type != 'g' &&
            spec.type != 'G' && spec.type != '%')
            return FORMAT_TYPE_MISMATCH;
        return format_float(stream, argument, &spec);
    case FORMAT_ARGUMENT_POINTER:
        return format_pointer(stream, argument, &spec);
    default:
        return FORMAT_TYPE_MISMATCH;
    }
}
