/**
 * @file print.c
 * @brief Replacement-field interpolation and public output backends.
 */

#include "format/print.h"
#include "internal.h"
#include <limits.h>
#include <string.h>

typedef struct counting_stream {
    format_stream *destination;
    size_t count;
    int range_error;
} counting_stream;
/** @brief Count bytes accepted by an underlying stream while forwarding the write request. */

static size_t counting_write(void *data, const char *bytes, size_t length)
{
    counting_stream *c = (counting_stream *)data;
    size_t n;
    if (length > (size_t)INT_MAX - c->count) {
        c->range_error = 1;
        return SIZE_MAX;
    }
    n = c->destination->write(c->destination->data, bytes, length);
    if (n == SIZE_MAX || n == 0 || n > length) return SIZE_MAX;
    c->count += n;
    return n;
}
/** @brief Format one argument and report the number of output bytes, including partial output on failure. */

format_error format_counted(format_stream *stream, sized_string spec,
                            const format_argument *argument, size_t *written)
{
    counting_stream c;
    format_stream wrapper;
    format_error e;
    format_locale_context locale;
    if (!written || !stream || !stream->write) return FORMAT_IO_ERROR;
    *written = 0;
    c.destination = stream; c.count = 0; c.range_error = 0;
    wrapper.data = &c; wrapper.write = counting_write;
    e = format_locale_context_init(&locale);
    if (e != FORMAT_OK) return e;
    e = en_em_format_one_argument_with_locale(&wrapper, spec, argument,
                                              &locale);
    format_locale_context_destroy(&locale);
    *written = c.count;
    return c.range_error ? FORMAT_RANGE_ERROR : e;
}
/** @brief Write a literal byte range through the stream abstraction. */

static format_error emit(format_stream *s, const char *p, size_t n)
{
    size_t off = 0;
    while (off < n) {
        size_t used = s->write(s->data, p + off, n - off);
        if (used == SIZE_MAX || used == 0 || used > n - off)
            return FORMAT_IO_ERROR;
        off += used;
    }
    return FORMAT_OK;
}
/**
 * @brief Selects how replacement fields address the argument array.
 */
typedef enum indexing_mode {
    INDEXING_UNSET,
    INDEXING_AUTOMATIC,
    INDEXING_EXPLICIT
} indexing_mode;

/**
 * @brief Parsed replacement-field data ready for argument formatting.
 */
typedef struct replacement_field {
    size_t argument_index;
    sized_string format_spec;
} replacement_field;

/**
 * @brief Parse one replacement field and resolve its argument index.
 *
 * @param text Complete NUL-terminated interpolation string.
 * @param length Byte length of @p text.
 * @param position In/out cursor; initially points just after '{' and is
 *                 advanced to the byte following the matching '}'.
 * @param automatic_index In/out index used by automatic fields.
 * @param mode In/out indexing mode; explicit and automatic fields may not mix.
 * @param argc Number of available arguments.
 * @param field Receives the resolved argument index and bounded format spec.
 * @return FORMAT_OK, FORMAT_INVALID_SPEC, FORMAT_RANGE_ERROR, or
 *         FORMAT_MISSING_ARGUMENT.
 */
static format_error parse_replacement_field(
    const char *text, size_t length, size_t *position,
    size_t *automatic_index, indexing_mode *mode, size_t argc,
    replacement_field *field)
{
    size_t start = *position;
    size_t end, spec_start, argument_index = 0;
    int explicit_index = 0;

    while (*position < length && text[*position] != '}') {
        if (text[*position] == '{')
            return FORMAT_INVALID_SPEC;
        ++*position;
    }
    if (*position == length)
        return FORMAT_INVALID_SPEC;

    end = (*position)++;
    spec_start = start;
    while (spec_start < end && text[spec_start] >= '0' &&
           text[spec_start] <= '9') {
        unsigned int digit = (unsigned int)(text[spec_start] - '0');
        if (argument_index > (SIZE_MAX - digit) / 10)
            return FORMAT_RANGE_ERROR;
        argument_index = argument_index * 10 + digit;
        explicit_index = 1;
        ++spec_start;
    }

    if (spec_start < end && text[spec_start] == ':') {
        ++spec_start;
    } else if (spec_start != end) {
        return FORMAT_INVALID_SPEC;
    }

    if (explicit_index) {
        if (*mode == INDEXING_AUTOMATIC)
            return FORMAT_INVALID_SPEC;
        *mode = INDEXING_EXPLICIT;
    } else {
        if (*mode == INDEXING_EXPLICIT)
            return FORMAT_INVALID_SPEC;
        *mode = INDEXING_AUTOMATIC;
        argument_index = (*automatic_index)++;
    }

    if (argument_index >= argc)
        return FORMAT_MISSING_ARGUMENT;

    field->argument_index = argument_index;
    field->format_spec.begin = text + spec_start;
    field->format_spec.end = text + end;
    return FORMAT_OK;
}

/**
 * @brief Interpolate replacement fields and emit literal text.
 *
 * This routine handles the outer scan and output accounting. Parsing a
 * replacement field, including positional-index rules, is delegated to
 * parse_replacement_field(); argument conversion is delegated to the
 * single-argument formatter.
 */
format_error fmt_print_interpolate_with_options(
    format_stream *stream, const char *text, size_t argc,
    const format_argument *argv, const format_options *options,
    size_t *written)
{
    counting_stream c;
    format_stream out;
    size_t i = 0, len, auto_index = 0;
    indexing_mode mode = INDEXING_UNSET;
    format_error e = FORMAT_OK;
    format_locale_context locale;
    format_options resolved_options;

    if (!written || !stream || !stream->write || !text ||
        (argc && !argv)) return FORMAT_INVALID_SPEC;
    if (argc > 64) return FORMAT_RANGE_ERROR;
    *written = 0;
    format_options_resolve(options, &resolved_options);
    if (resolved_options.encoding < FORMAT_ENCODING_BYTES ||
        resolved_options.encoding > FORMAT_ENCODING_CUSTOM)
        return FORMAT_INVALID_SPEC;
    if (resolved_options.encoding == FORMAT_ENCODING_CUSTOM &&
        resolved_options.next_character == NULL)
        return FORMAT_INVALID_SPEC;
    e = format_locale_context_init(&locale);
    if (e != FORMAT_OK) return e;
    c.destination = stream; c.count = 0; c.range_error = 0;
    out.data = &c; out.write = counting_write;
    len = strlen(text);

    while (i < len) {
        size_t start = i;
        while (i < len && text[i] != '{' && text[i] != '}') ++i;
        if (i > start) {
            e = emit(&out, text + start, i - start);
            if (e != FORMAT_OK) break;
        }
        if (i == len) break;
        if (text[i] == '{' && i + 1 < len && text[i + 1] == '{') {
            e = emit(&out, "{", 1); i += 2;
            if (e != FORMAT_OK) break;
            continue;
        }
        if (text[i] == '}' && i + 1 < len && text[i + 1] == '}') {
            e = emit(&out, "}", 1); i += 2;
            if (e != FORMAT_OK) break;
            continue;
        }
        if (text[i] == '}') { e = FORMAT_INVALID_SPEC; break; }

        {
            replacement_field field;
            ++i;
            e = parse_replacement_field(text, len, &i, &auto_index,
                                        &mode, argc, &field);
            if (e != FORMAT_OK)
                break;
            e = en_em_format_one_argument_with_options(
                &out, field.format_spec, &argv[field.argument_index],
                &locale, &resolved_options);
            if (e != FORMAT_OK)
                break;
        }
    }
    format_locale_context_destroy(&locale);
    *written = c.count;
    return c.range_error ? FORMAT_RANGE_ERROR : e;
}
/** @brief Interpolate replacement fields using the default formatting options. */

format_error fmt_print_interpolate(format_stream *stream, const char *text,
                                   size_t argc, const format_argument *argv,
                                   size_t *written)
{
    return fmt_print_interpolate_with_options(stream, text, argc, argv,
                                              NULL, written);
}

typedef struct file_sink { FILE *file; } file_sink;
/** @brief Adapt fwrite to the format_stream callback contract. */
static size_t file_write(void *data, const char *p, size_t n)
{
    file_sink *s = (file_sink *)data;
    size_t used = fwrite(p, 1, n, s->file);
    return used == 0 && ferror(s->file) ? SIZE_MAX : used;
}

typedef struct buffer_sink { char *p; size_t cap, copied; } buffer_sink;
/** @brief Adapt a bounded destination buffer to the format_stream callback contract while preserving snprintf-style counting. */
static size_t buffer_write(void *data, const char *p, size_t n)
{
    buffer_sink *s = (buffer_sink *)data;
    size_t available = s->cap ? s->cap - 1 - s->copied : 0;
    size_t copy = n < available ? n : available;
    if (copy) { memcpy(s->p + s->copied, p, copy); s->copied += copy; }
    return n; /* snprintf: logically consume even bytes not stored */
}
/** @brief Validate and execute a complete formatted-output request against a destination stream. */

static int run(format_stream *s, const char *text, size_t argc,
               const format_argument *argv, const format_options *options)
{
    size_t n = 0;
    format_error e = fmt_print_interpolate_with_options(
        s, text, argc, argv, options, &n);
    return e == FORMAT_OK ? (int)n : -(int)e;
}
/** @brief Write formatted output to a caller-provided stream using already-converted arguments. */

int fmt_streamprintf_internal(format_stream *s, const char *text,
                              size_t argc, const format_argument *argv)
{
    if (!s || !s->write) return -(int)FORMAT_IO_ERROR;
    return run(s, text, argc, argv, NULL);
}
/** @brief Write formatted output to a FILE stream using already-converted arguments. */
int fmt_fprintf_internal(FILE *f, const char *text, size_t argc,
                         const format_argument *argv)
{
    file_sink sink; format_stream s;
    if (!f) return -(int)FORMAT_IO_ERROR;
    sink.file = f; s.data = &sink; s.write = file_write;
    return run(&s, text, argc, argv, NULL);
}
/** @brief Write formatted output to standard output using already-converted arguments. */
int fmt_printf_internal(const char *text, size_t argc,
                        const format_argument *argv)
{ return fmt_fprintf_internal(stdout, text, argc, argv); }
/** @brief Format into a bounded buffer using already-converted arguments. */

int fmt_snprintf_internal(char *buffer, size_t cap, const char *text,
                          size_t argc, const format_argument *argv)
{
    buffer_sink sink; format_stream s; int result;
    if (!text) return -(int)FORMAT_INVALID_SPEC;
    if (cap && !buffer) return -(int)FORMAT_RANGE_ERROR;
    sink.p = buffer; sink.cap = cap; sink.copied = 0;
    s.data = &sink; s.write = buffer_write;
    result = run(&s, text, argc, argv, NULL);
    if (cap) buffer[sink.copied] = '\0';
    return result;
}


/* The public macros pack the arguments following their first parameter.
 * In options form, the first packed item is the format string.
 */
/** @brief Classify the first macro argument as either format_options or a format string and expose the remaining argument array. */
static int unpack_dispatch_arguments(int has_options, const void *first,
                                     size_t packed_count,
                                     const format_argument *packed,
                                     const char **text, size_t *argc,
                                     const format_argument **argv,
                                     const format_options **options)
{
    if (has_options) {
        if (first == NULL || packed_count == 0 || packed == NULL ||
            packed[0].type != FORMAT_ARGUMENT_STRING ||
            packed[0].value.string.begin == NULL ||
            packed[0].value.string.end < packed[0].value.string.begin)
            return -(int)FORMAT_INVALID_SPEC;
        *options = (const format_options *)first;
        *text = packed[0].value.string.begin;
        *argc = packed_count - 1;
        *argv = *argc == 0 ? NULL : packed + 1;
    } else {
        *options = NULL;
        *text = (const char *)first;
        *argc = packed_count;
        *argv = packed_count == 0 ? NULL : packed;
    }
    if (*text == NULL)
        return -(int)FORMAT_INVALID_SPEC;
    if (*argc > 64)
        return -(int)FORMAT_RANGE_ERROR;
    return 0;
}
/** @brief Dispatch macro arguments to the stdout implementation, with or without explicit format options. */

int fmt_printf_dispatch(int has_options, const void *first,
                        size_t packed_count, const format_argument *packed)
{
    const char *text;
    size_t argc;
    const format_argument *argv;
    const format_options *options;
    int error = unpack_dispatch_arguments(has_options, first, packed_count,
                                          packed, &text, &argc, &argv,
                                          &options);
    return error != 0 ? error : fmt_fprintf_options_internal(
        stdout, text, argc, argv, options);
}
/** @brief Dispatch macro arguments to the FILE implementation, with or without explicit format options. */

int fmt_fprintf_dispatch(FILE *file, int has_options, const void *first,
                         size_t packed_count, const format_argument *packed)
{
    const char *text;
    size_t argc;
    const format_argument *argv;
    const format_options *options;
    int error = unpack_dispatch_arguments(has_options, first, packed_count,
                                          packed, &text, &argc, &argv,
                                          &options);
    return error != 0 ? error : fmt_fprintf_options_internal(
        file, text, argc, argv, options);
}
/** @brief Dispatch macro arguments to the bounded-buffer implementation, with or without explicit format options. */

int fmt_snprintf_dispatch(char *buffer, size_t capacity, int has_options,
                          const void *first, size_t packed_count,
                          const format_argument *packed)
{
    const char *text;
    size_t argc;
    const format_argument *argv;
    const format_options *options;
    int error = unpack_dispatch_arguments(has_options, first, packed_count,
                                          packed, &text, &argc, &argv,
                                          &options);
    return error != 0 ? error : fmt_snprintf_options_internal(
        buffer, capacity, text, argc, argv, options);
}
/** @brief Dispatch macro arguments to the caller-stream implementation, with or without explicit format options. */

int fmt_streamprintf_dispatch(format_stream *stream, int has_options,
                              const void *first, size_t packed_count,
                              const format_argument *packed)
{
    const char *text;
    size_t argc;
    const format_argument *argv;
    const format_options *options;
    int error = unpack_dispatch_arguments(has_options, first, packed_count,
                                          packed, &text, &argc, &argv,
                                          &options);
    return error != 0 ? error : fmt_streamprintf_options_internal(
        stream, text, argc, argv, options);
}
/** @brief Write formatted output to a FILE stream with explicit character-encoding options. */

int fmt_fprintf_options_internal(FILE *file, const char *text, size_t argc,
                                 const format_argument *argv,
                                 const format_options *options)
{
    file_sink sink;
    format_stream stream;
    if (file == NULL)
        return -(int)FORMAT_IO_ERROR;
    sink.file = file;
    stream.data = &sink;
    stream.write = file_write;
    return run(&stream, text, argc, argv, options);
}
/** @brief Format into a bounded buffer with explicit character-encoding options. */

int fmt_snprintf_options_internal(char *buffer, size_t capacity,
                                  const char *text, size_t argc,
                                  const format_argument *argv,
                                  const format_options *options)
{
    buffer_sink sink;
    format_stream stream;
    int result;
    if (text == NULL)
        return -(int)FORMAT_INVALID_SPEC;
    if (capacity != 0 && buffer == NULL)
        return -(int)FORMAT_RANGE_ERROR;
    sink.p = buffer;
    sink.cap = capacity;
    sink.copied = 0;
    stream.data = &sink;
    stream.write = buffer_write;
    result = run(&stream, text, argc, argv, options);
    if (capacity != 0)
        buffer[sink.copied] = '\0';
    return result;
}
/** @brief Write formatted output to a caller-provided stream with explicit character-encoding options. */

int fmt_streamprintf_options_internal(format_stream *stream, const char *text,
                                      size_t argc,
                                      const format_argument *argv,
                                      const format_options *options)
{
    if (stream == NULL || stream->write == NULL)
        return -(int)FORMAT_IO_ERROR;
    return run(stream, text, argc, argv, options);
}
