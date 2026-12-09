#ifndef FORMAT_INTERNAL_H
#define FORMAT_INTERNAL_H

#include "format/format.h"

/* Internal one-argument formatting entry point. An empty specification
 * selects the default presentation for the argument type. Parsing braces
 * and selecting arguments belong to a higher-level interpolation layer.
 */
format_error format(
    format_stream *stream,
    sized_string format_spec,
    const format_argument *argument
);

#endif /* FORMAT_INTERNAL_H */
