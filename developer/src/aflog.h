/* aflog.h -- G80 AF test build (XCF=-DAF_LOG=1): menu row and Fn name of the tests in aflog.c. Not in gen/mkstrings.py:
 * test texts are not translated. Empty in every other build. */
#pragma once
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
#define G9P_FN_AFNEAR 0x7fc             /* NOVA Fn "AF Near (test)" (aflog.c afn_*) */
#define AFL_FN_NAME , "AF Near (test)"
extern int afs_mode, afp_mode, afp_gate; void afs_apply(void); void afp_apply(void);
#define AFL_NEAR_TXT "Near"
#define AFL_FOCUS_DEFS static const char *const AFSM[] = {"Stock", "Smaller steps", "Search later", "Both"}; static void afsm_changed(item *it) { (void)it; afs_apply(); } static const char *const AFPM[] = {"Off", "Log only", "On"}; static void afpm_changed(item *it) { (void)it; afp_apply(); }
#define AFL_FOCUS_ITEMS {"AF steadiness (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afs_mode, AFSM, 4, 0,0,0,0, afsm_changed, 0, "Test build. Video AF monitor values (block B), RAM only, back to Stock at every power-on. Smaller steps: the wobble step is halved. Search later: the blur count that starts a search is doubled. Acts from the next refocus", 0}, \
 {"AF Near pick (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afp_mode, AFPM, 3, 0,0,0,0, afpm_changed, 0, "Test build. While AF Near (test) is held: NOVA picks the nearest subject that two or more AF areas agree on. Log only: the camera's pick stays, both picks go into the AF log. Off at every power-on", 0}, \
 {"AF Near score gate (test)", IT_TOGGLE, 0, IC_CENTER_FOCUS_STRONG, &afp_gate, 0,0, 0,0,0,0, afpm_changed, 0, "Test build. Lets weak AF areas count as the nearest subject in the camera's own pick (value 768 becomes 0). Off at every power-on", 0},
#else
#define AFL_FN_NAME
#define AFL_FOCUS_DEFS
#define AFL_FOCUS_ITEMS
#define AFL_NEAR_TXT ""
#endif
