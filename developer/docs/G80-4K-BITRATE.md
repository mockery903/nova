# G80 1.6: a safe path to 4K / open gate long-GOP bitrate above 96 Mbps

Date: 29 Dec 2026. Desk only: no camera, no card, repo untouched.
Tags: [disasm] = read in capstone, [decompile] = Ghidra (prior g8_rc.txt, re-checked against disasm), [emulation] = unicorn on the
G80 program + .data image, [dump] = live RAM dump `g80emu_dumps/g80_live_1d00000.bin`, [inference] = reasoned.

## 0. Headline

1. **w17 is not a "bitrate class". It is the number of horizontal stripes (parallel encoder partitions) the picture is cut into.**
   The 48 Mbps clamp is "48 Mbps per stripe". 4K / open gate / FHD-200M entries are 2 stripes; all others 1. [disasm, high]
2. w17 = 3 or 4 (what GX80 `br_apply` wrote for 125/150/200 M) feeds the encoder a stripe count with no or zero stripe
   records and skips the second-stripe buffer set. That fully explains "recordings stop before they start". [disasm, high
   for the mechanism; the exact hardware reaction is inference]
3. **Lever that keeps w17 = 2: the clamp constant itself**, a single literal word in program RAM at **0x1f4ee8 = 48,000,000**,
   read by one instruction only (0x1f4bcc). Raise it to 75,000,000 and the clamp becomes min(150 M, w15). At speed% = 100
   stock entries are unaffected (every stock long-GOP entry has w15 <= 48 M x w17). **Exception: VFR recordings with
   speed% < 100** are capped below w15 today (e.g. 50 % -> 48 M on a 2-stripe entry), so a raised literal lifts their
   bitrate too. NOVA should set the literal only while a 4K/OG quality with VFR off is selected, and restore it otherwise.
   [disasm + table dump, high]
4. speed% is **not** a usable lever: it is recomputed by the caller for every recording (normally exactly 100), and any value
   other than 100 switches on the VFR rate-control rewrite. [disasm, high]
5. The GX80 "stuck until battery pull" state is **not** explained by anything that reads w17: every consumer writes only to
   RAM structures (slot pool in .bss, pb2 descriptor structs). No backup/EEPROM/settings write was found on these paths.
   But the GX80 power switch is a warm restart that keeps RAM (project b18 finding). So a stuck RAM state (slot pool,
   pb2 objects, codec) surviving the switch and clearing only on a battery pull fits the symptom. Candidates in section 4.
   [disasm for "no NV write on these paths"; the cause itself is open]

## 1. Every reader of entry w17 (+0x44) and of the slot copy (slot+0x8d8)

Access paths:
- The entry table 0x1d89cfc is reached only through 0x307246 (literal pool 0x307880.. is its switch). 0x307246 has exactly
  3 callers: 0x1f4b90 (in 0x1f4b84), 0x1f4c26 (0x1f4c0e), 0x1f4e92 (0x1f4e7a). [disasm: BL scan of the whole program]
- The slot pool is 5 x 0x900 at **0x1dc0b68** (.bss, past the end of .data 0x1dad220). It is reached only through 0x1f5074
  (lookup by id) and 0x1f5036 (allocate); all 0x1f5074 callers are inside 0x1f4af0..0x1f501c. [disasm]
- pb2 reaches the slot copy of the entry (slot+0x894) only through ARM wrapper **0xf79484** (-> 0x1f4b84, which also re-runs
  the clamp each time). Callers: 0xf5e26c, 0xf5e610, 0xf5f994, 0xf5fd38, 0xf663f0, 0xf667c8, 0xf919a8, 0xf919f8, 0xf926ac,
  plus 0xf79498 / 0xf794f4. [disasm: ARM BL scan of pb2]
- Live dump: slot 0 = {id 0x32, mode 0x1f}, slot+0x8d0 = 96,000,000, slot+0x8d8 = 2, slot+0x8fc = 100; id counter 0x1d8da00 = 51.
  So a slot is held in movie standby, not only while recording. [dump]

| # | Where | What it does with w17 | Tag |
|---|---|---|---|
| R1 | prog 0x1f4bd0 (clamp in 0x1f4b84) | target = min(48,000,000 (literal 0x1f4ee8) x w17 x slot+0x8fc / 100, w15) -> slot+0x8d0; peak slot+0x8a8 = w5 x target / w15. Only if w14 == 1, w4 != 1, mode not 0x53/54/73/74/82/83. | disasm |
| R2 | prog 0x1f4c0e, VFR branch only (slot+0x8fc != 100) | w17 == 1 -> table set 0x1d8dae4.. (if entry w8 == 0) or 0x1d8da04.. (w8 != 0); w17 != 1 -> set 0x1d8dba4..; rewrites rc copy +0xe4/+0xe8/+0xf0/+0xf4 (slot +0x138/13c/144/148) | decompile |
| R3 | pb2 **0xf663fc** (builder 0xf66300.., "RP" struct) | `ldrb w17 -> RP+0x68`; **if > 4 abort**. If == 2: copies stripe records (h@+0x48,h@+0x4c) and (h@+0x50,h@+0x54) = w18..w21 to RP+0x6a.. (+0x70..). If == 4: four records (w18..w25). If 1 or 3: only record 0, zeroed. | disasm |
| R4 | pb2 **0xf919b4** (fn 0xf9199c) | byte table pb2 0x1054090 = {1:0, 2:1, 3:0, 4:1} (identical in GX80 at 0x105df80). Called at 0xf92640: non-zero -> second buffer-set call (vtable+0x5c, desc+0x20/+0x38/+0x50). Called at 0xf927ec: desc+0x184 = 2 or 0. | disasm |
| R5 | pb2 **0xf91a04** (fn 0xf919e0, called 0xf92a24) | w17 <= 2 -> mode-dependent (RP+0x18c in 4/5/6, RP+0xc0) sets obj+0xf4 = 1 and returns 1 or 2; w17 > 2 -> returns 1, no flag. Result -> second descriptor +8. Meaning unknown. | disasm |
| R6 | pb2 0xf92800 (encoder descriptor builder 0xf92578..) | copies RP+0x68 (the w17 byte) to desc+0x188 and that many 6-byte stripe records RP+0x6a.. to desc+0x18a.. | disasm |

What the stripe words are (entries with w17 = 2) [table dump]:
- 4K 4096 (e7): w18..w21 = 68, 0, 67, 17408. 4096/16 = 256 MB per row; 68 rows x 256 = 17408. So the stripes are
  "68 MB rows from MB 0" and "68 rows from MB 17408" (the 67 is a count-minus-one or similar).
- 4K 3840: 68 rows x 240 = 16320. 3:2 OG: 73 x 219 = 15987. 4:3 OG: 78 x 208 = 16224. 1:1: 90 x 180 = 16200.
  FHD 200M ALL-I: 34 x 120 = 4080. 720p 10M: 23/22, 1840.
- Every w17 = 1 entry has w20 = w21 = 0. No entry anywhere uses w17 = 3 or 4; w22..w25 are 0 in all 4K entries.

Why this explains the GX80 b18 stop (125 M -> tg 120 M -> w17 = ceil(120/48) = 3) [disasm + inference]:
- R3 stores 3 as the stripe count but writes only record 0 (zeroed); records 1-2 stay whatever RP held before.
- R4 returns 0 for 3: the second stripe's buffer set is not requested, desc+0x184 = 0.
- R6 hands the hardware a 3-stripe descriptor with a zero first stripe and stale others.
- 150 M (tg 144 M) is also w17 = 3; 200 M (tg 192 M) gives w17 = 4 -> four records, two of them all-zero (w22..w25 = 0).

Also confirmed: single-stripe ALL-I runs 96 M (entries 117-121: w14 = 0, w17 = 1, w15 = 96 M) and 2-stripe ALL-I runs 192 M,
measured today at 194-198 Mbps. So 48 M/stripe is a long-GOP rule, not a CABAC/stripe throughput ceiling: long-GOP at
75 M/stripe stays under the 96 M/stripe the same stripes already sustain in ALL-I. [table + camera fact; ceiling = inference]

## 2. speed% (slot+0x8fc, default word 0x1d8d9fc)

Readers/writers [disasm]:
- 0x1d8d9fc is referenced by literals at 0x1f4ee4 and 0x1f50a4 only. 0x1f4af6 copies it (100) into slot+0x8fc when a slot is
  made; 0x1f5054 uses 0x1d8d9fc+4 = **0x1d8da00 as the slot id counter**; 0x1f4d96..0x1f4dbc / 0x1f4d64..0x1f4e26 use
  0x1d8d9fc+8.. and 0x1d8dba4-0xc0.. as (fps x100, value) interpolation tables (interpolator 0x1f4b4e).
- slot+0x8fc is read only at 0x1f4bd6 (R1) and 0x1f4cfe (R2); written at 0x1f4afc (default) and 0x1f502a (0x1f5018, setter).
- 0x1f5018 is called only through pb2 0xf79508, from 0xf525d0 / 0xf546b4, right after slot creation. Its argument is
  computed per recording by the callers (0xf52bb4, 0xf52d40, 0xf55d48, 0xf56024): speed = 100 x X / [p+0x4c], X = [p+0x48]
  (x2 when [p+0x3c] == 1); 0xf54fcc / 0xf54ff4 pass a literal 100. 0x1f5018 writes any non-zero value.

Consequences:
- Poking 0x1d8d9fc does nothing for a normal recording: the setter overwrites slot+0x8fc with the caller's 100. [disasm, high]
- Any speed% != 100 also turns on R2: rc +0xe4/+0xe8/+0xf0/+0xf4 are re-interpolated at fps x 100 x 100 / speed%, and the low
  bits are forced (| 0x17). For 150 % on 29.97p that evaluates the table at "19.98 fps". These look like fps-tuned RC
  parameters, so the stream would be rate-controlled as if it were a lower frame rate. [decompile; meaning = inference]
- I found no other consumer of slot+0x8fc (no audio, header or timing reader on this path). The VFR audio and header choices
  are made by the callers from their own state, not from this word. [disasm for "no other reader"; the caller side = inference]
- Verdict: **not viable**. It would need a hook on the caller's computed value, and it drags the VFR RC rewrite along.

## 3. Other levers

- **Clamp literal 0x1f4ee8** (recommended). It is the only reader (`ldr r1,[pc,#0x318]` at 0x1f4bcc); the other 26 copies of
  48,000,000 in the image are data tables (0x536f4c.., 0x7fee8c..), not this code. 48M x w17 uses a 32-bit `muls`: 75 M x 2 =
  150 M fits. [disasm]
  - Stock: 0x02dc6c00. New: 75,000,000 = **0x047868c0** (cap 150 M), or 72,000,000 = 0x044aa200 (cap 144 M).
  - Program code runs from RAM and NOVA already patches G80 program text (for example the camera-tested lens hook at
    0x275416 -> rack_tramp), so a plain p_poke32 works. The literal is read by a data load, so no I-cache step is needed.
    It is not in .data: restore it explicitly to 0x02dc6c00, and do not rely on a power-switch restart (section 4).
    [project evidence + disasm]
- **No stock entry has w14 == 1 with w17 >= 3.** Counts (w14, w17): (1,2) 62, (1,1) 29, (0,1) 19, (0,2) 12. [table dump]
- **Rate-control words scale linearly with the target in Panasonic's own tables.** ALL-I 192 M against 96 M: rc +0x1a0
  3,000,000 / 1,500,000, rc +0x1f8 48000 / 24000, r12 w0 206249 / 103124. 70 M: r12 68358 = 0.663 x 103124. The clamp scales
  these down (0x1f4c0e: +8, +0xc, +0x1a0, +0x1f8, +0x2f4, +0x2f8, +0x2fc; 0x1f4e7a: r12 w0, w1) by runtime / table w15.
  When w15 is raised and the literal lets it through, that ratio is 1, so **nothing is scaled up automatically**: NOVA must
  scale +0x1a0, +0x1f8 and r12 w0/w1 itself, as feat.c did. [emulation + decompile]
- Buffer w0: 4K 30p entry 9 = 0x2600000 (39.8 MB), so about 2.1 s at 150 M against 3.3 s at 96 M. The 200 M ALL-I entries use
  0x3900000..0x4200000. Keep it stock first. Raise it (e.g. 0x3f00000) only if clips stop after some seconds with "card
  speed". Whether a larger w0 can be allocated is unproven. [table; risk = inference]
- Level: w10 = 0x33 (5.1) allows 150 M (High 5.1 max 240 M VCL). [standard]

Addresses (G80 1.6; entry base = 0x1d89cfc + i x 0x68; w5 = +0x14, w15 = +0x3c, w17 = +0x44):

| Entry (mode) | What | w5 | w15 | w17 (read only, must be 2) | rc rec | rc +0x1a0 / +0x1f8 | r12 w0 / w1 |
|---|---|---|---|---|---|---|---|
| 9 (0x1b) | 4K 29.97p 16:9 | 0x1d8a0b8 | 0x1d8a0e0 | 0x1d8a0e8 | 0x1d4e53c | 0x1d4e6dc / 0x1d4e734 | 0x1d80aa0 / 0x1d80aa4 |
| 10 (0x1c) | 4K 25p | 0x1d8a120 | 0x1d8a148 | 0x1d8a150 | 0x1d4e8b4 | 0x1d4ea54 / 0x1d4eaac | 0x1d80aac / 0x1d80ab0 |
| 13 (0x1f) | 4:3 OG 29.97p (78-row stripes) | 0x1d8a258 | 0x1d8a280 | 0x1d8a288 | 0x1d4f31c | 0x1d4f4bc / 0x1d4f514 | 0x1d80ad0 / 0x1d80ad4 |
| 14 (0x20) | 4:3 OG 25p | 0x1d8a2c0 | 0x1d8a2e8 | 0x1d8a2f0 | 0x1d4f694 | 0x1d4f834 / 0x1d4f88c | 0x1d80adc / 0x1d80ae0 |
| 21 (0x29) | 4:3 24.00p (OG 24) | 0x1d8a598 | 0x1d8a5c0 | 0x1d8a5c8 | 0x1d50edc | 0x1d5107c / 0x1d510d4 | 0x1d80b30 / 0x1d80b34 |
| 26 (0x2e) | 4:3 23.976p (OG) | 0x1d8a7a0 | 0x1d8a7c8 | 0x1d8a7d0 | 0x1d52034 | 0x1d521d4 / 0x1d5222c | 0x1d80b6c / 0x1d80b70 |

Stock values: w5 100,000,000; w15 96,000,000; rc +0x1a0 1,500,000; +0x1f8 23760; r12 103124 / 92812 (all rows above). Scaled:
- x1.25 (120 M): 1,875,000; 29700; 128905 / 116015.
- x1.5 (144 M): 2,250,000; 35640; 154686 / 139218.

The live dump's held slot was mode 0x1f (entry 13). The rows for OG 30p and 25p (13 and 14) are inferred from the mode list.
Confirm on the camera by reading slot+4 (0x1dc0b6c + k x 0x900) in open-gate standby.

## 4. Card / write watchdog, and what could survive a power-switch restart

- None of R1-R6 is a card-speed or SD-class check, and none writes outside RAM structs (slot pool .bss 0x1dc0b68, RP struct,
  encoder descriptor). R5's obj+0xf4 flag is the only "flag" and lives in the same RAM object. [disasm]
- I did **not** find a bitrate-keyed "recording stopped" watchdog. The camera's card-speed stop is presumably the stream
  buffer (w0) overflow path, which is not keyed on w17. That is not traced. [open]
- **Is the power switch a cold boot?** Not on the GX80, by the project's own b18 finding (the same build as the bitrate
  failure). test/boot/emu_warm.py and fw.c:1047 say "power switch: RAM kept, ... every patch still in the firmware image";
  fwdisp.c and unhook.h exist to undo stale patches after it. On the G80 the evidence is mixed:
  - fw.c:858 says "G80 RAM does not survive the power switch".
  - The 23 Dec USB test of the program-image table 0x50aa0 "reverts at power-off" (G80-STATUS AF row).
  - But fw.c:895 and disp.c:108 still guard G80 against "RAM kept over power-off".
  Whether the warm path re-runs the scatter-load (the .data copy and the .bss zeroing of the slot pool) was not traced.
  [project docs; not disassembled]
- So on the GX80 a stuck RAM state outside the tables (slot pool, pb2 objects, codec block state) can plausibly have
  survived the power switch and been cleared only by the battery pull. That matches the symptom.
- Candidates for the GX80 persistent failure, none proven:
  a. **Slot leak.** 0x1f5036 refuses a 6th slot (returns -2). 0xf79640 stores that in the slot object (+0xc), and every
     later 0x1f5074 lookup fails, so every recording would stop at once. The slots live in .bss 0x1dc0b68 (not covered by
     NOVA's table restore). The only free is 0x1f4b10, reached from the slot-object destructor 0xf7952c, which is called
     only through vtable 0x104e8c8 (virtual delete). I did not check whether an aborted start reaches that delete.
     [disasm for the mechanism; the leak itself is inference]
  b. **The codec block left hung** by a bad stripe descriptor, if its reset or power is not cycled by the soft power switch
     (a dram_sleep module exists in the image, purpose not checked). [inference]
  c. Stale RP stripe records: these are rewritten for w17 = 2, so not a cause after restore. [disasm]
- **A cheap guard for the G80 experiments:** before and after every test, read the 5 slot headers at 0x1dc0b68 + k x 0x900
  (word 0 = id, word 1 = mode) plus +0x8d0 / +0x8d8 / +0x8fc. Baseline in standby is one live slot. More live slots after a
  failed recording = leak, so pull the battery.

## 5. Experiment order (one change at a time; poke only in standby, not recording; check stock first)

| Step | Change (G80 1.6) | Expect / pass | Risk |
|---|---|---|---|
| S0 | none. Log slot headers (section 4) and slot+0x8d0 / +0x8d8 in 4K and OG standby; record stock 4K 30p and OG 30p | +0x8d0 = 96 M, +0x8d8 = 2, one live slot | none |
| S1 | 0x1f4ee8: 0x02dc6c00 -> **0x047868c0** only | identical clips (min picks w15 everywhere); +0x8d0 still 96 M | very low |
| S2 | + one entry (e.g. 9 or 13): w15 -> 120,000,000 (0x07270e00), w5 -> 125,000,000 (0x07735940). w17 stays 2 (verify, never write), w0 stock | +0x8d0 = 120 M; clip records full length; bitrate may stay near 96 (RC words unscaled) | low |
| S3 | + that mode's rc +0x1a0 / +0x1f8 and r12 w0 / w1 x1.25 (values in section 3) | about 110-120 Mbps on a detailed scene; QP lower than S0; plays on PC; slots normal afterwards | low-medium |
| S4 | w15 144 M / w5 150 M, scale x1.5 | about 140 Mbps, 10+ s continuous, no card-speed stop | medium (I-frame peaks, buffer about 2 s) |
| S5 | only if S4 stops after some seconds: w0 -> 0x3f00000 | full length | medium (allocation unproven) |
| -- | **never**: w17 != 2 on a 2-stripe entry; speed% hooks | | high |

Rollback: always explicit.
- Restore every table word from the `.data` initialiser: stock = *(0x7b43ec + addr - 0x1d40000).
- Restore the literal 0x1f4ee8 to 0x02dc6c00.
- Do not count on the power switch to undo pokes (section 4). After a power-switch restart, read 0x1f4ee8 and the touched
  words once to learn whether this G80 kept them.
- The reset of last resort is a battery pull, also whenever more slots are live than at baseline after a failure.
- S1 check: also record one VFR clip below 100 % and confirm it is unchanged, or keep the literal at stock whenever VFR is
  selected.

Not verified: what the hardware does with a bad stripe descriptor, the semantics of R5, the r12 role in long-GOP, and the
GX80 persistence cause.

## 6. Camera results (G80 1.6, 29-30 Dec 2026)

Read this first. These results replace the expectations in sections 0-5.

### The limit: about 500 KB per frame

Recording hangs when the average frame would be larger than about 500 KB. The frame rate does not matter by itself: Mbps = KB per frame x frames per second x 8 / 1000.

| Mode | fps | Average frame | Result |
|---|---|---|---|
| FHD 60p ALL-I (Hidden quality) | 60 | ~400 KB | records ~194 Mbps |
| FHD 30p / 24p ALL-I (Hidden quality) | 30 / 24 | ~400 KB | ~99 / ~75 Mbps |
| 4K 30p and open gate 4:3 30p, 120 Mbps | 30 | ~500 KB | works: 109-118 Mbps, 2 min clip plays in camera |
| 4K 30p, 132 Mbps | 30 | ~550 KB | hangs at record start |
| 4K 30p, 144 / 150 Mbps (also with a x1.5 stream buffer) | 30 | ~600 KB | hangs at record start |
| open gate 4:3 24p, 120 Mbps | 24 | ~625 KB | hangs at record start |

- A hang leaves a 0-byte .mdt file and needs a battery pull. After a clean boot the camera is normal again: nothing persists.
- The cause of the limit is not known (a frame or stream buffer size is likely). No register for it has been found.
- Because of this limit the shipped row ("4K bitrate": Camera / 120 Mbps, commits d93960e and e444010) raises 30p only. 25p and 24p stay at the camera's ~96 Mbps.
- ALL-I modes skip the clamp at 0x1f4bcc, which is why FHD ALL-I reaches ~194 Mbps. The ALL-I "per-frame cap" in G80-STATUS.md (B1) was wrong: every ALL-I mode writes ~400 KB a frame.
- Measured stock and 120 Mbps (open gate 30p, same scene): 96 Mbps at mean QP 28.1, then 117-118 Mbps at QP 24.4-25.7.
- The G80 has no VFR mode, so the VFR check in section 5 does not apply.
- Never write w17. On the GX80 (b18) w17 = 3 stopped every recording until a battery pull.

### Quality test build, 30 Dec (g80/quality-test, 41b91d5)

Tripod, same scene, 5 s clips. Detail = mean squared Laplacian of decoded luma. QP = slice QP.

| Change | Result | Verdict |
|---|---|---|
| Sharpening gains +0x99a..+0x9ac = 0 (menu -5 still leaves 52 of 128) | detail 27.5 -> 13.7 (Sharpness 0 = 62.8), I-slice QP 9.4 -> 8.0, no halos | works: shipped as Detail "Soft" |
| Main NR +0x85c / +0x1462 = 0 (menu -5 = 1) | detail +1 % | no visible gain, dropped |
| Second NR +0x898 / +0x1474 = 0 (menu never changes it, stock 8) | detail +8 %, I-slice QP +1.1, no artefacts | works: part of Detail "Finest" |
| B-frame size word rc +0x2fc 14 -> 18 | 26 % of B frames above the old 321 KB cap (max 384 KB), B QP -0.45, detail +0.4 % | works, no visible gain, dropped |
| Deblocking offsets 0 (t760) | not exercised: the scene stayed below QP 25, where the change starts | untested |

- The hook edits a copy of the picture registers. A dump of the static array at 0x32c3f18 does not show the edits, but the clips do.

### Flat-8 (shelved)

An 8-bit recording curve that spreads 255 codes evenly over the noise (branch g80/flat8, docs G80-FLAT8.md there).
- Measured against V-Log L: 72 codes in the brightest stop against 21, and noise per code 3.5 against 0.75. Shadows are slightly coarser but stay hidden by noise.
- In a blind A/B (window and curtain scene, normal and hard grade) the two could not be told apart.
- Shelved 30 Dec: no visible gain over V-Log L, and editors would need an extra LUT.

