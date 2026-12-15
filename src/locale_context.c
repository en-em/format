/**
 * @file locale_context.c
 * @brief Capture and release locale-specific numeric formatting data.
 */

/**
 * @file locale_context.c
 * @brief Capture and release locale-specific numeric formatting data.
 */

#include "locale_context.h"

#include <locale.h>
#include <stdlib.h>
#include <string.h>

/** @brief Copy a locale string into storage owned by the locale context. */
static char *copy_locale_string(const char *value)
{
    size_t length;
    char *copy;

    if (value == NULL)
        value = "";
    length = strlen(value);
    if (length == (size_t)-1)
        return NULL;
    copy = (char *)malloc(length + 1);
    if (copy != NULL)
        memcpy(copy, value, length + 1);
    return copy;
}
/** @brief Capture the current locale's grouping pattern and numeric separators into an owned context. */

format_error format_locale_context_init(format_locale_context *context)
{
    struct lconv *conventions;

    if (context == NULL)
        return FORMAT_LOCALE_ERROR;

    context->grouping = NULL;
    context->grouping_length = 0;
    context->thousands_sep = NULL;
    context->thousands_sep_length = 0;
    context->decimal_point = NULL;
    context->decimal_point_length = 0;

    conventions = localeconv();
    if (conventions == NULL)
        return FORMAT_LOCALE_ERROR;

    /* Copy all localeconv data: callbacks may change the locale later. */
    context->grouping = copy_locale_string(conventions->grouping);
    context->thousands_sep = copy_locale_string(conventions->thousands_sep);
    context->decimal_point = copy_locale_string(conventions->decimal_point);
    if (context->grouping == NULL || context->thousands_sep == NULL ||
        context->decimal_point == NULL) {
        format_locale_context_destroy(context);
        return FORMAT_LOCALE_ERROR;
    }

    context->grouping_length = strlen(context->grouping);
    context->thousands_sep_length = strlen(context->thousands_sep);
    context->decimal_point_length = strlen(context->decimal_point);
    return FORMAT_OK;
}
/** @brief Release the strings owned by a locale context and reset its members. */

void format_locale_context_destroy(format_locale_context *context)
{
    if (context == NULL)
        return;
    free(context->grouping);
    free(context->thousands_sep);
    free(context->decimal_point);
    context->grouping = NULL;
    context->grouping_length = 0;
    context->thousands_sep = NULL;
    context->thousands_sep_length = 0;
    context->decimal_point = NULL;
    context->decimal_point_length = 0;
}
