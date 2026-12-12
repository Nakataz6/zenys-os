/* Актуализации: нова версия на Zenys от GitHub (Releases), изтеглена през HTTPS */
#pragma once
#include <stdint.h>
enum { UPD_IDLE, UPD_CHECKING, UPD_UPTODATE, UPD_AVAILABLE, UPD_DOWNLOADING, UPD_INSTALLING, UPD_DONE, UPD_ERROR };
struct update_state {
    int state;
    uint32_t latest;          /* номер на сглобяването на новата версия */
    char latest_ver[32];
    uint32_t size;            /* размер на пакета */
    uint8_t sha[32];
    int percent;
    char msg[160];            /* на български, за прозореца */
};
extern struct update_state upd;
int  update_supported(void);  /* инсталирана система на диск (не флашка) */
void update_check(int verbose);
void update_install(void);
