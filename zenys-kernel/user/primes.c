#include "zenys.h"

#define N 1000000
static unsigned char composite[N];

/* Решето на Ератостен: колко прости числа има под един милион */
int main(void) {
    long t0 = uptime_ms(), count = 0;
    for (long i = 2; i < N; i++) {
        if (composite[i]) continue;
        count++;
        for (long j = i * i; j < N; j += i) composite[j] = 1;
    }
    print("primes: под 1 000 000 има "); print_num(count);
    print(" прости числа (за "); print_num(uptime_ms() - t0); print(" ms)\n");
    return 0;
}
