/* aflog.h -- G80 AF test build (XCF=-DAF_LOG=1): menu row and Fn name of the tests in aflog.c. Not in gen/mkstrings.py:
 * test texts are not translated. Empty in every other build. */
#pragma once
#include "plat.h"
#if AF_LOG && defined(NOVA_G80)
#define G9P_FN_AFNEAR 0x7fc             /* NOVA Fn "AF Near (test)" (aflog.c afn_*) */
#define AFL_FN_NAME , "AF Near (test)"
extern int afs_mode, afc_on; void afs_apply(void);
#define AFL_NEAR_TXT "Near"
#define AFL_FOCUS_DEFS static const char *const AFSM[] = {"Stock", "Smaller steps", "Search later", "Both"}; static void afsm_changed(item *it) { (void)it; afs_apply(); }
#define AFL_FOCUS_ITEMS {"AF steadiness (test)", IT_CHOICE, 0, IC_CENTER_FOCUS_STRONG, &afs_mode, AFSM, 4, 0,0,0,0, afsm_changed, 0, "Test build. Video AF monitor values (block B), RAM only, back to Stock at every power-on. Smaller steps: the wobble step is halved. Search later: the blur count that starts a search is doubled. Acts from the next refocus", 0}, \
 {"AF speed cycle (test)", IT_TOGGLE, 0, IC_CENTER_FOCUS_STRONG, &afc_on, 0,0, 0,0,0,0, 0, 0, "Test build. While On, AF speed (video) steps Stock, Slow, Slowest, Stock after each focus search, so one clip holds all three. Off at every power-on. Off puts your own AF speed (video) back", 0},
#else
#define AFL_FN_NAME
#define AFL_FOCUS_DEFS
#define AFL_FOCUS_ITEMS
#define AFL_NEAR_TXT ""
#endif
