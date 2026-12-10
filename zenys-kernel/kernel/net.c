/* Мрежов стек IPv4: Ethernet, ARP, IP, ICMP (ping), UDP, DHCP, DNS и прост TCP клиент (HTTP).
 * Приетите пакети се обработват в net_poll(); командите (ping, http...) работят в отделни задачи
 * на ядрото и чакат отговорите, без да спират десктопа. */
#include "net.h"
#include "sched.h"
#include "fs.h"

struct netcfg net;

static uint16_t rd16(const uint8_t *p) { return p[0] << 8 | p[1]; }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void wr16(uint8_t *p, uint16_t v) { p[0] = v >> 8; p[1] = v; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint64_t now_ms(void) { return timer_ticks() * 10; }

static uint32_t sum_add(uint32_t s, const uint8_t *d, int n) {
    for (int i = 0; i + 1 < n; i += 2) s += d[i] << 8 | d[i + 1];
    if (n & 1) s += d[n - 1] << 8;
    return s;
}
static uint16_t sum_fold(uint32_t s) { while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return ~s & 0xFFFF; }

void ip_to_str(uint32_t ip, char *o) { ksprintf(o, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255); }

static int parse_ip(const char *s, uint32_t *ip) {
    uint32_t v = 0; int parts = 0;
    while (parts < 4) {
        if (*s < '0' || *s > '9') return 0;
        uint32_t n = 0;
        while (*s >= '0' && *s <= '9') { n = n * 10 + *s++ - '0'; if (n > 255) return 0; }
        v = v << 8 | n; parts++;
        if (parts < 4) { if (*s != '.') return 0; s++; }
    }
    if (*s) return 0;
    *ip = v;
    return 1;
}

/* ---------------- Ethernet и ARP ---------------- */
static const uint8_t BCAST[6] = { 255, 255, 255, 255, 255, 255 };
static struct { uint32_t ip; uint8_t mac[6]; int valid; } arp[16];
static int arp_next;

static void arp_add(uint32_t ip, const uint8_t *mac) {
    if (!ip) return;
    for (int i = 0; i < 16; i++) if (arp[i].valid && arp[i].ip == ip) { memcpy(arp[i].mac, mac, 6); return; }
    arp[arp_next].ip = ip; memcpy(arp[arp_next].mac, mac, 6); arp[arp_next].valid = 1;
    arp_next = (arp_next + 1) % 16;
}
static int arp_lookup(uint32_t ip, uint8_t *mac) {
    for (int i = 0; i < 16; i++) if (arp[i].valid && arp[i].ip == ip) { memcpy(mac, arp[i].mac, 6); return 1; }
    return 0;
}

static void eth_send(const uint8_t *dst, uint16_t type, const uint8_t *payload, int len) {
    uint8_t f[1514];
    if (len > 1500) return;
    memcpy(f, dst, 6); memcpy(f + 6, net.mac, 6); wr16(f + 12, type);
    memcpy(f + 14, payload, len);
    if (!e1000_send(f, 14 + len)) net.tx_packets++;
}

static void arp_send(int op, const uint8_t *tmac, uint32_t tip) {
    uint8_t a[28];
    wr16(a, 1); wr16(a + 2, 0x0800); a[4] = 6; a[5] = 4; wr16(a + 6, op);
    memcpy(a + 8, net.mac, 6); wr32(a + 14, net.ip);
    memcpy(a + 18, op == 1 ? (const uint8_t *)"\0\0\0\0\0\0" : tmac, 6); wr32(a + 24, tip);
    eth_send(op == 1 ? BCAST : tmac, 0x0806, a, 28);
}

static void arp_rx(const uint8_t *a, int len) {
    if (len < 28 || rd16(a) != 1 || rd16(a + 2) != 0x0800) return;
    uint32_t sip = rd32(a + 14), tip = rd32(a + 24);
    arp_add(sip, a + 8);
    if (rd16(a + 6) == 1 && net.ip && tip == net.ip) arp_send(2, a + 8, sip);   /* някой пита за нас */
}

static uint32_t next_hop(uint32_t dst) {
    if (dst == 0xFFFFFFFF || !net.gw || (dst & net.mask) == (net.ip & net.mask)) return dst;
    return net.gw;
}

/* чака отговор на ARP (само от задача, не от net_poll) */
static int arp_resolve(uint32_t ip, uint8_t *mac) {
    for (int tries = 0; tries < 3; tries++) {
        if (arp_lookup(ip, mac)) return 1;
        arp_send(1, 0, ip);
        for (uint64_t end = now_ms() + 1000; now_ms() < end;) {
            net_poll();
            if (arp_lookup(ip, mac)) return 1;
            ksleep(10);
        }
    }
    return 0;
}

/* ---------------- IP ---------------- */
static uint16_t ip_id = 1;

/* block = 0: не чака ARP (за отговори от net_poll) */
static int ip_send(uint32_t dst, uint8_t proto, const uint8_t *payload, int len, int block) {
    uint8_t mac[6], p[1500];
    if (len > 1480) return -1;
    if (dst == 0xFFFFFFFF) memcpy(mac, BCAST, 6);
    else if (!(block ? arp_resolve(next_hop(dst), mac) : arp_lookup(next_hop(dst), mac))) return -1;
    p[0] = 0x45; p[1] = 0; wr16(p + 2, 20 + len); wr16(p + 4, ip_id++); wr16(p + 6, 0x4000);
    p[8] = 64; p[9] = proto; wr16(p + 10, 0); wr32(p + 12, net.ip); wr32(p + 16, dst);
    wr16(p + 10, sum_fold(sum_add(0, p, 20)));
    memcpy(p + 20, payload, len);
    eth_send(mac, 0x0800, p, 20 + len);
    return 0;
}

/* ---------------- ICMP (ping) ---------------- */
static volatile int ping_got, ping_ttl;
static uint16_t ping_id = 0x5A4E, ping_seq;

static void icmp_rx(uint32_t src, const uint8_t *d, int len, int ttl) {
    if (len < 8) return;
    if (d[0] == 8 && net.ip) {                                  /* някой ни пингва */
        uint8_t r[1480];
        if (len > 1480) return;
        memcpy(r, d, len); r[0] = 0; wr16(r + 2, 0);
        wr16(r + 2, sum_fold(sum_add(0, r, len)));
        ip_send(src, 1, r, len, 0);
    } else if (d[0] == 0 && rd16(d + 4) == ping_id && rd16(d + 6) == ping_seq) {
        ping_ttl = ttl; ping_got = 1;
    }
}

static int ping_once(uint32_t ip, int seq, uint32_t *ms) {
    uint8_t p[64];
    memset(p, 0, sizeof(p));
    p[0] = 8; wr16(p + 4, ping_id); wr16(p + 6, seq);
    for (int i = 8; i < 64; i++) p[i] = 'a' + i % 26;
    wr16(p + 2, sum_fold(sum_add(0, p, 64)));
    ping_seq = seq; ping_got = 0;
    uint64_t t0 = now_ms();
    if (ip_send(ip, 1, p, 64, 1)) return -1;
    while (now_ms() - t0 < 2000) {
        net_poll();
        if (ping_got) { *ms = now_ms() - t0; return 0; }
        ksleep(10);
    }
    return 1;
}

/* ---------------- UDP ---------------- */
static int udp_send(uint32_t dst, uint16_t sport, uint16_t dport, const uint8_t *data, int len) {
    uint8_t u[1480];
    if (len > 1472) return -1;
    wr16(u, sport); wr16(u + 2, dport); wr16(u + 4, 8 + len); wr16(u + 6, 0);   /* без контролна сума */
    memcpy(u + 8, data, len);
    return ip_send(dst, 17, u, 8 + len, 1);
}

/* ---------------- DHCP ---------------- */
static volatile int dhcp_state;      /* 1 чака оферта, 2 чака потвърждение, 3 готово, -1 отказ */
static uint32_t dhcp_xid, dhcp_offer, dhcp_server, dhcp_mask, dhcp_gw, dhcp_dns;

static void dhcp_send(int type) {
    uint8_t d[300];
    memset(d, 0, sizeof(d));
    d[0] = 1; d[1] = 1; d[2] = 6;
    wr32(d + 4, dhcp_xid); wr16(d + 10, 0x8000);
    memcpy(d + 28, net.mac, 6);
    wr32(d + 236, 0x63825363);
    int o = 240;
    d[o++] = 53; d[o++] = 1; d[o++] = type;
    if (type == 3) {
        d[o++] = 50; d[o++] = 4; wr32(d + o, dhcp_offer); o += 4;
        d[o++] = 54; d[o++] = 4; wr32(d + o, dhcp_server); o += 4;
    }
    d[o++] = 12; d[o++] = 5; memcpy(d + o, "zenys", 5); o += 5;
    d[o++] = 55; d[o++] = 3; d[o++] = 1; d[o++] = 3; d[o++] = 6;
    d[o++] = 255;
    udp_send(0xFFFFFFFF, 68, 67, d, o < 300 ? 300 : o);
}

static void dhcp_rx(const uint8_t *d, int len) {
    if (len < 240 || d[0] != 2 || rd32(d + 4) != dhcp_xid || rd32(d + 236) != 0x63825363) return;
    int type = 0; uint32_t mask = 0, gw = 0, dns = 0, server = 0;
    for (int o = 240; o < len && d[o] != 255;) {
        if (d[o] == 0) { o++; continue; }
        int t = d[o], l = d[o + 1];
        const uint8_t *v = d + o + 2;
        if (o + 2 + l > len) break;
        if (t == 53 && l >= 1) type = v[0];
        if (t == 1 && l >= 4) mask = rd32(v);
        if (t == 3 && l >= 4) gw = rd32(v);
        if (t == 6 && l >= 4) dns = rd32(v);
        if (t == 54 && l >= 4) server = rd32(v);
        o += 2 + l;
    }
    if (dhcp_state == 1 && type == 2) {
        dhcp_offer = rd32(d + 16); dhcp_server = server; dhcp_mask = mask; dhcp_gw = gw; dhcp_dns = dns;
        dhcp_state = 2;
    } else if (dhcp_state == 2 && type == 5) {
        net.ip = rd32(d + 16);
        net.mask = mask ? mask : dhcp_mask ? dhcp_mask : 0xFFFFFF00;
        net.gw = gw ? gw : dhcp_gw;
        net.dns = dns ? dns : dhcp_dns ? dhcp_dns : net.gw;
        net.configured = 1;
        dhcp_state = 3;
    } else if (dhcp_state == 2 && type == 6) dhcp_state = -1;
}

static int wait_state(volatile int *v, int want, int ms) {
    for (uint64_t end = now_ms() + ms; now_ms() < end;) {
        net_poll();
        if (*v == want || *v < 0) return *v == want;
        ksleep(10);
    }
    return 0;
}

static int dhcp_run(void) {
    for (int attempt = 0; attempt < 4; attempt++) {
        dhcp_xid = 0x5A000000u ^ (uint32_t)timer_ticks() * 2654435761u ^ net.mac[5];
        net.ip = 0; net.configured = 0;
        dhcp_state = 1;
        dhcp_send(1);                                          /* DISCOVER */
        if (!wait_state(&dhcp_state, 2, 3000)) continue;
        dhcp_send(3);                                          /* REQUEST */
        if (wait_state(&dhcp_state, 3, 3000)) return 1;
    }
    dhcp_state = 0;
    return 0;
}

/* ---------------- DNS ---------------- */
static volatile int dns_done;
static uint16_t dns_id;
static uint32_t dns_result;

static int dns_skip_name(const uint8_t *d, int len, int o) {
    while (o < len) {
        if (d[o] == 0) return o + 1;
        if ((d[o] & 0xC0) == 0xC0) return o + 2;
        o += d[o] + 1;
    }
    return -1;
}

static void dns_rx(const uint8_t *d, int len) {
    if (len < 12 || rd16(d) != dns_id || !(d[2] & 0x80)) return;
    if ((d[3] & 15) != 0) { dns_done = -1; return; }           /* няма такова име */
    int qd = rd16(d + 4), an = rd16(d + 6), o = 12;
    for (int i = 0; i < qd && o > 0; i++) { o = dns_skip_name(d, len, o); if (o > 0) o += 4; }
    for (int i = 0; i < an && o > 0 && o < len; i++) {
        o = dns_skip_name(d, len, o);
        if (o < 0 || o + 10 > len) break;
        int type = rd16(d + o), rl = rd16(d + o + 8);
        if (type == 1 && rl == 4 && o + 14 <= len) { dns_result = rd32(d + o + 10); dns_done = 1; return; }
        o += 10 + rl;
    }
    dns_done = -1;
}

static int dns_resolve(const char *name, uint32_t *ip) {
    if (parse_ip(name, ip)) return 1;
    if (!net.dns) return 0;
    uint8_t q[300]; int o = 12;
    dns_id = (uint16_t)(timer_ticks() * 40503u + 1);
    memset(q, 0, 12);
    wr16(q, dns_id); q[2] = 1; wr16(q + 4, 1);                 /* рекурсивна заявка, 1 въпрос */
    const char *p = name;
    while (*p) {
        const char *e = p; while (*e && *e != '.') e++;
        int l = e - p;
        if (l == 0 || l > 63 || o + l + 6 > 290) return 0;
        q[o++] = l; memcpy(q + o, p, l); o += l;
        p = *e ? e + 1 : e;
    }
    q[o++] = 0; wr16(q + o, 1); wr16(q + o + 2, 1); o += 4;
    for (int tries = 0; tries < 3; tries++) {
        dns_done = 0;
        if (udp_send(net.dns, 53001, 53, q, o)) return 0;
        if (wait_state(&dns_done, 1, 2000)) { *ip = dns_result; return 1; }
        if (dns_done < 0) return 0;
    }
    return 0;
}

/* ---------------- TCP (една връзка, клиент) ---------------- */
enum { TCP_CLOSED, TCP_SYN_SENT, TCP_EST };
static struct {
    volatile int state, fin, rst;
    uint32_t rip; uint16_t rport, lport;
    uint32_t snd_nxt, snd_una, rcv_nxt;
    uint8_t *buf; volatile uint32_t len; uint32_t cap;
} tcp;

static int seq_lt(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }

static void tcp_send(uint8_t flags, uint32_t seq, const uint8_t *data, int len, int block) {
    uint8_t s[1480];
    int hl = (flags & 0x02) ? 24 : 20;
    if (len > 1460) return;
    wr16(s, tcp.lport); wr16(s + 2, tcp.rport);
    wr32(s + 4, seq); wr32(s + 8, (flags & 0x10) ? tcp.rcv_nxt : 0);
    s[12] = (hl / 4) << 4; s[13] = flags;
    uint32_t win = tcp.cap - tcp.len; if (win > 65535) win = 65535;
    wr16(s + 14, win); wr16(s + 16, 0); wr16(s + 18, 0);
    if (hl == 24) { s[20] = 2; s[21] = 4; wr16(s + 22, 1460); }          /* MSS */
    memcpy(s + hl, data, len);
    uint8_t ph[12];
    wr32(ph, net.ip); wr32(ph + 4, tcp.rip); ph[8] = 0; ph[9] = 6; wr16(ph + 10, hl + len);
    wr16(s + 16, sum_fold(sum_add(sum_add(0, ph, 12), s, hl + len)));
    ip_send(tcp.rip, 6, s, hl + len, block);
}

static void tcp_rx(uint32_t src, const uint8_t *s, int len) {
    if (len < 20 || tcp.state == TCP_CLOSED || src != tcp.rip || rd16(s) != tcp.rport || rd16(s + 2) != tcp.lport) return;
    uint32_t seq = rd32(s + 4), ack = rd32(s + 8);
    int hl = (s[12] >> 4) * 4, flags = s[13];
    if (hl < 20 || hl > len) return;
    if (flags & 0x04) { tcp.rst = 1; tcp.state = TCP_CLOSED; return; }
    if (tcp.state == TCP_SYN_SENT) {
        if ((flags & 0x12) == 0x12 && ack == tcp.snd_nxt) {
            tcp.rcv_nxt = seq + 1; tcp.snd_una = ack; tcp.state = TCP_EST;
            tcp_send(0x10, tcp.snd_nxt, 0, 0, 0);
        }
        return;
    }
    if ((flags & 0x10) && seq_lt(tcp.snd_una, ack) && !seq_lt(tcp.snd_nxt, ack)) tcp.snd_una = ack;
    int plen = len - hl;
    if (plen > 0 || (flags & 0x01)) {
        if (seq == tcp.rcv_nxt) {
            int room = tcp.cap - tcp.len, n = plen < room ? plen : room;
            if (n == plen) {                                     /* приемаме само цели сегменти */
                memcpy(tcp.buf + tcp.len, s + hl, n);
                tcp.len += n; tcp.rcv_nxt += n;
                if (flags & 0x01) { tcp.rcv_nxt++; tcp.fin = 1; }
            }
        }
        tcp_send(0x10, tcp.snd_nxt, 0, 0, 0);                    /* потвърждение */
    }
}

static int tcp_connect(uint32_t ip, uint16_t port, uint32_t cap) {
    if (!tcp.buf || tcp.cap != cap) { kfree(tcp.buf); tcp.buf = kmalloc(cap); tcp.cap = tcp.buf ? cap : 0; }
    if (!tcp.buf) return -1;
    tcp.len = 0; tcp.fin = tcp.rst = 0;
    tcp.rip = ip; tcp.rport = port; tcp.lport = 49152 + (timer_ticks() * 7919) % 16000;
    tcp.snd_una = (uint32_t)(timer_ticks() * 2654435761u);
    tcp.snd_nxt = tcp.snd_una + 1;
    tcp.state = TCP_SYN_SENT;
    for (int tries = 0; tries < 4 && tcp.state == TCP_SYN_SENT; tries++) {
        tcp_send(0x02, tcp.snd_una, 0, 0, 1);
        for (uint64_t end = now_ms() + 1500; now_ms() < end && tcp.state == TCP_SYN_SENT && !tcp.rst;) { net_poll(); ksleep(10); }
    }
    if (tcp.state != TCP_EST) { tcp.state = TCP_CLOSED; return -1; }
    return 0;
}

static int tcp_write(const uint8_t *d, int len) {
    while (len > 0) {
        int n = len > 1460 ? 1460 : len;
        uint32_t seq = tcp.snd_nxt;
        tcp.snd_nxt += n;
        int ok = 0;
        for (int tries = 0; tries < 5 && !ok; tries++) {
            tcp_send(0x18, seq, d, n, 1);
            for (uint64_t end = now_ms() + 1000; now_ms() < end;) {
                net_poll();
                if (!seq_lt(tcp.snd_una, tcp.snd_nxt)) { ok = 1; break; }
                if (tcp.rst) return -1;
                ksleep(10);
            }
        }
        if (!ok) return -1;
        d += n; len -= n;
    }
    return 0;
}

static void tcp_close(void) {
    if (tcp.state == TCP_EST) {
        tcp_send(0x11, tcp.snd_nxt, 0, 0, 1);
        tcp.snd_nxt++;
        for (uint64_t end = now_ms() + 500; now_ms() < end;) { net_poll(); ksleep(10); }
    }
    tcp.state = TCP_CLOSED;
}

/* ---------------- приемане ---------------- */
static uint8_t rxf[2048];

static void ip_rx(const uint8_t *eth, const uint8_t *p, int len) {
    if (len < 20 || (p[0] >> 4) != 4) return;
    int hl = (p[0] & 15) * 4, tot = rd16(p + 2);
    if (hl < 20 || tot > len || tot < hl || (rd16(p + 6) & 0x3FFF)) return;   /* без фрагменти */
    uint32_t src = rd32(p + 12), dst = rd32(p + 16);
    if (net.ip && dst != net.ip && dst != 0xFFFFFFFF && dst != (net.ip | ~net.mask)) return;
    if (src && src != 0xFFFFFFFF) arp_add(src, eth + 6);                       /* за отговорите */
    const uint8_t *d = p + hl; int dl = tot - hl;
    if (p[9] == 1) icmp_rx(src, d, dl, p[8]);
    else if (p[9] == 17 && dl >= 8) {
        uint16_t dport = rd16(d + 2);
        if (dport == 68) dhcp_rx(d + 8, dl - 8);
        else if (dport == 53001) dns_rx(d + 8, dl - 8);
    } else if (p[9] == 6) tcp_rx(src, d, dl);
}

void net_poll(void) {
    if (!net.has_nic) return;
    uint64_t f = irq_save();
    for (int k = 0; k < 64; k++) {
        int n = e1000_recv(rxf);
        if (n == 0) break;
        if (n < 14) continue;
        net.rx_packets++;
        if (memcmp(rxf, net.mac, 6) && memcmp(rxf, BCAST, 6)) continue;
        uint16_t type = rd16(rxf + 12);
        if (type == 0x0806) arp_rx(rxf + 14, n - 14);
        else if (type == 0x0800) ip_rx(rxf, rxf + 14, n - 14);
    }
    irq_restore(f);
}

/* ---------------- команди ---------------- */
static volatile int busy;

static void cmd_ifconfig(void) {
    if (!net.has_nic) { kprintf("No network card found (supported: Intel e1000/e1000e)\n"); return; }
    char a[16], m[16], g[16], d[16];
    ip_to_str(net.ip, a); ip_to_str(net.mask, m); ip_to_str(net.gw, g); ip_to_str(net.dns, d);
    kprintf("eth0: %s, link %s\n", net.nic, e1000_link() ? "up" : "down");
    kprintf("  MAC     %02x:%02x:%02x:%02x:%02x:%02x\n", net.mac[0], net.mac[1], net.mac[2], net.mac[3], net.mac[4], net.mac[5]);
    if (net.configured) kprintf("  IPv4    %s  mask %s\n  gateway %s  DNS %s\n", a, m, g, d);
    else kprintf("  no address (DHCP did not answer); try: dhcp\n");
    kprintf("  packets: %lu received, %lu sent\n", net.rx_packets, net.tx_packets);
}

static int need_net(void) {
    if (!net.has_nic) { kprintf("No network card\n"); return 0; }
    if (!net.configured) { kprintf("Network is not configured (no DHCP answer)\n"); return 0; }
    return 1;
}

static void cmd_ping(const char *host) {
    uint32_t ip; char a[16];
    if (!need_net()) return;
    if (!dns_resolve(host, &ip)) { kprintf("ping: cannot resolve %s\n", host); return; }
    ip_to_str(ip, a);
    kprintf("PING %s (%s)\n", host, a);
    int ok = 0;
    for (int i = 1; i <= 4; i++) {
        uint32_t ms;
        int r = ping_once(ip, i, &ms);
        if (r == 0) { kprintf("Reply from %s: seq=%d ttl=%d time=%u ms\n", a, i, ping_ttl, ms); ok++; }
        else if (r < 0) kprintf("%s unreachable (no ARP answer)\n", a);
        else kprintf("Request timed out (seq=%d)\n", i);
        if (i < 4) ksleep(r == 0 ? 1000 - (ms < 1000 ? ms : 0) : 200);
    }
    kprintf("%d of 4 replies\n", ok);
}

static void cmd_host(const char *name) {
    uint32_t ip; char a[16];
    if (!need_net()) return;
    if (dns_resolve(name, &ip)) { ip_to_str(ip, a); kprintf("%s has address %s\n", name, a); }
    else kprintf("Host %s not found\n", name);
}

/* http адрес[:порт][/път] [файл] */
static void cmd_http(const char *args) {
    char url[200], file[160] = "", host[128], path[200] = "/";
    int i = 0;
    while (*args == ' ') args++;
    if (!kstrncmp(args, "http://", 7)) args += 7;
    while (*args && *args != ' ' && i < 199) url[i++] = *args++;
    url[i] = 0;
    while (*args == ' ') args++;
    for (i = 0; *args && i < 159; i++) file[i] = *args++;
    file[i] = 0;
    uint16_t port = 80; int h = 0;
    const char *u = url;
    while (*u && *u != '/' && *u != ':' && h < 127) host[h++] = *u++;
    host[h] = 0;
    if (*u == ':') { port = 0; u++; while (*u >= '0' && *u <= '9') port = port * 10 + *u++ - '0'; }
    if (*u == '/') { int k = 0; while (*u && k < 199) path[k++] = *u++; path[k] = 0; }
    if (!host[0]) { kprintf("Usage: http <host[:port]/path> [file to save]\n"); return; }
    if (!need_net()) return;
    uint32_t ip; char a[16];
    if (!dns_resolve(host, &ip)) { kprintf("http: cannot resolve %s\n", host); return; }
    ip_to_str(ip, a);
    kprintf("Connecting to %s (%s) port %u...\n", host, a, port);
    if (tcp_connect(ip, port, 512 * 1024)) { kprintf("http: connection failed\n"); return; }
    char req[512];
    ksprintf(req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Zenys/0.9\r\nAccept: */*\r\nConnection: close\r\n\r\n", path, host);
    if (tcp_write((const uint8_t *)req, kstrlen(req))) { kprintf("http: send failed\n"); tcp_close(); return; }
    uint32_t last_len = 0; uint64_t last = now_ms();
    while (!tcp.fin && !tcp.rst && now_ms() - last < 8000 && tcp.len < tcp.cap) {
        net_poll();
        if (tcp.len != last_len) { last_len = tcp.len; last = now_ms(); }
        ksleep(10);
    }
    tcp_close();
    uint32_t n = tcp.len;
    char *b = (char *)tcp.buf;
    uint32_t body = 0;
    for (uint32_t k = 0; k + 3 < n; k++) if (b[k] == '\r' && b[k + 1] == '\n' && b[k + 2] == '\r' && b[k + 3] == '\n') { body = k + 4; break; }
    if (!n) { kprintf("http: no answer\n"); return; }
    uint32_t e = 0; while (e < n && b[e] != '\r' && b[e] != '\n' && e < 100) e++;
    char status[104]; memcpy(status, b, e); status[e] = 0;
    kprintf("%s (%u bytes%s)\n", status, n - body, tcp.fin ? "" : ", incomplete");
    if (file[0]) {
        if (fat_stat(file, &(struct fat_entry){0}) && fat_create(file, 0)) { kprintf("http: cannot create %s\n", file); return; }
        if (fat_write(file, b + body, n - body) < 0) kprintf("http: cannot write %s\n", file);
        else kprintf("Saved to %s\n", file);
        return;
    }
    uint32_t shown = 0;
    for (uint32_t k = body; k < n && shown < 1500; k++, shown++) {
        char c = b[k];
        if (c == '\r') continue;
        if (c == '\t') c = ' ';
        if ((unsigned char)c < 32 && c != '\n') c = '.';
        console_putc(c);
    }
    if (n - body > 1500) kprintf("\n... (%u more bytes; add a file name to save all)\n", n - body - 1500);
    else kprintf("\n");
}

static void cmd_thread(void *arg) {
    char *line = arg;
    if (!kstrcmp(line, "ifconfig") || !kstrcmp(line, "net")) cmd_ifconfig();
    else if (!kstrncmp(line, "ping ", 5)) cmd_ping(line + 5);
    else if (!kstrncmp(line, "host ", 5)) cmd_host(line + 5);
    else if (!kstrncmp(line, "http ", 5)) cmd_http(line + 5);
    else if (!kstrncmp(line, "dns ", 4)) {
        uint32_t ip;
        if (parse_ip(line + 4, &ip)) { net.dns = ip; kprintf("DNS server set to %s\n", line + 4); }
        else kprintf("Usage: dns <a.b.c.d>\n");
    }
    else if (!kstrcmp(line, "dhcp")) {
        if (!net.has_nic) kprintf("No network card\n");
        else { kprintf("DHCP: asking for an address...\n"); if (dhcp_run()) cmd_ifconfig(); else kprintf("DHCP: no answer\n"); }
    }
    kfree(line);
    busy = 0;
}

int net_is_command(const char *l) {
    return !kstrcmp(l, "ifconfig") || !kstrcmp(l, "net") || !kstrcmp(l, "dhcp") ||
           !kstrncmp(l, "ping ", 5) || !kstrncmp(l, "dns ", 4) || !kstrncmp(l, "host ", 5) || !kstrncmp(l, "http ", 5);
}

void net_command(const char *line) {
    if (busy) { kprintf("Network is busy, wait for the previous command\n"); return; }
    int n = kstrlen(line);
    char *copy = kmalloc(n + 1);
    if (!copy) return;
    memcpy(copy, line, n + 1);
    busy = 1;
    if (kthread_spawn("net", cmd_thread, copy) < 0) { kfree(copy); busy = 0; kprintf("Cannot start network task\n"); }
}

static void boot_dhcp(void *arg) {
    (void)arg;
    ksleep(500);                                    /* връзката се вдига */
    if (dhcp_run()) {
        char a[16]; ip_to_str(net.ip, a);
        kprintf("[net] %s: address %s (DHCP)\n", net.nic, a);
    } else kprintf("[net] %s: no DHCP answer\n", net.nic);
    busy = 0;
}

void net_init(void) {
    if (!e1000_init()) { kprintf("[INFO] No network card\n"); return; }
    kprintf("[ OK ] Network: %s, MAC %02x:%02x:%02x:%02x:%02x:%02x\n", net.nic,
            net.mac[0], net.mac[1], net.mac[2], net.mac[3], net.mac[4], net.mac[5]);
    busy = 1;
    kthread_spawn("dhcp", boot_dhcp, 0);
}
