#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif

#include "internal.h"

#include <inttypes.h>
#include <stdint.h>
#include <limits.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <locale.h>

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

#if !defined(_WIN32)
static int sink_saw_comma_locale;
#endif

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
#if !defined(_WIN32)
    {
        const struct lconv *locale_data = localeconv();
        if (locale_data != NULL && locale_data->decimal_point != NULL &&
            locale_data->decimal_point[0] == ',')
            sink_saw_comma_locale = 1;
    }
#endif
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
    return en_em_format_one_argument(&stream, format_spec, arg);
}

static void expect(const char *spec, const format_argument *arg,
                   const char *expected, size_t expected_length)
{
    test_sink sink = {{0}, 0, 0, 0};
    format_error error = run_format(spec, arg, &sink);
    if (error != FORMAT_OK) {
        fprintf(stderr, "Formatting failed for spec '%s': %d\\n",
                spec, (int)error);
        exit(EXIT_FAILURE);
    }
    if (sink.length != expected_length ||
        memcmp(sink.bytes, expected, expected_length) != 0) {
        size_t i;
        fprintf(stderr, "Mismatch for spec '%s': expected %lu bytes, got %lu\n",
                spec, (unsigned long)expected_length,
                (unsigned long)sink.length);
        fprintf(stderr, "Expected:");
        for (i = 0; i < expected_length; ++i)
            fprintf(stderr, " %02x", (unsigned int)(unsigned char)expected[i]);
        fprintf(stderr, "\nActual:");
        for (i = 0; i < sink.length; ++i)
            fprintf(stderr, " %02x", (unsigned int)(unsigned char)sink.bytes[i]);
        fprintf(stderr, "\n");
        exit(EXIT_FAILURE);
    }
}

static format_error run_format_options(
    const char *spec, const format_argument *arg, test_sink *sink,
    const format_options *options)
{
    sized_string format_spec = { spec, spec + strlen(spec) };
    format_stream stream = { sink, sink_write };
    format_locale_context locale;
    format_error error = format_locale_context_init(&locale);
    if (error != FORMAT_OK)
        return error;
    error = en_em_format_one_argument_with_options(
        &stream, format_spec, arg, &locale, options);
    format_locale_context_destroy(&locale);
    return error;
}

typedef struct custom_boundary_context {
    const mbstate_t *state_address;
    size_t calls;
    size_t reset_calls;
} custom_boundary_context;

static format_error next_two_byte_character(
    const char *bytes, size_t remaining, size_t *consumed,
    mbstate_t *state, void *context)
{
    custom_boundary_context *tracking = (custom_boundary_context *)context;
    if (tracking->state_address == NULL)
        tracking->state_address = state;
    else if (tracking->state_address != state)
        return FORMAT_ENCODING_ERROR;
    if (remaining < 2)
        return FORMAT_ENCODING_ERROR;
    if ((unsigned char)bytes[0] < 0x80 ||
        (unsigned char)bytes[1] < 0x40 ||
        (unsigned char)bytes[1] == 0x7f)
        return FORMAT_ENCODING_ERROR;
    if (((const unsigned char *)state)[0] != tracking->calls)
        return FORMAT_ENCODING_ERROR;
    ++((unsigned char *)state)[0];
    ++tracking->calls;
    *consumed = 2;
    return FORMAT_OK;
}

static format_error finish_two_byte_encoding(
    mbstate_t *state, sized_string *reset_sequence, void *context)
{
    static const char reset[] = "\x0f";
    custom_boundary_context *tracking = (custom_boundary_context *)context;
    if (state != tracking->state_address ||
        ((const unsigned char *)state)[0] != tracking->calls)
        return FORMAT_ENCODING_ERROR;
    ++tracking->reset_calls;
    memset(state, 0, sizeof *state);
    reset_sequence->begin = reset;
    reset_sequence->end = reset + sizeof reset - 1;
    return FORMAT_OK;
}

/* A deliberately small boundary provider: it recognizes one emoji ZWJ
 * sequence and one combining sequence, and treats other ASCII bytes as
 * individual characters. It tests the formatter contract, not Unicode data.
 */
static format_error next_grapheme_test_character(
    const char *bytes, size_t remaining, size_t *consumed,
    mbstate_t *state, void *context)
{
    static const char emoji[] =
        "\xf0\x9f\x91\xa9" /* woman */
        "\xe2\x80\x8d"       /* zero-width joiner */
        "\xf0\x9f\x92\xbb";/* laptop */
    static const char combining[] = "e\xcc\x81";
    (void)state;
    (void)context;

    if (remaining >= sizeof emoji - 1 &&
        memcmp(bytes, emoji, sizeof emoji - 1) == 0) {
        *consumed = sizeof emoji - 1;
    } else if (remaining >= sizeof combining - 1 &&
               memcmp(bytes, combining, sizeof combining - 1) == 0) {
        *consumed = sizeof combining - 1;
    } else if ((unsigned char)bytes[0] < 0x80) {
        *consumed = 1;
    } else {
        return FORMAT_ENCODING_ERROR;
    }
    return FORMAT_OK;
}

static format_error invalid_boundary_character(
    const char *bytes, size_t remaining, size_t *consumed,
    mbstate_t *state, void *context)
{
    size_t mode = *(const size_t *)context;
    (void)bytes;
    (void)state;
    if (mode == 0)
        *consumed = 0;
    else if (mode == 1)
        *consumed = remaining + 1;
    else
        return FORMAT_RANGE_ERROR;
    return FORMAT_OK;
}

static format_error failing_character_finalizer(
    mbstate_t *state, sized_string *reset_sequence, void *context)
{
    (void)state;
    (void)reset_sequence;
    (void)context;
    return FORMAT_RANGE_ERROR;
}

static format_error invalid_range_finalizer(
    mbstate_t *state, sized_string *reset_sequence, void *context)
{
    static const char reset[] = "x";
    (void)state;
    (void)context;
    reset_sequence->begin = reset + 1;
    reset_sequence->end = reset;
    return FORMAT_OK;
}

typedef struct call_failure_sink {
    size_t calls;
    size_t fail_on_call;
} call_failure_sink;

static size_t call_failure_write(void *data, const char *bytes, size_t length)
{
    call_failure_sink *sink = (call_failure_sink *)data;
    (void)bytes;
    ++sink->calls;
    return sink->calls == sink->fail_on_call ? SIZE_MAX : length;
}

static format_error run_format_locale(
    const char *spec, const format_argument *arg, test_sink *sink,
    const format_locale_context *locale)
{
    sized_string format_spec = { spec, spec + strlen(spec) };
    format_stream stream = { sink, sink_write };
    return en_em_format_one_argument_with_locale(&stream, format_spec,
                                                  arg, locale);
}

static format_error run_format_locale_options(
    const char *spec, const format_argument *arg, test_sink *sink,
    const format_locale_context *locale, const format_options *options)
{
    sized_string format_spec = { spec, spec + strlen(spec) };
    format_stream stream = { sink, sink_write };
    return en_em_format_one_argument_with_options(
        &stream, format_spec, arg, locale, options);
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

    TEST_PROGRESS("encoding-aware string width and precision");
    {
        static const char utf8_text[] = "\xc3\xa9x";
        static const char invalid_utf8[] = "\xc0\xaf";
        format_options utf8 = {
            .encoding = FORMAT_ENCODING_UTF8
        };
        format_options bytes = {
            .encoding = FORMAT_ENCODING_BYTES
        };
        custom_boundary_context tracking = { NULL, 0, 0 };
        format_options custom = {
            .encoding = FORMAT_ENCODING_CUSTOM,
            .next_character = next_two_byte_character,
            .finish_character = finish_two_byte_encoding,
            .context = &tracking
        };
        format_options locale = {
            .encoding = FORMAT_ENCODING_LOCALE
        };
        test_sink sink = {{0}, 0, 0, 0 };

        arg.type = FORMAT_ARGUMENT_STRING;
        arg.value.string.begin = utf8_text;
        arg.value.string.end = utf8_text + sizeof utf8_text - 1;
        assert(run_format_options(">4s", &arg, &sink, &utf8) == FORMAT_OK);
        assert(sink.length == 5);
        assert(memcmp(sink.bytes, "  \xc3\xa9x", 5) == 0);

        memset(&sink, 0, sizeof sink);
        assert(run_format_options(".1s", &arg, &sink, &utf8) == FORMAT_OK);
        assert(sink.length == 2);
        assert(memcmp(sink.bytes, "\xc3\xa9", 2) == 0);

        memset(&sink, 0, sizeof sink);
        assert(run_format_options(".1s", &arg, &sink, &bytes) == FORMAT_OK);
        assert(sink.length == 1);
        assert((unsigned char)sink.bytes[0] == 0xc3);

        arg.value.string.begin = invalid_utf8;
        arg.value.string.end = invalid_utf8 + sizeof invalid_utf8 - 1;
        memset(&sink, 0, sizeof sink);
        assert(run_format_options(".2s", &arg, &sink, &utf8) ==
               FORMAT_ENCODING_ERROR);

        {
            static const char pair_text[] = "\x81\x40\x81\x41";
            arg.value.string.begin = pair_text;
            arg.value.string.end = pair_text + sizeof pair_text - 1;
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(">3s", &arg, &sink, &custom) ==
                   FORMAT_OK);
            assert(sink.length == 6);
            assert(memcmp(sink.bytes, " \x81\x40\x81\x41\x0f", 6) == 0);
            assert(tracking.calls == 2);
            assert(tracking.reset_calls == 1);

            memset(&sink, 0, sizeof sink);
            tracking.state_address = NULL;
            tracking.calls = 0;
            tracking.reset_calls = 0;
            assert(run_format_options("<3.1s", &arg, &sink, &custom) ==
                   FORMAT_OK);
            assert(sink.length == 5);
            assert(memcmp(sink.bytes, "\x81\x40\x0f  ", 5) == 0);
            assert(tracking.calls == 1);
            assert(tracking.reset_calls == 1);
        }

        {
            static const char emoji_text[] =
                "\xf0\x9f\x91\xa9"
                "\xe2\x80\x8d"
                "\xf0\x9f\x92\xbb";
            static const char joined_text[] =
                "A\xf0\x9f\x91\xa9"
                "\xe2\x80\x8d"
                "\xf0\x9f\x92\xbb" "B";
            static const char combining_text[] = "e\xcc\x81x";
            static const char embedded_nul[] = { 'A', '\0', 'B' };
            format_options graphemes = {
                .encoding = FORMAT_ENCODING_CUSTOM,
                .next_character = next_grapheme_test_character
            };

            arg.value.string.begin = emoji_text;
            arg.value.string.end = emoji_text + sizeof emoji_text - 1;
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(".1s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == sizeof emoji_text - 1);
            assert(memcmp(sink.bytes, emoji_text, sink.length) == 0);

            memset(&sink, 0, sizeof sink);
            assert(run_format_options(">2s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == sizeof emoji_text);
            assert(sink.bytes[0] == ' ');
            assert(memcmp(sink.bytes + 1, emoji_text,
                          sizeof emoji_text - 1) == 0);

            /* The same emoji is three UTF-8 code points, but one custom
             * grapheme: UTF-8 mode therefore needs no padding at width 2.
             */
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(">2s", &arg, &sink, &utf8) == FORMAT_OK);
            assert(sink.length == sizeof emoji_text - 1);
            assert(memcmp(sink.bytes, emoji_text, sink.length) == 0);

            memset(&sink, 0, sizeof sink);
            assert(run_format_options(".0s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == 0);

            arg.value.string.begin = joined_text;
            arg.value.string.end = joined_text + sizeof joined_text - 1;
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(".2s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == 1 + sizeof emoji_text - 1);
            assert(memcmp(sink.bytes, joined_text, sink.length) == 0);

            memset(&sink, 0, sizeof sink);
            assert(run_format_options(".3s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == sizeof joined_text - 1);
            assert(memcmp(sink.bytes, joined_text, sink.length) == 0);

            memset(&sink, 0, sizeof sink);
            assert(run_format_options("<2s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == sizeof joined_text - 1);
            assert(memcmp(sink.bytes, joined_text, sink.length) == 0);

            memset(&sink, 0, sizeof sink);
            assert(run_format_options(">5s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == 2 + sizeof joined_text - 1);
            assert(memcmp(sink.bytes, "  ", 2) == 0);
            assert(memcmp(sink.bytes + 2, joined_text,
                          sizeof joined_text - 1) == 0);

            memset(&sink, 0, sizeof sink);
            assert(run_format_options("*^5s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == 2 + sizeof joined_text - 1);
            assert(sink.bytes[0] == '*' && sink.bytes[sink.length - 1] == '*');
            assert(memcmp(sink.bytes + 1, joined_text,
                          sizeof joined_text - 1) == 0);

            {
                static const char emoji_fill_spec[] =
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb" ">3s";
                static const char emoji_fill_expected[] =
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb"
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb" "x";
                static const char left_fill_expected[] =
                    "x"
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb"
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb";
                static const char center_fill_spec[] =
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb" "^4s";
                static const char center_fill_expected[] =
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb" "x"
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb"
                    "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                    "\xf0\x9f\x92\xbb";
                static const char invalid_fill[] = "\xc3>3s";
                static const char multiple_fill[] = "ab>3s";
                static const char single_utf8_fill[] = "\xc3\xa9>3s";
                static const char single_utf8_expected[] = "\xc3\xa9\xc3\xa9x";
                static const char number_spec[] = "\xc3\xa9>3d";
                static const char number_expected[] = "\xc3\xa9" "42";
                static const char one_text[] = "x";

                arg.value.string.begin = one_text;
                arg.value.string.end = one_text + 1;
                memset(&sink, 0, sizeof sink);
                assert(run_format_options(emoji_fill_spec, &arg, &sink,
                                          &graphemes) == FORMAT_OK);
                assert(sink.length == sizeof emoji_fill_expected - 1);
                assert(memcmp(sink.bytes, emoji_fill_expected,
                              sizeof emoji_fill_expected - 1) == 0);

                memset(&sink, 0, sizeof sink);
                assert(run_format_options(
                           "\xf0\x9f\x91\xa9" "\xe2\x80\x8d"
                           "\xf0\x9f\x92\xbb" "<3s",
                           &arg, &sink, &graphemes) == FORMAT_OK);
                assert(sink.length == sizeof left_fill_expected - 1);
                assert(memcmp(sink.bytes, left_fill_expected,
                              sizeof left_fill_expected - 1) == 0);

                memset(&sink, 0, sizeof sink);
                assert(run_format_options(center_fill_spec, &arg, &sink,
                                          &graphemes) == FORMAT_OK);
                assert(sink.length == sizeof center_fill_expected - 1);
                assert(memcmp(sink.bytes, center_fill_expected,
                              sizeof center_fill_expected - 1) == 0);

                memset(&sink, 0, sizeof sink);
                assert(run_format_options(single_utf8_fill, &arg, &sink,
                                          &utf8) == FORMAT_OK);
                assert(sink.length == sizeof single_utf8_expected - 1);
                assert(memcmp(sink.bytes, single_utf8_expected,
                              sizeof single_utf8_expected - 1) == 0);

                memset(&sink, 0, sizeof sink);
                assert(run_format_options(invalid_fill, &arg, &sink,
                                          &utf8) == FORMAT_ENCODING_ERROR);
                assert(run_format_options(multiple_fill, &arg, &sink,
                                          &utf8) == FORMAT_INVALID_SPEC);

                arg.type = FORMAT_ARGUMENT_SIGNED_INTEGER;
                arg.value.signed_integer = 42;
                memset(&sink, 0, sizeof sink);
                assert(run_format_options(number_spec, &arg, &sink,
                                          &utf8) == FORMAT_OK);
                assert(sink.length == sizeof number_expected - 1);
                assert(memcmp(sink.bytes, number_expected,
                              sizeof number_expected - 1) == 0);
                arg.type = FORMAT_ARGUMENT_STRING;
            }

            arg.value.string.begin = combining_text;
            arg.value.string.end = combining_text + sizeof combining_text - 1;
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(".1s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == 3);
            assert(memcmp(sink.bytes, combining_text, 3) == 0);

            arg.value.string.begin = embedded_nul;
            arg.value.string.end = embedded_nul + sizeof embedded_nul;
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(".2s", &arg, &sink, &graphemes) ==
                   FORMAT_OK);
            assert(sink.length == 2 && sink.bytes[0] == 'A' &&
                   sink.bytes[1] == '\0');
        }

        {
            static const char one_character[] = "x";
            size_t mode;
            format_options bad = {
                .encoding = FORMAT_ENCODING_CUSTOM,
                .next_character = invalid_boundary_character,
                .context = &mode
            };
            arg.value.string.begin = one_character;
            arg.value.string.end = one_character + 1;
            memset(&sink, 0, sizeof sink);
            mode = 0;
            assert(run_format_options(".1s", &arg, &sink, &bad) ==
                   FORMAT_ENCODING_ERROR);
            mode = 1;
            assert(run_format_options(".1s", &arg, &sink, &bad) ==
                   FORMAT_ENCODING_ERROR);
            mode = 2;
            assert(run_format_options(".1s", &arg, &sink, &bad) ==
                   FORMAT_RANGE_ERROR);
        }

        {
            static const char one_character[] = "x";
            format_options failing_finalizer = {
                .encoding = FORMAT_ENCODING_CUSTOM,
                .next_character = next_grapheme_test_character,
                .finish_character = failing_character_finalizer
            };
            format_options invalid_range = {
                .encoding = FORMAT_ENCODING_CUSTOM,
                .next_character = next_grapheme_test_character,
                .finish_character = invalid_range_finalizer
            };
            arg.value.string.begin = one_character;
            arg.value.string.end = one_character + 1;
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(".1s", &arg, &sink,
                                      &failing_finalizer) == FORMAT_RANGE_ERROR);
            assert(run_format_options(".1s", &arg, &sink,
                                      &invalid_range) == FORMAT_ENCODING_ERROR);
        }

        {
            static const char one_character[] = "\x81\x40";
            custom_boundary_context failure_tracking = { NULL, 0, 0 };
            format_options stateful = {
                .encoding = FORMAT_ENCODING_CUSTOM,
                .next_character = next_two_byte_character,
                .finish_character = finish_two_byte_encoding,
                .context = &failure_tracking
            };
            call_failure_sink failed_sink = { 0, 2 };
            format_stream failed_stream = { &failed_sink, call_failure_write };
            format_locale_context locale_context;
            static const char spec_text[] = "<3.1s";
            sized_string spec = {
                spec_text, spec_text + sizeof spec_text - 1
            };

            arg.value.string.begin = one_character;
            arg.value.string.end = one_character + sizeof one_character - 1;
            assert(format_locale_context_init(&locale_context) == FORMAT_OK);
            assert(en_em_format_one_argument_with_options(
                       &failed_stream, spec, &arg, &locale_context,
                       &stateful) == FORMAT_IO_ERROR);
            format_locale_context_destroy(&locale_context);
            assert(failed_sink.calls == 2);
            assert(failure_tracking.calls == 1);
        }

        {
            static const char ascii_text[] = "abc";
            arg.value.string.begin = ascii_text;
            arg.value.string.end = ascii_text + sizeof ascii_text - 1;
            memset(&sink, 0, sizeof sink);
            assert(run_format_options(">4s", &arg, &sink, &locale) ==
                   FORMAT_OK);
            assert(sink.length == 4);
            assert(memcmp(sink.bytes, " abc", 4) == 0);
        }

        {
            format_options invalid_custom = {
                .encoding = FORMAT_ENCODING_CUSTOM
            };
            assert(run_format_options("", &arg, &sink, &invalid_custom) ==
                   FORMAT_INVALID_SPEC);
        }
    }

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
    arg.value.signed_integer = 1234567;
    expect(",d", &arg, "1,234,567", 9);
    expect("_d", &arg, "1_234_567", 9);
    arg.value.signed_integer = 1234;
    expect("010,d", &arg, "00,001,234", 10);
    expect("_.8d", &arg, "00_001_234", 10);
    arg.value.signed_integer = 1234567;
    expect("*<12,d", &arg, "1,234,567***", 12);
    arg.value.signed_integer = -INTMAX_C(1234567890123456789);
    expect(",d", &arg, "-1,234,567,890,123,456,789", 26);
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
    arg.value.unsigned_integer = 0x12345;
    expect("_x", &arg, "1_2345", 6);
    expect("#_x", &arg, "0x1_2345", 8);
    arg.value.unsigned_integer = 0x1234;
    expect("_b", &arg, "1_0010_0011_0100", 16);
    arg.value.unsigned_integer = 0x499602d2;
    expect("_x", &arg, "4996_02d2", 9);
    expect("#_X", &arg, "0X4996_02D2", 11);
    arg.value.unsigned_integer = 0x12345;
    expect("_o", &arg, "22_1505", 7);
    expect("#_o", &arg, "0o22_1505", 9);
    arg.value.unsigned_integer = UINTMAX_C(1234567890123456789);
    expect(",d", &arg, "1,234,567,890,123,456,789", 25);
    assert(run_format(",x", &arg, &(test_sink){{0},0,0,0}) ==
           FORMAT_TYPE_MISMATCH);
    arg.value.unsigned_integer = 255;


    TEST_PROGRESS("floating-point formatting");
    arg.type = FORMAT_ARGUMENT_FLOAT;
    arg.value.floating = 1.25L;
    expect("", &arg, "1.25", 4);
    expect("f", &arg, "1.250000", 8);
    expect(".2f", &arg, "1.25", 4);
    expect("e", &arg, "1.250000e+00", 12);
    expect("E", &arg, "1.250000E+00", 12);
    expect("G", &arg, "1.25", 4);
    expect("+f", &arg, "+1.250000", 9);
    expect(" f", &arg, " 1.250000", 9);
    expect("#.0f", &arg, "1.", 2);
    arg.value.floating = 1.2L;
    expect("#.3g", &arg, "1.20", 4);
    arg.value.floating = 1.25L;
    expect("010.2f", &arg, "0000001.25", 10);
    expect("*=+10.2f", &arg, "+*****1.25", 10);
    expect(".1%", &arg, "125.0%", 6);
    arg.value.floating = -0.0L;
    expect("f", &arg, "-0.000000", 9);
    expect("ze", &arg, "0.000000e+00", 12);
    expect("zE", &arg, "0.000000E+00", 12);
    expect("zf", &arg, "0.000000", 8);
    expect("zF", &arg, "0.000000", 8);
    expect("z", &arg, "0", 1);
    expect("zg", &arg, "0", 1);
    expect("zG", &arg, "0", 1);
    expect("z%", &arg, "0.000000%", 9);
    expect("z.2e", &arg, "0.00e+00", 8);
    expect("z.2g", &arg, "0", 1);
    expect("+zf", &arg, "+0.000000", 9);
    expect(" zf", &arg, " 0.000000", 9);
    expect("z#.0f", &arg, "0.", 2);
    expect("z010.2f", &arg, "0000000.00", 10);
    expect("+z010.2f", &arg, "+000000.00", 10);
    arg.value.floating = -0.0001L;
    expect(".2f", &arg, "-0.00", 5);
    expect("z.2f", &arg, "0.00", 4);
    expect("z010,.2f", &arg, "000,000.00", 10);
    expect("+z.2f", &arg, "+0.00", 5);
    expect(" z.2f", &arg, " 0.00", 5);
    expect("z.2e", &arg, "-1.00e-04", 9);
    expect("z.2g", &arg, "-0.0001", 7);
    arg.value.floating = -0.00001L;
    expect("z.2%", &arg, "0.00%", 5);
    arg.value.floating = -1.234L;
    expect("z.2f", &arg, "-1.23", 5);
    {
        format_argument nonfloat;
        test_sink nonfloat_sink = {{0}, 0, 0, 0};
        nonfloat.type = FORMAT_ARGUMENT_SIGNED_INTEGER;
        nonfloat.value.signed_integer = 0;
        assert(run_format("zf", &nonfloat, &nonfloat_sink) ==
               FORMAT_TYPE_MISMATCH);
        nonfloat.type = FORMAT_ARGUMENT_STRING;
        {
            static const char text[] = "x";
            nonfloat.value.string.begin = text;
            nonfloat.value.string.end = text + sizeof text - 1;
        }
        assert(run_format("z", &nonfloat, &nonfloat_sink) ==
               FORMAT_TYPE_MISMATCH);
    }
    arg.value.floating = (long double)INFINITY;
    expect("g", &arg, "inf", 3);
    expect("F", &arg, "INF", 3);
    arg.value.floating = (long double)NAN;
    expect("g", &arg, "nan", 3);
    arg.value.floating = 1234567.25L;
    expect(",.2f", &arg, "1,234,567.25", 12);
    expect("_.2f", &arg, "1_234_567.25", 12);
    expect("_.0f", &arg, "1_234_567", 9);
    arg.value.floating = 1234.5L;
    expect("012,.2f", &arg, "0,001,234.50", 12);
    expect("*^14,.2f", &arg, "***1,234.50***", 14);
    expect(",.2e", &arg, "1.23e+03", 8);
    arg.value.floating = 12345.0L;
    expect("_.0%", &arg, "1_234_500%", 10);
    arg.value.floating = (long double)INFINITY;
    expect(",g", &arg, "inf", 3);
    arg.value.floating = 1.25L;

#if !defined(_WIN32)
    /* When an installed comma-decimal locale is available, verify that the
     * conversion still uses '.', while the stream callback sees the caller's
     * original thread locale. */
    {
        static const char *const locale_names[] = {
            "de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "fr_FR.utf8",
            "de_DE", "fr_FR"
        };
        locale_t comma_locale = (locale_t)0;
        locale_t previous_locale;
        size_t i;

        for (i = 0; i < sizeof locale_names / sizeof locale_names[0]; ++i) {
            comma_locale = newlocale(LC_NUMERIC_MASK, locale_names[i],
                                     (locale_t)0);
            if (comma_locale != (locale_t)0)
                break;
        }
        if (comma_locale != (locale_t)0) {
            previous_locale = uselocale(comma_locale);
            assert(previous_locale != (locale_t)0);
            sink_saw_comma_locale = 0;
            expect("f", &arg, "1.250000", 8);
            assert(sink_saw_comma_locale);
            assert(uselocale(previous_locale) != (locale_t)0);
            freelocale(comma_locale);
        }
    }
#endif


    TEST_PROGRESS("locale-aware numeric formatting");
    {
        char grouping[] = { 3, 2, 0 };
        char thousands[] = "::";
        char decimal[] = "!!";
        format_locale_context locale;
        test_sink sink = {{0}, 0, 0, 0};

        locale.grouping = grouping;
        locale.grouping_length = 2;
        locale.thousands_sep = thousands;
        locale.thousands_sep_length = 2;
        locale.decimal_point = decimal;
        locale.decimal_point_length = 2;

        arg.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
        arg.value.unsigned_integer = UINTMAX_C(1234567890);
        assert(run_format_locale("n", &arg, &sink, &locale) == FORMAT_OK);
        assert(sink.length == 18);
        assert(memcmp(sink.bytes, "1::23::45::67::890", 18) == 0);

        memset(&sink, 0, sizeof sink);
        arg.value.unsigned_integer = 12345;
        assert(run_format_locale(">10n", &arg, &sink, &locale) == FORMAT_OK);
        assert(sink.length == 10);
        assert(memcmp(sink.bytes, "   12::345", 10) == 0);

        memset(&sink, 0, sizeof sink);
        assert(run_format_locale("010n", &arg, &sink, &locale) == FORMAT_OK);
        assert(sink.length == 14);
        assert(memcmp(sink.bytes, "0::00::12::345", 14) == 0);

        memset(&sink, 0, sizeof sink);
        arg.type = FORMAT_ARGUMENT_FLOAT;
        arg.value.floating = 12345.5L;
        assert(run_format_locale("n", &arg, &sink, &locale) == FORMAT_OK);
        assert(sink.length == 10);
        assert(memcmp(sink.bytes, "12::345!!5", 10) == 0);

        memset(&sink, 0, sizeof sink);
        assert(run_format_locale(",n", &arg, &sink, &locale) ==
               FORMAT_TYPE_MISMATCH);

        {
            char stop_grouping[] = { 3, CHAR_MAX, 0 };
            locale.grouping = stop_grouping;
            locale.grouping_length = 2;
            memset(&sink, 0, sizeof sink);
            arg.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
            arg.value.unsigned_integer = UINTMAX_C(123456789);
            assert(run_format_locale("n", &arg, &sink, &locale) == FORMAT_OK);
            assert(sink.length == 11);
            assert(memcmp(sink.bytes, "123456::789", 11) == 0);
        }

        {
            char utf8_grouping[] = { 3, 0 };
            static const char separator[] = "\xc3\xa9";
            format_options utf8 = { .encoding = FORMAT_ENCODING_UTF8 };
            locale.grouping = utf8_grouping;
            locale.grouping_length = 2;
            locale.thousands_sep = (char *)separator;
            locale.thousands_sep_length = sizeof separator - 1;
            locale.decimal_point = (char *)separator;
            locale.decimal_point_length = sizeof separator - 1;

            arg.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
            arg.value.unsigned_integer = 12345;
            memset(&sink, 0, sizeof sink);
            assert(run_format_locale_options(">7n", &arg, &sink, &locale,
                                             &utf8) == FORMAT_OK);
            assert(sink.length == 8);
            assert(memcmp(sink.bytes, " 12\xc3\xa9" "345", 8) == 0);

            arg.type = FORMAT_ARGUMENT_FLOAT;
            arg.value.floating = 123.5L;
            memset(&sink, 0, sizeof sink);
            assert(run_format_locale_options(">6n", &arg, &sink, &locale,
                                             &utf8) == FORMAT_OK);
            assert(sink.length == 7);
            assert(memcmp(sink.bytes, " 123\xc3\xa9" "5", 7) == 0);
        }
    }

    TEST_PROGRESS("pointer formatting");
    {
        int object = 0;
        char expected[2 + sizeof(uintptr_t) * 2 + 1];
        int n;

        arg.type = FORMAT_ARGUMENT_POINTER;
        arg.value.pointer = NULL;
        expect("", &arg, "0x0", 3);
        expect("p", &arg, "0x0", 3);
        expect("010p", &arg, "0x00000000", 10);
        expect("*^7p", &arg, "**0x0**", 7);
        expect("*<7p", &arg, "0x0****", 7);

        arg.value.pointer = &object;
        n = snprintf(expected, sizeof expected, "0x%" PRIxPTR,
                     (uintptr_t)arg.value.pointer);
        expect("p", &arg, expected, (size_t)n);
    }

    TEST_PROGRESS("partial stream writes");
    /* Partial writes must be retried until the complete field is emitted. */
    {
        test_sink sink = {{0}, 0, 2, 0};
        format_stream stream = { &sink, sink_write };
        static const char spec_text[] = "d";
        sized_string spec = { spec_text, spec_text + sizeof spec_text - 1 };
        arg.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
        arg.value.unsigned_integer = 123456;
        assert(en_em_format_one_argument(&stream, spec, &arg) == FORMAT_OK);
        assert(sink.length == 6);
        assert(memcmp(sink.bytes, "123456", 6) == 0);
    }

    TEST_PROGRESS("error handling");
    /* Invalid specs, mismatched types, and I/O errors are reported. */
    {
        test_sink sink = {{0}, 0, 0, 0};
        assert(run_format(".s", &arg, &sink) == FORMAT_INVALID_SPEC);
        arg.type = FORMAT_ARGUMENT_SIGNED_INTEGER;
        arg.value.signed_integer = 1;
        assert(run_format("f", &arg, &sink) == FORMAT_TYPE_MISMATCH);
        assert(run_format(",c", &arg, &sink) == FORMAT_TYPE_MISMATCH);
        arg.type = FORMAT_ARGUMENT_FLOAT;
        arg.value.floating = 1.0L;
        assert(run_format(".8192f", &arg, &sink) == FORMAT_RANGE_ERROR);
        assert(run_format("q", &arg, &sink) == FORMAT_INVALID_SPEC);
        arg.type = FORMAT_ARGUMENT_SIGNED_INTEGER;
        assert(run_format("s", &arg, &sink) == FORMAT_TYPE_MISMATCH);

        arg.type = FORMAT_ARGUMENT_FLOAT;
        assert(run_format("", &arg, &sink) == FORMAT_OK);
        {
            static const char text[] = "text";
            arg.type = FORMAT_ARGUMENT_STRING;
            arg.value.string.begin = text;
            arg.value.string.end = text + sizeof text - 1;
            assert(run_format(",s", &arg, &sink) == FORMAT_TYPE_MISMATCH);
        }
        arg.type = FORMAT_ARGUMENT_POINTER;
        arg.value.pointer = NULL;
        assert(run_format("+p", &arg, &sink) == FORMAT_TYPE_MISMATCH);
        assert(run_format(".2p", &arg, &sink) == FORMAT_TYPE_MISMATCH);
        assert(run_format("#p", &arg, &sink) == FORMAT_TYPE_MISMATCH);

        sink.fail = 1;
        arg.type = FORMAT_ARGUMENT_UNSIGNED_INTEGER;
        arg.value.unsigned_integer = 1;
        assert(run_format("", &arg, &sink) == FORMAT_IO_ERROR);
    }

    TEST_PROGRESS("complete");
    return 0;
}
