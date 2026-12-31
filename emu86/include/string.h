#pragma once
#include <stddef.h>
void *memcpy(void *restrict dst, const void *restrict src, size_t n);
void *memset(void *dst, int c, size_t n);
void *memchr(const void *p, int c, size_t n);
int strcmp(const char *a, const char *b);
