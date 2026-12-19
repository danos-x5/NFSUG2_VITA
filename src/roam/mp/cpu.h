/* What th0mk's nfsu2-web runtime/cpu.h gives mprace.c and mpcredit.c (MIT, ../LICENSE.nfsu2-web), over the Vita host
 * of roam_game.c (roam_host_vita.h); their stderr lines go to the port's log. */
#ifndef ROAM_MP_CPU_H
#define ROAM_MP_CPU_H
#include "../roam_host_vita.h"
#include <stdio.h>

#define g_mem              roam_guest_base
#define mem_is_committed(a) roam_vita_committed(a)
#define SPLIT_PORT_TABLES  0x008655a0u   /* the input actions' subscriptions of the two ports (the stock game's) */

int roam_vita_fprintf(FILE *f, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
int roam_vita_fputc(int ch, FILE *f);
#define fprintf roam_vita_fprintf
#define fputc   roam_vita_fputc
#endif
