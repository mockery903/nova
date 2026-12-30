/* model_ui.c -- per-model menu policy (owner rule, 12 Dec 2026): on a model where a feature does not work, its row is
 * hidden (FL_MHIDE, confirmed incompatible only); where it is ported but not yet verified on that model's hardware, the row carries an "UNTESTED" tag
 * (FL_UNTESTED); where it can be ported but is not yet, the row is greyed with "SOON" (FL_RESEARCH). The menu tables stay shared by every model: the flags are set once at menu start, by label. */
#include "menu.h"

#ifdef NOVA_G80
static const char *const HIDE[] = {                                        /* confirmed incompatible only (owner rule) */
    "Cinelike D / V in Photo Style",
    /* "4K bitrate (experimental)": shown since 30 Dec (G80: Camera / 120 Mbps, camera-tested on open gate) */
    "4K 24p full width",                                                      /* 19 Dec: not needed; native G80 4K 24p already has the 30p field of view (measured, G80-STATUS) */
    "Min. shutter speed",                                                     /* owner 22 Dec: the G80 has its own Min. Shtr Speed (Rec menu); NOVA's table patch was ignored */
    "Auto level control off",                                                 /* owner 22 Dec: the G80 has its own Mic Level Adj. / Limiter (F3 tone test: NOVA's byte changed nothing) */
    "Camera menu theme",                                                      /* owner 23 Dec: hidden; its 120 KiB image pool has no free RAM home on the G80 (pool built at 16 bytes, mkg80.py) */
    "Save / restore camera settings",                                         /* owner 24 Dec: hidden (was SOON); settings block in flash not mapped */
    "Check file", "Delete file",                                              /* act on the saved settings file: need Save / restore first */
    "Ultraviolet",                                                            /* owner 18 Dec: novelty look, hidden on the G80 */                                          /* the G80 has Cinelike D / V built in; NOVA's pointer rewrite range covers G80 firmware data */
};
static const char *const KEEP_EXP[] = {                                    /* owner 24 Dec: EXPERIMENTAL stays only on rows that patch recording; NEW badges and other EXPERIMENTAL tags dropped on the G80 */
    "4K bitrate (experimental)", "4K bitrate",                                /* patches recording (30 Dec: G80 row named "4K bitrate", tested; the EXPERIMENTAL tag stays by the 24 Dec rule) */
    "Hidden quality",                                                         /* owner 24 Dec: Remove 29:59 limit, Open Gate, Image Area verified, label dropped */
};
/* 24 Dec: SOON rows hidden; UNTESTED list empty. Verified earlier and removed: Tone tuner, Colour mixer, WB warmth, WB tint, Red frame while recording, NOVA Fn,
 * Lock rows, Night mode, AF point scope, Film WB, Apply instantly, L.Monochrome D, WB / style while recording, Exposure comp. in M, USB webcam, Webcam HUD,
 * ISO Auto max. (video), Hue per colour, Look colour, Texture, Exposure offset adjust, Synchro Scan, Frame guide, Safe area. Screenshot: GX80 test builds only */
#define N_KEEP_EXP (sizeof KEEP_EXP / sizeof KEEP_EXP[0])
#define N_HIDE (sizeof HIDE / sizeof HIDE[0])
#else
static const char *const HIDE[1] = { 0 }, *const UNTESTED[1] = { 0 }, *const SOON[1] = { 0 };
#define N_HIDE 0u
#define N_SOON 0u
#define N_UNTESTED 0u
#endif

static int eq(const char *a, const char *b) { if (!a || !b) return 0; while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int in(const char *l, const char *const *t, unsigned n) { for (unsigned i = 0; i < n; i++) if (eq(l, t[i])) return 1; return 0; }

static void walk(const page *p, int depth)
{
    if (!p || depth > 6) return;
    for (int i = 0; i < p->n; i++) {
        item *it = &p->items[i];
        if (it->type != IT_HEADER) {
            if (in(it->label, HIDE, N_HIDE)) it->flags |= FL_MHIDE;
#ifdef NOVA_G80
            it->flags &= ~FL_NEW;
            if (!in(it->label, KEEP_EXP, N_KEEP_EXP)) it->flags &= ~FL_EXP;
#else
            else if (in(it->label, SOON, N_SOON)) it->flags |= FL_RESEARCH;
            else if (in(it->label, UNTESTED, N_UNTESTED)) it->flags |= FL_UNTESTED;
#endif
        }
        if (it->type == IT_SUB && it->sub && !(it->flags & FL_MHIDE)) walk(it->sub, depth + 1);
    }
}
void model_ui_apply(const page *const *tabs, int n) {
#ifndef NOVA_G80
    if (!N_HIDE && !N_UNTESTED && !N_SOON) return;
#endif
    for (int i = 0; i < n; i++) walk(tabs[i], 0); }
