/* Zenys – библиотека за потребителски програми (системни извиквания през int 0x80) */
#pragma once
typedef unsigned long size_t;

static inline long syscall3(long n, long a, long b, long c) {
    long r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "memory");
    return r;
}

static inline size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static inline void exit(int code)        { syscall3(0, code, 0, 0); for (;;) {} }
static inline long write(const char *s, size_t n) { return syscall3(1, (long)s, (long)n, 0); }
static inline void print(const char *s)  { write(s, strlen(s)); }
static inline void sleep_ms(long ms)     { syscall3(2, ms, 0, 0); }
static inline long getpid(void)          { return syscall3(3, 0, 0, 0); }
static inline long uptime_ms(void)       { return syscall3(4, 0, 0, 0); }
static inline void yield(void)           { syscall3(5, 0, 0, 0); }

static inline void print_num(long v) {
    char b[24]; int i = 0, neg = v < 0;
    unsigned long u = neg ? -(unsigned long)v : (unsigned long)v;
    do { b[i++] = '0' + u % 10; u /= 10; } while (u);
    if (neg) b[i++] = '-';
    char o[24]; int k = 0;
    while (i) o[k++] = b[--i];
    write(o, k);
}

int main(void);
