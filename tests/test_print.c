#include "format/print.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

typedef struct test_sink { char bytes[64]; size_t length; size_t chunk; } test_sink;

static FILE *open_test_file(void)
{
#if defined(_MSC_VER)
    FILE *file = NULL;
    if (tmpfile_s(&file) != 0) return NULL;
    return file;
#else
    return tmpfile();
#endif
}
static size_t test_write(void *data, const char *p, size_t n)
{
    test_sink *s=(test_sink *)data;
    size_t k=n;
    if (s->chunk && k>s->chunk) k=s->chunk;
    if (k>sizeof s->bytes-s->length) return SIZE_MAX;
    memcpy(s->bytes+s->length,p,k); s->length+=k; return k;
}

int main(void)
{
    char buffer[256];
    int n;
    format_stream stream;
    test_sink sink={{0},0,2};
    static const char sixty_four[]="{} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {}";
    (void)sixty_four;

    /* Locale-aware n uses the current locale snapshot for the whole call. */
    n=fmt_snprintf(buffer,sizeof buffer,"{0:n} {1:n}",1234567,1234.5);
    assert(n==15 && strcmp(buffer,"1234567 1234.5")==0);

    n=fmt_snprintf(buffer,sizeof buffer,"literal {{braces}}");
    assert(n==16 && strcmp(buffer,"literal {braces}")==0);

    n=fmt_snprintf(buffer,sizeof buffer,"{} {} {:>4s}","hello",42,"x");
    assert(n==13 && strcmp(buffer,"hello 42    x")==0);

    n=fmt_snprintf(buffer,5,"{}", "abcdef");
    assert(n==6 && strcmp(buffer,"abcd")==0);
    n=fmt_snprintf(NULL,0,"{} {}",123,"abc");
    assert(n==7);
    n=fmt_snprintf(buffer,sizeof buffer,"{1} {0} {1}", "a", "b");
    assert(n==5 && strcmp(buffer,"b a b")==0);
    n=fmt_snprintf(buffer,sizeof buffer,"{{{}}}", "x");
    assert(n==3 && strcmp(buffer,"{x}")==0);

    n=fmt_snprintf(buffer,sizeof buffer,"{}");
    assert(n==-(int)FORMAT_MISSING_ARGUMENT);
    n=fmt_snprintf(buffer,sizeof buffer,"{2}", "a", "b");
    assert(n==-(int)FORMAT_MISSING_ARGUMENT);
    n=fmt_snprintf(buffer,sizeof buffer,"{");
    assert(n==-(int)FORMAT_INVALID_SPEC);
    n=fmt_snprintf(buffer,sizeof buffer,"{0} {}","a","b");
    assert(n==-(int)FORMAT_INVALID_SPEC);

    n=fmt_snprintf(buffer,sizeof buffer,"{} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {}", 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64);
    assert(n>0);
    assert(strcmp(buffer,"1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40 41 42 43 44 45 46 47 48 49 50 51 52 53 54 55 56 57 58 59 60 61 62 63 64")==0);

    stream.data=&sink; stream.write=test_write;
    n=fmt_streamprintf(&stream,"{}:{}","ab",7);
    assert(n==4 && sink.length==4 && memcmp(sink.bytes,"ab:7",4)==0);

    {
        FILE *f=open_test_file();
        char readback[16]={0};
        assert(f!=NULL);
        n=fmt_fprintf(f,"{} {}", "file", 9);
        assert(n==6);
        rewind(f);
        assert(fread(readback,1,6,f)==6);
        assert(memcmp(readback,"file 9",6)==0);
        fclose(f);
    }
    /* Public API null-input and error-return contract. */
    {
        const char *null_format = NULL;
        const char *null_string = NULL;
        format_stream invalid_stream = { NULL, NULL };
        FILE *file;

        /* A null format string is invalid when the destination is valid. */
        assert(fmt_printf(null_format) == -(int)FORMAT_INVALID_SPEC);
        file = open_test_file();
        assert(file != NULL);
        assert(fmt_fprintf(file, null_format) == -(int)FORMAT_INVALID_SPEC);
        fclose(file);
        assert(fmt_snprintf(buffer, sizeof buffer, null_format) ==
               -(int)FORMAT_INVALID_SPEC);
        stream.data = &sink;
        stream.write = test_write;
        assert(fmt_streamprintf(&stream, null_format) ==
               -(int)FORMAT_INVALID_SPEC);

        /* Missing or unusable destinations are I/O errors. */
        assert(fmt_fprintf(NULL, "") == -(int)FORMAT_IO_ERROR);
        assert(fmt_streamprintf(NULL, "") == -(int)FORMAT_IO_ERROR);
        assert(fmt_streamprintf(&invalid_stream, "") ==
               -(int)FORMAT_IO_ERROR);

        /* snprintf permits NULL only when capacity is zero. */
        assert(fmt_snprintf(NULL, 0, "literal") == 7);
        assert(fmt_snprintf(NULL, 1, "") == -(int)FORMAT_RANGE_ERROR);

        /* A null C-string argument is invalid; it is not an empty string. */
        assert(fmt_snprintf(buffer, sizeof buffer, "{}", null_string) ==
               -(int)FORMAT_RANGE_ERROR);

        /* The first failure is returned, and bytes already emitted remain. */
        memset(&sink, 0, sizeof sink);
        sink.chunk = 2;
        stream.data = &sink;
        stream.write = test_write;
        assert(fmt_streamprintf(&stream, "prefix {} suffix") ==
               -(int)FORMAT_MISSING_ARGUMENT);
        assert(sink.length == 7);
        assert(memcmp(sink.bytes, "prefix ", 7) == 0);

        memset(buffer, 0, sizeof buffer);
        assert(fmt_snprintf(buffer, sizeof buffer, "prefix {} suffix") ==
               -(int)FORMAT_MISSING_ARGUMENT);
        assert(strcmp(buffer, "prefix ") == 0);

        file = open_test_file();
        assert(file != NULL);
        assert(fmt_fprintf(file, "prefix {} suffix") ==
               -(int)FORMAT_MISSING_ARGUMENT);
        rewind(file);
        memset(buffer, 0, sizeof buffer);
        assert(fread(buffer, 1, 7, file) == 7);
        assert(memcmp(buffer, "prefix ", 7) == 0);
        fclose(file);
    }

    return 0;
}
