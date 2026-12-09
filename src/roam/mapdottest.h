/* Test command "mapdot" (DEV_TOOLS): the GPS to a spot, the car about its place, what the minimap has. Part of
 * roam_game.c, after mapdot.h. */
#define MDOT_SELECTOR  0xe2848973u    /* MINIMAP_GPS_SELECTOR */
#define FN_GPS_GO      0x00529480u    /* thiscall GPS (place) */
#define FN_GPS_OFF     0x005010e0u    /* thiscall GPS */
static void mdot_tell(CPU *c){
    uint32_t icons = rd32(G_MM_ICONS), vp = rd32(G_MM_VISPOOL), ip = rd32(G_MM_ICONPOOL), me = player_car(), n = 0, dots = 0, shown = 0, selector = 0;
    char dot[160] = "no dot", sel[96] = "no selector";
    for (uint32_t i = ok(icons, 0x1c) ? rd32(icons) : 0; i && i != icons && n < MM_POOL; i = rd32(i), n++){
        uint32_t v = rd32(i + 0x1cu), o = rd32(v), d = rd32(o + 0x2cu), type = rd32(v + 4u);
        if (!ok(d, 0x54) || type < 4u || (type == 4u && i != g_mdot.icon)) continue;
        int ours = i == g_mdot.icon;
        shown += !ours && MRF32(d + 0x20u) < MDOT_AWAY / 2;
        dots += ours;
        if (ours) snprintf(dot, sizeof dot, "dot at %.1f %.1f size %.2f depth %.1f colour %u %u %u %u texture %08x, %s, icon +18 %u", (double)MRF32(d + 0x1cu),
                           (double)MRF32(d + 0x20u), (double)MRF32(d + 0x38u), (double)MRF32(d + 0x24u), MR32(d), MR32(d + 4u), MR32(d + 8u), MR32(d + 12u), MR32(o + 0x24u),
                           MR32(o + 0x1cu) & 1u ? "hidden" : "shown", MR32(i + 0x18u));
    }
    uint32_t pk = ok(icons, 0x1c) ? gcall1(c, FN_FE_PACKAGE, 0, rd32(icons + 0x18u)) : 0;
    for (uint32_t o = ok(pk, 0x54) ? rd32(pk + 0x4cu) : 0, k = 0; o && k < FE_WALK && !selector; o = rd32(o + 4u), k++)
        for (uint32_t p = rd32(o + 0x18u) == 5u ? rd32(o + 0x64u) : o, j = 0; p && j < 64; p = rd32(o + 0x18u) == 5u ? rd32(p + 4u) : 0, j++)
            if (ok(p, 0x5c) && MR32(p + 0x18u) == 1u && MR32(p + 0x24u) == MDOT_SELECTOR){ selector = o; break; }
    uint32_t sd = rd32(selector + 0x2cu);
    if (selector && ok(sd, 0x54)) snprintf(sel, sizeof sel, "selector at %.1f %.1f size %.1f depth %.1f, %s", (double)MRF32(sd + 0x1cu), (double)MRF32(sd + 0x20u),
                                           (double)MRF32(sd + 0x38u), (double)MRF32(sd + 0x24u), MR32(selector + 0x1cu) & 1u ? "hidden" : "shown");
    float gx = MRF32(G_GPS + 0x10u), gy = MRF32(G_GPS + 0x14u), x = ok(me, 0x70) ? MRF32(me + 0x60u) : 0, y = ok(me, 0x70) ? MRF32(me + 0x64u) : 0;
    rlog("[roam] f=%ld mapdot: GPS %s %08x, %.0f m away (state %u, %u), car at %.0f %.0f; %u icons, %u of ours, %u of the game's places shown; %s; %s; pools %u visuals, "
         "%u icons, %u used, arrows %d; objects %d\n", rh_frame(), MR8(G_GPS + 0x29u) ? "on" : "off", MR32(G_GPS), sqrt((double)((gx - x) * (gx - x) + (gy - y) * (gy - y))),
         rd32(0x0081cbc4u), rd32(0x0081cbc8u), (double)x, (double)y, n, dots, shown, dot, sel, rd32(vp + 0x18u), rd32(ip + 0x18u), rd32(G_MM_USED), g_nr.n, ok(pk, 0x54) ? fe_objects(pk + 0x4cu, 0) : 0);
}
static int g_mdot_tour, g_mdot_cycles;
void roam_plat_test_hide_events(int hide);
static int mdot_test(CPU *c, const char *what, const char *a){
    if (!strcasecmp(what, "set") || !strcasecmp(what, "career")){
        int kind = !strcasecmp(what, "set") ? MPS_ONLY : MPS_OPEN, k = atoi(a);
        for (int i = 0; i < g_spot.n; i++){
            const MpSpot *s = &g_spot.s[i];
            if (s->kind != kind || k--) continue;
            uint32_t p = g_gmem + TAG_SCR + 0x48u;
            for (uint32_t w = 0; w < 0x18u; w += 4) MR32(p + w) = 0;
            MR32(p) = s->trig; MR32(p + 4u) = s->race;
            rh_call(c, FN_GPS_GO, G_GPS, 0, 1, &p);
            char nm[40]; race_name(s->race, nm, sizeof nm);
            rlog("[roam] f=%ld mapdot: GPS to %s, type %d, box %.0f %.0f to %.0f %.0f, point %d %d\n", rh_frame(), nm, race_icon(s->race), (double)s->box[0],
                 (double)s->box[1], (double)s->box[2], (double)s->box[3], (int)MR32(s->trig + 0x34u), (int)MR32(s->trig + 0x38u));
            break;
        }
    } else if (!strcasecmp(what, "off")) gcall0(c, FN_GPS_OFF, G_GPS);
    else if (!strcasecmp(what, "rebuild")) gcall0(c, FN_MM_REBUILD, 0);
    else if (!strcasecmp(what, "tour")) g_mdot_tour = 1;
    else if (!strcasecmp(what, "cycles")) g_mdot_cycles = 10 * atoi(a);
    else if (!strcasecmp(what, "hide")) roam_plat_test_hide_events(atoi(a));
    else if (!strcasecmp(what, "jump")){
        MRF32(G_HOTPOS) = MRF32(G_GPS + 0x10u) + (float)atof(a); MRF32(G_HOTPOS + 4) = MRF32(G_GPS + 0x14u);
        MRF32(G_HOTPOS + 8) = MRF32(G_GPS + 0x18u) + 1.f; MR16(G_HOTPOS_ANGLE) = 0x8000;
        MR8(G_HOTPOS_VALID) = 1; MR8(G_HOTPOS_JUMP) = 1;
    }
    mdot_tell(c);
    return 1;
}
/* "mapdot tour": every 20 frames the next of these; "mapdot cycles N": the dot made and gone N times */
static const struct { const char *what, *a; } g_mdot_steps[] = {
    { "", "" }, { "set", "0" }, { "", "" },
    { "jump", "40" }, { "", "" }, { "jump", "80" }, { "", "" }, { "jump", "120" }, { "", "" }, { "jump", "160" }, { "", "" }, { "jump", "250" }, { "", "" },
    { "jump", "600" }, { "", "" }, { "jump", "2000" }, { "", "" }, { "jump", "9000" }, { "", "" }, { "jump", "100" }, { "", "" },
    { "jump", "0" }, { "", "" }, { "set", "0" }, { "jump", "400" }, { "set", "7" }, { "", "" }, { "set", "15" }, { "", "" }, { "career", "0" }, { "", "" },
    { "set", "3" }, { "", "" }, { "off", "" }, { "", "" }, { "set", "3" }, { "", "" }, { "hide", "1" }, { "", "" }, { "hide", "0" }, { "", "" },
    { "rebuild", "" }, { "", "" }, { "off", "" }, { "", "" },
};
static void mdot_steps(CPU *c){
    if (g_mdot_cycles > 0){
        int k = --g_mdot_cycles / 10, at = g_mdot_cycles % 10;
        char n[8]; snprintf(n, sizeof n, "%d", k % 9);
        if (at == 9) mdot_test(c, "set", n);
        else if (at == 5 && k % 4 == 1) mdot_test(c, "rebuild", "");
        else if (at == 2) mdot_test(c, k % 2 ? "off" : "career", "0");
        if (!g_mdot_cycles){ gcall0(c, FN_GPS_OFF, G_GPS); g_mdot_tour = -1; }
        return;
    }
    if (!g_mdot_tour) return;
    if (g_mdot_tour < 0){ if (--g_mdot_tour == -4){ g_mdot_tour = 0; mdot_tell(c); } return; }
    unsigned i = (unsigned)g_mdot_tour / 20u;
    if (i >= sizeof g_mdot_steps / sizeof *g_mdot_steps){ g_mdot_tour = 0; return; }
    if (g_mdot_tour++ % 20 == 0) mdot_test(c, g_mdot_steps[i].what, g_mdot_steps[i].a);
}
