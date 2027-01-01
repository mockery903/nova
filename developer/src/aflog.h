/* aflog.h -- G80 AF test build (XCF=-DAF_LOG=1): menu rows of the tests in aflog.c. Not in gen/mkstrings.py:
 * test texts are not translated. Empty in every other build. */
#pragma once
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
extern int afp_mode, afp_gate, ft_on, ftg_on; void afp_apply(void);
void big_say(const char *w, u32 bg);   /* big words on a colour band, readable from 1 m (aflog.c); NULL hides */
#define AFL_FOCUS_DEFS static const char *const AFPM[] = {"Off", "Log only", "On"}; static void afpm_changed(item *it) { (void)it; afp_apply(); } static const char *const AFQM[] = {"Off", "On"}; static const char *const AFHM[] = {"Off", "Hold", "Hold + follow"};
#define AFL_FOCUS_ITEMS {"Face AF (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &ft_on, AFHM, 3, 0,0,0,0, 0, 0, "Test build. While recording with Continuous AF. Hold: while the face stays still, turns its head or is lost for a moment, NOVA keeps the camera from starting a needless focus search. When the face comes nearer or moves away, the camera focuses as usual. Hold + follow: NOVA also moves the lens in small steps with the change of the eye distance, and the camera's own AF finishes the focus. Off at every power-on", 0}, \
 {"Guided face AF", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &ftg_on, AFQM, 2, 0,0,0,0, 0, 0, "Test build. Three clips of about 41 s: Face AF Off, Hold, Hold + follow. Close the menu and follow the big words. One AF log file a clip", 0}, \
 {"AF Near pick (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afp_mode, AFPM, 3, 0,0,0,0, afpm_changed, 0, "Test build. While AF Near acts: NOVA picks the nearest subject that two or more AF areas agree on. Log only: the camera's pick stays, both picks go into the AF log. Off: the camera's pick stays, no log. On at every power-on", 0},
#else
#define AFL_FOCUS_DEFS
#define AFL_FOCUS_ITEMS
#endif
