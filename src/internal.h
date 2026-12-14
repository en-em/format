#ifndef FORMAT_INTERNAL_H
#define FORMAT_INTERNAL_H
#include "format/format.h"
#include "locale_context.h"
format_error en_em_format_one_argument(format_stream *, sized_string, const format_argument *);
format_error en_em_format_one_argument_with_locale(format_stream *, sized_string,
    const format_argument *, const format_locale_context *);
format_error en_em_format_one_argument_with_options(format_stream *, sized_string,
    const format_argument *, const format_locale_context *,
    const format_options *);
void format_options_resolve(const format_options *, format_options *);
format_error format_counted(format_stream *, sized_string,
                            const format_argument *, size_t *);
format_error fmt_print_interpolate(format_stream *, const char *, size_t,
                                   const format_argument *, size_t *);
format_error fmt_print_interpolate_with_options(format_stream *, const char *,
    size_t, const format_argument *, const format_options *, size_t *);
#endif
