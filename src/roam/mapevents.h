/* World map of online free roam: the events the career does not show, as dots after the game's own places. Part of
 * roam_game.c; docs/online-menu-ui.md, "The world map". */
#ifndef ROAM_MAP_DOTS
#define ROAM_MAP_DOTS  1              /* (port: the hidden races' dots beside th0mk's markers; 0 none, the minimap's GPS dot stays) */
#endif
#define MEV_MAX        MP_SPOTS
#define MEV_STEP       8              /* made a frame */
#define MEV_SAME_M     15.f
#define MEV_DISC       0x2cfd5273u    /* MINIMAP_ICON_SAFE_HOUSE: the events' ring, filled */
#define MEV_SIZE       0.6f           /* of the game's icons */
#define MEV_DRAWN      10.f           /* 0x4B09E0 makes every icon 15 or 11 */
#define MEV_DEPTH      9.f            /* the icons' is 8, the map's 10 */
#define MEV_ID         0x7e5d0000u    /* our objects' own ids */
#define MEV_HIT        7.5f
#define MEV_MARK       0x544f4401u    /* a marker's +0x28: 1 an event, and its three spare bytes */
#define MEV_SERVER     64             /* the server's players marked past ours, as on our server (RC_MAP_MAX is the hub's 1024 and left no room) */
#define MEV_KEEP       (MEV_SERVER + NSLOT + 2 * WM_LOBBIES + 2 * MEET_MAX + WMC_MAX)   /* objects left to others */
#define FN_WM_ROW      0x004b0d50u    /* thiscall row (package name, place, number) */
#define FN_WM_ROWSHOW  0x00496a40u    /* thiscall row (place) */
#define FN_WM_HIDES    0x004964d0u    /* cdecl (kind) -> its row is crossed */
#define FN_WM_SEEN     0x00496760u    /* thiscall marker (the map's image) -> it is in view */
#define FN_WM_PICK     0x004967f0u    /* thiscall WorldMap (item) */
#define G_MOUSE_X      0x008763d4u
#define G_MOUSE_Y      0x008763d8u
static struct {
    uint32_t map;
    int      n, made, dropped, done;
    int64_t  most_us;                          /* the longest frame's work */
    uint32_t trig[MEV_MAX], race[MEV_MAX], obj[MEV_MAX], m[MEV_MAX], item[MEV_MAX], btn[MEV_MAX];
    float    x[MEV_MAX], y[MEV_MAX];
    uint8_t  type[MEV_MAX];
    int8_t   cover[MEV_MAX];                   /* the lobby whose icon stands for it, -1 */
    int      ordered, kind;                    /* the list's order is for this selection and legend row */
    uint32_t sel, first;
} g_mev;
static int wm_dot(uint32_t m){ return MR32(m + 0x28u) == MEV_MARK; }
/* the spots that get a dot, in the triggers' order */
static void mev_collect(int most, float px, float py){
    g_mev.n = 0;
    for (int i = 0; i < g_spot.n; i++){
        const MpSpot *s = &g_spot.s[i];
        if (s->kind != MPS_ONLY || !ok(s->race, RACE_SZ)) continue;
        float x = (s->box[0] + s->box[2]) / 2, y = (s->box[1] + s->box[3]) / 2;
        int type = race_icon(s->race), same = 0, j = g_mev.n;
        for (int k = 0; k < g_mev.n && !same; k++){
            float dx = g_mev.x[k] - x, dy = g_mev.y[k] - y;
            same = g_mev.type[k] == type && dx * dx + dy * dy < MEV_SAME_M * MEV_SAME_M;
        }
        if (same) continue;
        g_mev.n++;
        for (; j > 0 && g_mev.trig[j - 1] > s->trig; j--){
            g_mev.trig[j] = g_mev.trig[j - 1]; g_mev.race[j] = g_mev.race[j - 1]; g_mev.type[j] = g_mev.type[j - 1];
            g_mev.x[j] = g_mev.x[j - 1]; g_mev.y[j] = g_mev.y[j - 1];
        }
        g_mev.trig[j] = s->trig; g_mev.race[j] = s->race; g_mev.type[j] = (uint8_t)type; g_mev.x[j] = x; g_mev.y[j] = y;
    }
    for (; g_mev.n > (most > 0 ? most : 0); g_mev.n--, g_mev.dropped++){
        int far_ = 0; float fd = -1.f;
        for (int k = 0; k < g_mev.n; k++){
            float dx = g_mev.x[k] - px, dy = g_mev.y[k] - py, d = dx * dx + dy * dy;
            if (d > fd){ fd = d; far_ = k; }
        }
        for (int k = far_; k + 1 < g_mev.n; k++){
            g_mev.trig[k] = g_mev.trig[k + 1]; g_mev.race[k] = g_mev.race[k + 1]; g_mev.type[k] = g_mev.type[k + 1];
            g_mev.x[k] = g_mev.x[k + 1]; g_mev.y[k] = g_mev.y[k + 1];
        }
    }
}
static uint32_t mev_new(CPU *c, uint32_t size){
    uint32_t p = rh_call(c, FN_MALLOC, 0, 0, 1, &size);
    if (!ok(p, size)) return 0;
    for (uint32_t i = 0; i < size; i += 4) MR32(p + i) = 0;
    return p;
}
/* entry e last in the list of head */
static void mev_append(uint32_t head, uint32_t e){
    uint32_t tail = rd32(head + 4u);
    MR32(tail) = e; MR32(head + 4u) = e; MR32(e + 4u) = tail; MR32(e) = head;
}
/* the game's legend row, when its places made none */
static void mev_row(CPU *c, uint32_t scr, uint32_t pkg, int k){
    uint32_t head = scr + WMF_SCR_ROWS, n = 1, l = rd32(scr + WMF_SCR_BUTTONS);
    for (uint32_t r = rd32(head); r && r != head && n < 64 && ok(r, WMF_ROW_SZ); r = rd32(r), n++)
        if (MR32(r + 0x20u) == g_mev.type[k]) return;
    if (n > WMF_ROWS || !ok(l, 0xc)) return;
    uint32_t row = mev_new(c, WMF_ROW_SZ), b = row ? mev_new(c, 0x14u) : 0, place = g_gmem + TAG_SCR + 0x48u;
    if (!b) return;
    char nm[24]; snprintf(nm, sizeof nm, "ICON_BACKING_%u", (unsigned)n);
    MR32(b + 8u) = 1; MR32(b + 0xcu) = wm_find(c, pkg, nm); MR32(b + 0x10u) = row;
    for (uint32_t i = 0; i < 0x18u; i += 4) MR32(place + i) = 0;
    MR32(place) = g_mev.trig[k]; MR32(place + 4u) = g_mev.race[k];
    uint32_t a[3] = { pkg, place, n };
    rh_call(c, FN_WM_ROW, row, 0, 3, a);
    uint32_t first = rd32(head);
    MR32(row) = first; MR32(row + 4u) = head; MR32(head) = row; MR32(first + 4u) = row;
    mev_append(l + 4u, b);
    for (uint32_t i = 0; i < 0x18u; i += 4) MR32(place + i) = 0;
    MR32(place) = g_mev.trig[k]; MR32(place + 4u) = g_mev.race[k];
    rh_call(c, FN_WM_ROWSHOW, row, 0, 1, &place);
    if (MR32(row + 0x10u)) gcall1(c, FN_FE_HIDE, 0, MR32(row + 0x10u));
}
/* as the map opens, before our own legend rows */
static void mev_open(CPU *c, uint32_t scr, uint32_t map, uint32_t pkg, uint32_t pk){
    memset(&g_mev, 0, sizeof g_mev); g_mev.map = map;
    if (!g_gmem || !ROAM_MAP_DOTS || roam_plat_hide_events()) return;
    uint32_t me = player_car();
    mev_collect(wm_room(pk) - MEV_KEEP, ok(me, 0x70) ? MRF32(me + 0x60u) : 0.f, ok(me, 0x70) ? MRF32(me + 0x64u) : 0.f);
    for (int k = 0; k < g_mev.n; k++) mev_row(c, scr, pkg, k);
}
/* the next dot's object, marker, item and button; 0: none */
static int mev_make(CPU *c, uint32_t scr, uint32_t map, uint32_t pkg){
    int k = g_mev.made;
    char nm[32]; cstr(rd32(G_WM_PREFIX + 4u * g_mev.type[k]), nm, 24);
    if (!nm[0] || strlen(nm) > 22) return 0;
    strcat(nm, "0");
    uint32_t like = wm_find(c, pkg, nm), l = rd32(scr + WMF_SCR_BUTTONS);
    if (!like || !ok(l, 0xc)) return 0;
    snprintf(nm, sizeof nm, "ROAM_EVENT_%d", k);
    uint32_t o = fe_clone(c, pkg, like, nm), d = o ? rd32(o + 0x2cu) : 0;
    if (!ok(d, 0x54)) return 0;
    uint32_t a[2] = { o, MEV_DISC };
    rh_call(c, FN_FE_SETTEX, 0, 0, 2, a);
    MRF32(d + 0x24u) = MEV_DEPTH; MR32(o + 0xcu) = MEV_ID + (uint32_t)k;
    uint32_t m = mev_new(c, WM_ICON_SZ), it = m ? mev_new(c, WM_ITEM_SZ) : 0, b = it ? mev_new(c, 0x14u) : 0;
    if (!b){ gcall1(c, FN_FE_HIDE, 0, o); return 0; }
    MR32(m + 8u) = g_mev.type[k]; MR32(m + 0xcu) = o; MRF32(m + 0x10u) = g_mev.x[k]; MRF32(m + 0x14u) = g_mev.y[k];
    MR32(m + 0x28u) = MEV_MARK;
    MR32(it + 8u) = m; MR32(it + 0xcu) = g_mev.trig[k]; MR32(it + 0x10u) = g_mev.race[k];
    MR32(b + 0x10u) = it;
    mev_append(map + 4u, m); mev_append(map + WM_ITEMS, it); mev_append(l + 4u, b);
    g_mev.obj[k] = o; g_mev.m[k] = m; g_mev.item[k] = it; g_mev.btn[k] = b; g_mev.cover[k] = -1;
    g_mev.made++;
    return 1;
}
/* a lobby's icon stands for the dot under it */
static void mev_cover(uint32_t map){
    for (int k = 0; k < g_mev.made; k++){
        int by = -1;
        for (int i = 0; g_wml.map == map && i < g_wml.n && by < 0; i++){
            uint32_t m = g_wml.m[i];
            float dx = g_wml.x[i] - g_mev.x[k], dy = g_wml.y[i] - g_mev.y[k];
            if (dx * dx + dy * dy < MEV_SAME_M * MEV_SAME_M && ok(m, WM_ICON_SZ) && MRF32(m + 0x10u) < WMF_AWAY / 2) by = i;
        }
        if (by == g_mev.cover[k]) continue;
        g_mev.cover[k] = (int8_t)by;
        MR32(g_mev.item[k] + 8u) = by >= 0 ? g_wml.m[by] : g_mev.m[k];
        MRF32(g_mev.m[k] + 0x10u) = by >= 0 ? WMF_AWAY : g_mev.x[k];
        MRF32(g_mev.m[k] + 0x14u) = by >= 0 ? WMF_AWAY : g_mev.y[k];
    }
}
/* the pointer's squared distance to an object, -1: off it */
static float mev_over(uint32_t o, float mx, float my, float half){
    uint32_t d = ok(o, 0x34) && !(MR32(o + 0x1cu) & 1u) ? rd32(o + 0x2cu) : 0;
    if (!ok(d, 0x40)) return -1.f;
    float dx = MRF32(d + 0x1cu) - mx, dy = MRF32(d + 0x20u) - my;
    return __builtin_fabsf(dx) > half || __builtin_fabsf(dy) > half ? -1.f : dx * dx + dy * dy;
}
/* one button at most takes the pointer, the game's first */
static void mev_pointer(uint32_t scr){
    float mx = (float)(int32_t)MR32(G_MOUSE_X) - 320.f, my = (float)(int32_t)MR32(G_MOUSE_Y) - 240.f, bd = 1e9f;
    uint32_t l = rd32(scr + WMF_SCR_BUTTONS);
    int best = -1, n = 0, taken = !ok(l, 0xc) || !g_mev.made;
    for (uint32_t b = taken ? 0 : rd32(l + 4u); b && b != g_mev.btn[0] && b != l + 4u && n < 256 && ok(b, 0x14) && !taken; b = rd32(b), n++)
        taken = MR32(b + 8u) == 0 && mev_over(MR32(b + 0xcu), mx, my, MEV_HIT) >= 0.f;
    for (int k = 0; k < g_mev.made && !taken; k++){
        uint32_t m = MR32(g_mev.item[k] + 8u);
        float d = ok(m, WM_ICON_SZ) ? mev_over(MR32(m + 0xcu), mx, my, MEV_HIT) : -1.f;
        if (d >= 0.f && d < bd){ bd = d; best = k; }
    }
    for (int k = 0; k < g_mev.made; k++)
        MR32(g_mev.btn[k] + 0xcu) = k == best ? MR32(MR32(g_mev.item[k] + 8u) + 0xcu) : 0;
}
/* the GPS goes to a dot: picked, as the game's are */
static void mev_target(CPU *c, uint32_t map){
    uint32_t key = MR32(G_GPS);
    if (!MR8(G_GPS + 0x29u) || !key || rd32(map + WM_SEL)) return;
    for (int k = 0; k < g_mev.made; k++){
        if (MR32(g_mev.race[k] + 8u) != key) continue;
        uint32_t kind = MR32(MR32(g_mev.item[k] + 8u) + 8u);
        if (rh_call(c, FN_WM_HIDES, 0, 0, 1, &kind) & 0xffu) return;
        gcall0(c, FN_WM_PLACE, map);
        rh_call(c, FN_WM_PICK, map, 0, 1, &g_mev.item[k]);
        return;
    }
}
/* Right walks the game's list backwards from its first place: the dots go right after that place, the first of them
 * last; while nothing is picked, at the end. */
static void mev_order(CPU *c, uint32_t scr, uint32_t map){
    uint32_t sel = rd32(map + WM_SEL), row = rd32(scr + WMS_PICKED), head = map + WM_ITEMS, view = rd32(map + WM_VIEW), first = 0;
    int kind = ok(row, WMF_ROW_SZ) ? (int)MR32(row + 0x20u) : -1, n = 0;
    if (!g_mev.made || (g_mev.ordered && sel == g_mev.sel && kind == g_mev.kind)) return;
    g_mev.sel = sel; g_mev.kind = kind;
    for (uint32_t it = sel ? rd32(head) : head; it && it != head && n < 512 && ok(it, WM_ITEM_SZ) && !first; it = rd32(it), n++){
        uint32_t m = MR32(it + 8u);
        int ours = 0;
        for (int k = 0; k < g_mev.made && !ours; k++) ours = g_mev.item[k] == it;
        if (!ours && ok(m, WM_ICON_SZ) && (kind < 0 || (int)MR32(m + 8u) == kind) && (rh_call(c, FN_WM_SEEN, m, 0, 1, &view) & 0xffu)) first = it;
    }
    if (g_mev.ordered && first == g_mev.first) return;
    g_mev.ordered = 1; g_mev.first = first;
    for (int k = 0; k < g_mev.made; k++){
        uint32_t it = g_mev.item[k], a = first ? first : rd32(head + 4u);
        if (a == it) continue;
        MR32(MR32(it + 4u)) = MR32(it); MR32(MR32(it) + 4u) = MR32(it + 4u);
        MR32(it) = MR32(a); MR32(it + 4u) = a; MR32(MR32(a) + 4u) = it; MR32(a) = it;
    }
}
/* each frame of the open map, after the lobbies' icons */
static void mev_frame(CPU *c, uint32_t scr, uint32_t map, uint32_t pkg, uint32_t pk){
    if (g_mev.map != map || !g_mev.n) return;
    if (!g_mev.done){
        int64_t t0 = roam_plat_now_us();
        int room = wm_room(pk) - MEV_KEEP;
        g_fcl.on = 1; g_fcl.l = 0;
        for (int i = 0; i < MEV_STEP && !g_mev.done; i++)
            g_mev.done = g_mev.made >= g_mev.n || i >= room || !mev_make(c, scr, map, pkg);
        g_fcl.on = 0;
        g_mev.done |= g_mev.made >= g_mev.n;
        mev_cover(map);
        if (g_mev.done) mev_target(c, map);
        int64_t us = roam_plat_now_us() - t0;
        if (us > g_mev.most_us) g_mev.most_us = us;
        if (g_mev.done) rlog("[roam] f=%ld world map: %d of %d events not shown in the career marked (%d too far for the room), room for %d objects more, %lld us a frame at most\n",
                             rh_frame(), g_mev.made, g_mev.n, g_mev.dropped, wm_room(pk), (long long)g_mev.most_us);
    } else {
        mev_cover(map);
        mev_order(c, scr, map);
    }
    mev_pointer(scr);
}
/* the GPS stops at the event it goes to */
static void mev_gps(CPU *c){
    uint32_t key = MR32(G_GPS);
    if (!MR8(G_GPS + 0x29u) || !key) return;
    const MpSpot *s = mp_spot_here();
    if (!s || s->kind != MPS_ONLY || MR32(s->race + 8u) != key) return;
    gcall0(c, FN_ROUTE_CLEAR, G_ROUTE);
    MR8(G_GPS + 0x29u) = 0; MR32(G_GPS + 0x10u) = 0; MR32(G_GPS + 0x14u) = 0; MR8(G_GPS + 0x28u) = 0; MR32(G_GPS) = 0;
    rlog("[roam] f=%ld GPS: at the event %08x, stopped\n", rh_frame(), key);
}
/* a package's list before it is drawn: the dots smaller */
void roam_map_events_drawn(uint32_t list){
    if (!g_mev.made || !g_wm.done || g_wm.map != g_mev.map) return;
    uint32_t n = rd32(list);
    for (uint32_t i = 0; i < n && i < FE_LIST_MAX; i++){
        uint32_t o = rd32(list + 4u + 8u * i);
        if (!ok(o, 0x5c) || (MR32(o + 0xcu) & 0xffff0000u) != MEV_ID) continue;
        uint32_t d = rd32(o + 0x2cu);
        if (!ok(d, 0x54) || MRF32(d + 0x38u) < MEV_DRAWN) continue;
        MRF32(d + 0x38u) *= MEV_SIZE; MRF32(d + 0x3cu) *= MEV_SIZE;
    }
}
