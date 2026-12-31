// The system call of TurboDOS-Zig, and the few functions of the C library that
// EMU86 and cpu.c use.
#include "emu86.h"

#include "../src/utils.h"
#include <stdlib.h>

uintptr_t sys_call(unsigned func, uintptr_t a0, uintptr_t a1)
{
#if defined(__x86_64__)
    uintptr_t ret;
    __asm__ volatile("int $0x30"
                     : "=a"(ret)
                     : "a"((uintptr_t)func), "D"(a0), "S"(a1), "d"((uintptr_t)0)
                     : "memory");
    return ret;
#elif defined(__riscv)
    register uintptr_t r0 __asm__("a0") = a0;
    register uintptr_t r1 __asm__("a1") = a1;
    register uintptr_t r2 __asm__("a2") = 0;
    register uintptr_t r7 __asm__("a7") = func;
    __asm__ volatile("ecall" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return r0;
#else
#error "EMU86: no system call for this processor"
#endif
}

// --- C library --------------------------------------------------------------
// Built with -fno-builtin, or the compiler could turn these into calls to
// themselves.

void *memcpy(void *restrict dst, const void *restrict src, size_t n)
{
    uint8_t *d = dst;
    const uint8_t *s = src;
    while(n--)
        *d++ = *s++;
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    uint8_t *d = dst;
    while(n--)
        *d++ = c;
    return dst;
}

void *memchr(const void *p, int c, size_t n)
{
    for(const uint8_t *s = p; n; n--, s++)
        if(*s == (uint8_t)c)
            return (void *)s;
    return 0;
}

int strcmp(const char *a, const char *b)
{
    while(*a && *a == *b)
        a++, b++;
    return (uint8_t)*a - (uint8_t)*b;
}

#if defined(__riscv) && __riscv_xlen == 32
// 64-bit division, for DIV and IDIV.  cpu.c has already excluded a divisor
// of 0.
static uint64_t divide(uint64_t n, uint64_t d, uint64_t *rem)
{
    uint64_t q = 0, r = 0;
    for(int i = 63; i >= 0; i--)
    {
        r = r << 1 | ((n >> i) & 1);
        if(r >= d)
        {
            r -= d;
            q |= (uint64_t)1 << i;
        }
    }
    *rem = r;
    return q;
}

int64_t __divdi3(int64_t a, int64_t b)
{
    uint64_t r, q = divide(a < 0 ? -(uint64_t)a : (uint64_t)a,
                           b < 0 ? -(uint64_t)b : (uint64_t)b, &r);
    return (a < 0) != (b < 0) ? -q : q;
}

int64_t __moddi3(int64_t a, int64_t b)
{
    uint64_t r;
    divide(a < 0 ? -(uint64_t)a : (uint64_t)a, b < 0 ? -(uint64_t)b : (uint64_t)b, &r);
    return a < 0 ? -r : r;
}
#endif

// cpu.c halts with a text and exit().
int printf(const char *format, ...)
{
    message("\r\nEMU86: ");
    message(format);
    return 0;
}

void exit(int code)
{
    (void)code;
    end_program(0);
}

// The speed limit of cpu.c is off, as without EMU2_CPU_SPEED.
char *getenv(const char *name)
{
    (void)name;
    return 0;
}

int atoi(const char *s)
{
    (void)s;
    return 0;
}

int usleep(unsigned us)
{
    (void)us;
    return 0;
}

void emu_get_time(EMU_CLOCK_TYPE *ret)
{
    ret->tv_sec = 0;
    ret->tv_nsec = 0;
}

void emu_advance_time(int us, EMU_CLOCK_TYPE *tm)
{
    (void)us;
    (void)tm;
}

int emu_compare_time(EMU_CLOCK_TYPE *target)
{
    (void)target;
    return 1;
}
