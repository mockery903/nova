/* aflog.c -- G80 AF logger, test builds only (XCF=-DAF_LOG=1); empty otherwise. Not in gen/mkstrings.py: its texts are
 * log lines, not menu texts. */
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
#include "feat.h"
#include "menu.h"
#include "hud.h"
#define RK_S    (0x1df584u << 4)                                   /* AF engine struct (as feat.c) */
#define RK_G    ((0x20babbu << 4) | 0xc)                           /* lens glue */
#define RK_MODE (0x1d8fbbu << 4)                                   /* focus mode byte: 3 MF */
#define RK_POS  (RK_G + 0x4e6)                                     /* true lens position (lens reply) */
#define R8(a)  (*(volatile u8 *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define R32(a) (*(volatile u32 *)(a))
int p_recording(void); void feat_note(const char *m, u32 ms);
void afp_off(void);
/* ---- BIG TEXT (AF test build, 2 Jan 2027). Owner at 1 m: the chip / toast text is too small, a colour alone is too much to
 * remember. big_say shows one to three short words in 5x7 block letters, each letter 50 x 77 px, centred on a 720 x 89
 * band of one colour across the middle of the screen (letters black on a light band, white on a dark one). ONE HUD
 * element and no sprite memory: the band is a solid element whose colour has alpha 1; hud.c rows_write sends its rows to
 * big_row, which computes the pixels from the text (so the ownership hash covers the letters). force: drawn over the
 * camera's face frame. Letters: those of BIG_L; any other character is a gap. */
#define BIG_SX 10                                                  /* px per font column */
#define BIG_SY 11                                                  /* px per font row */
#define BIG_M  6                                                   /* band rows above / below the letters */
#define BIG_H  (7 * BIG_SY + 2 * BIG_M)                            /* 89: 720 x 89 <= HUD_MAX_AREA */
static const char BIG_L[] = "ABCDEFGHIKLNORSTUVWP";
static const u8 BIG_G[] = {                                        /* 5 columns a letter, bit 0 = top row */
    0x7e, 0x09, 0x09, 0x09, 0x7e, 0x7f, 0x49, 0x49, 0x49, 0x36, 0x3e, 0x41, 0x41, 0x41, 0x22, 0x7f, 0x41, 0x41, 0x41, 0x3e,
    0x7f, 0x49, 0x49, 0x49, 0x41, 0x7f, 0x09, 0x09, 0x09, 0x01, 0x3e, 0x41, 0x49, 0x49, 0x7a, 0x7f, 0x08, 0x08, 0x08, 0x7f,
    0x00, 0x41, 0x7f, 0x41, 0x00, 0x7f, 0x08, 0x14, 0x22, 0x41, 0x7f, 0x40, 0x40, 0x40, 0x40, 0x7f, 0x02, 0x04, 0x08, 0x7f,
    0x3e, 0x41, 0x41, 0x41, 0x3e, 0x7f, 0x09, 0x19, 0x29, 0x46, 0x46, 0x49, 0x49, 0x49, 0x31, 0x01, 0x01, 0x7f, 0x01, 0x01,
    0x3f, 0x40, 0x40, 0x40, 0x3f, 0x1f, 0x20, 0x40, 0x20, 0x1f, 0x3f, 0x40, 0x38, 0x40, 0x3f, 0x7f, 0x09, 0x09, 0x09, 0x06 };
static hud_elem *big_e; static const char *volatile big_w = "";
u32 big_row(u32 *d, int w, int r, u32 solid, u32 hsh, u32 *a)      /* compositor / NOVA's task (hud.c rows_write): one row of the band */
{
    u32 bg = solid | 0xffu, fg = (bg >> 16 & 0xffu) > 0xa0u ? 0xffu : ~0u;   /* black letters on yellow / white / green, white on the rest */
    const char *t = big_w; int i, n = 0, gy = r - BIG_M; while (n < 11 && t[n]) n++;
    for (i = 0; i < w; i++) d[i] = bg;
    int x = (w - (n * 6 - 1) * BIG_SX) / 2;
    if ((unsigned)gy < 7u * BIG_SY && x >= 0) { u32 bit = 1u << (gy / BIG_SY);
        for (int c = 0; c < n; c++, x += BIG_SX) { const char *p = BIG_L; while (*p && *p != t[c]) p++;
            for (int k = 0; k < 5; k++, x += BIG_SX) if (*p && (BIG_G[(p - BIG_L) * 5 + k] & bit)) for (int j = 0; j < BIG_SX; j++) d[x + j] = fg; } }
    for (i = 0; i < w; i++) hsh = (hsh ^ d[i]) * 0x01000193u;
    *a |= bg; return hsh;
}
void big_say(const char *w, u32 bg)                                /* NOVA's task: w = a constant string of A-Z and spaces, 11 characters at most; NULL hides; bg = band colour (HUD_PX, alpha ignored) */
{
    hud_elem *e = big_e; u32 s = (bg & ~0xffu) | 1u; if (!e) return;
    if (!w) { if (e->want) hud_show(e, 0); return; }
    if (w != big_w || e->solid != s) { big_w = w; e->solid = s; __asm volatile("dmb ish" ::: "memory"); e->seq++; }
    if (!e->want) { hud_place(e, 0, (480 - BIG_H) / 2); hud_show(e, 1); }
}
/* 1 Jan 2027 (af_ideas idea 1, first step): AF LOGGER, test builds only (XCF=-DAF_LOG=1). The lens-task hook of Rack focus
 * (feat.c rack_tramp, every frame) is always installed and calls afl_frame, which appends to a bounded buffer: one frame record
 * (time step, true lens position, wobble step G+0x3f4, phase / drive state / AF request / recording) and a change record
 * for every watched field that differs from its last logged value (AFL_WT). Frames are logged while recording, while AF
 * searches (M+0 == 3 or an AF request; and 0.5 s after), and while the lens moves outside the monitor state (M+0 != 1); other frames are counted (gap
 * record). Search start / stop add the DFD map summary, stop also the peak and state of the 49 grid areas.
 * NOVA's task (afl_tick) writes the buffer as text to a:\AFLOGnn.TXT (first free number) when not recording and either
 * 1.5 s passed without a record or the buffer is 3/4 full, at most once a second, then empties it. Nothing is written
 * while recording (NOVA's file rule); a full buffer stops logging until the next write (dropped frames are counted).
 * Reads only, apart from the Rack focus hook itself. Lines of the file:
 *   K <addr>: halfwords (hex) of 0x4ea60..0x4eb1f (scene records, twin blocks A 0x4eaa0 / B 0x4eae0) and
 *             0x50a60..0x50b9f (lever, speed table 0x50aa0); DFD gate 0x54c02
 *   t <ms>                       absolute tick of the next frame
 *   f <dt> <pos> <step> <phase> <drive> <req> <rec>   one lens-task frame: ms since the previous call, true position,
 *             wobble step, G+0x660 (5 monitor, 4 search), S+0x6cd (3 wobble), AF request, recording
 *   c <name> <value>             a watched field changed (names: AFL_WT)
 *   g <frames> <ms>              frames not logged
 *   ! search start|stop ...      with dfd <areas with a DFD value> <min> <max> <S+0x754>, stop adds pos and target S+0x4a
 *   p <peak>:<state> x 49        R+6 / R+0 of the 7x7 areas at search stop */
#define AFL_CAP 0x4000u                                            /* 5 Jan: 0x4800 -> 0x4000 for face trigger v3 + face jump (round 2 clips wrote 7.1-7.3 KB; F is 12 bytes now, about 8 KB a clip); 4 Jan: 0x5000 -> 0x4800 for face trigger v2 (a 25 s guided clip: about 30 samples a second x 11 bytes = 8.3 KB); 3 Jan: 0x5200 -> 0x5000 for the face trigger test (a guided clip writes about 8 KB); 2 Jan: 0x5400 -> 0x5200 for big_say (face log: paced to fit 31 s of steps); before: 0x3c00 -> 0x5400 (the #7 code is out): about 40 s of recording at about 530 bytes a second (worst rc17log clips, AFLOG71 / 80); guided v3 clips are about 33 s (17.5 KB) */
#define AFL_ROOM 480u
#define AFL_W ((0x1dfd21u << 4) | 8)                               /* wobble work struct */
#define AFL_M ((0x1d8fb4u << 4) | 0xc)                             /* AF sequence state */
#define AFL_R (RK_S + 0x800)                                       /* per-area records, 0x188 each */
#define AFL_B (0x4eaeu << 4)                                        /* monitor parameter block B (video, AF log round 1) */
#define AFL_VTAB (0x50aau << 4)                                    /* video AF speed table (feat.c AFV_TAB) */
#define AFL_LEVER (0x50a6u << 4)                                   /* near / far rule lever (feat.c AFF_LEVER) */
#define AFST_SQ (0x1d8fbfu << 4)                                   /* AFS sequence 0xfc254: state byte, +1, +2 (0xfc20c zeroes +0 / +1) */
#define AFST_MG ((0x1d9db7u << 4) | 8)                             /* request manager 0x19d3b6: +4 request, +0x14, +0x20 */
#define AFPV_PAN 12                                                /* a pan word this far from its value at the pass: grey (rc11..13log: at rest the words stay within 7 of it; one sample during a pan was 25 away) */
#define AFST_GATE ((0x50adu << 4) | 0xa)                           /* u16: summed weight of peaked areas that lets 0x280102 pick (stock 256) */
typedef struct { u32 a; u8 sz; char nm[7]; } afl_wt;               /* sz 1 / 2 bytes; + 4: only while M+0 is 4 or 0 (hold) */
static const afl_wt AFL_WT[] = {
    {AFL_M, 1, "Mst"}, {AFL_M + 1, 1, "Msub"}, {AFL_M + 0x1e, 2, "Mc1e"}, {AFL_M + 0x20, 2, "Mc20"},
    {AFL_W + 4, 2, "Wstep"}, {AFL_W + 8, 2, "W08"}, {AFL_W + 0xc, 2, "Wper"}, {AFL_W + 0x10, 2, "W10"}, {AFL_W + 0x12, 2, "W12"},
    {AFL_W + 0x14, 2, "W14"}, {AFL_W + 0x16, 2, "W16"}, {AFL_W + 0x1c, 2, "W1c"}, {AFL_W + 0x1e, 2, "W1e"}, {AFL_W + 0x20, 2, "W20"},
    {AFL_W + 0x22, 2, "W22"}, {AFL_W + 0x24, 2, "W24"}, {AFL_W + 0x26, 2, "W26"}, {AFL_W + 0x70, 2, "W70"}, {AFL_W + 0x72, 2, "W72"},
    {AFL_W - 0xc, 2, "flg0"}, {AFL_W - 0xa, 2, "flg2"}, {AFL_W - 8, 2, "flg4"}, {AFL_W - 0x3c, 1, "Wmode"}, {AFL_W - 0x88, 2, "area"},   /* "area" = mode word 0x1dfd190: 0x2004 selects the block variants 0x4eac4 / 0x4eb04 (loader 0x166466 / 0x166580) */
    {RK_S + 0x4a, 2, "tgt"}, {RK_S + 0x211, 1, "rule"}, {RK_S + 0x6fc, 1, "srch"}, {RK_S + 0x212, 2, "tmo"},
    {RK_S + 0x6d4, 2, "affps"}, {RK_S + 0x6d6, 2, "affp2"}, {RK_S + 0x0c, 2, "lim0"}, {RK_S + 0x0e, 2, "lim1"},
    {RK_G + 0x3f2, 2, "per"}, {RK_G + 0x3f0, 2, "cmdt"}, {RK_G + 0x43c, 1, "fmode"}, {RK_G + 0x265, 1, "scene"},
    {RK_G + 0x660, 2, "phase"}, {RK_G + 0x662, 2, "phas2"}, {AFL_LEVER, 2, "lever"}, {AFL_B + 0xc, 2, "Bstep"}, {AFL_B + 8, 2, "Blow"}, {RK_G + 0x67c, 2, "g67c"},
    {RK_S + 0x718, 2, "s718"}, {RK_S + 0x71a, 2, "s71a"}, {RK_S + 0x44, 2, "sel"}, {AFL_B + 0x24, 2, "Blow2"},   /* S+0x44: chosen area (photo picker result; in video / face AF unproven); 0x4eb04 */
    {AFL_M + 2, 6, "M02"}, {AFL_M + 4, 6, "M04"}, {AFL_M + 6, 6, "M06"}, {AFL_M + 8, 6, "M08"}, {AFL_M + 0xa, 6, "M0a"}, {AFL_M + 0xc, 6, "M0c"}, {AFL_M + 0xe, 6, "M0e"},
    {AFL_M + 0x10, 6, "M10"}, {AFL_M + 0x12, 6, "M12"}, {AFL_M + 0x14, 6, "M14"}, {AFL_M + 0x16, 6, "M16"}, {AFL_M + 0x18, 6, "M18"}, {AFL_M + 0x1a, 6, "M1a"}, {AFL_M + 0x1c, 6, "M1c"},
    {AFL_M + 0x22, 6, "M22"}, {AFL_M + 0x24, 6, "M24"}, {AFL_M + 0x26, 6, "M26"}, {AFL_M + 0x28, 6, "M28"}, {AFL_M + 0x2a, 6, "M2a"}, {AFL_M + 0x2c, 6, "M2c"}, {AFL_M + 0x2e, 6, "M2e"},
    {AFL_VTAB + 4, 2, "vtab2"}, {AFL_B + 0xa, 2, "B0a"}, {AFL_B + 0x1e, 2, "B1e"},
    {RK_G + 0x628, 2, "rq628"}, {RK_G + 0x62a, 2, "rq62a"}, {RK_G + 0x62c, 2, "rq62c"}, {RK_G + 0x62e, 2, "rq62e"},
    {RK_G + 0x630, 2, "rq630"}, {AFST_SQ, 1, "sq0"}, {AFST_SQ + 1, 1, "sq1"}, {AFST_SQ + 2, 1, "sq2"},   /* AF step (test): cycle wanted, AFS sequence state bytes, */
    {AFST_MG + 4, 2, "mg04"}, {AFST_MG + 0x14, 2, "mg14"}, {AFST_MG + 0x20, 2, "mg20"}, {AFST_GATE, 2, "wgate"},   /* the request manager's struct, the pick weight gate */
    {RK_G + 0x2a2a, 1, "g5e6"}, {RK_G + 0x29cc, 1, "g588"}, {RK_G + 0x29ce, 1, "g58a"}, {RK_MODE, 1, "mode"},
};
#define AFL_NW ((int)(sizeof AFL_WT / sizeof AFL_WT[0]))
static u8 afl_buf[AFL_CAP] __attribute__((section(".g80afl")));   /* NOLOAD, after .bss: not zeroed (afl_len is) */
static volatile u32 afl_len, afl_busy, afl_drop, afl_last, afl_full;
static u16 afl_wv[sizeof AFL_WT / sizeof AFL_WT[0] + 1]; static u8 afl_wk;   /* + 1: virtual value AFL_NW = shutter half-press */
static u32 afl_lw; static u16 afl_c6[3];                          /* last written frame; last contrast record */
static u32 afl_pt, afl_hold, afl_gap_n, afl_gap_t; static u16 afl_ppos; static u8 afl_psr, afl_tneed = 1;
static u16 afl_fs, afl_fpos; static u8 afl_ff, afl_fk;                       /* last full frame record: wobble step, flags; 1 = a full one is in the buffer */
static u32 afl_cur;                                               /* lens task's write position; afl_len follows when a frame is complete */
static void afl_b(u32 v) { afl_buf[afl_cur++] = (u8)v; }
static void afl_h(u32 v) { afl_b(v); afl_b(v >> 8); }
/* AF Near pick (test): snapshot the hook left (afp_pick, AF task); the lens task copies it into the ring */
#define AFP_MAXC 49
typedef struct { u8 idx, st; i16 pos; u16 score, v168; u32 v164; } afp_cand;
static struct { volatile u8 pend; u8 stock, nova, mode, n, calls, site, sdir, ng, cur, tgt; i16 lens, g[8]; afp_cand c[AFP_MAXC]; } afp_snap __attribute__((section(".g80afl")));
static volatile u8 afp_live;                                       /* 1 once afp_snap.pend is initialised (NOLOAD section) */
static void afl_pick(void)                                         /* 0xf7 stock nova mode calls n site lens sdir ng cur tgt + ng x pos + n x (idx st pos score v164 v168) */
{
    u32 n = afp_snap.n > AFP_MAXC ? AFP_MAXC : afp_snap.n, ng = afp_snap.ng > 8 ? 8 : afp_snap.ng;
    if (afl_len + AFL_ROOM + 32u + 12u * n > AFL_CAP) { afp_snap.pend = 0; return; }
    afl_cur = afl_len;
    afl_b(0xf7); afl_b(afp_snap.stock); afl_b(afp_snap.nova); afl_b(afp_snap.mode); afl_b(afp_snap.calls); afl_b(n);
    afl_b(afp_snap.site); afl_h((u16)afp_snap.lens); afl_b(afp_snap.sdir); afl_b(ng); afl_b(afp_snap.cur); afl_b(afp_snap.tgt);
    for (u32 k = 0; k < ng; k++) afl_h((u16)afp_snap.g[k]);
    for (u32 k = 0; k < n; k++) { const afp_cand *c = &afp_snap.c[k]; afl_b(c->idx); afl_b(c->st); afl_h((u16)c->pos); afl_h(c->score); afl_h(c->v164); afl_h(c->v164 >> 16); afl_h(c->v168); }
    afl_len = afl_cur; afp_snap.pend = 0;
}
static void afl_dfd(int kind, int pos)                            /* 0xf2 kind n min max S+0x754 pos target; stop: 0xf3 + 49 x (peak, state) */
{
    int n = 0, mn = 32767, mx = -32768;
    for (int i = 0; i < 74; i++) { u32 r = AFL_R + (u32)i * 0x188u; if (R16(r + 0x174) == 0xffff) continue;
        int d = (i16)R16(r + 0x176); n++; if (d < mn) mn = d; if (d > mx) mx = d; }
    afl_b(0xf2); afl_b((u32)kind); afl_b((u32)n); afl_h((u32)(n ? mn : 0)); afl_h((u32)(n ? mx : 0)); afl_h(R16(RK_S + 0x754)); afl_h((u32)pos); afl_h(R16(RK_S + 0x4a)); afl_h(R16(AFL_VTAB + 4));
    if (kind != 2) return;
    afl_b(0xf3); for (int i = 0; i < 49; i++) { u32 r = AFL_R + (u32)i * 0x188u; afl_h(R16(r + 6)); afl_b(R8(r)); }
}
/* G (guided test cue, slot 0) and T (tag column, slot 1) lines: 12 bytes each, left by NOVA's task in a slot, copied into the ring here */
static struct { volatile u8 pend; u8 d[12]; } afl_nt[2];
void afl_note(int k, const u8 *d) { if (k > 1) return; for (int i = 0; i < 12; i++) afl_nt[k].d[i] = d[i]; afl_nt[k].pend = 1; }   /* NOVA's task; a newer note replaces an unread one. -DAF_STEP=1 (parked #7 code): its R note in slot 0 decodes as a G line, Q / Y / Z / W are dropped */
static void afl_notes(void)
{
    for (int k = 0; k < 2; k++) if (afl_nt[k].pend && afl_len + AFL_ROOM + 16u <= AFL_CAP) {
        afl_nt[k].pend = 0; afl_cur = afl_len; afl_b(0xf8 + (u32)k); for (int i = 0; i < 12; i++) afl_b(afl_nt[k].d[i]); afl_len = afl_cur; }
}
/* ---- FACE TRIGGER (test) v7, 9 Jan 2027: stage B of docs/AF-FACE-DISTANCE.md. NOT camera-tested. Rounds 1-6 and the
 * review of the round 4 / 5 logs: G80-STATUS. Round 6 (v6): a move from a good reference was clearly faster than Off,
 * but NOVA acted in 6 of 12 segments (no reference could be confirmed between its own move and the next cue) and one
 * reference taken on an unsharp hold sent the next move 470 units the wrong way; v7 adds path 3 and the sanity check.
 * Review: the settled p1 is off by a median of about 100 lens units (28-226,
 * the sign changes between rounds), so no move may end on a model target: contrast must finish it. A lens_ref taken from a
 * still (not a sharp) lens after a NOVA move poisons the next reference. 11 of 12 clips had a needless camera search in the
 * still part (5 from W+0x26 reaching W+0x16, 4 from W+0x22 reaching W+0x14). A percent band fails at small d, and |A.x - B.x|
 * drops 9 % on a 25 degree head roll.
 * Lens task (afl_frame), while recording, one sample a lens frame but at most one per 28 ms. Eyes: FT_REC (six u32: 1,
 * A.x, A.y, B.x, B.y, 1 on a ~256 grid; FFFFFFFF = no face). d = max(|dx|, |dy|) + 3/8 min(|dx|, |dy|) (no sqrt, holds
 * under a head roll); d < 10 = no sample. The eye midpoint moving more than d / 4 between two face samples (a face switch
 * or a second face) drops d_ref and restarts the median (ev 11, E kind 6). 1 s without a face drops d_ref (ev 6). m =
 * median of the last 5 d. p1 = lens_ref + FT_B * (m - dl) / (dl * m) (lens = a - FT_B / d through (lens_ref, dl), clamped
 * to S+0x0c / S+0x0e). Lens values: larger = nearer.
 * Settled window: M+0 1 or 4, the lens (FT_LENS) within FT_LBAND from lowest to highest, m within FT_MBAND (5 while the
 * smallest m is below 32 or M+0 is 4); it restarts when either leaves its range or M+0 is not 1 / 4.
 * The window also restarts on every sample of a NOVA move or its hold, and while path 3 is armed its lens band is FT_LB3.
 * Reference (d_ref = mean raw d of the window, dl = d_ref, lens_ref = middle of the window's lens range; ev 5 first, 13
 * refresh, E kind 5 path 1 / 2 / 3), only when confirmed, with no NOVA move and no trigger building, once per window:
 *   path 1: after a camera search that started while recording has ended (M+0 3 -> 4, then 4 or 1), window at least
 *           300 ms (M+0 4 allowed: the camera found its peak; round 4 clip 1 stayed in M+0 4 after the still-part search);
 *   path 2: M+0 == 1, the camera's own drift still for 1 s (2 s before the first such search) and no NOVA move in the
 *           last 1.5 s;
 *   path 3: after NOVA's own move (E kind 4 path 1 or 2) and its 300 ms hold, window at least 400 ms with the lens range
 *           <= FT_LB3 (M+0 1 or 4, m band as above), without the 1.5 s wait; armed up to 2 s after the move end, disarmed
 *           by a search, a face loss or a midpoint jump.
 * Sanity check (all paths): lens_ref / dl stay the last good reference (kept through triggers, searches and face loss;
 * cleared only when recording stops). pg = p1 of the good reference at the current m; a new reference with
 * |lens_ref_new - pg| > FT_REFX is refused while the good one is younger than 20 s (ev 12, E kind 5 path + 8, E p1 = pg):
 * d_ref is set back to the good dl, the trigger baseline becomes pg and the still-face guard stays off until a reference
 * is accepted. The trigger compares p1 with that baseline (lens_ref of an accepted reference), so after a refusal the move
 * goes from the lens to p1 whatever the trigger's sign.
 * A search start drops d_ref (ev 9, E kind 3 with S+1 / S+0). A trigger drops it too: the next one must be confirmed again.
 * Trigger (lens units, no percent band): |p1 - baseline| > FT_TRIG on every sample for 250 ms, same sign: nearer (p1 >
 * baseline) ev / E kind 1, farther 2; with the row Off ev 7 / 8 (logged only). Not during a move or its 300 ms hold.
 * Move (row On, focus not MF), both directions: each sample with m, M+0 1 / 4 and the mode word 0x2004 re-aims: target =
 * lens + FT_AIM % of (p1 - lens), p1 from the current m (clamped to +-FT_JMAX). cmd 0x1f (rk_jump_afc: not MF, S+0x6cd 0
 * or 3, G+0x4e3 == 1, lens not busy) when the target moved more than 30 units from the last sent one (J kind 1), or again
 * to the same target while the true lens is more than 30 from it and came less than 20 nearer since the last sample (J
 * kind 3; round 4 / 5: the wobble's cmd 0x22 cuts a jump in M+0 == 1 after about 110 units). The move ends when |p1 - lens|
 * < 40 on 3 samples (E kind 4 path 1), after 1.2 s (2), at a camera search (3), or when the face is lost, another face appears or the row goes Off (5). During the move and 300 ms after, W+0x26
 * = W+0x22 = 0 every lens frame; after that nothing is held, so the camera's own wobble drift or search finishes on contrast.
 * Still-face guard (stage A), row On only: while d_ref stands, |p1 - baseline| <= FT_TRIG, no move runs, no refusal stands and 2 s have passed since the
 * record start, every lens frame with M+0 == 1: W+0x26 <= W+0x16 - 2 and W+0x22 <= W+0x14 - 2 (the monitor's counters:
 * W+0x26 > W+0x16 returns 7 = full search, W+0x22 >= W+0x14 returns 8 / 9, 0x16ac76 / 0x16acba). After 5 s of guarding it
 * pauses 1 s (one camera search may start) once it has lowered no counter for 500 ms, at the latest 15 s after the guard
 * began (a truly soft face), then guards again; a break in the condition restarts the count.
 * Header w14 / w16: W+0x14 / W+0x16 latched at the last sample with mode 0x2004 (recording), 0 if none.
 * Record 0xfa (12 bytes) dt d d_ref W+0x26 W+0x22 (M+0 | ev << 4) lens(u16) (S+0x6cd | flags << 4) p1(u16); d raw (0 = no
 * face); W+0x26 / W+0x22 after NOVA's writes of this frame; flags 1 guard on, 2 the guard lowered a counter since the last
 * record, 4 move or hold. ev 1 / 2 trigger nearer / farther, 7 / 8 the same with the row Off, 5 d_ref taken, 6 face lost
 * 1 s, 9 a search dropped d_ref, 10 a search ended, 11 midpoint jump (d_ref dropped), 12 new reference refused, 13 d_ref
 * refreshed, 15 a cmd 0x1f went out (J line).
 * Record 0xfb (12 bytes) kind d_ref d lens_ref(u16) dl p1(u16) S+1 S+0 path: kind 1 / 2 trigger (path 1 = a move starts),
 * 3 a search starts, 4 a move ends (path above), 5 d_ref taken (path 1 / 2 / 3 above, 9 / 10 / 11 = that path refused),
 * 6 midpoint jump; d = m, for 3 / 6 the raw d.
 * Record 0xfc (9 bytes) kind n target(u16) lens(u16) flags d: kind 1 new target / 3 the same again, n = accepted sends of
 * this move, flags = rk_jump_afc (8 refused), d = m. */
#define FT_REC  (0x1d993bu << 4)                                   /* eye points (face log round, rc23log) */
#define FT_LENS (RK_G + 0x192u)                                    /* 0x20bad4e: lens position under AF (23 Dec) */
#define FT_AREA (AFL_W - 0x88)                                     /* mode word 0x1dfd190: 0x2004 = video AF while recording */
#define FT_LBAND 100                                               /* lens units, lowest to highest in a settled window (round 3: the M+0 == 1 wobble spanned up to 84) */
#define FT_MBAND 4                                                 /* m, lowest to highest in a settled window; 5 while the smallest m is below 32 or M+0 is 4 (round 3: d 25-31 noise) */
#define FT_JMAX 1200                                               /* largest move, lens units */
#define FT_AIM  100                                                /* % of (p1 - lens), re-aimed every sample (v7: 85 -> 100, round 6 ended 130-250 short in 5 of 5) */
#define FT_TRIG 80                                                 /* trigger: |p1 - baseline| in lens units */
#define FT_LB3  80                                                 /* path 3: lens units, lowest to highest in its 400 ms window (round 6 replay: 40 came 1.5-2.8 s after E4, too late) */
#define FT_REFX 350                                                /* sanity check: a new reference more than this from p1 of the last good one is refused */
#define FT_B    80000                                              /* round 1 fit 62700; round 6 pairs of good references give 74000-86900 (62700 covered ~75 % of a move), so 80000 */
int ft_on;                                                         /* row Face trigger (test): 0 Off / 1 On (Off at power-on; a new row did not fit .data) */
int rk_jump_afc(int t);                                            /* feat.c: one cmd 0x1f under Continuous AF */
static volatile u8 ft_run, ft_gc, ft_gw;                           /* guided test runs (the normal frame logger is off); guard on; guard wrote */
static u8 ft_m[5], ft_mi, ft_n, ft_ref, ft_cnt, ft_ok0, ft_pms, ft_wd, ft_dl, ft_js, ft_in, ft_ns, ft_ee, ft_sr, ft_ps, ft_mmin, ft_mmax, ft_gv, ft_p3, ft_rf; static signed char ft_k;
static u16 ft_lmin, ft_lmax, ft_sum, ft_lref, ft_base, ft_jto, ft_jd, ft_w14, ft_w16, ft_mx, ft_my; static u32 ft_st, ft_lw, ft_seen, ft_at, ft_jt, ft_kt, ft_mend, ft_r0, ft_g0, ft_gp, ft_gl, ft_tg, ft_p3t;
static int ft_med(void) { u8 a[5]; int n = 0; for (int i = 0; i < 5; i++) { int v = ft_m[i], j = n++; for (; j > 0 && a[j - 1] > v; j--) a[j] = a[j - 1]; a[j] = (u8)v; } return a[2]; }
static int ft_p1(int lr, int dl, int d)                            /* lens = a - FT_B / d through (lr, dl), clamped to the lens limits */
{
    int l0 = R16(RK_S + 0x0c), l1 = R16(RK_S + 0x0e), t, p;
    if (!dl || !d) return 0;
    p = lr + FT_B * (d - dl) / (dl * d);
    if (l0 > l1) { t = l0; l0 = l1; l1 = t; } if (p < l0) p = l0; if (p > l1) p = l1;
    return p;
}
static void ft_e(int kind, int d, int p1, int pth)                 /* record 0xfb (room checked by the caller) */
{
    afl_b(0xfb); afl_b((u32)kind); afl_b(ft_ref); afl_b((u32)d); afl_h(ft_lref); afl_b(ft_dl); afl_h((u32)p1);
    afl_b(R8(RK_S + 1)); afl_b(R8(RK_S)); afl_b((u32)pth);
}
static void ft_frame(u32 now)                                      /* lens task, every frame */
{
    if (!p_recording()) { ft_ref = 0; ft_n = 0; ft_k = 0; ft_js = 0; ft_gc = 0; ft_g0 = 0; ft_ee = 0; ft_cnt = 0; ft_sum = 0; ft_ok0 = 0; ft_pms = 0; ft_wd = 0; ft_sr = 0; ft_ps = 0; ft_gv = 0; ft_p3 = 0; ft_rf = 0; ft_gp = 0;
        ft_lmin = 0xffff; ft_lmax = 0; ft_mmin = 255; ft_mmax = 0; ft_at = now; ft_r0 = now; ft_mend = now - 2000u; return; }
    int ms = R8(AFL_M);
    if (ft_js) {                                                   /* move and 300 ms after: the monitor's counters held at 0 every frame */
        if (ms == 3) { if (ft_js == 2) ft_ee = 3; ft_js = 0; }
        else { R16(AFL_W + 0x26) = 0; R16(AFL_W + 0x22) = 0; ft_mend = now; if (ft_js == 3 && now - ft_jt > 300u) ft_js = 0; } }
    else if (ft_gc && ms == 1) {                                   /* still-face guard: no needless search */
        u32 w14 = R16(AFL_W + 0x14), w16 = R16(AFL_W + 0x16);
        if (w16 > 2 && w16 < 250 && R16(AFL_W + 0x26) > w16 - 2) { R16(AFL_W + 0x26) = (u16)(w16 - 2); ft_gw = 1; ft_gl = now; }
        if (w14 > 2 && w14 < 250 && R16(AFL_W + 0x22) > w14 - 2) { R16(AFL_W + 0x22) = (u16)(w14 - 2); ft_gw = 1; ft_gl = now; } }
    if (now - ft_st < 28u) return;
    ft_st = now;
    u32 ax = R32(FT_REC + 4), ay = R32(FT_REC + 8), bx = R32(FT_REC + 12), by = R32(FT_REC + 16), w14 = R16(AFL_W + 0x14), w16 = R16(AFL_W + 0x16);
    int dx = (int)(ax - bx), dy = (int)(ay - by), lens = R16(FT_LENS), pos = R16(RK_POS), ev = 0, ek = 0, epth = 0, p1 = 0, s = 0, jr = -1, jk = 0, jg = 0, m = -1, d;
    if (dx < 0) dx = -dx; if (dy < 0) dy = -dy;
    d = dx > dy ? dx + 3 * dy / 8 : dy + 3 * dx / 8;
    int ok = ax < 1024u && bx < 1024u && ay < 1024u && by < 1024u && d >= 10, vid = R16(FT_AREA) == 0x2004;
    if (vid) { ft_w14 = (u16)w14; ft_w16 = (u16)w16; }             /* header: the recording values */
    if (ok) { int sx = (int)(ax + bx), sy = (int)(ay + by), jx = sx - ft_mx, jy = sy - ft_my;
        if (jx < 0) jx = -jx; if (jy < 0) jy = -jy;
        if (ft_n && 2 * (jx > jy ? jx : jy) > d) { ft_ref = 0; ft_n = 0; ft_k = 0; ft_p3 = 0; ev = 11; ek = 6; }   /* midpoint moved > d / 4 (sums: > d / 2): another face */
        ft_mx = (u16)sx; ft_my = (u16)sy; ft_seen = now; ft_m[ft_mi] = (u8)(d > 255 ? 255 : d); ft_mi = ft_mi >= 4 ? 0 : ft_mi + 1; if (ft_n < 5) ft_n++; }
    else if (now - ft_seen > 1000u && (ft_ref || ft_n)) { ft_ref = 0; ft_n = 0; ft_k = 0; ft_p3 = 0; ev = 6; }
    if (ft_n == 5) { m = ft_med(); p1 = ft_p1(ft_lref, ft_dl, m); }
    if (ft_p3 && now - ft_p3t > 2000u) ft_p3 = 0;                  /* path 3 only up to 2 s after the move end */
    { int lo = lens < ft_lmin ? lens : ft_lmin, hi = lens > ft_lmax ? lens : ft_lmax,   /* settled window */
          mlo = m >= 0 && m < ft_mmin ? m : ft_mmin, mhi = m > ft_mmax ? m : ft_mmax, mb = mlo < 32 || ms == 4 ? FT_MBAND + 1 : FT_MBAND;
      if ((ms != 1 && ms != 4) || ft_js || hi - lo > (ft_p3 ? FT_LB3 : FT_LBAND) || (m >= 0 && mhi - mlo > mb)) { ft_lmin = ft_lmax = (u16)lens; ft_at = now; ft_cnt = 0; ft_sum = 0; ft_wd = 0;
          ft_mmin = m >= 0 ? (u8)m : 255; ft_mmax = m >= 0 ? (u8)m : 0; }
      else { ft_lmin = (u16)lo; ft_lmax = (u16)hi; ft_mmin = (u8)mlo; ft_mmax = (u8)mhi; } }
    if (ft_ref && p1) { int dv = p1 - ft_base; s = dv > FT_TRIG ? 1 : dv < -FT_TRIG ? -1 : 0; }
    if (ms == 3) { if (ft_pms != 3) { ek = 3; if (ft_pms) ft_sr = 1; if (ft_ref) ev = 9; } ft_ref = 0; ft_k = 0; ft_ps = 0; ft_p3 = 0; }   /* ft_pms 0: the search ran at the record start */
    else if (ft_pms == 3) { ev = 10; ft_ok0 |= ft_sr; ft_ps = ft_sr; ft_sr = 0; }   /* a search ended: path 1 reference if it started while recording */
    else if (!ft_js && ok && m >= 0) {
        if (ft_cnt < 200) { ft_cnt++; ft_sum = (u16)(ft_sum + (d > 255 ? 255 : d)); }
        u32 age = now - ft_at;
        int p3 = !ft_ps && ft_p3 && age >= 400u;                     /* path 3: after NOVA's own move, no 1.5 s wait */
        if (!ft_wd && !ft_k && ft_cnt >= 8 && (ft_ps ? age >= 300u : p3 || (ms == 1 && age >= (ft_ok0 ? 1000u : 2000u) && now - ft_mend >= 1500u))) {
            int nl = (ft_lmin + ft_lmax + 1) / 2, pg = ft_p1(ft_lref, ft_dl, m), dv = nl - pg;   /* pg: p1 of the last good reference */
            ek = 5; epth = ft_ps ? 1 : p3 ? 3 : 2; ft_wd = 1; ft_ps = 0; ft_p3 = 0; s = 0;
            if (ft_gv && now - ft_tg <= 20000u && (dv > FT_REFX || dv < -FT_REFX)) {   /* refused: the good one stays, triggers count from pg */
                ev = 12; epth += 8; ft_ref = ft_dl; ft_base = (u16)pg; ft_rf = 1; p1 = pg; }
            else { ev = ft_ref ? 13 : 5; ft_ref = ft_dl = (u8)((ft_sum + ft_cnt / 2) / ft_cnt); ft_lref = ft_base = (u16)nl; ft_gv = 1; ft_tg = now; ft_rf = 0;
                p1 = ft_p1(ft_lref, ft_dl, m); } }
        if (s != ft_k) { ft_k = (signed char)s; ft_kt = now; }
        else if (s && now - ft_kt >= 250u) { ev = ek = s > 0 ? 1 : 2; ft_ref = 0; ft_k = 0;
            if (ft_on && R8(RK_MODE) != 3) { ft_js = 2; ft_jt = now; ft_in = 0; ft_ns = 0; ft_jto = (u16)pos; epth = 1; }
            else ev += 6; } }
    if (ft_js == 2) {                                              /* move, re-aimed every sample */
        int dp = p1 - lens, ad = dp < 0 ? -dp : dp, end = 0;
        if (now - ft_jt > 1200u) end = 2;
        else if (!ok || ev == 11 || !ft_on) end = 5;                 /* face lost / another face / row Off: stop aiming */
        else if (m >= 0 && ad < 40) { if (++ft_in >= 3) end = 1; }
        else ft_in = 0;
        if (end) { ft_js = 3; ft_jt = now; ft_ee = (u8)end; if (end < 3) { ft_p3 = 1; ft_p3t = now; } }   /* path 3 armed after end 1 / 2 */
        else if (m >= 0 && p1 && (ms == 1 || ms == 4) && vid) {
            int t = lens + dp * FT_AIM / 100, a, q;
            if (t > lens + FT_JMAX) t = lens + FT_JMAX; if (t < lens - FT_JMAX) t = lens - FT_JMAX;
            a = t - ft_jto; if (a < 0) a = -a; q = pos - ft_jto; if (q < 0) q = -q;
            if (a > 30) jk = 1; else if (q > 30 && (int)ft_jd - q < 20) { jk = 3; t = ft_jto; }
            jg = t; if (jk && (jr = rk_jump_afc(t)) >= 0 && !(jr & 8)) { ft_jto = (u16)t; if (ft_ns < 255) ft_ns++; ev = 15; }
            q = pos - ft_jto; ft_jd = (u16)(q < 0 ? -q : q); } }
    if (ft_ee && !ek) { ek = 4; epth = ft_ee; ft_ee = 0; }
    ft_gc = 0;                                                     /* still-face guard for the next frames */
    if (ft_on && ft_ref && p1 && !s && !ft_js && !ft_rf && now - ft_r0 >= 2000u) { if (!ft_g0) ft_g0 = now; u32 g = now - ft_g0;
        if (ft_gp) { if (now - ft_gp >= 1000u) { ft_gp = 0; ft_g0 = now; } }   /* 1 s pause over: guard again */
        else if (g >= 5000u && (now - ft_gl >= 500u || g >= 15000u)) ft_gp = now | 1;   /* pause once nothing was lowered for 500 ms, at the latest after 15 s */
        ft_gc = !ft_gp; }
    else { ft_g0 = 0; ft_gp = 0; }
    ft_pms = (u8)ms;
    if (!ft_run && !ft_on) return;                                 /* logged in the guided test and with the row On */
    if (afl_busy || afl_len + AFL_ROOM > AFL_CAP) { if (!afl_busy) afl_full = 1; afl_drop++; return; }
    afl_notes();
    u32 dt = now - ft_lw, w26 = R16(AFL_W + 0x26), w22 = R16(AFL_W + 0x22); ft_lw = now; afl_cur = afl_len;
    if (afl_tneed || dt > 255u) { afl_tneed = 0; afl_b(0xf5); afl_h(now); afl_h(now >> 16); dt = 0; }
    afl_b(0xfa); afl_b(dt); afl_b(ok ? (u32)(d > 255 ? 255 : d) : 0); afl_b(ft_ref); afl_b(w26 > 255 ? 255 : w26); afl_b(w22 > 255 ? 255 : w22);
    afl_b((u32)(ms & 15) | (u32)ev << 4); afl_h((u32)lens); afl_b((R8(RK_S + 0x6cd) & 15u) | (u32)(ft_gc | ft_gw << 1 | (ft_js != 0) << 2) << 4); afl_h((u32)p1); ft_gw = 0;
    if (jr >= 0) { afl_b(0xfc); afl_b((u32)jk); afl_b(ft_ns); afl_h((u32)jg); afl_h((u32)lens); afl_b((u32)jr); afl_b((u32)m); }
    if (ek) ft_e(ek, ek == 3 || ek == 6 ? d : m, p1, epth);
    afl_len = afl_cur; afl_last = now;
}
void afl_frame(void)                                              /* lens task, every frame (feat.c rack_lens_tick) */
{
    u32 now = p_ticks(), dt = now - afl_pt; afl_pt = now;
    ft_frame(now); if (ft_run) return;                             /* guided face trigger test: its samples only */
    u32 ph = R32(RK_G + 0x660), rq = (R32(RK_G + 0x628) | R32(RK_G + 0x62c)) != 0, rec = p_recording() != 0;
    int pos = R16(RK_POS), ms = R8(AFL_M), sr = ms == 3 || rq, mv = pos - afl_ppos;   /* round 1: M+0 == 3 is the search; G+0x660 stayed 4 */
    if (mv < 0) mv = -mv;
    { static u8 seen; if (!seen) { seen = 1; mv = 0; } }           /* the first call after the start is not a lens move (no file at every start) */
    if (rec || sr || afl_psr || (ms != 1 && mv >= 2)) afl_hold = now ? now : 1;
    if (!afl_hold || now - afl_hold >= 500u) { afl_hold = 0; afl_gap_n++; afl_gap_t += dt; afl_ppos = (u16)pos; return; }
    if (afl_busy || afl_len + AFL_ROOM > AFL_CAP) { if (!afl_busy) afl_full = 1; afl_drop++; afl_gap_n++; afl_gap_t += dt; return; }
    if (afp_live && afp_snap.pend) afl_pick();
    afl_notes();
    /* 2 Jan: one 60 s clip at 60 lens frames a second must fit. A frame is written when the lens moved, a watched value
     * or the contrast record changed, the search state changed, or 200 ms passed; dt counts from the last written frame. */
    u32 half = (nova_raw_keys() & K_HALF) != 0;
    int must = !afl_wk || pos != afl_ppos || sr != afl_psr || half != afl_wv[AFL_NW] || now - afl_lw >= 200u || afl_gap_n || afl_tneed;
    u16 c6[3] = {0, 0, 0};                                         /* search: area with the largest R+6, that value, R+6 of the centre area */
    if (sr) { for (int i = 0; i < 49; i++) { u16 v = R16(AFL_R + (u32)i * 0x188u + 6); if (v > c6[1]) { c6[1] = v; c6[0] = (u16)i; } }
              c6[2] = R16(AFL_R + 24u * 0x188u + 6);
              if (c6[0] != afl_c6[0] || c6[1] != afl_c6[1] || c6[2] != afl_c6[2]) must = 1; }
    for (int i = 0; !must && i < AFL_NW; i++) { if ((AFL_WT[i].sz & 4) && ms != 4 && ms != 0 && !sr) continue;
        if (((AFL_WT[i].sz & 3) == 1 ? R8(AFL_WT[i].a) : R16(AFL_WT[i].a)) != afl_wv[i]) must = 1; }
    if (!must) return;
    dt = now - afl_lw; afl_lw = now;
    afl_cur = afl_len;
    if (afl_gap_n) { afl_b(0xf1); afl_h(afl_gap_n > 0xffffu ? 0xffffu : afl_gap_n); afl_h(afl_gap_t > 0xffffu ? 0xffffu : afl_gap_t); afl_gap_n = 0; afl_gap_t = 0; afl_tneed = 1; }
    if (afl_tneed || dt > 250u) { afl_tneed = 0; afl_b(0xf5); afl_h(now); afl_h(now >> 16); dt = 0; }
    { u16 st = R16(RK_G + 0x3f4); u8 fl = (u8)((ph & 7u) | (R8(RK_S + 0x6cd) & 7u) << 3 | rq << 6 | rec << 7); int dp = pos - (int)afl_fpos;
      /* 2 Jan (AF hold build): a 20 s clip must fit. Step and flags unchanged and the position within +-127 of the last
       * logged one (afl_fpos): 3 bytes (0xef dt delta) instead of 7. */
      if (afl_fk && st == afl_fs && fl == afl_ff && dp >= -127 && dp <= 127) { afl_b(0xef); afl_b(dt); afl_b((u32)dp); }
      else { afl_b(0xf0); afl_b(dt); afl_h((u32)pos); afl_h(st); afl_b(fl); afl_fs = st; afl_ff = fl; afl_fk = 1; }
      afl_fpos = (u16)pos; }
    for (int i = 0; i < AFL_NW; i++) { if ((AFL_WT[i].sz & 4) && ms != 4 && ms != 0 && !sr) continue;   /* M fields: hold and search */
        u16 v = (AFL_WT[i].sz & 3) == 1 ? R8(AFL_WT[i].a) : R16(AFL_WT[i].a);
        if (afl_wk && v == afl_wv[i]) continue;
        afl_wv[i] = v; afl_b((u32)i); afl_h(v); }
    if (!afl_wk || half != afl_wv[AFL_NW]) { afl_wv[AFL_NW] = (u16)half; afl_b((u32)AFL_NW); afl_h(half); }
    afl_wk = 1;
    if (sr && (c6[0] != afl_c6[0] || c6[1] != afl_c6[1] || c6[2] != afl_c6[2])) { afl_b(0xf6); afl_b(c6[0]); afl_h(c6[1]); afl_h(c6[2]); afl_c6[0] = c6[0]; afl_c6[1] = c6[1]; afl_c6[2] = c6[2]; }
    if (sr != afl_psr) { afl_psr = (u8)sr; afl_dfd(sr ? 1 : 2, pos); }
    afl_ppos = (u16)pos; afl_last = now;
    afl_len = afl_cur;
}
/* text side (NOVA's task): chunks of nova_scratch through fw.c p_fw_* */
int p_fw_open(const char *path); int p_fw_put(const void *s, u32 n); void p_fw_close(void); int nova_fs_ok(void);
static char *afl_p; static int afl_err;
static void afl_fl(void) { u32 n = (u32)(afl_p - nova_scratch); if (n && !afl_err && p_fw_put(nova_scratch, n)) afl_err = 1; afl_p = nova_scratch; }
static void afl_s(const char *t) { while (*t) *afl_p++ = *t++; }
static void afl_d(int v) { *afl_p++ = ' '; if (v < 0) { *afl_p++ = '-'; v = -v; } afl_p += fmt_int(afl_p, v); }
static void afl_x(u32 v, int n) { while (n-- > 0) *afl_p++ = "0123456789abcdef"[v >> (4 * n) & 15]; }
static void afl_eol(void) { *afl_p++ = '\n'; if (afl_p - nova_scratch > NOVA_SCRATCH - 512) afl_fl(); }
static void afl_k(u32 a, u32 n) { afl_s("K "); afl_x(a, 5); *afl_p++ = ':'; for (u32 i = 0; i < n; i++) { if (i && !(i & 31)) { afl_eol(); afl_s("  "); } *afl_p++ = ' '; afl_x(R16(a + 2 * i), 4); } afl_eol(); }
static u8 ftg_st, ftg_clip;                                        /* guided face trigger test: state (ftg_tick), clip 0..3 */
static int afl_write(const char *path, u32 len, u32 now)
{
    const u8 *b = afl_buf; u32 i = 0;
    if (p_fw_open(path)) return -1;
    afl_p = nova_scratch; afl_err = 0;
    afl_s("AFLOG 19 facetrig7 clip"); afl_d(ftg_st >= 2 && ftg_st < 6 ? ftg_clip + 1 : 0); afl_s("/4 on"); afl_d(ft_on); afl_s(" w14"); afl_d(ft_w14); afl_s(" w16"); afl_d(ft_w16); afl_s(" t"); afl_d((int)now); afl_s(" bytes"); afl_d((int)len); afl_s(" dropped"); afl_d((int)afl_drop); afl_eol();
    afl_s("# F dt d dref w26 w22 M ev lens s6cd flags(1 guard 2 clamped 4 move) p1; E kind dref d lref dl p1 sdir scur path(5: 1 search 2 drift 3 after move, +8 refused); J kind(1 aim 3 again) n target lens flags m; G cue clip ms (see G80-STATUS)"); afl_eol();
    afl_s("A"); for (u32 k = 0; k < 49; k++) { u32 r = AFL_R + k * 0x188u; *afl_p++ = ' '; afl_x(R32(r + 0x158), 8); afl_x(R32(r + 0x15c), 8); afl_x(R32(r + 0x160), 8); if ((k & 7) == 7) afl_fl(); } afl_eol();   /* each area's record words +0x158 / +0x15c / +0x160 (grid cell fields): for the area -> screen mapping */
    afl_k(0x4ea6u << 4, 96); afl_k(0x50a6u << 4, 160); afl_k((0x54c0u << 4) | 2, 1);
    while (i < len && !afl_err) {
        u32 t = b[i++];
        if (p_recording()) { afl_err = 2; break; }                /* a recording started: stop writing */
        if (t == 0xf0 || t == 0xef) { static int fp, fst; static u32 f;
                         afl_s("f"); afl_d(b[i]);
                         if (t == 0xf0) { fp = b[i + 1] | b[i + 2] << 8; fst = (i16)(b[i + 3] | b[i + 4] << 8); f = b[i + 5]; i += 6; }
                         else { fp += (signed char)b[i + 1]; i += 2; }
                         afl_d(fp); afl_d(fst);
                         afl_d((int)(f & 7)); afl_d((int)(f >> 3 & 7)); afl_d((int)(f >> 6 & 1)); afl_d((int)(f >> 7)); }
        else if (t == 0xf1) { afl_s("g"); afl_d(b[i] | b[i + 1] << 8); afl_d(b[i + 2] | b[i + 3] << 8); i += 4; }
        else if (t == 0xf5) { afl_s("t"); afl_d((int)(b[i] | b[i + 1] << 8 | b[i + 2] << 16 | (u32)b[i + 3] << 24)); i += 4; }
        else if (t == 0xf2) { afl_s(b[i] == 1 ? "! search start dfd" : "! search stop dfd"); afl_d(b[i + 1]);
                              for (int k = 0; k < 3; k++) afl_d((i16)(b[i + 2 + 2 * k] | b[i + 3 + 2 * k] << 8));
                              afl_s(" pos"); afl_d(b[i + 8] | b[i + 9] << 8); afl_s(" target"); afl_d(b[i + 10] | b[i + 11] << 8);
                              afl_s(" speed"); afl_d(b[i + 12] | b[i + 13] << 8); i += 14; }
        else if (t == 0xf7) { afl_s("P stock"); afl_d(b[i]); afl_s(" nova"); afl_d(b[i + 1]); afl_s(" mode"); afl_d(b[i + 2]); afl_s(" calls"); afl_d(b[i + 3]); afl_s(" n"); afl_d(b[i + 4]);
                              u32 n = b[i + 4], ng = b[i + 9]; afl_s(" site"); afl_d(b[i + 5]); afl_s(" lens"); afl_d((i16)(b[i + 6] | b[i + 7] << 8)); afl_s(" sdir"); afl_d(b[i + 8]);
                              afl_s(" cur"); afl_d(b[i + 10]); afl_s(" tgt"); afl_d(b[i + 11]); afl_s(" G"); i += 12;
                              for (u32 k = 0; k < ng; k++, i += 2) afl_d((i16)(b[i] | b[i + 1] << 8));
                              afl_s(" | idx:pos:state:score:v164:v168");
                              for (u32 k = 0; k < n && i + 12 <= len; k++, i += 12) { afl_d(b[i]); *afl_p++ = ':'; int q = (i16)(b[i + 2] | b[i + 3] << 8); if (q < 0) { *afl_p++ = '-'; q = -q; } afl_p += fmt_int(afl_p, q);
                                  *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 1]); *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 4] | b[i + 5] << 8);
                                  *afl_p++ = ':'; afl_x(b[i + 6] | b[i + 7] << 8 | b[i + 8] << 16 | (u32)b[i + 9] << 24, 8); *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 10] | b[i + 11] << 8);
                                  if (afl_p - nova_scratch > NOVA_SCRATCH - 512) afl_fl(); } }
        else if (t == 0xfa) { afl_s("F"); for (int k = 0; k < 5; k++) afl_d(b[i + k]); afl_d(b[i + 5] & 15); afl_d(b[i + 5] >> 4); afl_d(b[i + 6] | b[i + 7] << 8); afl_d(b[i + 8] & 15); afl_d(b[i + 8] >> 4); afl_d(b[i + 9] | b[i + 10] << 8); i += 11; }   /* face trigger sample */
        else if (t == 0xfc) { afl_s("J"); afl_d(b[i]); afl_d(b[i + 1]); afl_d(b[i + 2] | b[i + 3] << 8); afl_d(b[i + 4] | b[i + 5] << 8); afl_d(b[i + 6]); afl_d(b[i + 7]); i += 8; }   /* face jump sent */
        else if (t == 0xfb) { afl_s("E"); for (int k = 0; k < 3; k++) afl_d(b[i + k]); afl_d(b[i + 3] | b[i + 4] << 8); afl_d(b[i + 5]); afl_d(b[i + 6] | b[i + 7] << 8);
                              afl_d((signed char)b[i + 8]); afl_d((signed char)b[i + 9]); afl_d(b[i + 10]); i += 11; }   /* face trigger event */
        else if (t == 0xf8) { afl_s("G"); afl_d(b[i]); afl_d(b[i + 1]); afl_d((int)(b[i + 2] | b[i + 3] << 8 | b[i + 4] << 16 | (u32)b[i + 5] << 24)); i += 12; }
        else if (t == 0xf9) { afl_s("T"); for (int k = 0; k < 12; k++) afl_d(b[i + k]); i += 12; }
        else if (t == 0xf6) { afl_s("k"); afl_d(b[i]); afl_d(b[i + 1] | b[i + 2] << 8); afl_d(b[i + 3] | b[i + 4] << 8); i += 5; }
        else if (t == 0xf3) { afl_s("p"); for (int k = 0; k < 49; k++, i += 3) { afl_d(b[i] | b[i + 1] << 8); *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 2]); } }
        else if (t <= (u32)AFL_NW) { afl_s("c "); afl_s(t == (u32)AFL_NW ? "half" : AFL_WT[t].nm); afl_d(b[i] | b[i + 1] << 8); i += 2; }
        else { afl_s("? bad record"); afl_eol(); break; }
        afl_eol();
    }
    afl_fl(); p_fw_close();
    return afl_err ? -1 : 0;
}
static void afl_fn(char *f, int n) { f[8] = (char)('0' + n / 100); f[9] = (char)('0' + n / 10 % 10); f[10] = (char)('0' + n % 10); }
static void ftg_tick(u32 now); static u32 ftg_c; static const char *ftg_w;   /* guided test; colour and word of the big text band */
void afl_tick(void)                                               /* NOVA's task */
{
    ftg_tick(p_ticks());
    big_say(ftg_st >= 2 ? ftg_w : 0, ftg_c);                        /* guided test: big word on its colour band */
    static int no = -1, told; static char fn[] = "a:\\AFLOG000.TXT";   /* 3 digits (rc23log: with AFLOG00..98 on the card every file went to AFLOG99 and the next write overwrote the face log) */
    u32 now = p_ticks(), len = afl_len;
    if (afl_full && !told) { told = 1; feat_note("AF log full: stop recording", 3000); }
    if (!len || p_recording()) return;
    /* 1 Jan (aft1log / aft2a: no HUD, no menu): the search for the first free number read every AFLOGnn.TXT in one tick.
     * With 15+ files on the card that kept NOVA's task away for more than the key-task watchdog allows (150 key scans,
     * fw.c key_after), and the watchdog's hud_suspend(1) stays until the next start. Now one file per tick. */
    if (no < 0) { static int pn; char c; if (!nova_fs_ok()) return;
        afl_fn(fn, pn);
        if (pn >= 999 || p_file_read(fn, &c, 1) < 1) no = pn; else pn++;
        return; }
    static u32 afl_tw; if (now - afl_tw < 1000u) return;           /* last write try */
    if (now - afl_last < 1500u && len < AFL_CAP * 3u / 4u) return;   /* 1.5 s after the last record (also after a clip: the camera finishes its file first) */
    afl_tw = now;
    if (!nova_fs_ok()) return;
    afl_fn(fn, no);
    afl_busy = 1; len = afl_len;
    int r = afl_write(fn, len, now);
    if (!r) { afl_drop = 0; afl_len = 0; afl_wk = 0; afl_fk = 0; afl_tneed = 1; afl_full = 0; told = 0; if (no < 999) no++; }
    afl_busy = 0;
    { void hud_suspend(int on); hud_suspend(0); }                   /* a slow card write must not leave the HUD hidden (NOVA's task is alive here) */
    { static int nf; char m[40]; m[0] = 0; s_cat(s_cat(m, r ? "AF log NOT saved: " : "AF log saved: "), fn + 3);
      if (!r || !nf) feat_note(m, 2500);                           /* a failure is said once; the write is tried again every second */
      nf = r != 0; }
}
/* guided face trigger test (NOVA's task, afl_tick): row Guided face trigger On, menu closed. Four clips (8 Jan v6): row Face
 * trigger (test) 1 Off, 2 On, 3 Off, 4 On (set by the test). Each: still face 15 s (SIT STILL, TALK), 3 x LEAN IN 3 s /
 * SIT BACK 4 s, TURN HEAD 3 s (about 30 degrees), LOOK BACK 3 s, STOP REC (about 42 s). ftg_st 0 idle, 1 old log written first, 2 PRESS REC, 3 recording
 * (cues from the record start, G line each), 4 SAVING until this clip's AF log file is written, 5 DONE 20 s, then both
 * rows Off. Words: 11 letters at most, letters of BIG_L; toasts 30 characters at most. */
static const u32 FT_COL[6] = { HUD_PX(0, 90, 255, 255), HUD_PX(255, 220, 0, 255), HUD_PX(255, 0, 0, 255), HUD_PX(255, 255, 255, 255), HUD_PX(255, 0, 200, 255), HUD_PX(0, 200, 0, 255) };   /* blue sit back / still, yellow lean in, red stop, white press rec, magenta saving, green done */
#define FT_NCUE 11
static const struct { const char *w; u8 c, s; } FT_CUE[FT_NCUE] = {   /* big word, then after its 0 the toast; colour FT_COL; cue ends at s seconds */
    {"SIT STILL\0Sit still and face the camera", 0, 3}, {"TALK\0Keep still and talk", 0, 15},
    {"LEAN IN\0Lean in now and hold", 1, 18}, {"SIT BACK\0Sit back now and hold", 0, 22}, {"LEAN IN\0Lean in now and hold", 1, 25},
    {"SIT BACK\0Sit back now and hold", 0, 29}, {"LEAN IN\0Lean in now and hold", 1, 32}, {"SIT BACK\0Sit back now and hold", 0, 36},
    {"TURN HEAD\0Turn your head to one side", 1, 39}, {"LOOK BACK\0Face the camera again", 0, 42}, {"STOP REC\0Stop recording now", 2, 255} };
int ftg_on;                                                        /* row Guided face trigger: 0 Off / 1 On */
static void fpr_say(const char *t, u32 now)                        /* feat_note refuses the same text within 5 s: every other send has a trailing space */
{
    static u32 lt; static const char *lp; static u8 alt; char m[32]; int i = 0;
    if (menu_is_open() || (t == lp && now - lt < 2500u)) return;
    lp = t; lt = now; alt ^= 1;
    while (t[i] && i < 30) { m[i] = t[i]; i++; } if (alt) m[i++] = ' '; m[i] = 0;
    feat_note(m, 3000);
}
static void ftg_tick(u32 now)
{
    static u32 t0; static u8 cue; static char pr[] = "Clip 1/4: press record";
    const char *w, *t;
    if (!ftg_on) { if (ftg_st) { ftg_st = 0; ft_run = 0; ft_on = 0; } return; }
    if (!ftg_st) { if (menu_is_open() || p_recording()) return; ftg_st = 1; ft_run = 1; ftg_clip = 0; t0 = now; return; }
    if (ftg_st == 1) { if (afl_len && now - t0 < 5000u) return; ftg_st = 2; }   /* the log buffer is written first (afl_tick) */
    if (ftg_st == 2) { ft_on = ftg_clip & 1; if (p_recording()) { ftg_st = 3; t0 = now; cue = 0xff; } }
    if (ftg_st == 3 && !p_recording()) { ftg_st = 4; t0 = now; }
    if (ftg_st == 2) { pr[5] = (char)('1' + ftg_clip); w = "PRESS REC"; t = pr; ftg_c = FT_COL[3]; }
    else if (ftg_st == 3) { u32 sec = (now - t0) / 1000u; int q = 0; while (q < FT_NCUE - 1 && sec >= FT_CUE[q].s) q++;
        if (q != cue) { u8 d[12] = { (u8)q, (u8)(ftg_clip + 1), (u8)now, (u8)(now >> 8), (u8)(now >> 16), (u8)(now >> 24) }; cue = (u8)q; afl_note(0, d); }
        w = FT_CUE[q].w; t = w; while (*t) t++; t++; ftg_c = FT_COL[FT_CUE[q].c]; }
    else if (ftg_st == 4) { w = "SAVING"; t = "Saving log, wait"; ftg_c = FT_COL[4];
        if (!afl_len && now - t0 >= 1500u) { if (++ftg_clip < 4) ftg_st = 2; else { ftg_st = 5; t0 = now; } } }
    else { w = "DONE"; t = "Test done. Card to PC"; ftg_c = FT_COL[5];
        if (now - t0 >= 20000u) { ftg_on = 0; ft_on = 0; ftg_st = 0; ft_run = 0; return; } }
    ftg_w = w; fpr_say(t, now);
}
void afst_off(void);
void afs_off(void) { ftg_on = 0; ftg_st = 0; ft_run = 0; ft_on = 0; ft_js = 0; ft_gc = 0; afp_off(); afst_off(); }   /* power-off screen (ovl.c off_tick) */
/* ---- AF NEAR PICK: test rows and log (the Fn, the hook and the pick are feat.c afn_* / afp_*, default build) ----
 * Row AF Near pick (test) Off / Log only / On (On at every power-on, as the default build): feat.c reads afp_mode in
 * afp_pick and hooks the two picker calls only while AF Near acts and the row is not Off. Log only: the pick is computed
 * and logged, S+0x44 keeps the stock area. A pick is logged (P line) when it differs from the last logged one or 0.5 s
 * passed; `calls` counts the picks in between. afl_pick_note runs in the AF task: no file, no screen, no waiting. */
#define AFP_L (0x1dfd2au << 4)                                     /* candidate list (as feat.c) */
#define AFP_AREA(k) ((int)R8(AFP_L + 0x10 + (u32)(k)))
#define AFP_REC(k) (AFL_R + (u32)AFP_AREA(k) * 0x188u)
#define AFP_SCORE(k) ((int)R16(AFP_L + 0x5a + 2u * (u32)(k)))
int afp_mode = 2, afp_gate;                                        /* rows: 0 Off / 1 Log only / 2 On; score gate 0 Off / 1 On */
static u8 afp_lstock = 0xff, afp_lnova = 0xff, afp_ln; static u32 afp_lt;
/* 2 Jan 2027: the parked #7 code below (AF step, step preview, key / pan records) is left out of the test build unless
 * XCF adds -DAF_STEP=1: its rows were gone and it only logged key and pan records; the room goes to the log buffer. */
#define AFST_RA (((0x28010u << 4) | 2) + 4)                        /* return address of the picker call 0x280102 */
#define AFST_RB (((0x28025u << 4) | 0xe) + 4)                      /* ... of 0x28025e */
#ifndef AF_STEP
#define AF_STEP 0
#endif
#if AF_STEP
/* ---- AF STEP (test) + STEP PREVIEW (test), roadmap #7, 1 Jan 2027. NOT camera-tested. ----
 * Step: with the shutter half-pressed and the AFS cycle done (G+0x62c == 2) a press of AF Near / AF Far starts a new
 * focus cycle (row AF step trigger: 1 = G+0x62c = 1, 2 = also G+0x628 = 1, 3 = also the AFS sequence bytes zeroed). The
 * cycle runs as AF Near (lever 0x0600, picker calls hooked: feat.c aff_tick asks afst_active). At its first pick the
 * candidates are split into groups (gap = lens span / 28, at least 100; a group = two or more areas with a score sum
 * above 0; up to 8, nearest first); the current group is the one closest to the lens position at the press, the target
 * the next one nearer / farther. Later picks of the cycle (fine pass) take the group closest to the target's position.
 * Row AF step full scan: the weight gate 0x50ada is 0x7fff during the cycle, so the scan does not stop at the first peak.
 * Preselect: a single press without half-press (350 ms double-tap wait, feat.c) marks the previewed square; AF Near then
 * stays set, and the next half-press picks the group closest to that square's position.
 * Preview: after every pass with the picker hooked (AF Near, a step, and in this build AF Far, list only) NOVA's task
 * draws a square (4 solid HUD elements) on the best-score area of the next nearer and the next farther group. Grey after
 * AFPV_GREY ms or when a pan word moves AFPV_PAN from its value at the pass; gone after AFPV_GONE ms, at the next pass,
 * in a menu, on a photo / movie change. AF task: afst_pick, afst_merge (no file, no screen). All else: NOVA's task;
 * afst_key also runs in the key task. */
#define AFP_POS(k) ((int)(i16)R16(AFP_REC(k) + 6))
#define AFST_GAP 100                                               /* lens units between two groups, fine pass (first pick: span / 28 if larger) */
#define AFPV_GX ((0x1dae35u << 4) | 6)                             /* s16 pan words (AF_PROBE 23 Dec: swing with panning; scale unproven) */
#define AFPV_GY ((0x1dae35u << 4) | 8)
#define AFPV_GREY 3000u
#define AFPV_GONE 10000u
/* 49-Area grid in the image rect, per mille (owner's photo of the LCD, 4:3 image 40,0-680,480; approximate) */
#define AFG_X0 80                                                  /* left edge of column 0 */
#define AFG_Y0 100                                                 /* top edge of row 0 */
#define AFG_W 840                                                  /* width of the 7 columns */
#define AFG_H 800                                                  /* height of the 7 rows */
#define AFG_FILL 91                                                /* a cell's box, % of the pitch */
#define AFPV_AMBER HUD_PX(255, 196, 0, 255)
#define AFPV_GREYC HUD_PX(150, 150, 150, 255)
#define AFPV_WHITE HUD_PX(255, 255, 255, 255)
int afst_trig, afst_full, step_preview;                            /* rows; step_preview 0 Both / 1 Last direction / 2 Off */
static volatile u8 afst_st, afst_req, afst_new, afst_seq;          /* st: 0 idle, 1 armed, 2 cycle runs, 3 preselected */
static u8 afst_dir, afst_bypos, afst_end, afst_tgt, afst_gated, afst_picks, afst_lastw, afst_pre;
static i16 afst_from, afst_pos1, afst_pp; static u32 afst_t0, afst_lp;
static struct { u8 ng, cur, a[8], a2[8][2], old[8]; i16 g[8]; u32 t; } afst_l;   /* a2: second and third best area (0xff none) */       /* groups of the last pass, nearest first: best area, its position */
static int afst_near(const i16 *g, int n, int p) { int b = -1, bd = 0x7fffffff; for (int k = 0; k < n; k++) { int d = g[k] - p; if (d < 0) d = -d; if (d < bd) { bd = d; b = k; } } return b; }
static int afst_groups(const u8 *ord, int m, int gap, i16 *g, u8 *ga, u8 (*a2)[2])
{
    int n = 0;
    for (int a = 0; a < m && n < 8; ) {
        int b = a + 1, best = a; while (b < m && AFP_POS(ord[b - 1]) - AFP_POS(ord[b]) <= gap) b++;
        for (int q = a; q < b; q++) if (AFP_SCORE(ord[q]) > AFP_SCORE(ord[best])) best = q;
        if (b - a >= 2 && a2) { int s1 = -1, s2 = -1;
            for (int q = a; q < b; q++) { if (q == best) continue; if (s1 < 0 || AFP_SCORE(ord[q]) > AFP_SCORE(ord[s1])) { s2 = s1; s1 = q; } else if (s2 < 0 || AFP_SCORE(ord[q]) > AFP_SCORE(ord[s2])) s2 = q; }
            a2[n][0] = s1 < 0 ? 0xff : (u8)AFP_AREA(ord[s1]); a2[n][1] = s2 < 0 ? 0xff : (u8)AFP_AREA(ord[s2]); }
        if (b - a >= 2) {                                          /* rc11log: areas 25..48 always score 0, so a score sum above 0 would drop every subject at the edge */ g[n] = (i16)AFP_POS(ord[best]); ga[n] = (u8)AFP_AREA(ord[best]); n++; }
        a = b; }
    return n;
}
static void afst_merge(const u8 *ord, int m, int gap)            /* AF task: this pick's groups into the list. Groups of earlier passes stay unless this pick's candidates span their position */
{
    i16 g[8]; u8 a[8], a2[8][2]; int n = afst_groups(ord, m, gap, g, a, a2), ng = afst_l.ng, w = 0;
    if (m) { int hi = AFP_POS(ord[0]) + gap, lo = AFP_POS(ord[m - 1]) - gap;
        for (int k = 0; k < ng; k++) { if (afst_l.old[k] && afst_l.g[k] >= lo && afst_l.g[k] <= hi) continue;
            afst_l.g[w] = afst_l.g[k]; afst_l.a[w] = afst_l.a[k]; afst_l.a2[w][0] = afst_l.a2[k][0]; afst_l.a2[w][1] = afst_l.a2[k][1]; afst_l.old[w] = afst_l.old[k]; w++; }
        ng = w; }
    for (int q = 0; q < n; q++) { int k, d;
        for (k = 0; k < ng; k++) { d = afst_l.g[k] - g[q]; if (d < 0) d = -d; if (d <= gap) break; }
        if (k == ng) { if (ng >= 8) continue;
            for (k = ng; k > 0 && afst_l.g[k - 1] < g[q]; k--) { afst_l.g[k] = afst_l.g[k - 1]; afst_l.a[k] = afst_l.a[k - 1]; afst_l.a2[k][0] = afst_l.a2[k - 1][0]; afst_l.a2[k][1] = afst_l.a2[k - 1][1]; afst_l.old[k] = afst_l.old[k - 1]; }
            ng++; }
        afst_l.g[k] = g[q]; afst_l.a[k] = a[q]; afst_l.a2[k][0] = a2[q][0]; afst_l.a2[k][1] = a2[q][1]; afst_l.old[k] = 0; }
    afst_l.ng = (u8)ng;
}
int afst_pick(const u8 *ord, int m, int stock)                     /* AF task (feat.c afp_pick): area to pick, -1 = no step pick */
{
    u32 now = p_ticks(); int run = afst_st == 2, first = afst_new || now - afst_lp >= 1500u, gap; (void)stock;
    afst_lp = now; afst_new = 0;
    if (!afst_trig && step_preview == 2) return -1;
    { int sp = (int)R16(RK_S + 0x0e) - (int)R16(RK_S + 0x0c); if (sp < 0) sp = -sp; gap = sp / 28; if (gap < AFST_GAP) gap = AFST_GAP; }
    if (first) { for (int k = 0; k < 8; k++) afst_l.old[k] = 1; afst_seq++; }
    afst_merge(ord, m, gap); afst_l.t = now;
    if (first) {
        int n = afst_l.ng;
        if (!run) return -1;
        afst_picks = 1;
        if (!n) { afst_end = 4; afst_tgt = 0xff; return -1; }
        int c = afst_near(afst_l.g, n, afst_bypos ? afst_pp : afst_from), t = c, in = 0;
        if (!afst_bypos) { t = afst_dir == 2 ? c - 1 : c + 1; if (t < 0 || t >= n) { t = c; afst_end = afst_dir; } }
        for (int q = 0; q < m; q++) if (AFP_AREA(ord[q]) == afst_l.a[t]) in = 1;
        if (!in) { afst_end = 4; afst_tgt = 0xff; return -1; }      /* the target is a group of an earlier pass that this scan did not reach */
        afst_tgt = (u8)t; afst_pos1 = afst_l.g[t]; return afst_l.a[t]; }
    if (run && afst_tgt != 0xff) {                                 /* fine pass: the group (else the area) closest to the target */
        i16 g[8]; u8 a[8]; int n = afst_groups(ord, m, AFST_GAP, g, a, 0), c, d; if (afst_picks < 255) afst_picks++;
        if (n) { c = afst_near(g, n, afst_pos1); d = g[c] - afst_pos1; if (d < 0) d = -d; if (d <= 3 * AFST_GAP) return a[c]; }
        for (c = -1, d = 3 * AFST_GAP + 1, n = 0; n < m; n++) { int e = AFP_POS(ord[n]) - afst_pos1; if (e < 0) e = -e; if (e < d) { d = e; c = n; } }
        if (c >= 0) return AFP_AREA(ord[c]); }
    return -1;
}
/* ---- AF step: NOVA's task ---- */
static hud_elem *pv_e[8]; static u8 pv_on, pv_grey, pv_seq, pv_a[2], pv_gi[2]; static u32 pv_t, pv_end, pv_sig, pv_qt; static i16 pv_b[2]; static u16 pv_peak;
static void afst_stop(int why)
{
    u32 dt = (p_ticks() - afst_t0) >> 4; int was = afst_st;
    u8 d[12] = { (u8)why, (u8)afst_trig, (u8)(afst_dir | (afst_bypos ? 4 : 0)), afst_l.ng, afst_l.cur, afst_tgt, afst_end, afst_picks, R8(RK_G + 0x62c), R8(RK_G + 0x628), (u8)(dt > 255 ? 255 : dt), (u8)afst_full };
    afst_st = 0; afst_pre = 0; afst_req = 0; afl_note(0, d);
    if (was == 2 && why == 1) { const char *t = !afst_picks ? "AF step: no new scan" : afst_end == 2 ? "Nearest subject" : afst_end == 1 ? "Farthest subject" : afst_end == 4 ? "AF step: no subject found" : 0; if (t) feat_note(t, 1500); }
}
int afst_key(int w)                                                /* key task / NOVA's task: AF Far (0) / AF Near (1) pressed; 1 = taken as a step */
{
    afst_lastw = (u8)w;
    if (!afst_trig || !afp_mode) return 0;
    if (afst_st == 1 || afst_st == 2) return 1;                    /* a cycle runs: no hold, no lock */
    if (!(nova_raw_keys() & K_HALF) || R16(RK_G + 0x62c) != 2) return 0;
    afst_req = w ? 2 : 1; return 1;
}
void afst_single(int w)                                            /* NOVA's task (feat.c aff_tick): one short press, no second within 350 ms */
{
    int side = w ? 0 : 1; afst_lastw = (u8)w;
    if (!afst_trig || !afp_mode || afst_st == 1 || afst_st == 2 || (nova_raw_keys() & K_HALF)) return;
    if (afst_st == 3 && afst_pre == (w ? 2 : 1)) { afst_stop(7); return; }   /* the same button again: preselect off */
    if (!pv_on || pv_a[side] == 0xff) return;
    afst_pre = w ? 2 : 1; afst_pp = afst_l.g[pv_gi[side]]; afst_end = 0; afst_t0 = p_ticks(); pv_end = afst_t0 + AFPV_GONE; afst_st = 3;
}
int afst_active(void)                                              /* NOVA's task, every aff_tick: 1 = AF Near must act now */
{
    u32 now = p_ticks(), c = R16(RK_G + 0x62c); int half = (nova_raw_keys() & K_HALF) != 0;
    { static u8 lc; if (c == 1 && (lc == 0 || lc == 2)) afst_new = 1; lc = (u8)c; }   /* a focus cycle starts: its first pick builds the group list */
    { extern volatile u32 fnk_own; u32 p_keyw(int i); static u32 lk, ok, lz[3]; u32 k = nova_raw_keys(), z[3] = { p_keyw(0), p_keyw(1), p_keyw(2) }; ok |= k;   /* rc13log: no Fn press reached NOVA during a held half-press: log what the key hook and the camera see */
      if (k != lk) { u32 w[3] = { k, ok, fnk_own }; lk = k; ok = k; afl_note(3, (const u8 *)w); }
      if (z[0] != lz[0] || z[1] != lz[1] || z[2] != lz[2]) { lz[0] = z[0]; lz[1] = z[1]; lz[2] = z[2]; afl_note(4, (const u8 *)z); }
      { static u32 lw[9]; for (int i = 3; i < 12; i++) { u32 v = p_keyw(i); if (v != lw[i - 3]) { u32 w[3] = { (u32)i, v, lw[i - 3] }; lw[i - 3] = v; afl_note(5, (const u8 *)w); break; } } } }   /* rc14log: which controls reach the camera while the half-press is held (dials, other buttons) */
    if (afst_trig && afst_full && !afst_gated && R16(AFL_LEVER) == 0x0600 && R16(AFST_GATE) == 256) { p_poke16(AFST_GATE, 0x7fff); afst_gated = 1; }   /* rc13log: after AF Near the list had one group: the whole range is scanned whenever AF Near acts */
    else if (afst_gated && (!afst_trig || !afst_full || (afst_st == 0 && R16(AFL_LEVER) != 0x0600))) { if (R16(AFST_GATE) == 0x7fff) p_poke16(AFST_GATE, 256); afst_gated = 0; }
    if (!afst_trig) { if (afst_st) afst_stop(9); afst_req = 0; return 0; }
    if (afst_st == 0) {
        u8 r = afst_req; afst_req = 0; if (!r) return 0;
        afst_dir = r; afst_bypos = 0; afst_end = 0; afst_picks = 0; afst_tgt = 0xff; afst_from = (i16)R16(RK_POS); afst_t0 = now; afst_st = 1; return 1; }
    if (afst_st == 1) {                                            /* the call before this one asked for AF Near: lever and hook are in now */
        if (R16(AFL_LEVER) != 0x0600) { if (now - afst_t0 >= 500u) afst_stop(4); return afst_st != 0; }
        if (afst_full && R16(AFST_GATE) == 256) { p_poke16(AFST_GATE, 0x7fff); afst_gated = 1; }
        if (afst_trig == 3) { R8(AFST_SQ) = 0; R8(AFST_SQ + 1) = 0; }
        if (afst_trig >= 2 && afst_trig != 3) R16(RK_G + 0x628) = 1;
        afst_new = 1; R16(RK_G + 0x62c) = 1; afst_t0 = now; afst_st = 2; return 1; }
    if (afst_st == 3) {                                            /* preselected: AF Near stays set until the half-press */
        if (!pv_on) { afst_stop(6); return 0; }
        if (R16(AFL_LEVER) == 0x0600) {
            if (afst_full && !afst_gated && R16(AFST_GATE) == 256) { p_poke16(AFST_GATE, 0x7fff); afst_gated = 1; }
            if (half) { afst_dir = afst_pre; afst_bypos = 1; afst_picks = 0; afst_tgt = 0xff; afst_new = 1; afst_t0 = now; afst_st = 2; } }
        return 1; }
    if (!half) afst_stop(2);
    else if (now - afst_t0 >= 300u && c == 2) afst_stop(1);
    else if (now - afst_t0 >= 5000u) afst_stop(3);
    return afst_st != 0;
}
int afst_far(void) { return step_preview != 2; }                   /* feat.c: hook the picker calls while AF Far acts too (group list for the preview, no pick change) */
void afst_off(void) { if (afst_st) afst_stop(8); if (afst_gated) { if (R16(AFST_GATE) == 0x7fff) p_poke16(AFST_GATE, 256); afst_gated = 0; } }
/* ---- step preview: NOVA's task (ovl.c) ---- */
void afst_hud_setup(void) { afst_tgt = 0xff; afst_trig = 0; afst_full = 0; step_preview = 2;   /* 2 Jan: #7 parked, its three rows are gone; trigger Off, full scan Off, preview Off = the step code does nothing */
    pv_a[0] = pv_a[1] = 0xff; for (int i = 0; i < 8; i++) { pv_e[i] = hud_add_solid(40, (i & 2) ? 4 : 68, (i & 2) ? 48 : 4, AFPV_AMBER); if (pv_e[i]) { pv_e[i]->info = 1; pv_e[i]->force = 1; } }   /* force: rc12log video, with the half-press held only the bottom and right bar of a square showed */ }
static int pv_area(int gi, int cur)                                /* the group's best area whose record does not now show the current subject (rc13log: the centre area carried the far peak at the first pick and the near one at the end) */
{
    for (int j = 0; j < 3; j++) { int ar = j ? afst_l.a2[gi][j - 1] : afst_l.a[gi]; if (ar >= 49) continue;
        u32 r = AFL_R + (u32)ar * 0x188u; int d = (i16)R16(r + 6) - afst_l.g[cur]; if (d < 0) d = -d;
        if (!(R8(r) == 1 && d <= 2 * AFST_GAP)) return ar; }
    return afst_l.a[gi];
}
static void pv_bar(int i, int x, int y, int w, int h, u32 col) { hud_elem *e = pv_e[i]; if (!e) return; e->w = w; e->h = h; e->solid = col; hud_place(e, x, y); e->seq++; e->want = 1; }
static void pv_box(int s, int area, u32 col, int heavy, u8 *xy)  /* s 0 nearer / 1 farther; heavy: nearer = thick bottom bar, farther = thick top bar */
{
    int x0, y0, x1, y1; hud_image_rect(&x0, &y0, &x1, &y1);
    int W = x1 - x0, H = y1 - y0, pw = W * AFG_W / 7000, ph = H * AFG_H / 7000, w = (pw * AFG_FILL / 100) & ~3, h = ph * AFG_FILL / 100;
    /* area -> cell (row * 7 + column), from the A line of rc12log (record word +0x15c, low half = cell number, +0x160 = row):
     * 0 centre, 1 left, 2 right, 3 above, 4 below, 5..8 the corners of the inner 3x3, 9..24 the 5x5 ring clockwise from its
     * top left, 25..47 the outer ring clockwise from row 0 column 1, 48 the top left corner */
    static const u8 cell[49] = { 24, 23, 25, 17, 31, 16, 18, 30, 32, 9, 10, 11, 12, 19, 26, 33, 40, 39, 38, 37, 36, 29, 22, 15, 8,
                                 1, 2, 3, 4, 5, 6, 13, 20, 27, 34, 41, 48, 47, 46, 45, 44, 43, 42, 35, 28, 21, 14, 7, 0 };
    int gc = cell[area] % 7, gr = cell[area] / 7;
    int x = (x0 + W * AFG_X0 / 1000 + W * AFG_W * gc / 7000 + (pw - w) / 2 + 2) & ~3, y = y0 + H * AFG_Y0 / 1000 + H * AFG_H * gr / 7000 + (ph - h) / 2;
    int tt = heavy && s ? 8 : 4, tb = heavy && !s ? 8 : 4;
    if (w < 16 || h < 16) return;
    pv_bar(s * 4, x, y, w, tt, col); pv_bar(s * 4 + 1, x, y + h - tb, w, tb, col);
    pv_bar(s * 4 + 2, x, y + tt, 4, h - tt - tb, col); pv_bar(s * 4 + 3, x + w - 4, y + tt, 4, h - tt - tb, col);
    xy[0] = (u8)(x >> 2); xy[1] = (u8)(y >> 2);
}
void afst_hud_tick(u32 now)
{
    int gx = (i16)R16(AFPV_GX), gy = (i16)R16(AFPV_GY), hr = hud_hidden_reason(), mv = hud_style() & HUD_ST_MOVIE; static int lmv;
    int gone = menu_is_open() || hr == HUD_HIDE_MENU || hr == HUD_HIDE_APP || hr == HUD_HIDE_SCREEN || mv != lmv || step_preview == 2; lmv = mv;
    if (pv_seq != afst_seq) {                                      /* a new pass: the old squares go; the new ones come when the picks have been quiet for 250 ms */
        if (now - afst_l.t >= 250u && afst_st != 2 && R16(RK_G + 0x62c) != 1) { pv_seq = afst_seq; afst_l.cur = afst_l.ng ? (u8)afst_near(afst_l.g, afst_l.ng, (i16)R16(RK_POS)) : 0xff;   /* rc11log: the camera's pick is often an index above 48, so the current group is the one at the lens position */
             pv_on = 1; pv_grey = 0; pv_t = afst_l.t; pv_end = pv_t + AFPV_GONE; pv_b[0] = (i16)gx; pv_b[1] = (i16)gy; pv_peak = 0; pv_qt = now; }
        else pv_on = 0; }
    if (pv_on) {
        int d = gx - pv_b[0], e = gy - pv_b[1]; if (d < 0) d = -d; if (e < 0) e = -e; if (e > d) d = e; if (d > 0xffff) d = 0xffff; if (d > pv_peak) pv_peak = (u16)d;
        if (!pv_grey) { if (d >= AFPV_PAN) pv_grey = 2; else if (now - pv_t >= AFPV_GREY) pv_grey = 1; }
        if (gone || (int)(now - pv_end) >= 0) pv_on = 0;
    }
    { if (now - pv_qt >= 500u) { u8 q[12] = { 6, (u8)gx, (u8)(gx >> 8), (u8)gy, (u8)(gy >> 8), (u8)pv_peak, (u8)(pv_peak >> 8), (u8)pv_b[0], (u8)(pv_b[0] >> 8), (u8)pv_b[1], (u8)(pv_b[1] >> 8), 0 }; pv_qt = now; afl_note(2, q); } }
    int cur = afst_l.cur, ng = afst_l.ng, aN = 0xff, aF = 0xff;
    if (pv_on && cur < ng) {
        if (cur > 0 && !(step_preview == 1 && !afst_lastw)) { aN = pv_area(cur - 1, cur); pv_gi[0] = (u8)(cur - 1); }
        if (cur + 1 < ng && !(step_preview == 1 && afst_lastw)) { aF = pv_area(cur + 1, cur); pv_gi[1] = (u8)(cur + 1); } }
    pv_a[0] = (u8)aN; pv_a[1] = (u8)aF;
    u32 sig = (u32)aN | (u32)aF << 8 | (u32)pv_grey << 16 | (u32)(afst_st == 3 ? afst_pre : 0) << 18 | (u32)step_preview << 20 | (u32)pv_on << 24;
    if (sig == pv_sig) return;
    pv_sig = sig;
    u8 q[12] = { (u8)(pv_on ? 1 : 4), (u8)aN, (u8)aF, 0, 0, 0, 0, (u8)((cur & 15) | ng << 4), (u8)(afst_st == 3 ? afst_pre : 0), pv_grey, (u8)(pv_peak >> 4 > 255 ? 255 : pv_peak >> 4), 0 };
    for (int sd = 0; sd < 2; sd++) {
        int a = sd ? aF : aN, pre = afst_st == 3 && afst_pre == (sd ? 1 : 2);
        if (a == 0xff) { for (int k = 0; k < 4; k++) if (pv_e[sd * 4 + k]) hud_show(pv_e[sd * 4 + k], 0); }
        else pv_box(sd, a, pre ? AFPV_WHITE : pv_grey ? AFPV_GREYC : AFPV_AMBER, step_preview == 0, q + 3 + 2 * sd); }
    afl_note(2, q);
}
#else
static const u8 afst_st, afst_dir, afst_bypos, afst_tgt = 0xff; static const struct { u8 ng, cur; i16 g[8]; } afst_l;   /* afl_pick_note: no step */
int afst_pick(const u8 *ord, int m, int stock) { (void)ord; (void)m; (void)stock; return -1; }
int afst_key(int w) { (void)w; return 0; }
void afst_single(int w) { (void)w; }
int afst_active(void) { return 0; }
int afst_far(void) { return 0; }
void afst_off(void) {}
void afst_hud_setup(void) { big_e = hud_add_solid(40, 720, BIG_H, 1u); if (big_e) big_e->force = 1; }   /* big text band (big_say); not info: stays in the "no info" DISP view */
void afst_hud_tick(u32 now) { (void)now; }
#endif
void afl_pick_arm(void) { if (!afp_live) { afp_snap.pend = 0; afp_snap.calls = 0; afp_live = 1; } }   /* NOVA's task, before the hook goes in */
void afl_pick_note(int stock, int pick, int mode, const u8 *ord, int m, u32 lr)   /* AF task (feat.c afp_pick) */
{
    u32 now = p_ticks(); int step = afst_st == 2;
    if (afp_live && !afp_snap.pend && (step || stock != afp_lstock || pick != afp_lnova || m != afp_ln || now - afp_lt >= 500u)) {
        afp_lstock = (u8)stock; afp_lnova = (u8)pick; afp_ln = (u8)m; afp_lt = now;
        afp_snap.stock = (u8)stock; afp_snap.nova = (u8)pick; afp_snap.mode = (u8)mode; afp_snap.n = (u8)m;
        for (int q = 0; q < m; q++) { int k = ord[q]; u32 r = AFP_REC(k); afp_cand *c = &afp_snap.c[q];
            c->idx = (u8)AFP_AREA(k); c->st = R8(r); c->pos = (i16)R16(r + 6); c->score = (u16)AFP_SCORE(k); c->v164 = R32(r + 0x164); c->v168 = R16(r + 0x168); }
        lr &= ~1u; afp_snap.site = lr == AFST_RA ? 1 : lr == AFST_RB ? 2 : 0; afp_snap.lens = (i16)R16(RK_POS);
        afp_snap.sdir = step ? (u8)(afst_dir | (afst_bypos ? 4 : 0)) : 0; afp_snap.ng = afst_l.ng; afp_snap.cur = afst_l.cur; afp_snap.tgt = step ? afst_tgt : 0xff;
        for (int k = 0; k < 8; k++) afp_snap.g[k] = afst_l.g[k];
        afp_snap.calls = 0; afp_snap.pend = 1; }
    else if (afp_live && afp_snap.calls < 255) afp_snap.calls++;
}
#define AFP_GATE ((0x50b8u << 4) | 0xe)                            /* u16: lowest score that may set the near / far reference (stock 768) */
void afp_apply(void)                                               /* NOVA's task: a row changed (the hook follows afp_mode in feat.c aff_tick) */
{
    u16 g = R16(AFP_GATE), w = afp_gate ? 0 : 768;
    if (g != 768 && g != 0) { if (afp_gate) { afp_gate = 0; feat_note("AF Near score gate: AF data differs, nothing written", 3000); } }
    else if (g != w) p_poke16(AFP_GATE, w);
}
void afp_off(void) { if (afp_gate) { afp_gate = 0; afp_apply(); } }   /* power-off screen: score gate back (the hook: feat.c aff_off) */
#endif
