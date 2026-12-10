/* PS/2 клавиатура (scan code set 1): US подредба + българска фонетична (Alt+Shift) */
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
static int shift, caps, ext, ctrl, alt, bg;

/* българска фонетична подредба: латински клавиш -> малка буква на кирилица */
static const struct { char k; uint16_t cp; } phon[] = {
    {'q',0x44F},{'w',0x432},{'e',0x435},{'r',0x440},{'t',0x442},{'y',0x44A},{'u',0x443},{'i',0x438},
    {'o',0x43E},{'p',0x43F},{'[',0x448},{']',0x449},{'a',0x430},{'s',0x441},{'d',0x434},{'f',0x444},
    {'g',0x433},{'h',0x445},{'j',0x439},{'k',0x43A},{'l',0x43B},{'z',0x437},{'x',0x44C},{'c',0x446},
    {'v',0x436},{'b',0x431},{'n',0x43D},{'m',0x43C},{'`',0x447},{'\\',0x44E},
};

int keyboard_layout_bg(void) { return bg; }
void keyboard_toggle_layout(void) { bg = !bg; }

static void push(uint16_t c) {
    unsigned next = (head + 1) % BUF;
    if (next != tail) { buf[head] = c; head = next; }
}

void keyboard_init(void) { for (int i = 0; i < 64 && inb(0x64) != 0xFF && (inb(0x64) & 1); i++) inb(0x60); }

static void scancode(uint8_t sc);
void keyboard_irq(void) { scancode(inb(0x60)); }

/* кодове от USB клавиатура (преведени към същите scan codes) */
void keyboard_scancode(uint8_t sc) { uint64_t f = irq_save(); scancode(sc); irq_restore(f); }

static void scancode(uint8_t sc) {
    if (sc == 0xE0) { ext = 1; return; }
    if (ext) {                                    /* разширени клавиши */
        ext = 0;
        switch (sc) {
        case 0x5B: case 0x5C: push(KEY_WIN); break;
        case 0x48: push(KEY_UP); break;    case 0x50: push(KEY_DOWN); break;
        case 0x4B: push(KEY_LEFT); break;  case 0x4D: push(KEY_RIGHT); break;
        case 0x47: push(KEY_HOME); break;  case 0x4F: push(KEY_END); break;
        case 0x53: push(KEY_DEL); break;
        case 0x35: push('/'); break;       case 0x1C: push('\n'); break;   /* цифров блок */
        case 0x49: push(KEY_PGUP); break;  case 0x51: push(KEY_PGDN); break;
        case 0x1D: ctrl = 1; break;        case 0x9D: ctrl = 0; break;
        case 0x38: alt = 1; break;         case 0xB8: alt = 0; break;
        }
        return;
    }
    if (sc == 0x2A || sc == 0x36) { if (alt && !shift) bg = !bg; shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { shift = 0; return; }
    if (sc == 0x38) { if (shift && !alt) bg = !bg; alt = 1; return; }
    if (sc == 0xB8) { alt = 0; return; }
    if (sc == 0x1D) { ctrl = 1; return; }
    if (sc == 0x9D) { ctrl = 0; return; }
    if (sc == 0x3A) { caps = !caps; return; }
    if (sc & 0x80) return;                      /* отпускане на клавиш */
    if (ctrl) { if (sc == 0x1F) push(KEY_CTRL_S); return; }
    if (sc >= 0x47 && sc <= 0x53) {              /* цифров блок (Num Lock) */
        static const char kp[] = "789-456+1230.";
        push((uint8_t)kp[sc - 0x47]);
        return;
    }
    char base = normal[sc];
    int upper = shift ^ caps;
    if (bg) {
        for (unsigned i = 0; i < sizeof(phon) / sizeof(phon[0]); i++)
            if (phon[i].k == base) { push(upper ? phon[i].cp - 0x20 : phon[i].cp); return; }
    }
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
