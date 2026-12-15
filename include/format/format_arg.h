/**
 * @file format_arg.h
 * @brief C11 helpers for converting values to format_argument.
 */

#ifndef FORMAT_FORMAT_ARG_H
#define FORMAT_FORMAT_ARG_H

/*
 * C11 convenience constructors for format_argument.
 * Typedefs work when compatible with a listed fundamental type. Extended
 * integer types are intentionally not covered by this initial version.
 * Use FORMAT_CHAR('x') because C character literals have type int.
 */

#include "format.h"
#include <string.h>

/**
 * @brief Wrapper used to distinguish an explicit character from an integer.
 *
 * Use @ref FORMAT_CHAR to construct this value. It is useful because ordinary
 * character literals in C have type @c int.
 */
typedef struct format_char_value {
    unsigned char value; /**< Character byte. */
} format_char_value;

/** Convert an explicit character wrapper to a format argument. */
static inline format_argument format_arg_char(format_char_value v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_CHARACTER;
    a.value.character = v.value;
    return a;
}
/** Convert a plain @c char to a character argument. */
static inline format_argument format_arg_character(char v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_CHARACTER;
    a.value.character = (unsigned char)v;
    return a;
}
/** Convert a signed char to a signed-integer argument. */
static inline format_argument format_arg_schar(signed char v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_SIGNED_INTEGER;
    a.value.signed_integer = v;
    return a;
}
/** Convert an unsigned char to an unsigned-integer argument. */
static inline format_argument format_arg_uchar(unsigned char v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
    a.value.unsigned_integer = v;
    return a;
}
/** @internal Define a constructor for a signed integer type. */
#define FORMAT_ARG_SIGNED(name, ctype) \
    static inline format_argument name(ctype v) { \
        format_argument a = {0}; \
        a.type = FORMAT_ARGUMENT_SIGNED_INTEGER; \
        a.value.signed_integer = (intmax_t)v; \
        return a; \
    }
/** @internal Define a constructor for an unsigned integer type. */
#define FORMAT_ARG_UNSIGNED(name, ctype) \
    static inline format_argument name(ctype v) { \
        format_argument a = {0}; \
        a.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER; \
        a.value.unsigned_integer = (uintmax_t)v; \
        return a; \
    }
/**
 * @fn format_argument format_arg_short(short v)
 * @brief Convert an short integer to a signed-integer argument.
 */
/**
 * @fn format_argument format_arg_ushort(unsigned short v)
 * @brief Convert an unsigned short integer to a unsigned-integer argument.
 */
/**
 * @fn format_argument format_arg_int(int v)
 * @brief Convert an int to a signed-integer argument.
 */
/**
 * @fn format_argument format_arg_uint(unsigned int v)
 * @brief Convert an unsigned int to a unsigned-integer argument.
 */
/**
 * @fn format_argument format_arg_long(long v)
 * @brief Convert an long integer to a signed-integer argument.
 */
/**
 * @fn format_argument format_arg_ulong(unsigned long v)
 * @brief Convert an unsigned long integer to a unsigned-integer argument.
 */
/**
 * @fn format_argument format_arg_llong(long long v)
 * @brief Convert an long long integer to a signed-integer argument.
 */
/**
 * @fn format_argument format_arg_ullong(unsigned long long v)
 * @brief Convert an unsigned long long integer to a unsigned-integer argument.
 */
FORMAT_ARG_SIGNED(format_arg_short, short)
FORMAT_ARG_UNSIGNED(format_arg_ushort, unsigned short)
FORMAT_ARG_SIGNED(format_arg_int, int)
FORMAT_ARG_UNSIGNED(format_arg_uint, unsigned int)
FORMAT_ARG_SIGNED(format_arg_long, long)
FORMAT_ARG_UNSIGNED(format_arg_ulong, unsigned long)
FORMAT_ARG_SIGNED(format_arg_llong, long long)
FORMAT_ARG_UNSIGNED(format_arg_ullong, unsigned long long)
#undef FORMAT_ARG_SIGNED
#undef FORMAT_ARG_UNSIGNED

/** Convert a boolean to an unsigned integer argument (zero or one). */
static inline format_argument format_arg_bool(_Bool v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
    a.value.unsigned_integer = v ? 1u : 0u;
    return a;
}
/** Convert a float to a floating-point argument. */
static inline format_argument format_arg_float(float v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_FLOAT;
    a.value.floating = (long double)v;
    return a;
}
/** Convert a double to a floating-point argument. */
static inline format_argument format_arg_double(double v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_FLOAT;
    a.value.floating = (long double)v;
    return a;
}
/** Convert a long double to a floating-point argument. */
static inline format_argument format_arg_ldouble(long double v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_FLOAT;
    a.value.floating = v;
    return a;
}
/** Convert a sized byte range to a string argument. */
static inline format_argument format_arg_sized_string(sized_string v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_STRING;
    a.value.string = v;
    return a;
}
/** Convert a NUL-terminated C string to a string argument. */
static inline format_argument format_arg_cstring(const char *v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_STRING;
    a.value.string.begin = v;
    a.value.string.end = v == NULL ? NULL : v + strlen(v);
    return a;
}
/** Convert an object pointer to a pointer argument. */
static inline format_argument format_arg_pointer(void *v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_POINTER;
    a.value.pointer = v;
    return a;
}
/** Convert a pointer-to-const object to a pointer argument. */
static inline format_argument format_arg_const_pointer(const void *v)
{
    format_argument a = {0};
    a.type = FORMAT_ARGUMENT_POINTER;
    a.value.pointer = (void *)v;
    return a;
}

/** Construct the wrapper used by @ref FORMAT_CHAR. */
static inline format_char_value format_char_make(unsigned int value)
{
    format_char_value result;
    result.value = (unsigned char)value;
    return result;
}

/**
 * @brief Mark an integer expression as a character argument.
 *
 * The expression is converted to unsigned char. This macro is intended for
 * character literals, whose type in C is int.
 */
#define FORMAT_CHAR(arg) format_char_make((unsigned int)(arg))

/* _Generic does not evaluate its controlling expression. The selected
 * function call evaluates value once.
 */
/**
 * @brief Convert a supported C value to a @ref format_argument.
 *
 * Dispatch is selected by the unevaluated controlling expression of
 * @c _Generic; the selected constructor evaluates @p arg exactly once.
 * Supported types are the fundamental integer and floating types,
 * @c sized_string, character pointers, and object pointers. Use
 * @ref FORMAT_CHAR for an integer expression that should be treated as a
 * character. Typedefs are accepted when compatible with a listed type.
 */
#define FORMAT_ARG(arg) \
    ((format_argument){ \
        .type = _Generic((arg), \
            format_char_value: FORMAT_ARGUMENT_CHARACTER, \
            _Bool: FORMAT_ARGUMENT_UNSIGNED_INTEGER, \
            char: FORMAT_ARGUMENT_CHARACTER, \
            signed char: FORMAT_ARGUMENT_SIGNED_INTEGER, \
            unsigned char: FORMAT_ARGUMENT_UNSIGNED_INTEGER, \
            short: FORMAT_ARGUMENT_SIGNED_INTEGER, \
            unsigned short: FORMAT_ARGUMENT_UNSIGNED_INTEGER, \
            int: FORMAT_ARGUMENT_SIGNED_INTEGER, \
            unsigned int: FORMAT_ARGUMENT_UNSIGNED_INTEGER, \
            long: FORMAT_ARGUMENT_SIGNED_INTEGER, \
            unsigned long: FORMAT_ARGUMENT_UNSIGNED_INTEGER, \
            long long: FORMAT_ARGUMENT_SIGNED_INTEGER, \
            unsigned long long: FORMAT_ARGUMENT_UNSIGNED_INTEGER, \
            float: FORMAT_ARGUMENT_FLOAT, \
            double: FORMAT_ARGUMENT_FLOAT, \
            long double: FORMAT_ARGUMENT_FLOAT, \
            sized_string: FORMAT_ARGUMENT_STRING, \
            char *: FORMAT_ARGUMENT_STRING, \
            const char *: FORMAT_ARGUMENT_STRING, \
            void *: FORMAT_ARGUMENT_POINTER, \
            const void *: FORMAT_ARGUMENT_POINTER \
        ), \
        .value = _Generic((arg), \
            format_char_value: format_arg_char, \
            _Bool: format_arg_bool, \
            char: format_arg_character, \
            signed char: format_arg_schar, \
            unsigned char: format_arg_uchar, \
            short: format_arg_short, \
            unsigned short: format_arg_ushort, \
            int: format_arg_int, \
            unsigned int: format_arg_uint, \
            long: format_arg_long, \
            unsigned long: format_arg_ulong, \
            long long: format_arg_llong, \
            unsigned long long: format_arg_ullong, \
            float: format_arg_float, \
            double: format_arg_double, \
            long double: format_arg_ldouble, \
            sized_string: format_arg_sized_string, \
            char *: format_arg_cstring, \
            const char *: format_arg_cstring, \
            void *: format_arg_pointer, \
            const void *: format_arg_const_pointer \
        )(arg).value \
    })

#endif
