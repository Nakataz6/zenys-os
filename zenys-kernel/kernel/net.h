/* Мрежа: драйвер + IPv4 стек (ARP, ICMP, UDP, DHCP, DNS, TCP) */
#pragma once
#include "kernel.h"

struct netcfg {
    uint8_t mac[6];
    uint32_t ip, mask, gw, dns;      /* IPv4 адреси: a.b.c.d = a<<24 | b<<16 | c<<8 | d */
    int has_nic, configured;
    const char *nic;
    uint64_t rx_packets, tx_packets;
};
extern struct netcfg net;

/* драйвер (e1000.c) */
int e1000_init(void);
int e1000_link(void);
int e1000_send(const void *data, int len);
int e1000_recv(void *buf);

/* стек (net.c) */
void net_init(void);                 /* търси мрежова карта и пуска DHCP във фонов режим */
void net_poll(void);                 /* обработва приетите пакети (вика се често) */
void net_command(const char *line);  /* ifconfig, ping, host, http, dhcp – в отделна задача */
int  net_is_command(const char *line);
void ip_to_str(uint32_t ip, char *out);
