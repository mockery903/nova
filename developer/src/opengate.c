/* opengate.c — NOVA open gate (GX80 firmware v1.2): 4:3 24p movie from the full-height sensor readout.
 * Findings: map/video-fix.md (§§23–30), map/sensor-readout-handoff.md. RAM-only; every site is checked against its
 * v1.2 bytes before anything is written; everything is restored by og_set(OG_OFF) or a power cycle.
 *
 * Chain (all proven on the camera, build 15/21):
 *  - qid 0x28 (Rec Quality 4K 24p) -> key 0x94 (0x32b508): the firmware's own 3328x2496 4:3 24.00p key, engine mode 41,
 *    encoder entry 21; not a 4K-Photo key (key 0x7c stayed 29.97-labelled and stopped after ~4 s). 23.976: key 0x94's
 *    key-table row (postboot2 0x1037c44/48) 41 -> 46 = entry 26.
 *  - "pro" range of 0x2d7340 cut (0x2d734a) so key 0x94 gets AAC like a normal movie key.
 *  - 0x36bc7a: movie aspect 0x100 for qid 0x28; 0xfa7fa: capture-window 16:9 request -> 4:3 index.
 *  - sensor: the 24p full-width set of expo.c (camera id 0x0d -> row 14 -> LVM 35, sensor drive id 0x40000024, timing
 *    row 21 at 24.000 / 23.976) with sensor mode 1 (full-height descriptor) = c24_full, and the sensor's own window in
 *    driver case 5 (0x1090f8): movw first row / last row / N-1 / N at 0x1091fa / 0x109200 / 0x10920a / 0x109216.
 *  - capture request 4128x3096 (0xf97a4 width movw, 0xf98dc 4:3 height movw): 307 Mpx/s at 24p; the full 4592x3448
 *    (380 Mpx/s) loses the bottom of many frames (pipeline throughput), 4128x3096 is clean (owner).
 * og24_allow: 6 = 24.00 (default), 7 = 23.976, 4 / 5 = internal fallback without the sensor/window part (3650x2740,
 * 24.00 / 23.976), 0 = refused. og_win_w / og_win_h, og_fh_start / og_fh_end / og_fh_n: tunable over USB (write through
 * the CPU, then switch the open gate off/on). og_uv ("Ultraviolet"): even start row = swapped Bayer phase. */
#include "plat.h"

enum { OG_OFF = 0, OG_43 = 1 };
int c24_fw_raw(int on, int exact24); extern int c24_full;
int c24_state_get(void);

#ifndef NOVA_G80
typedef struct { u32 addr; u8 n; u8 orig[4]; u8 val[4]; } og_w;
static int og_match(u32 a, const u8 *b, u32 n) { for (u32 i = 0; i < n; i++) if (p_peek8(a + i) != b[i]) return 0; return 1; }
static void og_put(u32 a, const u8 *b, u32 n) { if (!og_match(a, b, n)) p_code_patch(a, b, n); }

static const og_w GC[] = {
    { 0x0032b508, 2, {0x79,0x20}, {0x94,0x20} },   /* qid 0x28 -> key 0x94 */
    { 0x0036bc7a, 2, {0x4a,0x28}, {0x28,0x28} },   /* movie aspect 0x100 for qid 0x28 */
    { 0x000fa7fa, 2, {0x02,0x20}, {0x00,0x20} },   /* capture window: 16:9 request -> 4:3 index */
    { 0x002d734a, 2, {0x11,0x28}, {0x09,0x28} },   /* "pro" range 0x89..0x92: key 0x94 -> AAC */
};
static const og_w G23[] = {                         /* 23.976: key 0x94 -> engine mode 46 (entry 26) */
    { 0x01037c44, 4, {41,0,0,0}, {46,0,0,0} },
    { 0x01037c48, 4, {41,0,0,0}, {46,0,0,0} },
};
/* sensor window (case 5) and capture request: movw sites, register, original bytes */
static const u32 FH_ADDR[6] = { 0x001091fa, 0x00109200, 0x0010920a, 0x00109216, 0x000f97a4, 0x000f98dc };
static const u8 FH_RD[6] = { 0, 0, 1, 7, 7, 0 };
static const u8 FH_ORIG[6][4] = { {0x40,0xf2,0xa1,0x10}, {0x40,0xf6,0x55,0x40}, {0x40,0xf6,0xc5,0x21}, {0x40,0xf6,0xc6,0x27},
                                  {0x41,0xf2,0xf0,0x17}, {0x40,0xf6,0x78,0x50} };
#define NA(a) (sizeof (a) / sizeof (a)[0])

volatile u32 og24_allow = 6;
volatile u32 og_fh_start = 0x23, og_fh_end = 0xde3, og_fh_n = 0xdce, og_win_w = 4128, og_win_h = 3096;
int og_uv;
static int applied, kind;

static void enc_movw(u8 *o, u32 rd, u32 imm)
{
    u32 h1 = 0xf240u | (((imm >> 11) & 1u) << 10) | ((imm >> 12) & 0xfu), h2 = (((imm >> 8) & 7u) << 12) | (rd << 8) | (imm & 0xffu);
    o[0] = (u8)h1; o[1] = (u8)(h1 >> 8); o[2] = (u8)h2; o[3] = (u8)(h2 >> 8);
}
static int fh_ok(void)
{
    return (og_fh_start & 1u) && og_fh_end > og_fh_start && og_fh_n < 0xfff0u
        && og_win_w >= 2000u && og_win_w <= 4592u && og_win_h >= 1500u && og_win_h <= 3448u && !(og_win_w & 1u) && !(og_win_h & 1u);
}
static void fh_write(void)                          /* write the six movw from the current variables */
{
    u32 v[6] = { og_uv ? og_fh_start - 1u : og_fh_start, og_fh_end, og_fh_n - 1u, og_fh_n, og_win_w, og_win_h }; u8 b[4];
    for (u32 i = 0; i < 6; i++) {
        if (i >= 4 && og_win_w == 4592u && og_win_h == 3448u) { og_put(FH_ADDR[i], FH_ORIG[i], 4); continue; }   /* stock full request */
        enc_movw(b, FH_RD[i], v[i]); og_put(FH_ADDR[i], b, 4);
    }
}
static void restore_all(void)
{
    for (u32 i = 0; i < NA(GC); i++) og_put(GC[i].addr, GC[i].orig, GC[i].n);
    for (u32 i = 0; i < NA(G23); i++) og_put(G23[i].addr, G23[i].orig, G23[i].n);
    for (u32 i = 0; i < 6; i++) og_put(FH_ADDR[i], FH_ORIG[i], 4);
    c24_fw_raw(0, 0);
    applied = 0; kind = 0;
}
static int drive_4kphoto(void) { return (p_peek32(0x01f600c8 + 0x170) & (1u << 25)) || p_call(0x002b19bcu | 1, 0, 0, 0, 0) == 1; }

int og_state(void) { return applied ? OG_43 : OG_OFF; }
int og_is24(void) { return applied; }
int og_is24c(void) { return applied && (kind == 4 || kind == 6); }      /* 24.00p files (need the playback fix) */
int og_is24c23(void) { return applied && (kind == 5 || kind == 7); }
int og_fh_active(void) { return applied && kind >= 6; }

/* mode: OG_OFF restores. Returns 0 ok, <0 refused (nothing written). */
int og_set(int mode)
{
    if (mode == OG_OFF) { if (!applied) return 0; if (p_recording()) return -2; restore_all(); return 0; }
    if (applied) return 0;
    if (p_recording()) return -2;
    if (p_peek8(0x01f600c8 + 0x15c) != 5) return -3;                       /* Rec Format MP4 */
    if (drive_4kphoto()) return -4;                                          /* case 5 belongs to 4K Photo then */
    if ((p_peek16(0x01f5d0c8 + 0x34e) & 0xf00) != 0x100u) return -6;        /* still Aspect Ratio 4:3 */
    if (p_peek8(0x01f600c8 + 0x1db) != 0x28) return -7;                     /* Rec Quality 4K 24p */
    if (c24_state_get()) return -9;
    u32 k = og24_allow;
    if (k < 4 || k > 7) return -10;
    if (k >= 6 && !fh_ok()) return -11;
    for (u32 i = 0; i < NA(GC); i++) if (!og_match(GC[i].addr, GC[i].orig, GC[i].n)) return -1;
    for (u32 i = 0; i < NA(G23); i++) if (!og_match(G23[i].addr, G23[i].orig, G23[i].n)) return -1;
    for (u32 i = 0; i < 6; i++) if (!og_match(FH_ADDR[i], FH_ORIG[i], 4)) return -1;
    c24_full = k >= 6;
    int r = c24_fw_raw(1, k == 4 || k == 6);
    c24_full = 0;
    if (r < 0) return r == -9 ? -9 : -1;
    if (k == 5 || k == 7) for (u32 i = 0; i < NA(G23); i++) og_put(G23[i].addr, G23[i].val, G23[i].n);
    for (u32 i = 0; i < NA(GC); i++) og_put(GC[i].addr, GC[i].val, GC[i].n);
    if (k >= 6) fh_write();
    applied = 1; kind = (int)k;
    return 0;
}
/* re-write the sensor/window instructions from the variables (Ultraviolet toggle, USB tuning); not while recording */
void og_uv_changed(void) { if (applied && kind >= 6 && !p_recording() && fh_ok()) fh_write(); }
/* slow loop: never leave case 5 patched in stock 4K Photo */
int og_fh_poll(void) { if (applied && !p_recording() && drive_4kphoto()) { restore_all(); return 1; } return 0; }
#else /* NOVA_G80 */
#include "opengate.h"
#include "gfx.h"
#define NA(a) (sizeof (a) / sizeof (a)[0])
int fmt_int(char *d, int v);
#define A3(x) (OG_11 && (x) == 3)                         /* Image Area / used area is 1:1; folds away with OG_11 0 */
/* G80 1.6 open gate (18-19 Dec 2026, camera-verified; the test history is in docs/G80-STATUS.md and git, og11 .. og25m4b).
 * Open Gate (cfg.open_gate: 1 = 4:3, 2 = 3:2) x Image Area (og_area: 0 Auto, 1 Crop, 2 Full Sensor, 3 1:1) x Rec Quality
 * picks one set (OGS[]). A set is a list of shared parts (by number, OG_PARTS); a part is a list of RAM patches
 * {address | size << 24, stock, new}.
 * Every site is checked against its stock value before anything is written (stock()), and restored by og_set(0), a
 * Rec Quality change (og_poll, never while recording) or a power cycle.
 *  - Crop 4:3 24p (P1080217): sensor mode 1 (full height), window 4128x3096 -> 3328x2496, crop 1.11, oversampled.
 *  - Full Sensor 4:3 24/25/30p (P1080319, P1080344/345, P1080346/347): sensor mode 4 = the camera's photo live-view
 *    2x2 readout of the whole sensor, window 4592x3444 (2296x1722 delivered). Since 1 Jan 2027 the file is that
 *    2296x1722 picture itself (P_NAT below; P1090679 / 682 / 683); before, it was enlarged 1.45x to 3328x2496. Needs mode
 *    4's own drive 0x1000000d (the FHD drive tears the bottom), the FHD 24p timing record (mode 4's own records are photo
 *    live-view ones without a movie sub-table), a shorter frame for 25 / 30p, and LVM slot 36: slot 37 crashed every
 *    25p / 30p clip after ~20 s.
 *  - Full Sensor 16:9 (1 Jan 2027, owner: on the roadmap of this release; NOT camera-tested): Open Gate "16:9 full width"
 *    with Image Area "Full Sensor 2.3K" = the 4:3 Full Sensor chain (same keys, LVM 36, mode 4, rows) with the window
 *    4592x2584: the 2x2 read delivers 2296x1292, recorded not scaled (2304x1296 coded = 144x81 macroblocks, crop in
 *    the sequence header), 24 / 25 / 30p. The picture path stays the 4:3 one (capture index, raw size picker); the
 *    movie aspect and the LCD ratio stay the camera's 16:9 (og169, below). Armed by k4_poll (og_asp 3), not by feat.c.
 *  - Crop 3:2 30p (og32d, P1080294..): key 0x93 (3504x2336) with the camera's full-width 30p mode 10, window 3792x2528.
 *  - Crop 3:2 25p / 24p (31 Dec, NOT camera-tested): 25p = key 0x93 + mode 10 through LVM 35 (the rows of 16:9 full
 *    width 25p); 24p = the camera's own 3:2 24.00p key 0x94, stage 1 on stock mode 9, stage 2 on the 4:3 Crop 24p
 *    mode-1 chain. Windows: OG32_25_WIN, OG32_24_STAGE, OG32_24_WIN below.
 *  - 1:1 (31 Dec, owner-approved; camera-tested 31 Dec: 4:3 at 24 / 25 / 30p, 3:2 at 24p; OG_11): Image Area "1:1" = the sensor window is the file size, so
 *    the resizer neither enlarges nor reduces. 4:3 3328x2496, 3:2 3504x2336, 24 / 25 / 30p. Not with 16:9 (31 Dec,
 *    owner: a 3840x2160 window is narrower than the camera's own 4K and adds no detail; taken out).
 *    A Crop set records it with the file size as its window (og11_in; the window words are built from the set's numbers,
 *    V_W / V_H); 4:3 25 / 30p get their own sets on mode 10 (2740 rows; stock mode 8 has 2400, too few for 2496).
 * Raw size picker NOPs, the YUV size and the display ratio are global while applied (FHD 4:3 and 4K 16:9 would be
 * wrong), hence the pause when Rec Quality is not the set's. 4K Photo pauses it (its readout tore with the window). */
#define GA(h, l) (((u32)(h) << 12) | (u32)(l))           /* G80 address in two parts: kept out of the v1.2 address rewrite */
#define P2(h, l) ((2u << 24) | GA(h, l))
#define P4(h, l) ((4u << 24) | GA(h, l))
#define G80_S         0x01f600c8u
#define G80_QUALITY   (G80_S + 0x276u)                    /* Rec Quality: 0x2d 4K 24p, 0x28 4K 30p, 0x29 4K 25p (MP4) */
#define G80_FORMAT    (G80_S + 0x1f8u)                    /* Rec Format: 5 = MP4 */
/* 23 Dec (issue #63, owner-confirmed on the G80): E-Stabilization (Video) ON + open gate freezes live view (NOVA menu
 * alive, power switch dead, battery pull). The warp stage gets the 4:3 frame. Open gate pauses while it is on.
 * Setting found by service-USB diff of the settings working copy 0x40000 (off / on / off, changed live in the menu,
 * the copy followed without a restart): 0x40098 bit 0x08 is CLEAR while E-Stabilization is on (0x1a -> 0x12 -> 0x1a);
 * 0x400f7 moved with it (0x1c -> 0x0f -> 0x1c, meaning unknown, not used). */
#define G80_ESTAB_ON() ((p_peek8(GA(0x40,0x098)) & 0x08u) == 0)
typedef struct { u32 a, o, v; } og_w;                     /* a = address | size << 24 */
enum { V_REC = 0xfffff000u, V_LV, V_MODE, V_FPS, V_F100, V_DRV, V_CLS, V_ASP, V_W, V_H, V_DSP };   /* filled from the set at apply */
static const og_w P_K24[] = {                             /* Rec Quality 4K 24p (qid 0x2d) */
    { P2(0x2cf,0x1b6), 0x2079, 0x2096 },                  /* qid 0x2d -> key 0x96 (3328x2496 4:3 24.00p) */
    { P4(0x536,0xdb8), 3, 1 },                            /* key 0x96 class 3 -> 1 (AAC) */
    { P2(0x334,0x61a), 0x284f, V_ASP },                   /* movie aspect 4:3 for qid 0x2d (0x282d) */
};
static const og_w P_K30[] = {                             /* Rec Quality 4K 30p / 25p (qid 0x28 / 0x29, one chooser) */
    { P2(0x2ce,0xffa), 0x2478, 0x2495 },                  /* chooser default key 0x78 -> 0x95 (3328x2496 4:3) */
    { P4(0x536,0xd78), 3, 1 },                            /* key 0x95 class 3 -> 1 (AAC) */
    { P2(0x334,0x61a), 0x284f, V_ASP },                   /* movie aspect 4:3 for the qid */
};
static const og_w P_43[] = {                              /* 4:3 picture path (31 Dec: the sensor window case 5 words moved to P_LVM) */
    { P2(0x128,0x9d2), 0x2002, 0x2000 },                  /* capture window 16:9 -> 4:3 index */
    { P2(0x127,0x95a), 0xb1e0, 0xbf00 },                  /* raw size picker 0x127846: video takes the aspect branch */
    { P2(0x127,0x96c), 0xd00c, 0xbf00 },                  /*                           16:9 index also -> 4:3 */
    { P4(0x13d,0x162), 0x21092010u, V_DSP },              /* movie display ratio {16,9} -> {4,3} (LCD while recording; 0x21032004) */
};
#define OG_RELATCH 0                                      /* see og_relatch_ui */
static const og_w P_LVM[] = {                             /* LVM 36 (free slot; 37 crashes after ~20 s) + timing row 22 + sensor window */
    { P4(0x6f8,0x734), 0xffff, V_MODE },                  /* sensor mode */
    { P2(0x6f8,0x7d4), 0xffff, V_FPS },                   /* nominal fps */
    { P2(0x6f8,0x848), 0xffff, V_F100 },                  /* fps x100: matches only timing row 22 */
    { P4(0x6f8,0x994), 0xffff, 3 },                       /* movie class pair */
    { P4(0x6f8,0x998), 0xffff, 1 },
    { P4(0x6f8,0xad4), 0xffff, V_DRV },                   /* sensor drive */
    { P4(0x6f8,0xe20), 5, V_CLS },                        /* table 0x6f8cfc +4: rate class 3 = 30/60, 4 = 25/50, 5 = 24 */
    { P4(0x6fd,0x560), 0xb, V_MODE },                     /* timing row 22: (mode, */
    { P4(0x6fd,0x564), 0, V_F100 },                       /*                 rate, */
    { P4(0x6fd,0x568), 0x006fc378, V_REC },               /*                 movie record) */
    { P4(0x143,0x21e), 0x10a1f240u, 0x0023f240u },        /* sensor window case 5 (modes 1 / 4): first row 0x23 */
    { P4(0x143,0x224), 0x4055f640u, 0x50e3f640u },        /*                       last row 0xde3 */
    { P4(0x143,0x22e), 0x21c5f640u, 0x51cdf640u },        /*                       N-1 0xdcd */
    { P4(0x143,0x23a), 0x27c6f640u, 0x57cef640u },        /*                       N 0xdce */
};
static const og_w P_R24[] = { { P4(0x6f8,0x404), 0x18, 0x24 }, { P4(0x6f8,0x378), 0x18, 0x24 } };   /* 4K 24p rows: LVM 24 -> 36 */
static const og_w P_R25[] = { { P4(0x6f8,0x2ec), 0x17, 0x24 }, { P4(0x6f8,0x51c), 0x17, 0x24 }, { P4(0x6f8,0x5f8), 0x23, 0x24 } };
static const og_w P_R30[] = { { P4(0x6f8,0x260), 0x16, 0x24 }, { P4(0x6f8,0x3f0), 0x16, 0x24 }, { P4(0x6f8,0x508), 0x22, 0x24 } };
static const og_w P_CROP[] = {                            /* 4:3 window, every pixel read: the set's sw x sh (Crop 4128x3096), 1:1 its file size */
    { P4(0x127,0x93e), 0x17f0f241u, V_W },                /* capture request width (movw r7; Crop 0x0720f241) */
    { P4(0x127,0xace), 0x5078f640u, V_H },                /* capture request height (movw r0; Crop 0x4018f640) */
    { P4(0x127,0x970), 0x2074f640u, V_H },                /* readout window height (movw r0) */
    { P4(0x127,0x976), 0x51f0f640u, V_W },                /* readout window width (movw r1; Crop 0x0120f241) */
    { P4(0x271,0x386), 0xf8e1f001u, V_LV },               /* standby LV format: bl og_lv_fmt (4:3 while not recording) */
    { P2(0x18d,0x864), 0x043b, 0x143b },                  /* YUV size switch: 3840x2160 -> 3328x2496 code */
};
static const og_w P_FULL[] = {                            /* whole-sensor window (sensor pixels; mode 4 delivers half) */
    { P4(0x127,0x970), 0x2074f640u, V_H },                /* height: the set's sh (4:3 3444 = 0x5074f640, 16:9 2584) */
    { P4(0x127,0x976), 0x51f0f640u, V_W },                /* width 4592 (0x11f0f241) */
    { P2(0x18d,0x864), 0x043b, 0x2b3b },                  /* YUV size switch: 3840x2160 -> the 640x480 case, which P_NAT makes 2296x1722 */
};
/* 3:2 (31 Dec: P_32 split into key / common / rows / window parts, shared by the 30p, 25p and 24p sets).
 * Test-build switches, all NOT camera-tested except the 30p set:
 *  OG32_25_WIN    3:2 25p window (mode 10 has 2740 rows; 16:9 full width 25p proved 297 Mpx/s in this slot):
 *                 0 = 3792x2528 (1.21x, 240 Mpx/s, the 30p words), 1 = 4056x2704 (1.13x, 274), 2 = 4104x2736 (1.12x, 281)
 *  OG32_24_STAGE  1 = stock mode 9 (2600 rows, no LVM / timing change), 2 = sensor mode 1 full height (the 4:3 Crop 24p chain)
 *  OG32_24_WIN    stage 1: 0 = 3888x2592 (1.18x, 242 Mpx/s), 1 = 3792x2528 (1.21x, 230)
 *                 stage 2: 0 = 4128x2752 (1.11x, 272 Mpx/s), 1 = 4368x2912 (1.05x, 305; 24p proven clean up to 307) */
#ifndef OG32_25_WIN
#define OG32_25_WIN 0
#endif
#ifndef OG32_24_STAGE
#define OG32_24_STAGE 1
#endif
#ifndef OG32_24_WIN
#define OG32_24_WIN 0
#endif
#define W30 3792
#define H30 2528
#if OG32_25_WIN == 2
#define W25 4104
#define H25 2736
#elif OG32_25_WIN == 1
#define W25 4056
#define H25 2704
#else
#define W25 W30
#define H25 H30
#endif
#if OG32_24_STAGE == 2 && OG32_24_WIN
#define W24 4368
#define H24 2912
#elif OG32_24_STAGE == 2
#define W24 4128
#define H24 2752
#elif OG32_24_WIN
#define W24 W30
#define H24 H30
#else
#define W24 3888
#define H24 2592
#endif
/* window words: the stock movw (o, little-endian word) with a new 16-bit number, register kept (val: V_W / V_H) */
#define MOVI(o, i) (((u32)(o) & 0x8f00fbf0u) | ((u32)(i) >> 12) | (((u32)(i) & 0x800u) >> 1) | (((u32)(i) & 0xffu) << 16) | (((u32)(i) & 0x700u) << 20))
_Static_assert(MOVI(0x60caf640u, 3792) == 0x60d0f640u && MOVI(0x17f0f241u, 3792) == 0x67d0f640u && MOVI(0x10dcf640u, 2528) == 0x10e0f640u
               && MOVI(0x17f0f241u, 4128) == 0x0720f241u && MOVI(0x5078f640u, 3096) == 0x4018f640u && MOVI(0x51f0f640u, 4128) == 0x0120f241u
               && MOVI(0x2074f640u, 3096) == 0x4018f640u && MOVI(0x30f8f640u, 2528) == 0x10e0f640u
               && MOVI(0x2074f640u, 3444) == 0x5074f640u && MOVI(0x51f0f640u, 4592) == 0x11f0f241u
               && MOVI(0x10e0f240u, 1722) == 0x60baf240u && MOVI(0x10c0f640u, 1722) == 0x60baf240u, "movw");   /* the words of the camera-tested builds */
static const og_w P_K30B[] = {                            /* 3:2, Rec Quality 4K 30p / 25p: key 0x93 (3504x2336) */
    { P2(0x2ce,0xffa), 0x2478, 0x2493 },                  /* chooser default key 0x78 -> 0x93 */
    { P4(0x536,0xcf8), 3, 1 },                            /* key 0x93 class 3 -> 1 (AAC) */
    { P2(0x334,0x61a), 0x284f, V_ASP },                   /* movie aspect "r6" for the qid */
};
static const og_w P_K24B[] = {                            /* 3:2, Rec Quality 4K 24p: key 0x94 (3504x2336 24.00p, "EB"); see k94_ok */
    { P2(0x2cf,0x1b6), 0x2079, 0x2094 },                  /* qid 0x2d -> key 0x94 */
    { P4(0x536,0xd38), 3, 1 },                            /* key 0x94 class 3 -> 1 (AAC) */
    { P2(0x334,0x61a), 0x284f, 0x282d },                  /* movie aspect "r6" for qid 0x2d */
};
static const og_w P_32C[] = {                             /* 3:2 picture path */
    { P4(0x334,0x5de), 0x1600f240u, 0x2600f240u },        /* r6 = 0x100 (4:3) -> 0x200 (3:2) */
    { P2(0x128,0x9d2), 0x2002, 0x2001 },                  /* capture window 16:9 -> 3:2 index */
    { P2(0x127,0x95a), 0xb1e0, 0xbf00 },
    { P2(0x18d,0x864), 0x043b, 0x0b3b },                  /* YUV 3840x2160 -> 3504x2336 */
    { P4(0x13d,0x162), 0x21092010u, 0x21022003u },        /* display ratio {3,2} */
};
static const og_w P_R30B[] = { { P4(0x6f8,0x260), 0x16, 0x22 }, { P4(0x6f8,0x3f0), 0x16, 0x22 } };   /* 4K 30p rows LVM 22 -> 34 (mode 10, full width) */
/* 4K 25p rows LVM 23 -> 35 (mode 10, own 25p timing): 16:9 full width 25p (k4_poll), 3:2 25p, 4:3 1:1 25p */
static const og_w P_FW25[] = { { P4(0x6f8,0x2ec), 0x17, 0x23 }, { P4(0x6f8,0x51c), 0x17, 0x23 } };
static const og_w P_W32[] = {                             /* 3:2 window: the set's sw x sh (30p 3792x2528, og32d), 1:1 its file size */
    { P4(0x127,0x97c), 0x60caf640u, V_W },                /* 3:2 window width (movw r0; stock 3786) */
    { P4(0x127,0x982), 0x10dcf640u, V_H },                /*            height (movw r0; stock 2524) */
    { P4(0x127,0x93e), 0x17f0f241u, V_W },                /* capture request width (movw r7) */
    { P4(0x127,0xb06), 0x30f8f640u, V_H },                /*                 3:2 height (movw r0) */
};
/* 31 Dec: parts by number (I_x = 1 + its place; 0 ends a set's list), sets hold bytes instead of pointers (payload room) */
#define OG_PARTS(X) X(K24) X(K30) X(43) X(LVM) X(R24) X(R25) X(R30) X(CROP) X(FULL) X(K30B) X(K24B) X(32C) X(R30B) X(FW25) X(W32)
#define X(n) I_##n,
enum { I_NONE, OG_PARTS(X) };
#undef X
#define X(n) P_##n,
static const og_w *const PTW[] = { 0, OG_PARTS(X) };
#undef X
#define X(n) NA(P_##n),
static const u8 PTN[] = { 0, OG_PARTS(X) };
#undef X
static u32 recs[4][0x3c / 4], sub_c24[0x154 / 4], sub_f24[0x154 / 4], sub_f30[0x154 / 4];   /* movie records: Crop 24p, Full Sensor 24 / 25 / 30p */
#define rec_c24 recs[0]
#define rec_f24 recs[1]
#define rec_f25 recs[2]
#define rec_f30 recs[3]
/* the numbers the tag, toast and menu diagram are built from */
typedef struct {
    u8 p[5], q, fps, asp, area, mode, cls; u16 f100;      /* p: parts (I_x); mode 1 = Crop 24p chain, 4 = Full Sensor, 0 = no LVM part */
    u16 sw, sh, fw, fh;                                   /* sensor area used, file */
} og_set_t;
static const og_set_t OGS[] = {
    { { I_K24, I_43, I_LVM, I_R24, I_CROP }, 0x2d, 24, 1, 1, 1, 5, 2398, 4128, 3096, 3328, 2496 },
    { { I_K24, I_43, I_LVM, I_R24, I_FULL }, 0x2d, 24, 1, 2, 4, 5, 2398, 4592, 3444, 2296, 1722 },
    { { I_K30, I_43, I_LVM, I_R25, I_FULL }, 0x29, 25, 1, 2, 4, 4, 2500, 4592, 3444, 2296, 1722 },
    { { I_K30, I_43, I_LVM, I_R30, I_FULL }, 0x28, 30, 1, 2, 4, 3, 2996, 4592, 3444, 2296, 1722 },
    { { I_K30B, I_32C, I_R30B, I_W32 },      0x28, 30, 2, 1, 0, 0, 0,    W30,  H30,  3504, 2336 },
    { { I_K30B, I_32C, I_FW25, I_W32 },      0x29, 25, 2, 1, 0, 0, 0,    W25,  H25,  3504, 2336 },
#if OG32_24_STAGE == 2
    { { I_K24B, I_32C, I_LVM, I_R24, I_W32 }, 0x2d, 24, 2, 1, 1, 5, 2398, W24,  H24,  3504, 2336 },
#else
    { { I_K24B, I_32C, I_W32 },              0x2d, 24, 2, 1, 0, 0, 0,    W24,  H24,  3504, 2336 },
#endif
#if OG_11                                                 /* 4:3 1:1 25p / 30p: 3:2's mode-10 rows (LVM 35 / 34), 208 / 249 Mpx/s; 24p = the Crop set */
    { { I_K30, I_43, I_FW25, I_CROP },       0x29, 25, 1, 3, 0, 0, 0,    3328, 2496, 3328, 2496 },
    { { I_K30, I_43, I_R30B, I_CROP },       0x28, 30, 1, 3, 0, 0, 0,    3328, 2496, 3328, 2496 },
#endif
    { { I_K24, I_43, I_LVM, I_R24, I_FULL }, 0x2d, 24, 3, 2, 4, 5, 2398, 4592, 2584, 2296, 1292 },   /* 16:9 Full Sensor (NOT camera-tested) */
    { { I_K30, I_43, I_LVM, I_R25, I_FULL }, 0x29, 25, 3, 2, 4, 4, 2500, 4592, 2584, 2296, 1292 },
    { { I_K30, I_43, I_LVM, I_R30, I_FULL }, 0x28, 30, 3, 2, 4, 3, 2996, 4592, 2584, 2296, 1292 },
    { { 0 }, 0xff, 24, 3, 1, 0, 0, 0, 4592, 2584, 3840, 2160 },   /* OGS[NS]: 16:9, the numbers only (og_info; k4_poll writes) */
};
#define NS (NA(OGS) - 1)
static int armed, applied, cur = -1, why;                 /* cur: the set in place; why: og_pick's reason (OGW_*) */
static int og11_in;                                       /* the set in place has its file size as window (Image Area 1:1) */
int og_area;                                              /* Image Area: 0 Auto, 1 Crop, 2 Full Sensor, 3 1:1 (NOVA.CFG) */
static int og_asp;                                        /* Open Gate: 1 4:3, 2 3:2, 3 16:9 Full Sensor (armed by k4_poll) */
/* NOVA.CFG og169, test aid for the first camera rounds of 16:9 Full Sensor (to be removed once it is verified): bit 1 =
 * the movie aspect word as in the 4:3 sets, bit 2 = the LCD ratio while recording as in the 4:3 sets. 0 = both stay 16:9 */
int og169;
volatile u32 og24_allow = 6;
int og_uv;
static void set16(u32 *base, u32 off, u16 v) { u16 *h = (u16 *)((u8 *)base + off); *h = v; }
static u32 rd(const og_w *w) { return (w->a >> 24) == 2 ? p_peek16(w->a & 0xffffff) : p_peek32(w->a & 0xffffff); }
static void wr(const og_w *w, u32 v) { u8 b[4] = { (u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24) }; if (rd(w) != v) p_code_patch(w->a & 0xffffff, b, w->a >> 24); }
#define EACH(s, w) for (u32 k_ = 0; k_ < 5 && (s)->p[k_]; k_++) for (const og_w *w = PTW[(s)->p[k_]], *e_ = w + PTN[(s)->p[k_]]; w < e_; w++)
/* key 0x94's record (0x536d34, found in a RAM dump, never used on a camera before 31 Dec): id, class (3 stock, 1 ours)
 * and engine mode as expected, else the 3:2 24p set is not offered and its words are neither checked nor written */
static int k94_ok(void)
{
    return p_peek32(GA(0x536,0xd34)) == 0x94 && (p_peek32(GA(0x536,0xd38)) | 2u) == 3 && p_peek32(GA(0x536,0xd64)) == 0x28;
}
static int stock(void)
{
    int k = k94_ok();
    for (u32 r = 0; r < NS; r++) if (k || OGS[r].p[0] != I_K24B) EACH(&OGS[r], w) if (rd(w) != w->o) return 0;
    return p_peek32(GA(0x6fd,0x56c)) == 0xb;              /* timing row 23 is still the terminator */
}
/* the camera's live-view format chooser calls this instead of 0x27254c (0x123 = 4:3 family, 0x315 = 16:9): the 4:3
 * picture in standby, the camera's own answer while recording or in 4K Photo (flag 0x20bd43c), as on the GX85 */
static u32 og_lv_fmt(void)
{
    if (!p_recording() && p_peek8(GA(0x20bd,0x43c)) == 0) return 0x123;
    return ((u32 (*)(void))(GA(0x272,0x54c) | 1u))();
}
static u32 bl_word(u32 from, u32 to)
{
    i32 off = (i32)((to & ~1u) - (from + 4));
    u32 s = ((u32)off >> 24) & 1, i1 = ((u32)off >> 23) & 1, i2 = ((u32)off >> 22) & 1;
    u32 j1 = (~(i1 ^ s)) & 1, j2 = (~(i2 ^ s)) & 1;
    u32 hi = 0xf000 | (s << 10) | (((u32)off >> 12) & 0x3ff), lo = 0xd000 | (j1 << 13) | (j2 << 11) | (((u32)off >> 1) & 0x7ff);
    return hi | lo << 16;
}
static u32 val(const og_set_t *s, const og_w *w)
{
    switch (w->v) {
    case V_REC: return (u32)recs[s->mode == 1 ? 0 : 6 - s->cls];   /* Crop 24p chain / Full Sensor by rate class (5 = 24p .. 3 = 30p) */
    case V_LV: return bl_word(w->a & 0xffffff, (u32)og_lv_fmt);
    case V_MODE: return s->mode;         case V_FPS: return s->fps;   case V_F100: return s->f100;
    case V_DRV: return s->mode == 4 ? 0x1000000du : 0x40000024u;   /* mode 4's own drive (the FHD drive tears the bottom) / the movie drive */
    case V_CLS: return s->cls;
    case V_ASP: return s->asp == 3 && !(og169 & 1) ? w->o : 0x2800u | s->q;
    case V_DSP: return s->asp == 3 && !(og169 & 2) ? w->o : 0x21032004u;
    case V_W: case V_H: { u32 i = (&s->sw)[(w->v - V_W) + 2 * (u32)og11_in];   /* sw, sh, fw, fh: 1:1 takes the file size */
        return MOVI(w->o, i); }
    default: return w->v;
    }
}
static void copy(u32 *d, u32 n, u32 src) { for (u32 i = 0; i < n; i++) d[i] = p_peek32(src + 4 * i); }
/* movie records for timing row 22 (built at apply from the camera's own tables) */
static void build_recs(void)
{
    /* Crop 24p: the mode-10 29.97 record + sub-table with the 24p rate fields (mode 9 23.98) and the GX80 full_height values */
    static const u16 ro[] = { 0x10, 0x1a, 0x1c, 0x1e, 0x2a, 0x34, 0x46, 0x4a, 0xea, 0xf4, 0x100, 0x108 };
    copy(sub_c24, NA(sub_c24), GA(0x6fd,0x138));
    for (u32 i = 0; i < NA(ro); i++) set16(sub_c24, ro[i], p_peek16(GA(0x6fc,0xf44) + ro[i]));
    set16(sub_c24, 0x46, 892); set16(sub_c24, 0x108, 892);
    set16(sub_c24, 0x06, 18); set16(sub_c24, 0x0c, 3488); set16(sub_c24, 0x24, 244);
    set16(sub_c24, 0x106, 872); set16(sub_c24, 0x13c, 872); set16(sub_c24, 0x10e, 2);
    set16(sub_c24, 0x110, 878); set16(sub_c24, 0x112, 3166);
    copy(rec_c24, NA(rec_c24), GA(0x6fd,0x3e0));
    set16(rec_c24, 0x08, 770); set16(rec_c24, 0x0a, 1100); set16(rec_c24, 0x0c, 3571);
    rec_c24[0x1c / 4] = (u32)sub_c24;
    /* Full Sensor: the FHD 24p record 0x6fbedc and its sub-table 0x6fbd10 (rows 1316 -> 1716); 25 / 30p: shorter frame
     * (VMAX 3735 x 23.976 / rate), 30p with mode 8's 29.97 rate fields */
    copy(rec_f24, NA(rec_f24), GA(0x6fb,0xedc)); copy(sub_f24, NA(sub_f24), GA(0x6fb,0xd10));
    set16(sub_f24, 0x0c, 1716); rec_f24[0x1c / 4] = (u32)sub_f24;
    for (u32 i = 0; i < NA(rec_f25); i++) rec_f25[i] = rec_f30[i] = rec_f24[i];
    set16(rec_f25, 0x0c, 3582);
    set16(rec_f30, 0x0c, 2988); set16(rec_f30, 0x0a, 781);
    for (u32 i = 0; i < NA(sub_f30); i++) sub_f30[i] = sub_f24[i];
    static const u16 f30[] = { 0x2a, 0x34, 0xea, 0xf4, 0x100 };
    for (u32 i = 0; i < NA(f30); i++) set16(sub_f30, f30[i], p_peek16(GA(0x6fc,0xbc0) + f30[i]));
    set16(sub_f30, 0x46, 818); set16(sub_f30, 0x108, 1494); set16(sub_f30, 0x4a, 0x4b);
    rec_f30[0x1c / 4] = (u32)sub_f30;
}
/* Full Sensor is recorded at the size the sensor delivers (1 Jan 2027, owner's camera: records at 24 / 25 / 30p). The
 * 2x2 read of the 4592x3444 window gives 2296x1722; the file holds exactly that picture, not scaled: a 2304x1728 frame
 * (144x108 macroblocks) with the crop of 8 columns / 6 rows in the sequence header, as 1920x1080 is coded in 1088 rows.
 * History and evidence: docs/G80-STATUS.md ("Native recording + playback: what we learned"), probe code in git up to
 * 86baeb1 (NOVA.CFG nat 987). What the camera needs for a size it has no mode for:
 *  - resizer: the Full Sensor part points YUV size index 3 to the 640x480 case (P_FULL); that case's two numbers
 *    become 2296 / 1722 (its aspect pair is 4:3 already);
 *  - encoder / recording set-up size 0x24d982: the 3328x2496 branch answers 2296x1722;
 *  - rate controller 0xdb96b4 (ARM, postboot2; a fixed size list, any other size = error 0xab010002 = a start that
 *    never comes): the 3328x2496 entry answers for every size that reaches it (2296 is not an ARM immediate, so the
 *    two branches after its compares go) with the byte budget of 2304x1728;
 *  - stripe records of the encoder entries 13 / 14 / 21 / 26 (4:3 30p / 25p / 24.00p / 23.976p; 0x1d89cfc + 0x68 x
 *    entry): {78, 0} {78, 16224} for 3328x2496 become {54, 0} {54, 7776}.
 * 16:9 Full Sensor (2296x1292 in 2304x1296 = 144x81 macroblocks) is the second form of the same words: height 1292,
 * budgets of 2304x1296, stripes {41, 0} {40, 5904} (the camera's own 3840x2160 entries hold {68, 0} {67, 16320}: the
 * first stripe takes the odd row). NOT camera-tested.
 * The words go in with a Full Sensor set and out with it, never while recording. Every word is compared with its
 * stock value first: if one differs, the set is not applied (og_apply; og_poll tries again). */
static const og_w P_NAT[] = {
    { P4(0x18d,0x8b8), 0x2080f240u, 0x00f8f640u },        /* 640x480 case of the YUV size switch: movw r0, #2296 */
    { P4(0x18d,0x8be), 0x10e0f240u, 0x60baf240u },        /*                                      movw r0, #1722 */
    { P4(0x24d,0x9a4), 0x5000f640u, 0x00f8f640u },        /* 0x24d982, 3328x2496 branch: w 2296 */
    { P4(0x24d,0x9aa), 0x10c0f640u, 0x60baf240u },        /*                             h 1722 */
    { P4(0xdb9,0x76c), 0xe3080800u, 0xe30c0800u },        /* 0xdb96b4 budget 0x2f8800 -> 0x16c800 (2304 x 1728 x 3/8) */
    { P4(0xdb9,0x770), 0xe340002fu, 0xe3400016u },
    { P4(0xdb9,0x774), 0xe3013000u, 0xe3093000u },        /*          budget 0x5f1000 -> 0x2d9000 (2304 x 1728 x 3/4) */
    { P4(0xdb9,0x778), 0xe340305fu, 0xe340302du },
    { P4(0xdb9,0x750), 0x1a00000bu, 0xe1a00000u },        /*          bne (width) -> nop */
    { P4(0xdb9,0x75c), 0x1a000027u, 0xe1a00000u },        /*          bne (height) -> nop */
};
static u8 nat_in;                                         /* the form in place: 0 none, 1 4:3 (2296x1722), 2 16:9 (2296x1292) */
static u32 nat_v(u32 k, int form)                         /* the value of P_NAT[k] in a form */
{
    static const u8 m[NA(P_NAT)] = { 0, 1, 0, 2, 3, 4, 5, 6, 0, 0 };
    static const u32 v2[6] = { MOVI(0x10e0f240u, 1292), MOVI(0x10c0f640u, 1292),   /* movw r0, #1292 */
        0xe3010600u, 0xe3400011u,                         /* budget 0x111600 (2304 x 1296 x 3/8) */
        0xe3023c00u, 0xe3403022u };                       /* budget 0x222c00 (2304 x 1296 x 3/4) */
    return form == 2 && m[k] ? v2[m[k] - 1] : P_NAT[k].v;
}
static int nat_ent(int to, int from, int write)           /* stripe records: check that form `from` is in place, or write form `to` */
{
    static const u8 NAT_E[4] = { 13, 14, 21, 26 }, o[3] = { 0x48, 0x50, 0x54 };
    static const u16 NAT_S[3][3] = { { 78, 78, 16224 }, { 54, 54, 7776 }, { 41, 40, 5904 } };   /* entry +0x48, +0x50, +0x54 */
    for (u32 i = 0; i < NA(NAT_E); i++) { u32 e = GA(0x1d89,0xcfc) + 0x68u * NAT_E[i];
        if (p_peek32(e + 0x44) != 2 || p_peek32(e + 0x4c) != 0) return 0;   /* two stripes, the first from MB 0 */
        for (u32 k = 0; k < 3; k++) { if (write) p_poke32(e + o[k], NAT_S[to][k]); else if (p_peek32(e + o[k]) != NAT_S[from][k]) return 0; } }
    return 1;
}
static int nat_put(int form)                              /* 1 = done; 0 = refused (a word is not stock), nothing written */
{
    u32 k;
    if (form == nat_in) return 1;
    if (nat_in) {                                         /* out: only words that are ours go back */
        if (nat_ent(0, nat_in, 0)) nat_ent(0, 0, 1);
        for (k = 0; k < NA(P_NAT); k++) if (rd(&P_NAT[k]) == nat_v(k, nat_in)) wr(&P_NAT[k], P_NAT[k].o);
        nat_in = 0;
    }
    if (!form) return 1;
    for (k = 0; k < NA(P_NAT); k++) if (rd(&P_NAT[k]) != P_NAT[k].o) return 0;
    if (!nat_ent(0, 0, 0)) return 0;
    for (k = 0; k < NA(P_NAT); k++) wr(&P_NAT[k], nat_v(k, form));
    nat_ent(form, 0, 1);
    nat_in = (u8)form;
    return 1;
}
/* Native playback fix (docs/G80-STATUS.md, "Native playback: SOLVED", 1 Jan 2027; camera-proven at 24 / 25 / 30p with
 * build 1c9d8b22, commit 86baeb1). The camera's player shows "This motion image cannot be played" on a 2304x1728 clip for
 * three reasons in a row; each gets its own change, in only while the camera is in playback, every firmware word
 * checked against stock first and put back on leaving:
 *  1. player clip set-up 0xf906b0: the track record ([clip + 0x4c]) of a size the player has no code for is format
 *     class 5 (two fields by + 0x134) with no time values. It gets the values of a 3328x2496 clip: class 8 (frames),
 *     + 0x12c 1, + 0x138 90000, + 0x13c low half 3003 (the camera's own 24p 3328x2496 record holds 3003 too).
 *  2. decode filter format set-up 0xe7e180 (this, pin, format): scan (+ 0x2c) must be 0x100001 (frames); with 1 it
 *     arrives so, the line stays for an order in which it does not.
 *  3. the same function makes the frame duration this + 0x15c = 90000 x 100 / format + 0x50. The format says 2997
 *     (3003), the pictures carry the file's own times (24p 3750, 25p 3600). The time check at 0xe811f4 (and 0xe7cf30)
 *     reports error 0xab010003 when a kind 3 picture is more than 15 away from the kept time (last picture time +
 *     frame duration). The frame duration is taken from the clip: the first picture of a clip (kind 1) has the time
 *     of two pictures (ctts 3 pictures - edit list 1 picture, in every 24p / 25p / 30p file of this encoder), so half
 *     of it is the picture step. It goes into this + 0x15c at every call of the check for that filter, and into the
 *     format's rate (9000000 / step) the next time; before the first picture of the first clip the rate is 2400.
 * Firmware 1.6 words only (another version: nothing is written, and such a clip is not played by the camera). */
#define NF_PL GA(0xf90,0x6b0)
#define NF_FM GA(0xe7e,0x180)
#define NF_TS GA(0xe81,0x1f4)
static u32 nf_this, nf_step; static u8 nf_in;   /* filter, the picture step of the clip it plays */
#define NF_SZ(w, h) (((w) == 2304 && ((h) == 1728 || (h) == 1296)) || ((w) == 2296 && ((h) == 1722 || (h) == 1292)) || ((w) == 2288 && (h) == 1712))   /* + 16:9 Full Sensor 2296x1292 in 2304x1296 (NOT camera-tested) */   /* clips of the 1 Jan test builds; Full Sensor (crop in the SPS); cut to whole macroblocks (not built) */
/* 1 Jan (owner's camera test, nat 987, P1090679): a true 1:1 clip (2296x1722 shown, 2304x1728 coded, crop in the SPS)
 * plays with 1-3 but its lower half (the second decoder core's stripe, rows 864..1727 coded) sits wrong on the camera's
 * screen: shifted, colours off, a noise band. The recorder writes 2296x1722 into tkhd, avc1 and the PANA size; the
 * 2304x1728 clips carry 2304x1728 there and play clean. So the player is given the coded size: the track record and
 * the decode filter format get 2304x1728 (inferred: the player places the second stripe at height / 2 = 861 rows
 * instead of the coded 864 = 54 macroblock rows, and chroma at 430.5). The file is not touched: PC players keep the
 * exact 2296x1722 (SPS crop); the camera's own screen shows the coded frame, 8 columns / 6 rows more. Camera-tested
 * 1 Jan (24 / 25 / 30p play clean). */
#define NF_CROP  (1722u << 16 | 2296u)
#define NF_CODED (1728u << 16 | 2304u)
#define NF_CROP2  (1292u << 16 | 2296u)                   /* 16:9 Full Sensor */
#define NF_CODED2 (1296u << 16 | 2304u)
#define NF_PTR(x) ((u32)(x) >= 0x00100000u && (u32)(x) < 0x30000000u && !((u32)(x) & 3))
#ifndef HQ_PB
#define HQ_PB 0                                           /* 1: probe, XCF=-DHQ_PB=1: Hidden quality clips in the camera's player (G80-STATUS "Hidden quality playback"); brings NATFIX_LOG */
#endif
#if HQ_PB
#undef NATFIX_LOG
#define NATFIX_LOG 1
#endif
#ifndef NATFIX_LOG
#define NATFIX_LOG 0                                      /* 1: probe of the fix, XCF=-DNATFIX_LOG=1: A:\NF<entry><snap>.LOG in playback */
#endif
#if NATFIX_LOG
/* 1 Jan (owner's camera test of natfix2): true 1:1 2296x1722 plays at 24p and 25p, 30p (P1090683) shows the toast;
 * a 2304x1728 30p clip plays with the same fix. The files differ only in size, SPS crop and maker-note size code
 * (tag 0x9d 5 vs 0x0c). This log shows what the fix saw and did: P track record +0x11c..+0x148 before the fix and
 * which changes acted, F the format (scan, width, height, rate) before the fix, U the time check (count, step, first
 * 8 and last 8 calls: picture time, kept time, kind | this+0x15c << 8), E the decode filter's error reports 0xe7b13c. */
static u32 nfl_p[12], nfl_pn, nfl_px, nfl_f[4], nfl_fn, nfl_fx, nfl_un, nfl_u[16][3], nfl_en, nfl_e[4][2];
static char *nfl_hex(char *p, u32 v, int n) { while (n-- > 0) *p++ = "0123456789abcdef"[v >> (4 * n) & 15]; return p; }
#if HQ_PB
#define HQL_NC 6
static struct { u32 rec[20], fmt[5], u[8][3], e[3][2]; u16 nf, nu, ne, pad; } hql[HQL_NC];
static u32 hql_n;
#endif
u32 nfl_err(u32 err, u32 line)
{
    u32 n = nfl_en; if (n < 4) { nfl_e[n][0] = err; nfl_e[n][1] = line; } nfl_en = n + 1;
#if HQ_PB
    if (hql_n && hql_n <= HQL_NC) { n = hql[hql_n - 1].ne; if (n < 3) { hql[hql_n - 1].e[n][0] = err; hql[hql_n - 1].e[n][1] = line; } if (n < 0xffff) hql[hql_n - 1].ne = (u16)(n + 1); }
#endif
    return GA(0xe7b,0x140);
}
#ifdef CUBE_HOST
static void nfl_eh(void) { }
#else
__attribute__((naked, target("arm"))) static void nfl_eh(void)
{
    __asm__ volatile("push {r0-r4, lr}\n mov r0, r1\n mov r1, r2\n bl nfl_err\n mov r12, r0\n pop {r0-r4, lr}\n"
                     " push {r4, r5, r6, lr}\n bx r12\n");
}
#endif
static void nfl_write(int ent, int snap)
{
#if HQ_PB
    (void)ent; (void)snap; return;                        /* round 2: no timed NF files (no freeze in round 1), room for the AF readout */
#else
    extern char nova_scratch[];
    static char fn[] = "a:\\NFA1.LOG";
    char *p = nova_scratch; u32 i, j, n;
    *p++ = 'P'; p = nfl_hex(p, nfl_px, 1); *p++ = ' '; p = nfl_hex(p, nfl_pn, 4);
    for (i = 0; i < 12; i++) { *p++ = ' '; p = nfl_hex(p, nfl_p[i], 8); } *p++ = '\n';
    *p++ = 'F'; p = nfl_hex(p, nfl_fx, 1); *p++ = ' '; p = nfl_hex(p, nfl_fn, 4);
    for (i = 0; i < 4; i++) { *p++ = ' '; p = nfl_hex(p, nfl_f[i], 8); } *p++ = '\n';
    n = nfl_un; *p++ = 'U'; p = nfl_hex(p, n, 4); *p++ = ' '; p = nfl_hex(p, nf_step, 8); *p++ = '\n';
    for (i = 0; i < 16 && i < n; i++) { const u32 *e = nfl_u[i < 8 || n <= 16 ? i : 8 + (n - 8 + (i - 8)) % 8];
        *p++ = 'U'; *p++ = i < 8 ? 'f' : 'l'; for (j = 0; j < 3; j++) { *p++ = ' '; p = nfl_hex(p, e[j], 8); } *p++ = '\n'; }
    n = nfl_en; *p++ = 'E'; p = nfl_hex(p, n, 4);
    for (i = 0; i < 4 && i < n; i++) { *p++ = ' '; p = nfl_hex(p, nfl_e[i][0], 8); *p++ = ':'; p = nfl_hex(p, nfl_e[i][1], 8); } *p++ = '\n';
    fn[5] = (char)('A' + (ent > 25 ? 25 : ent)); fn[6] = (char)('0' + snap);
    p_file_write(fn, nova_scratch, (u32)(p - nova_scratch));
#endif
}
#endif
#if HQ_PB
/* Hidden quality playback probe (log only; no word of the player is changed for a clip that is not a Native size).
 * One record per clip set-up (0xf906b0) of a playback visit, the first HQL_NC kept: R = track record + 0x11c .. + 0x168
 * (size, file format, class, rate code, time values, then the audio part + 0x140 .. + 0x160 that 0xf29e1c fills:
 * + 0x144 = 0 for AAC and 3 for any other audio), F = the first decode filter format after it (scan, width, height,
 * rate, this + 0x158) with its count, U = the time check (count; first 4 and last 4 calls: picture time, kept time,
 * kind | this + 0x15c << 8), E = the decode filter's error reports (count; first 3: error, source line). Written as
 * A:\HQ<visit>.LOG 3 s after the camera is back on the plain shooting screen (a write at the mode change is not safe,
 * expo.c b20). Round 2: the timed NF<visit><snap>.LOG files are off in this build. */
static void hql_write(int ent)
{
    extern char nova_scratch[];
    static char fn[] = "a:\\HQA.LOG";
    char *p = nova_scratch; u32 c, i, j, n;
    *p++ = 'N'; p = nfl_hex(p, hql_n, 4); *p++ = '\n';
    for (c = 0; c < HQL_NC && c < hql_n; c++) {
        *p++ = 'R'; p = nfl_hex(p, c, 1);
        for (i = 0; i < 20; i++) { *p++ = ' '; p = nfl_hex(p, hql[c].rec[i], 8); } *p++ = '\n';
        *p++ = 'F'; p = nfl_hex(p, c, 1); *p++ = ' '; p = nfl_hex(p, hql[c].nf, 4);
        for (i = 0; i < 5; i++) { *p++ = ' '; p = nfl_hex(p, hql[c].fmt[i], 8); } *p++ = '\n';
        n = hql[c].nu; *p++ = 'U'; p = nfl_hex(p, c, 1); *p++ = ' '; p = nfl_hex(p, n, 4); *p++ = '\n';
        for (i = 0; i < 8 && i < n; i++) { const u32 *e = hql[c].u[i < 4 || n <= 8 ? i : 4 + (n - 4 + (i - 4)) % 4];
            *p++ = 'U'; *p++ = i < 4 ? 'f' : 'l'; for (j = 0; j < 3; j++) { *p++ = ' '; p = nfl_hex(p, e[j], 8); } *p++ = '\n'; }
        n = hql[c].ne; *p++ = 'E'; p = nfl_hex(p, c, 1); *p++ = ' '; p = nfl_hex(p, n, 4);
        for (i = 0; i < 3 && i < n; i++) { *p++ = ' '; p = nfl_hex(p, hql[c].e[i][0], 8); *p++ = ':'; p = nfl_hex(p, hql[c].e[i][1], 8); } *p++ = '\n';
    }
    fn[5] = (char)('A' + (ent > 25 ? 25 : ent));
    p_file_write(fn, nova_scratch, (u32)(p - nova_scratch));
}
#define HQL_CUR (hql_n ? &hql[(hql_n > HQL_NC ? HQL_NC : hql_n) - 1] : 0)
#endif
void nf_pl(const u32 *ci)
{
    u32 *q;
    if (!NF_PTR(ci)) return;
    q = (u32 *)ci[0x13];
    if (!NF_PTR(q)) return;
    if (NF_SZ(q[0x47] & 0xffff, q[0x47] >> 16)) nf_step = 0;   /* a clip being opened: no step carried over from the last one */
#if NATFIX_LOG
    if (!nfl_pn++) { for (u32 i = 0; i < 12; i++) nfl_p[i] = q[0x47 + i]; nfl_px = 0; }
#endif
#if HQ_PB
    if (hql_n < HQL_NC) { u32 i; for (i = 0; i < 20; i++) hql[hql_n].rec[i] = q[0x47 + i];
        hql[hql_n].nf = hql[hql_n].nu = hql[hql_n].ne = 0; }
    if (hql_n < 0xffff) hql_n++;
#endif
    if (NF_SZ(q[0x47] & 0xffff, q[0x47] >> 16) && q[0x49] == 5 && !q[0x4e]) {
        q[0x49] = 8; q[0x4b] = 1; q[0x4e] = 90000; q[0x4f] = (q[0x4f] & 0xffff0000u) | 3003u;
#if NATFIX_LOG
        nfl_px |= 1;
#endif
    }
    if (q[0x47] == NF_CROP || q[0x47] == NF_CROP2) { q[0x47] = q[0x47] == NF_CROP ? NF_CODED : NF_CODED2;
#if NATFIX_LOG
        nfl_px |= 2;
#endif
    }
}
void nf_fmt(const u32 *t, u32 pin, u32 *f)
{
    if (!NF_PTR(t) || !NF_PTR(f) || !pin || t[0x32] != pin) return;
#if HQ_PB
    if (HQL_CUR) { if (!HQL_CUR->nf) { HQL_CUR->fmt[0] = f[11]; HQL_CUR->fmt[1] = f[15]; HQL_CUR->fmt[2] = f[16]; HQL_CUR->fmt[3] = f[20]; HQL_CUR->fmt[4] = t[0x56]; }
        if (HQL_CUR->nf < 0xffff) HQL_CUR->nf++; }
#endif
    if (!NF_SZ(f[15], f[16])) { if ((u32)t == nf_this) nf_this = 0; return; }
#if NATFIX_LOG
    if (!nfl_fn++) { nfl_f[0] = f[11]; nfl_f[1] = f[15]; nfl_f[2] = f[16]; nfl_f[3] = f[20];
        nfl_fx = (f[15] == 2296) | (f[11] != 0x100001u) << 1 | (f[20] == 2997) << 2; }
#endif
    if ((u32)t != nf_this) nf_step = 0;                   /* another filter: no step carried over */
    nf_this = (u32)t;
    if (f[15] == 2296 && f[16] == 1722) { f[15] = 2304; f[16] = 1728; }
    if (f[15] == 2296 && f[16] == 1292) { f[15] = 2304; f[16] = 1296; }
    if (f[11] != 0x100001u) f[11] = 0x100001u;
    if (f[20] == 2997) f[20] = nf_step ? 9000000u / nf_step : 2400;   /* 2400: 3750, the longest Native step (>= 25p / 30p) */
}
void nf_ts(u32 *t, u32 pts, u32 r8)
{
    const u8 *pic;
#if HQ_PB
    if (NF_PTR(t) && HQL_CUR) { u32 n = HQL_CUR->nu, *e = HQL_CUR->u[n < 4 ? n : 4 + (n - 4) % 4];
        pic = (const u8 *)t[0x38];
        e[0] = pts; e[1] = r8 < 0x200u ? t[r8] : 0xeeeeeeeeu;
        e[2] = ((u32)pic >= 0x00100000u && (u32)pic < 0x30000000u ? pic[0x7c] : 0xffu) | t[0x57] << 8;
        if (n < 0xffff) HQL_CUR->nu = (u16)(n + 1); }
#endif
    if ((u32)t != nf_this || !nf_this) return;
    pic = (const u8 *)t[0x38];
    if ((u32)pic >= 0x00100000u && (u32)pic < 0x30000000u && pic[0x7c] == 1 && pts >= 4000 && pts <= 10000) {
        nf_step = pts >> 1; }
    if (nf_step) t[0x57] = nf_step;
#if NATFIX_LOG
    { u32 n = nfl_un++, *e = nfl_u[n < 8 ? n : 8 + (n - 8) % 8];
      e[0] = pts; e[1] = r8 < 0x200u ? t[r8] : 0xeeeeeeeeu;   /* the word the check loads: ldr r3, [r4, r8, lsl #2] */
      e[2] = ((u32)pic >= 0x00100000u && (u32)pic < 0x30000000u ? pic[0x7c] : 0xffu) | t[0x57] << 8; }
#endif
}
#ifdef CUBE_HOST
static void nf_plh(void) { }
static void nf_tsh(void) { }
static void nf_fmh(void) { }
#else
__attribute__((naked, target("arm"))) static void nf_tsh(void)
{
    __asm__ volatile("push {r0-r3, r12, lr}\n mov r0, r4\n mov r1, r7\n mov r2, r8\n bl nf_ts\n pop {r0-r3, r12, lr}\n"
                     " ldr r3, [r4, r8, lsl #2]\n ldr pc, =0xe811f8\n .ltorg\n");
}
__attribute__((naked, target("arm"))) static void nf_plh(void)
{
    __asm__ volatile("push {r0-r3, r12, lr}\n mov r0, r2\n bl nf_pl\n pop {r0-r3, r12, lr}\n push {r4, r5, r6, lr}\n ldr pc, =0xf906b4\n .ltorg\n");
}
__attribute__((naked, target("arm"))) static void nf_fmh(void)
{
    __asm__ volatile("push {r0-r3, r12, lr}\n bl nf_fmt\n pop {r0-r3, r12, lr}\n push {r4-r11, lr}\n ldr pc, =0xe7e184\n .ltorg\n");
}
#endif
#if NATFIX_LOG
#define NF_NH 4
#else
#define NF_NH 3
#endif
void natfix_tick(void)
{
    extern int p_playback(void);
#if NATFIX_LOG
    static const u32 at[NF_NH] = { NF_PL, NF_FM, NF_TS, GA(0xe7b,0x13c) }, st[NF_NH] = { 0xe92d4070u, 0xe92d4ff0u, 0xe7943108u, 0xe92d4070u };
    u32 to[NF_NH] = { (u32)nf_plh & ~3u, (u32)nf_fmh & ~3u, (u32)nf_tsh & ~3u, (u32)nfl_eh & ~3u }, i;
    static u32 t_pb; static u8 ent, snap;
#else
    static const u32 at[NF_NH] = { NF_PL, NF_FM, NF_TS }, st[NF_NH] = { 0xe92d4070u, 0xe92d4ff0u, 0xe7943108u };
    u32 to[NF_NH] = { (u32)nf_plh & ~3u, (u32)nf_fmh & ~3u, (u32)nf_tsh & ~3u }, i;
#endif
    int pb = p_playback();
#if HQ_PB
    { extern int p_plain_shooting(void); extern int p_recording(void); static u32 t_out; static u8 hq_ent, hq_due;
      if (pb) { hq_due = 1; t_out = 0; }
      else if (hq_due && !nf_in) {
          if (!p_plain_shooting() || p_recording()) t_out = 0;
          else if (!t_out) t_out = p_ticks() | 1;
          else if (p_ticks() - t_out >= 3000u) { hq_due = 0; t_out = 0; if (hql_n) hql_write(hq_ent); hq_ent++; hql_n = 0; } } }
#endif
#if NATFIX_LOG
    if (pb && nf_in && snap < 2 && p_ticks() - t_pb >= (snap ? 11000u : 5000u)) { snap++; nfl_write(ent, snap); }
#endif
    if ((pb != 0) == nf_in) return;
    for (i = 0; i < NF_NH; i++) to[i] = 0xea000000u | ((to[i] - (at[i] + 8)) >> 2 & 0xffffffu);
    if (pb) {
        for (i = 0; i < NF_NH; i++) if (p_peek32(at[i]) != st[i]) return;
        nf_this = 0; nf_step = 0;
#if NATFIX_LOG
        nfl_pn = nfl_fn = nfl_un = nfl_en = 0; nfl_px = nfl_fx = 0; t_pb = p_ticks(); snap = 0;
#endif
        for (i = NF_NH; i--; ) p_code_patch(at[i], (const u8 *)&to[i], 4);
        nf_in = 1;
    } else {
        for (i = 0; i < NF_NH; i++) if (p_peek32(at[i]) == to[i]) p_code_patch(at[i], (const u8 *)&st[i], 4);
        nf_in = 0; nf_this = 0; nf_step = 0;
#if NATFIX_LOG
        ent++;
#endif
    }
}
static int og_apply(int r)
{
    if (applied) return 0;
    if (!stock()) return -1;
    if (OGS[r].mode == 4 && !nat_put(OGS[r].asp == 3 ? 2 : 1)) return -1;       /* Full Sensor: the words of its own file size first */
    build_recs();
    og11_in = A3(og_area);
    EACH(&OGS[r], w) wr(w, val(&OGS[r], w));
    applied = 1; cur = r;
#if OG_RELATCH
    { extern void og_relatch_arm(void); og_relatch_arm(); }
#endif
    return 0;
}
static void og_restore(void)
{
    if (cur >= 0) EACH(&OGS[cur], w) wr(w, w->o);
    nat_put(0);
    applied = 0; cur = -1;
}
/* the set for this Rec Quality, Open Gate and Image Area, or -1 with the reason in why */
static int og_pick_q(int asp, int area, u32 q, int *w);
static int og_pick(int asp, int area, int *w) { return og_pick_q(asp, area, p_peek8(G80_QUALITY), w); }
static int og_pick_q(int asp, int area, u32 q, int *w)
{
    *w = OGW_REC;
    if (asp == 3 && area != 2) { *w = OGW_NA; return -1; }   /* 16:9 has Full Sensor sets only; the oversampled 16:9 is k4_poll's */
    if (asp == 2 && !A3(area)) area = 1;                  /* 24 Dec (owner): 3:2 has no Full Sensor set: Crop (31 Dec: or 1:1) */
    if (p_peek8(G80_FORMAT) != 5) return -1;
    if (p_peek8(GA(0x20bd,0x43c)) != 0) { *w = OGW_4KPHOTO; return -1; }
    if (G80_ESTAB_ON()) { *w = OGW_ESTAB; return -1; }
    int c = -1, f = -1;                                   /* c: every pixel read (a Crop set also records 1:1; area-3 sets only 1:1) */
    for (u32 i = 0; i < NS; i++) if (OGS[i].q == q && (OGS[i].p[0] != I_K24B || k94_ok())) { *w = OGW_COMBO; if (OGS[i].asp == asp) { if (OGS[i].area == 2) f = (int)i; else if (OGS[i].area == 1 || A3(area)) c = (int)i; } }
    int r = area == 2 ? f : area || c >= 0 ? c : f;
    if (r >= 0) *w = OGW_OK;
    return r;
}
static int og_ready(void) { return og_pick(og_asp, og_area, &why); }

int og_fps(void) { return cur >= 0 ? OGS[cur].fps : 0; }
int og_mode4(void) { return cur >= 0 && OGS[cur].mode == 4; }
int og_asp_cur(void) { return cur >= 0 ? OGS[cur].asp : 0; }   /* the set in place: 1 4:3, 2 3:2, 0 none (hud.c frame) */
int og_state(void) { return armed && og_asp != 3 ? og_asp : OG_OFF; }   /* feat.c's Open Gate (cfg.open_gate): 16:9 Full Sensor is armed here */
int og_is24(void) { return applied; }
int og_is24c(void) { return 0; }                          /* the GX80 24.00p playback mark (expo.c) is not ported */
int og_is24c23(void) { return 0; }
int og_fh_active(void) { return applied; }
int og_paused(void) { return armed && !applied; }
/* mode: 0 off (restores), 1 4:3, 2 3:2: arms; the set goes in when Rec Quality matches (og_poll). 0 ok, <0 refused */
static char crop_nm[] = "Crop 1.11x", nat_nm[] = "1:1 1.38x";
const char *const og_area_name[4] = { "Auto", crop_nm, "Full Sensor 2.3K", nat_nm };   /* the Image Area choices: Crop and 1:1 name their factor */
static int crop100(int sw) { return (459200 + sw / 2) / sw; }   /* sensor width 4592 / window width, x100 */
static void fac(char *d, int sw) { char t[12]; fmt_int(t, crop100(sw)); d[0] = t[0]; d[2] = t[1]; d[3] = t[2]; }   /* "1.38": always three digits */
/* 31 Dec (owner): the Crop label is the real factor of this Open Gate's Crop set for the Rec Quality set (else its first) */
static void og_crop_name(int asp)
{
    int c = -1; u32 q = p_peek8(G80_QUALITY);
    for (u32 i = 0; i < NS; i++) if (OGS[i].asp == asp && OGS[i].area == 1 && (c < 0 || OGS[i].q == q)) c = (int)i;
    if (c < 0) return;
    fac(crop_nm + 5, OGS[c].sw);
}
int og_set(int mode)
{
    if (p_recording()) return -2;
    if (mode) og_crop_name(mode);
    if (mode == OG_OFF) { armed = 0; if (applied) og_restore(); return 0; }
    if (!applied && !stock()) return -1;
    armed = 1; og_asp = mode;
    if (applied) og_restore();
    { int r = og_ready(); if (r >= 0) og_apply(r); }      /* refused (Full Sensor words not stock yet): og_poll tries again */
    return 0;
}
/* slow loop: the right set in place for Rec Quality / Image Area, paused otherwise; never while recording.
 * Returns +1 applied, -1 paused, 0 no change. */
/* 19 Dec test ogr3: at boot with HDMI the camera keeps the stock readout in standby until Rec Quality changes. NOVA
 * does the user's fix itself, as two separate changes on the UI task (setter 0x334ad8 + the menu-close change request
 * 0x1f694a(1) / 0x1f66ec(1)): 4K 25p, then 2 s later back. Gated on live view being up for 1 s. Diagnostics in the tag. */
#if OG_RELATCH
static volatile u32 rl_runs, rl_ret, rl_tfire, rl_tapply, rl_tlive;
static void og_relatch_ui(u32 q)
{
    ((void (*)(u32))(GA(0x334,0xad8) | 1))(q);
    ((void (*)(u32))(GA(0x1f6,0x94a) | 1))(1);
    ((void (*)(u32))(GA(0x1f6,0x6ec) | 1))(1);
    rl_runs++;
}
/* ogr5: the set for Rec Quality q goes in BEFORE the camera is switched to q: the setter rebuilds live view at once
 * (ogr4: 25p came up wide, the step back to 30p rebuilt before og_poll had put the 30p set back: crop again) */
static int og_pick_q(int asp, int area, u32 q, int *w);
static void og_preset(u32 q)
{
    int w, r = og_pick_q(og_asp, og_area, q, &w);
    if (r < 0 || r == cur) return;
    if (applied) og_restore();
    og_apply(r);
}
static int rl_state; static u32 rl_t, rl_q;                 /* 0 waiting, 1 armed, 3 first change sent, 2 done */
void og_relatch_arm(void) { if (!rl_state) { rl_state = 1; rl_tapply = p_ticks(); } }
static void og_relatch_tick(void)
{
    extern int hud_style(void); static u32 live_since; u32 now = p_ticks();
    if (!hud_style()) { live_since = 0; return; }
    if (!rl_tlive) rl_tlive = now;
    if (!live_since) { live_since = now | 1; return; }
    if ((int)(now - live_since) < 8000 || p_recording()) return;   /* ogr4: 8 s (with HDMI the notice lasts ~5 s and still counts as live view) */
    if (rl_state == 1 && applied) { rl_q = p_peek8(G80_QUALITY); rl_state = 3; rl_t = now; rl_tfire = now;
        u32 o = rl_q == 0x29 ? 0x28 : 0x29; og_preset(o); rl_ret = (u32)p_ui_call((u32)og_relatch_ui | 1, o, 0, 0, 0); }
    else if (rl_state == 3 && (int)(now - rl_t) >= 3000) { rl_state = 2; og_preset(rl_q); p_ui_call((u32)og_relatch_ui | 1, rl_q, 0, 0, 0); }
}
#endif
int og_poll(void)
{
#if OG_RELATCH
    og_relatch_tick();
#endif
    if (!armed || p_recording()) return 0;
    og_crop_name(og_asp);
    int want = og_ready();
    if (want == cur && (want < 0 || og11_in == (A3(og_area)))) return 0;
    if (applied) og_restore();
    if (want >= 0) return og_apply(want) == 0 ? 1 : 0;   /* a refused apply retries quietly */
    return -1;
}
void og_uv_changed(void) { }
/* 24 Dec (owner): 4K 24p full width. Stock 4K 24p reads mode 9 (4644x2600, 1:1) and the ISP takes a 4128x2322 window
 * (1.11x crop) scaled to 3840x2160. The window function 0x127846 gets the 16:9 photo size 4592x2584 instead: ~11 %
 * wider and taller, same sensor mode, same encoder (static research, scratchpad af/4kfull_report.md). r8 / the height
 * also feed FHD 16:9 and 4K Photo, so the patch is in only while Rec Quality is 4K 24p MP4, open gate off, no 4K Photo,
 * E-Stab off; changed only while not recording. NOT camera-tested yet. */
static const og_w P_FW4K[] = {
    { P4(0x127,0x952), 0x0820f241u, 0x18f0f241u },        /* movw r8, #4128 -> #4592 (width, 16:9 branches) */
    { P4(0x127,0x9c4), 0x1012f640u, 0x2018f640u },        /* movw r0, #2322 -> #2584 (height, movie branch) */
    { P4(0x127,0x988), 0x1012f640u, 0x2018f640u },        /*                          (height, 4K Photo flag branch) */
};
/* 24 Dec (owner): a fourth Open Gate choice "16:9 full width" (menu value og_menu 3; stored as k4_full, cfg.open_gate
 * stays 0 so the 4:3 / 3:2 code paths do not see it). Off stays the camera's own 4K */
int k4_full, og_menu;                                     /* NOVA.CFG k4_full; og_menu = the Open Gate row: 0 Off, 1 4:3, 2 3:2, 3 16:9 */
/* 24 Dec (owner): 25p / 30p too. Stock 4K 25p / 30p read mode 8 (4644x2400: too few rows for 2584); their rows go to
 * the 4K Photo slots LVM 35 / 34 (mode 10, 4644x2740, the camera's own 25 / 30 fps timing), as 3:2 30p does (P_R30B;
 * the 25p rows P_FW25 are defined with the 3:2 parts above).
 * ISP load 297 (25p) / 356 (30p) Mpx/s. 24 Dec camera test: 25p clean (P1080526 / 528); 30p (rows LVM 22 -> 34,
 * 0x6f8260 / 0x6f83f0 0x16 -> 0x22) had visual glitches: not offered */
static u32 k4_on;                                         /* the Rec Quality whose set is in, 0 none */
static int k4_fps(u32 q) { return q == 0x2d ? 24 : q == 0x29 ? 25 : 0; }
static const og_w *k4_rows(u32 q, u32 *n) { *n = 2; if (q == 0x29) return P_FW25; *n = 0; return 0; }
static int k4_why(void)                                   /* OGW_OK, or why 16:9 full width waits */
{
    if (p_peek8(G80_FORMAT) != 5 || !k4_fps(p_peek8(G80_QUALITY))) return OGW_REC;
    if (p_peek8(GA(0x20bd,0x43c)) != 0) return OGW_4KPHOTO;
    if (G80_ESTAB_ON()) return OGW_ESTAB;
    return OGW_OK;
}
static u32 k4_want(void)                                  /* the Rec Quality to set up for, 0 none */
{
    extern int feat_open_gate(void); int g = feat_open_gate();
    og_menu = g ? g : k4_full ? 3 : 0;
#if OG_11
    fac(nat_nm + 4, og_menu == 2 ? 3504 : 3328);         /* the 1:1 label: the factor of this Open Gate's file width (4:3 / 3:2 only) */
#endif
    return k4_full && !g && og_area != 2 && !armed && !applied && k4_why() == OGW_OK ? p_peek8(G80_QUALITY) : 0;
}
static void k4_put(const og_w *p, u32 n, int on)         /* on: stock -> patched; off: only words that are ours go back */
{
    for (u32 i = 0; i < n; i++) if (on) wr(&p[i], p[i].v); else if (rd(&p[i]) == p[i].v) wr(&p[i], p[i].o);
}
static int k4_stock(const og_w *p, u32 n) { for (u32 i = 0; i < n; i++) if (rd(&p[i]) != p[i].o) return 0; return 1; }
int k4_poll(void)                                         /* +1 changed, 0 no change / refused */
{
    if (p_recording()) return 0;
    { extern int feat_open_gate(void); int fs = k4_full && !feat_open_gate() && og_area == 2;   /* 16:9 + Image Area Full Sensor: an open gate set */
      if (armed && og_asp == 3 && !fs) og_set(0);
      if (fs && !armed && !k4_on) og_set(3); }
    u32 w = k4_want(), n;
    if (w == k4_on) return 0;
    if (k4_on) { const og_w *r = k4_rows(k4_on, &n); k4_put(r, n, 0); k4_put(P_FW4K, NA(P_FW4K), 0); k4_on = 0; }
    if (w) { const og_w *r = k4_rows(w, &n);
             if (!k4_stock(P_FW4K, NA(P_FW4K)) || !k4_stock(r, n)) return 1;   /* stock code only */
             k4_put(P_FW4K, NA(P_FW4K), 1); k4_put(r, n, 1); k4_on = w; }
    return 1;
}
int k4_active(void) { return k4_on != 0; }
/* 31 Dec (issue #13, D2) probe, 1 Jan (owner): the Video row "FHD" Standard / Oversampled (osf_on, NOVA.CFG fhd_os).
 * Oversampled: FHD 24p / 25p MP4 record from a full-resolution (1:1) readout of the whole sensor width instead of
 * the 2x2 one; the raw size picker 0x127846 stays in its FHD branch and takes the 4592x2584 window, scaled 2.39x down
 * to 1920x1080; the encoder stays the stock FHD one. Desk findings (program image + live dump g80_live_1d00000.bin):
 *  - rows are {id, type, LVM, fps, flag record}; the record table 0x6f83e8 is keyed by the camera id of 0x2974c4. FHD
 *    24p = id 9, its own row (LVM field 0x6f8440); 0x6f8418 / 0x6f8454 are the 60p rows (id 6 / 2) and are not touched.
 *    Standby uses table 0x6f81a4 (FHD family, 24p), kind 2 (0x6f81d4). No other frame rate reads these two rows.
 *  - the picker takes its branch from the row's flag record and LVM, not from Rec Quality or the sensor mode.
 * 24p (qid 0x35): record + standby row LVM 28 -> 24 (the 4K 24p readout, sensor mode 9, 285 Mpx/s). NOT camera-tested
 * (the owner's camera runs at 50 Hz).
 * 25p (qid 0x15): record row only (50 Hz table 0x6f8514, camera id 7) LVM 27 -> 35 (mode 10, 4644x2740, 297 Mpx/s, as
 * 16:9 full width 25p; mode 8 of the 4K 25p row has too few rows for 2584). Its standby row (0x6f8134) is shared with
 * FHD 50p and stays stock: live view keeps the 2x2 readout until recording starts. Camera-tested 31 Dec (P1090651,
 * 300 frames clean, finer detail, framing close to the stock clip).
 * 30p (qid 0x14): not offered. The 4592x2584 window needs LVM 34 (356 Mpx/s), which glitched in 4K (24 Dec). The
 * probe's narrower forms (4K flag record: 4128x2322, and 3840x2160; rows 0x6f842c LVM 26 -> 22) were not camera-tested
 * at 30p and crop the view 1.11x / 1.2x. FHD 50 / 60p (camera id 6) are never touched.
 * Same pauses as 16:9 full width: open gate / full width set in, 4K Photo, E-Stabilization; Ex. Tele Conv. uses its
 * own rows (LVM 50..52) and stays stock. Stock check before, own words only on the way back, never while recording. */
static const og_w P_OSF[] = {
    { P4(0x6f8,0x440), 0x1c, 0x18 },                      /* 24p record row, camera id 9: LVM 28 -> 24 */
    { P4(0x6f8,0x1d4), 0x1c, 0x18 },                      /* 24p standby row (table 0x6f81a4, kind 2): LVM 28 -> 24 */
};
static const og_w P_OSF25W[] = { { P4(0x6f8,0x544), 0x1b, 0x23 } };   /* 25p record row, 50 Hz: LVM 27 -> 35 */
int osf_on; static u32 osf_n; static const og_w *osf_p;   /* the FHD row (NOVA.CFG fhd_os); the part in place and its size */
int osf_active(void) { return osf_n != 0; }
int osf_poll(void)                                        /* +1 in, -1 out, -2 refused (row back to Standard), 0 no change */
{
    if (p_recording()) return 0;
    u32 n = 0, q = p_peek8(G80_QUALITY); const og_w *p = 0;
    if (osf_on && !armed && !k4_on && p_peek8(G80_FORMAT) == 5 && p_peek8(GA(0x20bd,0x43c)) == 0 && !G80_ESTAB_ON()) {
        if (q == 0x35) { p = P_OSF; n = NA(P_OSF); }
        else if (q == 0x15) { p = P_OSF25W; n = 1; }
    }
    if (p == osf_p) return 0;
    if (osf_n) { k4_put(osf_p, osf_n, 0); osf_n = 0; osf_p = 0; if (!n) return -1; }
    if (!k4_stock(p, n)) { osf_on = 0; return -2; }
    k4_put(p, n, 1); osf_n = n; osf_p = p;
    return 1;
}
u32 og_diag_seq(void) { return 0; }
int og_fh_poll(void) { return 0; }
#define OG_DIAG 0                                         /* 19 Dec test ogd1: HDMI-at-boot standby crop (cached LV format) */
#if OG_DIAG
int fmt_hex(char *d, u32 v, int digits); static char *put(char *p, const char *s); static char *num(char *p, int v);
void og_dtext(char *b)                                    /* F cached LV format 0x1d9dc7a, D5 / D16 output-device tests 0x2703f6 */
{
    extern int hud_style(void); char *p = b;               /* R state, P ui_call ret, N runs, A apply / L live / F fire (0.1 s), S live now, Q */
    p = put(p, "R"); p = num(p, rl_state); p = put(p, " P"); p = num(p, (int)rl_ret); p = put(p, " N"); p = num(p, (int)rl_runs);
    p = put(p, " A"); p = num(p, (int)(rl_tapply / 100)); p = put(p, " L"); p = num(p, (int)(rl_tlive / 100));
    p = put(p, " F"); p = num(p, (int)(rl_tfire / 100)); p = put(p, " S"); p = num(p, hud_style() != 0);
    p = put(p, " Q"); p += fmt_hex(p, p_peek8(G80_QUALITY), 2); *p = 0;
}
u32 og_dhash(void) { extern int hud_style(void); return rl_state * 3u + rl_runs * 5u + rl_ret * 7u + p_peek8(G80_QUALITY) * 11u + (u32)(hud_style() != 0) + (rl_tlive ? 13u : 0) + (rl_tfire ? 17u : 0); }
#else
void og_dtext(char *b) { b[0] = 0; }
u32 og_dhash(void) { return 0; }
#endif

/* ---- what the tag, toast and menu show: built from the numbers (agreed 19 Dec) ---- */
static char *put(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
/* 31 Dec (owner): the sentences are translated (tr); a translation can be longer, so the copy stops at e (OG_L buffers),
 * never inside a UTF-8 letter. Tag words (OPEN GATE, CROP, OVERSAMPLED ...) stay as they are, like the camera's tags */
const char *tr(const char *en);
static char *putr(char *p, const char *s, const char *e)
{
    s = tr(s); const char *q = s; while (*q && p + (q - s) < e) q++;
    if (*q) while (q > s && ((u8)*q & 0xc0) == 0x80) q--;
    while (s < q) *p++ = *s++; *p = 0; return p;
}
static char *num(char *p, int v) { p += fmt_int(p, v); *p = 0; return p; }
static char *wxh(char *p, int w, int h, int u) { p = num(p, w); p = put(p, u ? "×" : "x"); return num(p, h); }
/* for asp / area (the menu's values, or the live ones with asp < 0): fills o; returns the set or -1 (o->why) */
static int k4_why(void);
extern int k4_full;
static void set_nums(og_info_t *o, int r, int nat)        /* set r (NS = 16:9, never 1:1); nat: recorded 1:1 (window = file size), used 3 */
{
    const og_set_t *s = &OGS[r]; o->set = r; o->fw = s->fw; o->fh = s->fh; o->fps = s->fps; o->x2 = s->mode == 4;
    o->sw = nat ? s->fw : s->sw; o->sh = nat ? s->fh : s->sh; o->used = nat ? 3 : s->area;
}
int og_info(int asp, int area, og_info_t *o)
{
    if (asp < 0) { asp = armed ? og_asp : k4_full ? 3 : 0; area = og_area; }
    if (asp == 3 && area != 2) {                          /* 24 Dec: 16:9 full width (4592x2584 window, stock 4K encode); Image Area Full Sensor: the sets below */
        int w = k4_why(); o->why = w; o->asp = 3; o->area = area; o->x2 = 0;
        set_nums(o, NS, 0); o->fps = k4_fps(p_peek8(G80_QUALITY));
        if (w != OGW_OK) { o->set = -1; o->sw = o->sh = o->fw = o->fh = 0; o->fps = 0; return -1; }
        return NS;
    }
    int w = OGW_OFF, r = asp ? og_pick(asp, area, &w) : -1; o->why = w; o->asp = asp; o->area = area; o->set = r;
    if (r < 0) { o->sw = o->sh = o->fw = o->fh = 0; o->fps = 0; o->x2 = 0; o->used = 0; return -1; }
    set_nums(o, r, A3(area));
    return r;
}
/* two lines; u = the menu / tag font (× › ·), else plain ASCII for toasts. Returns 1 amber (paused / not possible) */
int og_text(const og_info_t *o, char *l1, char *l2, int u)
{
    const char *dot = u ? "  ·  " : " - ", *gt = u ? " › " : " > ";
    if (o->why == OGW_OFF) { put(l1, "OPEN GATE OFF");
                                 putr(l2, "4K 16:9 = dashed box", l2 + OG_L - 1); return 2; }
    if (o->why == OGW_NA) { put(l1, "IMAGE AREA");
                                 putr(l2, o->asp == 3 ? "Not used: 16:9 full width always reads the whole width"   /* menu preview only */
                                                                       : "Full Sensor 2.3K is 4:3 only. 3:2 records Crop", l2 + OG_L - 1); return 1; }
    char *p = put(l1, "OPEN GATE "); p = put(p, o->asp == 3 ? "16:9" : o->asp == 2 ? "3:2" : "4:3");
    if (o->set < 0) {
        p = put(p, dot); put(p, "PAUSED");
        if (o->why == OGW_4KPHOTO) { p = putr(l2, "4K Photo on", l2 + OG_L - 1); p = put(p, dot); putr(p, "open gate paused", l2 + OG_L - 1); }
        else if (o->why == OGW_ESTAB) putr(l2, "set E-Stabilization (Video) off", l2 + OG_L - 1);
        else if (o->why == OGW_REC) putr(l2, o->asp == 3 && o->area != 2 ? "set Rec Quality 4K 24p or 25p (MP4)" : "set Rec Quality 4K 24p / 25p / 30p (MP4)", l2 + OG_L - 1);
        else if (o->asp == 2) putr(l2, "3:2: set Rec Quality 4K 25p or 30p", l2 + OG_L - 1);   /* only when key 0x94 is not as expected (k94_ok) */
        else { p = putr(l2, "Crop: 24p only", l2 + OG_L - 1); p = put(p, dot); putr(p, "use Full Sensor 2.3K or Auto", l2 + OG_L - 1); }
        return 1;
    }
    p = put(p, dot);
    if (o->asp == 3 && o->used != 2) { p = put(p, "FULL WIDTH"); p = put(p, dot); p = num(p, o->fps); put(p, "p");
        p = wxh(l2, o->sw, o->sh, u); p = put(p, gt); p = wxh(p, o->fw, o->fh, u); p = put(p, dot); put(p, "OVERSAMPLED"); return 0; }
    if (!o->area) { p = put(p, "AUTO"); p = put(p, gt); }
    if (o->used == 2) p = put(p, "FULL SENSOR 2.3K");    /* 1 Jan: the file is the 2.3K read itself */
    else p = put(p, A3(o->used) ? "1:1 " : "CROP ");
    if (o->used != 2) { int c = crop100(o->sw); p = num(p, c / 100); p = put(p, c % 100 < 10 ? ".0" : "."); p = num(p, c % 100); p = put(p, u ? "×" : "x"); }
    p = put(p, dot); p = num(p, o->fps); put(p, "p");
    p = wxh(l2, o->sw, o->sh, u); if (o->x2) { p = put(p, " "); p = wxh(p, 2, 2, u); p = put(p, " READ"); }   /* "4592x3444 2x2 READ > 2296x1722 - NATIVE" */
    p = put(p, gt); p = wxh(p, o->fw, o->fh, u); p = put(p, dot);
    put(p, o->fw == o->sw || o->x2 ? "NATIVE" : "OVERSAMPLED");
    return 0;
}
/* 19 Dec (agreed): the compact tag, one line: "OG 4:3 · 2.3K" / "OG 4:3 · CROP"; "" when there is nothing to record */
int og_tag_mode = 2;                                      /* NOVA.CFG og_tag: 3 Off, else On; kept in step with og_tag_off (ovl.c) */
int og_tag_off;                                           /* 21 Dec (agreed): Open gate tag On / Off (NOVA.CFG og_tags) */
/* 21 Dec (agreed): the GATE row of the tag column, both HUD styles: "4:3  ·  2.3K", "4:3  ·  CROP 1.1×", "4:3  ·  PAUSED" */
void og_ctext(const og_info_t *o, char *b)
{
#ifdef NOVA_G80
    char *p = put(b, o->asp == 3 ? "16:9 " : o->asp == 2 ? "3:2 " : "4:3 ");   /* 22 Dec (owner): no dot, the column stays narrower */
#else
    char *p = put(b, o->asp == 2 ? "3:2" : "4:3"); p = put(p, "  ·  ");
#endif
    if (o->set < 0) { put(p, "PAUSED"); return; }
    if (o->asp == 3 && o->used != 2) { put(p, "FULL"); return; }
    if (o->used == 2) { put(p, "2.3K"); return; }
    int c = o->sw ? (45920 + o->sw / 2) / o->sw : 10; p = put(p, A3(o->used) ? "1:1 " : "CROP "); p = num(p, c / 10); *p++ = '.'; p = num(p, c % 10); put(p, "×");
}
/* 21 Dec (agreed): why a paused open gate is paused, short enough for the 3 s live-view message; "" = not paused */
void og_hint(const og_info_t *o, char *b)
{
    b[0] = 0; if (o->set >= 0 || o->why == OGW_OFF) return;
    if (o->why == OGW_4KPHOTO) putr(b, "Open gate: 4K Photo is on", b + OG_L - 1);
    else if (o->why == OGW_ESTAB) putr(b, "Open gate: set E-Stab. off", b + OG_L - 1);
    else if (o->why == OGW_REC) putr(b, o->asp == 3 && o->area != 2 ? "16:9 full width: set 4K 24/25p" : "Open gate: set 4K 24/25/30p", b + OG_L - 1);
    else if (o->asp == 2) putr(b, "Open gate 3:2: set 4K 25/30p", b + OG_L - 1);
    else putr(b, "Open gate Crop: 24p only", b + OG_L - 1);
}
/* 24 Dec (owner): the menu preview shows what a choice records even when the live settings do not allow it now
 * (the set nearest to them), plus an amber note on what it needs. area_row: the Image Area row has the focus */
int og_info_menu(int asp, int area, og_info_t *o, char *note, int area_row)
{
    note[0] = 0;
    int r = og_info(asp, area, o), w = o->why;
    if (asp == 3 && area != 2) {
        if (r < 0) set_nums(o, NS, 0);
        if (area_row) putr(note, "16:9: Full Sensor 2.3K records 2296x1292, not scaled", note + OG_L - 1);
        else if (w == OGW_REC) putr(note, "Needs Rec Quality 4K 24p or 25p (MP4)", note + OG_L - 1);
    } else if (asp) {
        if (r < 0) { int c = -1, f = -1, q = p_peek8(G80_QUALITY);
            for (u32 i = 0; i < NS; i++) if (OGS[i].asp == asp) {
                int better = OGS[i].q == q;
                if (OGS[i].area == 2) { if (f < 0 || better) f = (int)i; }
                else if ((OGS[i].area == 1 || A3(area)) && (c < 0 || better)) c = (int)i; }
            int a = asp == 2 && !A3(area) ? 1 : area; r = a == 2 ? f : a || c >= 0 ? c : f;
            if (r >= 0) set_nums(o, r, A3(area)); }
        if (asp == 2 && area_row && !A3(area)) putr(note, "3:2 always records Crop", note + OG_L - 1);
        else if (w == OGW_REC || w == OGW_COMBO)
            putr(note, asp == 1 && o->used == 1 ? "Crop: needs Rec Quality 4K 24p (MP4)" : "Needs Rec Quality 4K 24p / 25p / 30p (MP4)", note + OG_L - 1);
    }
    if (area_row && ((asp == 3 && (area == 1 || A3(area))) || (asp == 2 && area == 2))) {   /* 24 Dec (owner): a choice that does nothing looks empty, not like Crop */
        o->set = -1; o->why = OGW_NA; note[0] = 0; return -1; }
    if (!note[0] && w == OGW_4KPHOTO) putr(note, "Paused while 4K Photo is on", note + OG_L - 1);
    if (!note[0] && w == OGW_ESTAB) putr(note, "Needs E-Stabilization (Video) off", note + OG_L - 1);
    return r;
}
/* sensor diagram (menu preview card / S9 help): outer = the 4592x3448 sensor, filled = recorded area (checker = 2x2),
 * dashed = native 4K (4128x2322); amber outline when paused / not possible. Drawn from the numbers: no images. */
void og_diagram(int x, int y, int w, int h, const og_info_t *o)
{
    int sw = w * 3448 / 4592 <= h ? w : h * 4592 / 3448, sh = sw * 3448 / 4592;
    x += (w - sw) / 2; y += (h - sh) / 2;
    u32 amber = RGB(255, 176, 32), line = o->set < 0 && o->why != OGW_OFF ? amber : RGB(150, 150, 150);
    g_fill(x, y, sw, sh, RGB(28, 28, 28));
    if (o->set >= 0) {
        int rw = sw * o->sw / 4592, rh = sh * o->sh / 3448, rx = x + (sw - rw) / 2, ry = y + (sh - rh) / 2;
        u32 a = RGB(64, 160, 100), b = RGB(40, 112, 70);
        if (!o->x2) g_fill(rx, ry, rw, rh, a);
        else for (int j = 0; j < rh; j += 8) for (int i = 0; i < rw; i += 8)
            g_fill(rx + i, ry + j, i + 8 > rw ? rw - i : 8, j + 8 > rh ? rh - j : 8, ((i ^ j) & 8) ? b : a);
    }
    g_fill(x, y, sw, 2, line); g_fill(x, y + sh - 2, sw, 2, line); g_fill(x, y, 2, sh, line); g_fill(x + sw - 2, y, 2, sh, line);
    int kw = sw * 4128 / 4592, kh = sh * 2322 / 3448, kx = x + (sw - kw) / 2, ky = y + (sh - kh) / 2;
    u32 d = RGB(240, 240, 240);
    for (int i = 0; i < kw; i += 10) { int n = i + 6 > kw ? kw - i : 6; g_fill(kx + i, ky, n, 1, d); g_fill(kx + i, ky + kh - 1, n, 1, d); }
    for (int j = 0; j < kh; j += 10) { int n = j + 6 > kh ? kh - j : 6; g_fill(kx, ky + j, 1, n, d); g_fill(kx + kw - 1, ky + j, 1, n, d); }
}
#endif /* NOVA_G80 */
#ifdef NOVA_G80
int og_qcode(void) { return p_peek8(G80_QUALITY); }   /* Rec Quality code (expo.c shutter angle: code -> frame rate, owner 21 Dec) */
#endif
