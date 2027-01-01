/* aflog.h -- G80 AF test build (XCF=-DAF_LOG=1): menu rows of the tests in aflog.c. Not in gen/mkstrings.py:
 * test texts are not translated. Empty in every other build. */
#pragma once
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
extern int afp_mode, afp_gate, ft_on, ftg_on; void afp_apply(void);
void big_say(const char *w, u32 bg);   /* big words on a colour band, readable from 1 m (aflog.c); NULL hides */
#define AFL_FOCUS_DEFS static const char *const AFPM[] = {"Off", "Log only", "On"}; static void afpm_changed(item *it) { (void)it; afp_apply(); } static const char *const AFQM[] = {"Off", "On"}; static const char *const AFTM[] = {"Off", "On", "On + jump"};
#define AFL_FOCUS_ITEMS {"Face trigger (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &ft_on, AFTM, 3, 0,0,0,0, 0, 0, "Test build. While recording with Continuous AF: when the face comes nearer, the camera's focus search toward it starts at once. When it moves away, NOVA moves the lens toward the position computed from the eye distance, and once more if it is still far off when the face is still. On + jump: also that second move after a face came nearer. Off at every power-on", 0}, \
 {"Guided face trigger", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &ftg_on, AFQM, 2, 0,0,0,0, 0, 0, "Test build. Six clips of about 25 s: Face trigger Off, On, On + jump, then the same three again. Close the menu and follow the big words. One AF log file a clip", 0}, \
 {"AF Near pick (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afp_mode, AFPM, 3, 0,0,0,0, afpm_changed, 0, "Test build. While AF Near acts: NOVA picks the nearest subject that two or more AF areas agree on. Log only: the camera's pick stays, both picks go into the AF log. Off: the camera's pick stays, no log. On at every power-on", 0},
#else
#define AFL_FOCUS_DEFS
#define AFL_FOCUS_ITEMS
#endif
