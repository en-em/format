/**
 * @file format.h
 * @brief Core types and character-encoding callbacks for the format library.
 *
 * This header defines the low-level data structures used by the formatter.
 * The higher-level output macros are declared in @c format/print.h.
 */

#ifndef FORMAT_FORMAT_H
#define FORMAT_FORMAT_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief A byte string represented by a half-open range.
 *
 * The represented bytes are in [@c begin, @c end). The range need not be
 * NUL-terminated, and embedded NUL bytes are valid. Unless an API explicitly
 * states otherwise, both pointers must refer to the same array object.
 */
typedef struct sized_string {
    const char *begin; /**< First byte in the range. */
    const char *end;   /**< One past the final byte in the range. */
} sized_string;

/** @brief Identifies the active member of a @ref format_argument. */
typedef enum format_argument_type {
    FORMAT_ARGUMENT_SIGNED_INTEGER,   /**< Signed integer in @c value.signed_integer. */
    FORMAT_ARGUMENT_UNSIGNED_INTEGER, /**< Unsigned integer in @c value.unsigned_integer. */
    FORMAT_ARGUMENT_FLOAT,            /**< Floating-point value in @c value.floating. */
    FORMAT_ARGUMENT_STRING,           /**< Byte range in @c value.string. */
    FORMAT_ARGUMENT_POINTER,          /**< Object pointer in @c value.pointer. */
    FORMAT_ARGUMENT_CHARACTER         /**< Single byte in @c value.character. */
} format_argument_type;

/**
 * @brief A tagged value supplied to the low-level formatter.
 *
 * The @ref type member selects the corresponding member of @c value.
 * Boolean values are represented as unsigned integers; there is no separate
 * boolean argument type. A character argument represents one byte, whereas
 * strings are represented by @ref sized_string and may contain multiple
 * bytes.
 */
typedef struct format_argument {
    format_argument_type type; /**< Selects the active union member. */
    union {
        intmax_t signed_integer;       /**< Value for FORMAT_ARGUMENT_SIGNED_INTEGER. */
        uintmax_t unsigned_integer;    /**< Value for FORMAT_ARGUMENT_UNSIGNED_INTEGER. */
        long double floating;          /**< Value for FORMAT_ARGUMENT_FLOAT. */
        sized_string string;           /**< Value for FORMAT_ARGUMENT_STRING. */
        void *pointer;                 /**< Value for FORMAT_ARGUMENT_POINTER. */
        unsigned char character;       /**< Value for FORMAT_ARGUMENT_CHARACTER. */
    } value;
} format_argument;

/**
 * @brief Write callback used by @ref format_stream.
 *
 * The callback may consume fewer than @p max_length bytes. The formatter
 * calls it again with the unwritten suffix. Return the number of bytes
 * consumed, or @c SIZE_MAX on failure. Returning zero when bytes remain is
 * treated as an I/O error. The callback receives bytes as-is; it is
 * responsible for any destination-specific handling.
 *
 * @param data Opaque value supplied in @ref format_stream::data.
 * @param bytes First byte to write.
 * @param max_length Maximum number of bytes available to consume.
 * @return Number of bytes consumed, or @c SIZE_MAX on failure.
 */
typedef size_t (*format_stream_write_fn)(
    void *data, const char *bytes, size_t max_length
);

/**
 * @brief A destination consisting of a write callback and its context.
 *
 * @p write must not be NULL. The callback may perform partial writes.
 */
typedef struct format_stream {
    void *data;                 /**< Opaque callback context. */
    format_stream_write_fn write; /**< Function that consumes output bytes. */
} format_stream;

/** @brief Status codes returned by the low-level formatting functions. */
typedef enum format_error {
    FORMAT_OK = 0,             /**< Formatting succeeded. */
    FORMAT_INVALID_SPEC,      /**< The format specification is invalid. */
    FORMAT_TYPE_MISMATCH,     /**< The argument type is incompatible with the specification. */
    FORMAT_RANGE_ERROR,       /**< A value or size is outside the supported range. */
    FORMAT_LOCALE_ERROR,      /**< Locale information or conversion is unavailable. */
    FORMAT_IO_ERROR,          /**< The output stream failed. */
    FORMAT_MISSING_ARGUMENT,  /**< A replacement field refers to a missing argument. */
    FORMAT_ENCODING_ERROR     /**< Input or output character encoding is invalid. */
} format_error;

/**
 * @brief Selects how string character boundaries are determined.
 *
 * This controls character counting, precision truncation, and fill-character
 * parsing. It does not calculate grapheme-cluster boundaries unless a custom
 * callback supplies them, and it does not calculate terminal display width.
 */
typedef enum format_encoding {
    FORMAT_ENCODING_AUTO = 0, /**< UTF-8 when the current locale uses UTF-8; otherwise bytes. */
    FORMAT_ENCODING_BYTES,    /**< Treat every byte as one character. */
    FORMAT_ENCODING_UTF8,     /**< Validate UTF-8 and count encoded code points. */
    FORMAT_ENCODING_LOCALE,   /**< Use the current locale's multibyte conversion state. */
    FORMAT_ENCODING_CUSTOM    /**< Delegate character boundaries to a callback. */
} format_encoding;

/**
 * @brief Find the byte length of the next character in a custom encoding.
 *
 * The callback must return @ref FORMAT_OK and set @p bytes_consumed to a
 * value in [1, @p remaining] when a complete character is available. Return
 * an appropriate error for invalid or incomplete input. @p state is
 * zero-initialized at the start of each string and persists as that string
 * is traversed. An explicit fill character is processed separately with a
 * fresh state.
 *
 * @param bytes First unconsumed input byte.
 * @param remaining Number of input bytes available.
 * @param bytes_consumed Receives the number of bytes in the next character.
 * @param state Persistent conversion state for this string.
 * @param context Opaque application-provided context.
 * @return @ref FORMAT_OK on success, otherwise an encoding-related error.
 */
typedef format_error (*format_next_character_fn)(
    const char *bytes,
    size_t remaining,
    size_t *bytes_consumed,
    mbstate_t *state,
    void *context
);

/**
 * @brief Finish a custom-encoded string and produce its shift-reset sequence.
 *
 * This callback is needed for stateful custom encodings. It must set
 * @p reset_sequence to the bytes required to return the encoding to its
 * initial shift state, and update @p state to that initial state. The
 * returned byte range must remain valid until the formatter has emitted it.
 * Stateless encodings may leave this callback NULL.
 *
 * @param state State to reset to the initial shift state.
 * @param reset_sequence Receives the bytes to emit after the string.
 * @param context Opaque application-provided context.
 * @return @ref FORMAT_OK on success, otherwise an encoding-related error.
 */
typedef format_error (*format_finish_character_fn)(
    mbstate_t *state,
    sized_string *reset_sequence,
    void *context
);

/**
 * @brief Options controlling character-boundary handling.
 *
 * For FORMAT_ENCODING_CUSTOM, @ref next_character is required. Stateful
 * custom encodings should also provide @ref finish_character so each emitted
 * string can be returned to the initial shift state. The @p context pointer
 * is passed unchanged to both callbacks.
 */
typedef struct format_options {
    format_encoding encoding; /**< Character-boundary policy. */
    format_next_character_fn next_character; /**< Required for CUSTOM encoding. */
    format_finish_character_fn finish_character; /**< Required for stateful CUSTOM encoding. */
    void *context; /**< Application context passed to the callbacks. */
} format_options;

#ifdef __cplusplus
}
#endif

#endif /* FORMAT_FORMAT_H */
