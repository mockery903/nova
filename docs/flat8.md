# Flat-8 (G80 / G81 / G85)

Flat-8 is a NOVA film for people who colour-grade their video. It records a flat picture that keeps more shades in
bright areas than V-Log L. Skies and bright walls show less banding after a strong grade. The picture looks flat and
pale on the camera. You need a LUT on the computer to get normal colours and contrast back.

![V-Log L and Flat-8, same sky, contrast pushed up](images/flat8-sky.jpg)

*The same clear sky, recorded in V-Log L (left) and Flat-8 (right). The contrast of both frames is pushed up so the
steps between shades are visible. V-Log L has 13 shades across this sky and shows rings. Flat-8 has 39 shades and
fades smoothly. The dark spot is dust on the sensor.*

## What Flat-8 does well

- **Skies, bright walls and window light.** Flat-8 has 2 to 4 times as many shades as V-Log L in the brightest 2
  stops. That is where 8-bit V-Log L bands most.
- **Same highlight limit as V-Log L.** Flat-8 clips at the same brightness. You do not lose any highlights.
- **Full code range.** Flat-8 uses all 256 code values of the 8-bit file. V-Log L uses about 160 of them.

## What Flat-8 does not do

- **It is not 10-bit.** The G80 records 8-bit only, in every mode and over HDMI. Flat-8 spreads those 8 bits
  differently. It does not add bits.
- **Deep shadows get fewer shades than in V-Log L.** Below mid grey Flat-8 has fewer code values per stop. In our
  tests the camera's noise still hides the steps there. For a mostly dark scene V-Log L is the safer choice.
- **No difference in a normal edit.** In a blind test with a normal grade we could not tell Flat-8 and V-Log L apart.
  The gain shows when you push bright areas hard.
- **Bigger files on smooth scenes.** The encoder keeps the fine grain that hides banding. A clear sky clip was 92 Mbps
  in Flat-8 and 38 Mbps in V-Log L.
- **Colour is recorded at 80 % saturation.** At full saturation bright red and orange areas went past the top code.
  Add saturation in the grade.
- **Strength does not apply.** Flat-8 always uses the full curve, because the LUTs need the exact curve.

## How to use it

1. In NOVA, pick the film **Flat-8**. It is on the LUMIX film shelf after V-Log L.
2. Set the camera's Photo Style to Natural, with Saturation at 0 or lower.
3. Expose as you would for V-Log L. Keep the sky just below clipping.
4. To see a normal picture while you record, pick `FLAT8709.CUB` under **View Assist**. G80 releases put it in the
   card's `LUTS` folder. View Assist changes only the monitor and viewfinder. The file stays Flat-8.
5. On the computer, put one of the [Flat-8 LUTs](luts/README.md) first on the clip:
   - `Flat8_to_Rec709.cube` gives the look of the camera's Standard Photo Style.
   - `Flat8_to_VLogL_VGamut.cube` gives V-Log L / V-Gamut. Put your usual V-Log LUT or colour space transform after it.
   - `Flat8_to_VLogL_709colour.cube` gives the V-Log L curve with Rec.709 colour.

   The LUTs are also in the release file `NOVA-<version>-Flat8-LUTs.zip`.
6. Set the clip to full range (data levels) in your editor. If the picture looks too dark and too contrasty after the
   LUT, the editor is reading it as video levels.

## Status

Camera-tested on a G80. Full range 0-255 is recorded. Tones match V-Log L after the LUT. The sky test above was
recorded on 30 December 2026 with the same lens and the same exposure for both clips.
