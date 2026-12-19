/* th0mk's nfsu2-web runtime/guest.h (MIT, ../LICENSE.nfsu2-web) for mprace.c and mpcredit.c. Port change: a guest
 * call goes through roam_vita_call (native::callGuest), which stores no return address, so ret and gap are unused. */
#ifndef NFSU2_GUEST_H
#define NFSU2_GUEST_H
#include "cpu.h"

static inline int guest_ok(uint32_t a, uint32_t n){ return a && mem_is_committed(a) && mem_is_committed(a + n); }
static inline int guest_ok_bytes(uint32_t a, uint32_t n){ return a && mem_is_committed(a) && mem_is_committed(a + n - 1u); }
static inline uint32_t guest_rd32(uint32_t a){ return guest_ok(a, 3) ? MR32(a) : 0u; }
static inline void guest_read_str(uint32_t a, char *o, int n){
    int i = 0;
    for (; a && i + 1 < n && guest_ok(a + (uint32_t)i, 0) && MR8(a + (uint32_t)i); i++) o[i] = (char)MR8(a + (uint32_t)i);
    o[i] = 0;
}
static inline void guest_write_str(uint32_t a, const char *s, uint32_t cap){
    uint32_t i = 0;
    for (; s[i] && i + 1 < cap; i++) MR8(a + i) = (uint8_t)s[i];
    MR8(a + i) = 0;
}

#define GUEST_RET_MAINLOOP 0x00581475u

static inline uint32_t guest_call_ex(CPU *c, uint32_t fn, uint32_t ecx, uint32_t edx, int n, const uint32_t *arg,
                                     uint32_t ret, uint32_t gap){
    (void)c; (void)ret; (void)gap;
    return roam_vita_call(fn, ecx, edx, n, arg);
}
static inline uint32_t gcall(CPU *c, uint32_t fn, uint32_t ecx, int n, const uint32_t *arg){
    return guest_call_ex(c, fn, ecx, c->edx, n, arg, fn, 256u);
}
static inline uint32_t gcall_main(CPU *c, uint32_t fn, uint32_t ecx, int n, const uint32_t *arg){
    return guest_call_ex(c, fn, ecx, c->edx, n, arg, GUEST_RET_MAINLOOP, 256u);
}
#endif
