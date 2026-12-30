# G80 pipeline desk study: engine NR / sharpening below -5 (C2/C3) and oversampled FHD (D2)

30 Dec 2026. Read-only. No camera, no repo edits. Tags: [measured] = read from the live RAM dump
`firmware/preserved/g80emu_dumps/`, [disasm] = G80 1.6 `program.plaintext.bin` (base 0x20000), [code] = NOVA source,
[docs] = developer/docs, [inference] = reasoned, not proven.

Helper scripts (capstone): `scratchpad/pipe\d.py`
(disassemble), `scan.py` / `scan2.py` (find instructions by immediate / regex), `xref.py` (BL callers).

---------------------------------------------------------------------------------------------------------------

## A. Engine NR / sharpening below the menu minimum

### A.1 Addresses (G80 1.6)

| What | GX80 v1.2 | G80 1.6 | Tag |
|---|---|---|---|
| push hook site (`bl get_image`) | 0xe6842 | 0x11554e | [code] G80_REWRITE.tsv |
| image getter (type, index) | 0xf7024 | 0x11fdc8 | [code] portmap, [disasm] |
| top-level builder (calls all section builders) | 0x161e0e | about 0x1dab.. to 0x1daf1c | [disasm] |
| detail / sharpness builder | ? | 0x1d5498 (called at 0x1dae3c region) | [disasm] |
| NR section 0x82c..0x89e builder | ? | 0x1d624e (called at 0x1dae0a) | [disasm] |
| NR post copy (+0x834.. -> +0x1448..) | 0x159f46 | 0x1d2c52 (only caller 0x1daefc) | [disasm], twins_expanded.tsv |
| second NR-menu-dependent stage | ? | inside 0x1d8a0e..0x1d9614 (reads ctx+0x11 at 0x1d93b4) | [disasm], not decoded |
| ratio helper `f(ratio, v, max)` = min(max, round(v * hi / lo)) | ? | 0x25c26e | [disasm] |

`0x1d2c52` in the parked list is a G80 address (twin of GX80 0x159f46), not a GX80 one.

Register image storage [disasm 0x11fdc8]: type 0 (live view / video): static array at **0x32c3f18**, 8 images of 0x210c
bytes (index < 8). Types 1 / 3 (stills): 0x32d4778, up to 0xa4 images. So the images are at fixed RAM addresses and are
inside `g80_live_2100000.bin`: they can be read without any hook.

Builder context struct (r0 of every section builder): `[ctx+0]` = image, `ctx+0xe` = Sharpness step 0..10 (5 = menu 0),
`ctx+0x11` = Noise Reduction step 0..10, `ctx+0x2c` / `+0x2b` = style ids, `ctx+0xc2` = ISO-like value used for
interpolation [disasm].

### A.2 Sharpness: exact mapping [disasm + measured]

Builder 0x1d5498, code 0x1d5aee..0x1d5d12:

- 10 base gains are first interpolated by ISO (0x25c0f2 / 0x25c19c with ctx+0xc2).
- A ratio word (high byte / low byte) is picked by `ctx+0xe` from the table at **0x4ffc0** (same address and bytes on
  the GX80): `0d20 1020 1320 1720 1b20 | (step 5: 0x0101 = no scaling) | 2420 2820 2d20 3320 3920`.
- Each gain = min(255, round(base * hi / 32)), written as u16 at +0x99a..+0x9ac (order 0x99c, 0x99a, 0x9a0, 0x99e,
  0x9a4, 0x9a2, 0x9a8, 0x9a6, 0x9ac, 0x9aa).

| Menu | -5 | -4 | -3 | -2 | -1 | 0 | +1 | +2 | +3 | +4 | +5 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| ratio /32 | 13 | 16 | 19 | 23 | 27 | 32 | 36 | 40 | 45 | 51 | 57 |
| gain at base 128 | 52 | 64 | 76 | 92 | 108 | 128 | 144 | 160 | 180 | 204 | 228 |

Matches monograin.h (52..228, +3 = 180, +5 = 228).

Live image 0 [measured]: +0x98c = 1 (section enable), +0x990..+0x998 = 3,3,3,3,3 (not scaled by the menu; thresholds,
meaning unknown), +0x99a..+0x9a0 = 0x80 x4, +0x9a2..+0x9ac = 0, +0x9c4 = 0x3ff, +0x9c6 = 0x400.

Menu -5 is still 41 % of the default gain. Today's camera test (-5: QP 25.1 -> 22.1) removed only 59 % of the
sharpening.

Below -5:
- Gain 0 is a value the firmware itself produces [disasm 0x1d5b22]: for style id `ctx+0x2c == 1` it uses ratio 0x0001
  (hi = 0), so all 10 gains become 0. Styles 7 / 0xe / 0x11 / 0x12 use fixed ratios from 0x4fed6.. (all 0x0102 = half).
  So 0..255 is the legal range, 0 = no added detail gain [inference for the meaning, disasm for the legality].
- The field is a gain, not a table index: no bounds risk [disasm].
- The base is ISO-dependent, so the hook must not write a fixed absolute number as "relative to menu". Use
  `new = min(cur, target)` (idempotent, never raises) or target 0.

### A.3 Noise Reduction: exact mapping [disasm + measured]

Builder 0x1d624e writes three units: enables +0x82c, +0x840, +0x87c (all 1 in the live image).

Unit at +0x840 (fields +0x844..+0x85e), parameter set chosen by `ctx+0xc` (7 cases) and style `ctx+0x2b`
(0x1b / 0x5d -> set 0x50980, 0x20 / 0x5e -> set 0x50860), sets are 12 u16 at 0x50860 / 0x50880 / 0x50920 / 0x50960 /
0x50980:

- +0x844..+0x84c = 5 coefficients (live: 00c2 ffc0 0070 006d 0060), +0x84e, +0x850 (0x40), +0x852, +0x854 (0xff),
  +0x858 (u32), **+0x85c = strength**, +0x85e (0xff).
- **+0x85c = min(31, base * m / 6)**, m picked by `ctx+0x11` from nibbles at 0x509e0 (`0321 8754 0ca9`):

| Menu | -5 | -4 | -3 | -2 | -1 | 0 | +1 | +2 | +3 | +4 | +5 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| m | 1 | 2 | 3 | 4 | 5 | 6 (no scaling) | 7 | 8 | 9 | 10 | 12 |

- base = word 10 of the set: 6 (normal sets 0x50880 / 0x50920), 11 (0x50960 / 0x50980), 15 (0x50860).
  Live: +0x85c = 6 [measured] = menu 0 with base 6. With base 6 the value equals m, which is why monograin.h calls it
  an "index 1..10,12". On the G80 it is a 5-bit strength, not an index [disasm]: no table bounds risk.
- The firmware never emits 0 here (minimum 6 * 1 / 6 = 1). 0 is inside the 5-bit range but unproven [inference].

Unit at +0x87c (fields +0x880..+0x89a), set at 0x508a0 / 0x509c0: coefficients ff3d 003f ff8f ff92 0040, +0x88a = 0x10,
+0x88c = 0x40, **+0x898 = 8** (strength-like, same slot as +0x85c in unit 1), +0x89a = 0xff [measured]. **The NR menu
does not touch this unit** [disasm]: it is the first real "beyond the menu" candidate.

Post block (0x1d2c52) copies both units to section 0x1448 [disasm, checked against the live image]:
+0x1448 = 3 (or 0 / 1 from +0x834 when byte 0x5180e is set), +0x144c / +0x1450 from +0x838 / +0x83c,
+0x1454..+0x145c = +0x844..+0x84c, +0x145e (u8) = +0x84e, +0x1460 = +0x850, **+0x1462 (u8) = +0x85c**,
+0x1464 = +0x85e, +0x1466..+0x146e = +0x880..+0x888, +0x1470 (u8) = +0x88a, +0x1472 = +0x88c,
**+0x1474 (u8) = +0x898**, +0x1476 = +0x89a. The hook runs after the builder, so every edit of a unit field must also
write its post copy (monograin does this for +0x85c / +0x1462 only).

Not decoded:
- A second builder reads the NR step (`ctx+0x11`, 11-case table at 0x1d93be) and scales about 10 values with
  14-bit clamp (0x3fff) through 0x25c26e; section enables +0x124 / +0x224. This is probably the main luma / chroma
  NR threshold set, and it is the part the menu really moves. Its image offsets are not resolved. [disasm, partial]
- ISO-table NR block +0x1318.. (builder 0x1d2df8, tables 0x5bd2ac, ISO thresholds 0x54000): all zero in live view
  [measured]; stills path.
- Image bytes from +0x130 on differ between the 8 live images (about 5000 bytes) [measured]: per-image data, must be
  masked in diffs.

### A.4 Register-image dump tool (C3)

Three options, cheapest first:

1. **No build: service-USB RAM read.** `installer/project/g80_ram_dump.py` reads live RAM [docs]. Read
   0x32c3f18, length 0x10860 (8 images) after each single setting change. Diff on the PC with a mask made from two
   dumps at the same setting. Limits: service mode needs dial P + drive Single [memory], so no movie-mode images.
2. **Card dump from the NOVA task, no hook change.** The images are static, so no copy in the push hook is needed.
   Add (diagnostic build flag) a menu action in feat.c next to the existing card probe (feat.c ~line 2094,
   `p_file_write`, fw.c:137): `p_file_write("a:\\IPnn.BIN", (void *)0x32c3f18, 0x10860)` with nn counting up, only when
   `nova_fs_ok()` and not recording. 67 KB per dump, no BSS. A torn image (builder running) only costs a retake.
   Works in movie mode and with any Photo Style.
3. If a consistent single frame is needed: set a flag, let `ip_edit` (fw.c:352) copy the image once, write from the
   task. Needs 8.5 KB of RAM, which the G80 build does not have spare; avoid.

PC side: one script `ipdiff.py a.bin b.bin` printing changed offsets per image as u16 old -> new, with the
section name from the table above. Dump list: Sharpness -5 / 0 / +5; NR -5 / 0 / +5; ISO 200 / 1600 / 6400;
i.Dynamic off / high; i.Resolution off / high; Photo Style Standard / Natural / Monochrome; FHD vs 4K.
This resolves the second NR stage and the ISO behaviour without more disassembly.

### A.5 Minimal test build (one change per row, all RAM-only, per frame, gone at power-off)

All edits go in `feat_ip_edit` (feat.c:794) for type 0 images, next to `mg_grain_edit`. Texture off during tests.

| # | Row (diagnostic) | Write | Expected | Risk |
|---|---|---|---|---|
| T1 | Engine sharpening: Camera / 26 / 0 | each of +0x99a..+0x9ac (10 u16): min(cur, v) | softer than -5, no halos; average QP below 22.1 at 120 Mbps open gate | low: firmware emits 0 itself |
| T2 | NR strength: Camera / 0 | +0x85c = 0, +0x1462 (u8) = 0 (camera NR at -5 first) | small (1 -> 0 of a 5-bit value) | low, value unproven |
| T3 | NR unit 2: Camera / 0 | +0x898 = 0, +0x1474 (u8) = 0 | unknown size; this unit is fixed at 8 whatever the menu says | medium: picture artefacts possible, no crash expected |
| T4 | NR units off | +0x840 = 0 or +0x87c = 0 (one per run), +0x144c / +0x1450 as the post block derives them | true stage bypass if the bit is an enable | highest: black or corrupt picture possible; last |
| D | Dump IP image | option 2 above | files for the PC diff | none |

Order in one session: D at defaults, T1, T2, T3, then T4 only if T1..T3 are clean. Per run: 10 s clip of the same
scene as today's -5 test, ISO 200 and 1600. Measure average QP (`ffmpeg -debug qp`), edge overshoot and noise grain.
Stop rule: any frozen live view = power cycle, that row is dropped.

Effort: T1 + T2 + T3 + D in one build about 3-4 h plus one camera session; final menu rows and docs 2 h.

---------------------------------------------------------------------------------------------------------------

## B. D2: oversampled FHD from the 4K 1:1 readout

### B.1 What already exists

- Readout modes [docs G80-STATUS 470-477]: FHD = sensor mode 2 (2x2 reduced, 2320x1352 strip), LVM 26 / 27 / 28.
  4K = 1:1 modes 8 (30 / 25p, LVM 22 / 23), 9 (24p, LVM 24), 10 (full width, LVM 34 / 35). Native 4K reads 4128x2322.
- Row table at 0x6f8110.., 20-byte rows {rate, ptr, camera id, id2, LVM} [disasm data]. FHD rows with LVM 0x1a at
  0x6f8418, 0x6f842c, 0x6f8454, 0x6f8468; LVM 0x1b (PAL) at 0x6f8530, 0x6f8544, 0x6f8558, 0x6f856c; LVM 0x1c at
  0x6f8440. 0x6f842c / 0x6f8468 are the "FHD 30p path" rows used in og30m4j [docs]. Rows with LVM 0x32..0x34
  (0x6f8490..0x6f85e4) are other FHD-class entries (hidden / high-speed, not identified).
- Precedent og30m4j [docs line 572]: FHD 30p rows repointed to another LVM, the camera engaged that sensor mode and
  wrote a 1920x1080 file. So "FHD encoder + foreign readout" is proven to start; its crash came from LVM slot 37.
- Raw size picker 0x127846 [disasm]: 4K branch gives 4128x2322 (0x1020 x 0x912 at 0x1279c2 / 0x1279c4) or 3840x2160
  (0xf00 x 0x870 at 0x1279b8 / 0x1279bc) when 0x297776() is true; FHD branch gives 1920x1080 (movw 0x780 at 0x127a8c,
  0x438 at 0x127a92). The branch is chosen from flags in a mode descriptor (`[r6+0x30]` +4 / +8 / +0x10), not from the
  sensor mode directly.
- YUV size switch 0x18d838: index 2 = 1920x1080 is the stock FHD output; the encoder stays in a stock FHD mode. The
  encoder-size blocker of the "Native" tests (nat2..nat4) does not apply: nothing about the encoder changes.

### B.2 What carries over from open gate, what is missing

Carries over: the part / set machinery in opengate.c (stock check, restore on Rec Quality change, pause rules), LVM row
repointing (P_R24 / P_R25 / P_R30 style), request-size movw patches, E-Stab pause (`G80_ESTAB_ON`), tag / toast.
Not needed: a new LVM slot, new timing rows, key or aspect patches, sensor window patches (the stock 4K LVMs 22 / 23 /
24 are used unchanged with their own drive and timing records).

Missing / unknown:
1. Whether the descriptor flags follow the LVM (then the picker asks 4128x2322 by itself) or the Rec Quality (then
   patch 0x127a8c -> movw r0,#0x1020 and 0x127a92 -> movw r0,#0x912).
2. Whether the resizer accepts a 2.15x reduction (4128 -> 1920). Proven so far: 1.08x..1.24x down, 1.45x up,
   1.2x down in the FHD path. A fallback with exactly 2.0x exists: 3840x2160 window -> 1920x1080 (crop 1.075 vs 4K).
3. Which rows the hidden FHD 100M / ALL-I qualities use (LVM 0x32..0x34 rows), so the mode can be combined with them.
4. FHD 50 / 60p share rows with 30p (rate field 0x3c): the set must apply only for qid 0x35 / 0x15 / 0x14 and restore
   on any other quality, as open gate does.

### B.3 Pixel-rate budget

| Readout | 24p | 25p | 30p | 50 / 60p |
|---|---|---|---|---|
| 3840x2160 | 199 | 207 | 249 | 415 / 498 no |
| 4128x2322 (native 4K) | 230 | 240 | 287 (stock 4K 30p) | no |
| 4592x2584 (full width, verified 24 / 25p in 4K) | 285 | 297 | 356 no | no |

Limit about 300 Mpx/s (307 clean at 24p, 287 practical at 30p) [docs]. The encoder load drops to a quarter of 4K.

### B.4 Expected gain

Native FHD detail = 36 with native 4K = 100; an ideal 1920-wide downsample is about 50. So about +35-40 % linear
detail and far less moire (1:1 read plus averaging instead of 2x2 binning) [docs + inference]. Field of view: 4128
wide = 1.11 crop vs native FHD (full width only at 24 / 25p with the 4592 window). The same result is available today
by recording 4K and scaling on the PC; D2 adds smaller files and the FHD-only encoder modes (ALL-I, 100-194 Mbps).

### B.5 Plan and hours

| Step | Content | Hours |
|---|---|---|
| B0 desk | descriptor flags source (0x297f02 / 0x297f16 / 0x297edc callers), FHD qid -> row map, hidden-mode rows | 2-3 |
| B1 probe build | FHD 24p only: rows 0x6f8418 / 0x6f8454 LVM 26 -> 24. One patch, behind a diagnostic row. Outcomes: scaled picture (done), 1:1 crop 1920x1080 (add request patch), tear / freeze | 1-2 + camera |
| B2 | request patch if needed; 3840x2160 2.0x fallback if 2.15x fails | 2 |
| B3 | 25p (0x6f8530 / 0x6f8558 -> 23) and 30p (0x6f842c / 0x6f8468 -> 22, qid-gated) | 2-3 |
| B4 | hidden 100M / ALL-I combination, E-Stab / 4K Photo pauses, tag, menu row, docs | 3-5 |

Total 10-15 h, matching the parked estimate. "Works" = two clean 45 s runs from a cold boot per rate [docs rule].

Risks: open-gate class (frozen live view, battery pull) on every probe; resizer ratio limit (most likely failure,
shows as garbage or a crop, not a crash); E-Stabilization (warp stage sized for the FHD readout: pause as open gate
does); 50 / 60p must never get the 4K readout; AF and exposure run on the 4K LVM's own stock records, so those are low
risk; standby live view may show the 4K-mode format (cosmetic).

---------------------------------------------------------------------------------------------------------------

## Ranking

| Item | Gain | Hours to first result | Risk | Certainty |
|---|---|---|---|---|
| A T1 sharpening below -5 | measured direction (QP -3.0 at -5, 59 % of the sharpening removed; the rest is still there) on every mode incl. 4K | 3-4 | low | high: mapping fully decoded, 0 is firmware-legal |
| A T2-T4 NR below menu + dump | unknown size; needs the dump to find the real NR stage | same build | low-medium | medium |
| B oversampled FHD | +35-40 % detail, FHD only, also reachable by 4K + PC scaling | 10-15 | open-gate class | medium-low until B1 |

Gain per hour: A first, clearly. Recommended next build: one diagnostic build with T1, T2, T3 rows and the IP dump
action (A.4 option 2), one camera session. B1 (a single row change) can ride in the same build as a separate row,
since it is 1-2 h and decides whether D2 is a 10 h or a 15 h job.
