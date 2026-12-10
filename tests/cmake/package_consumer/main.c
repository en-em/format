#include <format/print.h>

#include <string.h>

int main(void)
{
    char buffer[16];
    int result = fmt_snprintf(buffer, sizeof(buffer), "hello {}!", "world");

    return result == 12 && strcmp(buffer, "hello world!") == 0 ? 0 : 1;
}
