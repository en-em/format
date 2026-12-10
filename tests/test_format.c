#include "internal.h"

#include <inttypes.h>
#include <limits.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define assert(expression) \
    do { \
        if (!(expression)) { \
            fprintf(stderr, "Assertion failed: %s, file %s, line %d\n", \
                    #expression, __FILE__, __LINE__); \
            fflush(stderr); \
            exit(EXIT_FAILURE); \
        } \
    } while (0)

#define TEST_PROGRESS(message) \
    do { fprintf(stderr, "[format_core] %s\n", message); fflush(stderr); } while (0)

typedef struct test_sink {
    char bytes[256];
    size_t length;
    size_t max_chunk;
    int fail;
} test_sink;

static size_t sink_write(void *data, const char *bytes, size_t max_length)
{
    test_sink *sink = (test_sink *)data;
    size_t count = max_length;
    if (sink->fail) return SIZE_MAX;
    if (sink->max_chunk != 0 && count > sink->max_chunk)
        count = sink->max_chunk;
    if (count > sizeof sink->bytes - sink->length)
        return SIZE_MAX;
    memcpy(sink->bytes + sink->length, bytes, count);
    sink->length += count;
    return count;
}

static format_error run_format(const char *spec, const format_argument *arg,
                               test_sink *sink)
{
    sized_string format_spec = { spec, spec + strlen(spec) };
    format_stream stream = { sink, sink_write };
    return format(&stream, format_spec, arg);
}

static void expect(const char *spec, const format_argument *arg,
                   const char *expected, size_t expected_length)
{
    test_sink sink = {{0}, 0, 0, 0};
    assert(run_format(spec, arg, &sink) == FORMAT_OK);
    assert(sink.length == expected_length);
    assert(memcmp(sink.bytes, expected, expected_length) == 0);
}

int main(void)
{
    static const char raw[] = {'A', '\0', 'B'};
    format_argument arg;

    TEST_PROGRESS("string formatting");
    arg.type = FORMAT_ARGUMENT_STRING;
    arg.value.string.begin = raw;
    arg.value.string.end = raw + sizeof raw;
    expect("", &arg, raw, sizeof raw);
    expect(".2s", &arg, raw, 2);
    expect("*^6s", &arg, "*A\0B**", 6);

    TEST_PROGRESS("character formatting");
    arg.type = FORMAT_ARGUMENT_CHARACTER;
    arg.value.character = (unsigned char)'Q';
    expect("", &arg, "Q", 1);
    expect("c", &arg, "Q", 1);
    expect("*^5", &arg, "**Q**", 5);

    TEST_PROGRESS("signed integer formatting");
    arg.type = FORMAT_ARGUMENT_SIGNED_INTEGER;
    arg.value.signed_integer = INTMAX_MIN;
    {
        char expected[64];
        int n = snprintf(expected, sizeof expected, "%" PRIdMAX, INTMAX_MIN);
        expect("", &arg, expected, (size_t)n);
    }
    arg.value.signed_integer = -42;
    expect("+d", &arg, "-42", 3);
    expect("#x", &arg, "-0x2a", 5);
    arg.value.signed_integer = 42;
    expect("+#08x", &arg, "+0x0002a", 8);
    expect("*^7d", &arg, "**42***", 7);
    expect("c", &arg, "*", 1);
    expect(".5d", &arg, "00042", 5);
    expect(".0d", &arg, "42", 2);
    expect("=.6d", &arg, "000042", 6);
    expect("*=+10d", &arg, "+*******42", 10);
    arg.value.signed_integer = -42;
    expect(".4d", &arg, "-0042", 5);
    arg.value.signed_integer = 42;
    expect("+08.5d", &arg, "  +00042", 8);
    expect("#08.4x", &arg, "  0x002a", 8);
    expect("#010x", &arg, "0x0000002a", 10);
    arg.value.signed_integer = 0;
    expect(".0d", &arg, "", 0);
    expect("#.0o", &arg, "0o", 2);
    arg.value.signed_integer = 42;

    TEST_PROGRESS("unsigned integer formatting");
    arg.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
    arg.value.unsigned_integer = UINTMAX_MAX;
    {
        char expected[64];
        int n = snprintf(expected, sizeof expected, "%" PRIuMAX, UINTMAX_MAX);
        expect("", &arg, expected, (size_t)n);
    }
    arg.value.unsigned_integer = 255;
    expect("#b", &arg, "0b11111111", 10);
    expect("#o", &arg, "0o377", 5);
    expect("#X", &arg, "0XFF", 4);
    expect("+d", &arg, "+255", 4);
    expect(".6d", &arg, "000255", 6);
    expect(".0d", &arg, "255", 3);
    arg.value.unsigned_integer = 0;
    expect(".0d", &arg, "", 0);
    expect("#.0x", &arg, "0x", 2);
    arg.value.unsigned_integer = 255;

    TEST_PROGRESS("partial stream writes");
    /* Partial writes must be retried until the complete field is emitted. */
    {
        test_sink sink = {{0}, 0, 2, 0};
        format_stream stream = { &sink, sink_write };
        static const char spec_text[] = "d";
        sized_string spec = { spec_text, spec_text + sizeof spec_text - 1 };
        arg.value.unsigned_integer = 123456;
        assert(format(&stream, spec, &arg) == FORMAT_OK);
        assert(sink.length == 6);
        assert(memcmp(sink.bytes, "123456", 6) == 0);
    }

    TEST_PROGRESS("error handling");
    /* Invalid specs, mismatched types, and I/O errors are reported. */
    {
        test_sink sink = {{0}, 0, 0, 0};
        assert(run_format(",", &arg, &sink) == FORMAT_INVALID_SPEC);
        assert(run_format(".s", &arg, &sink) == FORMAT_INVALID_SPEC);
        assert(run_format("f", &arg, &sink) == FORMAT_TYPE_MISMATCH);
        assert(run_format("q", &arg, &sink) == FORMAT_INVALID_SPEC);
        assert(run_format("s", &arg, &sink) == FORMAT_TYPE_MISMATCH);

        arg.type = FORMAT_ARGUMENT_FLOAT;
        assert(run_format("", &arg, &sink) == FORMAT_INVALID_SPEC);

        sink.fail = 1;
        arg.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
        arg.value.unsigned_integer = 1;
        assert(run_format("", &arg, &sink) == FORMAT_IO_ERROR);
    }

    TEST_PROGRESS("complete");
    return 0;
}
