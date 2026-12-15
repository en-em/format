/**
 * @file locale_context.h
 * @brief Private snapshot of locale-specific numeric formatting data.
 */

#ifndef FORMAT_LOCALE_CONTEXT_H
#define FORMAT_LOCALE_CONTEXT_H

#include "format/format.h"

#include <stddef.h>

/**
 * @brief Owned snapshot of the locale strings used during one formatting call.
 *
 * The strings are copied so a formatting operation does not retain pointers
 * returned by @c localeconv after the locale context has been destroyed.
 */
typedef struct format_locale_context {
    char *grouping;
    size_t grouping_length;
    char *thousands_sep;
    size_t thousands_sep_length;
    char *decimal_point;
    size_t decimal_point_length;
} format_locale_context;

/** @internal Capture the current locale's numeric formatting data. */
/**
 * @brief Capture the current locale's numeric formatting conventions.
 * @param context Context object to initialize.
 * @return FORMAT_OK on success, or FORMAT_LOCALE_ERROR on failure.
 */
format_error format_locale_context_init(format_locale_context *context);
/** @internal Release strings owned by a locale context. */
/**
 * @brief Release all storage owned by a locale context.
 * @param context Context to destroy; NULL is accepted.
 */
void format_locale_context_destroy(format_locale_context *context);

#endif
