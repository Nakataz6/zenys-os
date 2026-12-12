/* Мрежа: драйвер + IPv4 стек (ARP, ICMP, UDP, DHCP, DNS, TCP) */
#pragma once
#include "kernel.h"

struct netcfg {
    uint8_t mac[6];
    uint32_t ip, mask, gw, dns;      /* IPv4 адреси: a.b.c.d = a<<24 | b<<16 | c<<8 | d */
    int has_nic, configured;
    const char *nic;
    uint64_t rx_packets, tx_packets;
    /* драйверът на картата */
    int  (*link)(void);
    int  (*send)(const void *data, int len);   /* 0 = изпратен */
    int  (*recv)(void *buf);                   /* дължина, 0 = няма, -1 = повреден кадър */
    void (*info)(void);                        /* допълнителни редове за ifconfig */
};
extern struct netcfg net;

/* драйвер (e1000.c) */
int e1000_init(void);
int e1000_link(void);
int e1000_send(const void *data, int len);
int e1000_recv(void *buf);
int e1000_known(uint16_t vendor, uint16_t device);

/* драйвер (tg3.c): Broadcom NetLink/NetXtreme */
int tg3_init(void);
int tg3_link(void);
int tg3_send(const void *data, int len);
int tg3_recv(void *buf);
void tg3_info(void);
int tg3_known(uint16_t vendor, uint16_t device);
extern char tg3_diag[160];

/* USB 2 и телефон като мрежова карта (ehci.c) */
int  ehci_init(void);
void ehci_service(void);
int  ehci_present(void);
extern char ehci_diag[160];

/* стек (net.c) */
void net_nic_added(void);            /* появи се карта (напр. телефон по USB): DHCP */
void net_nic_removed(void);          /* картата е извадена: връщаме предишната */
void net_init(void);                 /* търси мрежова карта и пуска DHCP във фонов режим */
void net_poll(void);                 /* обработва приетите пакети (вика се често) */
int  net_command(const char *line);  /* 0 = пусната, -1 = мрежата е заета */  /* ifconfig, ping, host, http, dhcp – в отделна задача */
int  net_is_command(const char *line);
void ip_to_str(uint32_t ip, char *out);
int  net_busy(void);                 /* тече ли мрежова команда */
int  http_get(const char *url, uint8_t *buf, uint32_t cap, uint32_t *body, uint32_t *len, int *complete);
extern volatile uint32_t net_dl_bytes;
