/* The minimap's dot of the hidden event the GPS goes to: an icon of the player's type, as near_update's. Part of
 * roam_game.c, after mapevents.h; docs/online-menu-ui.md, "The minimap". */
#define MDOT_AWAY      512.f          /* where 0x4CAE1C puts an icon it does not show */
#define G_MM_USED      0x008364bcu    /* the visuals on icons (0x4EC730, 0x4ECC1B) */
typedef struct { uint32_t trig, race; float x, y; uint8_t type; } MapDot;
static struct {
    uint32_t hud, icons, icon, vis;            /* ours in the minimap, 0: no dot */
    uint32_t blk;                              /* the icon's stand-in for a car (NEAR_BLK), kept for good */
    uint32_t copy, hash, like;                 /* its object, made once a HUD; the HUD's own of its type */
    int      shown, full;                      /* as like: 0 unknown, 1 hidden, 2 shown; no room since this sweep */
    MapDot   at;                               /* the dot made */
    uint32_t key; float x, y; int64_t sweep; int n;   /* what the last search was for */
    MapDot   found;                            /* its answer; trig 0: not a hidden event */
    int64_t  full_sweep;
} g_mdot;
static uint32_t mdot_num(void){ return (g_mdot.blk - G_PLAYER1) >> 2; }
static int mdot_gps(void){ return MR8(G_GPS + 0x29u) && MR32(G_GPS); }
/* the hidden event the GPS goes to; searched anew with it or the spots */
static const MapDot *mdot_target(void){
    uint32_t key = MR32(G_GPS);
    float x = MRF32(G_GPS + 0x10u), y = MRF32(G_GPS + 0x14u);
    if (key != g_mdot.key || x != g_mdot.x || y != g_mdot.y || g_spot.next != g_mdot.sweep || g_spot.n != g_mdot.n){
        g_mdot.key = key; g_mdot.x = x; g_mdot.y = y; g_mdot.sweep = g_spot.next; g_mdot.n = g_spot.n;
        g_mdot.found.trig = 0;
        for (int i = 0; i < g_spot.n && !g_mdot.found.trig; i++){
            const MpSpot *s = &g_spot.s[i];
            if (s->kind != MPS_ONLY || !ok(s->race, RACE_SZ) || !ok(s->trig, 0x44) || MR32(s->race + 8u) != key) continue;
            if ((float)(int32_t)MR32(s->trig + 0x34u) != x || (float)(int32_t)MR32(s->trig + 0x38u) != y) continue;
            g_mdot.found.trig = s->trig; g_mdot.found.race = s->race; g_mdot.found.type = (uint8_t)race_icon(s->race);
            g_mdot.found.x = (s->box[0] + s->box[2]) / 2; g_mdot.found.y = (s->box[1] + s->box[3]) / 2;
        }
    }
    return g_mdot.found.trig ? &g_mdot.found : 0;
}
/* only while free roam itself runs, as he_may */
static int mdot_may(int in_roam){
    return in_roam && g_net_ok && g_gmem && world() && rd32(G_FLOW) == 6u && !rd32(G_RACETYPE) && !roam_plat_hide_events()
           && g_mp.st != MP_COUNT && g_mp.st != MP_TRIP;
}
/* our icon is in the list still: from its end, where it was added */
static int mdot_live(uint32_t icons){
    if (icons != g_mdot.icons || !ok(icons, 0x1c)) return 0;
    uint32_t m = 0;
    for (uint32_t n = rd32(icons + 4u); n && n != icons && m < MM_POOL && ok(n, 0x20); n = rd32(n + 4u), m++)
        if (n == g_mdot.icon)
            return rd32(n + 8u) == mdot_num() && rd32(n + 0x1cu) == g_mdot.vis && rd32(g_mdot.vis) == g_mdot.copy && rd32(g_mdot.vis + 4u) == MM_PLAYER;
    return 0;
}
static void mdot_away(CPU *c, uint32_t o){
    uint32_t a[3] = { o, 0, 0 };
    float y = MDOT_AWAY;
    memcpy(&a[2], &y, 4);
    rh_call(c, FN_FE_PLACE, 0, 0, 3, a);
}
/* off the minimap, back to the game's pools; the object stays, hidden */
static void mdot_drop(CPU *c, const char *why){
    uint32_t ic = g_mdot.icon, vp = rd32(G_MM_VISPOOL), ip = rd32(G_MM_ICONPOOL);
    MR32(MR32(ic + 4u)) = MR32(ic); MR32(MR32(ic) + 4u) = MR32(ic + 4u);
    uint32_t a[2] = { vp, g_mdot.vis }, b[2] = { ip, ic };
    rh_call(c, FN_POOL_FREE, 0, 0, 2, a);
    rh_call(c, FN_POOL_FREE, 0, 0, 2, b);
    MR32(G_MM_USED) -= 1;
    mdot_away(c, g_mdot.copy);
    gcall1(c, FN_FE_HIDE, 0, g_mdot.copy);
    g_mdot.icon = g_mdot.vis = 0;
    rlog("[roam] f=%ld minimap: the GPS's dot gone (%s); pools %u visuals, %u icons\n", rh_frame(), why, rd32(vp + 0x18u), rd32(ip + 0x18u));
}
/* the HUD's object of this type, its colour on a disc of ours */
static int mdot_object(CPU *c, uint32_t pkg, int type){
    char nm[32]; cstr(rd32(G_WM_PREFIX + 4u * (uint32_t)type), nm, 24);
    if (!nm[0] || strlen(nm) > 22) return 0;
    strcat(nm, "0");
    uint32_t like = wm_find(c, pkg, nm), pk = gcall1(c, FN_FE_PACKAGE, 0, pkg), d = ok(like, 0x34) ? rd32(like + 0x2cu) : 0;
    int32_t col[4];
    if (!ok(d, 0x54) || !ok(pk, 0x54) || !fe_colour_get(like, col)) return 0;
    if (g_mdot.copy && (!fe_list_of(pk + 0x4cu, g_mdot.copy, 0) || rd32(g_mdot.copy + 0x10u) != g_mdot.hash)) g_mdot.copy = 0;
    if (!g_mdot.copy){
        if (wm_room(pk) <= TAG_ALL) return 0;
        g_mdot.copy = fe_clone(c, pkg, like, "ROAM_GPS_EVENT");
        if (!g_mdot.copy) return 0;
        g_mdot.hash = MR32(g_mdot.copy + 0x10u);
    }
    uint32_t o = rd32(g_mdot.copy + 0x2cu), a[2] = { g_mdot.copy, MEV_DISC };
    if (!ok(o, 0x54)) return 0;
    rh_call(c, FN_FE_SETTEX, 0, 0, 2, a);
    fe_colour_set(c, g_mdot.copy, col[0], col[1], col[2], col[3]);
    MRF32(o + 0x38u) = MRF32(d + 0x38u) * MEV_SIZE; MRF32(o + 0x3cu) = MRF32(d + 0x3cu) * MEV_SIZE;
    mdot_away(c, g_mdot.copy);
    g_mdot.like = like; g_mdot.shown = 0;
    return 1;
}
/* the dot's icon, last in the list, held on the edge */
static int mdot_make(CPU *c, uint32_t icons, const MapDot *t){
    uint32_t m = 0, vp = rd32(G_MM_VISPOOL), ip = rd32(G_MM_ICONPOOL);
    for (uint32_t n = rd32(icons); n && n != icons && m < MM_POOL && ok(n, 0x20); n = rd32(n)) m++;
    if (m + NSLOT + 16u >= MM_POOL || !ok(vp, 0x20) || !ok(ip, 0x20)) return 0;
    if (!g_mdot.blk) g_mdot.blk = mev_new(c, NEAR_BLK);
    if (!g_mdot.blk || !mdot_object(c, rd32(icons + 0x18u), t->type)) return 0;
    uint32_t v = rh_call(c, FN_POOL_ALLOC, 0, 0, 1, &vp), ic = ok(v, 8) ? rh_call(c, FN_POOL_ALLOC, 0, 0, 1, &ip) : 0;
    if (!ok(ic, 0x20)){
        if (ok(v, 8)){ uint32_t a[2] = { vp, v }; rh_call(c, FN_POOL_FREE, 0, 0, 2, a); }
        return 0;
    }
    MR32(g_mdot.blk) = g_mdot.blk; MR32(g_mdot.blk + 4u) = g_mdot.blk; MRF32(g_mdot.blk + 0x50u) = t->x; MRF32(g_mdot.blk + 0x54u) = t->y;
    MR32(v) = g_mdot.copy; MR32(v + 4u) = MM_PLAYER;
    MR32(ic + 8u) = mdot_num(); MR32(ic + 0xcu) = 0; MR32(ic + 0x10u) = 0; MR32(ic + 0x14u) = 0; MR32(ic + 0x18u) = 0; MR32(ic + 0x1cu) = v;
    mev_append(icons, ic);
    MR32(G_MM_USED) += 1;
    g_mdot.icons = icons; g_mdot.icon = ic; g_mdot.vis = v; g_mdot.at = *t;
    rlog("[roam] f=%ld minimap: a dot for the GPS's event %08x at %.0f %.0f, type %d; pools %u visuals, %u icons\n", rh_frame(), g_mdot.key,
         (double)t->x, (double)t->y, t->type, rd32(vp + 0x18u), rd32(ip + 0x18u));
    return 1;
}
/* each frame, after the GPS's own */
static void mdot_frame(CPU *c, int in_roam){
    if (!g_mdot.icon && !mdot_gps()) return;
    uint32_t pl = rd32(G_PLAYER1), hud = pl && ok(pl, PL_HUD + 4u) ? rd32(pl + PL_HUD) : 0, icons = rd32(G_MM_ICONS);
    if (hud != g_mdot.hud){ g_mdot.hud = hud; g_mdot.icon = g_mdot.copy = 0; g_mdot.full = 0; }
    if (g_mdot.icon && !mdot_live(icons)) g_mdot.icon = 0;
    const MapDot *t = hud && ok(icons, 0x1c) && mdot_may(in_roam) && mdot_gps() ? mdot_target() : 0;
    if (g_mdot.icon && (!t || t->trig != g_mdot.at.trig || t->race != g_mdot.at.race))
        mdot_drop(c, t ? "another target" : !mdot_gps() ? "no GPS" : in_roam ? "no hidden event's" : "not in free roam");
    if (!t) return;
    if (!g_mdot.icon){
        if (g_mdot.full && g_mdot.full_sweep == g_spot.next) return;
        g_mdot.full = !mdot_make(c, icons, t); g_mdot.full_sweep = g_spot.next;
        if (g_mdot.full) return;
    }
    int shown = (MR32(g_mdot.like + 0x1cu) & 1u) ? 1 : 2;
    if (shown == g_mdot.shown) return;
    gcall1(c, shown == 2 ? FN_FE_SHOW : FN_FE_HIDE, 0, g_mdot.copy);
    g_mdot.shown = shown;
}
