#include "zenys.h"

/* Брои до 10, по едно число на всяка секунда – докато системата прави други неща */
int main(void) {
    long pid = getpid();
    for (int i = 1; i <= 10; i++) {
        print("["); print_num(pid); print("] брояч: "); print_num(i); print(" / 10\n");
        sleep_ms(1000);
    }
    return 0;
}
