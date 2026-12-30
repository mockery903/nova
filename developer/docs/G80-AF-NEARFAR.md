# G80: AF Near Shift / AF Far Shift, desk study (30 Dec 2026)

Request: GitHub issue #10. The G9 firmware 2.0 has AF Near Shift / AF Far Shift: a button press makes the camera's own AF
pick the subject nearer or farther than the current focus plane, stopping at the first one.

Method: static analysis only. Sources were program.plaintext.bin (base 0x20000), the GX80 v1.2 image used for twins, the
earlier AF notes (G80-STATUS AF row) and the 23 Dec scratch reports (pulse, rack, AF engine). No camera, USB, card,
commit or push was used.

Names used below:

- S = 0x1df5840: AF engine struct.
- G = 0x20babbc: lens/AF glue struct.
- R(i) = 0x1df6040 + i * 0x188: per-area record. There are 74 records, i = 0..73: 0..48 are the 7x7 grid and 49..73 a
  second 5x5 set. Index arithmetic is `i + 16i + 32i` then `<< 3`. The table ends exactly at 0x1dfd190, the next known
  variable (area mode): 0x1df6040 + 74 * 0x188 = 0x1dfd190.
- L = 0x1dfd2a0: candidate list.

## 1. Verdict

**Maybe, leaning feasible. About 60 % confidence for stills AFS, 35 % for video and AFC.**

- The G80 AF already decides its target in one small, hookable function that compares per-area focus positions. It already
  holds a "farthest subject" mode, switched by one RAM flag bit.
- It also builds a per-area DFD depth estimate in lens-position units at every AF start. NOVA can read that estimate
  inside the AF task.
- A G9-style "next subject nearer or farther than now" needs code hooks, about 7 call-site patches.
- Not proven yet:
  - which end of the lens scale is near;
  - whether an AFS scan reaches the other subject;
  - how to restart AF from a Fn press while the shutter is held half-way.

## 2. Findings

### 2.1 PROVEN (static evidence)

**F1. Area picker = 0x27fb32. This is where the multi-area AF chooses its target area.** GX80 twin: 0x2724b2, with the same
code and a record stride of 0x184.

- L+0 = candidate count, L+0x10+k = area index of candidate k, L+0x5a+2k = u16 score. Every score starts at 0x400.
- With one candidate: S+0x44 = that candidate. With more, it runs four scoring passes:
  `bl 0x27f832; bl 0x27f758; bl 0x27f692; bl 0x27f3b4` (0x27fb68..0x27fb74).
- Final loop, 0x27fb80..0x27fbe2:
  - A candidate counts only if `R(i)+0 == 1` and `bl 0x27541a(i)` returns non-zero (area enabled).
  - Its value is score + 100. Face mode ([0x1dfd190+0x48] == 1 and R+0x3e > 1) uses 100 + score/4.
  - The largest value wins. A tie goes to the later candidate.
  - The winner is written to **S+0x44 (0x1df5884)**.
- Callers: 0x280102 and 0x28025e, both inside 0x27fbe6.

**F2. The near/far rule is in pass 0x27f3b4. It works on per-area peak lens positions R(i)+6 (s16).**

- `ldrb r0,[S+0x211]; cmp r0,#2` (0x27f428):
  - If S+0x211 == 2, the start value is 0x7fff and the pass tracks the **minimum** R+6 (0x27f45c loop).
  - Otherwise the start value is 0x8000 and it tracks the **maximum** (0x27f4aa loop).
- Candidates whose score is at least the u16 at 0x50b8e (stock 768) give the best and second-best extreme.
  - The second best is used when there are 3 or more candidates and the area mode is 0x4000, 0x4004 or 0x4005.
- That extreme becomes the reference position. Each candidate is then re-scored by its distance from the reference, with
  a piecewise-linear curve from the 0x50aee+0x76..0xa0 constants (0x27f55e..).
- A second term pulls toward S+0x6de, the previous position. It runs in tracking mode ([0x1dfd190] & ~0x4000 == 1) when
  G+0x6c4 bit 8 is set.
- So the stock multi-area AF prefers the extreme subject, and S+0x211 decides which extreme.

**F3. R(i)+6 is the contrast peak of area i, interpolated in lens units. It is set at the first peak of each AF run and
may be refined after that.**

- The AF-start clear (0x27e4ea..0x27e50e) sets R+6 = R+8 = 0x8000, R+0 = 0.
- The per-area peak detector is 0x2803ac. Its push {r4-r8, sb, sl, lr} matches the pop at 0x280684. It is called
  from the same 5 places as 0x27fbe6.
- When R+6 == 0x8000 (`cmn r0,#0x8000` at 0x28062e) it:
  - calls the interpolation 0x27753a(R+0x14 / +0x78 / +0xdc), choosing the band by R+0xb;
  - then copies `ldrh r0,[r6,#0x26]; strh r0,[r4,#6]` (0x28066a..0x28066e).
- The same copy can run again when R+0xa != 1 and R+0xb == 1, or when [0x1dfd190+0x48] == 0 (0x280634..0x280646).
  That is why F3 says "may be refined".
- 0x27753a ends with `strh r1,[r0,#0x26]` (0x2776a4), after a chain of mul/sdiv steps (interpolation).
- 0x27fbe6 classifies every area each step from R+4: 1 = peaked, 2 and 3 = other states. It adds peaked areas to the L
  list (0x280016..0x28003e).
- It calls the picker only when the summed weight of peaked grid areas (r8) is at least the u16 at 0x50ada (stock 256). The
  gate is `cmp r5,r8; bhi 0x2801a8` at 0x2800fe.
- After the pick it copies the target:
  - S+0x4a = R(S+0x44)+6;
  - S+0x6f0 = R+0x164;
  - S+0x6f4 = R+0x168 (0x280106..0x28012e).
- Per-area weights come from the tables at 0x487678..0x488200, chosen by area mode 0x1dfd190 (0x27fc3c..). There are 74
  u16 weights; 0x100 means full weight.

**F4. S+0x211 is set at every AF start by 0x2779d0, from a flag word in RAM.**

- Default 0. A list of G+0xb44 codes sets 1 or 2, for example 2 for 0x06, 0x08, 0x38, 0x39, 0x3a, 0x51, 0x53, 0x54, 0x5b,
  0x5c and 0x64. Movie (G+0x588 == 5) gives 0.
- Then the halfword at **[S+0x730]** overrides it (0x277a3a..0x277a5c):
  - bit 10 (0x400) set gives 1;
  - otherwise bit 11 (0x800) set gives 2.
- S+0x730 is set once to **0x50a60** (0x27cc1a..0x27cc1e: `ldr r1,=0x50a74; subs r1,#0x14; str r1,[r2,#0x730]`).
  - 0x50a60 is in the AF parameter block of the program image, the same block as the video AF speed table 0x50aa0. NOVA
    already writes that table in RAM.
  - Stock value: 0x0200 in both the image and the g80_ram.bin dump.
- So writing 0x0a00 to 0x50a60 should force mode 2, the farthest-subject reference, at every multi-area AF start that
  goes through 0x2779d0. That is data-only, RAM-only, and reverts at power-off.
- Other users of the same word: 13 more loads of [S+0x730]. They test only these bits:
  - 0xfc884: bit 5;
  - 0x16c96a: bit 9;
  - 0x27543a: bit 3;
  - 0x278bc8: bit 7;
  - 0x27c7de: bit 6;
  - 0x27cb46 / 0x27cb66: bits 15 and 14;
  - 0x27cb92: bit 12;
  - 0x281bc4 / 0x281f6c: bit 8;
  - 0x281e9e / 0x2832d4: bit 4;
  - 0x282bbc: bit 13.
- Only 0x277a3c reads bits 10 and 11, so the 0x0a00 write changes nothing else.
- Second writer: 0x27f06c (`strb.w r8,[r4,#0x211]` with r8 = 0 from 0x27ee78, inside the search start 0x27edb0). It sets
  S+0x211 = 0 on one search-start branch without calling 0x2779d0. On that branch the bit-11 lever has no effect.
- Mode 1 or 2 also changes how the scan starts: at 0xfc48e, S+0x211 != 0 sets the drive state S+0x6cd to r7 (value not
  traced) with target S+0x24, and S+0x24 = S+0xc = lens limit 0 (0x27f082). Both modes 1 and 2 do this, so the branch
  does not show which end is near.

**F5. A per-area DFD depth map in lens units exists. 0x27e700 builds it at each AF start.**

- Inputs: a DFD result buffer **0x1f6c9ec** and its request info 0x1f6c99c.
  - The result is copied in by 0x152a84 (`memcpy(0x1f6c9ec, msg+4, 0x1444)`).
  - G+0x29c (0x20bae58) is set to the request id. 0x27e700 recomputes only when its argument equals G+0x29c (0x27e70e).
- Callers and request types:
  - 0x27f220 (type 1, AF start in 0x27edb0);
  - 0x281066 (2), 0x2825f8 (4);
  - the CAF monitor sequences 0x167fb8 (3), 0x16b470 (5), 0x16a5ee (6), 0x16937e (7), 0x168334 (1).
- For every area (count S+0x48), it builds a 16-bin histogram of the depth bytes (`>>4`) of the grid cells under the area.
  The cells come from R+0x15c / 0x15e / 0x15f, a 48-byte row stride, depth at +2, reliability at +0xd82, and a cell counts
  only if reliability <= 5. It keeps the most common bin and writes:
  - R+0x16e = depth (bin*1024);
  - R+0x170 / 0x172 = depth +/- margin;
  - R+0x174 = mean reliability (0xffff = invalid);
  - **R+0x176 = lens position for that depth**, R+0x178 / 0x17a = lens positions of the band edges (0x27e902..0x27e97c).
  - Invalid areas get position = G+0x192, the current lens position (0x27e980..0x27e998).
- Proof that R+0x176 is in lens units: it is compared directly with G+0x192, the lens position under AF.
  - 0x27ea8a..0x27ea98: |G+0x192 - R+0x176| <= 2 * unit(0x276878) means "close".
  - 0x27eab6..0x27eaee: the DFD jump target is S+0x754 = R+0x178 or R+0x17a, direction S+0x758 = 1 / 0xff.
- **Gate word: S+0x750 = 0x54c02 (set at 0x27cc4c).** Its bits enable the DFD jump per request type:
  - bit 8 = type 1 at AF start (`lsls r0,#0x17; bpl 0x27eb38` at 0x27eab2; when clear, the target is the current
    position, so there is no jump);
  - bit 9 = type 4 at 0x27ec6e, the post-search path, which uses S+0x44 directly;
  - bit 10 = the default path at 0x27ea30, CAF types 5 and 6;
  - bit 13 = type 2 at 0x27ec3e.
- Stock value: **0x67f7** in both the image and g80_ram.bin. Bits 8, 9, 10 and 13 are all set, so the stock AF-start DFD
  jump is on.
- The area whose DFD estimate drives that jump comes from **0x27e634**. It is called at 0x27ea0c, 0x27ea54, 0x27eb7e,
  0x27ec1a and 0x27ed54.
  - In Custom Multi (mode 1) it picks the enabled area closest in depth to the reference.
  - In all other modes it returns S+0x47, a fixed area set with the area layout by 0x278852.
  - So in 49-area mode the stock DFD jump uses one area only, and the contrast scan plus F1/F2 do the real choice.

**F6. Area-enabled predicate 0x27541a (GX80 twin 0x26866c).**

- In Custom Multi (0x1dfd190 & ~0x4000 == 1) it tests the bit of a 64-bit mask at L+8. Otherwise it returns `i < S+0x49`.
- AF start (0x27e578) resets the mask to all ones.
- In the weight loop of 0x27fbe6, the predicate is only consulted in mode 1: `cmp r0,#1; bne 0x27ff8e; bl 0x27541a` at
  0x27ff82..0x27ff88.

**F7. Where this code runs.**

- 0x27fbe6 and 0x2803ac are called from:
  - the search hill-climb 0x280cf2, which is run each frame by 0xfc254 in stills and in video;
  - the CAF monitor sequences 0x16770c / 0x16865e / 0x16905c, entered from the monitor dispatcher 0x16c2a8 (0x16c9d8,
    0x16c94a, 0x16c806).
- So the same picker serves AFS, AFC and video CAF.

### 2.2 GUESSED (consistent, not proven)

- **G1. Larger lens position = nearer.** Rack report: direction 1 = increasing toward 2035. The MF ring reads near 2035,
  infinity 0. The stock default rule takes the maximum (F2), which fits "49-area picks the nearest subject". Live test T1
  settles this. Every Near/Far rule below flips if it is wrong.
- **G2.** G+0xb44 is a scene or iA scene code, and mode 2 is used for landscape-type scenes.
- **G3. A normal AFS run scans only a short range around the DFD jump.** Then other subjects' R+6 stays 0x8000 (no peak).
  This is why the hook design below steers the DFD jump as well as the final pick.
- **G4.** DFD resolution is 16 depth bins per area, so subjects less than about one bin apart cannot be told apart.
  Low-texture areas have no valid DFD value.
- **G5.** The green in-focus boxes follow R+0xc bits set after the pick (0x28013a..0x280172), so the camera's own display
  should show the shifted area without NOVA drawing.

## 3. Proposed hook design (NOVA Fn functions "AF Near" / "AF Far")

All patches are 4-byte `bl` rewrites in DRAM code. NOVA's payload at 0x822000 is within bl range. The pattern is the same
as the rack-focus hook, with stale-patch restore on warm restart. Everything runs in the AF/lens task, so there are no
cross-task writes.

1. **Fn press (UI task).**
   - Latch P0 = (s16)[0x20bad4e], the lens position, and set `afnf_req = NEAR / FAR`.
   - If AF is not running, start an AF run with `p_key_inject(K_HALF)` (the g9_fnx `pulse()` pattern).
   - If the shutter is already held (AFS locked), hide the half press for 2 to 3 key scans, then pass it again, so the
     camera sees a new AF start. This uses the same key filter as injection.
2. **DFD steering. Replace `bl 0x27e634` at 0x27ea0c, 0x27ea54, 0x27eb7e, 0x27ec1a and 0x27ed54 with `bl nova_dfd_area`.**
   - Call the stock 0x27e634 first. If no request is armed, return its result.
   - Otherwise, for areas i < S+0x48 with R(i)+0x174 != 0xffff, take d = (s16)R(i)+0x176. With m = 2 * unit, where unit is
     the return value of 0x276878 (the stock "close" threshold):
     - Near: candidates d > P0 + m; t = smallest such d.
     - Far: candidates d < P0 - m; t = largest such d.
   - The chosen group is the areas with |d - t| <= m. Store it as a 74-bit NOVA mask and return the group area with the best
     (lowest) R+0x174.
   - The stock code then jumps the lens toward that subject (S+0x754 / S+0x758) and the contrast scan starts there. This is
     what "stop at the first subject" means.
   - With no candidate, return the stock area and drop the request. Optionally show a short "No subject nearer" note.
3. **Final pick. Replace `bl 0x27fb32` at 0x280102 and 0x28025e with `bl nova_pick`.**
   - Call the stock picker first. If armed, re-pick S+0x44 among L candidates with R+0 == 1, R+6 != 0x8000 and R+6 beyond
     P0 +/- m in the request direction.
   - Prefer areas in the NOVA mask. Take the one nearest P0 on that side (smallest R+6 for Near, largest for Far, under G1).
   - With no candidate, keep the stock pick.
   - The stock code then copies R(S+0x44)+6 to S+0x4a and drives there.
   - Note: if the peaked weight is below 0x50ada, the stock code does not call the picker in that step. The scan simply
     continues, and nothing is needed.
4. **Optional, only if test T4 shows the scan stopping on the old subject. Weight filter.**
   - Patch 0x27ff84 (`bne 0x27ff8e`, bytes 03 d1) to a NOP.
   - Point the bl at 0x27ff88 to a NOVA predicate. It returns the stock 0x27541a result when idle and the NOVA mask when
     armed.
   - Then the stop rule counts only the chosen areas.
5. **End of a shift.**
   - AFS: the request stays armed until the half press or AF-ON ends, so the locked run keeps the chosen subject. Then it is
     cleared.
   - AFC: keep the mask while the half press or AF-ON is held, so later re-searches stay on the chosen group. Clear on
     release or on the next Near/Far press, which latches a new P0.
   - Video: the hooks are on the same functions (F7). Whether a refocus can be forced while recording, and how CAF monitor
     requests (types 3, 5, 6, 7) behave, is phase 3 and untested.
6. **Cheaper partial alternative ("AF Far" = farthest subject, no hook).**
   - While a NOVA Fn is held, set bit 11 of 0x50a60. Clear it on release.
   - The next multi-area AF picks the farthest valid subject, scanning from a lens end. That is slower, and it is not
     "next farther than now".
   - There is no matching data-only "Near": the default is already nearest-first.

## 4. Cheapest live tests

Read-only first. Take single USB snapshots after the action, not a long sampler, because the link drops on long samplers.
Read wide blocks in chunks.

- **T1 (read-only): lens scale direction.**
  - MF. Focus on the closest distance and read 0x20bb0a2 (G+0x4e6), 0x20bad4e (G+0x192), 0x1df584c and 0x1df584e. Then
    focus at infinity and read again.
  - Pass: the near value is larger (confirms G1).
- **T2 (read-only): a stock 49-area AFS lock on a scene with a near and a far subject.** Half press until the green boxes
  show, keep holding, and read:
  - S+0x44 0x1df5884, S+0x47 0x1df5887, S+0x48 0x1df5888, S+0x49 0x1df5889, S+0x4a 0x1df588a (u16), S+0x211 0x1df5a51;
  - S+0x730 0x1df5f70 (expect 0x00050a60), the halfword at 0x50a60 (expect 0x0200);
  - S+0x754 / 0x756 0x1df5f94 / 0x1df5f96, S+0x758 0x1df5f98;
  - 0x1dfd190 (area mode), G+0x29c 0x20bae58, 0x20bad4e;
  - L 0x1dfd2a0..0x1dfd300;
  - records 0x1df6040..0x1dfd190 (29 008 B). For each i: +0 state, +6 peak, +0x174 reliability, +0x176 DFD position.
  - Also read the DFD gate word 0x54c02 (expect 0x67f7).
  - Pass:
    - after lock, 0x20bb0a2 (G+0x4e6, true lens position) is about equal to S+0x4a. That proves S+0x4a is the drive target;
    - R(S+0x44)+6 is the largest valid R+6, or the smallest if S+0x211 == 2;
    - textured areas have R+0x174 != 0xffff;
    - near and far areas hold clearly different R+0x176;
    - check whether the far areas also have a peak (R+6 != 0x8000). This answers G3.
  - Repeat with the far subject only, to see R+0x176 move.
- **T3 (RAM write, needs owner approval first): data-only "farthest" switch.**
  - Halfword write 0x50a60 = 0x0a00, then repeat the T2 scene.
  - Expect: S+0x211 = 2, the lens runs to an end first, focus lands on the far subject, and S+0x44 is a far area.
  - Restore with 0x50a60 = 0x0200, or by a power cycle.
  - This proves that the F2/F4 lever controls the real target.
- **T4 (test build, owner approval): log-only build.**
  - nova_dfd_area and nova_pick call stock and change nothing. They log P0, the 49 values of R+0x176 / R+0x174 / R+6 / R+0,
    S+0x44 and what Near/Far would have chosen, into a RAM ring that is read over USB.
  - Then an active build with Near/Far on Fn.

## 5. Estimate and risks

Hours:

| Phase | Work | Estimate |
|---|---|---|
| T1 to T3 | Live tests, with owner | 0.5 h prep and 1 short session |
| T4 | Log-only build (5 + 2 call-site hooks, ring buffer, USB reader) | 4 to 6 h and 1 session |
| Active stills AFS/AFC | Selection logic, Fn functions, key re-trigger, margins, "no subject" note, menu rows, cameras.md | 8 to 12 h and 2 to 3 sessions |
| Video CAF (optional) | | 6 to 10 h more, uncertain |

Total for stills: about 15 to 20 h of work and 3 to 5 camera sessions.

Risks:

- G3: if the AFS scan does not reach the other subject, the design depends on the DFD jump (step 2). DFD has only 16
  depth bins (G4), so close subjects merge, and low-texture scenes give no candidates.
- Restarting AF while the half press is held, by hiding the key for a few scans, is untested on the G80.
- The patches sit in hot AF code. A wrong patch breaks AF in all modes, so the stale-patch restore on warm restart is
  required. Lenses that use the alternative limits (G+0x634 == 1, G+0xd74 / 0xd76 at 0x277996) need a check.
- Face/eye detection (score path at 0x27fba4) and tracking mode (S+0x6de term) can fight the shift. The first version
  should support 49-area and Custom Multi only.
- GX80: twins exist for the picker (0x2724b2), the predicate (0x26866c) and the DFD builder (0x27129a). Its records are
  0x184 bytes. The other sites are not mapped and the GX80 would be untested (GX80 release drift).

## 6. Live results, read-only USB (30 Dec 2026)

Service-mode RAM reads only (opcode 0x5c), no writes. Snapshots taken
while AF was held with AF lock. Raw dumps kept outside the repo.

- **T1 lens scale: PASS.** MF at closest = 1563, at infinity = 584 (MF
  pos, AF pos and true pos agree). Larger value = nearer. S+0x0c / S+0x0e
  hold the lens limits (584 / 1563).
- **S+0x4a is the AF target: PASS.** lock1 lens 937 vs S+0x4a 939; lock2
  lens 688 vs S+0x4a 692.
- **Both subjects have a peak in one AFS run: PASS.** lock1 (near + far
  subject in frame, AFS 49-area): near areas R+6 ~873-944, far areas
  ~708-785. lock2 (background only): all peaks 672-732, matching the far
  cluster of lock1. So the data for a Near/Far pick exists after a normal
  stock run.
- **Stock pick follows the candidate score, not the nearest peak.** lock1
  chose area 0 (score 1016, the top score). lock2 chose area 50 (score
  971, tied top with area 1), while area 48 had the nearest peak (732)
  but score 0. A Near/Far hook must choose among candidates with a valid
  score, not among raw R+6 peaks.
- **DFD per-area map empty in AFS 49-area.** All R+0x174 = 0xffff, all
  R+0x176 equal S+0x754 (948 lock1, 850 lock2). The DFD "first jump"
  part of section 3 is not needed; peaks are enough.
- S+0x211 rule = 0 in all snapshots. Lever 0x50a60 = 0x200, DFD gate
  0x54c02 = 0x67f7 live, same as the image.

- **T3 lever write: PASS (owner-approved RAM write).** 0x50a60 set
  0x0200 -> 0x0a00 over USB (op 0x9c, readback OK), same framing as
  lock1. Owner saw the background sharp. Snapshot: S+0x211 rule = 2
  (was 0), chosen area 6 peak 711, S+0x4a 711, lens 707, while near areas
  still peaked ~927-932 (32 areas > 850). So bit 11 of the lever turns
  the stock pick into "farthest scored candidate", live, without a
  restart. Lever restored to 0x0200 after the test.

Consequence for section 3: AF Far can be a lever flip (0x0a00 while the
Fn is held or for one AF run), not a new picker. AF Near = stock (0x0200).
Open: whether the lever also changes AFC / tracking / video AF, and the
safest moment to flip it (before half-press vs during).

## 7. Live: small near subject (30 Dec 2026, read-only USB)

Owner noticed stock AF (= "AF Near") skips a small near hand but focuses
a hand that fills the frame. Snapshots, AFS 49-area, lever stock:

- hand_big (hand ~40 cm, fills frame, hand sharp): lens 1205, S+0x4a
  1209, 28 areas with peaks, all 1150-1250. No background peaks.
- hand_small (same distance, hand small, background sharp): lens 918,
  S+0x4a 920, peaks 650-935 only. No area has a peak near 1205.
- hand1 (hand very close, small): lens 920, peaks 689-931, none near.

So the AFS scan covers only part of the lens range: it climbs from where
the lens is and stops at the first good peak. The skipped hand is not in
the data at all, so no picker rule over R+6 peaks can choose it. A real
"AF Near" has to change where the scan starts or how far it runs (for
example start from the near end), not which area it picks. Not studied
yet.
