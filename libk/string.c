#include "kstring.h"

void *kmemset(void *dst, int value, size_t count) {
    unsigned char *p = (unsigned char *)dst;
    for (size_t i = 0; i < count; ++i) p[i] = (unsigned char)value;
    return dst;
}

void *kmemcpy(void *dst, const void *src, size_t count) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return dst;
}

size_t kstrlen(const char *s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n]) ++n;
    return n;
}

int kstrcmp(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a - (unsigned char)*b;
}

int kstrncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned char ac = (unsigned char)a[i];
        unsigned char bc = (unsigned char)b[i];
        if (ac != bc) return ac - bc;
        if (!ac) return 0;
    }
    return 0;
}

char *kstrcpy(char *dst, const char *src) {
    char *start = dst;
    while ((*dst++ = *src++) != '\0') { }
    return start;
}

int kstrtoi(const char *s, int *out) {
    int value = 0;
    int any = 0;
    if (!s || !*s || !out) return 0;
    while (*s >= '0' && *s <= '9') {
        any = 1;
        value = value * 10 + (*s++ - '0');
    }
    if (*s != '\0' || !any) return 0;
    *out = value;
    return 1;
}

void ku64toa(uint64_t value, char *out, unsigned base) {
    char temp[32];
    size_t n = 0;
    const char digits[] = "0123456789ABCDEF";
    if (base < 2 || base > 16) base = 10;
    do {
        temp[n++] = digits[value % base];
        value /= base;
    } while (value && n < sizeof(temp));
    size_t j = 0;
    while (n) out[j++] = temp[--n];
    out[j] = '\0';
}
