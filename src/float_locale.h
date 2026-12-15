/**
 * @file float_locale.h
 * @brief Private interface for locale-independent floating-point conversion.
 */

#ifndef FORMAT_FLOAT_LOCALE_H
#define FORMAT_FLOAT_LOCALE_H

#include <stddef.h>

/* Calls snprintf using the C numeric locale without changing the locale
 * observed by the caller outside this function.
 *
 * Returns the snprintf result, -1 for conversion/buffer errors, or -2 when
 * the C locale could not be initialized or selected.
 */
int format_snprintf_c_locale(
    char *buffer,
    size_t capacity,
    const char *format,
    int precision,
    long double value
);

#endif /* FORMAT_FLOAT_LOCALE_H */
