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
 * LUTs and films are held by name (the list depends on the card). Names: NOVA.CFG lines presetN_name=... (PC).
 * 30 Dec (owner): rows Smooth ISO, Detail, 4K bitrate, Tone and mixer, Frame guide; presets on the mode dial (C1, C2,
 * Creative Movie, all other positions): turning the dial there recalls the preset (None: back to the base); hand changes
 * last until the dial moves (memory g80-dial-presets-design). */
#include "feat.h"
#include "menu.h"
#include "g9menu.h"
#include "i18n.h"
#include "natmenu.h"
#ifdef NOVA_G80
#include "presets.h"
#include "opengate.h"
#define N(a) (sizeof(a) / sizeof((a)[0]))
extern int va_lut, sh_ang, sh_ai; void va_changed(void); int p_recording(void);
extern u32 sh_a10_of(int i); extern char *sh_fmt_angle(char *p, u32 a10);
const page *menu_top_page(void);
extern int film_wb_on, wb_shift_ab, wb_shift_gm, og_menu, og_area, k4_full, af_vs; void af_vs_apply(void); int k4_poll(void);
extern int sg_menu_on, sg_ec_wheel, sg_aspeed, sg_glide; int p_creative_video(void); u32 p_keyw(int i);
int g9_cam_set(int what, u32 v); int g9_cam_get(int what); const char *pg_label(int w, int v); int det_norm(int v);

enum { P_LUT = 1, P_FILM = 2, P_STR = 4, P_VA = 8, P_EO = 16, P_SH = 32, P_LOOK = 63,
       P_PS = 64, P_CWB = 128, P_NWB = 256, P_RQ = 512, P_VQ = 1024, P_GATE = 2048, P_AF = 4096,   /* 30 Dec: phase 2 (camera) + 3 (recording) */
       P_SISO = 8192, P_DET = 16384, P_BR = 32768, P_TONE = 65536, P_GUIDE = 131072, P_FHD = 262144, P_ALL = 524287, P_NROW = 19 };   /* 30 Dec: dial presets rows; 1 Jan: FHD (Standard / Oversampled) */
#define P_NINT 50
typedef signed char i8;
typedef struct { int on, hz, rq; i8 has, str, eo[3], sscan, shang, shai, ps, cwb, nwb[3], vq, og, oga, afvs, siso[4], tex, br, guide, fhd, tone[22]; char lut[20], va[20], film[24]; } pset;   /* 30 Dec: small fields as bytes (RAM); NOVA.CFG order in put_set */
static int *const TONE_V[22] = { &cfg.t_contrast, &cfg.t_shadows, &cfg.t_highlights, &cfg.t_black, &cfg.t_white, &cfg.t_mid,
    &cfg.cm_s0, &cfg.cm_s1, &cfg.cm_s2, &cfg.cm_s3, &cfg.cm_s4, &cfg.cm_s5, &cfg.cm_s6, &cfg.cm_s7,
    &cfg.cm_h0, &cfg.cm_h1, &cfg.cm_h2, &cfg.cm_h3, &cfg.cm_h4, &cfg.cm_h5, &cfg.cm_h6, &cfg.cm_h7 };
static int *const SISO_V[4] = { &sg_menu_on, &sg_ec_wheel, &sg_aspeed, &sg_glide };
int pre_dial[4];                              /* mode dial: C1, C2, Creative Movie, all other positions: 0 None, 1..NPRE */
#define HI __attribute__((section(".g80hi")))        /* 30 Dec: out of the image (NOLOAD, not zeroed: pre_reset at start) */
static pset pre[NPRE] HI, pbase HI, papplied HI;
static char pname[NPRE][25];
int pre_act;                                  /* 0 none, else the active preset 1..NPRE */
static int papplied_ok;                       /* papplied holds the state right after the last recall (0: take it now) */
int pre_cyc[2][6];                            /* per step: 0 End, 1..NPRE a preset, 7 Off */
static int cyc_pos[2];                        /* last step + 1, 0 = not started */
static volatile int pre_req;                  /* from the key / UI task: 1..NPRE preset, NPRE+1 / +2 cycle A / B */
static const pset *late_s; static int late_m, late_rq; static u32 late_t, settle_t;   /* Rec Quality first (UI task), then Hidden quality / gate */
static int rq_item(void) { static int i = -2; if (i == -2) i = nm_find(0x008); return i; }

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
    d->ps = g9_cam_get(0); d->cwb = g9_cam_get(1); d->nwb[0] = film_wb_on; d->nwb[1] = wb_shift_ab; d->nwb[2] = wb_shift_gm;
    d->rq = rq_item() >= 0 ? nm_get(rq_item()) : -1; d->vq = cfg.vq; d->og = og_menu; d->oga = og_area; d->afvs = af_vs;
    for (int i = 0; i < 4; i++) d->siso[i] = (i8)*SISO_V[i];
    for (int i = 0; i < 22; i++) d->tone[i] = (i8)*TONE_V[i];
    d->tex = (i8)det_norm(cfg.texture); d->br = cfg.br4k; d->guide = cfg.guides; d->fhd = (i8)osf_on;
}
static int same_c(const i8 *a, const i8 *b, int n) { for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static int same(const pset *a, const pset *b, int m)
{
    if ((m & P_LUT) && !eqn(a->lut, b->lut, 20)) return 0;
    if ((m & P_FILM) && !eqn(a->film, b->film, 24)) return 0;
    if ((m & P_STR) && a->str != b->str) return 0;
    if ((m & P_VA) && !eqn(a->va, b->va, 20)) return 0;
    if ((m & P_EO) && (a->eo[0] != b->eo[0] || a->eo[1] != b->eo[1] || a->eo[2] != b->eo[2])) return 0;
    if ((m & P_SH) && (a->sscan != b->sscan || (a->sscan && (a->shang != b->shang || (a->shang ? a->shai != b->shai : a->hz != b->hz))))) return 0;
    if ((m & P_PS) && a->ps != b->ps) return 0;
    if ((m & P_CWB) && a->cwb != b->cwb) return 0;
    if ((m & P_NWB) && (a->nwb[0] != b->nwb[0] || a->nwb[1] != b->nwb[1] || a->nwb[2] != b->nwb[2])) return 0;
    if ((m & P_RQ) && a->rq != b->rq) return 0;
    if ((m & P_VQ) && a->vq != b->vq) return 0;
    if ((m & P_GATE) && (a->og != b->og || a->oga != b->oga)) return 0;
    if ((m & P_AF) && a->afvs != b->afvs) return 0;
    if ((m & P_SISO) && !same_c(a->siso, b->siso, 4)) return 0;
    if ((m & P_DET) && a->tex != b->tex) return 0;
    if ((m & P_BR) && a->br != b->br) return 0;
    if ((m & P_TONE) && !same_c(a->tone, b->tone, 22)) return 0;
    if ((m & P_GUIDE) && a->guide != b->guide) return 0;
    if ((m & P_FHD) && a->fhd != b->fhd) return 0;
    return 1;
}
__attribute__((section(".rodata.g80_presets"))) static item eo_it = { "", IT_INT, 0, 0, &cfg.g9_eo_multi, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };   /* g9p_ae_changed: an offset row, no toast */
static void apply_late(const pset *s, int m)                   /* after Rec Quality: Hidden quality, then the gate (it follows the quality) */
{
    int v = 0;
    if ((m & P_VQ) && cfg.vq != s->vq) { cfg.vq = s->vq; v = 1; }
    if ((m & P_GATE) && (og_menu != s->og || og_area != s->oga)) {
        int g = s->og < 0 || s->og > 3 ? 0 : s->og; og_menu = g; og_area = s->oga < 0 || s->oga >= OG_AREAS ? 0 : s->oga;
        k4_full = g == 3; cfg.open_gate = g == 3 ? 0 : g; k4_poll(); v = 2; }               /* as the Open Gate row (pages.c) */
    if (v) { feat_apply_video(); if (v == 2) k4_poll(); }
    if (m & P_FHD) osf_on = s->fhd == 1;                       /* 1 Jan: FHD Standard / Oversampled; osf_poll (feat_tick) puts it in or out */
    settle_t = p_ticks() | 1;
}
static int want[3] = { -1, -1, -1 }, want_k;          /* camera rows of the last recall: checked once they settle */
static int cam_miss;                                           /* bits 1 Photo Style, 2 WB, 4 Rec Quality: refused now (mode, Rec Format) */
static int pre_part;                                           /* the active preset is only partly applied: hollow PRE tag */
static char *name_of(char *p, int k); static void note(const char *m, u32 ms);
static void part_note(int k, int bits)                         /* "Preset 3: Photo Style, WB not in this mode" */
{
    static const char *const NM[3] = { "Photo Style", "WB", "Rec Quality" };
    char m[160], *q = m; m[0] = 0; q = name_of(q, k); q = s_cat(q, ": "); int n = 0;
    for (int i = 0; i < 3; i++) if (bits & (1 << i)) { if (n++) q = s_cat(q, ", "); q = s_cat(q, tr(NM[i])); }
    s_cat(q, tr(" not in this mode")); note(m, 3500); pre_part = 1;
}
static const char *apply(const pset *s, int m)                 /* the rows m of s; returns a LUT / film name not on this card */
{
    const char *miss = 0; int lk = 0; cam_miss = 0;
    if (late_s) { apply_late(late_s, late_m); late_s = 0; }   /* a waiting gate of the call before */
    if (m & P_FILM) { int f = film_find(s->film); if (f < 0) miss = s->film; else if (f != cfg.look) { feat_film_loading(); cfg.look = f; lk = 1; } }
    if ((m & P_STR) && cfg.look_strength != s->str) { cfg.look_strength = s->str; lk = 1; }
    if (m & P_LUT) { int f = lut_find(s->lut); if (f < 0) miss = s->lut; else if (f != cfg.lut) { feat_lut_select(f); lk = 0; } }   /* applies the look too */
    if ((m & P_NWB) && (film_wb_on != s->nwb[0] || wb_shift_ab != s->nwb[1] || wb_shift_gm != s->nwb[2])) {
        film_wb_on = s->nwb[0] ? 1 : 0; wb_shift_ab = s->nwb[1]; wb_shift_gm = s->nwb[2]; lk = 1; }
    if ((m & P_DET) && cfg.texture != s->tex) { cfg.texture = det_norm(s->tex); lk = 1; }   /* the Sharpening and Noise reduction rows follow cfg.texture */
    if (m & P_TONE) for (int i = 0; i < 22; i++) if (*TONE_V[i] != s->tone[i]) { *TONE_V[i] = s->tone[i]; lk = 1; }
    if (lk) feat_apply_look();
    if (m & P_SISO) for (int i = 0; i < 4; i++) *SISO_V[i] = s->siso[i];   /* read by the exposure task each frame */
    if (m & P_GUIDE) cfg.guides = s->guide < 0 || s->guide > 9 ? 0 : s->guide;
    if ((m & P_BR) && cfg.br4k != s->br) { cfg.br4k = s->br < 0 || s->br > 1 ? 0 : s->br; feat_apply_video(); }   /* never while recording: pre_go refuses */
    if (m & P_VA) { int f = lut_find(s->va); if (f < 0) miss = s->va; else if (f != va_lut) { va_lut = f; va_changed(); } }
    if ((m & P_EO) && (cfg.g9_eo_multi != s->eo[0] || cfg.g9_eo_centre != s->eo[1] || cfg.g9_eo_spot != s->eo[2])) {
        cfg.g9_eo_multi = s->eo[0]; cfg.g9_eo_centre = s->eo[1]; cfg.g9_eo_spot = s->eo[2]; g9p_ae_changed(&eo_it); }
    if ((m & P_SH) && (cfg.sscan != s->sscan || cfg.sscan_hz != s->hz || sh_ang != s->shang || sh_ai != s->shai)) {
        cfg.sscan = s->sscan; cfg.sscan_hz = s->hz; sh_ang = s->shang; sh_ai = s->shai; feat_apply_sscan(); }
    if ((m & P_PS) && g9_cam_get(0) != s->ps && g9_cam_set(0, (u32)s->ps) < 0) cam_miss |= 1;   /* the camera's Photo Style / WB: UI task, as the Fn functions */
    if ((m & P_CWB) && g9_cam_get(1) != s->cwb && g9_cam_set(1, (u32)s->cwb) < 0) cam_miss |= 2;
    if ((m & P_AF) && af_vs != s->afvs) { af_vs = s->afvs < 0 || s->afvs > 5 ? 2 : s->afvs; af_vs_apply(); }
    late_rq = -1;
    if ((m & P_RQ) && s->rq >= 0 && rq_item() >= 0 && nm_get(rq_item()) != s->rq) {
        if (nm_set_xfmt(rq_item(), (u16)s->rq) < 0) cam_miss |= 4; else late_rq = s->rq; }   /* 31 Dec (#14): AVCHD <-> MP4 too */
    if (m & (P_VQ | P_GATE | P_FHD)) { if (late_rq >= 0) { late_s = s; late_m = m; late_t = p_ticks(); } else apply_late(s, m); }
    settle_t = p_ticks() | 1;
    return miss;
}

/* ---- texts */
static const char *const CYC_CH[8] = { "End", "Preset 1", "Preset 2", "Preset 3", "Preset 4", "Preset 5", "Preset 6", "Off" };
static const char *const DIAL_CH[NPRE + 1] = { "None", "Preset 1", "Preset 2", "Preset 3", "Preset 4", "Preset 5", "Preset 6" };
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
static const char *const PSN[10] = { "Style: Standard", "Style: Vivid", "Style: Natural", "Style: Monochrome", "Style: L.Monochrome", "Style: Scenery",
    "Style: Portrait", "Style: Custom", "Style: Cinelike D", "Style: Cinelike V" };
static const char *const WBN[11] = { "WB: AWB", "WB: Daylight", "WB: Cloudy", "WB: Shade", "WB: Incandescent", "WB: Flash", "WB: White set 1",
    "WB: White set 2", "WB: White set 3", "WB: White set 4", "WB: Colour temp." };
static const u8 WBC[11] = { 0x00, 0x01, 0x02, 0x0c, 0x03, 0x05, 0x08, 0x09, 0x0a, 0x0b, 0x0d };   /* g9_fnx.c WB_CODE */
static char *num_txt(char *p, const char *k, int v) { p = s_cat(p, k); *p++ = ' '; *p = 0; p += fmt_int(p, v); return p; }
static char *sh2_txt(char *p, const char *k, int v) { if (!v) return p; p = s_cat(p, k); if (v > 0) { *p++ = '+'; *p = 0; } p += fmt_int(p, v); return p; }
static char *row_txt(char *p, const pset *s, int r)            /* the captured value of row r (0 LUT .. 17 Frame guide) */
{
    switch (r) {
    case 13: return s_cat(p, tr(pg_label(3, s->siso[0])));
    case 14: p = s_cat(p, tr(pg_label(4, s->tex))); p = s_cat(p, " / "); return s_cat(p, tr(pg_label(7, s->tex)));   /* "Off / Lowest" */
    case 15: return s_cat(p, tr(pg_label(5, s->br)));
    case 16: { int a = 0; for (int i = 0; i < 22; i++) a |= s->tone[i]; return s_cat(p, tr(a ? "Adjusted" : "Neutral")); }
    case 17: return s_cat(p, tr(pg_label(6, s->guide)));
    case 18: return s_cat(p, tr(pg_label(8, s->fhd)));
    case 6: return s->ps >= 0 && s->ps < 10 ? s_cat(p, tr(PSN[s->ps])) : num_txt(p, tr("Photo Style"), s->ps);
    case 7: for (int i = 0; i < 11; i++) if (WBC[i] == s->cwb) return s_cat(p, tr(WBN[i])); return num_txt(p, "WB", s->cwb);
    case 8: p = s_cat(p, tr("Film WB")); *p++ = ' '; *p = 0; p = s_cat(p, tr(s->nwb[0] ? "On" : "Off"));
            p = sh2_txt(p, " A/B ", s->nwb[1]); return sh2_txt(p, " G/M ", s->nwb[2]);
    case 9: { const nm_value *v = rq_item() >= 0 && s->rq >= 0 ? nm_value_info(rq_item(), (u16)s->rq) : 0;
              if (v && v->text) return s_cat(p, v->text); return num_txt(p, tr("Rec Quality"), s->rq); }
    case 10: return s_cat(p, tr(pg_label(0, s->vq)));
    case 11: p = s_cat(p, tr(pg_label(1, s->og))); if (s->og == 1 || s->og == 2) { extern const char *const og_area_name[4]; p = s_cat(p, " \xc2\xb7 "); p = s_cat(p, tr(og_area_name[s->oga < 0 || s->oga >= OG_AREAS ? 0 : s->oga])); } return p;
    case 12: return s_cat(p, tr(pg_label(2, s->afvs)));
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
        else if (r == 10) p = s_cat(p, tr("Hidden ")); else if (r == 11) p = s_cat(p, tr("Gate ")); else if (r == 12) p = s_cat(p, tr("AF "));
        else if (r == 13) p = s_cat(p, tr("Smooth ISO ")); else if (r == 14) { p = s_cat(p, tr("Sharpening / NR")); p = s_cat(p, ": "); } else if (r == 15) p = s_cat(p, tr("4K "));
        else if (r == 16) p = s_cat(p, tr("Tone ")); else if (r == 17) p = s_cat(p, tr("Guide ")); else if (r == 18) p = s_cat(p, "FHD ");
        p = row_txt(p, s, r);
    }
    return p;
}

/* ---- recall */
static void note(const char *m, u32 ms) { feat_note(m, ms); }
/* 31 Dec (issue #14): the dial preset fires 400 ms after the dial settles, when the camera has already loaded C1 / C2's own
 * set: the base took C1's Photo Style / WB / Rec Quality (V-Log stayed in P). cam_snap holds the camera rows seen while
 * the dial stood still with no preset active; only the dial's base capture uses them (cam_snap_ok 2). */
static int cam_snap[3], cam_snap_ok;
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
    if (!pre_act) { cap(&pbase); if (cam_snap_ok == 2) { pbase.ps = cam_snap[0]; pbase.cwb = cam_snap[1]; pbase.rq = cam_snap[2]; } }
    else if (pre_act != k) apply(&pbase, pre[pre_act - 1].on & ~s->on);   /* the old preset's rows the new one leaves alone */
    const char *miss = apply(s, s->on);
    pre_act = k; cap(&papplied); papplied_ok = 1;
    p = name_of(p, k);
    if (miss) { p = s_cat(p, ": "); p = s_cat(p, miss); s_cat(p, tr(" not on this card")); note(b, 3500); return; }
    pre_part = 0;
    if (cam_miss) { part_note(k, cam_miss); return; }
    want_k = k; want[0] = s->on & P_PS ? s->ps : -1; want[1] = s->on & P_CWB ? s->cwb : -1; want[2] = s->on & P_RQ ? s->rq : -1;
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

/* ---- mode dial (30 Dec, camera-measured with RAM snapshots): byte 2 of the key task's switch word 14 (fw.c p_keyw) is the
 * dial position: 0x0b P, 0x10 A, 0x11 S, 0x12 M, 0x0d Creative Movie, 0x17 C1, 0x18 C2, 0x13 SCN, 0x09 iA. C1 / C2 count
 * by the dial, whatever mode their custom set holds (a C1 with Creative Video M is C1). */
#ifndef DIAL_PROBE
#define DIAL_PROBE 0
#endif
static int dial_pos(void)                                      /* 0 C1, 1 C2, 2 Creative Movie, 3 any other position */
{
    u32 b = (p_keyw(14) >> 16) & 0xffu;
    return b == 0x17 ? 0 : b == 0x18 ? 1 : b == 0x0d ? 2 : 3;
}
#if DIAL_PROBE
static char *hex8(char *p, u32 v) { for (int i = 7; i >= 0; i--) { int d = (int)((v >> (4 * i)) & 15); *p++ = (char)(d < 10 ? '0' + d : 'a' + d - 10); } *p = 0; return p; }
/* 30 Dec probe 2: the switch words did not hold the dial position. Every 2 s (not in a menu, not recording, 60 times)
 * the recording-mode struct S2 (D_MODE - 0x348, 0x1000 B), the settings mirror (0x1000 B), the capability record
 * (0x100 B) and the key words (0x54 B) go to a:\DMnnA/B/C/D.BIN, with the tick in DMnnT.TXT: diffed on the PC. */
#define DP_DMODE 0x01f5d410u
#define DP_SBASE 0x01f600c8u
#define DP_CAP   0x01f56a58u
static int dp_n; static u32 dp_t;
static void dp_file(char k, u32 src, u32 len) { char f[16] = "a:\\DM00A.BIN"; f[5] = (char)('0' + dp_n / 10); f[6] = (char)('0' + dp_n % 10); f[7] = k; p_file_write(f, (const void *)src, len); }
static void dial_probe(void)
{
    u32 now = p_ticks();
    if (dp_n >= 60 || now - dp_t < 2000u || p_recording() || menu_is_open()) return;
    dp_t = now; char t[40], *q = t; q += fmt_int(q, (int)now); q = s_cat(q, " cv="); q += fmt_int(q, p_creative_video()); *q++ = '\n'; *q = 0;
    { char f[16] = "a:\\DM00T.TXT"; f[5] = (char)('0' + dp_n / 10); f[6] = (char)('0' + dp_n % 10); p_file_write(f, t, (u32)(q - t)); }
    dp_file('A', DP_DMODE - 0x348u, 0x1000); dp_file('B', DP_SBASE, 0x1000); dp_file('C', DP_CAP, 0x100); dp_file('D', ((0x202abau << 4) | 4u), 0x54);
    feat_note("DM", 500); dp_n++;
}
#endif
static int dial_cur = -1;                                      /* the dial position last handled */
static int dial_busy(void) { return (pre_dial[0] | pre_dial[1] | pre_dial[2] | pre_dial[3]) && dial_pos() != dial_cur; }
static void dial_tick(void)
{
#define cur dial_cur
    static int seen = -1; static u32 seen_t, t0;
    u32 now = p_ticks(); if (!t0) t0 = now | 1;
#if DIAL_PROBE
    if (now - t0 > 3000u) dial_probe();
#endif
    int d = dial_pos(); if (d != seen) { seen = d; seen_t = now; }
    if (!(pre_dial[0] | pre_dial[1] | pre_dial[2] | pre_dial[3])) { cur = d; return; }   /* not in use */
    if (d >= 2 && d == cur && d == seen && now - seen_t >= 400u && !pre_act && !p_recording()) {   /* still dial (not C1 / C2), no preset: the base's camera rows */
        cam_snap[0] = g9_cam_get(0); cam_snap[1] = g9_cam_get(1); cam_snap[2] = rq_item() >= 0 ? nm_get(rq_item()) : -1; cam_snap_ok = 1; }
    if (d == cur || now - seen_t < 400u || now - t0 < 3000u || p_recording() || menu_is_open()) return;   /* settled, after start-up, after a recording, menu closed */
    cur = d; int k = pre_dial[d]; if (cam_snap_ok) cam_snap_ok = 2;   /* 2: this dial move may use the snapshot */
    if (k) pre_go(k, 0); else if (pre_act) pre_go(0, 0);      /* None: back to the base */
    cam_snap_ok = 0;                                          /* only for the move just handled */
#undef cur
}
void pre_tick(void)                                           /* NOVA's task, slow loop */
{
    int r = pre_req; if (r) { pre_req = 0; if (r <= NPRE) pre_go(r, 1); else cyc_go(r - NPRE - 1); }
    if (!late_s && !settle_t) dial_tick();
    if (late_s && (nm_get(rq_item()) == late_rq || p_ticks() - late_t > 2000u)) { const pset *q = late_s; late_s = 0; apply_late(q, late_m); }
    if (late_s || (settle_t && p_ticks() - settle_t < 2500u)) return;   /* camera rows land on the UI task: compare after they settle */
    if (settle_t) { settle_t = 0; papplied_ok = 0;
        if (want_k && want_k == pre_act) {                                  /* the camera took its rows? (it refuses some in iA, fixed-style modes ...) */
            int bad = 0;
            if (want[0] >= 0 && g9_cam_get(0) != want[0]) bad |= 1;
            if (want[1] >= 0 && g9_cam_get(1) != want[1]) bad |= 2;
            if (want[2] >= 0 && rq_item() >= 0 && nm_get(rq_item()) != want[2]) bad |= 4;
            if (bad) part_note(want_k, bad);
        }
        want_k = 0; }
    if (!pre_act) return;
    if (dial_busy()) return;                                  /* 31 Dec (issue #14): the dial moved, the camera swaps its set: not a hand change */
    if (pre_act > NPRE || !pre[pre_act - 1].has) { pre_act = 0; return; }
    pset cur; cap(&cur);
    if (!papplied_ok) { papplied = cur; papplied_ok = 1; return; }           /* after power-on: the state as restored */
    if (!same(&cur, &papplied, pre[pre_act - 1].on)) { pre_act = 0; papplied_ok = 0; pre_part = 0; }   /* changed by hand: the preset ends */
}
int pre_tag(char *b)                                          /* the PRE row of the tag column */
{
    b[0] = 0; if (!cfg.hud || !pre_act) return 0;
    name_of(b, pre_act); return pre_part ? 2 : 1;                 /* 2: partly applied (hollow tag, as EXPO / VIEW) */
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
    char k[12] = "pre?"; k[3] = slot; int v[P_NINT] = { s->has, s->on, s->str, s->eo[0], s->eo[1], s->eo[2], s->sscan, s->hz, s->shang, s->shai,
        s->ps, s->cwb, s->nwb[0], s->nwb[1], s->nwb[2], s->rq, s->vq, s->og, s->oga, s->afvs,
        s->siso[0], s->siso[1], s->siso[2], s->siso[3], s->tex, s->br, s->guide };
    for (int i = 0; i < 22; i++) v[27 + i] = s->tone[i];   /* ints 27..48 */
    v[49] = s->fhd;                                        /* 1 Jan: FHD, after the tone values (older lines end at 48) */
    if (p > lim) return p;
    p = put_ints(p, k, v, P_NINT);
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
    if ((pre_dial[0] | pre_dial[1] | pre_dial[2] | pre_dial[3]) && p < lim) p = put_ints(p, "predial", pre_dial, 4);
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
    if (keq(l, kl, "predial")) { int t[4] = {0}; get_ints(v, t, 4); for (int i = 0; i < 4; i++) pre_dial[i] = clampi_(t[i], 0, NPRE); return; }
    if (keq(l, kl, "precycA") || keq(l, kl, "precycB")) { int c = l[6] == 'B', t[6] = {0}; get_ints(v, t, 6);
        for (int i = 0; i < 6; i++) pre_cyc[c][i] = clampi_(t[i], 0, 7); return; }
    if (kl == 12 && l[3] == 's' && l[6] >= '1' && l[6] < '1' + NPRE && keq(l + 7, 5, "_name")) { get_str(pname[l[6] - '1'], v, 25); return; }
    pset *s = l[3] == 'b' ? &pbase : l[3] >= '1' && l[3] < '1' + NPRE ? &pre[l[3] - '1'] : 0;
    if (!s) return;
    const char *sf = l + 4; int sl = kl - 4;
    if (!sl) { int t[P_NINT] = {0}; t[15] = -1; t[16] = 0; t[19] = 2; t[23] = 2; int n = get_ints(v, t, P_NINT);   /* t[23] Manual transition time 1 s */
        s->has = t[0] ? 1 : 0; s->on = t[1] & P_ALL; s->str = clampi_(t[2], 0, 100);
        for (int i = 0; i < 3; i++) s->eo[i] = clampi_(t[3 + i], -6, 6);
        s->sscan = t[6] ? 1 : 0; s->hz = t[7]; s->shang = t[8] ? 1 : 0; s->shai = clampi_(t[9], 0, 5);
        if (n <= 10) s->on &= P_LOOK;                                           /* a phase 1 line: the new rows off */
        s->ps = t[10]; s->cwb = t[11]; s->nwb[0] = t[12] ? 1 : 0; s->nwb[1] = clampi_(t[13], -12, 12); s->nwb[2] = clampi_(t[14], -12, 12);
        s->rq = t[15]; s->vq = clampi_(t[16], 0, 8); s->og = clampi_(t[17], 0, 3); s->oga = clampi_(t[18], 0, OG_AREAS - 1); s->afvs = clampi_(t[19], 0, 5);
        s->siso[0] = clampi_(t[20], 0, 2); s->siso[1] = clampi_(t[21], 0, 2); s->siso[2] = clampi_(t[22], 0, 3); s->siso[3] = clampi_(t[23], 0, 5);   /* a line before 30 Dec: rows 13.. stay off (on & bits) */
        s->tex = (i8)det_norm(t[24]);   /* a line before 31 Dec holds the Detail row 0..4 */ s->br = clampi_(t[25], 0, 1); s->guide = clampi_(t[26], 0, 9);
        for (int i = 0; i < 22; i++) { int lo = i == 3 || i == 4 ? 0 : i < 6 ? -50 : i < 14 ? -100 : -24, hi = i == 3 || i == 4 ? 30 : i < 6 ? 50 : i < 14 ? 100 : 24;
            s->tone[i] = (i8)clampi_(t[27 + i], lo, hi); }
        s->fhd = t[49] == 1; }
    else if (keq(sf, sl, ".lut")) get_str(s->lut, v, 20);
    else if (keq(sf, sl, ".va")) get_str(s->va, v, 20);
    else if (keq(sf, sl, ".film")) get_str(s->film, v, 24);
}
void pre_reset(void)
{
    for (int i = 0; i < NPRE; i++) { pset z = {0}; pre[i] = z; pname[i][0] = 0; }
    { pset z = {0}; pbase = z; papplied = z; }
    for (int c = 0; c < 2; c++) for (int i = 0; i < 6; i++) pre_cyc[c][i] = 0;
    pre_act = 0; papplied_ok = 0; cyc_pos[0] = cyc_pos[1] = 0;
    for (int i = 0; i < 4; i++) pre_dial[i] = 0;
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
    cap(s); s->has = 1; if (first) s->on = P_LOOK | P_TONE;   /* first capture: Look rows on, Camera / Recording off (agreed spec) */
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
 {"Capture current settings", IT_ACTION, 0, IC_SAVE, 0, 0,0, 0,0,0,0, act_cap, 0, "Stores the look, camera and recording settings below as they are set now. The switches say which of them the preset applies. A first capture switches on the Look rows only", 0},
 {"Look", IT_HEADER, 0, -1, 0,0,0,0,0,0,0,0,0,0,0},
 {"LUT", IT_TOGGLE, 0, IC_LAYERS, &pe_sw[0], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the Live LUT shown here. Off: it leaves the LUT as it is", inf_sw},
 {"Film", IT_TOGGLE, 0, IC_LAYERS, &pe_sw[1], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset loads the film shown here. Off: it leaves the film as it is", inf_sw},
 {"Strength", IT_TOGGLE, 0, IC_LAYERS, &pe_sw[2], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the film strength shown here", inf_sw},
 {"View Assist", IT_TOGGLE, 0, IC_MONITOR, &pe_sw[3], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the View Assist LUT shown here (Off = View Assist off)", inf_sw},
 {"Exposure offset", IT_TOGGLE, 0, IC_EXPOSURE, &pe_sw[4], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the exposure offset of all three metering modes (shown: multi metering)", inf_sw},
 {"Shutter", IT_TOGGLE, 0, IC_SHUTTER_SPEED, &pe_sw[5], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the shutter mode shown here (camera, angle or Synchro Scan)", inf_sw},
 {"Tone and mixer", IT_TOGGLE, 0, IC_SHOW_CHART, &pe_sw[16], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets every Tone tuner and Colour mixer value as captured", inf_sw},
 {"Smooth ISO", IT_TOGGLE, 0, IC_EXPOSURE, &pe_sw[13], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets Smooth ISO, the EC wheel and both transition speeds as captured. Smooth ISO acts in Creative Video M only", inf_sw},
 {"Camera", IT_HEADER, 0, -1, 0,0,0,0,0,0,0,0,0,0,0},
 {"Photo Style", IT_TOGGLE, 0, IC_STYLE, &pe_sw[6], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the camera's Photo Style shown here (refused in modes with a fixed style)", inf_sw},
 {"White balance", IT_TOGGLE, 0, IC_WB_SUNNY, &pe_sw[7], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the camera's white balance mode shown here (P, A, S and M only). The colour temperature value and the camera's own fine shift are not stored", inf_sw},
 {"NOVA WB shift", IT_TOGGLE, 0, IC_TUNE, &pe_sw[8], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets Film WB and NOVA's A/B and G/M shift shown here", inf_sw},
 {"Recording", IT_HEADER, 0, -1, 0,0,0,0,0,0,0,0,0,0,0},
 {"Rec Quality", IT_TOGGLE, 0, IC_MOVIE, &pe_sw[9], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the camera's Rec Quality shown here. An AVCHD quality switches the Rec Format to AVCHD, an MP4 quality to MP4. Refused if the frame rate system does not have it", inf_sw},
 {"Hidden quality", IT_TOGGLE, 0, IC_MOVIE_FILTER, &pe_sw[10], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets NOVA's Hidden quality shown here", inf_sw},
 {"Open Gate", IT_TOGGLE, 0, IC_ASPECT_RATIO, &pe_sw[11], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets Open Gate and Image Area as shown here. Applied after Rec Quality", inf_sw},
 {"FHD", IT_TOGGLE, 0, IC_MOVIE_FILTER, &pe_sw[18], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the FHD row (Standard or Oversampled) as shown here. Applied after Rec Quality", inf_sw},
 {"AF speed (video)", IT_TOGGLE, 0, IC_CENTER_FOCUS_STRONG, &pe_sw[12], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the video AF speed shown here", inf_sw},
 {"Sharpening / NR", IT_TOGGLE, 0, IC_SCIENCE, &pe_sw[14], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets Sharpening and Noise reduction as shown here", inf_sw},
 {"4K bitrate", IT_TOGGLE, 0, IC_SPEED, &pe_sw[15], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the 4K bitrate shown here", inf_sw},
 {"Frame guide", IT_TOGGLE, 0, IC_CROP_FREE, &pe_sw[17], 0,0, 0,0,0,0, sw_changed, 0, "On: the preset sets the frame guide shown here", inf_sw},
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
 {"Mode dial", IT_HEADER, 0, -1, 0,0,0,0,0,0,0,0,0,0,0},
#define DL_ROW(n, i, h) {n, IT_CHOICE, 0, IC_LAYERS, &pre_dial[i], DIAL_CH, NPRE + 1, 0,0,0,0, 0, 0, h, 0},
 DL_ROW("C1", 0, "Turning the mode dial to this position recalls the preset. Changes by hand last until the dial moves. None: back to the settings from before the presets")
 DL_ROW("C2", 1, "Turning the mode dial to this position recalls the preset. Changes by hand last until the dial moves. None: back to the settings from before the presets")
 DL_ROW("Creative Video", 2, "Turning the mode dial to this position recalls the preset. Changes by hand last until the dial moves. None: back to the settings from before the presets")
 DL_ROW("All other positions", 3, "Turning the mode dial to this position recalls the preset. Changes by hand last until the dial moves. None: back to the settings from before the presets")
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
const page pg_presets = {"Presets", IC_LAYERS, it_ps, (int)N(it_ps), 0, "Saved settings for the NOVA Fn buttons and the mode dial. Not while recording"};
const char *pre_inf(item *it) { (void)it; static char b[24]; int n = 0; for (int i = 0; i < NPRE; i++) n += pre[i].has; b[0] = 0; fmt_int(b, n); s_cat(b, tr(" of 6 set")); return b; }
#endif
