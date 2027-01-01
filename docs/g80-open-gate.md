# Open gate on the Lumix G80 / G81 / G85

**Interactive guide:** [site/g80-open-gate.html](../site/g80-open-gate.html). Pick Rec Quality, Open Gate and Image
Area as on the camera and see what NOVA records: the sensor area on a real test frame, the live-view tag, and a
close-up compared with native 4K or native FHD.

## In short

| Mode | Sensor read | File | Detail (native 4K = 100) |
|---|---|---|---|
| Native 4K (camera) | 4128×2322 | 3840×2160 | 100 |
| Native FHD (camera) | full width, reduced | 1920×1080 | 36 |
| NOVA Crop 4:3, 24p | 4128×3096 | 3328×2496 | 98 |
| NOVA Crop 3:2, 30p | 3792×2528 | 3504×2336 | 92 |
| NOVA Crop 3:2, 25p (not camera-tested yet) | 3792×2528 | 3504×2336 | not measured |
| NOVA Crop 3:2, 24p (not camera-tested yet) | 3888×2592 | 3504×2336 | not measured |
| NOVA 16:9 full width, 24/25p | 4592×2584 | 3840×2160 | not measured |
| NOVA 1:1 4:3, 24/25/30p | 3328×2496 | 3328×2496 | not measured |
| NOVA 1:1 3:2, 24/25/30p (24p camera-tested) | 3504×2336 | 3504×2336 | not measured |
| NOVA Full Sensor 2.3K 4:3, 24/25/30p | 4592×3444, every 2nd pixel | 2296×1722 | 42 |
| NOVA Full Sensor 2.3K 16:9, 24/25/30p (not camera-tested yet) | 4592×2584, every 2nd pixel | 2296×1292 | not measured |

- **Crop** reads every pixel of the largest area the sensor can deliver in time: 4K detail, a taller picture.
- **16:9 full width** (Open Gate choice) is native 4K 24p / 25p with the whole sensor width read at every pixel instead
  of the 1.11× crop: about 11 % wider and taller, the same view as native FHD, scaled down to 3840×2160. 30p broke up
  in testing and is not offered. With Image Area *Full Sensor 2.3K* it records the same view at every 2nd pixel as a
  2296×1292 file at 24p / 25p / 30p (not camera-tested yet). The other Image Area choices are not used.
- **1:1** reads a sensor area of exactly the file size. Nothing is scaled. The view is narrower (crop 1.38× for 4:3,
  1.31× for 3:2).
- **Full Sensor 2.3K** reads the whole sensor at half resolution and records that picture as it is, a 2296×1722 file:
  the widest view, a little more detail than FHD. Up to 1.0.22 the file was the same picture enlarged to 3328×2496.
  It is not true open gate (every pixel of the whole sensor), which the sensor cannot read in video.
- Open gate needs Rec Quality 4K 24p / 25p / 30p (MP4); 3:2 is Crop only at 24p, 25p and 30p, 16:9 full width 24p / 25p only. Otherwise
  it pauses and the tag turns amber.
- Open gate does not work with **E-Stabilization (Video)**: the camera's digital stabilizer is built for the 16:9
  frame and stalls on the 4:3 one (live view freezes, battery pull). Open gate pauses while E-Stabilization is on (from
  1.0.13); in 1.0.12 and earlier, switch it off yourself. 16:9 full width and 4K Photo also pause each other.
- New open gate clips play back in the camera. NOVA marks a clip a few seconds after the recording stops. Full Sensor
  2.3K clips play in the camera only while NOVA runs (firmware 1.6): without NOVA the camera shows "This motion image
  cannot be played" or stops responding on such a clip. They play on a computer in any case.

How it was measured: 60-frame averages of a static tripod scene, aligned to native 4K, compared by SSIM. Details in
[../developer/docs/G80-STATUS.md](../developer/docs/G80-STATUS.md) ("Open gate quality check").
