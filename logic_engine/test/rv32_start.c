/*
 * The few C library pieces the tests use, for rv32_run.py. Not needed with a PC compiler, which
 * brings its own.
 */
#include <stddef.h>

static long systemCall(long number, long a, long b, long c)
{
    register long a0 __asm__("a0") = a;
    register long a1 __asm__("a1") = b;
    register long a2 __asm__("a2") = c;
    register long a7 __asm__("a7") = number;
    __asm__ volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a7) : "memory");
    return a0;
}

int putchar(int c)
{
    char byte = (char)c;
    systemCall(64, 1, (long)&byte, 1);
    return c;
}

int getchar(void)
{
    static char buffer[512];
    static long used, filled;
    if (used == filled) {
        filled = systemCall(63, 0, (long)buffer, sizeof buffer);
        used = 0;
        if (filled <= 0) { filled = 0; return -1; }
    }
    return (unsigned char)buffer[used++];
}

void *memset(void *to, int value, size_t count)
{
    unsigned char *p = to;
    while (count--) *p++ = (unsigned char)value;
    return to;
}

void *memcpy(void *restrict to, const void *restrict from, size_t count)
{
    unsigned char *p = to;
    const unsigned char *q = from;
    while (count--) *p++ = *q++;
    return to;
}

int memcmp(const void *a, const void *b, size_t count)
{
    const unsigned char *p = a, *q = b;
    for (; count--; p++, q++)
        if (*p != *q) return *p - *q;
    return 0;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}

int main(void);

__attribute__((used)) void _start(void)
{
    systemCall(93, main(), 0, 0);
}
