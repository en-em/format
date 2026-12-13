#ifndef FORMAT_LOCALE_CONTEXT_H
#define FORMAT_LOCALE_CONTEXT_H

#include "format/format.h"

#include <stddef.h>

typedef struct format_locale_context {
    char *grouping;
    size_t grouping_length;
    char *thousands_sep;
    size_t thousands_sep_length;
    char *decimal_point;
    size_t decimal_point_length;
} format_locale_context;

format_error format_locale_context_init(format_locale_context *context);
void format_locale_context_destroy(format_locale_context *context);

#endif
