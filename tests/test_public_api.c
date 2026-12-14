#include "format/format.h"
#include "format/format_arg.h"
#include "format/print.h"

#include <assert.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>

int main(void)
{
    const char text[] = "ok";
    sized_string range = { text, text + 2 };
    format_argument a;
    int side_effect_count = 0;
    char output[32];

    a = FORMAT_ARG((char)'A');
    assert(a.type == FORMAT_ARGUMENT_CHARACTER && a.value.character == 'A');
    a = FORMAT_ARG(FORMAT_CHAR('B'));
    assert(a.type == FORMAT_ARGUMENT_CHARACTER && a.value.character == 'B');
    /* Character literals have type int and are integers without FORMAT_CHAR. */
    a = FORMAT_ARG('C');
    assert(a.type == FORMAT_ARGUMENT_SIGNED_INTEGER);
    assert(a.value.signed_integer == 'C');

    a = FORMAT_ARG((signed char)-7);
    assert(a.type == FORMAT_ARGUMENT_SIGNED_INTEGER && a.value.signed_integer == -7);
    a = FORMAT_ARG((unsigned char)250);
    assert(a.type == FORMAT_ARGUMENT_UNSIGNED_INTEGER && a.value.unsigned_integer == 250);
    a = FORMAT_ARG((short)-123);
    assert(a.value.signed_integer == -123);
    a = FORMAT_ARG((unsigned short)456);
    assert(a.value.unsigned_integer == 456);
    a = FORMAT_ARG(-789);
    assert(a.value.signed_integer == -789);
    a = FORMAT_ARG(789u);
    assert(a.value.unsigned_integer == 789u);
    a = FORMAT_ARG(-123456L);
    assert(a.value.signed_integer == -123456L);
    a = FORMAT_ARG(123456UL);
    assert(a.value.unsigned_integer == 123456UL);
    a = FORMAT_ARG(-123456789LL);
    assert(a.value.signed_integer == -123456789LL);
    a = FORMAT_ARG(123456789ULL);
    assert(a.value.unsigned_integer == 123456789ULL);
    a = FORMAT_ARG((_Bool)1);
    assert(a.value.unsigned_integer == 1u);

    a = FORMAT_ARG(++side_effect_count);
    assert(side_effect_count == 1 && a.value.signed_integer == 1);

    a = FORMAT_ARG(1.25f);
    assert(a.type == FORMAT_ARGUMENT_FLOAT && a.value.floating == (long double)1.25f);
    a = FORMAT_ARG(2.5);
    assert(a.value.floating == (long double)2.5);
    a = FORMAT_ARG(3.75L);
    assert(a.value.floating == 3.75L);

    a = FORMAT_ARG(range);
    assert(a.type == FORMAT_ARGUMENT_STRING);
    assert(a.value.string.begin == text && a.value.string.end == text + 2);
    a = FORMAT_ARG("hello");
    assert(a.type == FORMAT_ARGUMENT_STRING);
    assert(a.value.string.end - a.value.string.begin == 5);
    a = FORMAT_ARG((const char *)"world");
    assert(a.type == FORMAT_ARGUMENT_STRING);
    assert(a.value.string.end - a.value.string.begin == 5);
    a = FORMAT_ARG((void *)text);
    assert(a.type == FORMAT_ARGUMENT_POINTER && a.value.pointer == (void *)text);
    a = FORMAT_ARG((const void *)text);
    assert(a.type == FORMAT_ARGUMENT_POINTER && a.value.pointer == (void *)text);

    /* Standard typedefs are covered when aliases of fundamental types. */
    {
        size_t z = (size_t)17;
        ptrdiff_t pd = (ptrdiff_t)-19;
        int8_t i8 = -8; uint8_t u8 = 8;
        int16_t i16 = -16; uint16_t u16 = 16;
        int32_t i32 = -32; uint32_t u32 = 32;
        int64_t i64 = -64; uint64_t u64 = 64;

        a = FORMAT_ARG(z);
        assert(a.type == FORMAT_ARGUMENT_UNSIGNED_INTEGER);
        assert(a.value.unsigned_integer == (uintmax_t)z);
        a = FORMAT_ARG(pd);
        assert(a.type == FORMAT_ARGUMENT_SIGNED_INTEGER);
        assert(a.value.signed_integer == (intmax_t)pd);
        a = FORMAT_ARG(i8); assert(a.value.signed_integer == (intmax_t)i8);
        a = FORMAT_ARG(u8); assert(a.value.unsigned_integer == (uintmax_t)u8);
        a = FORMAT_ARG(i16); assert(a.value.signed_integer == (intmax_t)i16);
        a = FORMAT_ARG(u16); assert(a.value.unsigned_integer == (uintmax_t)u16);
        a = FORMAT_ARG(i32); assert(a.value.signed_integer == (intmax_t)i32);
        a = FORMAT_ARG(u32); assert(a.value.unsigned_integer == (uintmax_t)u32);
        a = FORMAT_ARG(i64); assert(a.value.signed_integer == (intmax_t)i64);
        a = FORMAT_ARG(u64); assert(a.value.unsigned_integer == (uintmax_t)u64);
    }

    {
        static const char utf8_text[] = "\\xc3\\xa9";
        format_options utf8 = { FORMAT_ENCODING_UTF8, NULL, NULL };
        format_options bytes = { FORMAT_ENCODING_BYTES, NULL, NULL };

        assert(fmt_snprintf(output, sizeof output, &utf8,
                            "{:>3s}", utf8_text) == 4);
        assert(memcmp(output, "  \\xc3\\xa9", 5) == 0);

        assert(fmt_snprintf(output, sizeof output, &bytes,
                            "{:>3s}", utf8_text) == 3);
        assert(memcmp(output, " \\xc3\\xa9", 4) == 0);
    }

    return 0;
}
