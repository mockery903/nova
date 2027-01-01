/* aflog.h -- G80 AF test build (XCF=-DAF_LOG=1): menu rows of the tests in aflog.c. Not in gen/mkstrings.py:
 * test texts are not translated. Empty in every other build. */
#pragma once
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
extern int afp_mode, afp_gate, afr_mode, afs_mode, afg_on; void afp_apply(void); void afsh_apply(void);
#define AFL_FOCUS_DEFS static const char *const AFPM[] = {"Off", "Log only", "On"}; static void afpm_changed(item *it) { (void)it; afp_apply(); } static const char *const AFGM[] = {"Off", "Face AF"}; static const char *const AFHM[] = {"Stock", "Sooner", "Soonest"}; static const char *const AFSM[] = {"Stock", "Half-way", "Smaller"}; static void afsh_changed(item *it) { (void)it; afsh_apply(); }
#define AFL_FOCUS_ITEMS {"Guided test (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afg_on, AFGM, 2, 0,0,0,0, 0, 0, "Test build. Face AF: after you leave this menu the screen tells you what to do for five clips of about 22 seconds. NOVA sets Rec restart and AF steadiness for each clip. Off stops the test. Off at every power-on", 0}, \
 {"Rec restart (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afr_mode, AFHM, 3, 0,0,0,0, afsh_changed, 0, "Test build. Continuous AF while recording: how long the picture must stay less sharp before the camera starts a new focus search. Stock is about 4 seconds, Sooner 60 % of that, Soonest 40 %. RAM only. Stock at every power-on", 0}, \
 {"AF steadiness (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afs_mode, AFSM, 3, 0,0,0,0, afsh_changed, 0, "Test build. Video continuous AF: size of the small back and forth focus movement. Half-way: 3/4 of stock. Smaller: half. RAM only. Stock at every power-on", 0}, \
 {"AF Near pick (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afp_mode, AFPM, 3, 0,0,0,0, afpm_changed, 0, "Test build. While AF Near acts: NOVA picks the nearest subject that two or more AF areas agree on. Log only: the camera's pick stays, both picks go into the AF log. Off: the camera's pick stays, no log. On at every power-on", 0},
#else
#define AFL_FOCUS_DEFS
#define AFL_FOCUS_ITEMS
#endif
