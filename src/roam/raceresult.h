/* The online menu's facts of our race lobby and the result of a trip's race. Part of roam_game.c. */
#define FACTS_US 500000
int career_fe_active(const char *name);
static int g_trip_fee;                 /* what quitting the trip's race costs */
static int mp_fee(void){ return race_fee(mprace_quit_fee(), rd32(G_CAREER + C_BANK), mpcredit_pending()); }
/* our race lobby's, 0 none */
int roam_game_race_facts(RaceFactsView *o){
    static RaceFactsView was; static uint32_t of, car; static int st; static int64_t at;
    uint32_t r = g_mp.l.race;
    int suv = rcar_chosen_suv();
    memset(o, 0, sizeof *o);
    if (!g_in_roam || g_mp.st == MP_IDLE || g_mp.st == MP_TRIP || !ok(r, RACE_SZ)) return 0;
    int64_t now = roam_plat_now_us();
    if (r != of || g_mp.st != st || rcar_handle() != car || now < at || now - at >= FACTS_US){
        uint32_t stage = rd32(G_CAREER + C_STAGE);
        of = r; st = g_mp.st; at = now; car = rcar_handle();
        was.counts = MR8(r + 0xdu) && suv == 1 && !car_suv() ? RACE_COUNTS_NO : race_counts(mp_counts(r), race_won(r), rd32(G_CAREER + C_GUIDED) != 0, MR8(r + 0xdu) && !(suv < 0 ? car_suv() : suv), (int)stage, race_stage(r),
                                 MR8(r + 0x34u), stage < 8 && rd32(G_CAREER + C_STAGEREC + stage * 0x104u + 0xe8u));
        was.fee = mp_fee(); was.even = mprace_evened(race_net_mode(r)); was.outpaced = suv < 0 && mp_outpaced_in(&g_mp.l) != 0;
    }
    *o = was;
    return 1;
}
/* on the pause menu of the trip's race: the quit's fee */
int roam_game_race_fee(void){
    return g_mp.st == MP_TRIP && g_trip_fee > 0 && mprace_quit_costs() && career_fe_active("UI_Pause.fng") ? g_trip_fee : 0;
}
static void mp_lan_to_name(char *name, size_t size, const char *lan){
    snprintf(name, size, "%s", lan);
    for (int i = 0; lan[0] && i < g_mp.l.n && i < RC_LOBBY_MAX; i++) if (!strcasecmp(g_mp.lan[i], lan)){ snprintf(name, size, "%s", g_mp.names[i]); return; }
}
/* 1 the trip is at the LAN race */
int roam_game_race_on(void){ int p = mprace_phase(); return p == MPR_LAN || p == MPR_RACE || p == MPR_BACK; }
/* a trip's player by its LAN name */
void roam_game_race_name(char *out, unsigned size, const char *lan){ mp_lan_to_name(out, size, lan); }
/* our place in rows, 0 not finished */
static int mp_row_place(const MpResult *r, int n){
    for (int k = 0, p = 1; k < n; k++){
        if (r[k].ours) return r[k].finished ? p : 0;
        p += r[k].finished;
    }
    return 0;
}
/* the trip is over: 1 the menu shows its result */
static int mp_result(int failed){
    RaceResultView v; memset(&v, 0, sizeof v);
    MpResult r[MPRACE_RESULTS_MAX]; int raced = 0, heats = mprace_heats(&raced), n = mprace_results(r, MPRACE_RESULTS_MAX), ours = -1;
    int paid = mprace_paid(), credited = mprace_credited();
    uint32_t race = g_mp.l.race;
    for (int k = 0; k < n; k++) if (r[k].ours) ours = k;
    v.mode = race ? race_net_mode(race) : -1;
    v.place = mprace_place();
    v.end = race_end(failed, mprace_raced(), v.place, mprace_quit(), heats, raced, ours >= 0);
    if (v.end != RACE_END_PLACE) v.place = 0;
    if (v.end == RACE_END_OFF){
        char lan[33];
        v.off = race_off(mprace_why(), lan, sizeof lan);
        mp_lan_to_name(v.who, sizeof v.who, lan);
        return roam_vita_race_result(&v);
    }
    v.alone = mprace_alone();
    if (v.place != 1 && (v.end == RACE_END_PLACE || v.end == RACE_END_UNFINISHED)) mp_lan_to_name(v.winner, sizeof v.winner, mprace_winner());
    for (int k = 0; k < raced && k < 3; k++){
        MpResult h[MPRACE_RESULTS_MAX]; int m = mprace_heat_rows(k, h, MPRACE_RESULTS_MAX, 0);
        v.heat[v.nheats++] = (uint8_t)mp_row_place(h, m);
    }
    if (heats > 1 && v.end == RACE_END_PLACE && ours >= 0) v.points = r[ours].points;
    v.career = race_career(mprace_counts(), mprace_credit(), credited, paid, v.place);
    if (paid){
        MpCredit cr;
        v.fee = mprace_fee();
        if (credited <= 0) v.prize = mprace_prize();
        else if (v.career == RACE_CAREER_TOOK && mpcredit_last(&cr) && cr.race == race && cr.prize > 0) v.prize = cr.prize + mprace_topup();
    }
    if (heats <= 1 && (v.end == RACE_END_PLACE || v.end == RACE_END_UNFINISHED)){
        float f = (mprace_factor() - 1.f) * 100.f;
        v.engine = (int)(f < 0.f ? f - .5f : f + .5f);
    }
    return roam_vita_race_result(&v);
}
