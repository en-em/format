#include "format/print.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

typedef struct test_sink { char bytes[64]; size_t length; size_t chunk; } test_sink;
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
        FILE *f=tmpfile();
        char readback[16]={0};
        assert(f!=NULL);
        n=fmt_fprintf(f,"{} {}", "file", 9);
        assert(n==6);
        rewind(f);
        assert(fread(readback,1,6,f)==6);
        assert(memcmp(readback,"file 9",6)==0);
        fclose(f);
    }
    return 0;
}
