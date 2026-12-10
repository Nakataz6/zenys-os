#include "zenys.h"

/* Върти се безкрайно, без да спира доброволно. Планировчикът пак дава време
   на останалите програми и на десктопа. Спира се с: kill <pid> */
int main(void) {
    print("spin: въртя се безкрайно. Спрете ме с: kill "); print_num(getpid()); print("\n");
    volatile unsigned long n = 0;
    for (;;) n++;
}
