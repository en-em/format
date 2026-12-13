#include "format/print.h"
#include "internal.h"
#include <limits.h>
#include <string.h>

typedef struct counting_stream {
    format_stream *destination;
    size_t count;
    int range_error;
} counting_stream;

static size_t counting_write(void *data, const char *bytes, size_t length)
{
    counting_stream *c = (counting_stream *)data;
    size_t n;
    if (length > (size_t)INT_MAX - c->count) {
        c->range_error = 1;
        return SIZE_MAX;
    }
    n = c->destination->write(c->destination->data, bytes, length);
    if (n == SIZE_MAX || n == 0 || n > length) return SIZE_MAX;
    c->count += n;
    return n;
}

format_error format_counted(format_stream *stream, sized_string spec,
                            const format_argument *argument, size_t *written)
{
    counting_stream c;
    format_stream wrapper;
    format_error e;
    format_locale_context locale;
    if (!written || !stream || !stream->write) return FORMAT_IO_ERROR;
    *written = 0;
    c.destination = stream; c.count = 0; c.range_error = 0;
    wrapper.data = &c; wrapper.write = counting_write;
    e = format_locale_context_init(&locale);
    if (e != FORMAT_OK) return e;
    e = en_em_format_one_argument_with_locale(&wrapper, spec, argument,
                                              &locale);
    format_locale_context_destroy(&locale);
    *written = c.count;
    return c.range_error ? FORMAT_RANGE_ERROR : e;
}

static format_error emit(format_stream *s, const char *p, size_t n)
{
    size_t off = 0;
    while (off < n) {
        size_t used = s->write(s->data, p + off, n - off);
        if (used == SIZE_MAX || used == 0 || used > n - off)
            return FORMAT_IO_ERROR;
        off += used;
    }
    return FORMAT_OK;
}

format_error fmt_print_interpolate(format_stream *stream, const char *text,
                                   size_t argc, const format_argument *argv,
                                   size_t *written)
{
    counting_stream c;
    format_stream out;
    size_t i = 0, len, auto_index = 0;
    int mode = 0; /* 1 automatic, 2 explicit */
    format_error e = FORMAT_OK;
    format_locale_context locale;

    if (!written || !stream || !stream->write || !text ||
        (argc && !argv)) return FORMAT_INVALID_SPEC;
    if (argc > 64) return FORMAT_RANGE_ERROR;
    *written = 0;
    e = format_locale_context_init(&locale);
    if (e != FORMAT_OK) return e;
    c.destination = stream; c.count = 0; c.range_error = 0;
    out.data = &c; out.write = counting_write;
    len = strlen(text);

    while (i < len) {
        size_t start = i;
        while (i < len && text[i] != '{' && text[i] != '}') ++i;
        if (i > start) {
            e = emit(&out, text + start, i - start);
            if (e != FORMAT_OK) break;
        }
        if (i == len) break;
        if (text[i] == '{' && i + 1 < len && text[i + 1] == '{') {
            e = emit(&out, "{", 1); i += 2;
            if (e != FORMAT_OK) break;
            continue;
        }
        if (text[i] == '}' && i + 1 < len && text[i + 1] == '}') {
            e = emit(&out, "}", 1); i += 2;
            if (e != FORMAT_OK) break;
            continue;
        }
        if (text[i] == '}') { e = FORMAT_INVALID_SPEC; break; }

        {
            size_t field = ++i, end, pos = 0, spec_start;
            int explicit_pos = 0;
            sized_string spec;
            while (i < len && text[i] != '}') {
                if (text[i] == '{') { e = FORMAT_INVALID_SPEC; break; }
                ++i;
            }
            if (e != FORMAT_OK) break;
            if (i == len) { e = FORMAT_INVALID_SPEC; break; }
            end = i++;
            spec_start = field;
            while (spec_start < end && text[spec_start] >= '0' &&
                   text[spec_start] <= '9') {
                unsigned int d = (unsigned int)(text[spec_start] - '0');
                if (pos > (SIZE_MAX - d) / 10) {
                    e = FORMAT_RANGE_ERROR; break;
                }
                pos = pos * 10 + d;
                explicit_pos = 1;
                ++spec_start;
            }
            if (e != FORMAT_OK) break;
            if (spec_start < end && text[spec_start] == ':') ++spec_start;
            else if (spec_start != end) { e = FORMAT_INVALID_SPEC; break; }

            if (explicit_pos) {
                if (mode == 1) { e = FORMAT_INVALID_SPEC; break; }
                mode = 2;
            } else {
                if (mode == 2) { e = FORMAT_INVALID_SPEC; break; }
                mode = 1;
                pos = auto_index++;
            }
            if (pos >= argc) { e = FORMAT_MISSING_ARGUMENT; break; }
            spec.begin = text + spec_start;
            spec.end = text + end;
            e = en_em_format_one_argument_with_locale(&out, spec,
                                                      &argv[pos], &locale);
            if (e != FORMAT_OK) break;
        }
    }
    format_locale_context_destroy(&locale);
    *written = c.count;
    return c.range_error ? FORMAT_RANGE_ERROR : e;
}

typedef struct file_sink { FILE *file; } file_sink;
static size_t file_write(void *data, const char *p, size_t n)
{
    file_sink *s = (file_sink *)data;
    size_t used = fwrite(p, 1, n, s->file);
    return used == 0 && ferror(s->file) ? SIZE_MAX : used;
}

typedef struct buffer_sink { char *p; size_t cap, copied; } buffer_sink;
static size_t buffer_write(void *data, const char *p, size_t n)
{
    buffer_sink *s = (buffer_sink *)data;
    size_t available = s->cap ? s->cap - 1 - s->copied : 0;
    size_t copy = n < available ? n : available;
    if (copy) { memcpy(s->p + s->copied, p, copy); s->copied += copy; }
    return n; /* snprintf: logically consume even bytes not stored */
}

static int run(format_stream *s, const char *text, size_t argc,
               const format_argument *argv)
{
    size_t n = 0;
    format_error e = fmt_print_interpolate(s, text, argc, argv, &n);
    return e == FORMAT_OK ? (int)n : -(int)e;
}

int fmt_streamprintf_internal(format_stream *s, const char *text,
                              size_t argc, const format_argument *argv)
{
    if (!s || !s->write) return -(int)FORMAT_IO_ERROR;
    return run(s, text, argc, argv);
}
int fmt_fprintf_internal(FILE *f, const char *text, size_t argc,
                         const format_argument *argv)
{
    file_sink sink; format_stream s;
    if (!f) return -(int)FORMAT_IO_ERROR;
    sink.file = f; s.data = &sink; s.write = file_write;
    return run(&s, text, argc, argv);
}
int fmt_printf_internal(const char *text, size_t argc,
                        const format_argument *argv)
{ return fmt_fprintf_internal(stdout, text, argc, argv); }

int fmt_snprintf_internal(char *buffer, size_t cap, const char *text,
                          size_t argc, const format_argument *argv)
{
    buffer_sink sink; format_stream s; int result;
    if (!text) return -(int)FORMAT_INVALID_SPEC;
    if (cap && !buffer) return -(int)FORMAT_RANGE_ERROR;
    sink.p = buffer; sink.cap = cap; sink.copied = 0;
    s.data = &sink; s.write = buffer_write;
    result = run(&s, text, argc, argv);
    if (cap) buffer[sink.copied] = '\0';
    return result;
}
