/* The helpers of th0mk's nfsu2-web runtime that mprace.c, mpcredit.c and roam_game.c's races call, on the Vita port.
 * From his autotest.c (autotest_top_fng), career.c (career_fe_active), garage.c (garage_find, the game's table only)
 * and language.c (our texts in the game's table, language_game_letters), MIT, ../LICENSE.nfsu2-web; the rest is the
 * port's: taps through the pad, no dispatch patches (native overrides), no racenet.c yet. */
#include "cpu.h"
#include "guest.h"
#include "game.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void roam_vita_tap(unsigned dik, long frames);
uint32_t roam_vita_new(uint32_t size);

long autotest_frame(void){ return roam_vita_frame_no(); }
void autotest_tap(unsigned dik, long frames){ roam_vita_tap(dik, frames); }

/* (autotest.c) the top FEng package's name: GetTopPackage (0x50C8E0), its name a pointer in its FNGInfo */
static const char *fng_str(uint32_t p){
    if (!p || !mem_is_committed(p) || !mem_is_committed(p + 63)) return 0;
    const char *s = (const char *)(g_mem + p); int n = 0;
    while (n < 63 && s[n] >= 0x20 && s[n] < 0x7f) n++;
    if (s[n] != 0 || n < 5 || strncasecmp(s + n - 4, ".fng", 4)) return 0;
    return s;
}
static int g_fng_off = -1;
const char *autotest_top_fng(void){
    if (!mem_is_committed(G_FENG)) return 0;
    uint32_t fe = MR32(G_FENG);
    if (!fe || !mem_is_committed(fe + 11)) return 0;
    uint32_t mg = MR32(fe + 8);
    if (!mg || !mem_is_committed(mg + 0xe7)) return 0;
    uint32_t pk = MR32(mg + 0xe4u);                   /* (port: no co-op: the list's first, GetTopPackage) */
    if (!pk || !mem_is_committed(pk + 255)) return 0;
    if (g_fng_off >= 0){ const char *s = fng_str(MR32(pk + (uint32_t)g_fng_off)); if (s) return s; }
    for (int o = 0; o < 256; o += 4){
        const char *s = fng_str(MR32(pk + (uint32_t)o));
        if (s){ g_fng_off = o; return s; }
    }
    return 0;
}

/* (career.c) every active FEng package: the manager's lists at +0xE4 and +0xF4, FNGInfo records through +4, the name
 * at +0xC */
static uint32_t fe_mgr(void){
    if (!mem_is_committed(G_FENG)) return 0;
    uint32_t fe = MR32(G_FENG);
    if (!fe || !mem_is_committed(fe + 11)) return 0;
    uint32_t mg = MR32(fe + 8u);
    return mg && mem_is_committed(mg + 0xf7u) ? mg : 0;
}
static const char *fe_name(uint32_t p){
    uint32_t n = MR32(p + 0xcu);
    if (!n || !mem_is_committed(n) || !mem_is_committed(n + 47)) return 0;
    const char *q = (const char *)(g_mem + n); int k = 0;
    while (k < 47 && q[k] >= 0x20 && q[k] < 0x7f) k++;
    return (k > 4 && !q[k]) ? q : 0;
}
int career_fe_active(const char *name){
    uint32_t mg = fe_mgr();
    if (!mg) return 0;
    for (uint32_t head = 0xe4u; head <= 0xf4u; head += 0x10u){
        uint32_t p = MR32(mg + head);
        for (int k = 0; p && k < 64 && mem_is_committed(p) && mem_is_committed(p + 0x10); k++){
            const char *nm = fe_name(p);
            if (nm && !strcasecmp(nm, name)) return 1;
            p = MR32(p + 4u);
        }
    }
    return 0;
}

/* (savegame.c) a save screen up: the port has no pause-menu Save of his */
int savegame_busy(void){ return career_fe_active("MC_Main.fng"); }

/* (garage.c) a front-end car record by its handle: the game's table of 91 (his extra slots are not in the port) */
uint32_t garage_find(uint32_t db, uint32_t h){
    if (!h) return 0;
    for (uint32_t i = 0; i < 91u; i++){ uint32_t r = guest_rd32(db + 0x9bd8u + 4u * i); if (r && guest_rd32(r + 8u) == h) return r; }
    return 0;
}
/* (garage.c) player 1's profile loads: not counted in the port (mpcredit.c reads its waiting wins at a new profile) */
unsigned garage_profile_loads(void){ return 0; }

/* the game's functions he patched: the port's native overrides call ours first (roam_glue.cpp) */
void dispatch_patch(uint32_t a, void (*f)(CPU *)){ (void)a; (void)f; }
void sub_004c2170(CPU *c){ (void)c; }
void sub_004af3a0(CPU *c){ (void)c; }
void sub_00499c00(CPU *c){ (void)c; }   /* the card's guest runs when roam_game_card says 0 */

/* (racenet.c, later) no jumps measured */
float racenet_jump(const char *name){ (void)name; return 0.f; }
float racenet_farthest(char name[16]){ name[0] = 0; return 0.f; }

/* ---- language.c: the game's language and texts of our own ------------------------------------------------- */
/* the language the game plays (its table 0x7F7020, the current id at 0x7F70D0), as his NFSU2_LANGUAGE names it */
const char *language_name(void){
    static char name[16];
    uint32_t cur = guest_rd32(0x007f70d0u);
    for (uint32_t i = 0; i < 11u; i++){
        uint32_t e = 0x007f7020u + 16u * i;
        if (guest_rd32(e) != cur) continue;
        char raw[16]; guest_read_str(guest_rd32(e + 4u), raw, sizeof raw);
        int k = 0;
        for (; raw[k] && k < 15; k++) name[k] = (char)(raw[k] >= 'A' && raw[k] <= 'Z' ? raw[k] + 32 : raw[k]);
        name[k] = 0;
        return name[0] ? name : "english";
    }
    return "english";
}
static uint32_t game_text(uint32_t hash){
    uint32_t tab = MR32(0x8383d8u), n = MR32(0x8383d0u);
    if (!tab || !n || n > 0x100000u || !mem_is_committed(tab) || !mem_is_committed(tab + 8u*n - 1u)) return 0;
    uint32_t lo = 0, hi = n;
    while (lo < hi){
        uint32_t mid = lo + (hi - lo) / 2, h = MR32(tab + 8u*mid);
        if (h == hash) return MR32(tab + 8u*mid + 4u);
        if (h < hash) lo = mid + 1; else hi = mid;
    }
    return 0;
}
uint32_t language_text(uint32_t hash){ return game_text(hash); }

#define G_LANG      0x008383d8u
#define G_LANG_N    0x008383d0u
#define OWN_MAX     16
static struct { uint32_t hash; char text[1024]; } g_own[OWN_MAX];
static int g_nown, g_own_merged;
static uint32_t g_own_copy, g_own_from, g_own_from_n;

uint32_t language_add_text(const char *name, const char *text){
    uint32_t h = 0xffffffffu;
    for (const char *s = name; *s; s++) h = h * 33u + (uint8_t)*s;
    int i = 0;
    while (i < g_nown && g_own[i].hash != h) i++;
    if (i == OWN_MAX){ fprintf(stderr, "language: no room for the text %s\n", name); return h; }
    if (i == g_nown) g_nown++;
    g_own[i].hash = h;
    snprintf(g_own[i].text, sizeof g_own[i].text, "%s", text);
    g_own_merged = -1;
    return h;
}

/* Our texts merged by hash into a copy of the game's table (its own array kept as it was): new names only, a hash
 * the game has keeps the game's text. */
void language_texts_frame(CPU *c){
    (void)c;
    uint32_t t = MR32(G_LANG), n = MR32(G_LANG_N);
    if (!g_nown || !t || !n || n > 0x100000u) return;
    if (t == g_own_copy){
        if (g_own_merged == g_nown) return;
        t = g_own_from; n = g_own_from_n;
    }
    if (!mem_is_committed(t) || !mem_is_committed(t + 8u*n - 1u)) return;
    int ord[OWN_MAX];
    uint32_t strs = 0;
    for (int i = 0; i < g_nown; i++){ ord[i] = i; strs += (uint32_t)strlen(g_own[i].text) + 1u; }
    for (int i = 1; i < g_nown; i++)
        for (int j = i; j > 0 && g_own[ord[j - 1]].hash > g_own[ord[j]].hash; j--){ int x = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = x; }
    uint32_t mem = roam_vita_new((n + (uint32_t)g_nown) * 8u + strs);   /* (port: operator new by roam_vita_call) */
    if (!mem){ fprintf(stderr, "language: guest memory for our texts failed\n"); g_own_copy = t; g_own_merged = g_nown; return; }
    uint32_t sp = mem + (n + (uint32_t)g_nown) * 8u, sa[OWN_MAX];
    for (int i = 0; i < g_nown; i++){
        size_t l = strlen(g_own[i].text) + 1u;
        memcpy(g_mem + sp, g_own[i].text, l); sa[i] = sp; sp += (uint32_t)l;
    }
    uint32_t o = 0; int k = 0, kept = 0;
    for (uint32_t i = 0; i <= n; i++){
        uint32_t h = i < n ? MR32(t + 8u*i) : 0xffffffffu;
        while (k < g_nown && g_own[ord[k]].hash <= h){
            if (g_own[ord[k]].hash == h && i < n){ k++; kept++; continue; }
            MR32(mem + 8u*o) = g_own[ord[k]].hash; MR32(mem + 8u*o + 4u) = sa[ord[k]]; o++; k++;
        }
        if (i < n){ MR32(mem + 8u*o) = h; MR32(mem + 8u*o + 4u) = MR32(t + 8u*i + 4u); o++; }
    }
    MR32(G_LANG) = mem; MR32(G_LANG_N) = o;
    g_own_copy = mem; g_own_from = t; g_own_from_n = n; g_own_merged = g_nown;
    fprintf(stderr, "language: %d text%s of our own added to the game's %u%s\n", g_nown - kept, g_nown - kept == 1 ? "" : "s", n,
            kept ? " (some names the game has already: the game's stay)" : "");
}

/* UTF-8 to the game's Latin-1 (the port's languages are the game's own eleven: no language packs) */
void language_game_letters(const char *utf8, char *out, size_t n){
    const char *l = language_name();
    int latin = strcmp(l, "korean") && strcmp(l, "chinese") && strcmp(l, "japanese");
    const uint8_t *s = (const uint8_t *)utf8;
    size_t o = 0;
    while (*s && o + 1 < n){
        uint32_t u = *s++;
        if (u >= 0xc0){
            int more = u >= 0xf0 ? 3 : u >= 0xe0 ? 2 : 1;
            u &= 0x3fu >> more;
            while (more-- && (*s & 0xc0) == 0x80) u = u << 6 | (*s++ & 0x3fu);
        }
        uint8_t b = '?';
        if (u < 0x80) b = (uint8_t)u;
        else if (u == 0x2019 || u == 0x2018) b = '\'';
        else if (u == 0x2013 || u == 0x2014) b = '-';
        else if (latin && u >= 0xa0 && u < 0x100) b = (uint8_t)u;
        out[o++] = (char)b;
    }
    out[o] = 0;
}
