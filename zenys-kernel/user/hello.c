#include "zenys.h"

int main(void) {
    print("Здравей! Аз съм програма в потребителски режим (ring 3).\n");
    print("Моят PID е ");
    print_num(getpid());
    print(". Имам собствена памет, отделена от ядрото.\n");
    return 0;
}
