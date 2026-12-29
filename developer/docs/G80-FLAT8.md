# Flat-8 report (30 Dec)

Worktree `../nova-br`, branch `g80/flat8`, commit `79c824d` (not pushed).
Tags: [measured] = read from a build or file, [computed] = from the generator, [inference] = reasoning, not checked on a camera.

## Curve
- Record input x = linear sensor signal, 0 = black, 1 = sensor clip (record input 16384). [inference from decoding the Standard and V-Log L records: Standard has slope ~5 at black, V-Log L fits Panasonic's formula on a linear axis]
- Noise model per sensor pixel: variance(x) = (r/N)^2 + x/N, N = 20000 e- at clip, r = 4 e- read noise (base ISO 200). These two numbers are an assumption for a 16 MP 4/3 sensor, not measured on the G80.
- Curve with constant noise in codes: y(x) = 255 * (sqrt(a + x) - sqrt(a)) / (sqrt(a + 1) - sqrt(a)), a = r^2/N = 0.0008. Square root, linear toe below x ~ a (about 10 stops below clip).
- One code = 1.08 sigma of one sensor pixel at base ISO [computed]. Higher ISO has more noise per code.
- Top and bottom code are generator options (`--lo`, `--hi`), default 0..255.
- Highlight range: Flat-8 and V-Log L both reach their top code at x = 1, so Flat-8 clips where NOVA's V-Log L clips. [computed]
- V-Log L record against Panasonic's formula: reflectance at sensor clip 4.21, max deviation 0.41 code; 18 % grey at V-Log L exposure sits 4.55 stops below clip. [computed]

## Record
`102,119,119,119,119,119,119,136,136,136,153,153,186,204,23,11,19,14,12,11,10,9,8,8,8,7,6,7,12,12,11,10,10,10,17,17,16,15,27,51,82,70`
- Standard segment layout kept (same widths as every camera curve and NOVA look). Output unit = half an 8-bit code (Standard record reaches 255 at clip with that reading). [inference]
- Fit error against the formula over 0..clip: max 0.92 code, rms 0.23 code. The max sits in the first segment (0..64 of 16384, 8 stops below clip), where the layout forces a straight line. [computed]
- The decode LUTs are built from the fitted record, so the fit error does not become a decode error.

## Codes per stop, 8-bit file [computed]
Stops counted down from sensor clip. V-Log L = NOVA record + lift (file codes 32..191).

| stop below clip | Flat-8 | V-Log L | Standard | Flat-8 / V-Log L |
|---|---|---|---|---|
| 0..1 | 76.5 | 18.2 | 28.2 | 4.20 |
| 1..2 | 55.0 | 18.8 | 33.8 | 2.93 |
| 2..3 | 38.4 | 18.4 | 48.5 | 2.09 |
| 3..4 | 27.0 | 18.4 | 49.0 | 1.47 |
| 4..5 (18 % grey at V-Log L exposure) | 19.0 | 17.5 | 39.5 | 1.09 |
| 5..6 | 13.0 | 16.6 | 28.0 | 0.78 |
| 6..7 | 9.5 | 15.3 | 16.5 | 0.62 |
| 7..8 | 5.5 | 13.6 | 6.5 | 0.41 |
| 8..9 | 5.8 | 11.2 | 2.5 | 0.52 |
| 9..10 | 2.9 | 5.6 | 1.2 | 0.52 |

- Codes used: Flat-8 0..255 (255), V-Log L 32..191 (159). Ratio 1.61. The desk report's "1.6x" and "32..191" are confirmed.
- Flat-8 has more codes per stop than V-Log L in the top 5 stops (from 18 % grey at V-Log L exposure upward) and fewer below. Below grey it has 0.4-0.8x the codes of V-Log L. This is what a noise-matched curve does: shadows get fewer codes because noise there spans more of them. If in-camera noise reduction removes most shadow noise, lifted shadows could band earlier than with V-Log L. [inference, camera test item]
- Against Standard: Flat-8 moves codes from mid tones (stops 2..6) to the top two stops and to deep shadows.

## Decode LUTs (`docs/luts/`)
- `Flat8_to_VLogL_VGamut.cube` (33^3): Flat-8 code -> sensor x (inverse record) -> reflectance 4.21 x -> Rec.709 to V-Gamut matrix -> V-Log formula.
- `Flat8_to_VLogL_709colour.cube` (33^3): same without the matrix (as NOVA's "V-Log L (709 colour)").
- `Flat8_to_Rec709.cube` (33^3): Flat-8 code -> the camera's Standard tone curve.
- `FLAT8709.CUB` (17^3, 8.3 name): for `a:/LUTS/` on the card, View Assist.
- Check on the neutral axis against NOVA's V-Log L file codes and the Standard curve: worst error 1.4-1.5 code, at Flat-8 code ~11.5 (kink at the end of the first record segment); above code 24 at most 0.27 code. 65^3 would give 0.56 but 7 MB per file. [computed]
- Assumptions: the tone curve acts per RGB channel on linear Rec.709-like RGB (camera saturation acts after the curve, so colours are close to, not identical to, a V-Log L recording); files are read full range. [inference]

## Firmware
- Film "Flat-8" on the LUMIX shelf after "V-Log L (709 colour)" (last built-in film), G80 only (`#ifdef NOVA_G80` in looks.c / filmdb.c; GX80 sources preprocess to the same text as before). Shelf text: "Flat 8-bit curve. Grade with the Flat-8 LUT".
- Strength fixed at 100 (`feat_look_strength`), record installed byte-exact. With the Tone tuner active the record is re-encoded through the tuner (as for every look).
- No colour LUT. Colour family as "V-Log L (709 colour)".
- View Assist: works through the existing card LUT path with `FLAT8709.CUB` in `LUTS` (no payload cost). A built-in table would need 2187 B and there are 2636 B free. Gap: the user has to copy the file; the release zip does not carry it yet (`make_release.py --include-luts` could).
- No user-facing strings in the scanned sources changed: `lang/en.txt` is unchanged after `python gen/mkstrings.py`.
- `docs/cameras.md`: Flat-8 row, G80 "Built, not yet camera-tested", GX80 "Not on this model".
- `gen/mkflat8.py` writes `src/flat8.h` (record, preview table, view table: reference data, not in the payload), the looks.c / filmdb.c rows between markers, and the cubes. `--check` verifies the committed files. mklooks.py / mkfilms.py cannot run in this checkout (their inputs `tmp/dayVLOG`, `decrypted_v12` are absent), so the rows are patched in by mkflat8.py; run it after those two.

## Build [measured]
- `release: 484032 B NOVA.BIN, 475792 B payload; _end 009115b4 / payload 0090f5b4 (limit 00910000)`: 2636 B free (before: 0x90f3b4).
- Payload `developer/out/flat8/tree/out/GX80LDR_nova.BIN`, sha256 `8f476f3780c1be0011b5e1fd251208916ef3142c3cedc1b93951662d0bb68a54`.
- Record bytes and both strings found once in the payload; rewritten tree's looks.c and feat.c lines equal the source.

## Untested / open
- Nothing ran on a camera. No emulator run (out/NOVALUTS.BIN and emulator inputs are not in this worktree).
- Whether recordings carry 0..255 (camera Luminance Level) or clip at 16..235 / 16..255.
- Shadow banding with noise reduction on (see table).
- Noise numbers N and r are assumed.
- Adding a built-in film shifts the index of card looks (LOOKnn.GXL) by one. NOVA.CFG stores the film by index, so a user who had a card look selected gets another film after the update and has to pick it again. Presets store the name and are not affected. [inference from code]
- GX80 payload not rebuilt (change is inside `#ifdef NOVA_G80`).

## Camera test plan
1. Menu: film shelf LUMIX, last film "Flat-8". Load it. Check the Strength display shows 100 %, no Live LUT gets switched on, picture is flat and brighter in shadows than V-Log L.
2. Luminance Level: record a short clip of a scene with clipped highlights and black (lens cap edge) at 0-255, 16-255 and 16-235. On the PC read min / max luma (ffmpeg `signalstats`). Expected for a usable full range: 0-255 gives codes near 0 and 255. If it clips at 16 / 235, rebuild with `--lo 16 --hi 235`.
3. Side by side: tripod, manual exposure, same scene and exposure, ISO 200: clip A "V-Log L (709 colour)", clip B "Flat-8". Scene with a sky gradient and a dark area. Repeat at ISO 1600.
4. Grade on the PC: A with a V-Log to 709 LUT; B with `Flat8_to_VLogL_709colour.cube` followed by the same LUT, and B with `Flat8_to_Rec709.cube`. A and B-through-V-Log should match in tone. Compare banding in the sky (Flat-8 should be better) and in lifted shadows (+2 stops; Flat-8 may be worse).
5. View Assist: copy `FLAT8709.CUB` to `LUTS`, pick it under View Assist, record Flat-8. Monitor shows a normal picture, the file stays flat.
6. Highlights: overexpose a bright window in both; clipping should start at the same exposure.
