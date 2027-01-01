/* aflog.c -- G80 AF logger, test builds only (XCF=-DAF_LOG=1); empty otherwise. Not in gen/mkstrings.py: its texts are
 * log lines, not menu texts. */
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
#include "feat.h"
#include "menu.h"
#define RK_S    (0x1df584u << 4)                                   /* AF engine struct (as feat.c) */
#define RK_G    ((0x20babbu << 4) | 0xc)                           /* lens glue */
#define RK_MODE (0x1d8fbbu << 4)                                   /* focus mode byte: 3 MF */
#define RK_POS  (RK_G + 0x4e6)                                     /* true lens position (lens reply) */
#define R8(a)  (*(volatile u8 *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define R32(a) (*(volatile u32 *)(a))
int p_recording(void); void feat_note(const char *m, u32 ms);
extern int afs_mode;
void afp_off(void);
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
#define AFL_CAP 0x6000u
#define AFL_ROOM 480u
#define AFL_W ((0x1dfd21u << 4) | 8)                               /* wobble work struct */
#define AFL_M ((0x1d8fb4u << 4) | 0xc)                             /* AF sequence state */
#define AFL_R (RK_S + 0x800)                                       /* per-area records, 0x188 each */
#define AFL_B (0x4eaeu << 4)                                        /* monitor parameter block B (video, AF log round 1) */
#define AFL_VTAB (0x50aau << 4)                                    /* video AF speed table (feat.c AFV_TAB) */
#define AFL_LEVER (0x50a6u << 4)                                   /* near / far rule lever (feat.c AFF_LEVER) */
typedef struct { u32 a; u8 sz; char nm[7]; } afl_wt;               /* sz 1 / 2 bytes; + 4: only while M+0 is 4 or 0 (hold) */
static const afl_wt AFL_WT[] = {
    {AFL_M, 1, "Mst"}, {AFL_M + 1, 1, "Msub"}, {AFL_M + 0x1e, 2, "Mc1e"}, {AFL_M + 0x20, 2, "Mc20"},
    {AFL_W + 4, 2, "Wstep"}, {AFL_W + 8, 2, "W08"}, {AFL_W + 0xc, 2, "Wper"}, {AFL_W + 0x10, 2, "W10"}, {AFL_W + 0x12, 2, "W12"},
    {AFL_W + 0x14, 2, "W14"}, {AFL_W + 0x16, 2, "W16"}, {AFL_W + 0x1c, 2, "W1c"}, {AFL_W + 0x1e, 2, "W1e"}, {AFL_W + 0x20, 2, "W20"},
    {AFL_W + 0x22, 2, "W22"}, {AFL_W + 0x24, 2, "W24"}, {AFL_W + 0x26, 2, "W26"}, {AFL_W + 0x70, 2, "W70"}, {AFL_W + 0x72, 2, "W72"},
    {AFL_W - 0xc, 2, "flg0"}, {AFL_W - 0xa, 2, "flg2"}, {AFL_W - 8, 2, "flg4"}, {AFL_W - 0x3c, 1, "Wmode"}, {AFL_W - 0x88, 2, "area"},
    {RK_S + 0x4a, 2, "tgt"}, {RK_S + 0x211, 1, "rule"}, {RK_S + 0x6fc, 1, "srch"}, {RK_S + 0x212, 2, "tmo"},
    {RK_S + 0x6d4, 2, "affps"}, {RK_S + 0x6d6, 2, "affp2"}, {RK_S + 0x0c, 2, "lim0"}, {RK_S + 0x0e, 2, "lim1"},
    {RK_G + 0x3f2, 2, "per"}, {RK_G + 0x3f0, 2, "cmdt"}, {RK_G + 0x43c, 1, "fmode"}, {RK_G + 0x265, 1, "scene"},
    {RK_G + 0x660, 2, "phase"}, {RK_G + 0x662, 2, "phas2"}, {AFL_LEVER, 2, "lever"}, {AFL_B + 0xc, 2, "Bstep"}, {AFL_B + 8, 2, "Blow"}, {RK_G + 0x67c, 2, "g67c"},
    {RK_S + 0x718, 2, "s718"}, {RK_S + 0x71a, 2, "s71a"},
    {AFL_M + 2, 6, "M02"}, {AFL_M + 4, 6, "M04"}, {AFL_M + 6, 6, "M06"}, {AFL_M + 8, 6, "M08"}, {AFL_M + 0xa, 6, "M0a"}, {AFL_M + 0xc, 6, "M0c"}, {AFL_M + 0xe, 6, "M0e"},
    {AFL_M + 0x10, 6, "M10"}, {AFL_M + 0x12, 6, "M12"}, {AFL_M + 0x14, 6, "M14"}, {AFL_M + 0x16, 6, "M16"}, {AFL_M + 0x18, 6, "M18"}, {AFL_M + 0x1a, 6, "M1a"}, {AFL_M + 0x1c, 6, "M1c"},
    {AFL_M + 0x22, 6, "M22"}, {AFL_M + 0x24, 6, "M24"}, {AFL_M + 0x26, 6, "M26"}, {AFL_M + 0x28, 6, "M28"}, {AFL_M + 0x2a, 6, "M2a"}, {AFL_M + 0x2c, 6, "M2c"}, {AFL_M + 0x2e, 6, "M2e"},
    {AFL_VTAB + 4, 2, "vtab2"}, {AFL_B + 0xa, 2, "B0a"}, {AFL_B + 0x1e, 2, "B1e"},
    {RK_G + 0x628, 2, "rq628"}, {RK_G + 0x62a, 2, "rq62a"}, {RK_G + 0x62c, 2, "rq62c"}, {RK_G + 0x62e, 2, "rq62e"},
    {RK_G + 0x2a2a, 1, "g5e6"}, {RK_G + 0x29cc, 1, "g588"}, {RK_G + 0x29ce, 1, "g58a"}, {RK_MODE, 1, "mode"},
};
#define AFL_NW ((int)(sizeof AFL_WT / sizeof AFL_WT[0]))
static u8 afl_buf[AFL_CAP] __attribute__((section(".g80afl")));   /* NOLOAD, after .bss: not zeroed (afl_len is) */
static volatile u32 afl_len, afl_busy, afl_drop, afl_last, afl_full;
static u16 afl_wv[sizeof AFL_WT / sizeof AFL_WT[0] + 1]; static u8 afl_wk;   /* + 1: virtual value AFL_NW = shutter half-press */
static u32 afl_lw; static u16 afl_c6[3];                          /* last written frame; last contrast record */
static u32 afl_pt, afl_hold, afl_gap_n, afl_gap_t; static u16 afl_ppos; static u8 afl_psr, afl_tneed = 1;
static u32 afl_cur;                                               /* lens task's write position; afl_len follows when a frame is complete */
static void afl_b(u32 v) { afl_buf[afl_cur++] = (u8)v; }
static void afl_h(u32 v) { afl_b(v); afl_b(v >> 8); }
/* AF Near pick (test): snapshot the hook left (afp_pick, AF task); the lens task copies it into the ring */
#define AFP_MAXC 49
typedef struct { u8 idx, st; i16 pos; u16 score, v168; u32 v164; } afp_cand;
static struct { volatile u8 pend; u8 stock, nova, mode, n, calls; afp_cand c[AFP_MAXC]; } afp_snap __attribute__((section(".g80afl")));
static volatile u8 afp_live;                                       /* 1 once afp_snap.pend is initialised (NOLOAD section) */
static void afl_pick(void)                                         /* 0xf7 stock nova mode calls n + n x (idx st pos score v164 v168) */
{
    u32 n = afp_snap.n > AFP_MAXC ? AFP_MAXC : afp_snap.n;
    if (afl_len + AFL_ROOM + 8u + 12u * n > AFL_CAP) { afp_snap.pend = 0; return; }
    afl_cur = afl_len;
    afl_b(0xf7); afl_b(afp_snap.stock); afl_b(afp_snap.nova); afl_b(afp_snap.mode); afl_b(afp_snap.calls); afl_b(n);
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
void afl_frame(void)                                              /* lens task, every frame (feat.c rack_lens_tick) */
{
    u32 now = p_ticks(), dt = now - afl_pt; afl_pt = now;
    u32 ph = R32(RK_G + 0x660), rq = (R32(RK_G + 0x628) | R32(RK_G + 0x62c)) != 0, rec = p_recording() != 0;
    int pos = R16(RK_POS), ms = R8(AFL_M), sr = ms == 3 || rq, mv = pos - afl_ppos;   /* round 1: M+0 == 3 is the search; G+0x660 stayed 4 */
    if (mv < 0) mv = -mv;
    { static u8 seen; if (!seen) { seen = 1; mv = 0; } }           /* the first call after the start is not a lens move (no file at every start) */
    if (rec || sr || afl_psr || (ms != 1 && mv >= 2)) afl_hold = now ? now : 1;
    if (!afl_hold || now - afl_hold >= 500u) { afl_hold = 0; afl_gap_n++; afl_gap_t += dt; afl_ppos = (u16)pos; return; }
    if (afl_busy || afl_len + AFL_ROOM > AFL_CAP) { if (!afl_busy) afl_full = 1; afl_drop++; afl_gap_n++; afl_gap_t += dt; return; }
    if (afp_live && afp_snap.pend) afl_pick();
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
    afl_b(0xf0); afl_b(dt); afl_h((u32)pos); afl_h(R16(RK_G + 0x3f4));
    afl_b((ph & 7u) | (R8(RK_S + 0x6cd) & 7u) << 3 | rq << 6 | rec << 7);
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
static int afl_write(const char *path, u32 len, u32 now)
{
    const u8 *b = afl_buf; u32 i = 0;
    if (p_fw_open(path)) return -1;
    afl_p = nova_scratch; afl_err = 0;
    afl_s("AFLOG 4 steadiness"); afl_d(afs_mode); afl_s(" t"); afl_d((int)now); afl_s(" bytes"); afl_d((int)len); afl_s(" dropped"); afl_d((int)afl_drop); afl_eol();
    afl_s("# f dt pos step phase drive req rec | c name value | k area max centre | P pick | g frames ms | t ms | ! event | p peak:state x49 | K consts"); afl_eol();
    afl_k(0x4ea6u << 4, 96); afl_k(0x50a6u << 4, 160); afl_k((0x54c0u << 4) | 2, 1);
    while (i < len && !afl_err) {
        u32 t = b[i++];
        if (p_recording()) { afl_err = 2; break; }                /* a recording started: stop writing */
        if (t == 0xf0) { afl_s("f"); afl_d(b[i]); afl_d(b[i + 1] | b[i + 2] << 8); afl_d((i16)(b[i + 3] | b[i + 4] << 8));
                         u32 f = b[i + 5]; afl_d((int)(f & 7)); afl_d((int)(f >> 3 & 7)); afl_d((int)(f >> 6 & 1)); afl_d((int)(f >> 7)); i += 6; }
        else if (t == 0xf1) { afl_s("g"); afl_d(b[i] | b[i + 1] << 8); afl_d(b[i + 2] | b[i + 3] << 8); i += 4; }
        else if (t == 0xf5) { afl_s("t"); afl_d((int)(b[i] | b[i + 1] << 8 | b[i + 2] << 16 | (u32)b[i + 3] << 24)); i += 4; }
        else if (t == 0xf2) { afl_s(b[i] == 1 ? "! search start dfd" : "! search stop dfd"); afl_d(b[i + 1]);
                              for (int k = 0; k < 3; k++) afl_d((i16)(b[i + 2 + 2 * k] | b[i + 3 + 2 * k] << 8));
                              afl_s(" pos"); afl_d(b[i + 8] | b[i + 9] << 8); afl_s(" target"); afl_d(b[i + 10] | b[i + 11] << 8);
                              afl_s(" speed"); afl_d(b[i + 12] | b[i + 13] << 8); i += 14; }
        else if (t == 0xf7) { afl_s("P stock"); afl_d(b[i]); afl_s(" nova"); afl_d(b[i + 1]); afl_s(" mode"); afl_d(b[i + 2]); afl_s(" calls"); afl_d(b[i + 3]); afl_s(" n"); afl_d(b[i + 4]);
                              u32 n = b[i + 4]; i += 5; afl_s(" | idx:pos:state:score:v164:v168");
                              for (u32 k = 0; k < n && i + 12 <= len; k++, i += 12) { afl_d(b[i]); *afl_p++ = ':'; int q = (i16)(b[i + 2] | b[i + 3] << 8); if (q < 0) { *afl_p++ = '-'; q = -q; } afl_p += fmt_int(afl_p, q);
                                  *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 1]); *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 4] | b[i + 5] << 8);
                                  *afl_p++ = ':'; afl_x(b[i + 6] | b[i + 7] << 8 | b[i + 8] << 16 | (u32)b[i + 9] << 24, 8); *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 10] | b[i + 11] << 8);
                                  if (afl_p - nova_scratch > NOVA_SCRATCH - 512) afl_fl(); } }
        else if (t == 0xf6) { afl_s("k"); afl_d(b[i]); afl_d(b[i + 1] | b[i + 2] << 8); afl_d(b[i + 3] | b[i + 4] << 8); i += 5; }
        else if (t == 0xf3) { afl_s("p"); for (int k = 0; k < 49; k++, i += 3) { afl_d(b[i] | b[i + 1] << 8); *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 2]); } }
        else if (t <= (u32)AFL_NW) { afl_s("c "); afl_s(t == (u32)AFL_NW ? "half" : AFL_WT[t].nm); afl_d(b[i] | b[i + 1] << 8); i += 2; }
        else { afl_s("? bad record"); afl_eol(); break; }
        afl_eol();
    }
    afl_fl(); p_fw_close();
    return afl_err ? -1 : 0;
}
void afl_tick(void)                                               /* NOVA's task */
{
    static u32 tw; static int no = -1, told; static char fn[] = "a:\\AFLOG00.TXT";
    u32 now = p_ticks(), len = afl_len;
    if (afl_full && !told) { told = 1; feat_note("AF log full: stop recording to save it", 3000); }
    if (!len || p_recording()) return;
    /* 1 Jan (aft1log / aft2a: no HUD, no menu): the search for the first free number read every AFLOGnn.TXT in one tick.
     * With 15+ files on the card that kept NOVA's task away for more than the key-task watchdog allows (150 key scans,
     * fw.c key_after), and the watchdog's hud_suspend(1) stays until the next start. Now one file per tick. */
    if (no < 0) { static int pn; char c; if (!nova_fs_ok()) return;
        fn[8] = (char)('0' + pn / 10); fn[9] = (char)('0' + pn % 10);
        if (pn >= 99 || p_file_read(fn, &c, 1) < 1) no = pn; else pn++;
        return; }
    if (now - tw < 1000u) return;
    if (now - afl_last < 1500u && len < AFL_CAP * 3u / 4u) return;
    tw = now;
    if (!nova_fs_ok()) return;
    fn[8] = (char)('0' + no / 10); fn[9] = (char)('0' + no % 10);
    afl_busy = 1; len = afl_len;
    int r = afl_write(fn, len, now);
    if (!r) { afl_len = 0; afl_wk = 0; afl_tneed = 1; afl_full = 0; told = 0; if (no < 99) no++; }
    afl_busy = 0;
    { void hud_suspend(int on); hud_suspend(0); }                   /* a slow card write must not leave the HUD hidden (NOVA's task is alive here) */
    { static int nf; char m[40]; m[0] = 0; s_cat(s_cat(m, r ? "AF log NOT saved: " : "AF log saved: "), fn + 3);
      if (!r || !nf) feat_note(m, 2500);                           /* a failure is said once; the write is tried again every second */
      nf = r != 0; }
}
/* ---- AF test build, 1 Jan 2027 (owner approved): calmer video AF and AF Near ----
 * AF STEADINESS (test): row in the Focus page. Writes the video monitor block B (0x4eae0, AF log round 1: W+0x14 = 18)
 * the way AF speed (video) writes its table: plain RAM (p_poke16; NOVA's unhook journal puts the stock bytes back at a
 * warm restart; a cold start reloads the firmware data), never the settings area. 1 / 3 Smaller steps: wobble step
 * coefficients 0x4eaea 128 -> 64, 0x4eaec 256 -> 128, 0x4eafe 256 -> 128. 2 / 3 Search later: low-contrast limit
 * 0x4eae8 24 -> 48 (all 4 searches of round 1 started on it). Guard: 0x4eae0 = 18, 0x4eae4 = 12288 and each of the
 * four values stock or its test value, else nothing is written and a message says so. Not in NOVA.CFG: Stock at every
 * power-on; the power-off screen writes stock back (ovl.c off_tick). */
int afs_mode;
static const u16 AFS_OFF[4] = {0xa, 0xc, 0x1e, 8}, AFS_STOCK[4] = {128, 256, 256, 24}, AFS_TEST[4] = {64, 128, 128, 48};
static int afs_guard(void)
{
    if (R16(AFL_B) != 18 || R16(AFL_B + 4) != 12288) return 0;
    for (int i = 0; i < 4; i++) { u16 v = R16(AFL_B + AFS_OFF[i]); if (v != AFS_STOCK[i] && v != AFS_TEST[i]) return 0; }
    return 1;
}
void afs_apply(void)
{
    if (!afs_guard()) { afs_mode = 0; feat_note("AF steadiness: AF data differs, nothing written", 3000); return; }
    for (int i = 0; i < 4; i++) { int on = i < 3 ? afs_mode & 1 : afs_mode >> 1 & 1; u16 v = on ? AFS_TEST[i] : AFS_STOCK[i];
        if (R16(AFL_B + AFS_OFF[i]) != v) p_poke16(AFL_B + AFS_OFF[i], v); }
}
void afs_off(void) { if (afs_mode && afs_guard()) { afs_mode = 0; afs_apply(); } afp_off(); }
/* AF NEAR (test): NOVA Fn. Same handling as AF Far (feat.c aff_key / aff_tick, which writes the lever): a physical
 * button holds it, a double tap locks / unlocks it, a touch Fn tap toggles it. While it acts the lever 0x50a60 is
 * 0x0600 (rule 1, never tried before) and the AF row says Near. */
volatile int afn_hold, afn_tap; static int afn_tog; static u32 afn_t, afn_up;
void afn_key(int pressed)                                          /* key task */
{
    u32 now = p_ticks();
    if (pressed) { if (afn_up && now - afn_up < 350u) { afn_tap++; afn_up = 0; afn_t = 0; } else { afn_t = now; afn_hold = 1; } }
    else { afn_hold = 0; afn_up = afn_t && now - afn_t < 350u ? (now ? now : 1) : 0; }
}
int afn_want(void)                                                 /* NOVA's task (aff_tick) */
{
    int t = afn_tap;
    if (t) { afn_tap = 0; if (t & 1) { afn_tog ^= 1; feat_note(afn_tog ? "AF Near locked" : "AF Near unlocked", 1500); } }
    return afn_hold != afn_tog;
}
void afn_release(void) { afn_hold = 0; afn_tog = 0; afn_tap = 0; }
/* ---- AF NEAR PICK (test), 2 Jan 2027 (desk study: G80-STATUS, docs/G80-AF-NEARFAR.md F1-F3) ----
 * The camera's area picker 0x27fb32 writes the winning area to S+0x44; its two callers (0x280102, 0x28025e) then copy that
 * area's peak position R+6 to the drive target S+0x4a. With the row on Log only / On both `bl 0x27fb32` are rewritten to
 * `bl afp_pick` (original bytes checked; restored at Off, at the power-off screen and, as a stale branch, at the start).
 * afp_pick runs the stock picker, then, while AF Near acts (lever 0x50a60 = 0x0600), looks at the candidate list
 * L = 0x1dfd2a0 (L+0 count, L+0x10+k area, L+0x5a+2k score): grid areas with state R+0 == 1, a peak and the stock
 * "enabled" answer, sorted nearest first (largest R+6), split into groups where the gap is over 100 lens units. The
 * nearest group of 2 or more areas wins; inside it the highest stock score. On: that area replaces S+0x44, unless the
 * stock area is in the winning group. Log only: nothing is changed. A pick is logged (P line) when it differs from the
 * last logged one or 0.5 s passed; `calls` counts the picks in between.
 * AF task context: no file, no screen, no waiting. */
#define AFP_SITE_A ((0x28010u << 4) | 2)                           /* bl 0x27fb32 */
#define AFP_SITE_B ((0x28025u << 4) | 0xe)                         /* bl 0x27fb32 */
static const u8 AFP_ORIG_A[4] = {0xff, 0xf7, 0x16, 0xfd};
static const u8 AFP_ORIG_B[4] = {0xff, 0xf7, 0x68, 0xfc};
#define AFP_STOCK ((0x27fb3u << 4) | 3)                            /* 0x27fb32, Thumb */
#define AFP_ENABLED ((0x27541u << 4) | 0xb)                        /* 0x27541a(area) -> non-zero = enabled, Thumb */
#define AFP_L (0x1dfd2au << 4)                                     /* candidate list */
#define AFP_GAP 100
int afp_mode, afp_gate;                                            /* rows: 0 Off / 1 Log only / 2 On; score gate 0 Off / 1 On */
static u8 afp_hooked; static u8 afp_lstock = 0xff, afp_lnova = 0xff, afp_ln; static u32 afp_lt;
#define AFP_AREA(k) ((int)R8(AFP_L + 0x10 + (u32)(k)))
#define AFP_REC(k) (AFL_R + (u32)AFP_AREA(k) * 0x188u)
#define AFP_POS(k) ((int)(i16)R16(AFP_REC(k) + 6))
#define AFP_SCORE(k) ((int)R16(AFP_L + 0x5a + 2u * (u32)(k)))
void afp_pick(void)                                                /* AF task, in place of the stock picker */
{
    ((void (*)(void))AFP_STOCK)();
    int mode = afp_mode; if (!mode || R16(AFL_LEVER) != 0x0600) return;
    u8 ord[AFP_MAXC]; int m = 0, n = R8(AFP_L), stock = R8(RK_S + 0x44), pick = stock;
    if (n > 74) n = 74;
    for (int k = 0; k < n && m < AFP_MAXC; k++) {                  /* candidates, nearest (largest peak position) first */
        int i = AFP_AREA(k); if (i >= 49) continue;
        int p = AFP_POS(k);
        if (R8(AFP_REC(k)) != 1 || p == -32768 || !((int (*)(int))AFP_ENABLED)(i)) continue;
        int j = m++; while (j > 0 && AFP_POS(ord[j - 1]) < p) { ord[j] = ord[j - 1]; j--; }
        ord[j] = (u8)k; }
    for (int a = 0; a < m; ) {                                     /* nearest group of two or more */
        int b = a + 1; while (b < m && AFP_POS(ord[b - 1]) - AFP_POS(ord[b]) <= AFP_GAP) b++;
        if (b - a >= 2) { int best = a, in = 0;
            for (int q = a; q < b; q++) { if (AFP_AREA(ord[q]) == stock) in = 1; if (AFP_SCORE(ord[q]) > AFP_SCORE(ord[best])) best = q; }
            if (!in) pick = AFP_AREA(ord[best]);
            break; }
        a = b; }
    if (mode == 2 && pick != stock) *(volatile u8 *)(RK_S + 0x44) = (u8)pick;
    u32 now = p_ticks();
    if (afp_live && !afp_snap.pend && (stock != afp_lstock || pick != afp_lnova || m != afp_ln || now - afp_lt >= 500u)) {
        afp_lstock = (u8)stock; afp_lnova = (u8)pick; afp_ln = (u8)m; afp_lt = now;
        afp_snap.stock = (u8)stock; afp_snap.nova = (u8)pick; afp_snap.mode = (u8)mode; afp_snap.n = (u8)m;
        for (int q = 0; q < m; q++) { int k = ord[q]; u32 r = AFP_REC(k); afp_cand *c = &afp_snap.c[q];
            c->idx = (u8)AFP_AREA(k); c->st = R8(r); c->pos = (i16)R16(r + 6); c->score = (u16)AFP_SCORE(k); c->v164 = R32(r + 0x164); c->v168 = R16(r + 0x168); }
        afp_snap.calls = 0; afp_snap.pend = 1; }
    else if (afp_live && afp_snap.calls < 255) afp_snap.calls++;
}
static int afp_site(u32 a, const u8 *o) { return R8(a) == o[0] && R8(a + 1) == o[1] && R8(a + 2) == o[2] && R8(a + 3) == o[3]; }
static void afp_bl(u32 site)                                       /* Thumb-2 bl afp_pick at site */
{
    u32 off = ((u32)&afp_pick & ~1u) - (site + 4);
    u32 sg = (off >> 24) & 1, i1 = (off >> 23) & 1, i2 = (off >> 22) & 1; u8 b[4];
    u16 h1 = (u16)(0xf000 | (sg << 10) | ((off >> 12) & 0x3ff)), h2 = (u16)(0xd000 | (((~(i1 ^ sg)) & 1) << 13) | (((~(i2 ^ sg)) & 1) << 11) | ((off >> 1) & 0x7ff));
    b[0] = (u8)h1; b[1] = (u8)(h1 >> 8); b[2] = (u8)h2; b[3] = (u8)(h2 >> 8); p_code_patch(site, b, 4);
}
void afp_unstale(void)                                             /* start (feat_boot_apply): a branch an earlier session left */
{
    if (p_stale_own(AFP_SITE_A)) p_code_patch(AFP_SITE_A, AFP_ORIG_A, 4);
    if (p_stale_own(AFP_SITE_B)) p_code_patch(AFP_SITE_B, AFP_ORIG_B, 4);
}
static void afp_unhook(void) { if (afp_hooked) { p_code_patch(AFP_SITE_A, AFP_ORIG_A, 4); p_code_patch(AFP_SITE_B, AFP_ORIG_B, 4); afp_hooked = 0; } }
#define AFP_GATE ((0x50b8u << 4) | 0xe)                            /* u16: lowest score that may set the near / far reference (stock 768) */
void afp_apply(void)                                               /* NOVA's task: a row changed */
{
    if (!afp_mode) afp_unhook();
    else if (!afp_hooked) {
        if (!afp_site(AFP_SITE_A, AFP_ORIG_A) || !afp_site(AFP_SITE_B, AFP_ORIG_B)) { afp_mode = 0; feat_note("AF Near pick: AF code differs, nothing patched", 3000); }
        else { afp_snap.pend = 0; afp_snap.calls = 0; afp_live = 1; afp_bl(AFP_SITE_A); afp_bl(AFP_SITE_B); afp_hooked = 1; } }
    u16 g = R16(AFP_GATE), w = afp_gate ? 0 : 768;
    if (g != 768 && g != 0) { if (afp_gate) { afp_gate = 0; feat_note("AF Near score gate: AF data differs, nothing written", 3000); } }
    else if (g != w) p_poke16(AFP_GATE, w);
}
void afp_off(void) { if (afp_mode || afp_gate || afp_hooked) { afp_mode = 0; afp_gate = 0; afp_apply(); } }
#endif
