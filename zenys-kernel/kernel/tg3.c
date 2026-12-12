/* Мрежова карта Broadcom NetLink/NetXtreme (семейство „Tigon3“), напр. BCM5784M
 * в Acer Aspire 5738. Пръстени от дескриптори в паметта на компютъра, без прекъсвания:
 * приетите кадри се взимат периодично от net_poll().
 *
 * Как работи картата (накратко):
 *  - „стандартен“ пръстен за приемане: ние даваме празни буфери (512 места, 200 от тях пуснати);
 *  - „върнат“ пръстен: картата пише там кои буфери е напълнила;
 *  - пръстен за изпращане: ние пишем дескриптори и местим индекса в „пощенска кутия“;
 *  - „статус блок“: картата сама записва в паметта ни докъде е стигнала (приемане/изпращане).
 * Вътрешната памет на картата (SRAM) се чете и пише през прозорец в регистрите 0x7C/0x84. */
#include "kernel.h"
#include "fs.h"
#include "net.h"
#include "sched.h"

/* PCI конфигурация (огледално и в началото на регистрите) */
#define PCI_MISC_HOST_CTRL   0x68
#define PCI_PCISTATE         0x70
#define PCI_MEM_WIN_BASE     0x7C
#define PCI_MEM_WIN_DATA     0x84
#define PCI_PRODID_ASICREV   0xBC
#define MHC_MASK_PCI_INT     0x00000002
#define MHC_WORD_SWAP        0x00000008
#define MHC_PCISTATE_RW      0x00000010
#define MHC_INDIR_ACCESS     0x00000080

/* пощенски кутии (долните 32 бита на 64-битовите) */
#define MBOX_INTERRUPT_0     0x0204
#define MBOX_RCV_STD_PROD    0x026C
#define MBOX_RCV_JUMBO_PROD  0x0274
#define MBOX_RCVRET_CON_0    0x0284
#define MBOX_SNDHOST_PROD_0  0x0304

#define MAC_MODE             0x0400
#define MAC_STATUS           0x0404
#define MAC_EVENT            0x0408
#define MAC_LED_CTRL         0x040C
#define MAC_ADDR_0_HIGH      0x0410
#define MAC_ADDR_0_LOW       0x0414
#define MAC_TX_BACKOFF_SEED  0x0438
#define MAC_RX_MTU_SIZE      0x043C
#define MAC_MI_COM           0x044C
#define MAC_MI_STAT          0x0450
#define MAC_MI_MODE          0x0454
#define MAC_TX_MODE          0x045C
#define MAC_TX_LENGTHS       0x0464
#define MAC_RX_MODE          0x0468
#define MAC_HASH_REG_0       0x0470
#define MAC_RCV_RULE_0       0x0480
#define MAC_RCV_VALUE_0      0x0484
#define MAC_RCV_RULE_CFG     0x0500
#define MAC_LOW_WMARK_MAX_RX 0x0504
#define SNDDATAI_MODE        0x0C00
#define SNDDATAI_STATSCTRL   0x0C08
#define SNDDATAI_STATSENAB   0x0C0C
#define SNDDATAC_MODE        0x1000
#define SNDBDS_MODE          0x1400
#define SNDBDI_MODE          0x1800
#define SNDBDC_MODE          0x1C00
#define RCVLPC_MODE          0x2000
#define RCVLPC_CONFIG        0x2010
#define RCVLPC_STATSCTRL     0x2014
#define RCVLPC_STATS_ENABLE  0x2018
#define RCVLPC_NO_RCV_BD_CNT 0x224C
#define RCVLPC_IN_DISCARDS   0x2250
#define RCVLPC_IN_ERRORS     0x2254
#define RCVDBDI_MODE         0x2400
#define RCVDBDI_STD_BD       0x2450        /* +0 адрес (горни), +4 (долни), +8 размер/флагове, +C адрес в картата */
#define RCVDCC_MODE          0x2800
#define RCVBDI_MODE          0x2C00
#define RCVBDI_STD_THRESH    0x2C18
#define RCVCC_MODE           0x3000
#define CPMU_CTRL            0x3600
#define CPMU_LSPD_10MB_CLK   0x3604
#define CPMU_LSPD_1000MB_CLK 0x360C
#define CPMU_LNK_AWARE_PWRMD 0x3610
#define CPMU_HST_ACC         0x361C
#define HOSTCC_MODE          0x3C00
#define HOSTCC_RXCOL_TICKS   0x3C08
#define HOSTCC_TXCOL_TICKS   0x3C0C
#define HOSTCC_RXMAX_FRAMES  0x3C10
#define HOSTCC_TXMAX_FRAMES  0x3C14
#define HOSTCC_RXCOAL_MAXF   0x3C20
#define HOSTCC_TXCOAL_MAXF   0x3C24
#define HOSTCC_STATUS_BLK    0x3C38        /* +0 горни, +4 долни 32 бита */
#define MEMARB_MODE          0x4000
#define BUFMGR_MODE          0x4400
#define BUFMGR_STATUS        0x4404
#define BUFMGR_MB_RDMA_LOW   0x4410
#define BUFMGR_MB_MACRX_LOW  0x4414
#define BUFMGR_MB_HIGH       0x4418
#define BUFMGR_DMA_LOW       0x4434
#define BUFMGR_DMA_HIGH      0x4438
#define RDMAC_MODE           0x4800
#define RDMAC_STATUS         0x4804
#define RDMA_RSRVCTRL        0x4900
#define WDMAC_MODE           0x4C00
#define WDMAC_STATUS         0x4C04
#define GRC_MODE             0x6800
#define GRC_MISC_CFG         0x6804
#define GRC_LOCAL_CTRL       0x6808
#define GRC_FASTBOOT_PC      0x6894

/* вътрешна памет на картата */
#define SRAM_SEND_RCB        0x0100
#define SRAM_RCV_RET_RCB     0x0200
#define SRAM_FW_MBOX         0x0B50
#define SRAM_MAC_HIGH_MBOX   0x0C14
#define SRAM_MAC_LOW_MBOX    0x0C18
#define SRAM_TX_BUFFER_DESC  0x4000
#define SRAM_RX_BUFFER_DESC  0x6000
#define FW_MAGIC             0x4B657654

/* MII (физическият слой, адрес 1) */
#define MI_CMD_WRITE         0x04000000
#define MI_CMD_READ          0x08000000
#define MI_BUSY              0x20000000
#define MII_BMCR             0x00
#define MII_BMSR             0x01
#define MII_PHYSID1          0x02
#define MII_PHYSID2          0x03
#define MII_ADVERTISE        0x04
#define MII_CTRL1000         0x09
#define MII_AUX_STAT         0x19

#define RING      512          /* дескриптори във всеки пръстен */
#define RX_POSTED 200          /* колко празни буфера държим при картата */
#define NTXB      64           /* буфери за изпращане */
#define BUFSZ     2048
#define RX_DMA_SZ 1536

/* дескриптори – в реда, в който ги вижда картата при нашата настройка за подреждане на байтовете */
struct rxbd { uint32_t addr_hi, addr_lo, idx_len, type_flags, csum, err_vlan, reserved, opaque; };
struct txbd { uint32_t addr_hi, addr_lo, len_flags, vlan_tag; };
struct status_blk {
    uint32_t status, tag;
    uint16_t rx_jumbo_cons, rx_cons, rx_mini_cons, reserved;
    struct { uint16_t rx_prod, tx_cons; } idx[16];
};

static volatile uint8_t *regs;
static int pbus, pdev, pfn, pcie_cap;
static uint32_t chip_id, misc_ctrl, grc_swap, mac_mode, phy_id;
static struct rxbd *std_ring, *ret_ring;
static struct txbd *tx_ring;
static volatile struct status_blk *st;
static uint8_t *rxbuf, *txbuf;
static int ret_ptr, std_prod, tx_prod;
static int link_up, link_speed, link_full;
static uint64_t link_checked, last_kick, link_down_since;
static const char *model;
char tg3_diag[160];

static const struct { uint16_t id; const char *name; } models[] = {
    { 0x1698, "Broadcom BCM5784M" },
};

int tg3_known(uint16_t vendor, uint16_t device) {
    if (vendor != 0x14E4) return 0;
    for (unsigned k = 0; k < sizeof(models) / sizeof(models[0]); k++) if (device == models[k].id) return 1;
    return 0;
}

static void udelay(uint32_t us) { while (us--) inb(0x80); }   /* ~1 µs */
static uint32_t rd(uint32_t r) { return *(volatile uint32_t *)(regs + r); }
static void wr(uint32_t r, uint32_t v) { *(volatile uint32_t *)(regs + r) = v; }
static void wrf(uint32_t r, uint32_t v) { wr(r, v); (void)rd(r); }        /* запис + прочитане (да стигне) */
static void mem_wr(uint32_t off, uint32_t v) { wrf(PCI_MEM_WIN_BASE, off); wrf(PCI_MEM_WIN_DATA, v); wrf(PCI_MEM_WIN_BASE, 0); }
static uint32_t mem_rd(uint32_t off) { wrf(PCI_MEM_WIN_BASE, off); uint32_t v = rd(PCI_MEM_WIN_DATA); wrf(PCI_MEM_WIN_BASE, 0); return v; }
static uint32_t hi32(const void *p) { return (uint32_t)((uint64_t)p >> 32); }
static uint32_t lo32(const void *p) { return (uint32_t)(uint64_t)p; }

static int mii_rd(int reg, uint32_t *val) {
    wrf(MAC_MI_COM, (1u << 21) | (uint32_t)reg << 16 | MI_CMD_READ | MI_BUSY);
    for (int i = 0; i < 5000; i++) {
        udelay(10);
        uint32_t v = rd(MAC_MI_COM);
        if (!(v & MI_BUSY)) { udelay(5); *val = rd(MAC_MI_COM) & 0xFFFF; return 0; }
    }
    return -1;
}
static int mii_wr(int reg, uint32_t val) {
    wrf(MAC_MI_COM, (1u << 21) | (uint32_t)reg << 16 | (val & 0xFFFF) | MI_CMD_WRITE | MI_BUSY);
    for (int i = 0; i < 5000; i++) { udelay(10); if (!(rd(MAC_MI_COM) & MI_BUSY)) { udelay(5); return 0; } }
    return -1;
}

/* допълнителни регистри на физическия слой на Broadcom */
#define MII_DSP_RW_PORT  0x15
#define MII_DSP_ADDRESS  0x17
#define MII_AUX_CTRL     0x18
#define MII_ISTAT        0x1A
#define MII_IMASK        0x1B
#define MII_MISC_SHDW    0x1C
#define OTP_MODE         0x7500
#define OTP_CTRL         0x7504
#define OTP_STATUS       0x7508
#define OTP_ADDRESS      0x750C
#define OTP_READ_DATA    0x7514

static int auxctl_rd(int sel, uint32_t *v) {
    if (mii_wr(MII_AUX_CTRL, (uint32_t)sel << 12 | 0x7)) return -1;
    return mii_rd(MII_AUX_CTRL, v);
}
static int auxctl_wr(int sel, uint32_t v) {
    if (sel == 7) v |= 0x8000;                            /* MISC: разрешение за запис */
    return mii_wr(MII_AUX_CTRL, v | sel);
}
static int smdsp(int on) {                                /* достъп до DSP на физическия слой */
    uint32_t v;
    if (auxctl_rd(0, &v)) return -1;
    v = on ? (v | 0x0800) : (v & ~0x0800u);
    return auxctl_wr(0, v | 0x0400);
}
static void dsp_wr(uint32_t reg, uint32_t v) { mii_wr(MII_DSP_ADDRESS, reg); mii_wr(MII_DSP_RW_PORT, v); }

static int otp_cmd(uint32_t cmd) {
    wr(OTP_CTRL, cmd | 1); wr(OTP_CTRL, cmd);
    for (int i = 0; i < 100; i++) { if (rd(OTP_STATUS) & 1) return 0; udelay(10); }
    return -1;
}
/* фабрични настройки на физическия слой, записани в чипа (OTP) */
static uint32_t otp_phycfg(void) {
    wr(OTP_MODE, 1);
    if (otp_cmd(8)) return 0;
    wr(OTP_ADDRESS, 0xA0);
    if (otp_cmd(0)) return 0;
    uint32_t top = rd(OTP_READ_DATA);
    wr(OTP_ADDRESS, 0x80);
    if (otp_cmd(0)) return 0;
    uint32_t bot = rd(OTP_READ_DATA);
    return (top & 0xFFFF) << 16 | bot >> 16;
}

static uint32_t phy_otp, phy_bmcr_after, phy_resets;

/* събужда и рестартира физическия слой, както прави драйверът на производителя */
static void phy_init(void) {
    auxctl_wr(2, 0);                                      /* без пестене на енергия / изолиране (оставени от BIOS за WOL) */
    int not_ax = (chip_id >> 8) != 0x57840;
    uint32_t cpmu = 0;
    if (not_ax) {
        cpmu = rd(CPMU_CTRL);
        if (cpmu & 0x00010000) wr(CPMU_CTRL, cpmu & ~0x00010000u);   /* GPHY_10MB_RXONLY */
    }
    uint32_t v = 0;
    mii_wr(MII_BMCR, 0x8000);                             /* рестарт на физическия слой */
    for (int i = 0; i < 5000; i++) {
        if (!mii_rd(MII_BMCR, &v) && !(v & 0x8000)) { udelay(40); break; }
        udelay(10);
    }
    phy_bmcr_after = v;
    if (cpmu & 0x00010000) { dsp_wr(0x0F08, 0x0200 | 0x0001); wr(CPMU_CTRL, cpmu); }
    if (!not_ax) {
        v = rd(CPMU_LSPD_1000MB_CLK);
        if ((v & 0x001F0000u) == 0x00110000u) { udelay(40); wrf(CPMU_LSPD_1000MB_CLK, v & ~0x001F0000u); }
    }
    if (not_ax) {
        phy_otp = otp_phycfg();
        if (!phy_otp) phy_otp = 0x286C1640;
        if (!smdsp(1)) {
            uint32_t o = phy_otp;
            dsp_wr(0x0001, ((o & 0xE0) >> 1) | 7);
            dsp_wr(0x001F, ((o & 0x300) >> 1) | ((o & 0x400) >> 1));
            dsp_wr(0x601F, ((o & 0x800) >> 11) | 2);
            dsp_wr(0x0F75, (o & 0xFF000000u) >> 24);
            dsp_wr(0x0F96, (o & 0xF000) >> 8);
            dsp_wr(0x0F97, ((o & 0xE00000) >> 11) | ((o & 0x1C0000) >> 16));
            smdsp(0);
        }
    }
    mii_wr(MII_MISC_SHDW, 0x8000 | 0x1400 | 0x1F);        /* без автоматично изключване (APD) */
    mii_wr(MII_MISC_SHDW, 0x8000 | 0x2800 | 0x0001);
    if (!smdsp(1)) { mii_wr(MII_DSP_ADDRESS, 0x000A); mii_wr(MII_DSP_RW_PORT, 0x010B); smdsp(0); }   /* поправка за трептене */
    if (!auxctl_rd(7, &v)) auxctl_wr(7, v | 0x0010);      /* по-ниска скорост при лош кабел */
    auxctl_wr(2, 0);
    mii_rd(MII_ISTAT, &v); mii_rd(MII_ISTAT, &v);
    mii_wr(MII_IMASK, 0xFFFF);
    mii_wr(MII_ADVERTISE, 0x01E1);                        /* 10/100, пълен и полудуплекс */
    mii_wr(MII_CTRL1000, 0x0300);                         /* 1000 */
    mii_wr(MII_BMCR, 0x1200);                             /* автоматично договаряне */
    phy_resets++;
}

static int pci_cap(int id) {
    if (!(pci_read(pbus, pdev, pfn, 0x04) & (1u << 20))) return 0;
    int p = pci_read(pbus, pdev, pfn, 0x34) & 0xFC;
    for (int n = 0; p && n < 48; n++) {
        uint32_t v = pci_read(pbus, pdev, pfn, p);
        if ((v & 0xFF) == (uint32_t)id) return p;
        p = (v >> 8) & 0xFC;
    }
    return 0;
}

/* рестарт на ядрото на чипа; вграденият фърмуер (bootcode) после се зарежда отново */
static int chip_reset(void) {
    uint32_t cmd = pci_read(pbus, pdev, pfn, 0x04) & 0xFFFF;
    wr(GRC_FASTBOOT_PC, 0);
    uint32_t v = 1;                                       /* CORECLK_RESET */
    if (pcie_cap) { wr(GRC_MISC_CFG, 1u << 29); v |= 1u << 29; }
    wr(GRC_MISC_CFG, v);                                  /* без прочитане: чипът не отговаря сега */
    udelay(120);
    (void)pci_read(pbus, pdev, pfn, 0x04);
    udelay(120);
    if (pcie_cap) {
        uint32_t dc = pci_read(pbus, pdev, pfn, pcie_cap + 8);
        dc &= ~((1u << 4) | (1u << 11));                  /* без relaxed ordering / no snoop */
        dc |= 0x000F0000u;                                /* изчиства грешките в DEVSTA */
        pci_write(pbus, pdev, pfn, pcie_cap + 8, dc);
    }
    pci_write(pbus, pdev, pfn, PCI_MISC_HOST_CTRL, misc_ctrl);
    pci_write(pbus, pdev, pfn, PCI_PCISTATE, 0x60);       /* ROM_ENABLE | ROM_RETRY_ENABLE */
    pci_write(pbus, pdev, pfn, 0x04, cmd);
    wr(MEMARB_MODE, 2);
    int ok = 0;
    for (int i = 0; i < 100000; i++) {                    /* до 1 с: фърмуерът отговаря с ~MAGIC */
        if (mem_rd(SRAM_FW_MBOX) == ~(uint32_t)FW_MAGIC) { ok = 1; break; }
        udelay(10);
    }
    wr(GRC_MODE, grc_swap);
    wrf(MAC_MODE, 0); udelay(40);
    wrf(MAC_MI_MODE, 0x00008000); udelay(80);             /* MDIO 500 kHz (чип с CPMU), без автоматично питане */
    if (pcie_cap) wr(0x7C00, rd(0x7C00) | (1u << 25));
    return ok;
}

/* съобщава на чипа скоростта, която физическият слой е договорил */
static void link_check(void) {
    uint32_t bmsr = 0, aux = 0;
    if (mii_rd(MII_BMSR, &bmsr) || mii_rd(MII_BMSR, &bmsr)) return;   /* битът за връзка се „залепва“: чете се два пъти */
    int up = (bmsr & 4) != 0;
    if (up && !mii_rd(MII_AUX_STAT, &aux)) {
        switch (aux & 0x0700) {
        case 0x0100: link_speed = 10;   link_full = 0; break;
        case 0x0200: link_speed = 10;   link_full = 1; break;
        case 0x0300: link_speed = 100;  link_full = 0; break;
        case 0x0500: link_speed = 100;  link_full = 1; break;
        case 0x0600: link_speed = 1000; link_full = 0; break;
        case 0x0700: link_speed = 1000; link_full = 1; break;
        default: up = 0;
        }
    }
    if (up == link_up) return;
    link_up = up;
    if (up && pcie_cap) {                                 /* 5784: CLKREQ само при гигабит */
        uint32_t lc = pci_read(pbus, pdev, pfn, pcie_cap + 0x10) & 0xFFFF;
        if (link_speed == 1000) lc |= 0x100; else lc &= ~0x100u;
        pci_write(pbus, pdev, pfn, pcie_cap + 0x10, lc);
    }
    mac_mode &= ~0x0000000Eu;                             /* PORT_MODE и HALF_DUPLEX */
    mac_mode |= (!up || link_speed == 1000) ? 0x8 : 0x4; /* GMII или MII */
    if (up && !link_full) mac_mode |= 0x2;
    wrf(MAC_MODE, mac_mode); udelay(40);
    wrf(MAC_STATUS, 0x00401018);                          /* изчистваме събитията за промяна */
    wrf(MAC_EVENT, 0x00001000);
}

static void link_tick(void) {
    uint64_t t = timer_ticks();
    if (t - link_checked < 50 && link_checked) return;    /* веднъж на половин секунда */
    link_checked = t;
    link_check();
    if (link_up) link_down_since = t;
    else if (t - link_down_since > 1500) {               /* 15 с без връзка: събуждаме физическия слой отново */
        link_down_since = t;
        phy_init();
    }
}

int tg3_link(void) {
    if (!regs) return 0;
    uint64_t f = irq_save();
    link_tick();
    irq_restore(f);
    return link_up;
}

static int fail(const char *what) {
    ksprintf(tg3_diag, "%s: %s (chip %x, MAC_MODE %x)", model ? model : "Broadcom", what, chip_id, regs ? rd(MAC_MODE) : 0);
    regs = 0;
    return 0;
}

int tg3_init(void) {
    model = 0;
    for (int b = 0; b < 256 && !model; b++)
        for (int d = 0; d < 32 && !model; d++)
            for (int f = 0; f < 8 && !model; f++) {
                uint32_t id = pci_read(b, d, f, 0);
                if ((id & 0xFFFF) == 0xFFFF) { if (f == 0) break; continue; }
                if ((id & 0xFFFF) != 0x14E4) continue;
                for (unsigned k = 0; k < sizeof(models) / sizeof(models[0]); k++)
                    if ((id >> 16) == models[k].id) { model = models[k].name; pbus = b; pdev = d; pfn = f; }
            }
    if (!model) return 0;

    /* захранване D0, достъп до паметта и DMA */
    int pm = pci_cap(0x01);
    if (pm && (pci_read(pbus, pdev, pfn, pm + 4) & 3)) {
        pci_write(pbus, pdev, pfn, pm + 4, pci_read(pbus, pdev, pfn, pm + 4) & ~3u);
        udelay(10000);
    }
    pcie_cap = pci_cap(0x10);
    pci_write(pbus, pdev, pfn, 0x04, (pci_read(pbus, pdev, pfn, 0x04) & 0xFFFF) | 0x06);
    uint32_t bar0 = pci_read(pbus, pdev, pfn, 0x10);
    if (bar0 & 1) return fail("BAR0 is not memory");
    uint64_t base = bar0 & ~0xFULL;
    if (((bar0 >> 1) & 3) == 2) base |= (uint64_t)pci_read(pbus, pdev, pfn, 0x14) << 32;
    regs = mmio_map(base, 0x10000);
    if (!regs) return fail("cannot map registers");

    /* регистрите – без размяна на байтове; дескрипторите – в нашия ред */
    misc_ctrl = MHC_MASK_PCI_INT | MHC_WORD_SWAP | MHC_INDIR_ACCESS | MHC_PCISTATE_RW;
    pci_write(pbus, pdev, pfn, PCI_MISC_HOST_CTRL, misc_ctrl);
    chip_id = pci_read(pbus, pdev, pfn, PCI_MISC_HOST_CTRL) >> 16;
    if ((chip_id >> 12) == 0xF) chip_id = pci_read(pbus, pdev, pfn, PCI_PRODID_ASICREV);
    grc_swap = 0x20 | 0x10 | 0x04;                        /* WSWAP_DATA | BSWAP_DATA | WSWAP_NONFRM_DATA */
    wr(MEMARB_MODE, rd(MEMARB_MODE) | 2);
    wrf(MBOX_INTERRUPT_0, 1);                             /* без прекъсвания */

    /* MAC адрес: от фърмуера или от регистрите (преди рестарта – за всеки случай) */
    uint8_t mac[6];
    uint32_t h = rd(MAC_ADDR_0_HIGH), l = rd(MAC_ADDR_0_LOW);
    mac[0] = h >> 8; mac[1] = h; mac[2] = l >> 24; mac[3] = l >> 16; mac[4] = l >> 8; mac[5] = l;

    mem_wr(SRAM_FW_MBOX, FW_MAGIC);                       /* „драйверът започва“ */
    int fw_ok = chip_reset();

    h = mem_rd(SRAM_MAC_HIGH_MBOX);
    if ((h >> 16) == 0x484B) {
        l = mem_rd(SRAM_MAC_LOW_MBOX);
        uint8_t m[6] = { h >> 8, h, l >> 24, l >> 16, l >> 8, l };
        if (!(m[0] & 1) && (m[0] | m[1] | m[2] | m[3] | m[4] | m[5])) memcpy(mac, m, 6);
    }
    if ((mac[0] & 1) || !(mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5])) {
        h = rd(MAC_ADDR_0_HIGH); l = rd(MAC_ADDR_0_LOW);
        mac[0] = h >> 8; mac[1] = h; mac[2] = l >> 24; mac[3] = l >> 16; mac[4] = l >> 8; mac[5] = l;
    }
    memcpy(net.mac, mac, 6);

    if ((chip_id >> 8) == 0x57840) {                      /* 5784 A0/A1: часовници на CPMU */
        wr(CPMU_CTRL, rd(CPMU_CTRL) & ~0x600u);
        wr(CPMU_LSPD_10MB_CLK, (rd(CPMU_LSPD_10MB_CLK) & ~0x001F0000u) | 0x00130000u);
        wr(CPMU_LNK_AWARE_PWRMD, (rd(CPMU_LNK_AWARE_PWRMD) & ~0x001F0000u) | 0x00130000u);
        wr(CPMU_HST_ACC, (rd(CPMU_HST_ACC) & ~0x001F0000u) | 0x00130000u);
        uint32_t v = rd(CPMU_LSPD_1000MB_CLK);
        if ((v & 0x001F0000u) == 0x00110000u) { udelay(40); wrf(CPMU_LSPD_1000MB_CLK, v & ~0x001F0000u); }
    }

    /* памет за пръстените и буферите (физическа = виртуална в ядрото) */
    uint8_t *mem = pmm_alloc_aligned(11, 1);
    rxbuf = pmm_alloc_aligned(RING * BUFSZ / 4096, 1);
    txbuf = pmm_alloc_aligned(NTXB * BUFSZ / 4096, 1);
    if (!mem || !rxbuf || !txbuf) return fail("out of memory");
    memset(mem, 0, 11 * 4096);
    std_ring = (struct rxbd *)mem;                        /* 16 KB */
    ret_ring = (struct rxbd *)(mem + 16384);              /* 16 KB */
    tx_ring = (struct txbd *)(mem + 32768);               /* 8 KB */
    st = (volatile struct status_blk *)(mem + 40960);
    for (int i = 0; i < RING; i++) {
        uint8_t *b = rxbuf + i * BUFSZ;
        std_ring[i].addr_hi = hi32(b); std_ring[i].addr_lo = lo32(b);
        std_ring[i].idx_len = RX_DMA_SZ;
        std_ring[i].type_flags = 0x0004;                  /* END */
        std_ring[i].opaque = 0x00010000u | i;             /* стандартен пръстен, номер */
    }

    wr(GRC_MODE, grc_swap | 0x00020000 | 0x00100000 | 0x04000000 | 0x00010000);  /* HOST_SENDBDS, NO_TX_PHDR_CSUM, IRQ_ON_MAC_ATTN, HOST_STACKUP */
    wr(GRC_MISC_CFG, (rd(GRC_MISC_CFG) & ~0xFFu) | (65u << 1));   /* таймер: 66 MHz / 66 = 1 µs */

    /* мениджър на буферите */
    wr(BUFMGR_MB_RDMA_LOW, 0x00); wr(BUFMGR_MB_MACRX_LOW, 0x10); wr(BUFMGR_MB_HIGH, 0x60);
    wr(BUFMGR_DMA_LOW, 5); wr(BUFMGR_DMA_HIGH, 10);
    wr(BUFMGR_MODE, 2 | 4);
    int i;
    for (i = 0; i < 2000 && !(rd(BUFMGR_MODE) & 2); i++) udelay(10);
    if (i >= 2000) return fail("buffer manager did not start");

    wr(RCVBDI_STD_THRESH, 16);
    wr(RCVDBDI_STD_BD + 0, hi32(std_ring)); wr(RCVDBDI_STD_BD + 4, lo32(std_ring));
    wr(RCVDBDI_STD_BD + 0xC, SRAM_RX_BUFFER_DESC);
    wr(RCVDBDI_STD_BD + 8, 512u << 16);
    std_prod = RX_POSTED;
    wr(MBOX_RCV_STD_PROD, std_prod);
    wr(MBOX_RCV_JUMBO_PROD, 0);

    /* пръстени: изпращане и върнати, статус блок */
    wrf(MBOX_INTERRUPT_0, 1);
    tx_prod = 0; ret_ptr = 0;
    wr(MBOX_SNDHOST_PROD_0, 0);
    wr(MBOX_RCVRET_CON_0, 0);
    wr(HOSTCC_STATUS_BLK + 0, hi32((void *)st)); wr(HOSTCC_STATUS_BLK + 4, lo32((void *)st));
    mem_wr(SRAM_SEND_RCB + 0, hi32(tx_ring)); mem_wr(SRAM_SEND_RCB + 4, lo32(tx_ring));
    mem_wr(SRAM_SEND_RCB + 8, (uint32_t)RING << 16); mem_wr(SRAM_SEND_RCB + 0xC, SRAM_TX_BUFFER_DESC);
    mem_wr(SRAM_RCV_RET_RCB + 0, hi32(ret_ring)); mem_wr(SRAM_RCV_RET_RCB + 4, lo32(ret_ring));
    mem_wr(SRAM_RCV_RET_RCB + 8, (uint32_t)RING << 16); mem_wr(SRAM_RCV_RET_RCB + 0xC, 0);

    /* MAC адрес (4 гнезда) и случайно закъснение при сблъсък */
    for (int k = 0; k < 4; k++) {
        wr(MAC_ADDR_0_HIGH + k * 8, (uint32_t)mac[0] << 8 | mac[1]);
        wr(MAC_ADDR_0_LOW + k * 8, (uint32_t)mac[2] << 24 | (uint32_t)mac[3] << 16 | (uint32_t)mac[4] << 8 | mac[5]);
    }
    wr(MAC_TX_BACKOFF_SEED, (mac[0] + mac[1] + mac[2] + mac[3] + mac[4] + mac[5]) & 0x3FF);
    wr(MAC_RX_MTU_SIZE, 1500 + 14 + 4 + 4);
    wr(MAC_TX_LENGTHS, (2u << 12) | (6u << 8) | 32);
    wr(MAC_RCV_RULE_CFG, 8);
    wr(RCVLPC_CONFIG, 0x181);

    uint32_t rdmac = 0x3FE | 0x800 | 0x1000 | 0x2000 | 0x08000000;   /* грешки, проверки за повреда, LSO */
    if (pcie_cap) rdmac |= 0x30000;                       /* FIFO_LONG_BURST */
    wr(RDMA_RSRVCTRL, rd(RDMA_RSRVCTRL) | 4);             /* FIFO_OFLW_FIX */

    wr(RCVLPC_STATS_ENABLE, rd(RCVLPC_STATS_ENABLE) & ~0x00040000u);
    wr(RCVLPC_STATSCTRL, 1);
    wr(SNDDATAI_STATSENAB, 0xFFFFFF);
    wr(SNDDATAI_STATSCTRL, 3);

    /* обединяване: статус блокът се обновява скоро след всеки кадър */
    wr(HOSTCC_MODE, 0);
    for (i = 0; i < 2000 && (rd(HOSTCC_MODE) & 2); i++) udelay(10);
    wr(HOSTCC_RXCOL_TICKS, 20); wr(HOSTCC_RXMAX_FRAMES, 1); wr(HOSTCC_RXCOAL_MAXF, 1);
    wr(HOSTCC_TXCOL_TICKS, 50); wr(HOSTCC_TXMAX_FRAMES, 8); wr(HOSTCC_TXCOAL_MAXF, 1);
    wr(HOSTCC_MODE, 2);

    wr(RCVCC_MODE, 2 | 4);
    wr(RCVLPC_MODE, 2);
    mac_mode = 0x00004000 | 0x00000800 | 0x00200000 | 0x00400000 | 0x00800000 | 0x8;  /* статистика, TDE/RDE/FHDE, GMII */
    wrf(MAC_MODE, mac_mode | 0x00001000 | 0x00008000); udelay(40);
    wrf(GRC_LOCAL_CTRL, (rd(GRC_LOCAL_CTRL) & 0x0001F800u) | 0x00000008u | 0x01000000u); udelay(100);  /* GPIO както са, INT_ON_ATTN, AUTO_SEEPROM */
    wrf(WDMAC_MODE, 0x3FE | 0x20000000); udelay(40);
    wrf(RDMAC_MODE, rdmac); udelay(40);
    wr(RCVDCC_MODE, 2 | 4);
    wr(SNDDATAC_MODE, 2);
    wr(SNDBDC_MODE, 2 | 4);
    wr(RCVBDI_MODE, 2 | 4);
    wr(RCVDBDI_MODE, 2 | 0x10);
    wr(SNDDATAI_MODE, 2 | 8);
    wr(SNDBDI_MODE, 2 | 4);
    wr(SNDBDS_MODE, 2 | 4);
    wrf(MAC_TX_MODE, 2 | 0x100); udelay(100);             /* ENABLE | MBUF_LOCKUP_FIX */
    wrf(MAC_RX_MODE, 2 | 0x01000000); udelay(10);         /* ENABLE | IPV6_CSUM */
    wr(MAC_LED_CTRL, 0x800);                              /* светлините следват физическия слой */
    wr(MAC_MI_STAT, 1);
    wrf(MAC_RX_MODE, 2 | 0x01000000); udelay(10);
    wrf(MAC_LOW_WMARK_MAX_RX, 2);

    /* физически слой: обявяваме 10/100/1000 и пускаме автоматично договаряне */
    uint32_t id1 = 0, id2 = 0;
    if (mii_rd(MII_PHYSID1, &id1) || mii_rd(MII_PHYSID2, &id2)) return fail("PHY does not answer");
    phy_id = id1 << 16 | id2;
    phy_init();
    link_up = 0; link_checked = 0; link_down_since = timer_ticks();

    /* без групови адреси; правилата за приемане както при производителя */
    for (int k = 0; k < 4; k++) wr(MAC_HASH_REG_0 + k * 4, 0);
    wr(MAC_RCV_RULE_0, 0xC2000000u & 0x7FFFFFFFu); wr(MAC_RCV_VALUE_0, 0x7FFFFFFFu);
    wr(MAC_RCV_RULE_0 + 8, 0x86000004u & 0x7FFFFFFFu); wr(MAC_RCV_VALUE_0 + 8, 0x7FFFFFFFu);
    for (int k = 4; k < 8; k++) { wr(MAC_RCV_RULE_0 + k * 8, 0); wr(MAC_RCV_VALUE_0 + k * 8, 0); }

    ksprintf(tg3_diag, "%s: chip %x, PHY %x%s", model, chip_id, phy_id, fw_ok ? "" : ", firmware did not answer");
    net.nic = model;
    net.has_nic = 1;
    net.link = tg3_link;
    net.send = tg3_send;
    net.recv = tg3_recv;
    net.info = tg3_info;
    return 1;
}

/* казва на картата да запише статус блока веднага (ако не го е обновила сама) */
static void kick(void) {
    uint64_t t = timer_ticks();
    if (t == last_kick) return;
    last_kick = t;
    wr(HOSTCC_MODE, 2 | 8);                               /* ENABLE | NOW */
}

int tg3_send(const void *data, int len) {
    if (!regs || len > 1514 || len < 14) return -1;
    uint64_t f = irq_save();
    int t;
    for (t = 0; t < 20000; t++) {                         /* до ~20 ms място в пръстена */
        int cons = st->idx[0].tx_cons;
        if (((tx_prod - cons) & (RING - 1)) < NTXB - 1) break;
        kick();
        udelay(1);
    }
    if (t >= 20000) { irq_restore(f); return -1; }
    uint8_t *b = txbuf + (tx_prod % NTXB) * BUFSZ;
    memcpy(b, data, len);
    if (len < 60) { memset(b + len, 0, 60 - len); len = 60; }   /* минимален кадър */
    struct txbd *d = &tx_ring[tx_prod];
    d->addr_hi = hi32(b); d->addr_lo = lo32(b);
    d->len_flags = (uint32_t)len << 16 | 0x0004;          /* END */
    d->vlan_tag = 0;
    __asm__ volatile("" ::: "memory");
    tx_prod = (tx_prod + 1) & (RING - 1);
    wr(MBOX_SNDHOST_PROD_0, tx_prod);
    irq_restore(f);
    return 0;
}

/* взема един приет кадър (копира го в buf); 0 ако няма, -1 ако е повреден */
int tg3_recv(void *buf) {
    if (!regs) return 0;
    link_tick();
    if (ret_ptr == st->idx[0].rx_prod) { kick(); return 0; }
    __asm__ volatile("" ::: "memory");
    struct rxbd *d = &ret_ring[ret_ptr];
    uint32_t slot = d->opaque & 0xFFFF;
    int len = (int)(d->idx_len & 0xFFFF) - 4;             /* без контролната сума (FCS) */
    int bad = ((d->err_vlan & 0x01EF0000u) && !(d->err_vlan & 0x00100000u)) ||
              (d->opaque & 0x70000) != 0x10000 || slot >= RING || len < 14 || len > 1518;
    if (!bad) memcpy(buf, rxbuf + slot * BUFSZ, len);
    ret_ptr = (ret_ptr + 1) & (RING - 1);
    wr(MBOX_RCVRET_CON_0, ret_ptr);
    std_prod = (std_prod + 1) & (RING - 1);               /* връщаме един празен буфер */
    wr(MBOX_RCV_STD_PROD, std_prod);
    return bad ? -1 : len;
}

/* подробности за ifconfig (за отстраняване на проблеми) */
void tg3_info(void) {
    if (!regs) return;
    uint32_t bmsr = 0, aux = 0;
    uint64_t f = irq_save();
    uint32_t bmcr = 0, adv = 0, lpa = 0, pwr = 0, misc = 0;
    mii_rd(MII_BMSR, &bmsr); mii_rd(MII_BMSR, &bmsr); mii_rd(MII_AUX_STAT, &aux);
    mii_rd(MII_BMCR, &bmcr); mii_rd(MII_ADVERTISE, &adv); mii_rd(0x05, &lpa);
    auxctl_rd(2, &pwr); auxctl_rd(7, &misc);
    irq_restore(f);
    if (link_up) kprintf("  speed   %d Mbit/s, %s duplex\n", link_speed, link_full ? "full" : "half");
    kprintf("  [tg3] %s\n", tg3_diag);
    kprintf("  [tg3] mode %x status %x bmsr %x aux %x rx %d/%d tx %d/%d\n", rd(MAC_MODE), rd(MAC_STATUS), bmsr, aux,
            st->idx[0].rx_prod, ret_ptr, st->idx[0].tx_cons, tx_prod);
    kprintf("  [tg3] rdma %x wdma %x bufmgr %x nobd %d discard %d err %d\n", rd(RDMAC_STATUS), rd(WDMAC_STATUS),
            rd(BUFMGR_STATUS), rd(RCVLPC_NO_RCV_BD_CNT), rd(RCVLPC_IN_DISCARDS), rd(RCVLPC_IN_ERRORS));
    kprintf("  [tg3] bmcr %x/%x adv %x lpa %x pwr %x misc %x cpmu %x otp %x resets %d\n", phy_bmcr_after, bmcr, adv, lpa,
            pwr, misc, rd(CPMU_CTRL), phy_otp, phy_resets);
}
