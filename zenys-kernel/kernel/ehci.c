/* USB 2 (EHCI) и телефон като мрежова карта (RNDIS, „USB тетъринг“ на Android).
 *
 * EHCI: контролерът обхожда „асинхронен списък“ от опашки (QH), по една за всяка крайна точка
 * на устройството; във всяка опашка слагаме описания на пренос (qTD). Работим без прекъсвания:
 * гледаме кога описанието вече не е „активно“.
 * Устройствата с по-ниска скорост (клавиатури, мишки) се дават на придружаващия контролер (UHCI).
 *
 * RNDIS: команди през управляващата точка (SEND/GET_ENCAPSULATED), а кадрите по двете bulk точки
 * с 44-байтова заглавна част (REMOTE_NDIS_PACKET_MSG). */
#include "kernel.h"
#include "fs.h"
#include "net.h"
#include "sched.h"

/* оперативни регистри */
#define USBCMD     0x00
#define USBSTS     0x04
#define USBINTR    0x08
#define CTRLDSSEG  0x10
#define PERIODIC   0x14
#define ASYNCLIST  0x18
#define CONFIGFLAG 0x40
#define PORTSC     0x44
#define PS_CCS   (1u << 0)
#define PS_CSC   (1u << 1)
#define PS_PE    (1u << 2)
#define PS_PEC   (1u << 3)
#define PS_OCC   (1u << 5)
#define PS_PR    (1u << 8)
#define PS_PP    (1u << 12)
#define PS_OWNER (1u << 13)
#define PS_RWC   (PS_CSC | PS_PEC | PS_OCC)

#define T_ACTIVE 0x80
#define T_HALTED 0x40
#define T_ERRS   0x7C          /* halted, буфер, babble, предаване, пропуснат микрокадър */
#define PID_OUT   0
#define PID_IN    1
#define PID_SETUP 2

struct qtd {
    volatile uint32_t next, alt, token, buf[5], bufhi[5], pad[3];
};
struct qh {
    volatile uint32_t link, ep, caps, cur;
    volatile uint32_t next, alt, token, buf[5], bufhi[5], pad[11];
};

#define MAXHC 4
struct hc {
    volatile uint8_t *cap, *op;
    int nports, next_addr;
    uint32_t seen;              /* портове, на които вече сме видели устройство */
    struct qh *head, *ep0, *bin, *bout;
    struct qtd *td;             /* 0-2 управление, 3 приемане, 4-5 изпращане */
    uint8_t *setup, *cbuf, *obuf, *ibuf[2];
};
static struct hc hcs[MAXHC];
static int nhc;
char ehci_diag[160];

static uint32_t r32(volatile uint8_t *b, int o) { return *(volatile uint32_t *)(b + o); }
static void w32(volatile uint8_t *b, int o, uint32_t v) { *(volatile uint32_t *)(b + o) = v; }
static uint64_t now_ms(void) { return timer_ticks() * 10; }
static void udelay(uint32_t us) { while (us--) inb(0x80); }
static void *pages(int n) { void *p = pmm_alloc_aligned(n, 1); if (p) memset(p, 0, n * 4096); return p; }
static uint32_t phys(const volatile void *p) { return (uint32_t)(uint64_t)p; }

/* ---------------- опашки и преноси ---------------- */
static void qh_idle(struct qh *q) {
    q->cur = 0; q->next = 1; q->alt = 1; q->token = 0;
    for (int i = 0; i < 5; i++) { q->buf[i] = 0; q->bufhi[i] = 0; }
}

static void td_fill(struct qtd *t, int pid, const void *buf, uint32_t len, int toggle, int ioc) {
    t->next = 1; t->alt = 1;
    uint32_t a = phys(buf);
    t->buf[0] = a;
    for (int i = 1; i < 5; i++) t->buf[i] = (a & ~0xFFFu) + i * 4096;
    for (int i = 0; i < 5; i++) t->bufhi[i] = 0;
    t->token = (uint32_t)toggle << 31 | len << 16 | (uint32_t)ioc << 15 | 3u << 10 | (uint32_t)pid << 8 | T_ACTIVE;
}

static void qh_start(struct qh *q, struct qtd *first) {
    __sync_synchronize();
    if (q->token & T_HALTED) q->token &= 0x80000000u;    /* махаме спирането, пазим четността */
    q->next = phys(first);
    __sync_synchronize();
}

/* чака описанието да приключи; 0 = готово, -1 = грешка, -2 = изтекло време */
static int td_wait(struct qtd *t, int ms, int sleep) {
    uint64_t end = now_ms() + ms;
    for (uint32_t n = 0;; n++) {
        uint32_t tk = t->token;
        if (!(tk & T_ACTIVE)) return (tk & T_ERRS) ? -1 : 0;
        if (tk & T_HALTED) return -1;
        if (sleep) { if (now_ms() > end) return -2; sched_yield(); }
        else { if (n > (uint32_t)ms * 1000) return -2; udelay(1); }
    }
}

/* управляващ пренос по точка 0; връща прехвърлените байтове или -1 */
static int control(struct hc *h, int addr, uint8_t rt, uint8_t req, uint16_t val, uint16_t idx, uint16_t len, void *data) {
    if (len > 4096) return -1;
    struct qh *q = h->ep0;
    struct qtd *s = &h->td[0], *d = &h->td[1], *st = &h->td[2];
    int in = rt & 0x80;
    uint8_t *p = h->setup;
    p[0] = rt; p[1] = req; p[2] = val; p[3] = val >> 8; p[4] = idx; p[5] = idx >> 8; p[6] = len; p[7] = len >> 8;
    if (!in && len) memcpy(h->cbuf, data, len);
    q->ep = (uint32_t)addr | 2u << 12 | 1u << 14 | 64u << 16;   /* висока скорост, четност от описанията */
    q->token = 0;
    td_fill(s, PID_SETUP, p, 8, 0, 0);
    td_fill(st, in && len ? PID_OUT : PID_IN, h->cbuf, 0, 1, 1);
    if (len) {
        td_fill(d, in ? PID_IN : PID_OUT, h->cbuf, len, 1, 0);
        d->next = phys(st); d->alt = phys(st);
        s->next = phys(d);
    } else s->next = phys(st);
    qh_start(q, s);
    int r = td_wait(st, 1000, 1);
    if (r) {
        s->token &= ~T_ACTIVE; d->token &= ~T_ACTIVE; st->token &= ~T_ACTIVE;
        q->next = 1; q->token = 0;                         /* точка 0 не остава спряна */
        return -1;
    }
    int got = len ? (int)(len - ((d->token >> 16) & 0x7FFF)) : 0;
    if (in && got > 0) memcpy(data, h->cbuf, got);
    return got;
}

/* ---------------- контролер ---------------- */
static void bios_handoff(int b, int d, int f, uint32_t hccparams) {
    int eecp = (hccparams >> 8) & 0xFF;
    for (int n = 0; eecp >= 0x40 && n < 8; n++) {
        uint32_t v = pci_read(b, d, f, eecp);
        if ((v & 0xFF) == 1) {                             /* USBLEGSUP */
            pci_write(b, d, f, eecp, v | (1u << 24));      /* ОС иска контролера */
            for (int t = 0; t < 1000 && (pci_read(b, d, f, eecp) & (1u << 16)); t++) udelay(1000);
            pci_write(b, d, f, eecp, (pci_read(b, d, f, eecp) & ~(1u << 16)) | (1u << 24));
            pci_write(b, d, f, eecp + 4, 0);               /* без SMI от BIOS */
            return;
        }
        eecp = (v >> 8) & 0xFF;
    }
}

static int hc_init(struct hc *h, int b, int d, int f) {
    pci_write(b, d, f, 0x04, (pci_read(b, d, f, 0x04) & 0xFFFF) | 0x06);
    uint32_t bar = pci_read(b, d, f, 0x10);
    if (bar & 1) return 0;
    uint64_t base = bar & ~0xFULL;
    if (((bar >> 1) & 3) == 2) base |= (uint64_t)pci_read(b, d, f, 0x14) << 32;
    h->cap = mmio_map(base, 0x1000);
    if (!h->cap) return 0;
    h->op = h->cap + (r32(h->cap, 0) & 0xFF);
    uint32_t hcs = r32(h->cap, 4), hcc = r32(h->cap, 8);
    h->nports = hcs & 0xF;
    bios_handoff(b, d, f, hcc);

    w32(h->op, USBCMD, r32(h->op, USBCMD) & ~1u);         /* спиране */
    for (int t = 0; t < 100 && !(r32(h->op, USBSTS) & (1u << 12)); t++) udelay(1000);
    w32(h->op, USBCMD, 2);                                 /* рестарт */
    for (int t = 0; t < 250 && (r32(h->op, USBCMD) & 2); t++) udelay(1000);
    if (r32(h->op, USBCMD) & 2) return 0;

    uint8_t *mem = pages(1);
    h->td = pages(1);
    h->setup = pages(1);
    h->cbuf = pages(1);
    h->obuf = pages(1);
    h->ibuf[0] = pages(4);
    h->ibuf[1] = pages(4);
    if (!mem || !h->td || !h->setup || !h->cbuf || !h->obuf || !h->ibuf[0] || !h->ibuf[1]) return 0;
    h->head = (struct qh *)mem; h->ep0 = (struct qh *)(mem + 128);
    h->bin = (struct qh *)(mem + 256); h->bout = (struct qh *)(mem + 384);
    struct qh *all[4] = { h->head, h->ep0, h->bin, h->bout };
    for (int i = 0; i < 4; i++) {
        qh_idle(all[i]);
        all[i]->caps = 1u << 30;
        all[i]->link = phys(all[(i + 1) % 4]) | 2;
    }
    h->head->ep = 1u << 15 | 2u << 12 | 64u << 16;       /* начало на списъка */
    h->head->token = T_HALTED;

    w32(h->op, USBINTR, 0);
    if (hcc & 1) w32(h->op, CTRLDSSEG, 0);
    w32(h->op, PERIODIC, 0);
    w32(h->op, ASYNCLIST, phys(h->head));
    w32(h->op, USBCMD, 8u << 16 | 1u << 5 | 1);           /* ASE, RS */
    w32(h->op, CONFIGFLAG, 1);                             /* портовете – към EHCI */
    for (int t = 0; t < 100 && (r32(h->op, USBSTS) & (1u << 12)); t++) udelay(1000);
    if (hcs & (1u << 4))                                   /* захранване на портовете */
        for (int p = 0; p < h->nports; p++) w32(h->op, PORTSC + p * 4, (r32(h->op, PORTSC + p * 4) & ~PS_RWC) | PS_PP);
    h->next_addr = 1;
    return 1;
}

int ehci_init(void) {
    for (int b = 0; b < 256 && nhc < MAXHC; b++)
        for (int d = 0; d < 32 && nhc < MAXHC; d++)
            for (int f = 0; f < 8 && nhc < MAXHC; f++) {
                uint32_t id = pci_read(b, d, f, 0);
                if ((id & 0xFFFF) == 0xFFFF) { if (f == 0) break; continue; }
                if ((pci_read(b, d, f, 8) >> 8) != 0x0C0320) continue;
                if (hc_init(&hcs[nhc], b, d, f)) nhc++;
            }
    int ports = 0;
    for (int i = 0; i < nhc; i++) ports += hcs[i].nports;
    if (nhc) ksprintf(ehci_diag, "USB 2: %d controller(s), %d ports; phone not connected", nhc, ports);
    return nhc;
}

/* ---------------- RNDIS ---------------- */
static struct {
    int active;
    struct hc *h;
    int port, addr, ctrl_if, ep_in, ep_out, mps_in, mps_out;
    uint32_t reqid, max_xfer;
    int q;                       /* в кой от двата буфера чака приемането */
    uint8_t *pend; int pend_off, pend_end;
    uint64_t rx_err, tx_err;
    char name[40];
} rn;

static uint32_t g32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void p32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* команда и отговор; връща дължината на отговора или -1 */
static int rndis_cmd(uint8_t *msg, int len, uint8_t *resp) {
    struct hc *h = rn.h;
    p32(msg + 8, ++rn.reqid);
    uint32_t want = g32(msg) | 0x80000000u;
    if (control(h, rn.addr, 0x21, 0x00, 0, rn.ctrl_if, len, msg) < 0) return -1;
    for (int t = 0; t < 100; t++) {
        int n = control(h, rn.addr, 0xA1, 0x01, 0, rn.ctrl_if, 1024, resp);
        if (n >= 16 && g32(resp) == want && g32(resp + 8) == rn.reqid) return n;
        ksleep(10);
    }
    return -1;
}

static void rx_queue(void) {
    struct hc *h = rn.h;
    struct qtd *t = &h->td[3];
    td_fill(t, PID_IN, h->ibuf[rn.q], 16384, 0, 1);
    qh_start(h->bin, t);
}

int rndis_link(void) { return rn.active; }

int rndis_send(const void *data, int len) {
    if (!rn.active || len > 1514) return -1;
    struct hc *h = rn.h;
    uint64_t f = irq_save();
    struct qtd *t = &h->td[4], *z = &h->td[5];
    if (td_wait(t, 50, 0) == -2) { t->token &= ~T_ACTIVE; z->token &= ~T_ACTIVE; }   /* предишният не е минал */
    uint8_t *b = h->obuf;
    memset(b, 0, 44);
    p32(b, 1); p32(b + 4, 44 + len); p32(b + 8, 36); p32(b + 12, len);
    memcpy(b + 44, data, len);
    int total = 44 + len;
    td_fill(t, PID_OUT, b, total, 0, 1);
    if (total % rn.mps_out == 0) {                         /* кратно на пакета: нужен е празен пакет накрая */
        td_fill(z, PID_OUT, b, 0, 0, 1);
        t->next = phys(z);
    }
    qh_start(h->bout, t);
    int r = td_wait(total % rn.mps_out == 0 ? z : t, 50, 0);
    irq_restore(f);
    if (r) { rn.tx_err++; return -1; }
    return 0;
}

int rndis_recv(void *buf) {
    if (!rn.active) return 0;
    struct hc *h = rn.h;
    for (;;) {
        while (rn.pend && rn.pend_off + 44 <= rn.pend_end) {   /* следващ кадър от вече приетия пренос */
            uint8_t *m = rn.pend + rn.pend_off;
            uint32_t type = g32(m), mlen = g32(m + 4), doff = g32(m + 8), dlen = g32(m + 12);
            if (type != 1 || mlen < 44 || rn.pend_off + (int)mlen > rn.pend_end) { rn.pend = 0; break; }
            rn.pend_off += mlen;
            if (8 + doff + dlen > mlen || dlen > 1514 || dlen < 14) { rn.rx_err++; return -1; }
            memcpy(buf, m + 8 + doff, dlen);
            return dlen;
        }
        rn.pend = 0;
        struct qtd *t = &h->td[3];
        uint32_t tk = t->token;
        if (tk & T_ACTIVE) return 0;
        int n = 16384 - ((tk >> 16) & 0x7FFF);
        uint8_t *done = h->ibuf[rn.q];
        rn.q ^= 1;
        rx_queue();                                        /* следващият пренос – в другия буфер */
        if (tk & T_ERRS) { rn.rx_err++; return -1; }
        rn.pend = done; rn.pend_off = 0; rn.pend_end = n;
    }
}

void rndis_info(void) {
    kprintf("  [usb] %s, port %d, addr %d, endpoints %x/%x, errors rx %lu tx %lu\n", rn.name, rn.port + 1, rn.addr,
            rn.ep_in, rn.ep_out, rn.rx_err, rn.tx_err);
}

static int rndis_start(void) {
    struct hc *h = rn.h;
    uint8_t *msg = pages(1), *resp = msg + 2048;
    if (!msg) return 0;
    memset(msg, 0, 64);
    p32(msg, 2); p32(msg + 4, 24); p32(msg + 12, 1); p32(msg + 16, 0); p32(msg + 20, 16384);   /* INITIALIZE */
    int n = rndis_cmd(msg, 24, resp);
    if (n < 40 || g32(resp + 12) != 0) { ksprintf(ehci_diag, "USB 2: %s: RNDIS initialize failed (%d)", rn.name, n); return 0; }
    rn.max_xfer = g32(resp + 36);

    memset(msg, 0, 64);
    p32(msg, 4); p32(msg + 4, 28); p32(msg + 12, 0x01010101);   /* QUERY: постоянен MAC адрес */
    n = rndis_cmd(msg, 28, resp);
    if (n < 24 || g32(resp + 12) != 0 || g32(resp + 16) < 6 || 8 + g32(resp + 20) + 6 > (uint32_t)n) {
        ksprintf(ehci_diag, "USB 2: %s: no MAC address (%d)", rn.name, n);
        return 0;
    }
    uint8_t mac[6];
    memcpy(mac, resp + 8 + g32(resp + 20), 6);

    memset(msg, 0, 64);
    p32(msg, 5); p32(msg + 4, 32); p32(msg + 12, 0x0001010E); p32(msg + 16, 4); p32(msg + 20, 20);
    p32(msg + 28, 0x0D);                                   /* приемаме: към нас, групови, разпространявани */
    n = rndis_cmd(msg, 32, resp);
    if (n < 16 || g32(resp + 12) != 0) { ksprintf(ehci_diag, "USB 2: %s: packet filter refused", rn.name); return 0; }

    /* опашките за кадрите */
    qh_idle(h->bin); qh_idle(h->bout);
    h->bin->ep = (uint32_t)rn.addr | (uint32_t)(rn.ep_in & 0xF) << 8 | 2u << 12 | (uint32_t)rn.mps_in << 16;
    h->bout->ep = (uint32_t)rn.addr | (uint32_t)(rn.ep_out & 0xF) << 8 | 2u << 12 | (uint32_t)rn.mps_out << 16;
    h->td[4].token = 0; h->td[5].token = 0;
    rn.q = 0; rn.pend = 0;
    rx_queue();

    uint64_t f = irq_save();
    rn.active = 1;
    memcpy(net.mac, mac, 6);
    net.nic = rn.name;
    net.link = rndis_link; net.send = rndis_send; net.recv = rndis_recv; net.info = rndis_info;
    net.has_nic = 1;
    irq_restore(f);
    ksprintf(ehci_diag, "USB 2: %s (USB tethering)", rn.name);
    return 1;
}

/* ---------------- устройства ---------------- */
static int is_rndis_ctrl(const uint8_t *i) {
    return (i[5] == 0xE0 && i[6] == 0x01 && i[7] == 0x03) || (i[5] == 0x02 && i[6] == 0x02 && i[7] == 0xFF) ||
           (i[5] == 0xEF && i[6] == 0x04 && i[7] == 0x01);
}

static void get_string(struct hc *h, int addr, int idx, char *out, int max) {
    uint8_t s[256];
    out[0] = 0;
    if (!idx) return;
    int n = control(h, addr, 0x80, 6, 0x0300 | idx, 0x0409, 255, s);
    if (n < 4) return;
    int k = 0;
    for (int i = 2; i + 1 < n && i < s[0] && k < max - 1; i += 2) out[k++] = s[i + 1] ? '?' : (s[i] >= 32 && s[i] < 127 ? s[i] : '?');
    out[k] = 0;
}

static void attach(struct hc *h, int port) {
    int off = PORTSC + port * 4;
    uint32_t ps = r32(h->op, off);
    if (((ps >> 10) & 3) == 1) { w32(h->op, off, (ps & ~PS_RWC) | PS_OWNER); return; }   /* ниска скорост */
    w32(h->op, off, (ps & ~(PS_RWC | PS_PE)) | PS_PR);
    ksleep(50);
    w32(h->op, off, r32(h->op, off) & ~(PS_RWC | PS_PR));
    for (int t = 0; t < 20 && (r32(h->op, off) & PS_PR); t++) ksleep(1);
    ksleep(10);
    ps = r32(h->op, off);
    if (!(ps & PS_CCS)) return;
    if (!(ps & PS_PE)) { w32(h->op, off, (ps & ~PS_RWC) | PS_OWNER); return; }      /* пълна скорост – към UHCI */

    uint8_t dd[18];
    if (control(h, 0, 0x80, 6, 0x0100, 0, 8, dd) < 8) { ksprintf(ehci_diag, "USB 2: device on port %d does not answer", port + 1); return; }
    int addr = h->next_addr++;
    if (h->next_addr > 120) h->next_addr = 1;
    if (control(h, 0, 0x00, 5, addr, 0, 0, 0) < 0) { ksprintf(ehci_diag, "USB 2: port %d: set address failed", port + 1); return; }
    ksleep(5);
    if (control(h, addr, 0x80, 6, 0x0100, 0, 18, dd) < 18) return;
    char name[40];
    get_string(h, addr, dd[15], name, sizeof(name));
    if (!name[0]) get_string(h, addr, dd[14], name, sizeof(name));
    if (!name[0]) ksprintf(name, "USB %04x:%04x", dd[8] | dd[9] << 8, dd[10] | dd[11] << 8);

    uint8_t c9[9], cfg[1024];
    for (int ci = 0; ci < dd[17] && ci < 4; ci++) {
        if (control(h, addr, 0x80, 6, 0x0200 | ci, 0, 9, c9) < 9) continue;
        int total = c9[2] | c9[3] << 8;
        if (total > 1024) total = 1024;
        if (control(h, addr, 0x80, 6, 0x0200 | ci, 0, total, cfg) < total) continue;
        int ctrl_if = -1, in_data = 0, ep_in = 0, ep_out = 0, mps_in = 512, mps_out = 512;
        for (int o = 0; o + 2 <= total && cfg[o] >= 2; o += cfg[o]) {
            uint8_t *x = cfg + o;
            if (x[1] == 4 && x[0] >= 9) {
                in_data = 0;
                if (is_rndis_ctrl(x) && ctrl_if < 0) ctrl_if = x[2];
                else if (x[5] == 0x0A && ctrl_if >= 0) in_data = 1;
            } else if (x[1] == 5 && x[0] >= 7 && in_data && (x[3] & 3) == 2) {
                if (x[2] & 0x80) { ep_in = x[2]; mps_in = (x[4] | x[5] << 8) & 0x7FF; }
                else { ep_out = x[2]; mps_out = (x[4] | x[5] << 8) & 0x7FF; }
            }
        }
        if (ctrl_if < 0 || !ep_in || !ep_out) continue;
        if (control(h, addr, 0x00, 9, cfg[5], 0, 0, 0) < 0) { ksprintf(ehci_diag, "USB 2: %s: set configuration failed", name); return; }
        ksleep(20);
        rn.h = h; rn.port = port; rn.addr = addr; rn.ctrl_if = ctrl_if;
        rn.ep_in = ep_in; rn.ep_out = ep_out; rn.mps_in = mps_in ? mps_in : 512; rn.mps_out = mps_out ? mps_out : 512;
        rn.rx_err = rn.tx_err = 0;
        memcpy(rn.name, name, sizeof(rn.name));
        if (rndis_start()) net_nic_added();
        return;
    }
    ksprintf(ehci_diag, "USB 2: \"%s\" found; turn on USB tethering on the phone", name);
}

static void detach(struct hc *h, int port) {
    if (!rn.active || rn.h != h || rn.port != port) return;
    uint64_t f = irq_save();
    rn.active = 0;
    h->td[3].token &= ~T_ACTIVE; h->td[4].token &= ~T_ACTIVE; h->td[5].token &= ~T_ACTIVE;
    h->bin->next = 1; h->bout->next = 1;
    irq_restore(f);
    net_nic_removed();
    ksprintf(ehci_diag, "USB 2: %s disconnected", rn.name);
}

/* вика се от задачата "ehci": нови и извадени устройства */
void ehci_service(void) {
    for (int i = 0; i < nhc; i++) {
        struct hc *h = &hcs[i];
        for (int p = 0; p < h->nports && p < 32; p++) {
            int off = PORTSC + p * 4;
            uint32_t ps = r32(h->op, off);
            if (ps & PS_OWNER) continue;
            int first = !(h->seen & (1u << p)) && (ps & PS_CCS);
            if (!(ps & PS_CSC) && !first) continue;
            w32(h->op, off, (ps & ~PS_RWC) | (ps & PS_RWC));   /* изчистваме промените */
            if (ps & PS_CCS) {
                if (ps & PS_CSC) detach(h, p);             /* изваден и включен между две проверки */
                h->seen |= 1u << p;
                ksleep(100);                                   /* устройството се успокоява */
                if (r32(h->op, off) & PS_CCS) attach(h, p);
            } else {
                h->seen &= ~(1u << p);
                detach(h, p);
            }
        }
    }
}

int ehci_present(void) { return nhc; }
