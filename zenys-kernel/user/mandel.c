#include "zenys.h"

/* Фракталът на Манделброт с дробни числа (double) – проверява, че ядрото
   пази FPU/SSE регистрите на всяка програма при смяна на задачите */
int main(void) {
    const char *shades = " .:-=+*#%@";
    char line[72];
    for (int y = 0; y < 22; y++) {
        for (int x = 0; x < 70; x++) {
            double cr = -2.2 + x * (3.2 / 70), ci = -1.2 + y * (2.4 / 22), zr = 0, zi = 0;
            int it = 0;
            while (it < 60 && zr * zr + zi * zi < 4.0) {
                double t = zr * zr - zi * zi + cr;
                zi = 2.0 * zr * zi + ci;
                zr = t;
                it++;
            }
            line[x] = it == 60 ? '@' : shades[it % 9];
        }
        line[70] = '\n';
        write(line, 71);
    }
    return 0;
}
