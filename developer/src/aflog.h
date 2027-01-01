/* aflog.h -- G80 AF test build (XCF=-DAF_LOG=1): menu rows of the tests in aflog.c. Not in gen/mkstrings.py:
 * test texts are not translated. Empty in every other build. */
#pragma once
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
extern int afp_mode, afp_gate, afst_trig, afst_full, step_preview; void afp_apply(void);
#define AFL_FOCUS_DEFS static const char *const AFPM[] = {"Off", "Log only", "On"}; static void afpm_changed(item *it) { (void)it; afp_apply(); } static const char *const AFTM[] = {"Off", "62c", "628 + 62c", "62c + state"}; static const char *const AFSP[] = {"Both", "Last direction", "Off"};
#define AFL_FOCUS_ITEMS {"Step preview", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &step_preview, AFSP, 3, 0,0,0,0, 0, 0, "Test build. After focusing with AF Near or AF Far a square marks the next subject nearer and the next subject farther. Last direction shows only the side of the AF button used last. The squares turn grey after 3 seconds or when the camera pans. Both at every power-on", 0}, \
 {"AF step trigger (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afst_trig, AFTM, 4, 0,0,0,0, 0, 0, "Test build. With the shutter half-pressed and focus done: a tap on AF Near focuses one subject nearer, a tap on AF Far one subject farther. Without half-press a single tap marks the square for the next half-press. The three settings start the new focus run in different ways. Off at every power-on", 0}, \
 {"AF step full scan (test)", IT_TOGGLE, 0, IC_CENTER_FOCUS_STRONG, &afst_full, 0,0, 0,0,0,0, 0, 0, "Test build. During a step the lens scans its whole range before a subject is chosen (value 256 becomes 32767). Off at every power-on", 0}, \
 {"AF Near pick (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afp_mode, AFPM, 3, 0,0,0,0, afpm_changed, 0, "Test build. While AF Near acts: NOVA picks the nearest subject that two or more AF areas agree on. Log only: the camera's pick stays, both picks go into the AF log. Off: the camera's pick stays, no log. On at every power-on", 0},
#else
#define AFL_FOCUS_DEFS
#define AFL_FOCUS_ITEMS
#endif
