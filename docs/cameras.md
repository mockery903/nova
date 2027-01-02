# Supported cameras and features per model

[Home](../README.md) · [First-time installation](installation-first-time.md) · [Using NOVA](using-nova.md) · [Features](features.md) · [Webcam](webcam.md) · [Languages](languages.md) · [Troubleshooting](troubleshooting.md)

NOVA runs on two Lumix camera families. They share one codebase, but each family has its own build, its own
firmware version and its own installer steps. Some features exist on only one family, because the cameras are
different inside or because a feature has not been ported yet.

## Cameras

| Family | Bodies | Firmware | Status |
|---|---|---|---|
| **GX80** | DMC-GX80, DMC-GX85, DMC-GX7 Mark II | 1.2 and 1.3 | Pre-release. Tested in full on a GX80 (region EG), firmware 1.2 and 1.3. |
| **G80** | DMC-G80, DMC-G85, DMC-G81, DMC-G8 | 1.6 (factory 1.61: experimental) | Beta. See below per body. Factory firmware 1.61: experimental install from installer 1.0.14-g80-alpha, behind an off-by-default checkbox; not yet done on any 1.61 body. |

G80 family, per body:

| Body | What has been done on it |
|---|---|
| DMC-G80 | Install, daily use and Remove NOVA, end to end. All features marked *Yes* below were tested on it. |
| DMC-G85 | Installed with the installer; NOVA runs. |
| DMC-G81 | The installer's read-only camera check passed. Install not reported yet. |
| DMC-G8 | Installed with the installer 1.0.22-g80-beta on a Japanese body (region JP, firmware 1.6); NOVA runs and the NOVA menu opens ([issue #15](https://github.com/mockery903/nova-compat/issues/15)). Remove NOVA, webcam and longer video sessions not reported yet. |

How to install on each family: GX80 family, [first-time installation](installation-first-time.md); G80 family,
[G80 / G85 / G81 beta guide](beta-g80.md). The service-mode start differs: GX80 family **PLAYBACK + AF/AE LOCK +
RIGHT**; G80 family **DISP. + AF/AE LOCK + RIGHT** with the mode dial on **P** and the drive mode on **Single**.

## Features per model

The GX80 column describes the NOVA 1.0.0 release. The G80 column describes NOVA 1.0.20-g80-beta; rows marked *next
release* are built and camera-tested on the G80 but not in a published release yet.

What the words mean:

- **Yes**: works, tested on that camera.
- **Experimental**: works, but new; check your clips before an important shoot.
- **Camera has its own**: the camera already has this setting, so NOVA leaves it out on this model.
- **Not yet**: can be added, but has not been yet. On the G80 the menu row is hidden.
- **Not on this model**: not available on this model at the moment.
- **Not tested**: may work, but nobody has tried it on that camera yet.

### Looks

| Feature | GX80 / GX85 / GX7 II | G80 / G85 / G81 / G8 |
|---|---|---|
| Film simulations and Lumix looks | Yes | Yes |
| Film WB, WB warmth and tint | Yes | Yes |
| Film grain for photos, Rough grain | Yes | Yes |
| Film grain for photos, fine film grain (Grain type) | Yes | Not on this model (Rough grain only) |
| Real-Time LUTs (Live LUT), own `.cube` files | Yes | Yes |
| V-Log L | Yes | Yes |
| V-Log L always at full strength; its Live LUT tables load the whole V-Log L film | Not on this model | Yes, camera-tested |
| A card look (`LOOKnn.GXL`) stays selected when an update adds a built-in film (`lookname` in NOVA.CFG) | Not on this model | Built, tested on the computer |
| Flat-8: flat recording curve made for 8-bit files, with decode LUTs for the computer (`docs/luts/`) | Not on this model | Yes, camera-tested (full range recorded, tones match V-Log L after the LUT, codes per stop as designed, sky: less banding than V-Log L). See [Flat-8](flat8.md) |
| Cinelike D and Cinelike V | Yes (added to Photo Style) | Camera has its own |
| L.Monochrome D | Yes | Yes |
| Tone tuner and colour mixer | Yes | Yes |
| Texture (video and live view) | Experimental | In the Sharpening and Noise reduction rows (NOVA > Video, Recording quality) |
| Sharpening (Off / Camera / +1 / +2 / +3) and Noise reduction (Camera / Lower / Lowest), any combination | Not on this model | Yes. The levers were camera-tested 30 Dec as the Detail row (Off: about half the fine detail of Sharpness -5 with no halos; Lowest: second NR stage off adds about 8 % detail with no artefacts). The two-row form and new combinations are not camera-tested yet |
| Ultraviolet look | Yes | Not on this model |
| View Assist (monitor / LVF show a second LUT as tone curves + saturation; recording unchanged) | Not on this model | Yes, camera-tested: clips untouched, steps aside for night mode; playback shows clips as recorded unless *View Assist in playback* is on (then a VIEW tag says so); PLAY on a Live LUT row sets the view LUT; in Peek (DISP) up / down turn it on / off; see the [View Assist guide](https://mockery903.github.io/nova/g80-view-assist.html) |

### Video

| Feature | GX80 / GX85 / GX7 II | G80 / G85 / G81 / G8 |
|---|---|---|
| Open gate | 4:3 24p, 3328×2496 | 4:3 at 24p (crop), 24/25/30p (1:1, camera-tested) and 24/25/30p (Full Sensor 2.3K, a 2296×1722 file that is not scaled, camera-tested), 3:2 30p (crop, camera-tested) and 3:2 24p / 25p (crop, camera-tested); see the [open gate guide](g80-open-gate.md) |
| 4K 24p / 25p full width (Open Gate *16:9 full width*: whole sensor width scaled to 3840×2160, ~11 % wider) | Not on this model | Yes, camera-tested 24p and 25p; 30p broke up and is not offered |
| Open gate clips play back in the camera | Not tested | Yes |
| Full Sensor 2.3K at the sensor's own size (2296×1722, not scaled; replaces the 3328×2496 upscaled file) | Not on this model | Yes, camera-tested 1 Jan: records and plays in the camera at 24p / 25p / 30p (firmware 1.6) |
| 16:9 Full Sensor 2.3K (Open Gate *16:9 full width* + Image Area *Full Sensor 2.3K*: 2296×1292, not scaled, 24/25/30p) | Not on this model | Yes, camera-tested: records and plays in the camera at 24/25/30p |
| Oversampled FHD (Video row *FHD*: Standard / Oversampled. FHD 24p and 25p MP4 from the whole sensor width read at full resolution, scaled down to 1920×1080; 30p / 50p / 60p stay Standard) | Not on this model | Yes, camera-tested at 25p (31 Dec probe: finer detail, framing close to Standard); 1 Jan menu row camera-tested at 25p, same-scene A/B: slightly finer needles; 24p not camera-tested yet (needs 60 Hz mode) |
| True 4K 24.00p | Yes | Camera has its own 4K 24p |
| Higher 4K bitrates (GX80: 125 / 150 / 200 Mbps; G80: 120 Mbps for 4K 30p and open gate 4:3 30p) | Experimental | Yes, camera-tested 30 Dec (open gate 30p 96 -> 109-118 Mbps, 2 min clip OK, plays in camera; 4K 30p 117 Mbps). 25p / 24p stay at 96 Mbps: 120 Mbps hangs them (per-frame limit) |
| Hidden Full HD qualities (ALL-Intra 200 Mbps and more) | Yes | Yes; since 1.0.23 clips also play in the camera (NOVA marks them after recording; camera-tested: FHD 60p / 30p / 24p ALL-I and 30p ~95M; at high rates camera playback can stutter) |
| No 29:59 recording limit | Yes | Yes |
| Synchro Scan in 0.1 Hz steps | Yes | Yes, plus presets for 50 / 60 Hz mains |
| Shutter angle and flicker-safe shutter steps | Not on this model | Yes |
| Frame rates: add 25p / 50p (PAL) or keep 30p / 60p | Through the [region unlock](region-unlock.md) | Yes, in the NOVA menu |
| A line on the power-off "!" screen that says the camera is fine (that screen appears when the 30p / 60p frame rates are unlocked) | Not on this model | Yes, camera-tested |
| Auto level control off (microphone) | Yes | Camera has its own (Mic Level Adj. / Limiter) |
| Red frame while recording | Yes | Yes |
| Frame guides, outside-the-frame darkening, safe areas | Yes | Yes, plus guide colour |

### Exposure and handling

| Feature | GX80 / GX85 / GX7 II | G80 / G85 / G81 / G8 |
|---|---|---|
| Exposure compensation in M | Yes | Yes |
| Auto ISO lower / upper limits | Yes | Yes |
| Minimum shutter speed | Yes | Camera has its own (Min. Shtr Speed) |
| Smooth ISO in Creative Video M (gain glides instead of jumping) | Not on this model | Yes |
| EC wheel (front or rear wheel sets exposure compensation) | Not on this model | Yes |
| Exposure offset per metering mode | Yes | Yes |
| AF point scope | Yes | Yes |
| Rack focus (NOVA Fn: hold sets A / B, press pulls; MF; camera MF guide bar during the pull; also while recording, Smooth or Linear, touch Fn) | Not on this model | Yes, camera-tested |
| AF speed in video (Slowest to Fastest, 0.25x to 3x) | Not on this model | Yes, camera-tested |
| AF Far (NOVA Fn: hold while half-pressing, double tap locks, hold while locked gives the normal choice back, touch Fn toggles; AF tag shows Far; picks the farthest subject the camera's AF finds) | Not on this model | Yes, camera-tested (AFS, AFC, video) |
| AF Near (NOVA Fn: hold while half-pressing, double tap locks, hold while locked gives the normal choice back, touch Fn toggles; AF tag shows Near; picks the nearest subject that covers two or more AF areas; photo AFS with 49-Area) | Not on this model | Yes, camera-tested in a test build 1 Jan (AFS 49-Area); default build not yet camera-tested |
| Focus readout (AF tag shows a bar with the focus position, infinity left and closest right as in the camera's MF guide; the AF tag and the marker turn amber while autofocus searches; Focus limiter window edges as two markers) | Not on this model | Yes, camera-tested (2 Jan 2027) |
| Focus limiter (Focus page: Off / Narrow / Medium / Wide; while recording with AF focus stays in a window around where focus last settled; a half-press refocuses and sets a new window; AF tag row shows Lim N / M / W, amber while it holds) | Not on this model | Yes, camera-tested (2 Jan 2027, AFC) |
| Limiter release (Focus page: After 2 s / Never; what the Focus limiter does when there is no sharp subject in its window) | Not on this model | Yes, camera-tested (2 Jan 2027) |
| Peaking in AF (Focus page: the camera's own focus peaking also in AF; needs the camera's Peaking On) | Not on this model | Yes, camera-tested (2 Jan 2027, AF live view) |
| Night mode (red screen) | Yes | Yes |
| NOVA Fn and operation lock (G80: a function on every Fn button, Fn1 to Fn11, touch Fn included) | Yes | Yes (per button: camera-tested) |
| False colour (NOVA Fn; G80: it is recorded into the clip, so a note at the start of a recording; with HUD style Native-like also a blinking LUT tag while recording; the button does not switch during a recording) | Not on this model | Yes, camera-tested |
| Presets (NOVA Fn Preset 1 to 6, Cycle A / B: recall a saved LUT, film, strength, View Assist, exposure offset and shutter, plus Photo Style, WB mode, NOVA WB shift, Rec Quality, Hidden quality, Open Gate and AF speed, and since 30 Dec Smooth ISO, Detail, 4K bitrate, Tone tuner and Colour mixer and Frame guide, and since 1 Jan the FHD row (not camera-tested yet) (Photo Style and WB camera-tested; a part the camera refuses is named and the PRE tag turns hollow); a switch per part; second press brings back the settings from before; names in NOVA.CFG; PRE tag; not during a recording) | Not on this model | Yes, camera-tested (survive power-off) |
| Presets on the mode dial (C1, C2, Creative Video and all other positions: turning the dial recalls the preset, None goes back to the settings from before; hand changes last until the dial moves) | Not on this model | Yes, camera-tested 30 Dec (C1, C2, Creative Movie, None back to the settings from before, applied after a recording ends, and after power-on). C1 / C2 count by the dial position, whatever mode their custom set holds |
| NOVA settings saved before a recording or power-off (saved when the menu closes and at the power-off screen; the record button also closes NOVA's menus) | Not on this model | Yes, camera-tested 30 Dec (a change followed by a recording and an immediate power-off is kept) |
| Save / restore camera settings | Yes | Not yet (row hidden) |

### Menus and display

| Feature | GX80 / GX85 / GX7 II | G80 / G85 / G81 / G8 |
|---|---|---|
| NOVA's touch menu | Yes | Yes |
| Lumix S9-style menu with My Menu | Yes | Yes |
| Camera menu theme | Yes | Not on this model (no free memory for its images) |
| HUD style (NOVA pills or camera-like tags) | Not on this model | Yes |
| Clean view: exposure readout while you change a value | Not on this model | Yes |
| Battery % in the tag column (estimate from the battery voltage) | Not on this model | Yes |
| NOVA HUD with an HDMI monitor (HDMI Info Display on) | Hidden on HDMI | Drawn into the camera's HDMI screen (tags, readout, messages, recording frame); camera-tested with an HDMI capture device (Info Display on/off, plugging in and out while on). HDMI Info Display off: clean HDMI picture |
| Start-up indicator | Yes | Yes |
| Languages: English, Italian, German, French, Spanish and partial translations | Yes | Yes |
| Languages: Japanese, Chinese, Korean, Vietnamese (camera's own font) | Not on this model | Yes |

### Card and tools

| Feature | GX80 / GX85 / GX7 II | G80 / G85 / G81 / G8 |
|---|---|---|
| Update NOVA by copying the release zip to the card | Yes | Yes |
| Keep NOVA through a card swap or format, copy NOVA to another card | Not on this model | Yes. The View Assist LUT goes along too. Keep NOVA also works when the new card has an older NOVA (from 1.0.17, camera-tested). |

### Connectivity

| Feature | GX80 / GX85 / GX7 II | G80 / G85 / G81 / G8 |
|---|---|---|
| USB webcam, 1080p 30 fps ([guide](webcam.md)) | Yes | Yes |
| Webcam camera HUD overlay | Experimental | Experimental |
| Webcam sound from the camera's microphone | Not tested | Yes (OBS Browser source) |

## Known issues

- **G80 family, NOVA 1.0.12 and earlier:** open gate with **E-Stabilization (Video)** on freezes the camera; only a
  battery pull gets it back. Set E-Stabilization off while you use open gate. Fixed from 1.0.13: open gate pauses while
  E-Stabilization is on.
- **G80 family, View Assist:** the second LUT also tints the camera's own icons and NOVA's red recording frame on the
  monitor / LVF (the display colour stage sits after the overlays). Recordings are not affected.

Engineering detail for the G80 port, with what was tested and how:
[developer/docs/G80-STATUS.md](../developer/docs/G80-STATUS.md).
