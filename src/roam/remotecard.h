/* The game's race card opened away from its marker, for the online menu, at a hidden event, and for a lone host's solo start (docs/online-menu-ui.md): part of roam_game.c. */
#define FN_ENGAGING      0x005004b0u   /* thiscall Career (byte): the engage flag, +0x7138 */
#define FN_ENGAGE_POST   0x005f41e0u   /* thiscall [0x8900D8] (message, argument) */
#define RCSTATE_RACE     4u
#define C_ENGAGING       0x7138u
#define C_ENGAGED        0x8704u       /* trigger, race, shop, showcase, message */
#define G_MSGCARD        0x0085b948u   /* a message waiting: 0x498D00 shows its card first */
#define G_OUTRUN_OFFER   0x0085ef6cu   /* byte, 0x5012C0 */
#define G_VOICE_HINTS    0x008635e0u   /* bytes: the first-race hints 0x5251A0 played */
#define CARD_DECLINE     0x63857de0u
#define MSG_CARD_SHOWN   0x35f8620bu   /* to its handler, once: the focus, the voice hint */
#define MSG_CARD_FRAME   0xc98356bau   /* each frame */
#define CARD_REWARD      0xb54b81a7u
#define CARD_SUBJECT     0x2c167533u
#define TX_SUBJECT       0x17ea64f8u   /* "Subject: %s" */
#define G_FMT_MONEY      0x0078f744u   /* "%$d" */
#define FN_FE_PRINT      0x00537b80u   /* cdecl (package, object, format, value) */
#define FN_TEXT          0x004ffa80u   /* cdecl (hash) -> the game's text */
#define MSG_CARD_BACK    0x911ab364u
#define REMOTE_ASK_US    1000000
#define REMOTE_CLOSED_US 200000
#define REMOTE_SOLO_US   300000        /* shown this long, as a player accepts it */
enum { REMOTE_NONE, REMOTE_ASKED, REMOTE_UP };
enum { REMOTE_AFAR, REMOTE_HERE, REMOTE_SOLO };
static const char *const remote_what[] = { "from afar", "a hidden event's", "a lone host's" };
static struct {
    int      st, answer;           /* answer: -1 none, 0 No, 1 Yes, 2 the card did not open */
    int      kind;                 /* REMOTE_*: only afar's answer is the menu's */
    uint32_t race, trig, was[5];
    uint8_t  hints[3];
    int64_t  since, running, shown;
} g_remote = { 0, -1, 0, 0, 0, { 0 }, { 0 }, 0, 0, 0 };
static uint32_t remote_trigger(uint32_t r){
    uint32_t e = rd32(G_TRIGGERS + 0x440u + 4u * TRIG_EVENT), end = rd32(G_TRIGGERS + 0x444u + 4u * TRIG_EVENT), mk = MR32(r + 0x28u);
    for (int n = 0; e < end && n < 1024 && ok(e, 0x44); n++){
        if (MR32(e + 0x30u) == mk) return e;
        int sz = (int16_t)MR16(e + 0x42u);
        if (sz <= 0) break;
        e += (uint32_t)sz;
    }
    return 0;
}
static uint32_t remote_state(void){
    uint32_t mgr = rd32(G_ENGAGE_MGR);
    return ok(mgr, 0x10) ? MR32(mgr) : 0xffffffffu;
}
static void remote_hints(void){ for (uint32_t k = 0; k < 3; k++) MR8(G_VOICE_HINTS + k) = g_remote.hints[k]; }
/* the engaged spot as it was, unless the game set another */
static void remote_restore(void){
    if (MR32(G_CAREER + C_ENGAGED) == g_remote.trig && MR32(G_CAREER + C_ENGAGED + 4u) == g_remote.race)
        for (uint32_t k = 0; k < 5; k++) MR32(G_CAREER + C_ENGAGED + 4u * k) = g_remote.was[k];
    remote_hints();
}
int roam_remote_up(void){ return g_remote.st != REMOTE_NONE; }
static int remote_clear(void){
    uint32_t pl = rd32(G_PLAYER1);
    return g_remote.st == REMOTE_NONE && roaming() && !rd32(G_RACETYPE) && !rd32(G_DLG_ID) && remote_state() == RCSTATE_RACE &&
           ok(pl, 0x9b0) && !MR8(G_CAREER + C_ENGAGING) && !MR32(G_MSGCARD) && !MR8(G_OUTRUN_OFFER) && !rd32(G_CAREER + C_GUIDED);
}
static int remote_free(void){ return g_mp.st == MP_IDLE && remote_clear(); }
static void remote_ask(CPU *c, uint32_t race, uint32_t trig, int kind){
    g_remote.st = REMOTE_ASKED; g_remote.answer = -1; g_remote.kind = kind; g_remote.race = race; g_remote.trig = trig;
    g_remote.since = roam_plat_now_us(); g_remote.running = g_remote.shown = 0;
    for (uint32_t k = 0; k < 3; k++){
        g_remote.hints[k] = MR8(G_VOICE_HINTS + k);
        if (kind) MR8(G_VOICE_HINTS + k) = 1;                  /* played: the card says none */
    }
    for (uint32_t k = 0; k < 5; k++){
        g_remote.was[k] = MR32(G_CAREER + C_ENGAGED + 4u * k);
        MR32(G_CAREER + C_ENGAGED + 4u * k) = k == 0 ? trig : k == 1 ? race : 0;
    }
    gcall1(c, FN_ENGAGING, G_CAREER, 1);
    uint32_t a[2] = { 0x11u, MR32(rd32(G_PLAYER1) + 8u) };
    rh_call(c, FN_ENGAGE_POST, rd32(G_ENGAGE_MGR), 0, 2, a);
}
/* 0 asked, 1 not now, 2 no such race */
int roam_remote_open(CPU *c, uint32_t hash){
    if (!remote_free()) return 1;
    uint32_t race = hash ? race_by_hash(hash) : 0;
    for (uint32_t i = 0; i < 64 && !hash && !race; i++){       /* (a scripted menu's: any open race) */
        uint32_t r = rd32(G_CAREER + C_OPENRACES + 4u * i);
        if (ok(r, RACE_SZ) && race_lan(r) && remote_trigger(r)) race = r;
    }
    uint32_t trig = race && race_lan(race) ? remote_trigger(race) : 0;
    if (!trig) return 2;
    remote_ask(c, race, trig, REMOTE_AFAR);
    return 0;
}
/* a hidden event's card, at its trigger: 1 asked */
static int remote_open_here(CPU *c, uint32_t race, uint32_t trig){
    if (!remote_free() || !ok(race, RACE_SZ) || !race_lan(race) || !ok(trig, 0x44)) return 0;
    remote_ask(c, race, trig, REMOTE_HERE);
    return 1;
}
/* the coordinator's watch: no card after a second, or the world running again */
void roam_remote_frame(CPU *c){
    if (g_remote.st == REMOTE_NONE) return;
    int64_t host = roam_plat_now_us();
    uint32_t st = remote_state();
    if (rd32(G_FLOW) != 6u || st == 0xffffffffu){
        if (g_remote.kind) remote_hints();
        g_remote.st = REMOTE_NONE; g_remote.answer = g_remote.kind ? -1 : 2;
        return;
    }
    if (g_remote.st == REMOTE_ASKED){
        if (st != RCSTATE_RACE) g_remote.st = REMOTE_UP;
        else if (host - g_remote.since > REMOTE_ASK_US){
            gcall1(c, FN_ENGAGING, G_CAREER, 0);
            remote_restore();
            g_remote.st = REMOTE_NONE; g_remote.answer = 2;
            rlog("[roam] f=%ld race card: %s, never opened\n", rh_frame(), remote_what[g_remote.kind]);
        }
        return;
    }
    if (st != RCSTATE_RACE || rd32(G_DLG_ID)){ g_remote.running = 0; return; }
    if (!g_remote.running) g_remote.running = host;
    if (host - g_remote.running < REMOTE_CLOSED_US) return;
    remote_restore();
    g_remote.st = REMOTE_NONE;
    if (g_remote.answer < 0) g_remote.answer = 0;
    rlog("[roam] f=%ld race card: %s, closed, %s\n", rh_frame(), remote_what[g_remote.kind], g_remote.answer ? "Yes" : "No");
    if (g_remote.kind) g_remote.answer = -1;
}
/* -1 none, 0 No, 1 Yes, 2 never opened; once */
int roam_remote_answer(void){
    if (g_remote.st != REMOTE_NONE) return -1;
    int a = g_remote.answer;
    g_remote.answer = -1;
    return a;
}
/* a win's pay and the race's own name, in place of the career's */
static void remote_texts(CPU *c, uint32_t pkg){
    uint32_t r = g_remote.race, pay = (uint32_t)mprace_prize_of(1);
    if (mp_counts(r) && MR32(r + 0x30u) <= 1000000u && MR32(r + 0x30u) > pay) pay = MR32(r + 0x30u);
    uint32_t a[4] = { pkg, CARD_REWARD, G_FMT_MONEY, pay };
    if (pay) rh_call(c, FN_FE_PRINT, 0, 0, 4, a);
    if (MR8(r + 0x34u) != 1u || MR8(r + 0xdu)) return;         /* only a sponsor's says what its win here does not give */
    static const uint32_t name[6] = { 0x9b39c122u, 0x9ec5f82fu, 0x57f833adu, 0x9b39c122u, 0xe45a7387u, 0x3a10a7c2u };
    uint32_t k = MR8(r + 0xfu) <= 5u ? MR8(r + 0xfu) : 0, fmt = TX_SUBJECT, b[4] = { pkg, CARD_SUBJECT, 0, 0 };
    b[2] = rh_call(c, FN_TEXT, 0, 0, 1, &fmt); b[3] = rh_call(c, FN_TEXT, 0, 0, 1, &name[k]);
    if (b[2] && b[3]) rh_call(c, FN_FE_PRINT, 0, 0, 4, b);
}
static void remote_yes(CPU *c, uint32_t self){
    if (MR8(self + 0x51u)) return;
    mp_card_close(c, self);
    g_remote.answer = 1;
    mp_engage_spot(roam_plat_now_us(), g_remote.race);
}
/* a hidden event's card: Join or Cancel first where a lobby waits; 1: taken */
static int remote_here(CPU *c, uint32_t self, uint32_t msg, uint32_t button){
    if (msg == MSG_CARD_SHOWN){ remote_texts(c, rd32(self + 4u)); return 0; }
    if (msg == MSG_MP_SOLO || msg == MSG_MP_MULTI || msg == MSG_MP_BACK){
        if (g_mpd.dlg != MPD_CARD || g_mpd.card != self) return 0;
        g_mpd.dlg = MPD_NONE;
        if (msg == MSG_MP_MULTI){ rlog("[roam] f=%ld race card: Join\n", rh_frame()); remote_yes(c, self); }
        return 1;
    }
    if (button != CARD_ACCEPT || MR8(self + 0x51u)) return 0;
    MpLobby *l = mp_joinable_at(g_remote.race);
    if (l){
        const MpTexts *tx = mp_tx();
        char u[320], t[320];
        snprintf(u, sizeof u, tx->q_lobby_only, mp_name(l->host), mp_kind_tx(l->race));
        language_game_letters(u, t, sizeof t);
        if (mp_ask(c, rd32(self + 4u), t, 3, 2, MSG_MP_BACK, MSG_MP_MULTI, MSG_MP_BACK)){
            g_mpd.dlg = MPD_CARD; g_mpd.card = self; g_mpd.race = g_remote.race;
            rlog("[roam] f=%ld race card: a hidden event's, Join? (%s)\n", rh_frame(), tx->lang);
            return 1;
        }
    }
    remote_yes(c, self);
    return 1;
}
/* a lone host's: the game's own Accept, by itself or by the player; from there on the game's, as a race of its own */
static int remote_solo(CPU *c, uint32_t self, uint32_t msg, uint32_t button){
    int64_t host = roam_plat_now_us();
    if (msg == MSG_CARD_SHOWN && !g_remote.shown) g_remote.shown = host;
    if (MR8(self + 0x51u) || (button != CARD_ACCEPT && !(msg == MSG_CARD_FRAME && g_remote.shown && host - g_remote.shown >= REMOTE_SOLO_US))) return 0;
    remote_hints();
    g_remote.st = REMOTE_NONE;
    rlog("[roam] f=%ld race card: a lone host's, Solo\n", rh_frame());
    gcall0(c, FN_CARD_ACCEPT, self); MR8(self + 0x51u) = 1;
    return 1;
}
/* 1: a card of ours took the message */
int roam_remote_card(CPU *c){
    if (g_remote.st == REMOTE_NONE || rd32(G_ENGAGED_RACE) != g_remote.race) return 0;
    uint32_t self = c->ecx, msg = MR32(c->esp + 4u), obj = MR32(c->esp + 8u);
    uint32_t button = msg == MSG_BUTTON && ok(obj, 0x14) ? MR32(obj + 0x10u) : 0;
    if (g_remote.kind == REMOTE_HERE && remote_here(c, self, msg, button)) return 1;
    if (g_remote.kind == REMOTE_SOLO && remote_solo(c, self, msg, button)) return 1;
    if (button != CARD_ACCEPT && button != CARD_DECLINE && msg != MSG_CARD_BACK) return 0;
    if (!MR8(self + 0x51u)){
        mp_card_close(c, self);
        g_remote.answer = button == CARD_ACCEPT;
    }
    return 1;
}
