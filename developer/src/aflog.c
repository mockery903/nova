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
#define AFL_CAP 0x7000u
#define AFL_ROOM 384u
#define AFL_W ((0x1dfd21u << 4) | 8)                               /* wobble work struct */
#define AFL_M ((0x1d8fb4u << 4) | 0xc)                             /* AF sequence state */
#define AFL_R (RK_S + 0x800)                                       /* per-area records, 0x188 each */
typedef struct { u32 a; u8 sz; char nm[7]; } afl_wt;
static const afl_wt AFL_WT[] = {
    {AFL_M, 1, "Mst"}, {AFL_M + 1, 1, "Msub"}, {AFL_M + 0x1e, 2, "Mc1e"}, {AFL_M + 0x20, 2, "Mc20"},
    {AFL_W + 4, 2, "Wstep"}, {AFL_W + 8, 2, "W08"}, {AFL_W + 0xc, 2, "Wper"}, {AFL_W + 0x10, 2, "W10"}, {AFL_W + 0x12, 2, "W12"},
    {AFL_W + 0x14, 2, "W14"}, {AFL_W + 0x16, 2, "W16"}, {AFL_W + 0x1c, 2, "W1c"}, {AFL_W + 0x1e, 2, "W1e"}, {AFL_W + 0x20, 2, "W20"},
    {AFL_W + 0x22, 2, "W22"}, {AFL_W + 0x24, 2, "W24"}, {AFL_W + 0x26, 2, "W26"}, {AFL_W + 0x70, 2, "W70"}, {AFL_W + 0x72, 2, "W72"},
    {AFL_W - 0xc, 2, "flg0"}, {AFL_W - 0xa, 2, "flg2"}, {AFL_W - 8, 2, "flg4"}, {AFL_W - 0x3c, 1, "Wmode"}, {AFL_W - 0x88, 2, "area"},
    {RK_S + 0x4a, 2, "tgt"}, {RK_S + 0x211, 1, "rule"}, {RK_S + 0x6fc, 1, "srch"}, {RK_S + 0x212, 2, "tmo"},
    {RK_S + 0x6d4, 2, "affps"}, {RK_S + 0x6d6, 2, "affp2"}, {RK_S + 0x0c, 2, "lim0"}, {RK_S + 0x0e, 2, "lim1"},
    {RK_G + 0x3f2, 2, "per"}, {RK_G + 0x3f0, 2, "cmdt"}, {RK_G + 0x43c, 1, "fmode"}, {RK_G + 0x192, 2, "afpos"}, {RK_G + 0x265, 1, "scene"},
    {RK_G + 0x660, 2, "phase"}, {RK_G + 0x662, 2, "phas2"}, {RK_G + 0x2a2a, 1, "g5e6"}, {RK_G + 0x29cc, 1, "g588"}, {RK_G + 0x29ce, 1, "g58a"}, {RK_MODE, 1, "mode"},
};
#define AFL_NW ((int)(sizeof AFL_WT / sizeof AFL_WT[0]))
static u8 afl_buf[AFL_CAP] __attribute__((section(".g80afl")));   /* NOLOAD, after .bss: not zeroed (afl_len is) */
static volatile u32 afl_len, afl_busy, afl_drop, afl_last, afl_full;
static u16 afl_wv[sizeof AFL_WT / sizeof AFL_WT[0]]; static u8 afl_wk;
static u32 afl_pt, afl_hold, afl_gap_n, afl_gap_t; static u16 afl_ppos; static u8 afl_psr, afl_tneed = 1;
static u32 afl_cur;                                               /* lens task's write position; afl_len follows when a frame is complete */
static void afl_b(u32 v) { afl_buf[afl_cur++] = (u8)v; }
static void afl_h(u32 v) { afl_b(v); afl_b(v >> 8); }
static void afl_dfd(int kind, int pos)                            /* 0xf2 kind n min max S+0x754 pos target; stop: 0xf3 + 49 x (peak, state) */
{
    int n = 0, mn = 32767, mx = -32768;
    for (int i = 0; i < 74; i++) { u32 r = AFL_R + (u32)i * 0x188u; if (R16(r + 0x174) == 0xffff) continue;
        int d = (i16)R16(r + 0x176); n++; if (d < mn) mn = d; if (d > mx) mx = d; }
    afl_b(0xf2); afl_b((u32)kind); afl_b((u32)n); afl_h((u32)(n ? mn : 0)); afl_h((u32)(n ? mx : 0)); afl_h(R16(RK_S + 0x754)); afl_h((u32)pos); afl_h(R16(RK_S + 0x4a));
    if (kind != 2) return;
    afl_b(0xf3); for (int i = 0; i < 49; i++) { u32 r = AFL_R + (u32)i * 0x188u; afl_h(R16(r + 6)); afl_b(R8(r)); }
}
void afl_frame(void)                                              /* lens task, every frame (feat.c rack_lens_tick) */
{
    u32 now = p_ticks(), dt = now - afl_pt; afl_pt = now;
    u32 ph = R32(RK_G + 0x660), rq = (R32(RK_G + 0x628) | R32(RK_G + 0x62c)) != 0, rec = p_recording() != 0;
    int pos = R16(RK_POS), ms = R8(AFL_M), sr = ms == 3 || rq, mv = pos - afl_ppos;   /* round 1: M+0 == 3 is the search; G+0x660 stayed 4 */
    if (mv < 0) mv = -mv;
    if (rec || sr || afl_psr || (ms != 1 && mv >= 2)) afl_hold = now ? now : 1;
    if (!afl_hold || now - afl_hold >= 500u) { afl_hold = 0; afl_gap_n++; afl_gap_t += dt; afl_ppos = (u16)pos; return; }
    if (afl_busy || afl_len + AFL_ROOM > AFL_CAP) { if (!afl_busy) afl_full = 1; afl_drop++; afl_gap_n++; afl_gap_t += dt; return; }
    afl_cur = afl_len;
    if (afl_gap_n) { afl_b(0xf1); afl_h(afl_gap_n > 0xffffu ? 0xffffu : afl_gap_n); afl_h(afl_gap_t > 0xffffu ? 0xffffu : afl_gap_t); afl_gap_n = 0; afl_gap_t = 0; afl_tneed = 1; }
    if (afl_tneed || dt > 250u) { afl_tneed = 0; afl_b(0xf5); afl_h(now); afl_h(now >> 16); dt = 0; }
    afl_b(0xf0); afl_b(dt); afl_h((u32)pos); afl_h(R16(RK_G + 0x3f4));
    afl_b((ph & 7u) | (R8(RK_S + 0x6cd) & 7u) << 3 | rq << 6 | rec << 7);
    for (int i = 0; i < AFL_NW; i++) { u16 v = AFL_WT[i].sz == 1 ? R8(AFL_WT[i].a) : R16(AFL_WT[i].a);
        if (afl_wk && v == afl_wv[i]) continue;
        afl_wv[i] = v; afl_b((u32)i); afl_h(v); }
    afl_wk = 1;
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
    afl_s("AFLOG 1 t"); afl_d((int)now); afl_s(" bytes"); afl_d((int)len); afl_s(" dropped"); afl_d((int)afl_drop); afl_eol();
    afl_s("# f dt pos step phase drive req rec | c name value | g frames ms | t ms | ! event | p peak:state x49 | K consts"); afl_eol();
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
                              afl_s(" pos"); afl_d(b[i + 8] | b[i + 9] << 8); afl_s(" target"); afl_d(b[i + 10] | b[i + 11] << 8); i += 12; }
        else if (t == 0xf3) { afl_s("p"); for (int k = 0; k < 49; k++, i += 3) { afl_d(b[i] | b[i + 1] << 8); *afl_p++ = ':'; afl_p += fmt_int(afl_p, b[i + 2]); } }
        else if (t < (u32)AFL_NW) { afl_s("c "); afl_s(AFL_WT[t].nm); afl_d(b[i] | b[i + 1] << 8); i += 2; }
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
    if (!len || p_recording() || now - tw < 1000u) return;
    if (now - afl_last < 1500u && len < AFL_CAP * 3u / 4u) return;
    tw = now;
    if (!nova_fs_ok()) return;
    if (no < 0) { char c; for (no = 0; no < 99; no++) { fn[8] = (char)('0' + no / 10); fn[9] = (char)('0' + no % 10); if (p_file_read(fn, &c, 1) < 1) break; } }
    fn[8] = (char)('0' + no / 10); fn[9] = (char)('0' + no % 10);
    afl_busy = 1; len = afl_len;
    int r = afl_write(fn, len, now);
    if (!r) { afl_len = 0; afl_wk = 0; afl_tneed = 1; afl_full = 0; told = 0; if (no < 99) no++; }
    afl_busy = 0;
    { static int nf; char m[40]; m[0] = 0; s_cat(s_cat(m, r ? "AF log NOT saved: " : "AF log saved: "), fn + 3);
      if (!r || !nf) feat_note(m, 2500);                           /* a failure is said once; the write is tried again every second */
      nf = r != 0; }
}
#endif
