#ifndef FORMAT_FORMAT_H
#define FORMAT_FORMAT_H

#include <stddef.h>
#include <stdint.h>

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
    FORMAT_MISSING_ARGUMENT
} format_error;

#ifdef __cplusplus
}
#endif

#endif /* FORMAT_FORMAT_H */
