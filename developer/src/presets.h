/* presets.h -- G80 NOVA presets (presets.c) */
#pragma once
#include "menu.h"
#define NPRE 6                                   /* presets; NOVA Fn functions Preset 1..NPRE, Cycle A, Cycle B */
void pre_fn(int i);                              /* key / UI task: function i (0..NPRE-1 preset, NPRE / NPRE+1 cycle A / B) */
void pre_tick(void);                             /* NOVA's task */
int  pre_tag(char *b);                           /* the PRE row of the tag column: 1 and the name while a preset is on */
char *pre_cfg_save(char *p, char *lim);          /* NOVA.CFG lines */
void pre_cfg_line(const char *k, int kl, const char *v);
void pre_reset(void);
const char *pre_inf(item *it);
extern const page pg_presets;
