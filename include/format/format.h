#ifndef FORMAT_FORMAT_H
#define FORMAT_FORMAT_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A byte string represented by a half-open range [begin, end).
 * It need not be NUL-terminated; embedded NUL bytes are valid.
 */
typedef struct sized_string {
    const char *begin;
    const char *end;
} sized_string;

typedef enum format_argument_type {
    FORMAT_ARGUMENT_SIGNED_INTEGER,
    FORMAT_ARGUMENT_UNSIGNED_INTEGER,
    FORMAT_ARGUMENT_FLOAT,
    FORMAT_ARGUMENT_STRING,
    FORMAT_ARGUMENT_POINTER,
    FORMAT_ARGUMENT_CHARACTER
} format_argument_type;

/* Characters are single bytes; booleans use integer values. */
typedef struct format_argument {
    format_argument_type type;
    union {
        intmax_t signed_integer;
        uintmax_t unsigned_integer;
        long double floating;
        sized_string string;
        void *pointer;
        unsigned char character;
    } value;
} format_argument;

/* Returns bytes consumed; SIZE_MAX signals error. Partial writes are allowed.
 * Returning zero for a non-empty request is treated as an I/O failure.
 */
typedef size_t (*format_stream_write_fn)(
    void *data, const char *bytes, size_t max_length
);

typedef struct format_stream {
    void *data;
    format_stream_write_fn write;
} format_stream;

typedef enum format_error {
    FORMAT_OK = 0,
    FORMAT_INVALID_SPEC,
    FORMAT_TYPE_MISMATCH,
    FORMAT_RANGE_ERROR,
    FORMAT_LOCALE_ERROR,
    FORMAT_IO_ERROR,
    FORMAT_MISSING_ARGUMENT,
    FORMAT_ENCODING_ERROR
} format_error;

/* Selects how string character boundaries are determined. */
typedef enum format_encoding {
    FORMAT_ENCODING_AUTO = 0, /* UTF-8 locale => UTF-8; otherwise bytes */
    FORMAT_ENCODING_BYTES,
    FORMAT_ENCODING_UTF8,
    FORMAT_ENCODING_LOCALE,
    FORMAT_ENCODING_CUSTOM
} format_encoding;

/* Consume exactly one character without converting it to a code point.
 * state is zero-initialized for each string and persists while traversing it.
 * An explicit fill character is segmented separately with a fresh state.
 * Return FORMAT_OK and set *bytes_consumed to a value in [1, remaining].
 */
typedef format_error (*format_next_character_fn)(
    const char *bytes,
    size_t remaining,
    size_t *bytes_consumed,
    mbstate_t *state,
    void *context
);

/* Finish a string's character sequence and return any bytes needed to
 * restore the encoding to its initial shift state. The callback must also
 * update *state to that initial state. The returned byte range must remain
 * valid until the formatter has emitted it.
 */
typedef format_error (*format_finish_character_fn)(
    mbstate_t *state,
    sized_string *reset_sequence,
    void *context
);

typedef struct format_options {
    format_encoding encoding;
    format_next_character_fn next_character; /* required for CUSTOM */
    format_finish_character_fn finish_character; /* required for stateful CUSTOM */
    void *context;
} format_options;

#ifdef __cplusplus
}
#endif

#endif /* FORMAT_FORMAT_H */
