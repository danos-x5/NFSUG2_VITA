/* The race lobby's car: one of the career's own, for that race alone; the driven one first. Part of roam_game.c;
 * docs/online-menu-ui.md, "The race's car". */
#define G_FE_CARS       0x0083ad90u
#define FC_SLOTS        0x5954u       /* the career's cars: 5 of 0x7F8 bytes */
#define FC_SLOT_SZ      0x7f8u
#define FS_HANDLE       8u
#define FS_USED         0x10u
#define FS_KIND         0x14u         /* bit 2: the career's */
#define FS_OWNED        0x7f5u
#define C_CAR           0x8740u       /* Career: the driven car's handle */
#define RC_CARS         5
#define RCAR_LOAN_AT    (-2)          /* rcar_at(): the loaner */
static struct {
    int      n, at;                    /* the driven one is 0 */
    int      fixed;                    /* the lobby is ours, opened with this car */
    int64_t  next;
    uint32_t lobby, handle[RC_CARS], type[RC_CARS];
    uint8_t  more[RC_CARS];            /* its type counts more in some race */
    uint8_t  slot[RC_CARS];            /* the career's */
    char     name[RC_CARS][40];
    int      loan, loan_told;          /* the host's car is ours for the race (the server's word); its notice said */
    uint16_t loan_rating;              /* ...its rating, as the lobby has it */
    char     loan_name[40];
} g_rcar;
static int rcar_suv(uint32_t type){
    uint32_t t = rd32(G_CARTYPES) + type * 0x890u;
    return type < 256 && ok(t, 0x890) && MR8(t + 0x88au);
}
static void rcar_name(int i){
    uint32_t t = rd32(G_CARTYPES) + g_rcar.type[i] * 0x890u;
    char type[24] = "", key[40];
    if (ok(t, 0x890)) cstr(t, type, sizeof type);
    snprintf(key, sizeof key, "CAR_NAME_%s", type);
    if (!game_text(key, g_rcar.name[i], sizeof g_rcar.name[i]) || !g_rcar.name[i][0]) snprintf(g_rcar.name[i], sizeof g_rcar.name[i], "%s", type);
}
/* ---- a parked car's rating: the game's build of its physics in a ride of ours ---- */
#define FN_RIDE_NEW     0x0040c910u   /* thiscall ride: its constructor, without a destructor */
#define FN_PHYS_BUILD   0x005b4dc0u   /* thiscall ride +0x10 (mode, misc stats, 1) */
#define FS_LOOK         0x20u         /* what a rating comes from, to FS_LOOK_END */
#define FS_LOOK_END     0x389u
#define FS_PARTS        0x2ccu        /* to ride +0x2F0: the performance parts */
#define FS_TUNING       0x360u        /* to ride +0x398: the first tuning */
#define RCAR_LOOK_US    250000        /* a slot's turn */
static struct {
    uint32_t ride, at;
    int64_t  next;
    struct { uint32_t handle, crc; int rating; CarPerf perf; } s[RC_CARS];
} g_rrate;
static int rcar_used(uint32_t s){
    uint32_t vt = rd32(s);
    return ok(vt, 16) && rd32(s + FS_HANDLE) && rd32(s + FS_USED) && (rd32(s + FS_KIND) & 4u) && MR8(s + FS_OWNED);
}
static int rcar_rate(uint32_t s, CarPerf *p){
    memset(p, 0, sizeof *p); p->cls = -1;
    uint32_t type = gcall0(0, MR32(MR32(s) + 4u), s), types = rd32(G_CARTYPES);
    if (type >= 256 || !ok(types + type * 0x890u, 0x890)) return 0;
    if (!g_rrate.ride){
        uint32_t size = 0x910u, at = rh_call(0, FN_MALLOC, 0, 0, 1, &size);
        if (!at) return 0;
        g_rrate.ride = (at + 15u) & ~15u;
    }
    uint32_t ride = g_rrate.ride, init[4] = { type, 1, 0, 0 }, build[3] = { 0, 0, 1 };
    gcall0(0, FN_RIDE_NEW, ride);
    rh_call(0, FN_RIDE_INIT, ride, 0, 4, init);
    memcpy(GPTR(ride + 0x2f0u), GPTR(s + FS_PARTS), 0x94u);
    memcpy(GPTR(ride + 0x398u), GPTR(s + FS_TUNING), 0x29u);
    rh_call(0, FN_PHYS_BUILD, ride + 0x10u, 0, 3, build);
    float r = MRF32(ride + 0x18u);
    if (MR8(ride + 0x14u) == 0xffu || !(r > 0.f && r <= (float)CAR_RATING_MAX)) return 0;
    mprace_info_perf(ride + 0x10u, p);
    return (int)(r + 0.5f);
}
static void rcar_tell_car(uint32_t k);
/* slot k's rating, if its car changed */
static void rcar_look(uint32_t k){
    uint32_t s = G_FE_CARS + FC_SLOTS + k * FC_SLOT_SZ, h = rcar_used(s) ? rd32(s + FS_HANDLE) : 0;
    uint32_t crc = h ? rc_crc32(GPTR(s + FS_LOOK), FS_LOOK_END - FS_LOOK) : 0;
    if (g_rrate.s[k].handle == h && g_rrate.s[k].crc == crc) return;
    g_rrate.s[k].handle = h; g_rrate.s[k].crc = crc; g_rrate.s[k].rating = h ? rcar_rate(s, &g_rrate.s[k].perf) : 0;
    rcar_tell_car(k);
}
/* 0 not known */
static int rcar_rating_of(uint32_t handle){
    for (int k = 0; k < RC_CARS; k++) if (handle && g_rrate.s[k].handle == handle) return g_rrate.s[k].rating;
    return 0;
}
static int rcar_more(uint32_t type){
    uint32_t t = rd32(G_CARTYPES) + type * 0x890u;
    char name[24] = "";
    if (type < 256 && ok(t, 0x890)) cstr(t, name, sizeof name);
    return !strcmp(name, "COROLLA");
}
/* the owned cars in their slots' order, the driven one first */
static void rcar_read(void){
    uint32_t was = g_rcar.at < g_rcar.n ? g_rcar.handle[g_rcar.at] : 0, now = rd32(G_CAREER + C_CAR);
    g_rcar.n = g_rcar.at = 0;
    for (int pass = 0; pass < 2; pass++)
        for (uint32_t k = 0; k < RC_CARS; k++){
            uint32_t s = G_FE_CARS + FC_SLOTS + k * FC_SLOT_SZ, vt = rd32(s), h = rd32(s + FS_HANDLE);
            if (!rcar_used(s) || (h == now) != !pass) continue;
            int i = g_rcar.n++;
            g_rcar.handle[i] = h; g_rcar.type[i] = gcall0(0, MR32(vt + 4u), s);
            rcar_name(i);
            g_rcar.more[i] = rcar_more(g_rcar.type[i]); g_rcar.slot[i] = (uint8_t)k;
            if (h == was) g_rcar.at = i;
        }
    for (int i = 1; i < g_rcar.n; i++){        /* two of a kind */
        int same = 1;
        for (int j = 0; j < i; j++) same += g_rcar.type[j] == g_rcar.type[i];
        size_t len = strlen(g_rcar.name[i]);
        if (same > 1) snprintf(g_rcar.name[i] + len, sizeof g_rcar.name[i] - len, " (%d)", same);
    }
}
/* every slot now */
static void rcar_look_all(void){ for (uint32_t k = 0; k < RC_CARS; k++) rcar_look(k); }
/* car i can race r: an SUV's event takes SUVs; the driven one always stands */
static int rcar_can(int i, uint32_t r){ return i == 0 || !MR8(r + 0xdu) || rcar_suv(g_rcar.type[i]); }
/* ---- the race's rule (carrule.h) ---- */
static float rcar_weight(int more, int mode){ return more ? mprace_rating_weight("COROLLA", mode) : 1.f; }
/* its race's rating, as counted; 0 unknown, a career lobby's */
static float rcar_of(const MpLobby *l){
    int mode = ok(l->race, RACE_SZ) ? race_net_mode(l->race) : -1;
    if (l->staged || !mprace_evened(mode)) return 0.f;
    return (float)car_wire_rating(l->rating) * rcar_weight((l->rating & CAR_WIRE_MORE) != 0, mode);
}
static int rcar_rating(int i){ return rcar_rating_of(g_rcar.handle[i]); }
static float rcar_counted(int i, const MpLobby *l){ return (float)rcar_rating(i) * rcar_weight(g_rcar.more[i], race_net_mode(l->race)); }
static uint16_t rcar_wire(int i){
    if (i == RCAR_LOAN_AT) return g_rcar.loan_rating;
    int r = i >= 0 && i < g_rcar.n ? rcar_rating(i) : 0;
    return (uint16_t)(r ? (unsigned)r | (g_rcar.more[i] ? CAR_WIRE_MORE : 0u) : 0u);
}
/* the server's word; 0: the rules here */
static int rcar_word(const MpLobby *l, RaceVerdict *v){ return l->id && roam_vita_word(l->id, v); }
/* ---- the loaner: the host's car, for a guest the server lets in with none of its own ---- */
static struct { uint32_t lobby, crc; int64_t next; } g_rlend;   /* hosting: what we last lent */
static struct { char type[24]; uint8_t rec[MPRACE_LOAN_BYTES]; int n; } g_rloan;   /* a guest: the host's car as heard */
static int rcar_loans(const MpLobby *l){ RaceVerdict v; return rcar_word(l, &v) && rv_loaner(&v); }
static int rcar_type_named(const char *name){
    uint32_t types = rd32(G_CARTYPES);
    for (uint32_t i = 0; types && name[0] && i < 256u; i++){
        uint32_t t = types + i * 0x890u; char n[24] = "";
        if (!ok(t, 0x890)) break;
        cstr(t, n, sizeof n);
        if (!strcasecmp(n, name)) return (int)i;
    }
    return -1;
}
static int rcar_loan_begin(const MpLobby *l){
    if (!rcar_loans(l)){ g_rcar.loan = 0; return 0; }
    if (!g_rcar.loan || g_rcar.lobby != l->id){ g_rloan.n = 0; g_rcar.loan_told = 0; g_rcar.loan_name[0] = 0; }
    g_rcar.lobby = l->id; g_rcar.at = 0; g_rcar.fixed = 1; g_rcar.loan = 1; g_rcar.loan_rating = l->rating;
    rlog("[roam] f=%ld race lobby %08x: none of our cars may race it: the host's car is lent to us\n", rh_frame(), l->id);
    return 1;
}
/* mprace.c: the loaner's record, as heard for our lobby */
int roam_game_loaner(char type[24], uint8_t *rec, int cap){
    if (!g_rcar.loan || g_rcar.lobby != g_mp.l.id || g_rloan.n <= 0 || g_rloan.n > cap) return 0;
    snprintf(type, 24, "%s", g_rloan.type); memcpy(rec, g_rloan.rec, (size_t)g_rloan.n);
    return g_rloan.n;
}
/* a guest: the host's car as it comes, its notice once; a type this game lacks leaves the race */
static void rcar_loan_frame(int64_t host){
    if (!g_rcar.loan || g_rcar.lobby != g_mp.l.id || (g_mp.st != MP_ASKED && g_mp.st != MP_IN && g_mp.st != MP_COUNT)) return;
    char type[24] = ""; static uint8_t rec[MPRACE_LOAN_BYTES];
    int n = roam_vita_loaner(g_mp.l.id, type, rec, (int)sizeof rec);
    if (n > 0 && n <= (int)sizeof rec && (n != g_rloan.n || strcmp(type, g_rloan.type) || memcmp(rec, g_rloan.rec, (size_t)n))){
        snprintf(g_rloan.type, sizeof g_rloan.type, "%s", type); memcpy(g_rloan.rec, rec, (size_t)n); g_rloan.n = n;
        char key[40]; snprintf(key, sizeof key, "CAR_NAME_%s", type);
        if (!game_text(key, g_rcar.loan_name, sizeof g_rcar.loan_name) || !g_rcar.loan_name[0]) snprintf(g_rcar.loan_name, sizeof g_rcar.loan_name, "%s", type);
        rlog("[roam] f=%ld race lobby %08x: the host's car %s (%d bytes) is our loaner\n", rh_frame(), g_mp.l.id, type, n);
    }
    if (!g_rloan.n || g_rcar.loan_told || g_mp.st == MP_ASKED) return;
    g_rcar.loan_told = 1;
    char t[160];
    if (rcar_type_named(g_rloan.type) < 0){
        snprintf(t, sizeof t, RACE_NO_LOANER_HEAD "%s" RACE_NO_LOANER_TAIL, g_rcar.loan_name);
        mp_close(host, RC_LL_LEFT, t);
        return;
    }
    snprintf(t, sizeof t, RACE_LOANER_TEXT, g_rcar.loan_name);
    mp_note(host, t);
}
static int rcar_allowed(int i, const MpLobby *l){
    RaceVerdict v;
    if (rcar_word(l, &v)) return v.mask >> g_rcar.slot[i] & 1;
    return rcar_can(i, l->race) && car_allowed(i, rcar_counted(i, l), rcar_of(l), l->similar);
}
static void rcar_lists(const MpLobby *l, float *car, int *can){
    for (int i = 0; i < g_rcar.n; i++){ car[i] = rcar_counted(i, l); can[i] = rcar_can(i, l->race); }
}
static int rcar_pick(const MpLobby *l){
    RaceVerdict v;
    if (rcar_word(l, &v)){
        for (int i = 0; i < g_rcar.n; i++) if (v.def == g_rcar.slot[i]) return i;
        return g_rcar.n ? -1 : 0;
    }
    float car[RC_CARS]; int can[RC_CARS];
    rcar_lists(l, car, can);
    return g_rcar.n ? car_pick(car, can, g_rcar.n, rcar_of(l), l->similar) : 0;
}
/* carrule.h; mine: the best one's rating, CAR_STRONG the least */
static int rcar_fit(const MpLobby *l, int *mine){
    float car[RC_CARS]; int can[RC_CARS], which = -1;
    RaceVerdict v;
    *mine = 0;
    if (rcar_word(l, &v)){ *mine = v.mine; return rv_refused(&v) ? CAR_STRONG : v.result == RV_WEAK ? CAR_WEAK : CAR_FITS; }
    if (!ok(l->race, RACE_SZ)) return CAR_FITS;
    rcar_lists(l, car, can);
    int fit = car_best_fit(car, can, g_rcar.n, rcar_of(l), l->similar, &which);
    if (which >= 0) *mine = rcar_rating(which);
    return fit;
}
static int rcar_count(const MpLobby *l){ int n = 0; for (int i = 0; i < g_rcar.n; i++) n += rcar_allowed(i, l); return n; }

/* ours to choose for: the lobby, or the one to open */
static MpLobby *rcar_for(void){
    return g_mp.st == MP_HOST || g_mp.st == MP_IN ? &g_mp.l : g_mp.st == MP_IDLE && g_mp.choose.race ? &g_mp.choose : 0;
}
static int rcar_ours(const MpLobby *l){ return l && g_rcar.lobby && g_rcar.lobby == l->id && g_rcar.at < g_rcar.n; }
/* the chosen car, 0 the driven one */
static uint32_t rcar_handle(void){
    if (g_rcar.loan && g_rcar.lobby == g_mp.l.id) return MPRACE_LOANER;
    return g_rcar.lobby && g_rcar.lobby == g_mp.l.id && g_rcar.at > 0 && g_rcar.at < g_rcar.n ? g_rcar.handle[g_rcar.at] : 0;
}
/* lobby l's car from here on; 0 none may race there */
static int rcar_begin(const MpLobby *l){
    if (rcar_loan_begin(l)) return 1;
    rcar_look_all();
    if (!g_rcar.n) rcar_read();
    if (!MP_OWN){   /* nfsu2.xyz: the driven car, no switch */
        g_rcar.lobby = l->id; g_rcar.at = 0; g_rcar.fixed = 1;
        return 1;
    }
    int at = rcar_pick(l);
    if (at < 0) return 0;
    g_rcar.lobby = l->id; g_rcar.at = at; g_rcar.fixed = 0;
    if (at) rlog("[roam] f=%ld race lobby %08x: our car is too powerful (%d, the race's %d): %s, %d\n", rh_frame(), l->id, rcar_rating(0),
                 car_wire_rating(l->rating), g_rcar.name[at], rcar_rating(at));
    return 1;
}
static void rcar_next(void){
    const MpLobby *l = rcar_for();
    if (!rcar_ours(l) || g_rcar.fixed || !rcar_count(l)) return;
    do g_rcar.at = (g_rcar.at + 1) % g_rcar.n; while (!rcar_allowed(g_rcar.at, l));
    rlog("[roam] f=%ld race lobby %08x: the race's car is %s, %d\n", rh_frame(), l->id, g_rcar.name[g_rcar.at], rcar_rating(g_rcar.at));
}
static int rcar_mine(void){ return g_rcar.fixed && g_rcar.lobby == g_mp.l.id; }
static int rcar_at(void){ return g_rcar.loan ? RCAR_LOAN_AT : g_rcar.at; }
/* ours opens with the chosen car; its rating as sent */
static uint16_t rcar_host(const MpLobby *l){
    if (g_rcar.lobby != l->id){ rcar_look_all(); rcar_read(); g_rcar.lobby = l->id; g_rcar.at = 0; }
    g_rcar.fixed = 1;
    return rcar_wire(g_rcar.at);
}
/* the chosen car is an SUV; -1 the driven one is raced */
static int rcar_chosen_suv(void){ return g_rcar.loan ? -1 : rcar_handle() ? rcar_suv(g_rcar.type[g_rcar.at]) : -1; }
/* what the menu shows of it; nothing while none is to be chosen */
static void rcar_view(RaceLobbyView *o){
    const MpLobby *l = rcar_for();
    o->cars = 0; o->car[0] = 0; o->rating = o->strong = 0; o->weak = 0; o->loaner[0] = 0;
    if (g_rcar.loan && l && g_rcar.lobby == l->id){
        o->cars = 1; o->rating = car_wire_rating(g_rcar.loan_rating);
        snprintf(o->car, sizeof o->car, "%s", g_rcar.loan_name); snprintf(o->loaner, sizeof o->loaner, "%s", g_rcar.loan_name[0] ? g_rcar.loan_name : "?");
        return;
    }
    if (!rcar_ours(l)) return;
    o->cars = g_rcar.fixed ? 1 : rcar_count(l);
    snprintf(o->car, sizeof o->car, "%s", g_rcar.name[g_rcar.at]);
    o->rating = rcar_rating(g_rcar.at);
    if (g_rcar.fixed) return;
    RaceVerdict v;
    if (rcar_word(l, &v)){
        o->weak = v.weak >> g_rcar.slot[g_rcar.at] & 1;
        if (g_rcar.n && v.flags & RVF_STRONG) o->strong = rcar_rating(0);
        return;
    }
    o->weak = car_fit(rcar_counted(g_rcar.at, l), rcar_of(l)) == CAR_WEAK;
    if (g_rcar.n && !rcar_allowed(0, l)) o->strong = rcar_rating(0);
}
/* ---- what the server is told, and its numbers for our race (racerules.h) ---- */
#define RCAR_TELL_US 250000
static struct { int64_t next; uint32_t lobby, words, of, serial; int st, at; } g_rtell;
/* once a type: the sum takes a while */
static int rcar_edited(uint32_t type){
    static uint32_t known, edited;
    if (type >= 32) return 0;
    if (!(known >> type & 1u)){ known |= 1u << type; edited |= (uint32_t)(mprace_type_edited((int)type) != 0) << type; }
    return edited >> type & 1u;
}
static void rcar_tell_car(uint32_t k){
    uint32_t s = G_FE_CARS + FC_SLOTS + k * FC_SLOT_SZ, vt = rd32(s);
    RaceInfoCar c; memset(&c, 0, sizeof c);
    if (!rcar_used(s)){ roam_vita_tell_car((int)k, 0); return; }
    uint32_t type = gcall0(0, MR32(vt + 4u), s), t = rd32(G_CARTYPES) + type * 0x890u;
    const CarPerf *p = &g_rrate.s[k].perf;
    c.handle = rd32(s + FS_HANDLE); c.cls = -1;
    if (type < 256 && ok(t, 0x890)) cstr(t, c.type, sizeof c.type);
    if (g_rrate.s[k].handle == c.handle){
        c.rating = g_rrate.s[k].rating; c.cls = p->cls;
        c.kg = (int)rr_clamp(p->mass, 0.f, 65535.f, 0.f); c.kw = (int)rr_clamp(p->power / 1000.f, 0.f, 65535.f, 0.f);
        c.kmh = (int)rr_clamp(p->top * 3.6f, 0.f, 65535.f, 0.f); c.nitrous = (int)rr_clamp(p->nitrous + .5f, 0.f, 65535.f, 0.f);
        for (int i = 0; i < RR_LEVELS; i++) c.level[i] = (uint8_t)rr_clamp(p->level[i] * 10.f + .5f, 0.f, 30.f, 0.f);
    }
    c.flags = (rcar_suv(type) ? RI_CAR_SUV : 0) | (rcar_edited(type) ? RI_CAR_EDITED : 0);
    if (c.handle == rd32(G_CAREER + C_CAR)){ c.flags |= RI_CAR_DRIVEN; c.cls = mprace_car_class(player_car()); }
    roam_vita_tell_car((int)k, &c);
}
static void rcar_tell(int64_t host){
    const MpLobby *l = g_mp.st != MP_IDLE ? &g_mp.l : g_mp.choose.race ? &g_mp.choose : 0;
    int choosing = l == &g_mp.choose;
    if (host >= g_rtell.next){
        uint32_t stage = rd32(G_CAREER + C_STAGE);
        RaceInfoCareer c; memset(&c, 0, sizeof c);
        c.stage = (int)stage; c.driven = rd32(G_CAREER + C_CAR);
        c.flags = (rd32(G_CAREER + C_GUIDED) ? RI_STORY : 0) | (mprace_car_ok() ? 0 : RI_PROLOGUE) |
                  (stage < 8 && rd32(G_CAREER + C_STAGEREC + stage * 0x104u + 0xe8u) ? RI_SPONSOR : 0);
        for (uint32_t k = 0; k < RC_CARS; k++) c.cars += rcar_used(G_FE_CARS + FC_SLOTS + k * FC_SLOT_SZ);
        roam_vita_tell_career(&c);
    }
    uint32_t id = l ? l->id : 0;
    if (host >= g_rtell.next || id != g_rtell.lobby || g_mp.st != g_rtell.st || g_rcar.at != g_rtell.at){
        g_rtell.next = host + RCAR_TELL_US; g_rtell.lobby = id; g_rtell.st = g_mp.st; g_rtell.at = g_rcar.at;
        if (!l || !ok(l->race, RACE_SZ)) roam_vita_tell_lobby(0);
        else {
            static const uint8_t State[] = { RI_NONE, RI_HOST, RI_ASKED, RI_IN, RI_COUNT, RI_TRIP };
            uint32_t r = l->race; int at = g_rcar.lobby == l->id && g_rcar.at < g_rcar.n ? g_rcar.at : 0;
            RaceLobbyView d; memset(&d, 0, sizeof d); d.mode = race_net_mode(r); lobby_details(r, &d);
            RaceInfoLobby i; memset(&i, 0, sizeof i);
            int hosts = !choosing && g_mp.l.host == g_s.conf.self_id;
            i.lobby = l->id; i.race = MR32(r + 8u); i.state = choosing ? RI_CHOOSING : hosts && g_mp.st == MP_COUNT ? RI_HOST : State[g_mp.st];
            i.mode = d.mode; i.stage = race_stage(r); i.laps = d.laps; i.heats = d.heats;
            i.flags = (mp_counts(r) ? RI_COUNTS : 0) | (l->similar ? RI_SIMILAR : 0) | (l->staged || (choosing && mp_counts(r)) ? RI_STAGED : 0) |
                      (MR8(r + 0xdu) ? RI_SUV : 0) | (d.laps ? 0 : RI_P2P);
            i.slot = g_rcar.n && !g_rcar.loan ? g_rcar.slot[at] : 0xff; i.handle = g_rcar.loan ? MPRACE_LOANER : g_rcar.n ? g_rcar.handle[at] : 0;
            roam_vita_tell_lobby(&i);
        }
    }
    if (g_mp.st == MP_TRIP || (g_rtell.words == roam_vita_words() && g_rtell.of == id)) return;
    g_rtell.words = roam_vita_words(); g_rtell.of = id; g_rcar.next = 0;
    RaceNumbers n; int own = 0;
    uint32_t serial = l ? roam_vita_rules(l->id, &n, &own) : 0;
    if (serial == g_rtell.serial) return;
    g_rtell.serial = serial;
    mprules_set(serial && own ? &n : 0);
    if (serial) rlog("[roam] f=%ld race lobby %08x: the server's word, %s numbers (rules %08x)\n", rh_frame(), l->id, own ? "its" : "built-in", n.id);
}
/* hosting: our race car's record for loaner guests, again when it changes; none once we host nothing */
static void rcar_lend(int64_t host){
    if (host < g_rlend.next) return;
    g_rlend.next = host + 500000;
    int hosts = (g_mp.st == MP_HOST || g_mp.st == MP_COUNT || g_mp.st == MP_TRIP) && g_mp.l.host == g_s.conf.self_id;
    uint32_t id = hosts ? g_mp.l.id : 0, crc = 0;
    char type[24] = ""; const uint8_t *rec = 0; int n = 0;
    if (id && g_rcar.loan && g_rloan.n){ snprintf(type, sizeof type, "%s", g_rloan.type); rec = g_rloan.rec; n = g_rloan.n; }
    else if (id && g_rcar.n){
        int at = g_rcar.lobby == id && g_rcar.at < g_rcar.n ? g_rcar.at : 0;
        uint32_t s = G_FE_CARS + FC_SLOTS + g_rcar.slot[at] * FC_SLOT_SZ;
        uint32_t ty = rcar_used(s) ? gcall0(0, MR32(MR32(s) + 4u), s) : 256u, t = rd32(G_CARTYPES) + ty * 0x890u;
        if (ty < 256 && ok(t, 0x890) && ok(s + FS_LOOK, FS_LOOK_END - FS_LOOK)){ cstr(t, type, sizeof type); rec = GPTR(s + FS_LOOK); n = FS_LOOK_END - FS_LOOK; }
    }
    if (!n) id = 0;
    if (id) crc = rc_crc32(rec, (uint32_t)n) ^ rc_fnv1a(type);
    if (id == g_rlend.lobby && crc == g_rlend.crc) return;
    roam_vita_tell_loaner(id, id ? type : "", id ? rec : 0, id ? n : 0);
    if (id) rlog("[roam] f=%ld race lobby %08x: our %s lent to loaner guests\n", rh_frame(), id, type);
    g_rlend.lobby = id; g_rlend.crc = crc;
}
/* each frame: ratings, the owned cars, the choice */
static void rcar_frame(int64_t host){
    rcar_lend(host);
    rcar_loan_frame(host);
    if (host >= g_rrate.next){
        g_rrate.next = host + RCAR_LOOK_US;
        rcar_look(g_rrate.at);
        rcar_tell_car(g_rrate.at);
        g_rrate.at = (g_rrate.at + 1u) % RC_CARS;
    }
    rcar_tell(host);
    if (g_mp.st == MP_IDLE && !g_mp.choose.race){ g_rcar.lobby = 0; g_rcar.at = 0; g_rcar.loan = 0; }
    const MpLobby *l = rcar_for();
    int fresh = l && g_rcar.lobby != l->id;
    if (g_mp.st == MP_ASKED || g_mp.st == MP_COUNT || g_mp.st == MP_TRIP || (!fresh && host < g_rcar.next)) return;
    g_rcar.next = host + 2000000;
    if (fresh){ g_rcar.lobby = l->id; g_rcar.at = 0; g_rcar.fixed = 0; g_rcar.loan = 0; }
    if (l == &g_mp.l && g_mp.st == MP_IN && rcar_loans(l) != g_rcar.loan){
        if (g_rcar.loan){ g_rcar.loan = 0; g_rcar.fixed = 0; rlog("[roam] f=%ld race lobby %08x: one of our cars may race it now: no loaner\n", rh_frame(), l->id); }
        else rcar_loan_begin(l);
    }
    RaceVerdict v;
    if (l && (l == &g_mp.choose || g_mp.st == MP_HOST) && rcar_word(l, &v) && (v.result == RV_OTHER || v.result == RV_KIND)){
        mp_refused(host, l);
        if (l == &g_mp.choose) mp_choose_off(host); else mp_close(host, RC_LL_GONE, 0);
        return;
    }
    rcar_read();
    if (l && !g_rcar.fixed && g_rcar.n && !rcar_allowed(g_rcar.at, l)){ int at = rcar_pick(l); g_rcar.at = at < 0 ? 0 : at; }
}
#ifdef DEV_TOOLS
/* "perf parked": each owned car's rating; "perf drive K": slot K's is driven after the next trip; "perf sell K": not owned; "perf counts N": at stage N, no story step */
static void rcar_test(CPU *c, const char *what, int slot){
    if (!strcasecmp(what, "sell") && slot >= 0 && slot < RC_CARS){
        MR8(G_FE_CARS + FC_SLOTS + (uint32_t)slot * FC_SLOT_SZ + FS_OWNED) = 0;
        rlog("[roam] perf sell: slot %d\n", slot);
        return;
    }
    if (!strcasecmp(what, "counts")){
        rlog("[roam] perf counts: stage %u, story step %u\n", rd32(G_CAREER + C_STAGE), rd32(G_CAREER + C_GUIDED));
        if (slot){ MR32(G_CAREER + C_GUIDED) = 0; MR32(G_CAREER + C_STAGE) = (uint32_t)slot; }
        for (uint32_t i = 0; i < rd32(G_NRACES) && i < 1024; i++){
            char name[40]; uint32_t r = race_at(i);
            race_name(r, name, sizeof name);
            if (race_lan(r) && mp_counts(r)) rlog("[roam] perf counts: %s (%s, stage %d)\n", name, race_kind(r), race_stage(r));
        }
        return;
    }
    if (!strcasecmp(what, "drive")){
        uint32_t s = G_FE_CARS + FC_SLOTS + (uint32_t)slot * FC_SLOT_SZ;
        if (slot < 0 || slot >= RC_CARS || !rcar_used(s)){ rlog("[roam] perf drive: slot %d has no car\n", slot); return; }
        MR32(G_CAREER + C_CAR) = rd32(s + FS_HANDLE);
        rlog("[roam] f=%ld perf drive: slot %d after the next trip\n", rh_frame(), slot);
        return;
    }
    CarPerf p;
    int driven = mprace_car_perf(player_car(), &p);
    rlog("[roam] f=%ld perf parked: driven %s rated %.3f, class %d, handle %08x\n", rh_frame(), driven ? p.name : "-", (double)p.rating, p.cls, rd32(G_CAREER + C_CAR));
    for (uint32_t k = 0; k < RC_CARS; k++){
        uint32_t s = G_FE_CARS + FC_SLOTS + k * FC_SLOT_SZ;
        if (!rcar_used(s)) continue;
        uint64_t t = rh_ns();
        CarPerf own_; int r = rcar_rate(s, &own_);
        t = rh_ns() - t;
        uint32_t ride = g_rrate.ride, type = MR32(ride), a[3] = { 0, ride, 0 };
        float own = MRF32(ride + 0x18u);
        uint64_t whole = rh_ns();
        gcall0(c, FN_RIDE_NEW, ride);
        rh_call(c, MR32(MR32(s) + 0xcu), s, 0, 3, a);
        whole = rh_ns() - whole;
        char name[24] = ""; cstr(rd32(G_CARTYPES) + type * 0x890u, name, sizeof name);
        rlog("[roam]   slot %u %08x %s: rated %d (%.3f), class %d, %llu us; as the game builds it %.3f%s, %llu us\n", k, rd32(s + FS_HANDLE), name, r, (double)own,
             (int)(int8_t)MR8(ride + 0x14u), (unsigned long long)(t / 1000), (double)MRF32(ride + 0x18u), own == MRF32(ride + 0x18u) ? "" : " NOT THE SAME", (unsigned long long)(whole / 1000));
        rlog("[roam]     nitrous %.0f N m, upgrades %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f\n", (double)own_.nitrous, (double)own_.level[0], (double)own_.level[1], (double)own_.level[2],
             (double)own_.level[3], (double)own_.level[4], (double)own_.level[5], (double)own_.level[6], (double)own_.level[7], (double)own_.level[8], (double)own_.level[9]);
    }
    CarPerf q; mprace_car_perf(player_car(), &q);
    rlog("[roam]   the driven car after it: %s\n", !memcmp(&p, &q, sizeof p) ? "the same" : "CHANGED");
}
#endif
