# G80 1.6 encoder ideas B3 (B-frame matrix) and B4 (AQ / deblocking): desk study

Date: 30 Dec 2026. Read-only: no camera, no card, repos untouched. Scripts and raw outputs: `scratchpad/b34\` (an.py/an2.py/an3.py = trace_headers parsers, mbqp.py = per-MB QP from `ffmpeg -debug qp`, act.py = QP against MB luma variance, hf.py = per-frame detail energy, fw1.py/fw2.py = firmware table dumps through the prior emu.py).

Tags: [measured] = read from the clips, [emulation] = unicorn on program + .data image (prior emu.py), [dump] = live RAM dump, [standard] = H.264 spec arithmetic, [inference] = reasoned, not proven.

## 0. Headline

1. **Table -> stream link proven for three tables.** [measured + emulation]
   - Quant matrices: the PPS scaling lists in every 4K / open gate clip equal the RAM block bytes (PPS 0 = I = set0, PPS 2 = P = set1, PPS 1 = B = set2).
   - **t760 is the deblocking table**, fully decoded (section 3). Its bytes reproduce every slice header offset in 11 clips.
   - **r12 w0 / w1 are the SPS HRD fields** `bit_rate_value_minus1` / `cpb_size_value_minus1` (103124 / 92812 stock; 128905 / 116015 in the clips with r12 x1.25).
2. **B frames at 120 Mbps sit on a hard size cap of about 320 KB.** [measured] 36-55 % of B frames in the 120 M open gate clips are 310-321 KB, none larger. The extra 24 Mbps went to I and P. The cap did not move with w15, the clamp literal, rc +0x1a0 / +0x1f8 or r12.
3. **B3 alone gives about nothing at 120 M** because of that cap: a finer B matrix asks for more bits, the cap refuses them, rate control raises B QP instead. [inference from measured cap]
4. **The camera has no adaptive quantisation in B frames and a mild one in I / P frames that already favours flat areas** (flat macroblocks 1.5-2.5 QP finer than textured). In the dark lamp clips QP is constant per frame. No AQ table was identified. [measured]
5. **Ranking for a camera test: B4 deblock (cheap, table known, small gain) before B3 (null while the cap binds).** A third candidate found here outranks both: the per-type size words rc +0x2f4 / +0x2f8 / +0x2fc (104 / 64 / 14), which fit the measured B and I caps (section 4). [inference, needs one camera test]

## 1. Bitstream facts (all 4K 30p / open gate 30p clips) [measured]

| Item | Value |
|---|---|
| Profile / level | High 5.1, 8-bit 4:2:0, full range |
| Entropy / transform | CABAC (cabac_init_idc 2), transform_8x8 on, no weighted prediction, chroma QP offsets 0 / 0 |
| GOP | N = 15, M = 3 (I B B P ...), every I is an IDR, max_num_ref_frames 2, 1 active reference per list, B frames non-reference (nal_ref_idc 0), direct spatial |
| Slices | 8 per frame = 2 stripes x 4. Open gate first_mb 0 / 4160 / 8320 / 12480 and 16224 / 20384 / 24544 / 28704 (stripe 2 starts at MB row 78, matches entry w18..w21) |
| Deblocking | disable_deblocking_filter_idc = 2 in every slice (no filtering across slice edges; needed for parallel stripes) |
| Scaling matrices | none in the SPS (seq_scaling_matrix_present 0). 3 PPSs each with pic_scaling_matrix_present 1, all 8 lists sent |

Frame sizes and slice QP. Sizes over the whole clip; QP over access units 30-90 (the first GOP always starts at fixed QP 21 / 22 / 23 and is left out).

| Clip | Mode | Mbps | I KB | P KB | B KB avg / max | B >= 310 KB | QP I / P / B |
|---|---|---|---|---|---|---|---|
| 451 | 4K 30p 96 M | 98.3 | 1110 | 689 | 228 / 321 | 12 % | 32.4 / 32.8 / 34.3 |
| 463 | 4K 30p 120 M | 117.4 | 1396 | 840 | 259 / 321 | 32 % | 29.2 / 29.3 / 32.3 (B up to 41) |
| 452 | OG 96 M stock | 95.8 | 933 | 669 | 239 / 316 | 10 % | 29.2 / 29.3 / 31.3 |
| 454 | OG 120 M unscaled | 117.2 | 1147 | 800 | 298 / 320 | 45 % | 24.8 / 25.0 / 27.7 |
| 455 | OG 120 M rc/r12 x1.25 | 117.8 | 1235 | 776 | 303 / 319 | 53 % | 23.0 / 23.2 / 25.5 |
| 466 | OG 120 M | 117.7 | 1140 | 808 | 300 / 321 | 36 % | 27.2 / 27.4 / 29.3 |
| 467 | OG 120 M sharp 0 | 115.9 | 1459 | 753 | 278 / 319 | 27 % | 24.8 / 24.9 / 26.8 |
| 468 | OG 120 M sharp -5 | 115.9 | 1435 | 728 | 290 / 317 | 55 % | 21.0 / 21.0 / 23.0 |
| 472 | OG V-Log L 94 M | 91.3 | 1124 | 556 | 236 / 287 | 0 % | 17.0 / 17.0 / 19.0 |
| 473 | OG Flat-8 | 94.5 | 1206 (p50) | 538 (p50) | 255 (p50) / 276 | 0 % | 14.4 / 14.3 / 16.0 |
| 474 | OG Flat-8 | 93.8 | 1248 (p50) | 549 (p50) | 235 (p50) / 287 | 0 % | 14.0 / 13.9 / 15.9 |

Reading:
- **B slice QP = P QP + 2 in steady state; I QP = P QP.** At 120 M the B QP also climbs inside the frame (slice QP spread up to 4, once 10) when the frame nears 320 KB: the bottom of a capped B frame is coarser than the top.
- B frames are 36-40 % of a P frame in bytes and 35-41 % of all bits.
- Other 25p evidence for the cap (prior owner clips, 4K 25p 96 M): largest B frames 379 / 384 / 387 KB. 384 KB = 0.8 x (96 M / 25 / 8); 320 KB = 0.8 x (96 M / 29.97 / 8). So the B cap is 0.8 x the average frame of the **stock 96 M** target, and it stayed there at 120 M.

Per-macroblock QP (frames 30-75) [measured]:

| Clip | Type | QP std inside a frame | of which inside one MB row | corr(QP, log luma variance) | QP flat MBs (var < 4) | QP textured MBs (var > 100) |
|---|---|---|---|---|---|---|
| 466 (120 M) | I | 1.8 | 1.5 | +0.11 | 23.2 | 23.8 |
| 466 | P | 2.5 | 2.1 | +0.21 | 23.4 | 25.1 |
| 466 | B | 1.3 | 0.4 | 0.00 | 29.1 | 29.1 |
| 452 (96 M) | I | 2.1 | 1.6 | +0.23 | 23.9 | 25.3 |
| 452 | P | 3.5 | 3.1 | +0.28 | 23.6 | 26.2 |
| 452 | B | 0.8 | 0.1 | -0.07 | 30.8 | 30.5 |
| 472 / 473 / 474 (lamp) | I | 0.6-0.7 | 0.6-0.7 | about 0 | 13.1 / 10.2 / 10.2 | 13.0 / 10.0 / 10.1 |
| 472 / 473 / 474 | P, B | 0.00 | 0.00 | - | constant 17 / 14 / 14 (P), 19 / 16 / 16 (B) | same |

- I and P frames: QP changes MB by MB in two main classes about 4 apart (P frame example: 10328 MBs at QP 22, 20773 at QP 26). Flat MBs get the lower QP. That is adaptive quantisation, and it works for flat areas, not against them.
- B frames: QP changes only from row to row (0.6 % of horizontal neighbours differ). That is rate control, not AQ.
- Lamp-glow clips (48-50 % flat MBs): one QP for the whole P / B frame, 14-19. With the matrix DC weight 6 (flat = 16) the DC step there is well below one code value of block mean (about 0.15-0.3). **Banding in those clips is not a quantiser effect** (it is the 8-bit curve). [measured QP + standard]

Detail by frame type (mean squared Laplacian of decoded luma, frames 30-75) [measured]:

| Clip | I | P | B | B / P |
|---|---|---|---|---|
| 451 4K 96 M (heavy detail) | 468 | 346 | 161 | **0.47** |
| 463 4K 120 M (heavy detail) | 524 | 452 | 230 | **0.51** |
| 452 OG 96 M | 97 | 106 | 85 | 0.80 |
| 466 OG 120 M | 109 | 123 | 112 | 0.91 |
| 467 / 468 OG 120 M | 77 / 31 | 106 / 47 | 108 / 50 | 1.02 / 1.08 |
| 472 / 473 lamp | 16 / 8.5 | 22 / 13 | 25 / 13 | 1.14 / 1.01 |

- In the heavy 4K scene B frames carry half the fine detail of P frames: detail pumps at 10 Hz. This is the case B3 was meant for. In calm scenes B frames are as detailed as P frames and B3 has nothing to fix.
- Side finding: in the calm clips each I frame has 30-40 % less fine detail than the P / B frames after it (detail rebuilds through the GOP, resets every 0.5 s). I QP equals P QP. Not part of B3 / B4; noted as a possible later lever.

## 2. Firmware tables for open gate 30p (entry 13, mode 0x1f) [emulation + dump]

Lookups for mode 0x1f: entry 0x1d8a244, rc 0x1d4f31c, **matrix block 0x1d69ab4**, r12 0x1d80ad0, **t760 0x1d81290**, t794 0x1d82dc8, QP record 0x1d4c16c {51, 5}, GOP record 0x1d85960 (N = 15), t814 0x1d864f0. All equal the boot initialiser in the live dump. 4K 30p (mode 0x1b): matrix block 0x1d68cb4, t760 0x1d811c0, rc 0x1d4e53c.

The matrix block is byte-identical for modes 0x1b / 0x1c / 0x1f / 0x20 / 0x29 / 0x2e. Luma numbers (raster order; "HF" = mean of the 28 highest-frequency 8x8 positions):

| Set | Used by | 4x4 Y intra DC / mean | 4x4 Y inter DC / mean | 8x8 intra DC / mean / HF | 8x8 inter DC / mean / HF |
|---|---|---|---|---|---|
| set0 (+0x000, +0x180) | I (PPS 0) | 6 / 33.1 | 9 / 39.1 | 6 / 38.4 / 68.0 | 9 / 45.7 / 77.9 |
| set1 (+0x060, +0x200) | P (PPS 2) | same as set0 | same | same | same |
| set2 (+0x0c0, +0x280) | B (PPS 1) | 9 / 43.4 | 12 / 57.7 | 9 / 50.8 / 89.6 | 12 / 71.8 / 107.5 |
| set3 (+0x120, +0x300) | never seen | 18 / 66.8 | 24 / 91.4 | 18 / 72.5 / 113.1 | 24 / 105.1 / 127.0 |

- B against P, inter 8x8: DC 12 / 9 (+2.5 QP), low and mid frequencies 1.5-2.0x (+3.5 to +6 QP), mean 1.57x (+3.9 QP). Add the slice QP + 2: **a B frame is quantised about 6-8 QP steps coarser than a P frame**, more when capped. [standard arithmetic on measured values]
- Full value lists: run `python fw1.py` in the b34 folder (prints all 4 sets of block 0x1d69ab4).
- Bitstream check: an2.py compares each PPS list (zig-zag undone) with the RAM sets: PPS 0 and PPS 2 match set0 / set1, PPS 1 matches set2, in all 11 clips. [measured]

## 3. t760 decoded: the deblocking table [measured + emulation]

Record = 0x34 bytes: one word, then 12 four-byte pairs in 3 groups of 4 (I, P, B).
- +0x00: `disable_deblocking_filter_idc`. 2 for all 2-stripe modes (74 entries), 0 for 1-stripe modes (44 entries; matches the earlier FHD idc 0 clip), 1 for entries 71 / 72.
- Each pair: u16 = highest slice QP the pair applies to, u8 = offsets as two signed nibbles (**high nibble = slice_alpha_c0_offset_div2, low nibble = slice_beta_offset_div2**), u8 = 0.

| Group | Pair (QP <= 24) | Pairs (QP <= 51, three copies) | Seen in clips |
|---|---|---|---|
| I (+0x04) | 0xDA = alpha -3, beta -6 | 0xEB = -2, -5 | -3/-6 at QP 14-24, -2/-5 at QP 25-33 |
| P (+0x14) | 0xEB = -2, -5 | 0xFC = -1, -4 | -2/-5 at QP 13-24, -1/-4 at QP 25-33 |
| B (+0x24) | 0x0D = 0, -3 | 0x1E = +1, -2 | 0/-3 at QP 15-25, +1/-2 at QP 26-41 |

What the stock offsets do [standard]: the filter needs indexB = QP + 2 x beta >= 16. So I frames are unfiltered below QP 26, P frames below QP 25, B frames below QP 22. At 120 M open gate (I / P QP 21-27) the I and P frames are mostly not deblocked at all.

t794 (nibble words 0x6565 / 0x0655 / 0x0755 / 0x5454 ...) is identical for all 4K / open gate modes and stays unexplained. It was not tied to the MB QP classes. [open]

## 4. New lead: the frame-size words rc +0x2f4 / +0x2f8 / +0x2fc [emulation + measured fit; inference]

- Values: 4K / OG 30p and 25p **104 / 64 / 14**; 4K 24p entries 136 / 64 / 20; 4K 70 M entries 122 / 64 / 18; ALL-I 64 / 64 / 64; FHD 2-stripe long GOP 256 / 128 / 64; all 1-stripe modes 0 / 0 / 0.
- The firmware scales these three by runtime target / table w15 (0x1f4c0e, slot +0x348 / +0x34c / +0x350), like +0x1a0 and +0x1f8. With NOVA raising w15 itself the ratio is 1, so they stay at the 96 M values.
- Fit: cap = value x (96 M / fps / 8) / 17.5. B: 14 -> 320 KB at 30p (measured max 321), 384 KB at 25p (measured 387). I: 104 -> 2.38 MB at 30p (measured max 2.19), 2.85 MB at 25p (measured max 2.82). P: 64 -> 1.46 MB (measured max 1.41). Three caps, three fits. What supplies the fixed "96 M" part at 120 M is not found.
- If right, **rc +0x2fc is the B-frame cap**, and it is why 120 M brought B frames only +25 % at best.
- One-word test (open gate 30p): **0x1d4f618: 14 -> 18** (x1.25 rounded; 18 and 20 are values Panasonic uses on other 2-stripe 4K entries). 4K 30p: 0x1d4e838. Pass: B frames above 321 KB appear (new cap about 411 KB), B QP falls towards P QP + 2 without the in-frame climb, clip records full length. Risk: medium. It raises a per-frame size, and the known hang at 132 M is a per-frame limit. Do it alone, 10 s clip, battery-pull ready.

## 5. Verdicts

### B3: B frames get the I / P matrix
- Mechanism holds: the PPS follows the table, so the header will change. Whether the hardware quantiser reads the same copy is still unproven (a mismatch shows as wrong contrast in B frames only; harmless to the camera).
- Bits: set0 instead of set2 at the same QP needs roughly +60-80 % bits per B frame (about 5 QP finer on the coefficients that carry the bits). [inference]
- **At 120 M: expected gain about zero.** B frames already average 300 KB against a 320 KB cap (+7 % room = 0.4 QP). Rate control will raise B QP by about 3-4 to stay under the cap, and the overspend at the top of each B frame will make the in-frame QP climb worse (bottom rows coarser). Possible slight loss.
- At 96 M: room is 239 -> 320 KB (+34 %). B frames gain about 2 QP worth, I and P lose about 1.5-2 (total held by rate control). A redistribution, visible only in heavy-detail motion (the 451 type of scene, B / P detail 0.47). In calm scenes no visible change.
- Worth doing only after the B cap is lifted (section 4). Then it becomes the real fix for the 10 Hz detail pumping.

### B4a: flat-area QP (adaptive quantisation)
- **No gain available.** Flat areas are already 1.5-2.5 QP finer than texture in I / P frames, equal in B frames, and in the lamp clips the whole frame is at QP 14-19 with DC weight 6. No AQ table was identified (t760 is deblocking; t794 unknown). Drop it.

### B4b: deblocking offsets
- Table, layout and effect are known; 6 bytes change it; values stay inside the legal range -6..+6.
- Expected gain at 120 M: small. It switches on normal-strength in-loop filtering for I / P frames at QP 25-33 (today mostly off), which removes 8x8 / 16x16 block edges in gradients and busy areas at the cost of slightly softer fine texture. No effect at all below QP 16 (lamp clips, P QP 14-17: filter is off for any offset down there). A matter of taste; the sharper stock look may be preferred.
- Risk low: the in-loop filter is part of the standard and the offsets are in the slice header. If the hardware filter did not follow the table, P and B frames would drift (smear growing through each GOP, clean again at each I frame); the test shows that at once.

### Rank
1. **B4b deblock** as the next camera test: cheapest, fully mapped, low risk, small visible effect.
2. **rc +0x2fc B cap** (section 4): bigger upside for B frames at 120 M, medium risk, one word.
3. **B3**: only together with or after 2. Alone at 120 M it is a null or slightly negative result.
4. B4a AQ: dropped.

## 6. One-change-at-a-time camera tests (G80 1.6, open gate 30p, mode 0x1f)

Rules for all: RAM only; poke in standby before REC; read the stock value first and refuse on mismatch; restore explicitly from the initialiser (stock = *(0x7b43ec + addr - 0x1d40000)); **never write w17** (0x1d8a288 must read 2); if a recording hangs, pull the battery; same detailed scene on a tripod, 10 s, plus one 96 M reference. Use a scene that gives I / P QP >= 25 (as clip 466), otherwise D1 has nothing to act on.

**D1 (B4b): I and P high-QP offsets to 0 / 0.** t760 = 0x1d81290.

| Address | Stock | New | Meaning |
|---|---|---|---|
| 0x1d8129a, 0x1d8129e, 0x1d812a2 | 0xEB | 0x00 | I, QP 25-51: alpha 0, beta 0 |
| 0x1d812aa, 0x1d812ae, 0x1d812b2 | 0xFC | 0x00 | P, QP 25-51: alpha 0, beta 0 |

Leave +0x00 (idc 2) and the QP bounds alone. Check: `trace_headers` shows alpha 0 / beta 0 on I and P slices with QP >= 25; frames 1, 7 and 14 of a GOP look equally clean (no drift); bitrate unchanged. 4K 30p uses 0x1d811c0 + the same offsets (+0x0a/0e/12, +0x1a/1e/22). Optional second step: the QP <= 24 bytes 0x1d81296 (0xDA) and 0x1d812a6 (0xEB) to 0x00.

**D2 (B cap): 0x1d4f618: 14 -> 18.** Section 4. Check frame sizes with ffprobe.

**D3 (B3): copy set0 over set2 in block 0x1d69ab4.**
- 4x4: 0x1d69ab4..0x1d69b13 (0x60 bytes) -> 0x1d69b74..0x1d69bd3.
- 8x8: 0x1d69c34..0x1d69cb3 (0x80 bytes) -> 0x1d69d34..0x1d69db3.
- 4K 30p block 0x1d68cb4: 0x1d68cb4 -> 0x1d68d74 and 0x1d68e34 -> 0x1d68f34, same lengths.
- Check: PPS 1 lists equal PPS 0 lists; B frames show no wrong-contrast texture; B sizes and B QP (expect QP + 3-4 if still capped); frame-size maximum stays <= 321 KB for B.

A test build needs: three guarded poke sets behind test codes (stock check, write, readback), an explicit restore on mode change and on leaving open gate / 4K 30p, and no change to the existing 120 M writes (w15, w5, rc +0x1a0 / +0x1f8, r12, literal 0x1f4ee8). The matrix copy is 0xE0 bytes; D1 is 6 bytes; D2 is one word.

## 7. Not verified

- Whether the hardware quantiser and loop filter read the same slot copies as the header writer (D1 and D3 each answer this for their table).
- The origin of the fixed 96 M term in the frame caps, and whether +0x2fc is a cap or a weight (both readings predict more B bits when raised).
- The MB-level QP class rule in I / P frames and its table; t794.
- 4K 30p per-MB activity statistics (script handles 16-aligned heights only; slice-level figures for 4K are in section 1).
