/* Инсталатор на твърд диск */
#pragma once
#include "kernel.h"

enum { INST_IDLE, INST_RUNNING, INST_DONE, INST_FAILED };
struct install_state { volatile int state, percent; char step[96]; };
extern struct install_state inst;

int install_available(void);        /* има ли инсталационен пакет (зареден от USB/DVD) */
int install_start(void);            /* 0 = започна; -1 няма пакет/диск; -2 малък диск */
uint64_t install_size(void);
uint32_t install_files(void);
