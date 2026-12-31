/* opengate.h: G80 open gate state for the tag, toasts and menu diagram (opengate.c) */
#pragma once
#ifdef NOVA_G80
#define OG_L 96                                           /* 31 Dec: l1 / l2 / note / hint buffers (translated texts) */
enum { OGW_OK = 0, OGW_REC, OGW_4KPHOTO, OGW_COMBO, OGW_OFF, OGW_ESTAB, OGW_NA };    /* og_info why: ok, Rec Quality / Format, 4K Photo, combination, off, E-Stabilization */
typedef struct { int set, why, asp, area, used, fps, x2, sw, sh, fw, fh; } og_info_t;
#ifndef OG_11
#define OG_11 1                                           /* 31 Dec: Image Area "1:1" (window = file size; opengate.c). 0: the choice and its sets are left out */
#endif
#ifndef OG11_AUX
#define OG11_AUX 1                                        /* 16:9 1:1: the crop ratio and width pair follow the 3840 window (opengate.c P_FW4K) */
#endif
#define OG_AREAS (3 + OG_11)                              /* Image Area choices */
extern int og_area;                                       /* Image Area: 0 Auto, 1 Crop, 2 Full Sensor, 3 1:1 */
extern const char *const og_area_name[4];                       /* its choices; Crop and 1:1 carry their factor */
int og_info(int asp, int area, og_info_t *o);
int og_info_menu(int asp, int area, og_info_t *o, char *note, int area_row);   /* menu preview + amber note */             /* asp < 0: the live settings */
#ifndef OSFHD_PROBE
#define OSFHD_PROBE 0                                     /* 1: oversampled FHD 24 / 25 / 30p probe (opengate.c osf_poll, NOVA.CFG osfhd); build with XCF=-DOSFHD_PROBE=1 */
#endif
#ifndef NATIVE_PROBE
#define NATIVE_PROBE 0                                    /* 1: Full Sensor at 2304x1728 probe (opengate.c nat_put, NOVA.CFG nat); build with XCF=-DNATIVE_PROBE=1 */
#endif
extern int og_menu, k4_full;                                /* 24 Dec: Open Gate row Off / 4:3 / 3:2 / 16:9 full width */
int og_text(const og_info_t *o, char *l1, char *l2, int u);
void og_ctext(const og_info_t *o, char *b);                 /* GATE row text, >= 24 bytes */
void og_hint(const og_info_t *o, char *b);                  /* why paused, OG_L bytes; "" = not paused */
extern int og_tag_off;                                      /* Open gate tag: 0 On, 1 Off */
extern int og_tag_mode;                                    /* 0 Full, 1 Compact, 2 Auto, 3 Off */   /* l1, l2, note: OG_L bytes; 0 numbers, 1 amber note, 2 plain note */
void og_diagram(int x, int y, int w, int h, const og_info_t *o);   /* gfx: sensor, recorded area, native 4K */
#endif
