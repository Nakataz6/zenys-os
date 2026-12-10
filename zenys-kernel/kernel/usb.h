/* USB (xHCI): клавиатури, мишки и флашки */
#pragma once
#include "kernel.h"

struct usb_info {
    int controller, ports, keyboards, mice;
    volatile int storage, changed;       /* има флашка; промяна (свързана/извадена) */
    uint32_t storage_sectors;
    char storage_name[48];
};
extern struct usb_info usb;

int  usb_init(void);                     /* намира контролера */
void usb_start(void);                    /* изброява устройствата (след като таймерът работи) */
void usb_poll(void);                     /* вика се често */
int  usb_msd_read(uint32_t lba, uint32_t count, void *buf);
int  usb_msd_write(uint32_t lba, uint32_t count, const void *buf);
