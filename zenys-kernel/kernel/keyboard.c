/* PS/2 клавиатура (scan code set 1, US подредба) */
#include "kernel.h"

static const char normal[128] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0, 'a','s','d','f','g','h','j','k','l',';','\'','`',
    0, '\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' '
};
static const char shifted[128] = {
    0, 27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0, 'A','S','D','F','G','H','J','K','L',':','"','~',
    0, '|','Z','X','C','V','B','N','M','<','>','?', 0,
    '*', 0, ' '
};

#define BUF 256
static volatile uint16_t buf[BUF];
static volatile unsigned head, tail;
static int shift, caps, ext;

static void push(uint16_t c) {
    unsigned next = (head + 1) % BUF;
    if (next != tail) { buf[head] = c; head = next; }
}

void keyboard_init(void) { while (inb(0x64) & 1) inb(0x60); }

void keyboard_irq(void) {
    uint8_t sc = inb(0x60);
    if (sc == 0xE0) { ext = 1; return; }
    if (ext) {                                    /* разширени клавиши */
        ext = 0;
        if (sc == 0x5B || sc == 0x5C) push(KEY_WIN);
        return;
    }
    if (sc == 0x2A || sc == 0x36) { shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { shift = 0; return; }
    if (sc == 0x3A) { caps = !caps; return; }
    if (sc & 0x80) return;                      /* отпускане на клавиш */
    char c = shift ? shifted[sc] : normal[sc];
    if (caps && c >= 'a' && c <= 'z') c -= 32;
    else if (caps && c >= 'A' && c <= 'Z') c += 32;
    if (c) push((uint8_t)c);
}

int keyboard_getchar(void) {
    if (head == tail) return -1;
    uint16_t c = buf[tail];
    tail = (tail + 1) % BUF;
    return c;
}
