/* A hidden event (MPS_ONLY) as an open one: Engage's card, the phone's prompt, the marker in the world. Part of
 * roam_game.c; docs/online-menu-ui.md, "A hidden event at its place". */
#define HE_NEAR_M       10.f
#define HE_FAR_M        12.f
#define HE_OPEN_M       15.f           /* an open event's marker this near is the place's */
#define HE_LABEL_M      20.f           /* a lobby's label, as mp_labels takes a spot's */
#define HE_NODES        32
#define FN_ENGAGES      0x005278f0u   /* thiscall Career -> al: Engage enters the spot of its +0x8700 */
#define FN_PHONE_KIND   0x004abf70u   /* thiscall race -> its kind in the HUD's phone */
#define FN_PHONE_SHOW   0x004c9170u   /* thiscall phone (kind, value) */
#define FN_PHONE_HIDE   0x004dab80u   /* thiscall phone (kind) */
#define HUD_PHONE       0x58u
#define C_SPOT_RACE     0x871cu       /* the race of the spot the car is at */
#define G_EVENT_FX      0x00890130u   /* the markers: 12 of 0x30 bytes, +0x20 the effect's emitters, +0x28 the placed ones */
#define G_EVENT_FX_ON   0x008022f8u
#define G_EVENT_FX_AT   0x00890020u   /* 12 x {trigger, distance}: what 0x605780 marks this frame */
#define EVENT_FX_SZ     0x30u
#define FN_FX_COPY      0x0048b830u   /* cdecl (emitter) -> a copy, 0xD0 bytes */
#define FN_FX_PLACE     0x006054b0u   /* thiscall marker (point) -> placed */
#define FN_FX_CLEAR     0x00602220u   /* thiscall marker: its placed emitters */
#define FN_FX_FREE      0x00494610u   /* cdecl (list): the copies */
static const uint8_t he_fx[7] = { 0, 1, 2, 3, 4, 5, 8 };   /* race_icon's types in the markers' order */
static struct {
    uint32_t hud, kind;                    /* what we show in the phone */
    uint32_t fx, trig, race, slots, world; /* fx: our marker, EVENT_FX_SZ and its point */
    int      up, shows;
} g_he;

/* the game's own Engage enters something here */
static int he_game(CPU *c){
    uint32_t pl = world() ? rd32(G_PLAYER1) : 0;
    return pl && rd32(pl + PL_MARKER) && (gcall0(c, FN_ENGAGES, G_CAREER) & 0xffu);
}
static void he_engage(CPU *c, int64_t host, const MpSpot *sp){
    if (he_game(c)) return;
    const char *no = mp_cannot();
    if (no){ mp_note(host, no); return; }
    if (!remote_open_here(c, sp->race, sp->trig)) return;
    char nm[40]; race_name(sp->race, nm, sizeof nm);
    rlog("[roam] f=%ld race card: the hidden event's, %s\n", rh_frame(), nm);
}
/* a lone host's start: the lobby closes, the career's own race of its open event runs */
static void he_solo(CPU *c, int64_t host){
    uint32_t r = g_mp.l.race, trig = r ? remote_trigger(r) : 0;
    if (g_mp.st != MP_HOST || g_mp.l.n > 1) return;
    if (!g_mp.may || !mp_solo(r) || !trig || !remote_clear()){ mp_note(host, "The race could not start"); return; }
    char nm[40]; race_name(r, nm, sizeof nm);
    rlog("[roam] f=%ld race lobby %08x: alone, %s runs solo\n", rh_frame(), g_mp.l.id, nm);
    mp_close(host, RC_LL_GONE, 0);
    remote_ask(c, r, trig, REMOTE_SOLO);
}
/* the phone's entry, beside what the game shows there */
static void he_prompt(CPU *c, int in_roam, const MpSpot *sp){
    uint32_t pl = world() ? rd32(G_PLAYER1) : 0, hud = pl ? rd32(pl + PL_HUD) : 0, phone = hud ? rd32(hud + HUD_PHONE) : 0;
    if (!phone || hud != g_he.hud){ g_he.hud = phone ? hud : 0; g_he.kind = 0; }
    if (!phone) return;
    int game = he_game(c);
    uint32_t want = in_roam && sp && sp->kind == MPS_ONLY && g_mp.st == MP_IDLE && !game && !mp_cannot() && !roam_vita_panel_up() ? gcall0(c, FN_PHONE_KIND, sp->race) : 0;
    if (want == g_he.kind) return;
    uint32_t theirs = game ? rd32(G_CAREER + C_SPOT_RACE) : 0;
    if (g_he.kind && !(ok(theirs, RACE_SZ) && gcall0(c, FN_PHONE_KIND, theirs) == g_he.kind)) gcall1(c, FN_PHONE_HIDE, phone, g_he.kind);
    uint32_t a[2] = { want, 0 };
    if (want) rh_call(c, FN_PHONE_SHOW, phone, 0, 2, a);
    g_he.kind = want;
}

/* the race panel up at an open event: the game's own prompt goes, and comes back when the panel does */
static void he_panel_prompt(CPU *c, int in_roam){
    static uint32_t hud, hid;
    uint32_t pl = world() ? rd32(G_PLAYER1) : 0, h = pl ? rd32(pl + PL_HUD) : 0, phone = h ? rd32(h + HUD_PHONE) : 0;
    if (!phone || h != hud){ hud = phone ? h : 0; hid = 0; }
    if (!phone) return;
    int game = in_roam && he_game(c);
    uint32_t theirs = game ? rd32(G_CAREER + C_SPOT_RACE) : 0;
    uint32_t kind = game && roam_vita_panel_up() && ok(theirs, RACE_SZ) ? gcall0(c, FN_PHONE_KIND, theirs) : 0;
    if (kind == hid) return;
    if (hid && game){ uint32_t a[2] = { hid, 0 }; rh_call(c, FN_PHONE_SHOW, phone, 0, 2, a); }
    if (kind) gcall1(c, FN_PHONE_HIDE, phone, kind);
    rlog("[roam] f=%ld race panel: the game's prompt %s\n", rh_frame(), kind ? "hidden" : game ? "back" : "left to the game");
    hid = kind;
}

static float he_d2(float x, float y, float px, float py){ return (x - px) * (x - px) + (y - py) * (y - py); }
/* the place is its own: no open event's marker, no lobby's label */
static int he_clear(float x, float y){
    for (int i = 0; i < g_pass.nev; i++){
        const float *b = g_pass.ev[i].box;
        if (he_d2(x, y, (b[0] + b[2]) / 2, (b[1] + b[3]) / 2) < HE_OPEN_M * HE_OPEN_M) return 0;
    }
    for (uint32_t k = 0; k < 9; k++){
        uint32_t t = rd32(G_EVENT_FX_AT + 8u * k);
        if (ok(t, 0x44) && he_d2(x, y, MRF32(t + 4u), MRF32(t + 8u)) < HE_OPEN_M * HE_OPEN_M) return 0;
    }
    for (int i = -1; i < g_mp.nseen; i++){
        const MpLobby *l = i < 0 ? &g_mp.l : &g_mp.seen[i];
        if (!l->race || (i < 0 ? g_mp.st == MP_IDLE : !mp_shown(l))) continue;
        if (he_d2(x, y, l->x, l->y) < HE_LABEL_M * HE_LABEL_M) return 0;
    }
    return 1;
}
/* the spot whose marker shows at (px, py); the one up stays until HE_FAR_M */
static const MpSpot *he_spot(float px, float py){
    const MpSpot *best = 0; float bd = 0;
    for (int i = 0; i < g_spot.n; i++){
        const MpSpot *s = &g_spot.s[i];
        if (s->kind != MPS_ONLY || !ok(s->race, RACE_SZ) || !ok(s->trig, 0x44)) continue;
        float x = MRF32(s->trig + 4u), y = MRF32(s->trig + 8u), d = he_d2(x, y, px, py);
        int up = g_he.up && s->trig == g_he.trig && s->race == g_he.race;
        float lim = up ? HE_FAR_M : HE_NEAR_M;
        if (d > lim * lim || (best && !up && d >= bd) || !he_clear(x, y)) continue;
        best = s; bd = d;
        if (up) break;
    }
    return best;
}
static void he_hide(CPU *c){
    if (!g_he.up) return;
    g_he.up = 0;
    if (!world() || world() != g_he.world || rd32(G_EVENT_FX) != g_he.slots){
        rlog("[roam] f=%ld hidden event: its marker went with the world\n", rh_frame());
        return;
    }
    gcall0(c, FN_FX_CLEAR, g_he.fx);
    uint32_t list = g_he.fx + 0x20u;
    rh_call(c, FN_FX_FREE, 0, 0, 1, &list);
}
/* a marker of ours beside the game's twelve, with copies of its type's emitters */
static int he_show(CPU *c, const MpSpot *s){
    uint32_t slots = rd32(G_EVENT_FX);
    if (!ok(slots, 12u * EVENT_FX_SZ)) return 0;
    if (!g_he.fx){ uint32_t sz = EVENT_FX_SZ + 0x10u; g_he.fx = rh_call(c, FN_MALLOC, 0, 0, 1, &sz); }
    uint32_t fx = g_he.fx, head = slots + EVENT_FX_SZ * he_fx[race_icon(s->race)] + 0x20u, list = fx + 0x20u;
    if (!ok(fx, EVENT_FX_SZ + 0x10u)) return 0;
    for (uint32_t k = 0; k < EVENT_FX_SZ + 0x10u; k += 4) MR32(fx + k) = 0;
    MR32(list) = MR32(list + 4u) = list;
    MR32(fx + 0x28u) = MR32(fx + 0x2cu) = fx + 0x28u;
    int n = 0;
    for (uint32_t e = rd32(head); e != head && ok(e, 0xd0) && n < HE_NODES; e = MR32(e), n++){
        uint32_t made = rh_call(c, FN_FX_COPY, 0, 0, 1, &e), last = MR32(list + 4u);
        if (!ok(made, 0xd0)) break;
        MR32(made) = list; MR32(made + 4u) = last; MR32(last) = made; MR32(list + 4u) = made;
    }
    for (uint32_t k = 0; k < 3; k++) MR32(fx + EVENT_FX_SZ + 4u * k) = MR32(s->trig + (k < 2 ? 4u + 4u * k : 0x14u));
    g_he.up = 1; g_he.trig = s->trig; g_he.race = s->race; g_he.slots = slots; g_he.world = world();
    if (g_he.shows++ < 20){
        char nm[40]; race_name(s->race, nm, sizeof nm);
        rlog("[roam] f=%ld hidden event: the marker of %s, %d emitters\n", rh_frame(), nm, n);
    }
    return 1;
}
/* only while free roam itself runs: every way out of the world leaves that state frames before the world goes */
static int he_may(int in_roam){
    uint32_t pl = rd32(G_PLAYER1);
    return in_roam && g_net_ok && world() && ok(pl, 0x9b0) && rd32(G_FLOW) == 6u && !rd32(G_RACETYPE) && rd32(G_EVENT_FX_ON) && !roam_plat_hide_events() &&
           g_mp.st != MP_COUNT && g_mp.st != MP_TRIP &&
           (g_remote.st != REMOTE_NONE || (remote_state() == RCSTATE_RACE && !MR8(G_CAREER + C_ENGAGING)));
}
static void he_marker(CPU *c, int in_roam){
    uint32_t me = player_car();
    const MpSpot *s = me && he_may(in_roam) ? he_spot(MRF32(me + 0x60u), MRF32(me + 0x64u)) : 0;
    if (g_he.up && (!s || s->trig != g_he.trig || s->race != g_he.race || world() != g_he.world || rd32(G_EVENT_FX) != g_he.slots)) he_hide(c);
    if (!s || (!g_he.up && !he_show(c, s))) return;
    uint32_t pt = g_he.fx + EVENT_FX_SZ;
    gcall1(c, FN_FX_PLACE, g_he.fx, pt);
}
/* each frame, after the lobby's */
static void he_frame(CPU *c, int in_roam){
    he_prompt(c, in_roam, in_roam ? mp_spot_here() : 0);
    he_panel_prompt(c, in_roam);
    he_marker(c, in_roam);
}
