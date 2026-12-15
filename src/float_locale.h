/**
 * @file float_locale.h
 * @brief Private interface for locale-independent floating-point conversion.
 */

#ifndef FORMAT_FLOAT_LOCALE_H
#define FORMAT_FLOAT_LOCALE_H

#include <stddef.h>

/**
 * @brief Format a floating-point value using the C numeric locale.
 *
 * The process locale observed by the caller is not changed. The function
 * returns the snprintf-style character count, -1 for conversion or buffer
 * errors, and -2 if the C locale could not be initialized or selected.
 *
 * @param buffer Destination buffer.
 * @param capacity Destination capacity in bytes.
 * @param format A restricted printf-style floating-point format string.
 * @param precision Precision passed to the conversion routine.
 * @param value Value to convert.
 * @return snprintf-style result, -1 on conversion/buffer failure, or -2 on locale failure.
 */
int format_snprintf_c_locale(
    char *buffer,
    size_t capacity,
    const char *format,
    int precision,
    long double value
);

#endif /* FORMAT_FLOAT_LOCALE_H */
