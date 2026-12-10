/* USB 3 контролер (xHCI) и устройства: клавиатура и мишка (HID, boot protocol)
 * и флашки (Mass Storage: Bulk-Only Transport + SCSI). Без прекъсвания: опашката
 * със събития се проверява от usb_poll() и докато чакаме отговор. */
#include "kernel.h"
#include "fs.h"
#include "sched.h"
#include "usb.h"

struct trb { volatile uint32_t p0, p1, status, ctrl; };
struct ring { struct trb *t; int enq, cycle; };

#define RING_N 256
enum { TRB_NORMAL = 1, TRB_SETUP = 2, TRB_DATA = 3, TRB_STATUS = 4, TRB_LINK = 6,
       TRB_ENABLE_SLOT = 9, TRB_DISABLE_SLOT = 10, TRB_ADDRESS = 11, TRB_CONFIG_EP = 12, TRB_EVAL = 13,
       EV_TRANSFER = 32, EV_CMD = 33, EV_PORT = 34 };

static volatile uint8_t *cap, *op, *rt, *db;
static int max_slots, max_ports, csz;
static uint64_t *dcbaa;
static struct ring cmdr;
static struct trb *ev; static int ev_deq, ev_cycle;
static volatile uint32_t port_changes;
static int present;

#define MAXDEV 16
enum { D_NONE, D_KBD, D_MOUSE, D_MSD, D_HUB, D_OTHER };
struct usbdev {
    int used, slot, port, speed, kind, iface;
    struct usbdev *parent;            /* хъбът, в който е включено (0 = направо в компютъра) */
    int hport, depth;                 /* порт на хъба; ниво */
    uint32_t route;                   /* route string за xHCI */
    int tt_slot, tt_port;             /* Transaction Translator за бавни устройства зад USB 2 хъб */
    int hub_ports;
    uint8_t *in, *out, *buf;          /* входен/изходен контекст, буфер за данни */
    struct ring ep0, ring_in, ring_out;
    int dci_in, dci_out, mps_in, mps_out;
    uint64_t int_trb;                 /* очакваният отговор от HID */
    uint8_t prev[8];
    uint64_t repeat_at; uint8_t repeat_key;
    uint32_t tag, blocks;
    char name[48];
};
static struct usbdev devs[MAXDEV];
struct usb_info usb;

static uint32_t r32(volatile uint8_t *b, int o) { return *(volatile uint32_t *)(b + o); }
static void w32(volatile uint8_t *b, int o, uint32_t v) { *(volatile uint32_t *)(b + o) = v; }
static void w64(volatile uint8_t *b, int o, uint64_t v) { w32(b, o, (uint32_t)v); w32(b, o + 4, (uint32_t)(v >> 32)); }
static uint64_t now_ms(void) { return timer_ticks() * 10; }

static void *page(int n) { void *p = pmm_alloc_aligned(n, 1); if (p) memset(p, 0, n * 4096); return p; }

/* ---- ключ: само една задача работи с контролера ---- */
static volatile int lockv;
static void lock(void) { while (__sync_lock_test_and_set(&lockv, 1)) sched_yield(); }
static int trylock(void) { return !__sync_lock_test_and_set(&lockv, 1); }
static void unlock(void) { __sync_lock_release(&lockv); }

/* ---- пръстени ---- */
static int ring_init(struct ring *r) {
    r->t = page(1);
    if (!r->t) return -1;
    r->enq = 0; r->cycle = 1;
    struct trb *l = &r->t[RING_N - 1];
    l->p0 = (uint32_t)(uint64_t)r->t; l->p1 = 0;
    l->ctrl = (TRB_LINK << 10) | 2;                     /* Toggle Cycle */
    return 0;
}

static uint64_t ring_push(struct ring *r, uint32_t p0, uint32_t p1, uint32_t status, uint32_t ctrl) {
    struct trb *t = &r->t[r->enq];
    t->p0 = p0; t->p1 = p1; t->status = status;
    __asm__ volatile("" ::: "memory");
    t->ctrl = (ctrl & ~1u) | r->cycle;
    uint64_t addr = (uint64_t)t;
    if (++r->enq == RING_N - 1) {                       /* стигнахме връзката към началото */
        struct trb *l = &r->t[RING_N - 1];
        l->ctrl = (l->ctrl & ~1u) | r->cycle;
        r->cycle ^= 1; r->enq = 0;
    }
    return addr;
}

static void ring_db(int slot, int target) { w32(db, slot * 4, target); }

/* ---- събития ---- */
static volatile uint64_t wait_trb;
static volatile int wait_done, wait_cc, wait_slot;
static volatile uint32_t wait_rem;

static void hid_report(struct usbdev *d, int len);

static void process_events(void) {
    int n = 0;
    while ((ev[ev_deq].ctrl & 1) == (uint32_t)ev_cycle && n++ < 512) {
        struct trb *e = &ev[ev_deq];
        int type = (e->ctrl >> 10) & 63;
        uint64_t ptr = e->p0 | (uint64_t)e->p1 << 32;
        int cc = e->status >> 24;
        if ((type == EV_CMD || type == EV_TRANSFER) && ptr == wait_trb && wait_trb) {
            wait_cc = cc; wait_rem = e->status & 0xFFFFFF; wait_slot = e->ctrl >> 24; wait_done = 1;
        } else if (type == EV_TRANSFER) {
            for (int i = 0; i < MAXDEV; i++)
                if (devs[i].used && devs[i].int_trb == ptr) {
                    struct usbdev *d = &devs[i];
                    if (cc == 1 || cc == 13) hid_report(d, d->mps_in - (e->status & 0xFFFFFF));
                    if (cc == 1 || cc == 13) {                 /* следващият отчет */
                        d->int_trb = ring_push(&d->ring_in, (uint32_t)(uint64_t)d->buf, 0, d->mps_in, (TRB_NORMAL << 10) | (1 << 5) | (1 << 2));
                        ring_db(d->slot, d->dci_in);
                    } else d->int_trb = 0;
                }
        } else if (type == EV_PORT) port_changes |= 1u << ((e->p0 >> 24) & 31);
        if (++ev_deq == RING_N) { ev_deq = 0; ev_cycle ^= 1; }
    }
    if (n) w64(rt, 0x20 + 0x18, (uint64_t)&ev[ev_deq] | 8);
}

static int wait_for(uint64_t trb, int ms) {
    for (uint64_t end = now_ms() + ms; now_ms() < end;) {
        process_events();
        if (wait_done) { wait_trb = 0; return wait_cc; }
        for (volatile int i = 0; i < 200; i++) {}
    }
    (void)trb;
    wait_trb = 0;
    return -1;
}

static int command(uint32_t p0, uint32_t p1, uint32_t status, uint32_t ctrl) {
    wait_done = 0;
    wait_trb = ring_push(&cmdr, p0, p1, status, ctrl);
    ring_db(0, 0);
    return wait_for(wait_trb, 1000);
}

/* ---- контролни заявки (EP0) ---- */
static int control(struct usbdev *d, uint8_t rt_, uint8_t req, uint16_t val, uint16_t idx, uint16_t len, void *data) {
    int in = rt_ & 0x80;
    if (len > 4096) return -1;
    if (!in && len) memcpy(d->buf + 4096, data, len);
    uint32_t trt = len ? (in ? 3 : 2) : 0;
    ring_push(&d->ep0, rt_ | req << 8 | (uint32_t)val << 16, idx | (uint32_t)len << 16, 8, (TRB_SETUP << 10) | (1 << 6) | (trt << 16));
    if (len) ring_push(&d->ep0, (uint32_t)(uint64_t)(d->buf + 4096), 0, len, (TRB_DATA << 10) | (in ? 1 << 16 : 0));
    wait_done = 0;
    wait_trb = ring_push(&d->ep0, 0, 0, 0, (TRB_STATUS << 10) | (1 << 5) | ((len && in) ? 0 : 1 << 16));
    ring_db(d->slot, 1);
    int cc = wait_for(wait_trb, 1000);
    if (cc != 1 && cc != 13) return -1;
    if (in && len) memcpy(data, d->buf + 4096, len);
    return 0;
}

/* ---- предаване по bulk (флашки) ---- */
static int bulk(struct usbdev *d, int in, void *data, uint32_t len, uint32_t *got) {
    struct ring *r = in ? &d->ring_in : &d->ring_out;
    wait_done = 0;
    wait_trb = ring_push(r, (uint32_t)(uint64_t)data, 0, len, (TRB_NORMAL << 10) | (1 << 5) | (1 << 2));
    ring_db(d->slot, in ? d->dci_in : d->dci_out);
    int cc = wait_for(wait_trb, 5000);
    if (got) *got = len - wait_rem;
    return (cc == 1 || cc == 13) ? 0 : -1;
}

/* ---- контексти ---- */
static uint32_t *in_ctx(struct usbdev *d, int i) { return (uint32_t *)(d->in + (i + 1) * csz); }   /* 0 = slot, 1 = EP0... */
static uint32_t *icc(struct usbdev *d) { return (uint32_t *)d->in; }

static void ep_ctx(struct usbdev *d, int dci, int type, int mps, int interval, struct ring *r) {
    uint32_t *c = in_ctx(d, dci);
    memset(c, 0, csz);
    c[0] = interval << 16;
    c[1] = (3 << 1) | (type << 3) | ((uint32_t)mps << 16);
    c[2] = (uint32_t)(uint64_t)r->t | 1;
    c[3] = 0;
    c[4] = (type == 7 || type == 3) ? ((uint32_t)mps | (uint32_t)mps << 16) : (uint32_t)(type == 4 ? 8 : mps);
}

/* ---- клавиатура: HID код -> PS/2 scan code (set 1); 0x100 = с префикс E0 ---- */
static uint16_t hid_to_sc(uint8_t u) {
    static const uint8_t az[26] = { 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                    0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C };
    static const uint8_t t1[] = { 0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A };
    if (u >= 0x04 && u <= 0x1D) return az[u - 4];
    if (u >= 0x1E && u <= 0x27) return 0x02 + (u - 0x1E);
    if (u >= 0x28 && u <= 0x39) return t1[u - 0x28];
    switch (u) {
    case 0x4A: return 0x147; case 0x4B: return 0x149; case 0x4C: return 0x153; case 0x4D: return 0x14F;
    case 0x4E: return 0x151; case 0x4F: return 0x14D; case 0x50: return 0x14B; case 0x51: return 0x150;
    case 0x52: return 0x148; case 0x54: return 0x135; case 0x55: return 0x37; case 0x56: return 0x4A;
    case 0x57: return 0x4E; case 0x58: return 0x11C; case 0x62: return 0x52; case 0x63: return 0x53;
    }
    if (u >= 0x59 && u <= 0x61) { static const uint8_t kp[9] = { 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49 }; return kp[u - 0x59]; }
    return 0;
}
static void send_sc(uint16_t sc, int release) {
    if (!sc) return;
    if (sc & 0x100) keyboard_scancode(0xE0);
    keyboard_scancode((sc & 0xFF) | (release ? 0x80 : 0));
}
static const uint16_t mod_sc[8] = { 0x1D, 0x2A, 0x38, 0x15B, 0x11D, 0x36, 0x138, 0x15C };

static void hid_report(struct usbdev *d, int len) {
    uint8_t *r = d->buf;
    if (d->kind == D_MOUSE && len >= 3) {
        mouse_inject((int8_t)r[1], (int8_t)r[2], len >= 4 ? -(int8_t)r[3] : 0, r[0]);
        return;
    }
    if (d->kind != D_KBD || len < 8) return;
    if (r[2] == 1) return;                                    /* твърде много клавиши */
    for (int b = 0; b < 8; b++) {                             /* Shift, Ctrl, Alt, Win */
        int was = d->prev[0] >> b & 1, is = r[0] >> b & 1;
        if (was != is) send_sc(mod_sc[b], !is);
    }
    for (int i = 2; i < 8; i++) {                             /* пуснати клавиши */
        int k = d->prev[i]; if (k < 4) continue;
        int still = 0; for (int j = 2; j < 8; j++) if (r[j] == k) still = 1;
        if (!still) { send_sc(hid_to_sc(k), 1); if (d->repeat_key == k) d->repeat_key = 0; }
    }
    for (int i = 2; i < 8; i++) {                             /* натиснати клавиши */
        int k = r[i]; if (k < 4) continue;
        int was = 0; for (int j = 2; j < 8; j++) if (d->prev[j] == k) was = 1;
        if (!was) { send_sc(hid_to_sc(k), 0); d->repeat_key = k; d->repeat_at = now_ms() + 500; }
    }
    memcpy(d->prev, r, 8);
}

/* ---- флашки: SCSI команди през Bulk-Only Transport ---- */
static int scsi(struct usbdev *d, const uint8_t *cdb, int cdblen, int in, void *data, uint32_t len) {
    uint8_t *cbw = d->buf + 8192, *csw = d->buf + 8192 + 64;
    memset(cbw, 0, 31);
    cbw[0] = 'U'; cbw[1] = 'S'; cbw[2] = 'B'; cbw[3] = 'C';
    uint32_t tag = ++d->tag;
    memcpy(cbw + 4, &tag, 4); memcpy(cbw + 8, &len, 4);
    cbw[12] = in ? 0x80 : 0; cbw[13] = 0; cbw[14] = cdblen;
    memcpy(cbw + 15, cdb, cdblen);
    if (bulk(d, 0, cbw, 31, 0)) return -1;
    if (len && bulk(d, in, data, len, 0)) return -1;
    uint32_t got;
    if (bulk(d, 1, csw, 13, &got) || got < 13 || csw[0] != 'U' || csw[3] != 'S') return -1;
    return csw[12];                                          /* 0 = успех */
}

static uint8_t *msd_data;                                    /* 64 KiB буфер за данни */
static struct usbdev *msd;

static int msd_setup(struct usbdev *d) {
    if (!msd_data && !(msd_data = page(16))) return -1;
    uint8_t cdb[16];
    memset(cdb, 0, 16); cdb[0] = 0x12; cdb[4] = 36;          /* INQUIRY */
    if (scsi(d, cdb, 6, 1, msd_data, 36) == 0) {
        int n = 0;
        for (int i = 8; i < 32 && n < 40; i++) {
            char c = msd_data[i];
            if (c < 32 || c > 126) c = ' ';
            if (c == ' ' && (n == 0 || d->name[n - 1] == ' ')) continue;
            d->name[n++] = c;
        }
        while (n && d->name[n - 1] == ' ') n--;
        d->name[n] = 0;
    }
    for (int tries = 0; tries < 10; tries++) {               /* TEST UNIT READY */
        memset(cdb, 0, 16);
        if (scsi(d, cdb, 6, 0, 0, 0) == 0) break;
        memset(cdb, 0, 16); cdb[0] = 0x03; cdb[4] = 18;      /* REQUEST SENSE */
        scsi(d, cdb, 6, 1, msd_data, 18);
        ksleep(100);
    }
    memset(cdb, 0, 16); cdb[0] = 0x25;                       /* READ CAPACITY(10) */
    if (scsi(d, cdb, 10, 1, msd_data, 8)) return -1;
    uint32_t last = (uint32_t)msd_data[0] << 24 | msd_data[1] << 16 | msd_data[2] << 8 | msd_data[3];
    uint32_t bs = (uint32_t)msd_data[4] << 24 | msd_data[5] << 16 | msd_data[6] << 8 | msd_data[7];
    if (bs != 512) { kprintf("[usb] %s: sector size %u not supported\n", d->name, bs); return -1; }
    d->blocks = last + 1;
    return 0;
}

static int msd_rw(int write, uint32_t lba, uint32_t count, void *buf) {
    uint8_t *p = buf;
    while (count) {
        uint32_t n = count > 128 ? 128 : count;
        uint8_t cdb[10] = { write ? 0x2A : 0x28, 0, lba >> 24, lba >> 16, lba >> 8, lba, 0, n >> 8, n, 0 };
        if (write) memcpy(msd_data, p, n * 512);
        int r = -1;
        for (int tries = 0; tries < 3 && r; tries++) r = scsi(msd, cdb, 10, !write, msd_data, n * 512);
        if (r) return -1;
        if (!write) memcpy(p, msd_data, n * 512);
        p += n * 512; lba += n; count -= n;
    }
    return 0;
}

int usb_msd_read(uint32_t lba, uint32_t count, void *buf) {
    if (!msd) return -1;
    lock(); int r = msd ? msd_rw(0, lba, count, buf) : -1; unlock();
    return r;
}
int usb_msd_write(uint32_t lba, uint32_t count, const void *buf) {
    if (!msd) return -1;
    lock(); int r = msd ? msd_rw(1, lba, count, (void *)buf) : -1; unlock();
    return r;
}

/* ---- свързване на устройство ---- */
static int port_speed(int port) { return (r32(op, 0x400 + (port - 1) * 0x10) >> 10) & 15; }

static int port_reset(int port) {
    int o = 0x400 + (port - 1) * 0x10;
    uint32_t sc = r32(op, o);
    if (!(sc & 1)) return -1;
    if (sc & 2) return 0;                                    /* вече е включен (USB 3) */
    w32(op, o, (sc & 0x0E00C3E0) | (1 << 4));                /* Port Reset */
    for (uint64_t end = now_ms() + 500; now_ms() < end;) {
        sc = r32(op, o);
        if (sc & (1 << 21)) break;
    }
    w32(op, o, (r32(op, o) & 0x0E00C3E0) | (1 << 21));       /* изчистваме PRC */
    return (r32(op, o) & 2) ? 0 : -1;
}

static const char *kind_name(int k) { return k == D_KBD ? "keyboard" : k == D_MOUSE ? "mouse" : k == D_MSD ? "storage" : k == D_HUB ? "hub" : "device"; }

static void hub_setup(struct usbdev *d, int ep_in, int mps_in, int ival);
static void attach_dev(int port, struct usbdev *parent, int hport, int speed);

static void attach(int port) {
    if (port_reset(port)) { kprintf("[usb] port %d: reset failed\n", port); return; }
    ksleep(20);
    attach_dev(port, 0, 0, port_speed(port));
}

/* port = порт на компютъра (за устройства зад хъб: портът на първия хъб) */
static void attach_dev(int port, struct usbdev *parent, int hport, int speed) {
    struct usbdev *d = 0;
    for (int i = 0; i < MAXDEV; i++) if (!devs[i].used) { d = &devs[i]; break; }
    if (!d) { kprintf("[usb] too many devices\n"); return; }
    wait_done = 0;
    if (command(0, 0, 0, TRB_ENABLE_SLOT << 10) != 1) { kprintf("[usb] port %d: no slot\n", port); return; }
    int slot = wait_slot;
    memset(d, 0, sizeof(*d));
    d->used = 1;                                             /* от тук нататък detach() освобождава всичко */
    d->slot = slot; d->port = port; d->speed = speed;
    d->parent = parent; d->hport = hport;
    if (parent) {
        d->depth = parent->depth + 1;
        d->route = parent->route | (uint32_t)(hport > 15 ? 15 : hport) << (4 * parent->depth);
        if (speed <= 2 && parent->speed == 3) { d->tt_slot = parent->slot; d->tt_port = hport; }
        else { d->tt_slot = parent->tt_slot; d->tt_port = parent->tt_port; }
    }
    d->in = page(2); d->out = page(2); d->buf = page(3);
    if (!d->in || !d->out || !d->buf || ring_init(&d->ep0)) return;
    dcbaa[slot] = (uint64_t)d->out;
    int mps0 = speed >= 4 ? 512 : speed == 2 ? 8 : 64;
    icc(d)[1] = 3;                                           /* slot + EP0 */
    uint32_t *sl = in_ctx(d, 0);
    sl[0] = (1u << 27) | ((uint32_t)speed << 20) | d->route;
    sl[1] = (uint32_t)port << 16;
    sl[2] = (uint32_t)d->tt_slot | (uint32_t)d->tt_port << 8;
    ep_ctx(d, 1, 4, mps0, 0, &d->ep0);
    if (command((uint32_t)(uint64_t)d->in, 0, 0, (TRB_ADDRESS << 10) | ((uint32_t)slot << 24)) != 1) {
        kprintf("[usb] port %d: address failed\n", port); return;
    }
    uint8_t desc[18];
    if (control(d, 0x80, 6, 0x100, 0, 8, desc)) { kprintf("[usb] port %d: no descriptor\n", port); goto fail; }
    if (speed < 4 && desc[7] && desc[7] != mps0) {           /* истинският размер на пакета за EP0 */
        memset(d->in, 0, 64);
        icc(d)[1] = 2;
        ep_ctx(d, 1, 4, desc[7], 0, &d->ep0);
        uint32_t *e0 = in_ctx(d, 1);
        e0[2] = 0; e0[3] = 0;                                /* при Evaluate не се ползва */
        command((uint32_t)(uint64_t)d->in, 0, 0, (TRB_EVAL << 10) | ((uint32_t)slot << 24));
    }
    uint8_t cfg[512];
    if (control(d, 0x80, 6, 0x200, 0, 9, cfg)) goto fail;
    int total = cfg[2] | cfg[3] << 8;
    if (total > 512) total = 512;
    if (control(d, 0x80, 6, 0x200, 0, total, cfg)) goto fail;
    /* търсим интерфейс: HID клавиатура/мишка или флашка */
    int cur_class = 0, cur_sub = 0, cur_proto = 0, cur_if = 0, found = D_NONE;
    int ep_in = 0, ep_out = 0, mps_in = 0, mps_out = 0, ival = 10;
    for (int o = 0; o + 2 <= total && cfg[o] >= 2; o += cfg[o]) {
        uint8_t *x = cfg + o;
        if (x[1] == 4) {
            if (found) break;
            cur_if = x[2]; cur_class = x[5]; cur_sub = x[6]; cur_proto = x[7];
            ep_in = ep_out = 0;
        } else if (x[1] == 5 && !found) {
            int addr = x[2], attr = x[3] & 3, mps = (x[4] | x[5] << 8) & 0x7FF;
            if (cur_class == 9 && attr == 3 && (addr & 0x80)) { ep_in = addr & 15; mps_in = mps; ival = x[6]; found = D_HUB; }
            if (cur_class == 3 && cur_sub == 1 && (cur_proto == 1 || cur_proto == 2) && attr == 3 && (addr & 0x80)) {
                ep_in = addr & 15; mps_in = mps; ival = x[6];
                found = cur_proto == 1 ? D_KBD : D_MOUSE;
            }
            if (cur_class == 8 && cur_sub == 6 && cur_proto == 0x50 && attr == 2) {
                if (addr & 0x80) { ep_in = addr & 15; mps_in = mps; } else { ep_out = addr & 15; mps_out = mps; }
                if (ep_in && ep_out) found = D_MSD;
            }
        }
    }
    if (control(d, 0x00, 9, cfg[5], 0, 0, 0)) goto fail;     /* SET_CONFIGURATION */
    d->iface = cur_if;
    if (!found) { d->kind = D_OTHER; kprintf("[usb] port %d: device %04x:%04x (not supported)\n", port, desc[8] | desc[9] << 8, desc[10] | desc[11] << 8); return; }
    d->kind = found;
    if (found == D_HUB) { hub_setup(d, ep_in, mps_in, ival); return; }
    /* крайните точки */
    memset(d->in, 0, 64 * 34 < 8192 ? 64 * 34 : 8192);
    uint32_t *s2 = in_ctx(d, 0);
    memcpy(s2, d->out, csz);                                 /* текущият slot контекст */
    int maxdci = 1;
    if (found == D_MSD) {
        d->dci_in = ep_in * 2 + 1; d->dci_out = ep_out * 2; d->mps_in = mps_in; d->mps_out = mps_out;
        if (ring_init(&d->ring_in) || ring_init(&d->ring_out)) goto fail;
        ep_ctx(d, d->dci_in, 6, mps_in, 0, &d->ring_in);
        ep_ctx(d, d->dci_out, 2, mps_out, 0, &d->ring_out);
        icc(d)[1] = 1 | (1u << d->dci_in) | (1u << d->dci_out);
        maxdci = d->dci_in > d->dci_out ? d->dci_in : d->dci_out;
    } else {
        d->dci_in = ep_in * 2 + 1; d->mps_in = mps_in > 8 ? 8 : mps_in;
        if (ring_init(&d->ring_in)) goto fail;
        int iv = 3;
        if (speed >= 3) iv = ival ? ival - 1 : 0;
        else { int ms = ival ? ival : 10; iv = 3; while ((1 << (iv + 1)) <= ms * 8 && iv < 10) iv++; }
        ep_ctx(d, d->dci_in, 7, mps_in, iv, &d->ring_in);
        icc(d)[1] = 1 | (1u << d->dci_in);
        maxdci = d->dci_in;
    }
    s2[0] = (s2[0] & ~(31u << 27)) | ((uint32_t)maxdci << 27);
    s2[3] = 0;
    if (command((uint32_t)(uint64_t)d->in, 0, 0, (TRB_CONFIG_EP << 10) | ((uint32_t)slot << 24)) != 1) {
        kprintf("[usb] port %d: configure failed\n", port); goto fail;
    }
    if (found == D_MSD) {
        if (msd || msd_setup(d)) { if (!msd) kprintf("[usb] storage on port %d not ready\n", port); d->kind = D_OTHER; return; }
        msd = d;
        usb.storage = 1; usb.storage_sectors = d->blocks;
        memcpy(usb.storage_name, d->name, sizeof(usb.storage_name));
        usb.changed = 1;
        kprintf("[usb] storage: %s, %u MB\n", d->name, d->blocks / 2048);
        return;
    }
    control(d, 0x21, 0x0B, 0, cur_if, 0, 0);                 /* SET_PROTOCOL: boot */
    control(d, 0x21, 0x0A, 0, cur_if, 0, 0);                 /* SET_IDLE */
    d->int_trb = ring_push(&d->ring_in, (uint32_t)(uint64_t)d->buf, 0, d->mps_in, (TRB_NORMAL << 10) | (1 << 5) | (1 << 2));
    ring_db(slot, d->dci_in);
    if (found == D_KBD) usb.keyboards++; else usb.mice++;
    kprintf("[usb] %s on port %d\n", kind_name(found), port);
    return;
fail:
    kprintf("[usb] port %d: setup failed\n", port);
}

static void detach(struct usbdev *d) {
    for (int i = 0; i < MAXDEV; i++)                         /* първо устройствата в хъба */
        if (devs[i].used && devs[i].parent == d) detach(&devs[i]);
    if (d->kind == D_HUB) usb.hubs--;
    if (d->kind == D_KBD) usb.keyboards--;
    if (d->kind == D_MOUSE) usb.mice--;
    if (d == msd) { msd = 0; usb.storage = 0; usb.changed = 1; kprintf("[usb] storage removed\n"); }
    else kprintf("[usb] %s removed\n", kind_name(d->kind));
    command(0, 0, 0, (TRB_DISABLE_SLOT << 10) | ((uint32_t)d->slot << 24));
    dcbaa[d->slot] = 0;
    if (d->in) pmm_free(d->in, 2);
    if (d->out) pmm_free(d->out, 2);
    if (d->buf) pmm_free(d->buf, 3);
    if (d->ep0.t) pmm_free(d->ep0.t, 1);
    if (d->ring_in.t) pmm_free(d->ring_in.t, 1);
    if (d->ring_out.t) pmm_free(d->ring_out.t, 1);
    memset(d, 0, sizeof(*d));
}

/* ---- USB хъбове ---- */
enum { F_PORT_RESET = 4, F_PORT_POWER = 8, F_C_CONNECTION = 16, F_C_ENABLE = 17, F_C_SUSPEND = 18,
       F_C_OVERCURRENT = 19, F_C_RESET = 20, F_C_LINK_STATE = 25, F_C_BH_RESET = 29 };

static int hub_status(struct usbdev *h, int p, uint16_t *st, uint16_t *ch) {
    uint8_t b[4];
    if (control(h, 0xA3, 0, 0, p, 4, b)) return -1;          /* GET_STATUS на порта */
    *st = b[0] | b[1] << 8; *ch = b[2] | b[3] << 8;
    return 0;
}
static void hub_clear(struct usbdev *h, int p, uint16_t ch) {
    static const struct { uint16_t bit; uint8_t f; } m[] = {
        { 1, F_C_CONNECTION }, { 2, F_C_ENABLE }, { 4, F_C_SUSPEND }, { 8, F_C_OVERCURRENT }, { 16, F_C_RESET } };
    static const struct { uint16_t bit; uint8_t f; } m3[] = {
        { 1, F_C_CONNECTION }, { 8, F_C_OVERCURRENT }, { 16, F_C_RESET }, { 32, F_C_BH_RESET }, { 64, F_C_LINK_STATE } };
    int ss = h->speed >= 4;
    for (int i = 0; i < 5; i++) {
        uint16_t bit = ss ? m3[i].bit : m[i].bit;
        if (ch & bit) control(h, 0x23, 1, ss ? m3[i].f : m[i].f, p, 0, 0);   /* CLEAR_FEATURE */
    }
}

static void hub_port_attach(struct usbdev *h, int p) {
    uint16_t st, ch;
    control(h, 0x23, 3, F_PORT_RESET, p, 0, 0);              /* SET_FEATURE: рестарт на порта */
    for (uint64_t end = now_ms() + 500; ; ) {
        ksleep(10);
        if (hub_status(h, p, &st, &ch)) return;
        if ((ch & 16) || !(st & 16)) break;
        if (now_ms() > end) { kprintf("[usb] hub port %d: reset timeout\n", p); return; }
    }
    hub_clear(h, p, ch);
    if (!(st & 1) || !(st & 2)) return;                      /* няма устройство или портът не е включен */
    int speed = h->speed >= 4 ? 4 : (st & (1 << 9)) ? 2 : (st & (1 << 10)) ? 3 : 1;
    ksleep(10);
    attach_dev(h->port, h, p, speed);
}

/* проверява портовете на хъба: нови и извадени устройства */
static void hub_scan(struct usbdev *h) {
    for (int p = 1; p <= h->hub_ports; p++) {
        uint16_t st, ch;
        if (hub_status(h, p, &st, &ch)) return;
        if (ch) hub_clear(h, p, ch);
        struct usbdev *c = 0;
        for (int i = 0; i < MAXDEV; i++) if (devs[i].used && devs[i].parent == h && devs[i].hport == p) c = &devs[i];
        if (c && (!(st & 1) || (ch & 1))) { detach(c); c = 0; }
        if ((st & 1) && !c) hub_port_attach(h, p);
        if (!h->used) return;                                /* хъбът е изваден междувременно */
    }
}

static void hub_setup(struct usbdev *d, int ep_in, int mps_in, int ival) {
    int ss = d->speed >= 4;
    uint8_t hd[12];
    if (d->depth >= 4 || control(d, 0xA0, 6, ss ? 0x2A00 : 0x2900, 0, ss ? 12 : 9, hd)) {
        kprintf("[usb] hub on port %d: not supported\n", d->port); d->kind = D_OTHER; return;
    }
    int nports = hd[2] > 15 ? 15 : hd[2], chars = hd[3] | hd[4] << 8, pwr = hd[5] * 2;
    /* slot контекстът казва на контролера, че това е хъб */
    memset(d->in, 0, 8192);
    uint32_t *s2 = in_ctx(d, 0);
    memcpy(s2, d->out, csz);
    s2[0] = (s2[0] & ~(31u << 27)) | (1u << 26);             /* Hub */
    s2[1] = (s2[1] & 0x00FFFFFF) | (uint32_t)nports << 24;
    if (d->speed == 3) s2[2] = (s2[2] & ~(3u << 16)) | (uint32_t)((chars >> 5) & 3) << 16;   /* TT think time */
    s2[3] = 0;
    int maxdci = 1;
    icc(d)[1] = 1;
    if (ep_in && !ring_init(&d->ring_in)) {                  /* крайната точка за промени (не я ползваме) */
        d->dci_in = ep_in * 2 + 1;
        int iv = d->speed >= 3 ? (ival ? ival - 1 : 0) : 6;
        ep_ctx(d, d->dci_in, 7, mps_in ? mps_in : 1, iv, &d->ring_in);
        icc(d)[1] |= 1u << d->dci_in;
        maxdci = d->dci_in;
    }
    s2[0] |= (uint32_t)maxdci << 27;
    if (command((uint32_t)(uint64_t)d->in, 0, 0, (TRB_CONFIG_EP << 10) | ((uint32_t)d->slot << 24)) != 1) {
        kprintf("[usb] hub on port %d: configure failed\n", d->port); d->kind = D_OTHER; return;
    }
    if (ss) control(d, 0x20, 12, d->depth, 0, 0, 0);         /* SET_HUB_DEPTH */
    for (int p = 1; p <= nports; p++) control(d, 0x23, 3, F_PORT_POWER, p, 0, 0);
    ksleep(pwr + 100);
    d->hub_ports = nports;
    usb.hubs++;
    kprintf("[usb] hub with %d ports on port %d\n", nports, d->port);
    hub_scan(d);
}

static void check_ports(void) {
    uint32_t ch = port_changes; port_changes = 0;
    for (int p = 1; p <= max_ports; p++) {
        if (!(ch & (1u << p))) continue;
        int o = 0x400 + (p - 1) * 0x10;
        uint32_t sc = r32(op, o);
        w32(op, o, (sc & 0x0E00C3E0) | (sc & 0x00FE0000));   /* изчистваме промените */
        struct usbdev *d = 0;
        for (int i = 0; i < MAXDEV; i++) if (devs[i].used && !devs[i].parent && devs[i].port == p) d = &devs[i];
        if ((sc & 1) && !d) attach(p);
        else if (!(sc & 1) && d) detach(d);
    }
}

/* вика се често от десктопа: събития, повтаряне на задържан клавиш, нови устройства */
void usb_poll(void) {
    if (!present || !trylock()) return;
    process_events();
    uint64_t t = now_ms();
    for (int i = 0; i < MAXDEV; i++) {
        struct usbdev *d = &devs[i];
        if (d->used && d->kind == D_KBD && d->repeat_key && t >= d->repeat_at) {
            send_sc(hid_to_sc(d->repeat_key), 0);
            d->repeat_at = t + 33;
        }
    }
    unlock();
}

/* бавната работа (нови устройства, хъбове) – само от задачата "usb" */
void usb_service(void) {
    static uint64_t next_hub;
    if (!present) return;
    lock();
    process_events();
    if (port_changes) check_ports();
    if (now_ms() >= next_hub) {
        next_hub = now_ms() + 250;
        for (int i = 0; i < MAXDEV; i++) if (devs[i].used && devs[i].kind == D_HUB) hub_scan(&devs[i]);
    }
    unlock();
}

int usb_init(void) {
    int b, dv, f;
    if (!pci_find_class(0x0C, 0x03, 0x30, &b, &dv, &f)) return 0;
    pci_write(b, dv, f, 0x04, pci_read(b, dv, f, 0x04) | 0x06);
    uint64_t base = pci_read(b, dv, f, 0x10) & ~0xFULL;
    if (((pci_read(b, dv, f, 0x10) >> 1) & 3) == 2) base |= (uint64_t)pci_read(b, dv, f, 0x14) << 32;
    cap = mmio_map(base, 0x10000);
    if (!cap) { kprintf("[usb] cannot map controller at %lx\n", base); return 0; }
    op = cap + (r32(cap, 0) & 0xFF);
    rt = cap + (r32(cap, 0x18) & ~0x1Fu);
    db = cap + (r32(cap, 0x14) & ~0x3u);
    uint32_t hcs1 = r32(cap, 4), hcs2 = r32(cap, 8), hcc1 = r32(cap, 0x10);
    max_slots = hcs1 & 0xFF; if (max_slots > 32) max_slots = 32;
    max_ports = hcs1 >> 24; if (max_ports > 31) max_ports = 31;
    csz = (hcc1 & 4) ? 64 : 32;
    /* поемаме контрола от BIOS */
    for (uint32_t x = (hcc1 >> 16) * 4; x; ) {
        uint32_t v = r32(cap, x);
        if ((v & 0xFF) == 1) {
            w32(cap, x, v | (1 << 24));
            for (int i = 0; i < 20000000 && (r32(cap, x) & (1 << 16)); i++) {}   /* таймерът още не работи */
            w32(cap, x + 4, 0);
        }
        x = ((v >> 8) & 0xFF) ? x + ((v >> 8) & 0xFF) * 4 : 0;
    }
    /* спиране и рестарт */
    w32(op, 0, r32(op, 0) & ~1u);
    for (int i = 0; i < 1000000 && !(r32(op, 4) & 1); i++) {}
    w32(op, 0, 2);
    for (int i = 0; i < 10000000 && (r32(op, 0) & 2); i++) {}
    for (int i = 0; i < 10000000 && (r32(op, 4) & (1 << 11)); i++) {}
    w32(op, 0x38, max_slots);
    dcbaa = page(1);
    int nsp = ((hcs2 >> 27) & 31) | (((hcs2 >> 21) & 31) << 5);
    if (nsp) {
        uint64_t *sp = page(1);
        for (int i = 0; i < nsp && i < 512; i++) sp[i] = (uint64_t)page(1);
        dcbaa[0] = (uint64_t)sp;
    }
    w64(op, 0x30, (uint64_t)dcbaa);
    if (ring_init(&cmdr)) return 0;
    w64(op, 0x18, (uint64_t)cmdr.t | 1);
    ev = page(1);
    uint64_t *erst = page(1);
    erst[0] = (uint64_t)ev; erst[1] = RING_N;
    ev_deq = 0; ev_cycle = 1;
    w32(rt, 0x20 + 8, 1);
    w64(rt, 0x20 + 0x18, (uint64_t)ev);
    w64(rt, 0x20 + 0x10, (uint64_t)erst);
    w32(rt, 0x20, 2);                                        /* без прекъсвания (IE = 0) */
    w32(op, 0, 1);                                           /* Run */
    for (int i = 0; i < 1000000 && (r32(op, 4) & 1); i++) {}
    present = 1;
    usb.controller = 1;
    usb.ports = max_ports;
    return 1;
}

/* изброява вече свързаните устройства (вика се, когато таймерът работи) */
void usb_start(void) {
    if (!present) return;
    lock();
    ksleep(100);
    for (int p = 1; p <= max_ports; p++) {
        uint32_t sc = r32(op, 0x400 + (p - 1) * 0x10);
        if (sc & 1) attach(p);
        w32(op, 0x400 + (p - 1) * 0x10, (sc & 0x0E00C3E0) | (sc & 0x00FE0000));
    }
    port_changes = 0;
    unlock();
}

const char *usb_msd_name(void) { return usb.storage_name; }
