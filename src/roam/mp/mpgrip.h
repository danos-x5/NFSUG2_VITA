/* (port) A trip's race: each car's tyre grip times mprace_grip_factor, held as the evened-out power is.
 * Part of mprace.c; docs/online-grip.md. */
#define PI_TYRES        0x100u        /* the axles' tyres, 0x20 bytes each (0x59D600, 0x5A8280 read them in place) */
#define TYRE_GRIP       0x08u         /* the cornering force's scale, +0xC what it holds, +0x10 what it holds sliding */
__attribute__((weak)) float mprace_grip_factor(const char *type_name, int net_mode){ (void)type_name; (void)net_mode; return 1.f; }
static uint32_t grip_field(uint32_t pi, int i){ return pi + PI_TYRES + 0x20u * (uint32_t)(i / 3) + TYRE_GRIP + 4u * (uint32_t)(i % 3); }
static void grip_read(uint32_t pi, float v[]){ for (int i = 0; i < RACEGRIP_FIELDS; i++) v[i] = MRF32(grip_field(pi, i)); }
static int grip_write(uint32_t pi, const float v[], int n){
    for (int i = 0; n && i < RACEGRIP_FIELDS; i++) MRF32(grip_field(pi, i)) = v[i];
    return n;
}
static int grip_apply(uint32_t pi, RaceGrip *g){
    float v[RACEGRIP_FIELDS];
    grip_read(pi, v);
    return grip_write(pi, v, racegrip_hold(g, v));
}
/* The cars changed, as balance_hold knows its own. */
static struct { int n; long check_at; struct { uint32_t car, vt, pi; RaceGrip g; } c[RACE_CARS_MAX]; } g_grip;
/* After the race: the infos outlive their world. */
static void grip_back(void){
    for (int i = 0; i < g_grip.n; i++){
        float v[RACEGRIP_FIELDS];
        grip_read(g_grip.c[i].pi, v);
        grip_write(g_grip.c[i].pi, v, racegrip_back(&g_grip.c[i].g, v));
    }
    memset(&g_grip, 0, sizeof g_grip);
}
#ifdef DEV_TOOLS
/* trip_grip_test: "ours=0.9,MIATA=1.1". */
static float grip_test(const char *name, int ours, float f){
    const char *t = rh_opt("NFSU2_MPRACE_GRIP");
    for (size_t n = strlen(name); t && *t; t = strchr(t, ',') ? strchr(t, ',') + 1 : 0)
        if ((!strncmp(t, name, n) && t[n] == '=') || (ours && !strncmp(t, "ours=", 5))) f = (float)atof(strchr(t, '=') + 1);
    return f;
}
int mprace_grip_scale(uint32_t car, float f){
    uint32_t pi = perf_info(car); RaceGrip g;
    memset(&g, 0, sizeof g); g.f = racegrip_clamp(f);
    return pi ? grip_apply(pi, &g) : 0;
}
#endif
/* The race's cars, once balance_race had them. */
static void grip_race(uint32_t ours, int mode){
    uint32_t car[RACE_CARS_MAX], pi[RACE_CARS_MAX]; int n;
    grip_back();
    race_cars(car, pi, &n);
    for (int i = 0; i < n; i++){
        char nm[0x20];
        if (!pi[i] || !type_name(pi[i], nm)) continue;
        float f = mprace_grip_factor(nm, mode);
#ifdef DEV_TOOLS
        f = grip_test(nm, car[i] == ours, f);
#endif
        f = racegrip_clamp(f);
        if (f == 1.f) continue;
        int j = g_grip.n++;
        g_grip.c[j].car = car[i]; g_grip.c[j].vt = MR32(car[i]); g_grip.c[j].pi = pi[i]; g_grip.c[j].g.f = f;
        grip_apply(pi[i], &g_grip.c[j].g);
        const float *b = g_grip.c[j].g.base;
        fprintf(stderr, "[mprace] f=%ld grip: racer %d%s: %s x%.3f (front %.3f %.3f %.3f, rear %.3f %.3f %.3f)\n", autotest_frame(), i,
                car[i] == ours ? " (ours)" : "", nm, (double)f, (double)b[0], (double)b[1], (double)b[2], (double)b[3],
                (double)b[4], (double)b[5]);
    }
    g_grip.check_at = clk() + 60;
}
/* In the race, every second: a car built again gets it again. */
static void grip_hold(long f){
    if (!g_grip.n || f < g_grip.check_at) return;
    if (guest_rd32(G_FLOW) != 6u || !(guest_rd32(G_GAMEMODE) & 0x200u)){ grip_back(); return; }
    g_grip.check_at = f + 60;
    uint32_t car[RACE_CARS_MAX], pis[RACE_CARS_MAX]; int n;
    race_cars(car, pis, &n);
    for (int i = 0; i < g_grip.n; i++){
        int in = 0;
        for (int k = 0; k < n; k++) in |= car[k] == g_grip.c[i].car;
        uint32_t pi = in && guest_rd32(g_grip.c[i].car) == g_grip.c[i].vt ? perf_info(g_grip.c[i].car) : 0;
        if (pi && grip_apply(pi, &g_grip.c[i].g))
            fprintf(stderr, "[mprace] f=%ld grip: car %08x was built again: x%.3f again\n", autotest_frame(), g_grip.c[i].car, (double)g_grip.c[i].g.f);
    }
}
