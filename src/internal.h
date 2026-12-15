/**
 * @file internal.h
 * @brief Private declarations shared by formatter implementation files.
 */

#ifndef FORMAT_INTERNAL_H
#define FORMAT_INTERNAL_H
#include "format/format.h"
#include "locale_context.h"
/** @internal Format one argument using default options. */
format_error en_em_format_one_argument(format_stream *, sized_string, const format_argument *);
/** @internal Format one argument using a captured locale context. */
format_error en_em_format_one_argument_with_locale(format_stream *, sized_string,
    const format_argument *, const format_locale_context *);
/** @internal Format one argument using locale and character-boundary options. */
format_error en_em_format_one_argument_with_options(format_stream *, sized_string,
    const format_argument *, const format_locale_context *,
    const format_options *);
/** @internal Resolve NULL/default options into a complete options value. */
void format_options_resolve(const format_options *, format_options *);
/** @internal Format a sized specification and report bytes written. */
format_error format_counted(format_stream *, sized_string,
                            const format_argument *, size_t *);
/** @internal Interpolate replacement fields with default options. */
format_error fmt_print_interpolate(format_stream *, const char *, size_t,
                                   const format_argument *, size_t *);
/** @internal Interpolate replacement fields with explicit options. */
format_error fmt_print_interpolate_with_options(format_stream *, const char *,
    size_t, const format_argument *, const format_options *, size_t *);
#endif
