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
 *    2x2 readout of the whole sensor, window 4592x3444 (2296x1722 delivered) -> 3328x2496, upscaled 1.45x. Needs mode
 *    4's own drive 0x1000000d (the FHD drive tears the bottom), the FHD 24p timing record (mode 4's own records are photo
 *    live-view ones without a movie sub-table), a shorter frame for 25 / 30p, and LVM slot 36: slot 37 crashed every
 *    25p / 30p clip after ~20 s.
 *  - Crop 3:2 30p (og32d, P1080294..): key 0x93 (3504x2336) with the camera's full-width 30p mode 10, window 3792x2528.
 *  - Crop 3:2 25p / 24p (31 Dec, NOT camera-tested): 25p = key 0x93 + mode 10 through LVM 35 (the rows of 16:9 full
 *    width 25p); 24p = the camera's own 3:2 24.00p key 0x94, stage 1 on stock mode 9, stage 2 on the 4:3 Crop 24p
 *    mode-1 chain. Windows: OG32_25_WIN, OG32_24_STAGE, OG32_24_WIN below.
 *  - 1:1 (31 Dec, owner-approved, NOT camera-tested; OG_11): Image Area "1:1" = the sensor window is the file size, so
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
enum { V_REC = 0xfffff000u, V_LV, V_MODE, V_FPS, V_F100, V_DRV, V_CLS, V_ASP, V_W, V_H, V_ENC, V_MK };   /* V_MK + k: marker k */   /* filled from the set at apply */
static const og_w P_K24[] = {                             /* Rec Quality 4K 24p (qid 0x2d) */
    { P2(0x2cf,0x1b6), 0x2079, 0x2096 },                  /* qid 0x2d -> key 0x96 (3328x2496 4:3 24.00p) */
    { P4(0x536,0xdb8), 3, 1 },                            /* key 0x96 class 3 -> 1 (AAC) */
    { P2(0x334,0x61a), 0x284f, 0x282d },                  /* movie aspect 4:3 for qid 0x2d */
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
    { P4(0x13d,0x162), 0x21092010u, 0x21032004u },        /* movie display ratio {16,9} -> {4,3} (LCD while recording) */
};
#define OG_RELATCH 0                                      /* see og_relatch_ui */
#define OG_NATIVE_TEST 0                                  /* 19 Dec test: Full Sensor file at its own size, 2304x1728 */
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
    { P4(0x127,0x970), 0x2074f640u, 0x5074f640u },        /* height 3444 */
    { P4(0x127,0x976), 0x51f0f640u, 0x11f0f241u },        /* width 4592 */
#if OG_NATIVE_TEST == 3                                   /* diagnostic: 0x24d982 -> og_encsize (stock sizes), logs its callers */
    { P2(0x18d,0x864), 0x043b, 0x143b },
    { P4(0x24d,0x982), 0x4614b5f0u, V_ENC },              /* push {r4-r7,lr}; mov r4,r2 -> b.w og_encsize */
#elif OG_NATIVE_TEST >= 4                                 /* enc3: nat4 with the encoder size from og_encsize (per key / caller) */
    { P2(0x18d,0x864), 0x043b, 0x2b3b },
    { P4(0x18d,0x8b8), 0x2080f240u, 0x1000f640u },
    { P4(0x18d,0x8be), 0x10e0f240u, 0x60c0f240u },
    { P4(0x24d,0x982), 0x4614b5f0u, V_ENC },
    { P4(0xd4f,0x3c0), 0x6f50f5b5u, 0x6f10f5b5u }, { P4(0xd4f,0x3d0), 0x6f1cf5b4u, 0x6fd8f5b4u },
    { P4(0xd4f,0x438), 0x6f50f5b2u, 0x6f10f5b2u }, { P4(0xd4f,0x44c), 0x6f1cf5b1u, 0x6fd8f5b1u },
    { P4(0xd4f,0x49a), 0x6f50f5b5u, 0x6f10f5b5u }, { P4(0xd4f,0x4aa), 0x6f1cf5b4u, 0x6fd8f5b4u },
    { P4(0xd5a,0xe14), 0x6f50f5b2u, 0x6f10f5b2u }, { P4(0xd5a,0xe7c), 0x6f1cf5b0u, 0x6fd8f5b0u },
#if OG_NATIVE_TEST == 5                                   /* mk1: record-start markers (postboot2 call sites -> og_mk stubs) */
    { P4(0xd2f,0x066), 0xfe9ff7ffu, V_MK + 0 },  { P4(0xd2f,0x11a), 0xfcb9f006u, V_MK + 1 },  { P4(0xd2f,0x32a), 0xfa47f009u, V_MK + 2 },
    { P4(0xd2f,0x3ae), 0xfe22f002u, V_MK + 3 },  { P4(0xd2f,0x486), 0xfae2f003u, V_MK + 4 },  { P4(0xd2f,0x48e), 0xebfaf0aau, V_MK + 5 },
    { P4(0xecb,0x396), 0xffb2f683u, V_MK + 6 },  { P4(0xecb,0xff0), 0xf985f683u, V_MK + 7 },  { P4(0xecf,0x172), 0xf8c4f680u, V_MK + 8 },
    { P4(0xecf,0x9de), 0xfc8ef67fu, V_MK + 9 },  { P4(0xd5a,0x26c), 0xfdb2f000u, V_MK + 10 }, { P4(0xd31,0x012), 0xfd40f012u, V_MK + 11 },
    { P4(0xd31,0x998), 0xfae9f7fdu, V_MK + 12 }, { P4(0xd38,0x504), 0xfd33f7f6u, V_MK + 13 },
#endif
#elif OG_NATIVE_TEST == 2                                   /* diagnostic: encoder size only, resizer stays 3328x2496 */
    { P2(0x18d,0x864), 0x043b, 0x143b },
    { P4(0x24d,0x9a4), 0x5000f640u, 0x1000f640u },
    { P4(0x24d,0x9aa), 0x10c0f640u, 0x60c0f240u },
#elif OG_NATIVE_TEST                                      /* YUV size index 3 -> the 640x480 case, made 2304x1728 (aspect pair 4:3) */
    { P2(0x18d,0x864), 0x043b, 0x2b3b },
    { P4(0x18d,0x8b8), 0x2080f240u, 0x1000f640u },        /* movw r0, #2304 */
    { P4(0x18d,0x8be), 0x10e0f240u, 0x60c0f240u },        /* movw r0, #1728 */
    { P4(0x24d,0x9a4), 0x5000f640u, 0x1000f640u },        /* encoder frame size 0x24d982, 3328x2496 branch: w 2304 */
    { P4(0x24d,0x9aa), 0x10c0f640u, 0x60c0f240u },        /*                                              h 1728 */
    { P4(0xd4f,0x3c0), 0x6f50f5b5u, 0x6f10f5b5u },        /* postboot2 encoder size whitelist 0xd4f370 (else 640x480): */
    { P4(0xd4f,0x3d0), 0x6f1cf5b4u, 0x6fd8f5b4u },        /*   its 3328 / 2496 compares become 2304 / 1728 */
    { P4(0xd4f,0x438), 0x6f50f5b2u, 0x6f10f5b2u },
    { P4(0xd4f,0x44c), 0x6f1cf5b1u, 0x6fd8f5b1u },
    { P4(0xd4f,0x49a), 0x6f50f5b5u, 0x6f10f5b5u },
    { P4(0xd4f,0x4aa), 0x6f1cf5b4u, 0x6fd8f5b4u },
    { P4(0xd5a,0xe14), 0x6f50f5b2u, 0x6f10f5b2u },        /* second whitelist 0xd5adf0 (size code) */
    { P4(0xd5a,0xe7c), 0x6f1cf5b0u, 0x6fd8f5b0u },
#else
    { P2(0x18d,0x864), 0x043b, 0x143b },
#endif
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
               && MOVI(0x2074f640u, 3096) == 0x4018f640u && MOVI(0x30f8f640u, 2528) == 0x10e0f640u, "movw");   /* the words of the camera-tested builds */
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
#if OG_NATIVE_TEST == 1 || OG_NATIVE_TEST == 2
#define OGFW 2304
#define OGFH 1728
#else
#define OGFW 3328
#define OGFH 2496
#endif
static const og_set_t OGS[] = {
    { { I_K24, I_43, I_LVM, I_R24, I_CROP }, 0x2d, 24, 1, 1, 1, 5, 2398, 4128, 3096, 3328, 2496 },
    { { I_K24, I_43, I_LVM, I_R24, I_FULL }, 0x2d, 24, 1, 2, 4, 5, 2398, 4592, 3444, OGFW, OGFH },
    { { I_K30, I_43, I_LVM, I_R25, I_FULL }, 0x29, 25, 1, 2, 4, 4, 2500, 4592, 3444, OGFW, OGFH },
    { { I_K30, I_43, I_LVM, I_R30, I_FULL }, 0x28, 30, 1, 2, 4, 3, 2996, 4592, 3444, OGFW, OGFH },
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
    { { 0 }, 0xff, 24, 3, 1, 0, 0, 0, 4592, 2584, 3840, 2160 },   /* OGS[NS]: 16:9, the numbers only (og_info; k4_poll writes) */
};
#define NS (NA(OGS) - 1)
static int armed, applied, cur = -1, why;                 /* cur: the set in place; why: og_pick's reason (OGW_*) */
static int og11_in;                                       /* the set in place has its file size as window (Image Area 1:1) */
int og_area;                                              /* Image Area: 0 Auto, 1 Crop, 2 Full Sensor, 3 1:1 (NOVA.CFG) */
static int og_asp;                                        /* Open Gate: 1 4:3, 2 3:2 */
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
#if OG_NATIVE_TEST >= 3
/* 0x24d982(key, *w, *h) = the encoder frame size for a Rec Quality key, from the key record's size enum (+0x24, via
 * 0x24d7f8). Called (19 Dec, enc1) from postboot2 only, at record start: 0xd2f082 (encoder setup) and 0xd43aee
 * (recording setup, stores w / h at +0x2c / +0x2e). enc2 bisect: 2304x1728 to the encoder setup at 24p (key 0x96),
 * to the recording setup at 30p (key 0x95); the other caller gets the stock size. */
volatile u32 og_enc_lr[4], og_enc_n, og_enc_key;
static void og_encsize(u32 key, u32 *w, u32 *h)
{
    u32 lr = (u32)__builtin_return_address(0) & ~1u, i;
    for (i = 0; i < 4 && og_enc_lr[i] && og_enc_lr[i] != lr; i++) { }
    if (i < 4 && !og_enc_lr[i]) og_enc_lr[i] = lr;
    og_enc_n++; og_enc_key = key;
    u32 e = ((u32 (*)(u32))(GA(0x24d,0x7f8) | 1u))(key);
    static const u16 sz[][3] = { { 0xb, 640, 480 }, { 6, 3328, 2496 }, { 9, 1920, 1080 }, { 8, 3840, 2160 }, { 7, 3504, 2336 },
                                 { 5, 2880, 2880 }, { 4, 4096, 2160 } };
    u32 ww = 1280, hh = 720;
    for (i = 0; i < NA(sz); i++) if (sz[i][0] == e) { ww = sz[i][1]; hh = sz[i][2]; break; }
#if OG_NATIVE_TEST >= 4                                   /* enc3: 24p encoder setup 1920x1080 (stock size, wrong mode); 30p all 2304x1728 */
    if (key == 0x96 && lr == GA(0xd2f,0x086)) { ww = 1920; hh = 1080; }
    if (key == 0x95 && !(cur >= 0 && OGS[cur].fps == 25)) { ww = 2304; hh = 1728; }   /* mk1: 25p = stock reference */
#else
    if ((key == 0x96 && lr == GA(0xd2f,0x086)) || (key == 0x95 && lr == GA(0xd43,0xaf2))) { ww = 2304; hh = 1728; }
#endif
    *w = ww; *h = hh;
}
#endif
#if OG_NATIVE_TEST == 5
/* mk1: each marked call site becomes bl og_mkK: log K (mask + first-hit order), then go on to the original target with
 * the caller's registers and lr. Targets are the original bl / blx targets (0xd2f48e's is ARM code). */
static const u32 mk_t[14] = { GA(0xd2e,0xda9), GA(0xd35,0xa91), GA(0xd38,0x7bd), GA(0xd31,0xff7), GA(0xd32,0xa4f), GA(0xdd9,0xc84),
                              GA(0xd4f,0x2ff), GA(0xd4f,0x2ff), GA(0xd4f,0x2ff), GA(0xd4f,0x2ff), GA(0xd5a,0xdd5), GA(0xd43,0xa97),
                              GA(0xd2e,0xf6f), GA(0xd2e,0xf6f) };
volatile u32 og_mk_mask, og_mk_n; volatile u8 og_mk_ord[10];
u32 og_mark(u32 k)
{
    if (!(og_mk_mask & (1u << k)) && og_mk_n < sizeof og_mk_ord) og_mk_ord[og_mk_n++] = (u8)k;
    og_mk_mask |= 1u << k; return mk_t[k];
}
#ifdef CUBE_HOST
#define MK(k) static void og_mk##k(void) { }                       /* PC simulator: never installed */
#else
#define MK(k) __attribute__((naked)) static void og_mk##k(void) { __asm__ volatile("push {r0-r4, lr}\n movs r0, #" #k "\n bl og_mark\n mov r12, r0\n pop {r0-r4, lr}\n bx r12\n"); }
#endif
MK(0) MK(1) MK(2) MK(3) MK(4) MK(5) MK(6) MK(7) MK(8) MK(9) MK(10) MK(11) MK(12) MK(13)
static void (*const og_mk[14])(void) = { og_mk0, og_mk1, og_mk2, og_mk3, og_mk4, og_mk5, og_mk6, og_mk7, og_mk8, og_mk9,
                                          og_mk10, og_mk11, og_mk12, og_mk13 };
#endif
static u32 val(const og_set_t *s, const og_w *w)
{
    switch (w->v) {
    case V_REC: return (u32)recs[s->mode == 1 ? 0 : 6 - s->cls];   /* Crop 24p chain / Full Sensor by rate class (5 = 24p .. 3 = 30p) */
    case V_LV: return bl_word(w->a & 0xffffff, (u32)og_lv_fmt);
    case V_MODE: return s->mode;         case V_FPS: return s->fps;   case V_F100: return s->f100;
    case V_DRV: return s->mode == 4 ? 0x1000000du : 0x40000024u;   /* mode 4's own drive (the FHD drive tears the bottom) / the movie drive */
    case V_CLS: return s->cls;   case V_ASP: return 0x2800u | s->q;
    case V_W: case V_H: { u32 i = (&s->sw)[(w->v - V_W) + 2 * (u32)og11_in];   /* sw, sh, fw, fh: 1:1 takes the file size */
        return MOVI(w->o, i); }
#if OG_NATIVE_TEST >= 3
    case V_ENC: return bl_word(w->a & 0xffffff, (u32)og_encsize) & ~(0x4000u << 16);   /* b.w */
#endif
#if OG_NATIVE_TEST == 5
    case V_MK + 0: case V_MK + 1: case V_MK + 2: case V_MK + 3: case V_MK + 4: case V_MK + 5: case V_MK + 6:
    case V_MK + 7: case V_MK + 8: case V_MK + 9: case V_MK + 10: case V_MK + 11: case V_MK + 12: case V_MK + 13:
        return bl_word(w->a & 0xffffff, (u32)og_mk[w->v - V_MK]);
#endif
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
#if NATIVE_PROBE
/* 31 Dec (owner: pursue Native): PROBE, NOT camera-tested. Full Sensor recorded at its read size, 2304x1728 (144x108
 * macroblocks), instead of the upscaled 3328x2496. Desk findings (docs/G80-STATUS.md, "Native, 31 Dec"):
 *  - the encoder engine call 0xdd9c84 only queues a message; the work runs later, so a refused start shows as a hang;
 *  - the rate controller's start 0xdbae7c (ARM, postboot2) asks 0xdb96b4 for the picture byte budget: a fixed size list
 *    (w x h x 3/4), 0 for any other size -> error 0xab010002. 1920x1080 is in the list (enc3: the dot came), 2304x1728
 *    is not (nat2 - nat4: no dot);
 *  - the encoder entry of the movie mode (0x1d89cfc + 0x68 x entry, copied to the slot at record start) holds the two
 *    stripe records {MB rows, first MB}: {78, 0} {78, 16224} for 3328x2496. 2304x1728 needs {54, 0} {54, 7776};
 *  - every other per-mode record is the same for 3840x2160, 3504x2336, 3328x2496 and 2880x2880 at one frame rate.
 * NOVA.CFG nat, bits: 1 resizer 2304x1728 (YUV size index 3 -> the 640x480 case with new numbers, as nat1),
 * 2 encoder / recording set-up size (0x24d982, the 3328x2496 branch), 4 the rate controller's 3328x2496 list entry
 * answers for 2304x1728, 8 stripe records of entries 13 / 14 / 21 / 26 (4:3 30p / 25p / 24.00p / 23.976p),
 * 16 the list entry's byte budget scaled to 2304x1728, 32 the three 3328x2496 compares outside the encoder (thumbnail
 * aspect 0xecd6a0, size codes 0xd5add4 / 0xecea1c), 64 log of the encoder filter's error reports 0xeb2674 (first 3:
 * error, source line) in the GATE tag. Bits 4 / 8 / 16 need bit 2. First test: nat 15. nat 1 alone = nat1 (records, file
 * 3328x2496 with the 2304x1728 picture top left). In only while a Full Sensor set is in; never changed while recording;
 * every word is compared with its expected value first and goes back when the set goes out.
 * 31 Dec later (owner: the file must hold exactly the read pixels): the 2x2 read of 4592x3444 delivers 2296x1722, so
 * 2304x1728 is a 0.35 % enlargement. Bits, NOT camera-tested:
 * 256 the resizer writes 2296x1722 (needs bit 1). With the encoder at 2304x1728 the picture sits top left in the coded
 *     frame (as nat 1 alone did in 3328x2496) with 8 columns / 6 rows of margin, which the file does not crop yet;
 * 512 the encoder / recording size is 2296x1722 too (needs bit 2): the coded frame stays 144x108 macroblocks and the
 *     encoder has to crop in the SPS, as it does for 1920x1080 (the camera hands it 1080, not 1088: 0x24d9be). No
 *     camera mode has a width that is not a multiple of 16, so this may hang at record start;
 * 128 the rate controller's 3328x2496 list entry answers for every size that reaches it (the two branches after its
 *     compares; 2296 is not an ARM immediate). Use in place of bit 4 with bit 512. */
int nat_arm; static u32 nat_in, nat_ref;                  /* NOVA.CFG nat; bits in place; 1 = refused (a word not as expected) */
static volatile u32 nat_en, nat_e[3][2];                  /* bit 64: reports seen, the first three {error, line} */
#define V_NATH 0xffffe000u                                /* the ARM branch to nat_hook */
static const og_w P_NAT[] = {
    { P2(0x18d,0x864), 0x143b, 0x2b3b },                  /* 1: YUV size index 3 -> the 640x480 case */
    { P4(0x18d,0x8b8), 0x2080f240u, 0x1000f640u },        /*    movw r0, #2304 */
    { P4(0x18d,0x8be), 0x10e0f240u, 0x60c0f240u },        /*    movw r0, #1728 */
    { P4(0x24d,0x9a4), 0x5000f640u, 0x1000f640u },        /* 2: 0x24d982, 3328x2496 branch: w 2304 */
    { P4(0x24d,0x9aa), 0x10c0f640u, 0x60c0f240u },        /*                                h 1728 */
    { P4(0xdb9,0x74c), 0xe3530c0du, 0xe3530c09u },        /* 4: 0xdb96b4 cmp r3, #0xd00 -> #0x900 */
    { P4(0xdb9,0x758), 0xe3520d27u, 0xe3520d1bu },        /*             cmp r2, #0x9c0 -> #0x6c0 */
    { P4(0xdb9,0x76c), 0xe3080800u, 0xe30c0800u },        /* 16: budget 0x2f8800 -> 0x16c800 (w x h x 3/8) */
    { P4(0xdb9,0x770), 0xe340002fu, 0xe3400016u },
    { P4(0xdb9,0x774), 0xe3013000u, 0xe3093000u },        /*     budget 0x5f1000 -> 0x2d9000 (w x h x 3/4) */
    { P4(0xdb9,0x778), 0xe340305fu, 0xe340302du },
    { P4(0xecd,0x6d0), 0x6f50f5b1u, 0x6f10f5b1u },        /* 32: 0xecd6a0 aspect pair: cmp.w r1, #0xd00 -> #0x900 */
    { P4(0xecd,0x6f6), 0x6f1cf5b0u, 0x6fd8f5b0u },        /*                           cmp.w r0, #0x9c0 -> #0x6c0 */
    { P4(0xd5a,0xe14), 0x6f50f5b2u, 0x6f10f5b2u },        /*     0xd5add4 size code */
    { P4(0xd5a,0xe7c), 0x6f1cf5b0u, 0x6fd8f5b0u },
    { P4(0xece,0xa36), 0x6f50f5b0u, 0x6f10f5b0u },        /*     0xecea1c size code */
    { P4(0xece,0xa80), 0x6f1cf5b0u, 0x6fd8f5b0u },
    { P4(0xeb2,0x674), 0xe92d4070u, V_NATH },             /* 64: 0xeb2674 push {r4, r5, r6, lr} -> b nat_hook */
    { P4(0xdb9,0x750), 0x1a00000bu, 0xe1a00000u },        /* 128: 0xdb96b4 bne (width) -> nop */
    { P4(0xdb9,0x75c), 0x1a000027u, 0xe1a00000u },        /*      bne (height) -> nop */
};
#define NAT_B 8                                           /* bits with words in P_NAT; 256 / 512 change the values of bits 1 / 2 */
static const u8 NAT_N[NAT_B] = { 3, 2, 2, 0, 4, 6, 1, 2 };       /* words of P_NAT per bit; bit 8 is data (nat_ent) */
static const u8 NAT_E[4] = { 13, 14, 21, 26 };
static const u16 NAT_S[2][3] = { { 78, 78, 16224 }, { 54, 54, 7776 } };   /* entry +0x48, +0x50, +0x54 */
static int nat_ent(int on, int write)                     /* check (the other state in place) or write the stripe records */
{
    for (u32 i = 0; i < NA(NAT_E); i++) { u32 e = GA(0x1d89,0xcfc) + 0x68u * NAT_E[i];
        static const u8 o[3] = { 0x48, 0x50, 0x54 };
        if (p_peek32(e + 0x44) != 2 || p_peek32(e + 0x4c) != 0) return 0;   /* two stripes, the first from MB 0 */
        for (u32 k = 0; k < 3; k++) { if (write) p_poke32(e + o[k], NAT_S[on][k]); else if (p_peek32(e + o[k]) != NAT_S[!on][k]) return 0; } }
    return 1;
}
u32 nat_err(u32 err, u32 line)                            /* from nat_hook; returns where 0xeb2674 goes on */
{
    u32 n = nat_en; if (n < 3) { nat_e[n][0] = err; nat_e[n][1] = line; } nat_en = n + 1;
    return GA(0xeb2,0x678);
}
#ifdef CUBE_HOST
static void nat_hook(void) { }                            /* PC simulator: never installed */
#else
__attribute__((naked, target("arm"))) static void nat_hook(void)
{
    __asm__ volatile("push {r0-r4, lr}\n mov r0, r1\n mov r1, r2\n bl nat_err\n mov r12, r0\n pop {r0-r4, lr}\n"
                     " push {r4, r5, r6, lr}\n bx r12\n");
}
#endif
static u32 nat_sz;                                        /* bits 256 / 512 of the values in place */
static void nat_wr(const og_w *w, int on)
{
    u32 v = w->v; int k = (int)(w - P_NAT);
    if ((k == 1 && nat_sz & 0x100) || (k == 3 && nat_sz & 0x200)) v = 0x00f8f640u;        /* movw r0, #2296 */
    if ((k == 2 && nat_sz & 0x100) || (k == 4 && nat_sz & 0x200)) v = 0x60baf240u;        /* movw r0, #1722 */
    if (v == V_NATH) v = 0xea000000u | ((((u32)nat_hook & ~3u) - ((w->a & 0xffffff) + 8)) >> 2 & 0xffffffu);
    if (on) wr(w, v); else if (rd(w) == v) wr(w, w->o);
}
static void nat_put(int on)                               /* the bits of nat_arm in (a Full Sensor set is in) or out */
{
    u32 m = on && applied && cur >= 0 && OGS[cur].mode == 4 ? (u32)nat_arm & 0x3ff : 0, b;
    const og_w *w;
    if (!(m & 2)) m &= ~0x29cu;
    if (!(m & 1)) m &= ~0x100u;
    if (m == nat_in) return;
    for (b = 0, w = P_NAT; b < NAT_B; w += NAT_N[b], b++) if (nat_in >> b & 1) {
        if (b == 3) { if (nat_ent(0, 0)) nat_ent(0, 1); } else for (u32 i = 0; i < NAT_N[b]; i++) nat_wr(w + i, 0); }
    nat_in = 0; nat_ref = 0; nat_sz = m & 0x300;
    if (!m) return;
    for (b = 0, w = P_NAT; b < NAT_B; w += NAT_N[b], b++) if (m >> b & 1) {
        if (b == 3) { if (!nat_ent(1, 0)) nat_ref = 1; } else for (u32 i = 0; i < NAT_N[b]; i++) if (rd(w + i) != w[i].o) nat_ref = 1; }
    if (nat_ref) return;
    for (b = 0, w = P_NAT; b < NAT_B; w += NAT_N[b], b++) if (m >> b & 1) {
        if (b == 3) nat_ent(1, 1); else for (u32 i = 0; i < NAT_N[b]; i++) nat_wr(w + i, 1); }
    nat_in = m; nat_en = 0;
}
#endif
#ifndef NAT_PB
#define NAT_PB 0
#endif
#if NAT_PB
/* 31 Dec later (owner's camera tests): the camera's own playback freezes on a marked 2304x1728 clip in single view (as
 * soon as the still would show) and leaves the clip out of the thumbnail grid; level and PANA size are not the cause
 * (natpb 2 - 4). Desk study (docs/G80-STATUS.md, "Native playback 2"): the decode set-up below
 * StcCodecControllerDecMov::open is general (size from the clip, stripes from the PANA table, 4K class = more pixels
 * than 1920x1080); the only size lists outside the encoder are the three of nat bit 32. PROBE, NOT camera-tested:
 * NOVA.CFG natplay, bits, in only while the camera is not in recording live view (p_playback):
 *  1 size code 0xd5add4 (content record: 3328x2496 = code 0xc "4K class", any unknown size = 5): 2304x1728 answers as
 *    3328x2496,  2 the aspect pair 0xecd6a0 the same,  4 the size code 0xecea1c the same,
 *  8 log: the decode filter's error reports 0xe7b13c (error, source line) and the decode mode's failed open 0xdfd9dc
 *    (command, error) are counted, the first four kept,
 * 16 the log goes to A:\NATPLAY.LOG (text, one line per write; the whole text is rewritten at the start of playback,
 *    every second for 12 s and at each new report): after a freeze and a battery pull the PC shows every write that
 *    finished, the last line = the last moment NOVA's task could still write a file.
 * 32 task snapshot to A:\NT*.LOG, see np_tasks below.  64 decode filter method counts to A:\NC*.LOG, see np_vhook.
 * Every word is compared with its stock value first (a word nat bit 32 already holds is left alone); all go back when
 * the camera returns to recording live view. While bits 1 / 2 / 4 are in, a real 3328x2496 clip is the unknown size. */
int natplay; static u32 np_in, np_own; static u8 np_ref;
static volatile u32 np_en, np_e[4][2];
#define V_NPH1 0xffffe001u
#define V_NPH2 0xffffe002u
static const og_w P_NP[] = {
    { P4(0xd5a,0xe14), 0x6f50f5b2u, 0x6f10f5b2u },        /* 1: 0xd5add4 cmp.w r2, #0xd00 -> #0x900 */
    { P4(0xd5a,0xe7c), 0x6f1cf5b0u, 0x6fd8f5b0u },        /*             cmp.w r0, #0x9c0 -> #0x6c0 */
    { P4(0xecd,0x6d0), 0x6f50f5b1u, 0x6f10f5b1u },        /* 2: 0xecd6a0 */
    { P4(0xecd,0x6f6), 0x6f1cf5b0u, 0x6fd8f5b0u },
    { P4(0xece,0xa36), 0x6f50f5b0u, 0x6f10f5b0u },        /* 4: 0xecea1c */
    { P4(0xece,0xa80), 0x6f1cf5b0u, 0x6fd8f5b0u },
    { P4(0xe7b,0x13c), 0xe92d4070u, V_NPH1 },             /* 8: push {r4, r5, r6, lr} -> b np_hook1 */
    { P4(0xdfd,0x9dc), 0xe92d4070u, V_NPH2 },             /*    the same -> b np_hook2 */
};
u32 np_err(u32 a, u32 b, u32 which)                       /* from the hooks; returns where the hooked function goes on */
{
    u32 n = np_en; if (n < 4) { np_e[n][0] = a; np_e[n][1] = b | which << 31; } np_en = n + 1;
    return which ? GA(0xdfd,0x9e0) : GA(0xe7b,0x140);
}
#ifdef CUBE_HOST
static void np_hook1(void) { } static void np_hook2(void) { }
#else
__attribute__((naked, target("arm"))) static void np_hook1(void)
{
    __asm__ volatile("push {r0-r4, lr}\n mov r0, r1\n mov r1, r2\n mov r2, #0\n bl np_err\n mov r12, r0\n pop {r0-r4, lr}\n"
                     " push {r4, r5, r6, lr}\n bx r12\n");
}
__attribute__((naked, target("arm"))) static void np_hook2(void)
{
    __asm__ volatile("push {r0-r4, lr}\n mov r0, r1\n mov r1, r2\n mov r2, #1\n bl np_err\n mov r12, r0\n pop {r0-r4, lr}\n"
                     " push {r4, r5, r6, lr}\n bx r12\n");
}
#endif
static u32 np_val(const og_w *w)
{
    u32 v = w->v;
    if (v == V_NPH1 || v == V_NPH2) v = 0xea000000u | ((((u32)(v == V_NPH1 ? np_hook1 : np_hook2) & ~3u) - ((w->a & 0xffffff) + 8)) >> 2 & 0xffffffu);
    return v;
}
static char *np_hex(char *p, u32 v, int n) { while (n-- > 0) { *p++ = "0123456789abcdef"[v >> (4 * n) & 15]; } return p; }
/* natplay bit 32: which firmware task is stuck. The tasks are ThreadX threads under a uITRON layer, one 0x144-byte
 * block each from 0x1d204b4 (magic 'THRD'; fw.c task_alive uses the same table): +4 run count, +8 saved stack pointer,
 * +0x30 ThreadX state, +0xd8 entry, +0xec uITRON state (2 ready, 4 waiting, 0x10 dormant), +0x100 wait factor (uITRON
 * TTW: 1 sleep, 2 delay, 4 semaphore, 8 event flag, 0x10 / 0x20 data queue, 0x40 mailbox, 0x80 mutex), +0x104 the id of
 * the object waited on, +0x108 its block (read in the 21 Dec RAM dump). In recording live view the run counts are
 * noted once a second; 5 s and 11 s after playback starts every task that ran since, and is not dormant, is written:
 *   <id> <ThreadX state> <uITRON state> <wait factor> <object id> <object> <run count> <entry> : <up to 8 words of
 *   its saved stack that point into the firmware's code, top first = its call chain>
 * to A:\NT<entry><snapshot><part>.LOG (entry A = the first time in playback since power-on, B the second, ...;
 * snapshot 1 / 2; parts 0.. of up to 6 KB). A task stuck in a wait shows the same run count in both snapshots. */
#define NP_TCB GA(0x1d20,0x4b4)
#ifndef NP_TASKS
#define NP_TASKS 0                                        /* 1: natplay bit 32 (task snapshot); answered in nt_round1, left out for room */
#endif
#if NP_TASKS
#define NP_TN 224
static u16 np_rc[NP_TN];
static void np_tasks(int ent, int snap)
{
    extern char nova_scratch[];
    static char fn[] = "a:\\NTA10.LOG";
    char *p = nova_scratch; int part = 0;
    for (u32 i = 0; i <= NP_TN; i++) {
        u32 t = NP_TCB + i * 0x144u;
        int last = i == NP_TN || p_peek32(t) != 0x54485244u;
        if (!last) {
            u32 rc = p_peek32(t + 4), sp = p_peek32(t + 8), k, c;
            if ((u16)rc == np_rc[i] || p_peek32(t + 0xec) == 0x10) continue;
            p = np_hex(p, i + 1, 2); *p++ = ' '; p = np_hex(p, p_peek32(t + 0x30), 1); *p++ = ' ';
            p = np_hex(p, p_peek32(t + 0xec), 2); *p++ = ' '; p = np_hex(p, p_peek32(t + 0x100), 4); *p++ = ' ';
            p = np_hex(p, p_peek32(t + 0x104), 4); *p++ = ' '; p = np_hex(p, p_peek32(t + 0x108), 8); *p++ = ' ';
            p = np_hex(p, rc, 8); *p++ = ' '; p = np_hex(p, p_peek32(t + 0xd8), 8); *p++ = ' '; *p++ = ':';
            u32 e = p_peek32(t + 0x10) + 1, nw = sp >= 0x02000000u && e < 0x04000000u && !(sp & 3) && sp < e ? (e - sp) / 4 : 0;
            if (nw > 0xc0) nw = 0xc0;
                for (k = 0, c = 0; k < nw && c < 8; k++) { u32 v = p_peek32(sp + 4 * k);
                    if (v >= 0x20000u && v < 0x1030000u) { *p++ = ' '; p = np_hex(p, v, 7); c++; } }
            *p++ = '\n';
        }
        if (last || p - nova_scratch > 6144 - 160 /* NOVA_SCRATCH (feat.h) */) {
            fn[5] = (char)('A' + (ent > 25 ? 25 : ent)); fn[6] = (char)('0' + snap); fn[7] = (char)('0' + (part > 9 ? 9 : part));
            p_file_write(fn, nova_scratch, (u32)(p - nova_scratch)); part++; p = nova_scratch;
        }
        if (last) break;
    }
}
#endif
/* natplay bit 64, probe 12 (the decode filter's method counts, event list, callback and post hooks of probes 5 - 11
 * are answered and gone). Round of build 5a3bd78b: for a clip that plays the interrupt sources 3 / 5 (codec core 0),
 * 12 / 14 (core 1) count with the pictures; for the 2304x1728 clip only 6 / 8 and 15 / 17 come, once each. Sources
 * 3 / 5 and 6 / 8 belong to one class, the codec unit (vtable 0x1030658, 23 methods, one object per core,
 * [this + 0x30] = core): methods 3 - 12 drive the picture stage (library 0x1a83bc - 0x1a9566; method 6 = set-up
 * 0x1a90d2, method 10 = start 0x1a9410), methods 13 - 21 the stream stage (0x1a9c04 - 0x1aa124; method 14 = set-up,
 * 16 = start). So the stream stage ran once and the picture stage never reported. While the camera is in playback the
 * slots 3 .. 22 of that vtable point to stubs here (slots 0 - 2 take stack arguments and stay): each call is counted
 * on entry, the method is called, and its return value is kept. Kept per slot: count, first caller, last return value,
 * first return value that is not 0. Kept per core for the methods 14 / 15: the first call's
 * argument record (12 words; build 41e148dc kept 6 / 8 / 10 / 14 / 15 / 16, 22 words). Kept: the order of the first 64 returns (slot, core in bits 5 - 6, bit 7 = returned not 0). A count
 * above the returns = a call that never came back. The slots get their values back in recording live view.
 * A:\NC<entry><snapshot>.LOG: a line per slot; A:\NE<entry><snapshot>.LOG: "Q" register and record lines (below),
 * "S" the order, "T<core>" the stream results (below). */
#define NP_VT GA(0x1030,0x658)
#define NP_VN 23
#define NP_V0 3                                           /* first slot with a stub */
#define NP_AW 12
u32 np_vc[NP_VN], np_vo[NP_VN]; static u8 np_vin;
static u32 np_rv[NP_VN], np_re[NP_VN], np_lr[NP_VN];
static u32 np_pr[12], np_pn, np_hx, np_ur[16][3], np_ug[3], np_un;
extern int natplay;
void np_unit(u32 slot, const u32 *a, u32 self, u32 lr)
{
    (void)a; (void)self;
    if (!np_vc[slot]++) np_lr[slot] = lr;
}
void np_ret(u32 slot, u32 r, u32 self)
{
    (void)self;
    np_rv[slot] = r; if (r && !np_re[slot]) np_re[slot] = r;
}
/* Probe 14 (the interrupt source counts of probe 11 are answered and gone). The height the decoder core keeps
 * (core + 0x28, given on to unit method 15) is read by unit method 19 (0xef7ee4) from the stream stage's register
 * + 0x108 (core 0: 0x7c068000, core 1: 0x7c078000; high byte = macroblock columns - 1, low byte = rows - 1) into its
 * result record (+ 0x4c width, + 0x50 height); 0xe480cc takes both from core 0's record. For the 2304x1728 clip the
 * register's low byte is 0x60 (97 rows, 1552) where the file's sequence header says 108 rows. Kept per core, line
 * "Q<core>" in the NE file: register + 0x108 and + 0x1ba when method 14 returns (before the stream stage starts);
 * when method 19 returns: + 0x108 / + 0x1ba, + 0x06 / + 0x08, + 0x16 / + 0x13c, + 0x13e, the record's words 0, 1,
 * 0x12 (scan), 0x13 (width), 0x14 (height, as the register gave it), 0x15, and the record's address.
 * (History; the Q line, the height fix and bit 1024 described here are REMOVED in probe 16, see np_pl below.)
 * FIX CANDIDATE: natplay bit 512 (needs 64): a record with width 0x900 and height 0x610 gets height 0x6c0 when
 * method 19 returns. No other record is touched. Round of build 3c5d32db (first playback after power-on): freeze
 * in place of the toast. natplay bit 1024 (diagnostic): bit 512 acts only from the 4th playback entry of a power-on,
 * so one round holds the clip without and with it.
 * Probe 15: unit method 20 (0xef7a24) reads the stream stage's result after a start: record + 0 sequence changed,
 * + 4 class of the status code (table 0x1030610, codes 0x21 .. 0x2e), + 8 "status 0x22 with low nibble 0", + 0xc
 * picture kind, + 0x10 .. Kept per core for the first three calls: the record's words 0 - 14 and the registers
 * + 0x06 / + 0x08 (status code = + 0x08 bits 8 - 13), lines "T<core>". The argument records "A" are gone and the "F"
 * line is short (fix count, then scan, width, height, format + 0x50 of the first format) for room.
 * Build 0cdfacd2 (read registers + 0x06 / + 0x08 after method 20 returned) crashed the camera on entering playback
 * with any clip, before the first log. Since then NO codec register is read from here: the "Q" line is the method 19
 * record's words 0 - 5 and 0x12 - 0x17 (0x12 scan, 0x13 width, 0x14 height before the fix), the "T" lines the method
 * 20 record's words 0 - 15. The register reads of build 3c5d32db (after methods 14 and 19) are gone too; they may
 * have been the cause of that round's freeze, NOT decided. */
/* Round of build 41e148dc: for the 2304x1728 clip the decode filter builds the decoder core of class 0x10306c8 (two
 * fields a picture: its picture set-up halves the height) where a clip that plays gets class 0x1030708 (frames), and
 * the stream set-up (unit method 15) is given 2304 x 1552, scan 1, where the 3840x2160 clip has 3840 x 2160, scan 2.
 * Both come from the media format the upstream filter hands to the decode filter's input pin (0xe7e180: this, pin,
 * format; format + 0x3c width, + 0x40 height, + 0x2c scan, 0x100001 = frames; any other value -> class 0x10306c8 at
 * 0xe7e2a4). With natplay bit 64 the first word of 0xe7e180 (push {r4 - r11, lr}) goes to np_fmh: the first two
 * formats are kept (24 words, caller, four code addresses from the caller's stack), lines "F" in the NE file.
 * FIX CANDIDATES, NOT camera-tested, only with their bit and only in playback:
 *  natplay bit 128 (needs 64): a format with width 2304, height 1552 or 1728 and a scan that is not 0x100001 gets
 *    scan 0x100001 and height 1728 in place before 0xe7e180 runs. No other format is touched.
 *  natplay bit 256 (needs 64): 0xe7e2a4 "movne r7, #1" -> "mov r7, #0": the decode filter always builds the frame
 *    class, the format is left as it came. Diagnostic for the case that bit 128 does not see the format in time. */
#define NP_FM GA(0xe7e,0x180)
#define NP_FMW 0xe92d4ff0u
#define NP_FT GA(0xe7e,0x2a4)
#define NP_FTW 0x13a07001u
static u32 np_fc[4], np_fn, np_fx, np_rx; extern int natplay;
/* Round of build 27d66155: with the first check turned the same check reports from a second place, 0xe7cf30 /
 * 0xe7cf44 (source line 0x2072); bit 1024 now turns both. The kept time is the expected time of the next picture:
 * picture time + this + 0x15c, and this + 0x15c = this + 0x158 * 100 / format + 0x50 (0xe7e1d0, in the function the
 * format hook sits on) = 3754 for rate 2997. The 3328x2496 clip's picture times step by 3753.75 (track record
 * + 0x13c = 3003, times 1.25), the 2304x1728 clip's by 3750 (its record had 0 there when the times were made), so
 * its pictures of kind 3 drift 4 units a picture from the expected time and pass 15 after four of them.
 * FIX CANDIDATE, NOT camera-tested: natplay bit 2048 (needs 64): a 2304 x 1728 format with + 0x50 = 2997 gets 3000
 * in the format hook, before 0xe7e1d0 reads it: this + 0x15c becomes 3750, the clip's own step. No other format is
 * touched. "F" line: second digit = count of this fix. The "S" line is gone for room.
 * Probe 18. Round of build fb4e9814: the 2304x1728 clip gives one report of the decode filter, error 0xab010003 at
 * source line 0x6ed = the call at 0xe81234: for a picture of kind 3 (picture record + 0x7c) whose kept time
 * (this[index], index = r8) is not 0, the difference between that kept time and the picture's time (r7 = record
 * + 0x18) must be 15 or less (0xe81210 - 0xe81220). With natplay bit 64 the word at 0xe811f4 (ldr r3, [r4, r8, lsl
 * #2]) goes to np_tsh: per call the picture's time, the kept time and kind | index << 8 are kept for the first 8 and
 * the last 8 calls, with this + 0x15c and the segment's + 8 / + 0xc of the last call; lines "U" in the NE file
 * ("U" count and the three values, "Uf" first, "Ul" last calls, oldest first).
 * DIAGNOSTIC, NOT camera-tested: natplay bit 1024 (needs 64): 0xe81220 "bls" -> "b", the check never reports. For
 * every clip in playback. The "T" and "K" lines are gone for room (answered).
 * Probe 17 (backwards from the toast): at the first and at the last call of close slot 11 on core 0 the code addresses
 * found on the caller's stack (200 words up, ARM addresses of postboot2 and Thumb addresses of the program) are kept,
 * lines "K" in the NE file (count of closes, 14 addresses, innermost first). Line "E" = count and first four reports of
 * the hooks of natplay bit 8 (decode filter error report: error, source line; decode mode failed open: bit 31 set).
 * Probe 16. The player's clip set-up 0xf906b0 (this, out, clip; one caller, 0xf91350) reads the clip's track record
 * (clip + 0x4c): + 0x11c width, + 0x11e height (16 bit), + 0x124, + 0x128 frame rate code (0 23.98, 1 24, 2 50 two
 * fields, 3 29.97, 4 59.94 two fields, 5 25; table 0x104da60 says which are frames). With natplay bit 64 its first
 * word (push {r4, r5, r6, lr}) goes to np_plh: the first call's record words + 0x11c .. + 0x13c and the clip's word
 * 4 are kept, line "P" in the NE file (fix count, calls, 9 record words, clip word, 2 spare).
 * Round of build fe40483d: both clips have rate code 3. The 3328x2496 clip that plays has + 0x124 = 8, + 0x12c = 1,
 * + 0x138 = 90000, + 0x13c = 3003 (16 bit); the 2304x1728 clip has 5, 0, 0, 0. + 0x124 is a format class: the set-up
 * (0xf90318, table 0x104da70) takes classes 0, 3, 4, 6, 7, 8 as frames and 1, 2, 5 by + 0x134. The two files differ
 * only in width and height (atoms and sequence header compared), so the class follows the size.
 * FIX CANDIDATE, NOT camera-tested: natplay bit 512 (needs 64): a record with 2304 x 1728, class 5 and + 0x138 = 0
 * gets the four values of the 3328x2496 clip before the set-up reads it. No other record is touched. (The rate code
 * fix of build fe40483d never acted and is gone.) (Bit 512 was the height fix of probe 14, which is gone: a 3328x2496 clip
 * that plays has register height 2160, so that height is not what stops the 2304x1728 clip. Bit 1024 is gone.) */
#define NP_PL GA(0xf90,0x6b0)
#define NP_PLW 0xe92d4070u
#define NP_TS GA(0xe81,0x1f4)
#define NP_TSW 0xe7943108u
#define NP_TC GA(0xe81,0x220)
#define NP_TCW 0x9a000005u
#define NP_TD GA(0xe7c,0xf30)
#define NP_TDW 0x9a00029du
void np_ts(const u32 *t, u32 idx, u32 pts, const u32 *seg)
{
    u32 n = np_un++, *e = np_ur[n < 8 ? n : 8 + n % 8], k = 0xff;
    const u8 *pic = (const u8 *)t[0x38];
    if ((u32)pic >= 0x00100000u && (u32)pic < 0x30000000u) k = pic[0x7c];
    e[0] = pts; e[1] = idx < 0x400 ? t[idx] : 0; e[2] = k | t[0x57] << 8;
    np_ug[0] = t[0x57];
    if ((u32)seg >= 0x00100000u && (u32)seg < 0x30000000u && !((u32)seg & 3)) np_ug[2] = seg[2];
    np_ug[1] = t[0x56];
}
void np_pl(const u32 *ci)
{
    u32 *q;
    if ((u32)ci < 0x00100000u || (u32)ci >= 0x30000000u || ((u32)ci & 3)) return;
    q = (u32 *)ci[0x13];
    if ((u32)q < 0x00100000u || (u32)q >= 0x30000000u || ((u32)q & 3)) return;
    if (!np_pn++) { for (u32 i = 0; i < 9; i++) np_pr[i] = q[0x47 + i]; np_pr[9] = ci[1]; }
    if ((natplay & 512) && q[0x47] == (2304u | 1728u << 16) && q[0x49] == 5 && !q[0x4e]) {
        q[0x49] = 8; q[0x4b] = 1; q[0x4e] = 90000; q[0x4f] = (q[0x4f] & 0xffff0000u) | 3003u; np_hx++; }
}
void np_fmt(u32 *f, u32 lr, const u32 *sp)
{
    u32 n = np_fn;
    if ((u32)f < 0x01000000u || (u32)f >= 0x08000000u || ((u32)f & 3)) return;
    (void)lr; (void)sp;
    if (!n) { np_fn = 1; np_fc[0] = f[11]; np_fc[1] = f[15]; np_fc[2] = f[16]; np_fc[3] = f[20]; }
    if ((natplay & 128) && f[15] == 2304 && (f[16] == 1552 || f[16] == 1728) && f[11] != 0x100001u) { f[11] = 0x100001u; f[16] = 1728; np_fx++; }
    if ((natplay & 2048) && f[15] == 2304 && f[16] == 1728 && f[20] == 2997) { f[20] = 2400; np_rx++; }   /* 90000 x 100 / 2400 = 3750 = the clip's own picture step */
}
#ifdef CUBE_HOST
static void np_vstub(void) { }
static void np_plh(void) { }
static void np_tsh(void) { }
static void np_fmh(void) { }
#else
__attribute__((naked, target("arm"))) static void np_tsh(void)
{
    __asm__ volatile("push {r0-r3, r12, lr}\n mov r0, r4\n mov r1, r8\n mov r2, r7\n mov r3, r6\n bl np_ts\n pop {r0-r3, r12, lr}\n"
                     " ldr r3, [r4, r8, lsl #2]\n ldr pc, =0xe811f8\n .ltorg\n");
}
__attribute__((naked, target("arm"))) static void np_plh(void)
{
    __asm__ volatile("push {r0-r3, r12, lr}\n mov r0, r2\n bl np_pl\n pop {r0-r3, r12, lr}\n push {r4, r5, r6, lr}\n ldr pc, =0xf906b4\n .ltorg\n");
}
__attribute__((naked, target("arm"))) static void np_fmh(void)
{
    __asm__ volatile("push {r0-r3, r12, lr}\n mov r0, r2\n mov r1, lr\n add r2, sp, #24\n bl np_fmt\n pop {r0-r3, r12, lr}\n"
                     " push {r4-r11, lr}\n ldr pc, =0xe7e184\n .ltorg\n");
}
__attribute__((naked, target("arm"))) static void np_vstub(void)
{
    __asm__ volatile(".set npi, 3\n .rept 20\n mov r12, #npi\n b 1f\n .set npi, npi + 1\n .endr\n"
                     "1: push {r4, r5, r6, lr}\n mov r4, r12\n mov r5, r0\n push {r0-r3}\n mov r2, r0\n mov r3, lr\n mov r0, r4\n bl np_unit\n"
                     " pop {r0-r3}\n ldr r12, =np_vo\n ldr r12, [r12, r4, lsl #2]\n blx r12\n"
                     " mov r6, r0\n mov r1, r0\n mov r0, r4\n mov r2, r5\n bl np_ret\n mov r0, r6\n pop {r4, r5, r6, pc}\n .ltorg\n");
}
#endif
static void np_vhook(int on)
{
    u32 st = (u32)np_vstub & ~3u, i;
    u32 fq = 0xea000000u | ((((u32)np_fmh & ~3u) - (NP_FM + 8)) >> 2 & 0xffffffu);
    u32 pq = 0xea000000u | ((((u32)np_plh & ~3u) - (NP_PL + 8)) >> 2 & 0xffffffu);
    u32 uq = 0xea000000u | ((((u32)np_tsh & ~3u) - (NP_TS + 8)) >> 2 & 0xffffffu);
    if (on && !np_vin) {
        if (p_peek32(NP_FM) != NP_FMW || p_peek32(NP_FT) != NP_FTW || p_peek32(NP_PL) != NP_PLW || p_peek32(NP_TS) != NP_TSW || p_peek32(NP_TC) != NP_TCW || p_peek32(NP_TD) != NP_TDW) return;
        if (p_peek32(NP_VT) != GA(0xefb,0x9c0) || p_peek32(NP_VT + 40) != GA(0xefa,0x4b4) || p_peek32(NP_VT + 88) != GA(0xef7,0x7d4)) return;   /* slots 0, 10, 22: the 1.6 table */
        for (i = NP_V0; i < NP_VN; i++) { u32 v = p_peek32(NP_VT + 4 * i); if (v < GA(0xef7,0x000) || v >= GA(0xefc,0x000)) return; }
        for (i = 0; i < NP_VN; i++) { np_vc[i] = np_rv[i] = np_re[i] = np_lr[i] = 0; np_vo[i] = p_peek32(NP_VT + 4 * i); }
        np_fn = 0; np_rx = 0; np_fx = 0; np_hx = 0; np_pn = 0; np_un = 0;
        { u8 b[4] = { (u8)uq, (u8)(uq >> 8), (u8)(uq >> 16), (u8)(uq >> 24) }; p_code_patch(NP_TS, b, 4); }
        if (natplay & 1024) { static const u8 b[4] = { 0x05, 0x00, 0x00, 0xea }, b2[4] = { 0x9d, 0x02, 0x00, 0xea }; p_code_patch(NP_TC, b, 4); p_code_patch(NP_TD, b2, 4); }
        { u8 b[4] = { (u8)pq, (u8)(pq >> 8), (u8)(pq >> 16), (u8)(pq >> 24) }; p_code_patch(NP_PL, b, 4); }
        { u8 b[4] = { (u8)fq, (u8)(fq >> 8), (u8)(fq >> 16), (u8)(fq >> 24) }; p_code_patch(NP_FM, b, 4); }
        if (natplay & 256) { static const u8 b[4] = { 0x00, 0x70, 0xa0, 0xe3 }; p_code_patch(NP_FT, b, 4); }
        for (i = NP_V0; i < NP_VN; i++) p_poke32(NP_VT + 4 * i, st + 8 * (i - NP_V0));
        np_vin = 1;
    } else if (!on && np_vin) {
        for (i = NP_V0; i < NP_VN; i++) if (p_peek32(NP_VT + 4 * i) == st + 8 * (i - NP_V0)) p_poke32(NP_VT + 4 * i, np_vo[i]);
        if (p_peek32(NP_TS) == uq) { static const u8 b[4] = { 0x08, 0x31, 0x94, 0xe7 }; p_code_patch(NP_TS, b, 4); }
        if (p_peek32(NP_TD) == 0xea00029du) { static const u8 b[4] = { 0x9d, 0x02, 0x00, 0x9a }; p_code_patch(NP_TD, b, 4); }
        if (p_peek32(NP_TC) == 0xea000005u) { static const u8 b[4] = { 0x05, 0x00, 0x00, 0x9a }; p_code_patch(NP_TC, b, 4); }
        if (p_peek32(NP_PL) == pq) { static const u8 b[4] = { 0x70, 0x40, 0x2d, 0xe9 }; p_code_patch(NP_PL, b, 4); }
        if (p_peek32(NP_FM) == fq) { static const u8 b[4] = { 0xf0, 0x4f, 0x2d, 0xe9 }; p_code_patch(NP_FM, b, 4); }
        if (p_peek32(NP_FT) == 0xe3a07000u) { static const u8 b[4] = { 0x01, 0x70, 0xa0, 0x13 }; p_code_patch(NP_FT, b, 4); }
        np_vin = 0;
    }
}
static void np_vlog(int ent, int snap)
{
    extern char nova_scratch[];
    static char fn[] = "a:\\NCA1.LOG";
    char *p = nova_scratch;
    for (u32 i = NP_V0; i < NP_VN; i++) { const u32 v[4] = { np_vc[i], np_lr[i], np_rv[i], np_re[i] };
        p = np_hex(p, i, 2); for (u32 k = 0; k < 4; k++) { *p++ = ' '; p = np_hex(p, v[k], 8); } *p++ = '\n'; }
    fn[5] = (char)('A' + (ent > 25 ? 25 : ent)); fn[6] = (char)('0' + snap);
    p_file_write(fn, nova_scratch, (u32)(p - nova_scratch));
    p = nova_scratch;
    *p++ = 'P'; p = np_hex(p, np_hx, 1); *p++ = ' '; p = np_hex(p, np_pn, 4); for (u32 i = 0; i < 12; i++) { *p++ = ' '; p = np_hex(p, np_pr[i], 8); } *p++ = '\n';
    { u32 n = np_un, k = n < 16 ? n : 16;
      *p++ = 'U'; p = np_hex(p, n, 4); for (u32 i = 0; i < 3; i++) { *p++ = ' '; p = np_hex(p, np_ug[i], 8); } *p++ = '\n';
      for (u32 i = 0; i < k; i++) { const u32 *e = np_ur[(i < 8 || n < 16) ? i : 8 + (n + i) % 8];
          *p++ = 'U'; *p++ = i < 8 ? 'f' : 'l'; for (u32 j = 0; j < 3; j++) { *p++ = ' '; p = np_hex(p, e[j], 8); } *p++ = '\n'; } }
    { u32 n = np_en; *p++ = 'E'; p = np_hex(p, n, 4); for (u32 i = 0; i < 4 && i < n; i++) { *p++ = ' '; p = np_hex(p, np_e[i][0], 8); *p++ = ':'; p = np_hex(p, np_e[i][1], 8); } *p++ = '\n'; }
    if (np_fn) { *p++ = 'F'; p = np_hex(p, np_fx, 1); p = np_hex(p, np_rx, 1); for (u32 k = 0; k < 4; k++) { *p++ = ' '; p = np_hex(p, np_fc[k], 8); } *p++ = '\n'; }
    fn[4] = 'E'; p_file_write(fn, nova_scratch, (u32)(p - nova_scratch)); fn[4] = 'C';
}
void natplay_tick(void)
{
    extern int p_playback(void);
    static u32 seq, t_log, seen, t_in; static u8 was;
    int pb = p_playback(); u32 m = pb ? (u32)natplay & 15 : 0, i;
    if (m != np_in) {
        for (i = 0; i < NA(P_NP); i++) if (np_own >> i & 1) { if (rd(&P_NP[i]) == np_val(&P_NP[i])) wr(&P_NP[i], P_NP[i].o); }
        np_own = 0; np_in = 0; np_ref = 0;
        for (i = 0; i < NA(P_NP); i++) if (m >> (i / 2) & 1) { u32 x = rd(&P_NP[i]); if (x != P_NP[i].o && x != np_val(&P_NP[i])) np_ref = 1; }
        if (m && !np_ref) {
            for (i = 0; i < NA(P_NP); i++) if ((m >> (i / 2) & 1) && rd(&P_NP[i]) == P_NP[i].o) { wr(&P_NP[i], np_val(&P_NP[i])); np_own |= 1u << i; }
            np_in = m; np_en = 0;
        } else if (m) np_in = m;                          /* refused: not tried again until the mode changes */
    }
    np_vhook(pb && (natplay & 64));
    if (natplay & 96) {
        static u32 t_pb; static u8 ent, snap, in;
#if NP_TASKS
        static u32 t_rc;
#endif
        u32 t = p_ticks();
        if (!pb) { if (in) { in = 0; ent++; }
#if NP_TASKS
            if ((natplay & 32) && t - t_rc >= 1000) { t_rc = t; for (i = 0; i < NP_TN && p_peek32(NP_TCB + i * 0x144u) == 0x54485244u; i++) np_rc[i] = (u16)p_peek32(NP_TCB + i * 0x144u + 4); }
#endif
        }
        else { if (!in) { in = 1; snap = 0; t_pb = t; }
            if (snap < 2 && t - t_pb >= (snap ? 11000u : 5000u)) { snap++; if (natplay & 64) np_vlog(ent, snap);
#if NP_TASKS
                if (natplay & 32) np_tasks(ent, snap);
#endif
            } }
    }
    if (!pb) { was = 0; return; }
    if (!(natplay & 16)) return;
    u32 now = p_ticks(), n = np_en;
    if (!was) { was = 1; seq = 0; t_log = now - 1000; seen = ~0u; t_in = now; }
    if (now - t_in < 4000) return;                        /* no card write while the player opens the clip (round of build 73718b43) */
    if ((seq < 12 && now - t_log >= 1000) || n != seen) {
        static char lb[640]; static u32 ln; char *p;
        if (!seq) ln = 0;
        if (ln > sizeof lb - 96) ln = sizeof lb - 96;       /* full: the last line is replaced */
        p = lb + ln;
        *p++ = 'N'; *p++ = 'P'; *p++ = ' '; p = np_hex(p, seq, 2); *p++ = ' '; p = np_hex(p, now, 8); *p++ = ' ';
        p = np_hex(p, np_ref ? 0xee : np_own, 2); *p++ = ' '; p = np_hex(p, n, 4);
        for (i = 0; i < 4 && i < n; i++) { *p++ = ' '; p = np_hex(p, np_e[i][0], 8); *p++ = ':'; p = np_hex(p, np_e[i][1], 8); }
        *p++ = '\n';
        ln = (u32)(p - lb);
        seq++; t_log = now; seen = n;                       /* before the write: a write that never returns is not repeated */
        p_file_write("a:\\NATPLAY.LOG", lb, ln);
    }
}
#endif
#if NATIVE_PROBE && !NAT_PB
/* Native playback fix (docs/G80-STATUS.md, "Native playback: SOLVED", 1 Jan; 24p camera-proven with the probe build
 * f0953528, natplay 2776). The camera's player shows "This motion image cannot be played" on a 2304x1728 clip for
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
 * 25p and 30p: NOT camera-tested. Firmware 1.6 words only (another version: nothing is written). */
#define NF_PL GA(0xf90,0x6b0)
#define NF_FM GA(0xe7e,0x180)
#define NF_TS GA(0xe81,0x1f4)
static u32 nf_this, nf_step; static u8 nf_in;   /* filter, the picture step of the clip it plays */
#define NF_SZ(w, h) (((w) == 2304 && (h) == 1728) || ((w) == 2296 && (h) == 1722) || ((w) == 2288 && (h) == 1712))   /* probe size; true 1:1 with the crop in the SPS (nat 987); true 1:1 cut to whole macroblocks (not built yet) */
/* 1 Jan (owner's camera test, nat 987, P1090679): a true 1:1 clip (2296x1722 shown, 2304x1728 coded, crop in the SPS)
 * plays with 1-3 but its lower half (the second decoder core's stripe, rows 864..1727 coded) sits wrong on the camera's
 * screen: shifted, colours off, a noise band. The recorder writes 2296x1722 into tkhd, avc1 and the PANA size; the
 * 2304x1728 clips carry 2304x1728 there and play clean. So the player is given the coded size: the track record and
 * the decode filter format get 2304x1728 (inferred: the player places the second stripe at height / 2 = 861 rows
 * instead of the coded 864 = 54 macroblock rows, and chroma at 430.5). The file is not touched: PC players keep the
 * exact 2296x1722 (SPS crop); the camera's own screen shows the coded frame, 8 columns / 6 rows more. NOT camera-tested. */
#define NF_CROP  (1722u << 16 | 2296u)
#define NF_CODED (1728u << 16 | 2304u)
#define NF_PTR(x) ((u32)(x) >= 0x00100000u && (u32)(x) < 0x30000000u && !((u32)(x) & 3))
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
u32 nfl_err(u32 err, u32 line)
{
    u32 n = nfl_en; if (n < 4) { nfl_e[n][0] = err; nfl_e[n][1] = line; } nfl_en = n + 1;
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
}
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
    if (NF_SZ(q[0x47] & 0xffff, q[0x47] >> 16) && q[0x49] == 5 && !q[0x4e]) {
        q[0x49] = 8; q[0x4b] = 1; q[0x4e] = 90000; q[0x4f] = (q[0x4f] & 0xffff0000u) | 3003u;
#if NATFIX_LOG
        nfl_px |= 1;
#endif
    }
    if (q[0x47] == NF_CROP) { q[0x47] = NF_CODED;
#if NATFIX_LOG
        nfl_px |= 2;
#endif
    }
}
void nf_fmt(const u32 *t, u32 pin, u32 *f)
{
    if (!NF_PTR(t) || !NF_PTR(f) || !pin || t[0x32] != pin) return;
    if (!NF_SZ(f[15], f[16])) { if ((u32)t == nf_this) nf_this = 0; return; }
#if NATFIX_LOG
    if (!nfl_fn++) { nfl_f[0] = f[11]; nfl_f[1] = f[15]; nfl_f[2] = f[16]; nfl_f[3] = f[20];
        nfl_fx = (f[15] == 2296) | (f[11] != 0x100001u) << 1 | (f[20] == 2997) << 2; }
#endif
    if ((u32)t != nf_this) nf_step = 0;                   /* another filter: no step carried over */
    nf_this = (u32)t;
    if (f[15] == 2296 && f[16] == 1722) { f[15] = 2304; f[16] = 1728; }
    if (f[11] != 0x100001u) f[11] = 0x100001u;
    if (f[20] == 2997) f[20] = nf_step ? 9000000u / nf_step : 2400;   /* 2400: 3750, the longest Native step (>= 25p / 30p) */
}
void nf_ts(u32 *t, u32 pts, u32 r8)
{
    const u8 *pic;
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
#endif
static int og_apply(int r)
{
    if (applied) return 0;
    if (!stock()) return -1;
    build_recs();
    og11_in = A3(og_area);
    EACH(&OGS[r], w) wr(w, val(&OGS[r], w));
    applied = 1; cur = r;
#if NATIVE_PROBE
    nat_put(1);
#endif
#if OG_RELATCH
    { extern void og_relatch_arm(void); og_relatch_arm(); }
#endif
    return 0;
}
static void og_restore(void)
{
#if NATIVE_PROBE
    nat_put(0);
#endif
    if (cur >= 0) EACH(&OGS[cur], w) wr(w, w->o);
    applied = 0; cur = -1;
}
/* the set for this Rec Quality, Open Gate and Image Area, or -1 with the reason in why */
static int og_pick_q(int asp, int area, u32 q, int *w);
static int og_pick(int asp, int area, int *w) { return og_pick_q(asp, area, p_peek8(G80_QUALITY), w); }
static int og_pick_q(int asp, int area, u32 q, int *w)
{
    *w = OGW_REC;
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
int og_state(void) { return armed ? og_asp : OG_OFF; }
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
    { int r = og_ready(); if (r >= 0 && og_apply(r) < 0) { armed = 0; return -1; } }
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
#if NATIVE_PROBE
    nat_put(1);                                           /* NOVA.CFG read after the set went in */
#endif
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
    return k4_full && !g && !armed && !applied && k4_why() == OGW_OK ? p_peek8(G80_QUALITY) : 0;
}
static void k4_put(const og_w *p, u32 n, int on)         /* on: stock -> patched; off: only words that are ours go back */
{
    for (u32 i = 0; i < n; i++) if (on) wr(&p[i], p[i].v); else if (rd(&p[i]) == p[i].v) wr(&p[i], p[i].o);
}
static int k4_stock(const og_w *p, u32 n) { for (u32 i = 0; i < n; i++) if (rd(&p[i]) != p[i].o) return 0; return 1; }
int k4_poll(void)                                         /* +1 changed, 0 no change / refused */
{
    if (p_recording()) return 0;
    u32 w = k4_want(), n;
    if (w == k4_on) return 0;
    if (k4_on) { const og_w *r = k4_rows(k4_on, &n); k4_put(r, n, 0); k4_put(P_FW4K, NA(P_FW4K), 0); k4_on = 0; }
    if (w) { const og_w *r = k4_rows(w, &n);
             if (!k4_stock(P_FW4K, NA(P_FW4K)) || !k4_stock(r, n)) return 1;   /* stock code only */
             k4_put(P_FW4K, NA(P_FW4K), 1); k4_put(r, n, 1); k4_on = w; }
    return 1;
}
int k4_active(void) { return k4_on != 0; }
#if OSFHD_PROBE
/* 31 Dec (issue #13, D2 steps B0 / B1): PROBE, NOT camera-tested. FHD 24p (qid 0x35, MP4) recorded from the 4K 24p
 * 1:1 readout (LVM 24, sensor mode 9) instead of the 2x2 one (LVM 28, mode 2); the encoder stays the stock FHD 24p one.
 * Desk findings (program image + live dump g80_live_1d00000.bin):
 *  - rows are {id, type, LVM, fps, flag record}; the record table 0x6f83e8 is keyed by the camera id of 0x2974c4. FHD
 *    24p = id 9, its own row (LVM field 0x6f8440); 0x6f8418 / 0x6f8454 are the 60p rows (id 6 / 2) and are not touched.
 *    Standby uses table 0x6f81a4 (FHD family, 24p), kind 2 (0x6f81d4). No other frame rate reads these two rows.
 *  - the raw size picker 0x127846 takes its branch from the row: the flag record (row +0x10; FHD rows 0x20588a8 = no
 *    flags, 4K rows 0x1d9d354 = {0, 1, 0, 0, 0}) and the LVM (0x32..0x35 / 0x38 = the 1:1 1920x1080 window of the
 *    0x127a8c branch). Not from Rec Quality, not from the sensor mode.
 * NOVA.CFG osfhd: 1 = LVM only (picker stays in the FHD branch: window 4592x2584, 285 Mpx/s, 2.39x down), 2 = also the
 * 4K rows' flag record (4128x2322 as stock 4K 24p, 230 Mpx/s, 2.15x), 3 = also 3840x2160 (2.0x). Same pauses as 16:9
 * full width; Ex. Tele Conv. uses its own rows (LVM 50..52) and stays stock. In while Rec Quality is FHD 24p (25 / 30p: below). */
static const og_w P_OSF[] = {
    { P4(0x6f8,0x440), 0x1c, 0x18 },                      /* record row, camera id 9: LVM 28 -> 24 */
    { P4(0x6f8,0x1d4), 0x1c, 0x18 },                      /* standby row (table 0x6f81a4, kind 2): LVM 28 -> 24 */
    { P4(0x6f8,0x448), GA(0x2058,0x8a8), GA(0x1d9d,0x354) },   /* both rows: the 4K rows' flag record */
    { P4(0x6f8,0x1dc), GA(0x2058,0x8a8), GA(0x1d9d,0x354) },
    { P2(0x127,0x9b6), 0xb120, 0xbf00 },                  /* picker 4K branch: 3840x2160 whatever 0x297776 says */
};
/* 31 Dec: FHD 25p (qid 0x15) and 30p (qid 0x14) too, NOT camera-tested. Record rows only (camera id 7; tables 0x6f8514
 * 50 Hz / 0x6f83e8 60 Hz): their standby rows (0x6f8134 / 0x6f8094, fps field 50 / 60) are shared with FHD 50 / 60p
 * and stay stock, so live view keeps the 2x2 readout until recording starts and 50 / 60p (camera id 6) never get a 4K
 * readout. Targets = the stock 4K rows' LVMs: 25p LVM 27 -> 23, 30p LVM 26 -> 22 (sensor mode 8, 4644x2400).
 * osfhd 2 = LVM + the 4K flag record (4128x2322: 240 / 287 Mpx/s), 3 = also 3840x2160 (207 / 249 Mpx/s).
 * osfhd 1 (LVM only, the FHD branch asks 4592x2584) does not fit mode 8: at 25p the row goes to LVM 35 (mode 10,
 * 4644x2740, 297 Mpx/s, as 16:9 full width 25p does); at 30p it is not offered (LVM 34 glitched at 356 Mpx/s). */
static const og_w P_OSF25[] = {
    { P4(0x6f8,0x544), 0x1b, 0x17 },                      /* record row, 50 Hz, camera id 7: LVM 27 -> 23 */
    { P4(0x6f8,0x54c), GA(0x2058,0x8a8), GA(0x1d9d,0x354) },   /* its flag record: the 4K rows' one */
    { P2(0x127,0x9b6), 0xb120, 0xbf00 },                  /* picker 4K branch: 3840x2160 */
};
static const og_w P_OSF25W[] = { { P4(0x6f8,0x544), 0x1b, 0x23 } };   /* osfhd 1: LVM 27 -> 35 */
static const og_w P_OSF30[] = {
    { P4(0x6f8,0x42c), 0x1a, 0x16 },                      /* record row, 60 Hz, camera id 7: LVM 26 -> 22 */
    { P4(0x6f8,0x434), GA(0x2058,0x8a8), GA(0x1d9d,0x354) },
    { P2(0x127,0x9b6), 0xb120, 0xbf00 },
};
int osf_arm; static u32 osf_n; static const og_w *osf_p;  /* NOVA.CFG osfhd; the part in place and its words */
int osf_poll(void)                                        /* +1 in, -1 out, -2 refused (disarms), 0 no change */
{
    if (p_recording()) return 0;
    u32 n = 0, t = 0, a = (u32)osf_arm, q = p_peek8(G80_QUALITY); const og_w *p = 0;
    if (a && !armed && !k4_on && p_peek8(G80_FORMAT) == 5 && p_peek8(GA(0x20bd,0x43c)) == 0 && !G80_ESTAB_ON()) {
        if (q == 0x35) { p = P_OSF; t = NA(P_OSF); n = a == 1 ? 2 : a == 2 ? 4 : 5; }
        else if (q == 0x15 && a == 1) { p = P_OSF25W; t = n = 1; }
        else if (q == 0x15) { p = P_OSF25; t = NA(P_OSF25); n = a; }
        else if (q == 0x14 && a > 1) { p = P_OSF30; t = NA(P_OSF30); n = a; }
    }
    if (n == osf_n && p == osf_p) return 0;
    if (osf_n) { k4_put(osf_p, osf_n, 0); osf_n = 0; osf_p = 0; if (!n) return -1; }
    for (u32 i = 0; i < 5; i++) if (p_peek32(GA(0x1d9d,0x354) + 4 * i) != (i == 1)) n = 0;   /* the flag record as dumped */
    if (!n || !k4_stock(p, t)) { osf_arm = 0; return -2; }
    k4_put(p, n, 1); osf_n = n; osf_p = p;
    return 1;
}
#endif
#if OG_NATIVE_TEST >= 3
u32 og_diag_seq(void) { return og_enc_n + og_enc_lr[0] + og_enc_lr[1] + og_enc_lr[2] + og_enc_lr[3]
#if OG_NATIVE_TEST == 5
    + og_mk_mask * 3 + og_mk_n
#endif
    ; }
#else
u32 og_diag_seq(void) { return 0; }
#endif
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
    if (asp == 3) {                                       /* 24 Dec: 16:9 full width (4592x2584 window, stock 4K encode); Image Area has no effect */
        int w = k4_why(); o->why = w; o->asp = 3; o->area = area; o->x2 = 0;
        set_nums(o, NS, 0); o->fps = k4_fps(p_peek8(G80_QUALITY));
        if (w != OGW_OK) { o->set = -1; o->sw = o->sh = o->fw = o->fh = 0; o->fps = 0; return -1; }
        return NS;
    }
    int w = OGW_OFF, r = asp ? og_pick(asp, area, &w) : -1; o->why = w; o->asp = asp; o->area = area; o->set = r;
    if (r < 0) { o->sw = o->sh = o->fw = o->fh = 0; o->fps = 0; o->x2 = 0; o->used = 0; return -1; }
    set_nums(o, r, A3(area));
#if NATIVE_PROBE
    if (r == cur && (nat_in & 3) == 3) { o->fw = nat_in & 0x200 ? 2296 : 2304; o->fh = nat_in & 0x200 ? 1722 : 1728; }
#endif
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
        else if (o->why == OGW_REC) putr(l2, o->asp == 3 ? "set Rec Quality 4K 24p or 25p (MP4)" : "set Rec Quality 4K 24p / 25p / 30p (MP4)", l2 + OG_L - 1);
        else if (o->asp == 2) putr(l2, "3:2: set Rec Quality 4K 25p or 30p", l2 + OG_L - 1);   /* only when key 0x94 is not as expected (k94_ok) */
        else { p = putr(l2, "Crop: 24p only", l2 + OG_L - 1); p = put(p, dot); putr(p, "use Full Sensor 2.3K or Auto", l2 + OG_L - 1); }
        return 1;
    }
    p = put(p, dot);
    if (o->asp == 3) { p = put(p, "FULL WIDTH"); p = put(p, dot); p = num(p, o->fps); put(p, "p");
        p = wxh(l2, o->sw, o->sh, u); p = put(p, gt); p = wxh(p, o->fw, o->fh, u); p = put(p, dot); put(p, "OVERSAMPLED"); return 0; }
    if (!o->area) { p = put(p, "AUTO"); p = put(p, gt); }
    if (o->used == 2) { p = put(p, "FULL SENSOR 2.3K"); if (o->area) { p = put(p, gt); p = put(p, "4K"); } }   /* 19 Dec: the real detail */
    else p = put(p, A3(o->used) ? "1:1 " : "CROP ");
    if (o->used != 2) { int c = crop100(o->sw); p = num(p, c / 100); p = put(p, c % 100 < 10 ? ".0" : "."); p = num(p, c % 100); p = put(p, u ? "×" : "x"); }
    p = put(p, dot); p = num(p, o->fps); put(p, "p");
#if OG_NATIVE_TEST >= 3
    if (applied) { static const char hx[] = "0123456789abcdef"; p = l2; *p++ = 'K';
        for (int b = 4; b >= 0; b -= 4) *p++ = hx[(og_enc_key >> b) & 15];
#if OG_NATIVE_TEST == 5
        *p++ = ' '; for (u32 i = 0; i < og_mk_n; i++) *p++ = hx[og_mk_ord[i] & 15];   /* markers, first-hit order (a = 10 .. d = 13) */
#else
        for (int i = 0; i < 4 && og_enc_lr[i]; i++) { *p++ = ' '; for (int b = 20; b >= 0; b -= 4) *p++ = hx[(og_enc_lr[i] >> b) & 15]; }
#endif
        *p++ = ' '; *p++ = 'n'; p = num(p, (int)(og_enc_n > 999 ? 999 : og_enc_n)); return 0; }
#endif
    p = l2; if (o->x2) { p = wxh(p, 2, 2, u); p = put(p, " READ "); p = wxh(p, o->sw / 2, o->sh / 2, u); }   /* the real pixels */
    else p = wxh(p, o->sw, o->sh, u); p = put(p, gt); p = wxh(p, o->fw, o->fh, u); p = put(p, dot);
    put(p, o->fw == o->sw || (OG_NATIVE_TEST && o->fw == o->sw / 2 + 8) ? "NATIVE" : o->x2 ? "UPSCALED" : "OVERSAMPLED");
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
    if (o->asp == 3) { put(p, "FULL"); return; }
#if NATIVE_PROBE                                         /* "N<bits, hex>" in place, "N--" refused; bit 64: " <reports> <error & 0xffff>:<line>" (hex) */
    if (o->used == 2 && applied && (nat_in || nat_ref)) { static const char hx[] = "0123456789abcdef";
        *p++ = 'N'; if (nat_ref) { *p++ = '-'; *p++ = '-'; } else { if (nat_in >> 8) *p++ = hx[nat_in >> 8 & 15]; *p++ = hx[nat_in >> 4 & 15]; *p++ = hx[nat_in & 15]; }
        u32 n = nat_en; if (n) { *p++ = ' '; *p++ = hx[n > 15 ? 15 : n]; *p++ = ' ';
            for (int b = 12; b >= 0; b -= 4) *p++ = hx[(nat_e[0][0] >> b) & 15];
            *p++ = ':'; for (int b = 12; b >= 0; b -= 4) *p++ = hx[(nat_e[0][1] >> b) & 15]; }
        *p = 0; return; }
#endif
    if (o->used == 2) { put(p, "2.3K"); return; }
    int c = o->sw ? (45920 + o->sw / 2) / o->sw : 10; p = put(p, A3(o->used) ? "1:1 " : "CROP "); p = num(p, c / 10); *p++ = '.'; p = num(p, c % 10); put(p, "×");
}
/* 21 Dec (agreed): why a paused open gate is paused, short enough for the 3 s live-view message; "" = not paused */
void og_hint(const og_info_t *o, char *b)
{
    b[0] = 0; if (o->set >= 0 || o->why == OGW_OFF) return;
    if (o->why == OGW_4KPHOTO) putr(b, "Open gate: 4K Photo is on", b + OG_L - 1);
    else if (o->why == OGW_ESTAB) putr(b, "Open gate: set E-Stab. off", b + OG_L - 1);
    else if (o->why == OGW_REC) putr(b, o->asp == 3 ? "16:9 full width: set 4K 24/25p" : "Open gate: set 4K 24/25/30p", b + OG_L - 1);
    else if (o->asp == 2) putr(b, "Open gate 3:2: set 4K 25/30p", b + OG_L - 1);
    else putr(b, "Open gate Crop: 24p only", b + OG_L - 1);
}
/* 24 Dec (owner): the menu preview shows what a choice records even when the live settings do not allow it now
 * (the set nearest to them), plus an amber note on what it needs. area_row: the Image Area row has the focus */
int og_info_menu(int asp, int area, og_info_t *o, char *note, int area_row)
{
    note[0] = 0;
#if NATIVE_PROBE_SLIM                                    /* slim probe build: the live numbers only, no nearest-set preview or notes (room) */
    (void)area_row; return og_info(asp, area, o);
#else
    int r = og_info(asp, area, o), w = o->why;
    if (asp == 3) {
        if (r < 0) set_nums(o, NS, 0);
        if (area_row) putr(note, "Image Area: no effect with 16:9 full width", note + OG_L - 1);
        else if (w == OGW_REC) putr(note, "Needs Rec Quality 4K 24p or 25p (MP4)", note + OG_L - 1);
    } else if (asp == 1 || asp == 2) {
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
    if (area_row && (asp == 3 || (asp == 2 && area == 2))) {   /* 24 Dec (owner): a choice that does nothing looks empty, not like Crop */
        o->set = -1; o->why = OGW_NA; note[0] = 0; return -1; }
    if (!note[0] && w == OGW_4KPHOTO) putr(note, "Paused while 4K Photo is on", note + OG_L - 1);
    if (!note[0] && w == OGW_ESTAB) putr(note, "Needs E-Stabilization (Video) off", note + OG_L - 1);
    return r;
#endif
}
/* sensor diagram (menu preview card / S9 help): outer = the 4592x3448 sensor, filled = recorded area (checker = 2x2),
 * dashed = native 4K (4128x2322); amber outline when paused / not possible. Drawn from the numbers: no images. */
void og_diagram(int x, int y, int w, int h, const og_info_t *o)
{
#if NATIVE_PROBE_SLIM                                    /* slim probe build: no diagram (room) */
    (void)x; (void)y; (void)w; (void)h; (void)o;
#else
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
#endif
}
#endif /* NOVA_G80 */
#ifdef NOVA_G80
int og_qcode(void) { return p_peek8(G80_QUALITY); }   /* Rec Quality code (expo.c shutter angle: code -> frame rate, owner 21 Dec) */
#endif
