/* presets.c -- G80 NOVA presets (29 Dec 2026, owner design; mockup claude.ai/artifact/32T5SxHeQWNeuPRYCTjxwD).
 *
 * A preset is a capture of NOVA's look settings: Live LUT, film, film strength, View Assist LUT, exposure offset and the
 * shutter mode (camera / angle / Synchro Scan). "Capture current settings" stores every value; a switch per row says which
 * of them the preset applies (off = leave alone). No value pickers inside a preset: set the camera, then capture.
 *
 * Recall (NOVA Fn "Preset 1..6"): the first press saves the current state as the base, then applies the preset's rows.
 * Another preset undoes the rows of the active one it does not cover and applies its own; pressing the active preset
 * again brings back the base for its rows. A change by hand of one of the active preset's rows ends it (nothing jumps
 * back). Active preset and base are kept in NOVA.CFG, so they survive power-off. Never during a recording: the camera
 * keeps its colour table and recording mode until the recording ends (camera test 29 Dec), so a press is refused.
 * Cycle A / B (NOVA Fn): steps through up to 6 presets (or Off, back to the base).
 * LUTs and films are held by name (the list depends on the card). Names: NOVA.CFG lines presetN_name=... (PC). */
#include "feat.h"
#include "menu.h"
#include "g9menu.h"
#include "i18n.h"
#ifdef NOVA_G80
#include "presets.h"
#define N(a) (sizeof(a) / sizeof((a)[0]))
extern int va_lut, sh_ang, sh_ai; void va_changed(void); int p_recording(void);
extern u32 sh_a10_of(int i); extern char *sh_fmt_angle(char *p, u32 a10);
const page *menu_top_page(void);

enum { P_LUT = 1, P_FILM = 2, P_STR = 4, P_VA = 8, P_EO = 16, P_SH = 32, P_ALL = 63, P_NROW = 6 };
typedef struct { int has, on, str, eo[3], sscan, hz, shang, shai; char lut[20], va[20], film[24]; } pset;
static pset pre[NPRE], pbase, papplied;
static char pname[NPRE][25];
int pre_act;                                  /* 0 none, else the active preset 1..NPRE */
static int papplied_ok;                       /* papplied holds the state right after the last recall (0: take it now) */
int pre_cyc[2][6];                            /* per step: 0 End, 1..NPRE a preset, 7 Off */
static int cyc_pos[2];                        /* last step + 1, 0 = not started */
static volatile int pre_req;                  /* from the key / UI task: 1..NPRE preset, NPRE+1 / +2 cycle A / B */

static void cpyn(char *d, const char *s, int n)
{
    int k = 0; if (s) while (s[k] && k < n - 1) { d[k] = s[k]; k++; }
    if (s && s[k]) while (k > 0 && ((u8)d[k - 1] & 0xc0) == 0x80) k--;          /* cut: no half UTF-8 character */
    if (s && s[k] && k > 0 && (u8)d[k - 1] >= 0xc0) k--;
    d[k] = 0;
}
static int eqn(const char *a, const char *b, int n) { for (int i = 0; i < n; i++) { if (a[i] != b[i]) return 0; if (!a[i]) return 1; } return 1; }
static int lut_find(const char *n) { if (!n[0]) return 0; for (int i = 0; i < n_luts; i++) if (eqn(lut_name[i], n, 19)) return i + 1; return -1; }
static int film_find(const char *n) { if (!n[0]) return 0; int c = look_count(); for (int i = 1; i <= c; i++) if (eqn(look_get(i)->name, n, 23)) return i; return -1; }

static void cap(pset *d)
{
    d->lut[0] = d->va[0] = d->film[0] = 0;
    if (cfg.lut > 0 && cfg.lut <= n_luts) cpyn(d->lut, lut_name[cfg.lut - 1], 20);
    if (va_lut > 0 && va_lut <= n_luts) cpyn(d->va, lut_name[va_lut - 1], 20);
    if (cfg.look > 0 && cfg.look <= look_count()) cpyn(d->film, look_get(cfg.look)->name, 24);
    d->str = cfg.look_strength; d->eo[0] = cfg.g9_eo_multi; d->eo[1] = cfg.g9_eo_centre; d->eo[2] = cfg.g9_eo_spot;
    d->sscan = cfg.sscan; d->hz = cfg.sscan_hz; d->shang = sh_ang; d->shai = sh_ai;
}
static int same(const pset *a, const pset *b, int m)
{
    if ((m & P_LUT) && !eqn(a->lut, b->lut, 20)) return 0;
    if ((m & P_FILM) && !eqn(a->film, b->film, 24)) return 0;
    if ((m & P_STR) && a->str != b->str) return 0;
    if ((m & P_VA) && !eqn(a->va, b->va, 20)) return 0;
    if ((m & P_EO) && (a->eo[0] != b->eo[0] || a->eo[1] != b->eo[1] || a->eo[2] != b->eo[2])) return 0;
    if ((m & P_SH) && (a->sscan != b->sscan || (a->sscan && (a->shang != b->shang || (a->shang ? a->shai != b->shai : a->hz != b->hz))))) return 0;
    return 1;
}
__attribute__((section(".rodata.g80_presets"))) static item eo_it = { "", IT_INT, 0, 0, &cfg.g9_eo_multi, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };   /* g9p_ae_changed: an offset row, no toast */
static const char *apply(const pset *s, int m)                 /* the rows m of s; returns a LUT / film name not on this card */
{
    const char *miss = 0; int lk = 0;
    if (m & P_FILM) { int f = film_find(s->film); if (f < 0) miss = s->film; else if (f != cfg.look) { feat_film_loading(); cfg.look = f; lk = 1; } }
    if ((m & P_STR) && cfg.look_strength != s->str) { cfg.look_strength = s->str; lk = 1; }
    if (m & P_LUT) { int f = lut_find(s->lut); if (f < 0) miss = s->lut; else if (f != cfg.lut) { feat_lut_select(f); lk = 0; } }   /* applies the look too */
    if (lk) feat_apply_look();
    if (m & P_VA) { int f = lut_find(s->va); if (f < 0) miss = s->va; else if (f != va_lut) { va_lut = f; va_changed(); } }
    if ((m & P_EO) && (cfg.g9_eo_multi != s->eo[0] || cfg.g9_eo_centre != s->eo[1] || cfg.g9_eo_spot != s->eo[2])) {
        cfg.g9_eo_multi = s->eo[0]; cfg.g9_eo_centre = s->eo[1]; cfg.g9_eo_spot = s->eo[2]; g9p_ae_changed(&eo_it); }
    if ((m & P_SH) && (cfg.sscan != s->sscan || cfg.sscan_hz != s->hz || sh_ang != s->shang || sh_ai != s->shai)) {
        cfg.sscan = s->sscan; cfg.sscan_hz = s->hz; sh_ang = s->shang; sh_ai = s->shai; feat_apply_sscan(); }
    return miss;
}

/* ---- texts */
static const char *const CYC_CH[8] = { "End", "Preset 1", "Preset 2", "Preset 3", "Preset 4", "Preset 5", "Preset 6", "Off" };
static char *name_of(char *p, int k)
{
    if (pname[k - 1][0]) return s_cat(p, pname[k - 1]);
    return s_cat(p, tr(CYC_CH[k]));                            /* "Preset 1" .. : the menu row's own text */
}
static char *eo_txt(char *p, int v) { if (v > 0) *p++ = '+'; p += fmt_int(p, v); return s_cat(p, "/6 EV"); }
static char *sh_txt(char *p, const pset *s)
{
    if (!s->sscan) return s_cat(p, tr("Shutter: camera"));
    if (s->shang) return sh_fmt_angle(p, sh_a10_of(s->shai));
    p = s_cat(p, "Synchro "); p += fmt_int(p, s->hz / 100); if (s->hz % 100) { *p++ = '.'; *p++ = (char)('0' + (s->hz / 10) % 10); *p = 0; } return s_cat(p, " Hz");
}
static char *row_txt(char *p, const pset *s, int r)            /* the captured value of row r (0 LUT .. 5 shutter) */
{
    switch (r) {
    case 0: return s_cat(p, s->lut[0] ? s->lut : tr("No LUT"));
    case 1: return s_cat(p, s->film[0] ? s->film : tr("No film"));
    case 2: p += fmt_int(p, s->str); return s_cat(p, "%");
    case 3: return s_cat(p, s->va[0] ? s->va : tr("Off"));
    case 4: return eo_txt(p, s->eo[0]);
    default: return sh_txt(p, s);
    }
}
static char *parts(char *p, const pset *s, int m, char *end)   /* "V-Log · View Rec709 · 180°" */
{
    int n = 0;
    for (int r = 0; r < P_NROW; r++) {
        if (!(m & (1 << r)) || p > end) continue;
        if (n++) p = s_cat(p, " \xc2\xb7 ");
        if (r == 2) p = s_cat(p, tr("Strength ")); else if (r == 3) p = s_cat(p, tr("View ")); else if (r == 4) p = s_cat(p, tr("Offset "));
        p = row_txt(p, s, r);
    }
    return p;
}

/* ---- recall */
static void note(const char *m, u32 ms) { feat_note(m, ms); }
static void pre_go(int k, int toggle)                         /* k 0: back to the base (Off) */
{
    char b[160], *p = b; b[0] = 0;
    if (p_recording()) { note(tr("Presets: not while recording"), 2000); return; }
    if (!k || (toggle && pre_act == k)) {
        if (!pre_act) { note(tr("Presets off"), 1200); return; }
        int was = pre_act; apply(&pbase, pre[was - 1].on); pre_act = 0; papplied_ok = 0;
        p = name_of(p, was); s_cat(p, tr(" off")); note(b, 1500); return;
    }
    pset *s = &pre[k - 1];
    if (!s->has || !s->on) { p = name_of(p, k); s_cat(p, tr(" is empty")); note(b, 2000); return; }
    if (!pre_act) cap(&pbase);
    else if (pre_act != k) apply(&pbase, pre[pre_act - 1].on & ~s->on);   /* the old preset's rows the new one leaves alone */
    const char *miss = apply(s, s->on);
    pre_act = k; cap(&papplied); papplied_ok = 1;
    p = name_of(p, k);
    if (miss) { p = s_cat(p, ": "); p = s_cat(p, miss); s_cat(p, tr(" not on this card")); note(b, 3500); return; }
    p = s_cat(p, tr(" on: ")); parts(p, s, s->on, b + 100); note(b, 2500);
}
static void cyc_go(int c)
{
    if (p_recording()) { note(tr("Presets: not while recording"), 2000); return; }
    int n = 0; while (n < 6 && pre_cyc[c][n]) n++;
    if (!n) { note(c ? tr("Cycle B is empty") : tr("Cycle A is empty"), 2000); return; }
    int cur = pre_act ? pre_act : 7, j = -1, st = cyc_pos[c] ? cyc_pos[c] - 1 : 0;
    for (int t = 0; t < n && j < 0; t++) { int q = (st + t) % n; if (pre_cyc[c][q] == cur) j = q; }
    int i = j + 1 >= n ? 0 : j + 1; cyc_pos[c] = i + 1;
    pre_go(pre_cyc[c][i] == 7 ? 0 : pre_cyc[c][i], 0);
}
void pre_fn(int i) { if (i >= 0 && i < NPRE + 2) pre_req = i + 1; }   /* key / UI task: NOVA Fn function index 0..7 */
void pre_tick(void)                                           /* NOVA's task, slow loop */
{
    int r = pre_req; if (r) { pre_req = 0; if (r <= NPRE) pre_go(r, 1); else cyc_go(r - NPRE - 1); }
    if (!pre_act) return;
    if (pre_act > NPRE || !pre[pre_act - 1].has) { pre_act = 0; return; }
    pset cur; cap(&cur);
    if (!papplied_ok) { papplied = cur; papplied_ok = 1; return; }           /* after power-on: the state as restored */
    if (!same(&cur, &papplied, pre[pre_act - 1].on)) { pre_act = 0; papplied_ok = 0; }   /* changed by hand: the preset ends */
}
int pre_tag(char *b)                                          /* the PRE row of the tag column */
{
    b[0] = 0; if (!cfg.hud || !pre_act) return 0;
    name_of(b, pre_act); return 1;
}

/* ---- NOVA.CFG: preN=has,on,str,eo0,eo1,eo2,sscan,hz,shang,shai / preN.lut= / preN.va= / preN.film= / presetN_name= ;
 * the base as preb...; pre_act=; precycA= / precycB= */
static char *put_ints(char *p, const char *k, const int *v, int n)
{
    p = s_cat(p, k); *p++ = '=';
    for (int i = 0; i < n; i++) { if (i) *p++ = ','; p += fmt_int(p, v[i]); }
    *p++ = '\n'; *p = 0; return p;
}
static char *put_str(char *p, const char *k, const char *v) { if (!v[0]) return p; p = s_cat(p, k); *p++ = '='; *p = 0; p = s_cat(p, v);   /* s_cat appends at the 0: terminate first */ *p++ = '\n'; *p = 0; return p; }
static char *put_set(char *p, char slot, const pset *s, char *lim)
{
    char k[12] = "pre?"; k[3] = slot; int v[10] = { s->has, s->on, s->str, s->eo[0], s->eo[1], s->eo[2], s->sscan, s->hz, s->shang, s->shai };
    if (p > lim) return p;
    p = put_ints(p, k, v, 10);
    s_cat(k + 4, ".lut"); p = put_str(p, k, s->lut);
    k[4] = 0; s_cat(k + 4, ".va"); p = put_str(p, k, s->va);
    k[4] = 0; s_cat(k + 4, ".film"); return put_str(p, k, s->film);
}
char *pre_cfg_save(char *p, char *lim)
{
    for (int i = 0; i < NPRE; i++) {
        if (pre[i].has) p = put_set(p, (char)('1' + i), &pre[i], lim);
        if (pname[i][0] && p < lim) { char k[16] = "preset?_name"; k[6] = (char)('1' + i); p = put_str(p, k, pname[i]); }
    }
    if (pre_act && p < lim) { int a = pre_act; p = put_ints(p, "pre_act", &a, 1); p = put_set(p, 'b', &pbase, lim); }
    for (int c = 0; c < 2 && p < lim; c++) if (pre_cyc[c][0]) p = put_ints(p, c ? "precycB" : "precycA", pre_cyc[c], 6);
    return p;
}
static int get_ints(const char *v, int *o, int n)
{
    int i = 0;
    while (i < n) { int x = 0, neg = 0, d = 0; if (*v == '-') { neg = 1; v++; } while (*v >= '0' && *v <= '9') { x = x * 10 + (*v++ - '0'); d++; }
        if (!d) break; o[i++] = neg ? -x : x; if (*v != ',') break; v++; }
    return i;
}
static void get_str(char *d, const char *v, int n) { char t[40]; int k = 0; while (v[k] && v[k] != '\n' && v[k] != '\r' && k < 39) { t[k] = v[k]; k++; } t[k] = 0; cpyn(d, t, n); }
static int clampi_(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int keq(const char *l, int kl, const char *s) { int i = 0; for (; i < kl; i++) if (l[i] != s[i]) return 0; return !s[i]; }
void pre_cfg_line(const char *l, int kl, const char *v)
{
    if (kl < 4 || l[0] != 'p' || l[1] != 'r' || l[2] != 'e') return;
    if (keq(l, kl, "pre_act")) { int a = 0; get_ints(v, &a, 1); pre_act = clampi_(a, 0, NPRE); return; }
    if (keq(l, kl, "precycA") || keq(l, kl, "precycB")) { int c = l[6] == 'B', t[6] = {0}; get_ints(v, t, 6);
        for (int i = 0; i < 6; i++) pre_cyc[c][i] = clampi_(t[i], 0, 7); return; }
    if (kl == 12 && l[3] == 's' && l[6] >= '1' && l[6] < '1' + NPRE && keq(l + 7, 5, "_name")) { get_str(pname[l[6] - '1'], v, 25); return; }
    pset *s = l[3] == 'b' ? &pbase : l[3] >= '1' && l[3] < '1' + NPRE ? &pre[l[3] - '1'] : 0;
    if (!s) return;
    const char *sf = l + 4; int sl = kl - 4;
    if (!sl) { int t[10] = {0}; get_ints(v, t, 10);
        s->has = t[0] ? 1 : 0; s->on = t[1] & P_ALL; s->str = clampi_(t[2], 0, 100);
        for (int i = 0; i < 3; i++) s->eo[i] = clampi_(t[3 + i], -6, 6);
        s->sscan = t[6] ? 1 : 0; s->hz = t[7]; s->shang = t[8] ? 1 : 0; s->shai = clampi_(t[9], 0, 5); }
    else if (keq(sf, sl, ".lut")) get_str(s->lut, v, 20);
    else if (keq(sf, sl, ".va")) get_str(s->va, v, 20);
    else if (keq(sf, sl, ".film")) get_str(s->film, v, 24);
}
void pre_reset(void)
{
    for (int i = 0; i < NPRE; i++) { pset z = {0}; pre[i] = z; pname[i][0] = 0; }
    for (int c = 0; c < 2; c++) for (int i = 0; i < 6; i++) pre_cyc[c][i] = 0;
    pre_act = 0; papplied_ok = 0; cyc_pos[0] = cyc_pos[1] = 0;
}

/* ---- menu: Interface > NOVA Fn > Presets > Preset n / Cycle A / B */
static const page pg_pre[NPRE], pg_cy[2];
static int pe_k(void) { const page *pg = menu_top_page(); for (int i = 0; i < NPRE; i++) if (pg == &pg_pre[i]) return i + 1; return 1; }
static int cy_c(void) { const page *pg = menu_top_page(); return pg == &pg_cy[1]; }
static int pe_sw[P_NROW];
static const char *inf_sw(item *it)
{
    int k = pe_k(), r = (int)(it->val - pe_sw); const pset *s = &pre[k - 1]; static char b[48];
    pe_sw[r] = (s->on >> r) & 1;
    if (!s->has) return "\xe2\x80\x94";
    b[0] = 0; row_txt(b, s, r); return b;
}
static void sw_changed(item *it)
{
    int k = pe_k(), r = (int)(it->val - pe_sw); pset *s = &pre[k - 1];
    s->on = pe_sw[r] ? s->on | (1 << r) : s->on & ~(1 << r);
}
static void act_cap(item *it)
{
    (void)it; int k = pe_k(); pset *s = &pre[k - 1]; int first = !s->has;
    cap(s); s->has = 1; if (first) s->on = P_ALL;
    if (pre_act == k) { papplied = *s; cap(&papplied); }
    menu_toast(first ? tr("Captured. Switch off what this preset should leave alone") : tr("Captured: the switches stay as they were"), 2500);
}
static void act_clr(item *it)
{
    (void)it; int k = pe_k(); pset z = {0}; pre[k - 1] = z; if (pre_act == k) { pre_act = 0; papplied_ok = 0; }
    menu_toast(tr("Preset cleared"), 1500);
}
static const char *inf_name(item *it) { (void)it; int k = pe_k(); return pname[k - 1][0] ? pname[k - 1] : tr("Not set"); }
__attribute__((section(".rodata.g80_presets"))) static item it_pe[] = {
 {"Capture current settings", IT_ACTION, 0, IC_SAVE, 0, 0,0, 0,0,0,0, act_cap, 0, "Stores the LUT, film, strength, View Assist, exposure offset and shutter as they are set now. The switches below say which of them the preset applies", 0},
 {"Look", IT_HEADER, 0, -1, 0,0,0,0,0,0,0,0,0,0,0},
 {"LUT", IT_TOGGLE, 0, IC_LAYERS, &pe_sw[0], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the Live LUT shown here. Off: it leaves the LUT as it is", inf_sw},
 {"Film", IT_TOGGLE, 0, IC_LAYERS, &pe_sw[1], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset loads the film shown here. Off: it leaves the film as it is", inf_sw},
 {"Strength", IT_TOGGLE, 0, IC_LAYERS, &pe_sw[2], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the film strength shown here", inf_sw},
 {"View Assist", IT_TOGGLE, 0, IC_MONITOR, &pe_sw[3], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the View Assist LUT shown here (Off = View Assist off)", inf_sw},
 {"Exposure offset", IT_TOGGLE, 0, IC_EXPOSURE, &pe_sw[4], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the exposure offset of all three metering modes (shown: multi metering)", inf_sw},
 {"Shutter", IT_TOGGLE, 0, IC_SHUTTER_SPEED, &pe_sw[5], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the shutter mode shown here (camera, angle or Synchro Scan)", inf_sw},
 {"Name", IT_INFO, 0, IC_INFO, 0, 0,0, 0,0,0,0, 0, 0, "Set on the PC: a line preset1_name=Interview in NOVA.CFG (preset2_name= ... for the others). Without a name the preset is called by its number", inf_name},
 {"Clear preset", IT_ACTION, FL_DANGER, IC_CLOSE, 0, 0,0, 0,0,0,0, act_clr, 0, "Empties this preset. Its Fn buttons then do nothing", 0},
};
static const char *inf_ps(item *it)
{
    int k = (int)(it->sub - pg_pre) + 1; const pset *s = &pre[k - 1]; static char b[96];   /* parts stops past b + 30; one part adds < 40 */
    if (!s->has || !s->on) return tr("Empty");
    b[0] = 0; if (pname[k - 1][0]) { s_cat(b, pname[k - 1]); return b; }   /* owner 29 Dec: short, so the row keeps its "Preset n" label */
    int r = 0, n = 0; while (r < P_NROW && !(s->on & (1 << r))) r++;
    for (int t = r + 1; t < P_NROW; t++) n += (s->on >> t) & 1;
    char *p = row_txt(b, s, r); if (n) { p = s_cat(p, " +"); fmt_int(p, n); }       /* "V-Log +3" */
    return b;
}
static char *cyc_txt(char *p, int c)
{
    int n = 0;
    for (int i = 0; i < 6 && pre_cyc[c][i]; i++) { if (n++) p = s_cat(p, " \xc2\xb7 "); int v = pre_cyc[c][i];
        if (v == 7) p = s_cat(p, tr("Off")); else *p++ = (char)('0' + v), *p = 0; }
    if (!n) p = s_cat(p, tr("Empty"));
    return p;
}
static const char *inf_cyrow(item *it) { static char b[48]; b[0] = 0; cyc_txt(b, it->sub == &pg_cy[1]); return b; }
__attribute__((section(".rodata.g80_presets"))) static item it_ps[] = {
#define PS_ROW(n, i) {n, IT_SUB, 0, IC_LAYERS, 0, 0,0, 0,0,0,0, 0, &pg_pre[i], "One press on its NOVA Fn button recalls it, a second press brings back what you had before", inf_ps},
 PS_ROW("Preset 1", 0) PS_ROW("Preset 2", 1) PS_ROW("Preset 3", 2) PS_ROW("Preset 4", 3) PS_ROW("Preset 5", 4) PS_ROW("Preset 6", 5)
 {"Cycles", IT_HEADER, 0, -1, 0,0,0,0,0,0,0,0,0,0,0},
 {"Cycle A", IT_SUB, 0, IC_TOUCH_APP, 0, 0,0, 0,0,0,0, 0, &pg_cy[0], "Each press of its NOVA Fn button goes to the next step", inf_cyrow},
 {"Cycle B", IT_SUB, 0, IC_TOUCH_APP, 0, 0,0, 0,0,0,0, 0, &pg_cy[1], "A second cycle on its own button", inf_cyrow},
};
static int cy_e[6];
static const char *inf_cy(item *it) { int c = cy_c(), i = (int)(it->val - cy_e); cy_e[i] = pre_cyc[c][i]; return tr(CYC_CH[clampi_(cy_e[i], 0, 7)]); }
static void cy_changed(item *it)
{
    int c = cy_c(), i = (int)(it->val - cy_e); pre_cyc[c][i] = clampi_(cy_e[i], 0, 7);
    if (!pre_cyc[c][i]) for (int t = i + 1; t < 6; t++) pre_cyc[c][t] = 0;               /* End ends the list */
    cyc_pos[c] = 0;
}
__attribute__((section(".rodata.g80_presets"))) static item it_cy[] = {
#define CY_ROW(n, i) {n, IT_CHOICE, 0, IC_LAYERS, &cy_e[i], CYC_CH, 8, 0,0,0,0, cy_changed, 0, "A preset, Off (back to what you had before the presets) or End (the cycle starts again at step 1)", inf_cy},
 CY_ROW("Step 1", 0) CY_ROW("Step 2", 1) CY_ROW("Step 3", 2) CY_ROW("Step 4", 3) CY_ROW("Step 5", 4) CY_ROW("Step 6", 5)
};
#define PE_PG(t) {t, IC_LAYERS, it_pe, (int)N(it_pe), 0, "Capture, then choose with the switches what this preset applies"}
static const page pg_pre[NPRE] = { PE_PG("Preset 1"), PE_PG("Preset 2"), PE_PG("Preset 3"), PE_PG("Preset 4"), PE_PG("Preset 5"), PE_PG("Preset 6") };
static const page pg_cy[2] = { {"Cycle A", IC_TOUCH_APP, it_cy, (int)N(it_cy), 0, "Steps of the Cycle A button"}, {"Cycle B", IC_TOUCH_APP, it_cy, (int)N(it_cy), 0, "Steps of the Cycle B button"} };
const page pg_presets = {"Presets", IC_LAYERS, it_ps, (int)N(it_ps), 0, "Saved looks for the NOVA Fn buttons. Not while recording"};
const char *pre_inf(item *it) { (void)it; static char b[24]; int n = 0; for (int i = 0; i < NPRE; i++) n += pre[i].has; b[0] = 0; fmt_int(b, n); s_cat(b, tr(" of 6 set")); return b; }
#endif
