/* The race's numbers from the server (racerules.h); none: mprace.c's. */
#include "mprace.h"
#include <stddef.h>

static RaceNumbers g_numbers;
static int g_on;

void mprules_set(const RaceNumbers *n){
    g_on = n != NULL;
    if (!n) return;
    g_numbers = *n;
    rr_safe(&g_numbers);
}
const RaceNumbers *mprules(void){ return g_on ? &g_numbers : NULL; }
float mprace_grip_factor(const char *type_name, int net_mode){
    return g_on ? rr_factor(g_numbers.grip, g_numbers.ngrips, type_name, net_mode) : 1.f;
}
