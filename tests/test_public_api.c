#include "format/format.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>

int main(void)
{
    static const char text[] = { 'o', 'k' };
    const sized_string value = { text, text + sizeof text };
    const format_argument argument = {
        FORMAT_ARGUMENT_SIGNED_INTEGER,
        { .signed_integer = INTMAX_MIN }
    };

    assert(value.end - value.begin == 2);
    assert(argument.type == FORMAT_ARGUMENT_SIGNED_INTEGER);
    assert(argument.value.signed_integer == INTMAX_MIN);
    return 0;
}
