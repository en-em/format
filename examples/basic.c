#include <format/print.h>

#include <stdio.h>
#include <string.h>

int main(void)
{
    char message[64];

    if (fmt_printf("Hello, {}! The answer is {}.\n", "world", 42) < 0) {
        return 1;
    }

    if (fmt_snprintf(message, sizeof message, "User: {:>8s}", "Ada") < 0) {
        return 1;
    }

    if (strcmp(message, "User:      Ada") != 0) {
        return 1;
    }

    puts(message);
    return 0;
}
